#pragma once
#include "Board/Config.h"
#if defined(CONFIG_EN_USB_HOST)
#include "pio_usb.h"
#if defined(OGXM_BOARD_USES_PICO_W_FIRMWARE)
#include <atomic>
#include <cstdint>
#include <pico.h>
#include <pico/time.h>
#endif

namespace PioHostFrame {
#if defined(OGXM_BOARD_USES_PICO_W_FIRMWARE)
// Set and clear from the host core only. Other cores and the foreground
// helpers must never enter the PIO/DMA frame engine while the timer owns it.
inline std::atomic<bool> active{false};
inline std::atomic<bool> timer_owned{false};
inline std::atomic<bool> attach_pending{false};
inline std::atomic<bool> remove_pending{false};
inline unsigned owner_core = 0;
inline uint32_t last_manual_us = 0;
inline bool host_task_active = false;
inline bool console_service_active = false;
// Only the normal Core0 host task sets this scope. The separate Wii/GPIO
// paths do not service the Xbox device stack from host enumeration waits.
struct HostTaskScope {
    bool previous;
    HostTaskScope() : previous(host_task_active) { host_task_active = true; }
    ~HostTaskScope() { host_task_active = previous; }
};
inline bool in_core0_host_task() {
    return get_core_num() == 0 && host_task_active && !console_service_active;
}
inline void activate() {
    owner_core = get_core_num();
    last_manual_us = time_us_32() - 1000u;
    active.store(true, std::memory_order_release);
}
inline void deactivate() { active.store(false, std::memory_order_release); }
inline void set_timer_owned(bool owned) { timer_owned.store(owned, std::memory_order_release); }
inline void note_attach() { attach_pending.store(true, std::memory_order_release); }
inline bool take_attach() { return attach_pending.exchange(false, std::memory_order_acq_rel); }
inline void note_remove() { remove_pending.store(true, std::memory_order_release); }
inline bool take_remove() { return remove_pending.exchange(false, std::memory_order_acq_rel); }
inline void foreground() {
    if (!active.load(std::memory_order_acquire) ||
        timer_owned.load(std::memory_order_acquire) || get_core_num() != owner_core) return;
    const uint32_t now = time_us_32();
    if (uint32_t(now - last_manual_us) < 1000u) return;
    last_manual_us = now;
    pio_usb_host_frame();
}
#else
// Non-Pico-W targets retain their existing scheduling behavior.
inline void foreground() { pio_usb_host_frame(); }
#endif
} // namespace PioHostFrame
#endif
