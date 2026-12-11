# Desk Mixer

Your PC's sound on the screen: the master volume and mute, a slider and mute key for each app that plays sound, and
the audio output to use. The screen talks to a small program on the PC over USB, so it works without the network
and without Home Assistant knowing about the PC.

> The PC side runs on Linux with PipeWire (or PulseAudio): it drives `pactl` (Arch: the `libpulse` package). Only
> the Guition JC1060P470 is supported for now, because the plugin uses the ESP32-P4's own USB port.

## Set up

1. Copy this folder to `/config/tessera-plugins/desk_mixer/` on Home Assistant. On HA OS, use the Samba share
   (`\\homeassistant\config`) or the Studio Code Server or File editor add-on. Then add the plugin to the screen
   and install the firmware.
2. Plug the screen's **Full speed** USB-C port (the ESP32-P4's own USB; the others are UART and High speed) into the
   PC, and nothing into its other ports: the board ties their 5 V together, so a second supply would feed into the PC.
   It wants more than 500 mA, so use a USB 3 port or a powered hub. The PC sees it as
   `/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_…`.
3. On the PC, build and start `deskmixer` from the DeskMixer repository's `pc/` folder (Go 1.26 or newer, `sudo pacman -S go`):

   ```sh
   cd pc && CGO_ENABLED=0 go build -o ~/.local/bin/deskmixer .
   mkdir -p ~/.config/systemd/user && cp systemd/deskmixer.service ~/.config/systemd/user/
   systemctl --user enable --now deskmixer
   ```

   Your user needs to be able to open the port: on Arch that is the `uucp` group (`sudo usermod -aG uucp $USER`,
   then log in again).
4. Put the Desk Mixer tile on a page. It shows the PC's volume and output; tap it for the mixer.

`deskmixer --print` shows what the screen would get, without a screen.
