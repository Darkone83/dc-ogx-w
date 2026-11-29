#ifndef DC_OGX_XBOX_NANO_BLUEPAD_H
#define DC_OGX_XBOX_NANO_BLUEPAD_H
/* Included only by Bluepad32 BLE source. Leave normal platform callback and
 * remapping in charge; Bluepad axes use positive down, not console Y. */
#include <string.h>
#include "uni_hid_device.h"
#include "Gamepad/Protocols/XboxNanoReport.h"
static inline bool dc_ogx_nano_ble_decode(uni_hid_device_t* d, const uint8_t* p, uint16_t n) {
    XboxNanoState s;
    if (!xbox_nano_decode(p,n,&s)) return false;
    uni_controller_t* ctl=&d->controller;
    memset(ctl,0,sizeof(*ctl));
    ctl->klass=UNI_CONTROLLER_CLASS_GAMEPAD;
    uni_gamepad_t* g=&ctl->gamepad;
    g->axis_x=xbox_nano_bp_axis(s.lx); g->axis_y=xbox_nano_bp_axis(s.ly);
    g->axis_rx=xbox_nano_bp_axis(s.rx); g->axis_ry=xbox_nano_bp_axis(s.ry);
    g->brake=s.lt; g->throttle=s.rt;
    if(s.dpad&XN_UP) g->dpad|=DPAD_UP;
    if(s.dpad&XN_DOWN) g->dpad|=DPAD_DOWN;
    if(s.dpad&XN_LEFT) g->dpad|=DPAD_LEFT;
    if(s.dpad&XN_RIGHT) g->dpad|=DPAD_RIGHT;
    if(s.buttons&XN_A) g->buttons|=BUTTON_A;
    if(s.buttons&XN_B) g->buttons|=BUTTON_B;
    if(s.buttons&XN_X) g->buttons|=BUTTON_X;
    if(s.buttons&XN_Y) g->buttons|=BUTTON_Y;
    if(s.buttons&XN_LB) g->buttons|=BUTTON_SHOULDER_L;
    if(s.buttons&XN_RB) g->buttons|=BUTTON_SHOULDER_R;
    if(s.buttons&XN_VIEW) g->misc_buttons|=MISC_BUTTON_BACK;
    if(s.buttons&XN_MENU) g->misc_buttons|=MISC_BUTTON_START;
    if(s.buttons&XN_GUIDE) g->misc_buttons|=MISC_BUTTON_SYSTEM;
    if(s.buttons&XN_L3) g->buttons|=BUTTON_THUMB_L;
    if(s.buttons&XN_R3) g->buttons|=BUTTON_THUMB_R;
    return true;
}
#endif
