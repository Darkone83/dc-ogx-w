# DC-OGX-W 0.2.7 – Bluetooth and Wi-Fi reliability

If a controller powers off halfway through pairing, the adapter can now cancel the unfinished Bluetooth LE connection and resume scanning. This fixes a case where every later pairing attempt failed until you unplugged the adapter.

## Controllers

- The adapter now keeps valid **Xbox BLE** pairing keys across disconnects by default. If a controller rejects pairing, the adapter drops the incomplete connection so you can try again.
- Disconnecting a paired **Xbox BLE controller** other than the Nano can still trigger a brief recovery restart. The adapter defers that restart during a firmware update and skips it if another controller has connected or wired USB has taken over.
- The adapter now tracks **DualSense** adaptive triggers for each Bluetooth device. Clicking the touchpad updates the correct controller even when its Bluetooth slot differs from its output slot.
- Switching to **Wi-Fi remote control** cancels pending Bluetooth connections. Bluetooth scans also stay paused while a wired controller connects. When idle, the adapter checks for stalled pairing scans every 10 seconds, down from 45.

## Wi-Fi and remote control

On the official Pico W and Pico 2 W, automatic Wi-Fi joins can wait up to 30 seconds for controller pairing. If the network stays out of reach, the adapter waits 20 seconds after the first failed join and doubles the delay after each failure, up to 5 minutes 20 seconds. A manual retry resets the delay.

- Failed or timed-out Wi-Fi scans no longer leave the adapter stuck in scan mode, blocking new scans, network connections and remote input.
- Extra TCP capacity helps keep an active remote-control session connected when a browser opens more connections.
- Pico 2 W now reports `pico2_w` in `/api/network` and in the network section of `/api/status`.

## Firmware and builds

- Delayed tasks use a 64-bit clock and rearm missed alarms after a pause. This fixes a case where a task could wait roughly 71 minutes for the hardware timer to wrap.
- Fresh CMake configurations default to **Pico 2 W**. Select the preset for your board explicitly. The Pico W and Pico W-2023 clone retain their own presets.
- Official boards use a clock divider that keeps the shared Wi-Fi and Bluetooth bus within 50 MHz at the default system clocks. Debug builds reduce flash use while retaining UART logging.
- The GameSir Cyclone 2 wired Switch driver can skip LED and motion-sensor commands during initialization. This driver is available in Debug builds only.

## Installing 0.2.7

| Board | Build preset | WebUI update package |
| --- | --- | --- |
| Raspberry Pi Pico 2 W | `pico2-w` | `dc-ogx-w-pico2_w.ogxw` |
| Raspberry Pi Pico W | `pico-w` | `dc-ogx-w-pico_w.ogxw` |
| Pico W-2023 clone (ESP8285) | `pico-w-2023` | `dc-ogx-w-pico_w_2023.ogxw` |

Use the matching board’s `dc-ogx-w.uf2` in BOOTSEL mode for first installation or recovery. For an existing WebUI installation, follow these steps.

1. Open **Device** and select **Enter configuration** if prompted. Controller input pauses during the update.
2. Select the matching 0.2.7 package under **Firmware update** and choose **Upload and verify**.
3. Once verification finishes, choose **Install and restart** within two minutes. Keep the adapter powered until it restarts.
4. Check the `firmware` field in `/api/status` for `0.2.7`.

The ESP8285 clone supports wired USB and Wi-Fi input only. Its separate modem firmware is unchanged.
