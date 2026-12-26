# Problems we hit, and the fixes

In the order we met them. Each says what we saw, what caused it, and what fixed it.

## Satellite and firmware

1. **The first words of a command were lost.**
   - Seen: "computer, bedroom mini split off" transcribed as "split off".
   - Cause: stock ESPHome starts streaming only after the wake word detection, a few hundred
     milliseconds after the wake word ends. People don't pause after it.
   - Fix: the voice_assistant patch, which sends the wake word and the command as one stream
     (`docs/patch-notes.md`).

2. **About a second of audio after the wake word was crushed.**
   - Seen: the command's first word was missing or nearly silent in the recordings, even with the
     patch. Speech-to-Phrase then filled in a word ("night light" came back as "night light on"
     when "off" was said).
   - Cause: the wake chime. The XVF3800's echo suppression treats the chime as echo and
     suppresses the microphones while it plays. With no speaker on the board, the chime had no
     other effect.
   - Fix: turn the device's wake sound switch off in Home Assistant.

3. **Some commands were cut off at once.**
   - Seen: the device log showed a detection, but the command never reached speech-to-text.
   - Cause: two "computer" wake word models were selected (formatBCE offers two slots). Both
     fired, about 0.2 s apart, and formatBCE's YAML stops a running voice assistant when a wake
     word is detected. The second detection killed the first's command.
   - Fix: set the second wake word slot to none.

4. **Wake words were missed.**
   - Seen: 2 of 12 deliberate commands never triggered.
   - Cause: the community model's manifest cutoff is 0.97. On this board, real detections scored
     0.97 to 0.99, right on the line.
   - Fix: `probability_cutoff: 0.90` in the YAML. More false wakes are fine here: a false wake
     usually transcribes to nothing and the router does nothing.

5. **A short pause after the wake word ended the command.**
   - Fix: Home Assistant's "finished speaking detection" on the device set to relaxed (1.25 s
     of silence instead of 0.7 s).

6. **Backing up the XIAO's flash stalled.**
   - Seen: esptool's read stopped at the same addresses every time ("Packet content transfer
     stopped").
   - Fix: `esptool --no-stub read-flash`, which reads through the boot ROM. Slow (about 3.5 minutes
     for 8 MB) but reliable. Verify with `verify-flash`.

7. **The board disappeared from USB after flashing the XMOS chip.**
   - Not a fault: the I2S master firmware has no USB interface. Check the chip from the ESP32 over
     I2C instead, and use Safe Mode (hold Mute while plugging in) to get back to USB.

## Home Assistant and the router

8. **Home Assistant wouldn't start the pipeline.**
   - Cause: an Assist pipeline needs a text-to-speech engine, and the satellite has no speaker.
   - Fix: the router also registers as a TTS engine that returns a few milliseconds of silence.

9. **Speech-to-Phrase matched nothing after the firmware patch.**
   - Cause: it only outputs sentences it was trained on, and every recording now starts with the
     wake word.
   - Fix: generate its sentences with an optional prefix: `[computer] lights out`.

10. **Speech-to-Phrase invents the word that decides the command.**
    - Seen: on damaged audio it answered "night light on" when "night light off" was said, twice
      in one test. An open-vocabulary engine on the same audio heard only "Computer night light."
    - Cause: a closed-vocabulary engine must answer with a whole trained sentence, so it fills
      the gap with its best guess.
    - Fix: never trust one engine alone. The router's vote (`docs/architecture.md`) vetoes a
      command when another engine's transcript lacks its deciding word (on, off, a number...).

11. **Speech-to-Phrase answered too late for the vote.**
    - Seen: a correct result arrived after the router had already decided on the others.
    - Fix: when the vote has too few ballots, wait for the slower engines, up to 3.5 s after the
      audio ended, then vote again.

12. **faster-whisper mangles the join between wake word and command.**
    - Seen: "computer open the blinds" written as "Computer opened the blinds", "computer shut" as
      "Computers shut".
    - Fix: accept "opened"/"closed" as verbs and "computers" as the wake word in the templates,
      and treat "opened" as "open" when comparing deciding words. Otherwise that engine's
      "none" ballot vetoes every "open" command.

13. **Slow devices made the shadow report credit the wrong command.**
    - Seen: a minisplit reported its change about 30 s after the command, after a later
      utterance, and the report credited the later one.
    - Fix: credit a device change to the latest utterance whose expected effects name that
      device, within the effect's time window.
