# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Bake the built-in intro cue and menu sounds into an SPU2 sample bank."""
import array
import math
from pathlib import Path
import struct
import wave
import sys

RATE = 24000
BLOCK = 28
FILTERS = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))
ASSETS = Path(__file__).resolve().parents[1] / "res" / "audio"


def read_pcm(path):
    with wave.open(str(path), "rb") as source:
        if (source.getnchannels(), source.getsampwidth(), source.getframerate()) != (1, 2, RATE):
            raise ValueError(f"{path} must be 24 kHz, 16-bit mono PCM")
        pcm = array.array("h", source.readframes(source.getnframes()))
    if sys.byteorder != "little":
        pcm.byteswap()
    return pcm


def encode_block(samples, history, predictors):
    best = None
    for predictor in predictors:
        coefficient1, coefficient2 = FILTERS[predictor]
        for shift in range(13):
            step = 4096 >> shift
            previous1, previous2 = history
            error = 0
            nibbles = []
            for sample in samples:
                prediction = (previous1 * coefficient1 + previous2 * coefficient2 + 32) >> 6
                residual = sample - prediction
                quantized = max(-8, min(7, (residual + step // 2) // step))
                decoded = max(-32768, min(32767, prediction + quantized * step))
                error += (sample - decoded) ** 2
                if best is not None and error >= best[0]:
                    break
                nibbles.append(quantized & 15)
                previous2, previous1 = previous1, decoded
            else:
                best = (error, predictor << 4 | shift, nibbles, (previous1, previous2))
    _, header, nibbles, history = best
    return header, bytes(lo | hi << 4 for lo, hi in zip(nibbles[::2], nibbles[1::2])), history


def bake(pcm, loop_start=None):
    end = round(len(pcm) / BLOCK) * BLOCK
    pcm.extend([0] * max(0, end - len(pcm)))
    output = bytearray()
    history = (0, 0)
    for offset in range(0, end, BLOCK):
        predictors = (0,) if offset == loop_start else range(len(FILTERS))
        header, data, history = encode_block(pcm[offset:offset + BLOCK], history, predictors)
        flags = 4 if offset == loop_start else 0
        if offset + BLOCK == end:
            flags |= 1 if loop_start is None else 3
        output.extend(bytes((header, flags)) + data)
    loop_offset = len(output) if loop_start is None else loop_start // BLOCK * 16
    return output, loop_offset


def add_intro_reverb(pcm, loop_start):
    # Use quiet, damped reflections. Wrap the sustain taps at the loop
    # boundary so the room sound does not jump when the SPU2 repeats it.
    reflections = ((0.029, 0.075), (0.047, 0.064), (0.071, 0.054),
                   (0.097, 0.046), (0.131, 0.035), (0.173, 0.026),
                   (0.219, 0.019), (0.277, 0.013))
    taps = [(round(seconds * RATE), level) for seconds, level in reflections]
    loop_length = len(pcm) - loop_start
    result = []
    for index, dry in enumerate(pcm):
        wet = 0.0
        loop_mix = min(1.0, max(0.0, (index - loop_start) / (0.045 * RATE)))
        for delay, level in taps:
            point = index - delay
            reflected = (pcm[point] + pcm[point - 1]) / 2 if point > 0 else 0.0
            if index >= len(pcm) - round(0.045 * RATE):
                # Mirror the dry sample's splice crossfade over the wet signal.
                fraction = (index - (len(pcm) - round(0.045 * RATE))) / (0.045 * RATE)
                blend = 0.5 - 0.5 * math.cos(math.pi * fraction)
                preceding = loop_start - (len(pcm) - index) - delay
                if preceding > 0:
                    reflected = reflected * (1 - blend) + (pcm[preceding] + pcm[preceding - 1]) / 2 * blend
            elif index >= loop_start and point < loop_start and loop_mix > 0:
                wrapped = loop_start + (point - loop_start) % loop_length
                reflected = reflected * (1 - loop_mix) + (pcm[wrapped] + pcm[wrapped - 1]) / 2 * loop_mix
            wet += level * reflected
        result.append(max(-32768, min(32767, round(dry + wet))))
    return result


def synthesize_opening_pad():
    # Thirty cycles put the loop near C3 while keeping the splice periodic.
    loop_start = 230 * BLOCK
    loop_length = 196 * BLOCK
    samples = []
    for index in range(loop_start + loop_length):
        phase = math.tau * 30 * (index - loop_start) / loop_length
        progress = min(1.0, index / loop_start)
        attack = progress * progress * (3 - 2 * progress)
        body = 0.15 * math.sin(phase + 0.34 * math.sin(phase))
        octave = 0.06 * math.sin(2 * phase + 0.8)
        overtone = (0.022 + 0.014 * progress) * math.sin(3 * phase + 1.7)
        samples.append(round((body + octave + overtone) * attack * 32767))
    return bake(add_intro_reverb(samples, loop_start), loop_start)


def main():
    cello = read_pcm(ASSETS / "intro-cello.wav")
    violin = read_pcm(ASSETS / "intro-violin.wav")
    sounds = (
        ("menu-pen-release", 0.18, 0),
        ("menu-glass-wash", 0.045, 1),
        ("menu-distant-chime", 0.030, 2),
        ("menu-pen-click", 0.16, 3),
    )
    samples = [
        (*bake(add_intro_reverb(cello, 18648), 18648), 0.60, 0),
        (*bake(add_intro_reverb(violin, 18480), 18480), 0.85, 0),
    ]
    samples.extend((*bake(read_pcm(ASSETS / f"{name}.wav")), gain, role)
                   for name, gain, role in sounds)
    pad_index = len(samples)
    samples.append((*synthesize_opening_pad(), 0.25, 0))
    notes = (
        (0, 12000, 0, 50), (0, 12000, pad_index, 50),
        (2500, 12000, 1, 64), (4750, 12000, 0, 66),
    )
    offset = 16 + 16 * (len(samples) + len(notes))
    bank = bytearray(struct.pack("<4sIII", b"TBA1", RATE, len(samples), len(notes)))
    for sample, loop, gain, role in samples:
        bank.extend(struct.pack("<IIIBBH", offset, len(sample), loop, 60, role, round(gain * 32767)))
        offset += len(sample)
    for start, end, instrument, note in notes:
        bank.extend(struct.pack("<IIBB6x", start, end, instrument, note))
    for sample, _, _, _ in samples:
        bank.extend(sample)
    Path(sys.argv[1]).write_bytes(bank)


if __name__ == "__main__":
    main()
