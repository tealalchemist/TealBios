#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

import argparse
import json
import math
from pathlib import Path
from random import Random
import struct


HEADER = struct.Struct("<4s8I2Hf")
VERTEX = struct.Struct("<3f")
FACE = struct.Struct("<4Bf")
COLUMN = struct.Struct("<7f4B")
SHOT = struct.Struct("<2H15f")

# Which ends of a shot's camera move ease. Moves between cuts stay at speed.
EASING = {"none": 0, "in": 1, "out": 2, "both": 3}

VERTICES = (
    (-0.5, 0, -0.5), (0.5, 0, -0.5), (0.5, 0, 0.5), (-0.5, 0, 0.5),
    (-0.5, 1, -0.5), (0.5, 1, -0.5), (0.5, 1, 0.5), (-0.5, 1, 0.5),
)
FACES = (
    (0, 1, 2, 3, 0.3), (4, 7, 6, 5, 1.0),
    (0, 4, 5, 1, 0.50), (1, 5, 6, 2, 0.66),
    (3, 2, 6, 7, 0.57), (0, 3, 7, 4, 0.44),
)


def bake_columns(spec):
    letters = spec["letters"]
    if not letters or any(len(rows) != 7 for rows in letters):
        raise ValueError("Each letter must have seven rows")
    widths = [len(rows[0]) for rows in letters]
    if any(width == 0 or any(len(row) != width or set(row) - {".", "#"}
                             for row in rows)
           for rows, width in zip(letters, widths)):
        raise ValueError("Letter rows must have a consistent width and use '.' or '#'")

    spacing = 0.82
    width = (sum(widths) + len(letters) - 1) * spacing
    rng = Random(spec["seed"])
    height_rng = Random(f'height:{spec["seed"]}')
    columns = []
    x_offset = (spacing - width) / 2
    for rows, letter_width in zip(letters, widths):
        for y, row in enumerate(rows):
            for x, cell in enumerate(row):
                if cell == "#":
                    height = height_rng.uniform(0.55, 2.85)
                    phase = rng.random() * math.tau
                    amplitude = min(rng.uniform(0.28, 0.82), height - 0.28, 3.35 - height)
                    speed = rng.uniform(0.004, 0.020)
                    columns.append(COLUMN.pack(
                        x_offset + x * spacing, (y - 3) * spacing,
                        0.74, height, phase, amplitude, speed,
                        5, 179 + int(rng.random() * 58), 184 + int(rng.random() * 59), 0,
                    ))
        x_offset += (letter_width + 1) * spacing

    if not 1 <= len(columns) <= 256:
        raise ValueError("The scene must contain 1–256 columns")
    return columns


def bake_shots(spec):
    shots = []
    for shot in spec["shots"]:
        frames = shot["frames"]
        eye, target, up = shot["eye"], shot["target"], shot["up"]
        easing = EASING.get(shot.get("ease"))
        if (easing is None or not isinstance(frames, int) or not 2 <= frames <= 600
                or len(eye) != 2 or len(target) != 2
                or up not in ([0, 1, 0], [0, 0, -1])
                or any(len(point) != 3 or any(not math.isfinite(v) or abs(v) > 128
                                              for v in point)
                       for point in (*eye, *target))
                or any(position[1] - aim[1] < 0.1 for position, aim in zip(eye, target))
                or (up == [0, 1, 0] and not all(
                    position[2] - aim[2] >= 0.1 for position, aim in zip(eye, target)))):
            raise ValueError("Each shot needs an easing, a valid duration and two downward camera poses")
        shots.append(SHOT.pack(frames, easing, *eye[0], *eye[1], *target[0], *target[1], *up))

    if not 1 <= len(shots) <= 16:
        raise ValueError("The scene must contain 1–16 shots")
    return shots


def bake(spec):
    columns = bake_columns(spec)
    shots = bake_shots(spec)
    settle_begin, settle_end = spec["settle_frames"]
    total_frames = sum(shot["frames"] for shot in spec["shots"])
    if not 0 <= settle_begin < settle_end <= total_frames:
        raise ValueError("The settling interval must fit within the camera track")
    settled_height = spec["settled_height"]
    if not 0.05 <= settled_height <= 16:
        raise ValueError("The settled column height must be between 0.05 and 16")
    data = bytearray(HEADER.size)

    def append(records):
        data.extend(bytes(-len(data) % 16))
        offset = len(data)
        data.extend(b"".join(records))
        return offset

    vertices = append(VERTEX.pack(*vertex) for vertex in VERTICES)
    faces = append(FACE.pack(*face) for face in FACES)
    instances = append(columns)
    camera = append(shots)
    HEADER.pack_into(data, 0, b"OSDI", 4, len(data), vertices, faces,
                     instances, len(columns), camera, len(shots), settle_begin, settle_end, settled_height)
    return data


def main():
    parser = argparse.ArgumentParser(description="Bake the OSDSYS intro scene")
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_bytes(bake(json.loads(args.source.read_text())))


if __name__ == "__main__":
    main()
