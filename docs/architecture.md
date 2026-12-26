# Architecture: a local-first command router behind Home Assistant

This describes the system the satellite feeds. Only the satellite firmware is in this
repository; the router's code is house-specific and stays private. The design is written out
here so you can build your own.

## The goal

Replace an Amazon Echo for a fixed set of home commands (lights, heating, fans, skylights,
routines like "lights out"), with:

- no speaker and no spoken replies: the LED ring is the only feedback;
- local, deterministic pattern matching for the common commands;
- a cloud model only when the local engines miss, and its labelled misses turned into new local
  patterns, so cloud use falls toward zero;
- above all, **no wrong action**. Doing nothing on a misheard command is acceptable. Turning a
  heater up when "down" was said is not.

## The audio path

1. **Satellite** (this repository): the XVF3800 does beamforming, echo cancellation and noise
   suppression in its XMOS chip. The ESP32-S3 runs micro_wake_word on the XMOS's ASR beam. On a
   detection it streams the wake word plus the command to Home Assistant (the patch,
   `docs/patch-notes.md`).
2. **Home Assistant's Assist pipeline**: wake word on the device, then speech-to-text,
   conversation agent and text-to-speech. Home Assistant decides when the speaker has stopped
   (its "finished speaking detection"; "relaxed" is 1.25 s of silence).
3. **The router**: one Wyoming protocol service outside Home Assistant that registers as three
   things in Home Assistant:
   - the **speech-to-text engine**: it receives the finished clip and fans it out to several
     speech-to-text engines in parallel, then gives Home Assistant one transcript;
   - the **conversation agent**: Home Assistant hands it that transcript, and it answers with the
     decision;
   - a **silent text-to-speech engine**: Home Assistant refused to start a pipeline without a TTS
     engine, and the satellite has no speaker, so this one returns a few milliseconds of silence.

Running the router outside Home Assistant keeps it restartable and testable on its own. It
records every utterance (audio, every transcript, every proposal, the decision) as JSON plus WAV.

## Speech-to-text: three engines, on purpose different

- **Speech-to-Phrase** (Home Assistant's closed-vocabulary engine, local). It is trained on the
  exact sentences of the command catalog, so it is fast and accurate on them. But it can only
  answer with one of its trained sentences. When the audio is damaged it fills in the missing
  part itself: a crushed "night light off" came back as "night light on".
- **faster-whisper** (open vocabulary, local). Hears anything, and gives honest fragments
  ("Computer night light.") when the audio is damaged.
- **A cloud transcription model** (OpenAI's gpt-transcribe here), biased with the catalog's
  device names. The backstop while the local side is tuned; the plan is to retire it.

## Understanding: the catalog and the engines

**The command catalog** is one YAML file and the single source of truth. Each command has an id,
a category, a description, sentence templates in hassil syntax (as Home Assistant uses), slots
(device, temperature), the actions it would take, and the *expected effects*: the device state
changes it should cause, with a time window. Generated from it:

- the local matcher's templates;
- Speech-to-Phrase's training sentences (each with an optional wake word prefix);
- the keyword hints for the cloud transcriber;
- the questions for the classifier models;
- the expected effects the shadow report checks.

**Engines** that turn a transcript into a proposal (none of them acts):

- **rules**: hassil templates on each transcript. Local, deterministic, about 1 ms.
- **a low-cost hosted classifier**: asked category first, then command and device within it.
  Used only when its confidence is high.
- **a frontier LLM** (Claude Sonnet): the reference labeller. It never acts; it labels what the
  others missed, and those labels become new templates.

## The decision: a vote that prefers doing nothing

Each transcript casts one ballot: the command the rules found in it, or "none" (heard
something, matched nothing), or an abstention (no transcript yet, or only the wake word).

- **conflict**: two ballots name different commands, or the same command with a different slot
  value. Do nothing.
- **veto**: a "none" ballot's transcript lacks a *deciding word* of the winning command. Deciding
  words are the polarity words (on, off, up, down, open, close, warmer, cooler...), numbers, and
  words that separate devices sharing a place (a skylight's "blind" versus its "window"). The
  "none" engine heard the same audio, so the word was probably never clearly said. Do nothing.
  This is what catches Speech-to-Phrase filling in a word.
- **act**: at least two ballots agree, with no conflict and no veto. One is enough for a command
  that does nothing (cancel) or for typed text.
- **too few**: only one ballot names a command. Wait for the slower engines, up to 3.5 s after
  the audio ended, and vote again.

Replies arrive 1.5 to 2.5 s after the speaker stops.

## Shadow mode first

Before it controls anything, the router runs in **shadow**: it decides, records what it *would*
have done, and acts on nothing, while the Echo keeps working. The user speaks to both: "Alexa,
lights out" and "computer, lights out". A daily report lines the two up:

- what was said (the Echo's own transcript, from its voice history);
- what the router would have done;
- what actually changed in Home Assistant (state history and logbook), matched against the
  catalog's expected effects in their time windows. A minisplit takes about 30 s to report a
  change, so windows matter.

Each command lands in a bin: same as the Echo, different, only the router, only the Echo, or
neither. The go-live criterion is "essentially never different" over at least a week. Go-live
means unplugging the Echo.

Go-live can also happen one command at a time. The router keeps a list of live commands. When the
vote acts on a command in that list, the router calls the Home Assistant service itself; every
other command stays shadow. The first commands to go live were ones the Echo can't do at all
(motorised roof windows and their blinds, which Home Assistant controls). Nothing else answers
those commands, so there is no reason to wait for a comparison. Only the server runs commands.
Offline tools and tests that feed recordings through the router plan the calls but never make
them, so a replay can't move anything in the house.

## The eval set

Every recording is kept with its firmware period (settings changed during tuning, and earlier
recordings are not comparable), a reference transcript, loudness and flags (end missing, speech
at the end, faint, engines disagree). Doubtful recordings go to a listening queue, where a person
marks each as complete, cut off, faint or unintelligible. The good ones become the regression
suite for engine and threshold changes.
