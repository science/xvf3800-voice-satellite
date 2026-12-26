# The voice_assistant patch: send the wake word and the command as one stream

Files: `esphome/components/voice_assistant/` (the patched component) and
`esphome/voice_assistant-esphome-2026.12.2.patch` (the same change as a diff against stock
ESPHome 2026.12.2).

## The problem

With stock ESPHome, a satellite that detects its wake word on the device starts streaming audio
to Home Assistant only after the detection. The detection itself comes a few hundred
milliseconds after the wake word ends, because micro_wake_word averages its probability over
several frames before it fires. People don't pause after a wake word. They say "computer bedroom
light off" in one breath, as they would to an Echo. So the first word or two of the command was
gone before streaming began. In our tests "computer, bedroom mini split off" reached speech-to-text
as "split off".

## What stock ESPHome already has

ESPHome 2026.12 can keep a rolling buffer of microphone audio (`USE_VOICE_ASSISTANT_WAKE_WORD_AUDIO`,
about 1.5 s) for Home Assistant's *wake word verification*. With verification on, the device
sends the buffered wake word to Home Assistant, which checks it with its own model before running
the pipeline. That buffer holds exactly the audio that was being lost. But stock firmware only
runs the buffer when Home Assistant verifies, and then it sends the wake word part separately,
marked as wake word audio, not as part of the command.

## What the patch changes

1. **The buffer runs even when Home Assistant doesn't verify.** A new method,
   `buffers_command_audio()`, is true when verification is on (stock behaviour) or, by default,
   whenever an API client (Home Assistant) is connected. `ring_buffer_size_()` and
   `update_wake_word_audio_()` use it instead of `is_wake_word_audio_active()`.
2. **Without verification, the buffered audio is sent as ordinary command audio.** When the
   pipeline starts after an on-device detection and Home Assistant is not verifying, the device
   sends the whole buffer (the wake word plus whatever followed it) as the start of the command
   stream, with no wake word fields in the start message. Home Assistant's speech-to-text then
   sees one continuous recording: "computer bedroom mini split off".
3. **Headroom doubled to 2 s.** `WAKE_WORD_AUDIO_HEADROOM_MS` goes from 1000 to 2000. The buffer
   must also hold the live audio that keeps arriving while the device waits for Home Assistant to
   answer the pipeline start.
4. **micro_wake_word's VAD is decoupled from buffering.** Stock code turns micro_wake_word's
   voice activity model off whenever the buffer runs, because with verification it uses lower
   cutoffs that the VAD would block. The patch keeps that rule tied to verification only, so
   buffering on its own leaves the VAD as configured.
5. **If the buffer can't be allocated,** the always-buffer flag is cleared too, so the device
   falls back to detection without buffering instead of retrying a large allocation every loop.

`is_wake_word_audio_active()` keeps its stock meaning ("Home Assistant verifies"). That matters
because formatBCE's YAML packages tie wake word cutoffs, LED timing and audio ducking to it.

## What it means downstream

Every transcript now starts with the wake word: "Computer, turn off the night light." Anything
that parses transcripts must accept that:

- A sentence matcher (hassil, as Home Assistant uses) can list the wake word as a skip word.
- Home Assistant's Speech-to-Phrase only outputs sentences it was trained on, so each trained
  sentence needs an optional wake word prefix: `[computer] turn off the night light`.
- General speech-to-text sometimes mangles the joint: faster-whisper wrote "computer open" as
  "Computer opened" and "computer shut" as "Computers shut".

## Verified

- Flashed on a reSpeaker XVF3800 + XIAO ESP32-S3 with formatBCE release 2026.12.6 and ESPHome
  2026.12.2. Every transcript in real use since then starts with the wake word, including
  commands said with no pause at all.
- Device log at a detection: `Sending N/N bytes of buffered audio (wake word + command) as
  command audio`.
- Not tested: Home Assistant wake word verification turned on with this patch (it should take the
  stock path, since the new branch only runs when verification is off).

## Upgrading ESPHome

The patch is against 2026.12.2. On a newer ESPHome:

```bash
# from a checkout of the new ESPHome release
patch -p1 --dry-run < /path/to/voice_assistant-esphome-2026.12.2.patch
patch -p1 < /path/to/voice_assistant-esphome-2026.12.2.patch
cp esphome/components/voice_assistant/* /path/to/this-repo/esphome/components/voice_assistant/
```

If a hunk fails, re-apply the five changes above by hand: they are small. `__init__.py` is
unchanged from stock, so take the new release's copy. Compile, flash, and check the device log
line above at a detection.

## License

ESPHome's C++ is GPLv3 and its Python is MIT (`esphome/components/voice_assistant/LICENSE-ESPHOME`).
The patched C++ files stay GPLv3, and so does the rest of this repository, so the patch and
everything built with it are under one license. Each change is marked with a comment naming this
repository.
