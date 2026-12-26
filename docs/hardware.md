# Hardware: reSpeaker XVF3800 with a XIAO ESP32-S3

## The parts

- **Seeed reSpeaker XVF3800 USB 4-Mic Array.** An XMOS XVF3800 voice processor: four
  microphones, beamforming, echo cancellation, noise suppression, a 12-LED ring, a mute button.
  The board has a footprint for a Seeed XIAO module.
- **Seeed XIAO ESP32-S3** (8 MB PSRAM, 8 MB flash), soldered by hand onto that footprint. It
  runs ESPHome, talks to the XMOS chip over I2C and receives its audio over I2S. Connect the
  antenna that ships with it to its U.FL socket; the module relies on it for Wi-Fi.
- No speaker.

There are **two USB-C sockets**, and they reach different chips:

- the board's main USB-C (next to the 3.5 mm jack) reaches the **XMOS chip**: USB audio, the
  control interface, and DFU firmware updates;
- the XIAO's own USB-C reaches the **ESP32-S3**: flashing ESPHome and its serial log.

## XMOS firmware

The XMOS chip runs one of two kinds of firmware, published by Seeed
(github.com/respeaker/reSpeaker_XVF3800_USB_4MIC_ARRAY, `xmos_firmwares/`):

- **USB firmware** (as shipped; v2.0.6 on our unit, v2.1.1 current then): the board is a USB
  sound card.
- **I2S master firmware** (v1.0.9, 48 kHz): the board sends audio to the XIAO over I2S. This is
  what an ESP32 satellite needs. **After flashing it, the board no longer appears on USB.** That
  is expected, not a failure. From then on, check it from the ESP32 over I2C (address 0x2C).

Our sequence: flash Seeed's I2S master v1.0.9 over USB DFU, then flash the ESPHome firmware onto
the XIAO. On its first boot, formatBCE's XVF3800 component updated the XMOS chip over I2C from
1.0.9 to its own pinned I2S image (1.1.0), in about 45 s. Don't cut power during that. Follow
formatBCE's README for the current requirements; it is the authority on which XMOS image its
release expects.

## Flashing the XMOS chip over USB (DFU)

```bash
dfu-util -l          # two entries: alt=1 "reSpeaker DFU Upgrade", alt=0 "reSpeaker DFU Factory"
dfu-util -d 2886:001a -R -e -a 1 -D <image>.bin
```

- `-e` detaches the running firmware into DFU mode, `-a 1` selects the **Upgrade** slot, `-R`
  resets afterwards. "Invalid DFU suffix signature" is a harmless warning.
- **Never write `-a 0`, the Factory slot.** It holds the Safe Mode recovery firmware. If you
  overwrite it, there is nothing to recover the board with.
- Download images with `git clone` or as raw files. Seeed warns that "save as" on GitHub's HTML
  page gives a corrupt file. Check the SHA-256 where Seeed publishes one.
- **Back up first:** `dfu-util -d 2886:001a -a 1 -U backup-alt1.bin` reads the Upgrade slot back.
- A udev rule for non-root access is in `tools/70-respeaker-xvf3800.rules`.

**Safe Mode:** unplug the board, hold the Mute button, plug the main USB-C back in. The red LED
blinks and the board runs the Factory firmware, which still accepts DFU. Use it if a flash goes
wrong, or to get back from the I2S firmware to the USB firmware.

**`SAVE_CONFIGURATION` corrupts flash on firmware v2.0.6 to v2.0.8** (Seeed issue #8, fixed in
2.0.9). Afterwards the board only enumerates in Safe Mode. Don't save settings on those
versions. The recovery (Safe Mode, flash an all-`0xFF` 4 MB image to alt 1, which stops at about
96% with "address out of range", then reflash the firmware) is in that issue. A safer pattern on
any version: never persist settings, and have the host apply them at startup.

## Backing up the XIAO

The XIAO ships with an Arduino demo. To keep a copy of its 8 MB flash: esptool's normal fast read
stalls at fixed addresses on the ESP32-S3's built-in USB serial link ("Packet content transfer
stopped", at the same addresses each time). Reading through the boot ROM, without esptool's stub,
works at about 330 kbit/s (3.5 minutes):

```bash
esptool --port /dev/ttyACM0 --no-stub read-flash 0 0x800000 xiao-factory.bin
esptool --port /dev/ttyACM0 verify-flash 0 xiao-factory.bin      # "digest matched"
```

## Device settings in Home Assistant that matter

formatBCE's firmware exposes these as entities. With no speaker, change three of the defaults:

- **Wake sound: off.** The XVF3800's echo suppression treats the chime as echo and crushes about
  a second of microphone audio right after the wake word, exactly where the command starts.
  Without a speaker, the chime has no other effect.
- **Second wake word: none.** With two "computer" models selected, both fired about 0.2 s apart,
  and formatBCE's YAML stops a running voice assistant when a wake word is detected. So the
  second detection killed the command the first had started.
- **Finished speaking detection: relaxed** (1.25 s of silence; the default is 0.7 s), so a short
  pause after the wake word doesn't end the command.
