# voice_assistant (patched)

A modified copy of ESPHome 2026.12.2's `esphome/components/voice_assistant`.

- `voice_assistant.cpp` and `voice_assistant.h` are modified. Every change is marked with a
  comment containing "xvf3800-voice-satellite patch". The full diff against stock is
  `../../voice_assistant-esphome-2026.12.2.patch`, and the reasons are in
  `../../../docs/patch-notes.md`.
- `__init__.py` is unchanged.

License: GPLv3, like the rest of this repository. ESPHome's own license is kept in
`LICENSE-ESPHOME` (its C++ files are GPLv3, its Python files MIT); the unchanged `__init__.py`
keeps its MIT terms.
