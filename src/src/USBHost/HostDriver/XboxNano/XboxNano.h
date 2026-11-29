#ifndef DC_OGX_XBOX_NANO_HOST_H
#define DC_OGX_XBOX_NANO_HOST_H
#include <cstdint>
#include "USBHost/HostDriver/HostDriver.h"
#include "Gamepad/Protocols/XboxNanoUsb.h"

class XboxNanoHost final : public HostDriver {
public:
    explicit XboxNanoHost(uint8_t idx, bool xinput=false) : HostDriver(idx), xinput_(xinput) {}
    ~XboxNanoHost() override;
    void initialize(Gamepad&, uint8_t, uint8_t, const uint8_t*, uint16_t) override;
    void process_report(Gamepad&, uint8_t, uint8_t, const uint8_t*, uint16_t) override;
    void disconnect_cb(Gamepad&, uint8_t, uint8_t) override;
    bool send_feedback(Gamepad&, uint8_t, uint8_t) override;
    static bool is_gamepad_descriptor(const uint8_t* d, uint16_t n) {
        XboxNanoUsbLayout layout;
        return layout.parse(d,n) && layout.complete();
    }
private:
    enum class Format : uint8_t { Unsupported, Native, Descriptor };
    void rearm(uint8_t, uint8_t) const;
    void post(Gamepad&, const XboxNanoState&);
    static XboxNanoHost* owners_[MAX_GAMEPADS];
    XboxNanoUsbLayout usb_layout_{};
    XboxNanoState last_state_{};
    Format format_=Format::Unsupported;
    bool xinput_=false;
    bool seen_valid_=false;
    uint8_t report_log_=0;
};
#endif
