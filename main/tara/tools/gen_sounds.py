#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 LE-Tarantino
# SPDX-License-Identifier: MIT
"""Synthesizes three of the sounds in main/assets/sfx. Needs ffmpeg with libopus.

    python3 main/tara/tools/gen_sounds.py [folder]
"""
import array
import math
import subprocess
import sys
from pathlib import Path

RATE = 48000

# Start in ms, length in ms, pitch in Hz, pitch at the end in Hz, level (1 = full scale),
# ms until only a third is left (0 = stays equally loud)
SOUNDS = {
    # Three quickly rising notes, the assistant has started
    "ready": [(0, 300, 523, 523, .24, 110), (75, 300, 659, 659, .24, 110), (150, 500, 880, 880, .27, 130)],
    # Three falling notes, with an octave so that the small loudspeaker can be heard
    "error": [(0, 180, 330, 330, .30, 0), (0, 180, 660, 660, .08, 0), (230, 180, 262, 262, .30, 0),
              (230, 180, 524, 524, .08, 0), (460, 340, 196, 196, .32, 0), (460, 340, 392, 392, .10, 0)],
    # Three rising notes that ring on together, each with a short, quiet overtone like wood
    "reminder": [(0, 900, 392, 392, .20, 230), (0, 150, 1568, 1568, .05, 60), (140, 900, 523, 523, .20, 230),
                 (140, 150, 2093, 2093, .05, 60), (280, 1000, 784, 784, .24, 230), (280, 150, 3136, 3136, .05, 60)],
}


def synthesize(notes):
    out = [0.0] * (max(start + length for start, length, *_ in notes) * RATE // 1000)
    edge = RATE // 100  # fades in and out within 10 ms, otherwise it clicks
    for start, length, first, last, level, fade in notes:
        count, phase = length * RATE // 1000, 0.0
        for i in range(count):
            volume = level * min(i / edge, (count - i) / edge, 1)
            if fade:
                volume *= math.exp(-1000 * i / (RATE * fade))
            out[start * RATE // 1000 + i] += volume * math.sin(phase)
            phase += 2 * math.pi * (first + (last - first) * i / count) / RATE
    assert max(map(abs, out)) < 1
    return array.array("h", (round(v * 32767) for v in out)).tobytes()


folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / "assets" / "sfx"
for name, notes in SOUNDS.items():
    # The player on the device expects mono and frames of 60 ms
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "1", "-i", "-", "-c:a", "libopus",
                    "-b:a", "24k", "-frame_duration", "60", "-fflags", "+bitexact", "-flags:a", "+bitexact",
                    str(folder / f"{name}.ogg")], input=synthesize(notes), check=True)
