# Desk Mixer V1 protocol

How the PC program (`pc/`, Go) and the screen (the Tessera plugin in `tessera-plugin/desk_mixer`, or the custom
firmware in `firmware/`) talk over the ESP32-P4's USB Serial/JTAG port.

- One JSON object per line, `\n` at the end, each way. Anything that is not a JSON object (log lines) is skipped.
- The PC sends `hello` when it opens the port, the state whenever it changes, and `ping` after 2 s of nothing else.
- The screen counts the PC as gone after 5 s of silence and shows "No PC". While it has no PC it sends `hello`
  every 3 s; a `hello` from the screen makes the PC send the whole state again.
- Volumes are whole percent, 0 to 100.

## PC → screen

```json
{"t":"hello","proto":1}
{"t":"ping"}
{"t":"state",
 "master":{"name":"USB DAC","vol":40,"mute":false},
 "outs":[{"id":"alsa_output.hdmi","name":"HDMI / Receiver","def":false},
         {"id":"alsa_output.usb-dac","name":"USB DAC","def":true}],
 "apps":[{"id":"app:firefox","name":"Firefox","vol":70,"mute":false,"play":true}]}
```

- `master` is the default output. `outs` holds at most 8 outputs, `apps` at most 12, both sorted by name.
- An app is every stream of one program (grouped by binary). Its volume is its loudest stream, it is muted only when
  every stream is, and it plays when any stream does. Event sounds and mixer programs are left out.

## Screen → PC

```json
{"t":"hello","proto":1,"board":"tessera"}
{"t":"vol","id":"master","vol":55}
{"t":"vol","id":"app:firefox","vol":30}
{"t":"mute","id":"app:spotify","mute":true}
{"t":"out","id":"alsa_output.hdmi"}
```

- A slider sends at most every 50 ms while it moves; the PC applies only the newest value per target.
- `out` makes that output the default and moves every playing app to it.
