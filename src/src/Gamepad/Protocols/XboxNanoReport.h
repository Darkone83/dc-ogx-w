#ifndef DC_OGX_XBOX_NANO_REPORT_H
#define DC_OGX_XBOX_NANO_REPORT_H
/* Native report 0x01, shared by USB and BLE. C99 and C++ compatible.
 * Reference: SDL 74815f4fd7cbde9b64153c4de76ba2b6b3446909;
 * Bluepad32 issue #238 (native BLE). Not the Windows compatibility HID report. */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#define XBOX_NANO_VID 0x045eu
#define XBOX_NANO_USB_PID 0x0b4eu
#define XBOX_NANO_BLE_PID 0x0b4fu
#define XBOX_NANO_REPORT_SIZE 16u
#define XBOX_NANO_REPORT_ID 0x01u

enum {
    XN_A=1u<<0, XN_B=1u<<1, XN_X=1u<<2, XN_Y=1u<<3,
    XN_LB=1u<<4, XN_RB=1u<<5, XN_VIEW=1u<<6, XN_MENU=1u<<7,
    XN_GUIDE=1u<<8, XN_L3=1u<<9, XN_R3=1u<<10
};
enum { XN_UP=1, XN_DOWN=2, XN_LEFT=4, XN_RIGHT=8 };
typedef struct {
    int16_t lx, ly, rx, ry; /* signed; Y increases down, matching Bluepad32 and HID */
    uint16_t lt, rt;       /* independent 10-bit axes */
    uint16_t buttons;
    uint8_t dpad;
} XboxNanoState;
static inline bool xbox_nano_is_ble(uint16_t vid, uint16_t pid) {
    return vid == XBOX_NANO_VID && pid == XBOX_NANO_BLE_PID;
}
static inline bool xbox_nano_is_usb(uint16_t vid, uint16_t pid) {
    return vid == XBOX_NANO_VID && pid == XBOX_NANO_USB_PID;
}
static inline uint16_t xbox_nano_le16(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static inline int16_t xbox_nano_axis(uint16_t v) {
    return (int16_t)((int32_t)v - 32768);
}
static inline int32_t xbox_nano_bp_axis(int16_t v) {
    /* Floor division: all 65536 raw values map monotonically to [-512,511]. */
    return (int32_t)(((int32_t)v + 32768) / 64) - 512;
}
static inline uint8_t xbox_nano_trigger8(uint16_t v) {
    return (uint8_t)(((uint32_t)v * 255u + 511u) / 1023u);
}
static inline bool xbox_nano_decode(const uint8_t* p, size_t n, XboxNanoState* out) {
    if (!p || !out || n != XBOX_NANO_REPORT_SIZE || p[0] != XBOX_NANO_REPORT_ID) return false;
    const uint16_t lt = xbox_nano_le16(p+9), rt = xbox_nano_le16(p+11);
    const uint8_t hat = p[13] & 0x0fu;
    if (lt > 1023u || rt > 1023u) return false;
    static const uint8_t hats[9] = {0, XN_UP, XN_UP|XN_RIGHT, XN_RIGHT,
        XN_DOWN|XN_RIGHT, XN_DOWN, XN_DOWN|XN_LEFT, XN_LEFT, XN_UP|XN_LEFT};
    XboxNanoState s;
    s.lx=xbox_nano_axis(xbox_nano_le16(p+1)); s.ly=xbox_nano_axis(xbox_nano_le16(p+3));
    s.rx=xbox_nano_axis(xbox_nano_le16(p+5)); s.ry=xbox_nano_axis(xbox_nano_le16(p+7));
    s.lt=lt; s.rt=rt; s.dpad=hat<9?hats[hat]:0; s.buttons=0;
    if (p[14]&0x01) s.buttons|=XN_A;
    if (p[14]&0x02) s.buttons|=XN_B;
    if (p[14]&0x08) s.buttons|=XN_X;
    if (p[14]&0x10) s.buttons|=XN_Y;
    if (p[14]&0x40) s.buttons|=XN_LB;
    if (p[14]&0x80) s.buttons|=XN_RB;
    if (p[15]&0x04) s.buttons|=XN_VIEW;
    if (p[15]&0x08) s.buttons|=XN_MENU;
    if (p[15]&0x10) s.buttons|=XN_GUIDE;
    if (p[15]&0x20) s.buttons|=XN_L3;
    if (p[15]&0x40) s.buttons|=XN_R3;
    *out=s;
    return true;
}
#endif
