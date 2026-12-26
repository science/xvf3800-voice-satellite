# Guidance for coding agents

You are probably here because someone asked you to set up, fix or extend a voice satellite built
on a Seeed reSpeaker XVF3800 with a XIAO ESP32-S3, running ESPHome for Home Assistant. This file
says what is here, what can break the hardware, and what we learned. Read it before acting.

## What is in this repository

- `esphome/example-satellite.yaml`: a working device config, with placeholders. It builds on
  formatBCE's firmware (github.com/formatBCE/Respeaker-ESPHome-integration), pulled in as a
  remote package at a pinned release.
- `esphome/components/voice_assistant/`: a patched copy of ESPHome 2026.12.2's component. It
  sends the wake word and the command as one audio stream. Why and how: `docs/patch-notes.md`.
- `esphome/voice_assistant-esphome-2026.12.2.patch`: the same change as a diff against stock.
- `esphome/components/wakeword_capture/`: streams the exact audio the wake word model hears to a
  PC over UDP, for collecting training data. Receiver: `tools/wwc_receive.py`.
- `docs/hardware.md`: the board, its two USB ports, XMOS firmware, DFU, backups, device settings.
- `docs/fixes.md`: every problem we hit and its fix.
- `docs/architecture.md`: the local-first command router this satellite feeds (design only; its
  code is not here).

## Hazards: things that can brick or damage the hardware

Do not do these. If a task seems to need one, stop and ask the person.

- **Never write DFU alt 0 ("reSpeaker DFU Factory").** It holds the Safe Mode recovery firmware.
  Always `-a 1`. Check `dfu-util -l` output before any write.
- **Never send `SAVE_CONFIGURATION` on XMOS firmware v2.0.6 to v2.0.8.** It corrupts flash and the
  board then only enumerates in Safe Mode. Read the firmware version first (`VERSION`, or
  `bcdDevice` in `lsusb -v`).
- **Don't cut power while formatBCE's firmware updates the XMOS chip** on first boot (about 45 s,
  shown in the ESPHome log).
- **Back up before flashing anything:** `dfu-util -a 1 -U` for the XMOS Upgrade slot,
  `esptool --no-stub read-flash` for the XIAO (`docs/hardware.md`).
- Flashing, reflashing or restarting a device someone is using is their decision. Ask first, and
  say what will happen (for example, that the board leaves USB after the I2S firmware).

## Things that look broken but aren't

- After flashing the XMOS I2S master firmware, the board no longer appears on USB. Expected.
- `dfu-util` prints "Invalid DFU suffix signature". Harmless.
- esptool's fast read stalls on the XIAO. Use `--no-stub`.
- With the patch, every transcript starts with the wake word. That is the point of the patch;
  make the downstream parsers accept it.

## Physical tests

You can't time someone's speech from a tool call. When a test needs a person to speak at the
right moments, write them a small script that counts down and prints each phrase to say, and
let them run it. Then read the device log and the recordings afterwards.

## Working on the firmware

- Build with ESPHome 2026.12.0 or later (formatBCE's release 2026.12.6 requires it). Keep the
  satellite's ESPHome in its own virtualenv if the same machine builds other devices pinned to an
  older ESPHome.
- `esphome config` before `compile`, `compile` before `upload`. First flash over the XIAO's USB-C
  (`/dev/ttyACM0` on Linux), later ones over the air.
- After an ESPHome upgrade, re-apply the patch (`docs/patch-notes.md`, "Upgrading") and check for
  the log line `Sending N/N bytes of buffered audio (wake word + command) as command audio` at a
  detection.
- Device settings that matter (wake sound off, one wake word, relaxed end of speech) live in Home
  Assistant entities, not in the YAML. They persist across reboots.

## Working on the speech pipeline

- Don't trust a closed-vocabulary engine (Speech-to-Phrase) alone. On damaged audio it invents
  the deciding word. Compare it with an open-vocabulary engine, and do nothing when they disagree.
- Keep every recording with the settings period it was made in. Recordings from before a
  setting changed are not comparable with those after.
- When an audio problem is uncertain, ask the person to listen to the clip. Whether a human
  would hear it as cut off or faint is the useful label.
