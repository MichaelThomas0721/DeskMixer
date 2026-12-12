# Desk mixer design

Replaces the GoXLR Mini. Like the GoXLR, the volume is mixed inside the device, not in the PC's volume settings. The XLR mic is left out for now; leave room in the case to add it later.

## Hardware
- **Brain + screen:** Waveshare ESP32-P4-WIFI6-Touch-LCD-4B (4" 720×720 touchscreen, high-speed USB, Wi-Fi 6 through an ESP32-C6). To check: enough free pins for the DAC, knob and keys. Fallback: a bare ESP32-P4 board plus a separate 4" DSI screen.
- **Audio out:** an I2S DAC with a headphone amp. 3.5 mm headphone jack on the front, line out on the back.
- **Controls:** one 40 mm push-to-mute knob (rotary encoder) with a ring of 24 WS2812 LEDs, 5 lit preset keys (All, System, Game, Music, Chat) and 3 Home Assistant keys, all 8 in one row along the front.
- **Connection:** one USB-C cable to the PC carries power, audio and the app list.
- **Case:** about 172 × 125 mm, printed on the P1S.

## How it works
- The PC sees an 8-channel USB sound card, split by PipeWire into 4 stereo outputs: System, Game, Music, Chat.
- The device mixes them. The knob sets the level of the selected preset; All is the main output level.
- A small program on the PC (CachyOS) sends the list of apps playing sound, with their icons, to the screen. Tapping an app moves it to another preset (remembered for next time) or trims its volume. That trim is applied on the PC.
- The 3 Home keys go straight to Home Assistant over Wi-Fi, so they also work when the PC is off.

## Software
- ESP-IDF firmware: Espressif `usb_device_uac` (up to 8 output channels on the P4), the mixer, I2S output and an LVGL interface. Run audio and the screen on separate cores.
- PC: a PipeWire config for the 4 outputs, plus the app-list program.

## Open
- What the 3 Home keys should do (the names in the mockup are placeholders).
- Pin check on the 4B board.

Mockup: [pages/desk-mixer-mockup.html](../pages/desk-mixer-mockup.html)
