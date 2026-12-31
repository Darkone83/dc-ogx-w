#include "Board/Config.h"
#if defined(CONFIG_OGXM_DEBUG)

#include <cstdint>
#include <cstdio>
#include <string>
#include <pico/mutex.h>

#include "USBDevice/DeviceDriver/DeviceDriverTypes.h"
#include "Board/ogxm_log.h"

std::string ogxm_log::to_string(DeviceDriverType type) {
    switch (type) {
        case DeviceDriverType::NONE:          return "NONE";
        case DeviceDriverType::XBOXOG:        return "XBOXOG";
        case DeviceDriverType::XBOXOG_SB:     return "XBOXOG_SB";
        case DeviceDriverType::XBOXOG_XR:     return "XBOXOG_XR";
        case DeviceDriverType::XINPUT:        return "XINPUT";
        case DeviceDriverType::PS3:           return "PS3";
        case DeviceDriverType::PS4:           return "PS4";
        case DeviceDriverType::STEAM:         return "STEAM";
        case DeviceDriverType::DINPUT:        return "DINPUT";
        case DeviceDriverType::PSCLASSIC:     return "PSCLASSIC";
        case DeviceDriverType::SWITCH:        return "SWITCH";
        case DeviceDriverType::WIIU:          return "WIIU";
        case DeviceDriverType::WII:           return "WII";
        case DeviceDriverType::PS1PS2:        return "PS1PS2";
        case DeviceDriverType::GAMECUBE:      return "GAMECUBE";
        case DeviceDriverType::WEBAPP:        return "WEBAPP";
        case DeviceDriverType::UART_BRIDGE:   return "UART_BRIDGE";
        default:                              return "UNKNOWN";
    }
}

namespace ogxm_log {

void init() {
    // Debug: pico_stdio_uart only (host stack disables USB CDC stdio). main/init_board set PICO_DEFAULT_UART pins.
    setvbuf(stdout, nullptr, _IONBF, 0);
}

void log(const std::string& message) {
    static mutex_t log_mutex;

    if (!mutex_is_initialized(&log_mutex)) {
        mutex_init(&log_mutex);
    }

    mutex_enter_blocking(&log_mutex);

    std::string formatted_msg = "OGXM: " + message;

    printf("%s", formatted_msg.c_str());
    fflush(stdout);

    mutex_exit(&log_mutex);
}

void log(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);

    char buffer[256];
    vsnprintf(buffer, sizeof(buffer), fmt, args);

    std::string formatted_msg = std::string(buffer);

    log(formatted_msg);

    va_end(args);
}

void log_hex(const uint8_t* data, size_t size) {
    std::string text;
    text.reserve(size * 3 + size / 16 + 1);
    for (size_t i = 0; i < size; ++i) {
        char digits[4];
        snprintf(digits, sizeof(digits), "%02x ", data[i]);
        text += digits;
        if (i % 16 == 15) text += '\n';
    }
    text += '\n';
    log(text);
}

} // namespace ogxm_log

#endif // defined(CONFIG_OGXM_DEBUG)