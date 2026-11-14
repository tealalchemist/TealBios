#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify IOMAN's IRX1 identity and export ABI."""

import struct

from irx import check_module, run


def verify(path):
    module, exports = check_module(path, 'ioman', b'TealBios IOMAN', 0x0101)

    export = struct.pack('<IIHH8s', 0x41c00000, 0, 0x0102, 0, b'ioman')
    assert module.text.startswith(export), 'IOMAN 1.2 export table must begin .text'
    slots = exports['ioman@0102']
    assert slots[1] == slots[2] == slots[3] == slots[19]
    assert slots[19] == slots[22] == slots[23] == slots[24]
    assert len(set(slots[4:19])) == 15
    assert slots[20] != slots[21]
    print(f'{path}: IOMAN identity, ABI, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/IOMAN.irx'])
