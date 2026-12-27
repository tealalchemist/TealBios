#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Bakes the OSDSYS icons: small 3D shapes built from cubes, one per '#'."""

import argparse
import json
from pathlib import Path
import re
import struct


# Magic, version, file size, icon count.
HEADER = struct.Struct("<4s3I")
# NUL-padded name, width, height, depth, reserved, offset of the packed rows.
ENTRY = struct.Struct("<16s4BI")
MAGIC = b"OSDV"
VERSION = 1

NAME = re.compile(r"[a-z0-9_]{1,15}")
MAXIMUM_ICONS = 64
MAXIMUM_SIDE = 32
MAXIMUM_DEPTH = 8


def pack_rows(rows):
    """Packs each row into whole bytes, leftmost cell in the top bit."""
    data = bytearray()
    for row in rows:
        row_bytes = bytearray((len(row) + 7) // 8)
        for column, cell in enumerate(row):
            if cell == "#":
                row_bytes[column // 8] |= 0x80 >> (column % 8)
        data.extend(row_bytes)
    return bytes(data)


def check_icon(name, icon):
    if not NAME.fullmatch(name):
        raise ValueError(f"Icon name {name!r} must be 1–15 of a–z, 0–9 and _")
    rows = icon.get("rows")
    depth = icon.get("depth")
    if not isinstance(rows, list) or not 1 <= len(rows) <= MAXIMUM_SIDE:
        raise ValueError(f"Icon {name!r} needs 1–{MAXIMUM_SIDE} rows")
    if any(not isinstance(row, str) for row in rows):
        raise ValueError(f"Icon {name!r} rows must be strings")
    width = len(rows[0])
    if not 1 <= width <= MAXIMUM_SIDE or any(len(row) != width for row in rows):
        raise ValueError(f"Icon {name!r} rows must share a width of 1–{MAXIMUM_SIDE}")
    if any(set(row) - {".", "#"} for row in rows):
        raise ValueError(f"Icon {name!r} rows may only use '.' and '#'")
    if "#" not in "".join(rows):
        raise ValueError(f"Icon {name!r} is empty")
    if not isinstance(depth, int) or not 1 <= depth <= MAXIMUM_DEPTH:
        raise ValueError(f"Icon {name!r} depth must be 1–{MAXIMUM_DEPTH}")
    return rows, width, depth


def bake(spec):
    icons = spec.get("icons")
    if not isinstance(icons, dict) or not 1 <= len(icons) <= MAXIMUM_ICONS:
        raise ValueError(f"There must be 1–{MAXIMUM_ICONS} icons")

    table_end = HEADER.size + ENTRY.size * len(icons)
    entries = bytearray()
    rows_data = bytearray()
    for name, icon in icons.items():
        rows, width, depth = check_icon(name, icon)
        offset = table_end + len(rows_data)
        entries.extend(ENTRY.pack(name.encode(), width, len(rows), depth, 0, offset))
        rows_data.extend(pack_rows(rows))

    data = bytearray(HEADER.size) + entries + rows_data
    data.extend(bytes(-len(data) % 16))
    HEADER.pack_into(data, 0, MAGIC, VERSION, len(data), len(icons))
    return bytes(data)


def load(path):
    """Reads icons.json, refusing repeated icon names."""
    def unique(pairs):
        names = [name for name, _ in pairs]
        repeated = sorted({name for name in names if names.count(name) > 1})
        if repeated:
            raise ValueError(f"Icon names repeat: {', '.join(repeated)}")
        return dict(pairs)

    return json.loads(path.read_text(), object_pairs_hook=unique)


def main():
    parser = argparse.ArgumentParser(description="Bake the OSDSYS icons")
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_bytes(bake(load(args.source)))


if __name__ == "__main__":
    main()
