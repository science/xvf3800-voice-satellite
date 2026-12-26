# xvf3800-voice-satellite

A Home Assistant voice satellite on a **Seeed reSpeaker XVF3800** 4-mic array with a
**XIAO ESP32-S3** soldered onto it, running ESPHome. It was built to replace an Amazon Echo for
home control, with no speaker: the LED ring is the only feedback.

This repository holds the firmware changes, the problems we hit and how we fixed them, and the
design of the command router behind it. It is written for people and for coding agents. Agents
should start with [AGENTS.md](AGENTS.md).

## The main fix: commands said without a pause

Stock ESPHome starts streaming audio to Home Assistant only after the wake word is detected,
which is a few hundred milliseconds after it ends. Say "computer turn off the light" in one
breath, and speech-to-text gets "off the light". The patched `voice_assistant` component here
keeps ESPHome's existing pre-detection audio buffer running, and sends the wake word and the
command as one stream. Details: [docs/patch-notes.md](docs/patch-notes.md).

## Contents

- [esphome/example-satellite.yaml](esphome/example-satellite.yaml): the device config, built on
  [formatBCE's firmware](https://github.com/formatBCE/Respeaker-ESPHome-integration).
- [esphome/components/voice_assistant/](esphome/components/voice_assistant/): the patched
  component, and [the diff](esphome/voice_assistant-esphome-2026.12.2.patch) against ESPHome
  2026.12.2.
- [esphome/components/wakeword_capture/](esphome/components/wakeword_capture/): streams what the
  wake word model hears to a PC, for collecting training data;
  [tools/wwc_receive.py](tools/wwc_receive.py) writes it to WAV files.
- [docs/hardware.md](docs/hardware.md): the board, XMOS firmware, DFU and its hazards, backups,
  and three device settings to change.
- [docs/fixes.md](docs/fixes.md): every problem we hit, with cause and fix.
- [docs/architecture.md](docs/architecture.md): a local-first command router that runs several
  speech-to-text engines and lets them vote, preferring to do nothing over a wrong action.

## Quick start

1. Solder the XIAO ESP32-S3 onto the XVF3800's footprint and connect its antenna.
2. Flash the XMOS chip with Seeed's I2S master firmware over the board's main USB-C
   (`docs/hardware.md`; never write DFU alt 0).
3. Copy `esphome/secrets.example.yaml` to `esphome/secrets.yaml` and fill it in. Download a
   "computer" model (`esphome/example-satellite.yaml` says where), or point `micro_wake_word` at
   another one.
4. `esphome run esphome/example-satellite.yaml`, first over the XIAO's USB-C. Leave power on
   during the first boot's XMOS update.
5. Add the device in Home Assistant, then turn its wake sound off, set the second wake word to
   none, and set finished speaking detection to relaxed (`docs/hardware.md`).

## Versions this was tested with

ESPHome 2026.12.2, formatBCE release 2026.12.6, Home Assistant 2026.12, XMOS I2S firmware 1.0.9
updated by formatBCE to 1.1.0.

## Credits and licenses

- Copyright 2026 Steve Midgley. The whole repository is under the GNU GPL version 3
  ([LICENSE](LICENSE), [NOTICE](NOTICE)), because the patch modifies ESPHome's GPLv3 code.
- `esphome/components/voice_assistant/`: ESPHome's component, modified. ESPHome's own license
  is kept beside it (C++ GPLv3; the unchanged Python file is MIT).
- Built on formatBCE's Respeaker-ESPHome-integration (referenced by URL, not copied).
- Wake word models are not included. The "computer" model used is from
  [TaterTotterson/Tater-Wake-Words](https://github.com/TaterTotterson/Tater-Wake-Words) (MIT).
