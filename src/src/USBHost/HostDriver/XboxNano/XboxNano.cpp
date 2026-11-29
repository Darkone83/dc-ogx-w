#include <cstdio>
#include <cstring>
#include "tusb.h"
#include "host/usbh.h"
#include "class/hid/hid_host.h"
#include "USBHost/HostDriver/XInput/tuh_xinput/tuh_xinput.h"
#include "USBHost/HostDriver/XboxNano/XboxNano.h"
#include "Input/InputSlot.h"

// Called exclusively by the USB host task. One full-state owner per Gamepad.
// A complete descriptor-defined HID interface outranks a vendor interface;
// no switch on report silence, no partial report overwrites, no stale address.
XboxNanoHost* XboxNanoHost::owners_[MAX_GAMEPADS]{};
XboxNanoHost::~XboxNanoHost() {
    if (owners_[idx_]==this) owners_[idx_]=nullptr;
}
void XboxNanoHost::rearm(uint8_t addr,uint8_t inst) const {
    if (xinput_) InputSlot::note_rearm(tuh_xinput::receive_report(addr,inst));
    else InputSlot::note_rearm(tuh_hid_receive_report(addr,inst));
}
void XboxNanoHost::initialize(Gamepad& gp,uint8_t addr,uint8_t inst,const uint8_t* desc,uint16_t len) {
    if (owners_[idx_]==this) owners_[idx_]=nullptr;
    seen_valid_=false; last_state_={}; report_log_=0;
    // Native Nano report ID 1 is documented for 045e:0b4e by SDL. A real
    // HID descriptor, when supplied, defines the wire offsets and hat origin.
    // Windows' reconstructed 15-byte layout is NEVER a vendor pipe fallback.
    format_=xinput_ || !desc || !len ? Format::Native :
        usb_layout_.parse(desc,len) && usb_layout_.complete() ? Format::Descriptor : Format::Unsupported;
    gp.set_analog_host(false);
    gp.set_stick_y_positive_is_up(false);
    std::printf("[Nano USB] mount addr=%u if=%u %s layout=%s desc=%u\n",unsigned(addr),unsigned(inst),
        xinput_?"vendor":"HID",format_==Format::Native?"native01":format_==Format::Descriptor?
        (usb_layout_.compatibility()?"HID15 descriptor":"HID descriptor"):"unsupported",unsigned(len));
    rearm(addr,inst);
}
bool XboxNanoHost::send_feedback(Gamepad& gp,uint8_t,uint8_t) {
    // No verified Nano rumble wire protocol. Consume console feedback without OUT.
    (void)gp.get_pad_out();
    if(gp.has_rumble()) { gp.set_pad_out(Gamepad::PadOut{}); (void)gp.get_pad_out(); }
    return true;
}
void XboxNanoHost::disconnect_cb(Gamepad& gp,uint8_t,uint8_t) {
    if (owners_[idx_]==this) { owners_[idx_]=nullptr; gp.reset_pad_in(); }
    seen_valid_=false;
}
void XboxNanoHost::post(Gamepad& gp,const XboxNanoState& s) {
    auto*& owner=owners_[idx_];
    if(owner && owner!=this && !(owner->xinput_ && !xinput_ && format_==Format::Descriptor)) return;
    const bool acquired=owner!=this;
    owner=this;
    gp.set_analog_host(false);
    gp.set_stick_y_positive_is_up(false);
    Gamepad::PadIn in{};
    const auto left=gp.scale_joystick_l(s.lx,s.ly);
    const auto right=gp.scale_joystick_r(s.rx,s.ry);
    in.joystick_lx=left.first; in.joystick_ly=left.second;
    in.joystick_rx=right.first; in.joystick_ry=right.second;
    in.trigger_l=gp.scale_trigger_l(xbox_nano_trigger8(s.lt));
    in.trigger_r=gp.scale_trigger_r(xbox_nano_trigger8(s.rt));
    if(s.dpad&XN_UP) in.dpad|=gp.MAP_DPAD_UP;
    if(s.dpad&XN_DOWN) in.dpad|=gp.MAP_DPAD_DOWN;
    if(s.dpad&XN_LEFT) in.dpad|=gp.MAP_DPAD_LEFT;
    if(s.dpad&XN_RIGHT) in.dpad|=gp.MAP_DPAD_RIGHT;
    if(s.buttons&XN_A) in.buttons|=gp.MAP_BUTTON_A;
    if(s.buttons&XN_B) in.buttons|=gp.MAP_BUTTON_B;
    if(s.buttons&XN_X) in.buttons|=gp.MAP_BUTTON_X;
    if(s.buttons&XN_Y) in.buttons|=gp.MAP_BUTTON_Y;
    if(s.buttons&XN_LB) in.buttons|=gp.MAP_BUTTON_LB;
    if(s.buttons&XN_RB) in.buttons|=gp.MAP_BUTTON_RB;
    if(s.buttons&XN_VIEW) in.buttons|=gp.MAP_BUTTON_BACK;
    if(s.buttons&XN_MENU) in.buttons|=gp.MAP_BUTTON_START;
    if(s.buttons&XN_GUIDE) in.buttons|=gp.MAP_BUTTON_SYS;
    if(s.buttons&XN_L3) in.buttons|=gp.MAP_BUTTON_L3;
    if(s.buttons&XN_R3) in.buttons|=gp.MAP_BUTTON_R3;
    // Compare with the actual queue's newest state, not a private stale cache.
    // This republishes held input after Gamepad::reset_pad_in or a profile change.
    const auto latest=gp.peek_latest_pad_in();
    if(acquired) gp.set_pad_in_latest(in);
    else if(std::memcmp(&latest,&in,sizeof(in))!=0) gp.set_pad_in(in);
    InputSlot::note_decoded();
}
static void trace_wire(bool xinput,const uint8_t* p,uint16_t n,const XboxNanoState* state) {
    char hex[24*3+1]{};
    for(unsigned i=0;i<n&&i<24;++i) std::snprintf(hex+i*3,4,"%02x ",unsigned(p[i]));
    if(state) std::printf("[Nano USB] %s len=%u btn=%04x hat=%02x raw:%s\n",xinput?"vendor":"HID",unsigned(n),
        unsigned(state->buttons),unsigned(state->dpad),hex);
    else std::printf("[Nano USB] ignored %s len=%u raw:%s\n",xinput?"vendor":"HID",unsigned(n),hex);
}
void XboxNanoHost::process_report(Gamepad& gp,uint8_t addr,uint8_t inst,const uint8_t* p,uint16_t n) {
    InputSlot::note_hid_rx();
    XboxNanoState s{};
    bool ok=false;
    if(p && n && format_==Format::Descriptor) {
        ok=usb_layout_.decode(p,n,&s);
    } else if(p && n && format_==Format::Native) {
        // Exact documented native frame, or zero-only endpoint padding.
        // Never truncate a nonzero suffix or reinterpret a different layout.
        if(n>=16 && n<=64 && p[0]==1) {
            bool padding=true;
            for(unsigned i=16;i<n;++i) if(p[i]) padding=false;
            ok=padding && xbox_nano_decode(p,16,&s);
        } else if(n==2 && p[0]==2 && seen_valid_) {
            s=last_state_;
            s.buttons=(p[1]&1)?(s.buttons|XN_GUIDE):(s.buttons&~XN_GUIDE);
            ok=true;
        }
    }
    if(ok) {
        const bool changed=!seen_valid_ || s.buttons!=last_state_.buttons || s.dpad!=last_state_.dpad;
        last_state_=s; seen_valid_=true;
        post(gp,s);
        // Bounded on-device evidence, no per-frame serial output. First 16
        // control changes show the untouched wire bytes and normalized masks.
        if(changed && report_log_<16) {
            ++report_log_;
            trace_wire(xinput_,p,n,&s);
        }
    } else if(p && n && report_log_<4) {
        ++report_log_;
        trace_wire(xinput_,p,n,nullptr);
    }
    if(!xinput_) rearm(addr,inst);
}
