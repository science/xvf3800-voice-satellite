# voice_assistant (patched)

A modified copy of ESPHome 2026.12.2's `esphome/components/voice_assistant`.

- `voice_assistant.cpp` and `voice_assistant.h` are modified. Every change is marked with a
  comment containing "xvf3800-voice-satellite patch". The full diff against stock is
  `../../voice_assistant-esphome-2026.12.2.patch`, and the reasons are in
  `../../../docs/patch-notes.md`.
- `__init__.py` is unchanged.

License: ESPHome's, in `LICENSE-ESPHOME` (C++ files GPLv3, Python MIT). The modifications are
under the same terms.
