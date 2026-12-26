#!/usr/bin/env python3
"""Receive the wakeword_capture component's UDP stream and write it to WAV files.

Turn the satellite's "Wake word capture" switch on in Home Assistant, then run:

  python3 wwc_receive.py --out captures/ [--port 9910] [--minutes 10]

One WAV file per run of packets, split every --minutes (default 10). Lost packets (UDP) are
filled with silence so the timing stays right, and counted. The device also reports bytes it
dropped itself (its ring buffer overflowed); both counts are printed when a file closes.

Packet format (little-endian), one per 512 samples (32 ms at 16 kHz):
  0  4  magic b"WWC1"
  4  4  uint32 sequence number, from 0 at each start
  8  4  uint32 total bytes dropped on the device since start
 12  2  uint16 sample rate
 14  2  uint16 samples in this packet
 16  -  int16 samples
Standard library only.
"""

from __future__ import annotations

import argparse
import socket
import struct
import time
import wave
from pathlib import Path

HEADER = struct.Struct("<4sIIHH")


class Writer:
    def __init__(self, out: Path, rate: int, minutes: float):
        self.out, self.rate, self.limit = out, rate, int(minutes * 60 * rate)
        self.w: wave.Wave_write | None = None
        self.frames = self.lost = 0
        self.device_dropped = 0

    def _open(self) -> None:
        name = self.out / time.strftime("wwc-%Y%m%d-%H%M%S.wav")
        self.w = wave.open(str(name), "wb")
        self.w.setnchannels(1)
        self.w.setsampwidth(2)
        self.w.setframerate(self.rate)
        self.frames = self.lost = 0
        print(f"writing {name}")

    def write(self, pcm: bytes, lost_samples: int, device_dropped: int) -> None:
        if self.w is None:
            self._open()
        if lost_samples:
            self.w.writeframes(b"\0\0" * lost_samples)
            self.lost += lost_samples
        self.w.writeframes(pcm)
        self.frames += len(pcm) // 2 + lost_samples
        self.device_dropped = device_dropped
        if self.frames >= self.limit:
            self.close()

    def close(self) -> None:
        if self.w is not None:
            self.w.close()
            print(f"  closed: {self.frames / self.rate:.0f} s, {self.lost} samples lost in transit, "
                  f"{self.device_dropped} bytes dropped on the device")
            self.w = None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--port", type=int, default=9910)
    ap.add_argument("--minutes", type=float, default=10.0)
    ap.add_argument("--idle", type=float, default=2.0, help="seconds of silence that end a file")
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("0.0.0.0", a.port))
    sock.settimeout(a.idle)
    print(f"listening on UDP {a.port}")
    writer: Writer | None = None
    expect = None
    try:
        while True:
            try:
                data, _ = sock.recvfrom(4096)
            except socket.timeout:
                if writer:
                    writer.close()
                    writer, expect = None, None
                continue
            if len(data) < HEADER.size:
                continue
            magic, seq, dropped, rate, count = HEADER.unpack_from(data)
            pcm = data[HEADER.size:HEADER.size + count * 2]
            if magic != b"WWC1" or len(pcm) != count * 2:
                continue
            if writer is None or writer.rate != rate or (expect is not None and seq < expect):
                if writer:
                    writer.close()          # a new start on the device: sequence numbers restart
                writer, expect = Writer(a.out, rate, a.minutes), None
            lost = (seq - expect) * count if expect is not None and seq > expect else 0
            writer.write(pcm, lost, dropped)
            expect = seq + 1
    except KeyboardInterrupt:
        pass
    finally:
        if writer:
            writer.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
