#ifndef DC_OGX_XBOX_NANO_GIP_H
#define DC_OGX_XBOX_NANO_GIP_H
/* A true Xbox GIP interface (USB class 0xff/47/d0) is NOT a HID report.
 * Decode its 0x20 payload with explicit offsets. No casts/alignment/aliasing.
 * Source layout: Descriptors/XboxOne.h::InReport and XboxOneHost::process_report.
 * This does not affect any other Xbox controller's existing GIP driver. */
#include "Gamepad/Protocols/XboxNanoReport.h"
static inline bool xbox_nano_gip_decode(const uint8_t* p, size_t n, XboxNanoState* out) {
    if (!p || !out || n < 19 || p[0] != 0x20 || p[3] < 14) return false;
    const uint16_t flags = xbox_nano_le16(p + 4);
    const uint16_t lt = xbox_nano_le16(p + 6);
    const uint16_t rt = xbox_nano_le16(p + 8);
    if (lt > 1023 || rt > 1023) return false;
    XboxNanoState s = {};
    s.lx = (int16_t)xbox_nano_le16(p + 10);
    s.ly = (int16_t)xbox_nano_le16(p + 12); // GIP Y is positive up; host inverts it
    s.rx = (int16_t)xbox_nano_le16(p + 14);
    s.ry = (int16_t)xbox_nano_le16(p + 16);
    s.lt = lt; s.rt = rt;
    if (flags & (1u<<4)) s.buttons |= XN_A;
    if (flags & (1u<<5)) s.buttons |= XN_B;
    if (flags & (1u<<6)) s.buttons |= XN_X;
    if (flags & (1u<<7)) s.buttons |= XN_Y;
    if (flags & (1u<<12)) s.buttons |= XN_LB;
    if (flags & (1u<<13)) s.buttons |= XN_RB;
    if (flags & (1u<<3)) s.buttons |= XN_VIEW;
    if (flags & (1u<<2)) s.buttons |= XN_MENU;
    if (flags & (1u<<14)) s.buttons |= XN_L3;
    if (flags & (1u<<15)) s.buttons |= XN_R3;
    if (flags & (1u<<8)) s.dpad |= XN_UP;
    if (flags & (1u<<9)) s.dpad |= XN_DOWN;
    if (flags & (1u<<10)) s.dpad |= XN_LEFT;
    if (flags & (1u<<11)) s.dpad |= XN_RIGHT;
    *out = s;
    return true;
}
#endif
