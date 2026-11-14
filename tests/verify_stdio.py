#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify STDIO's IRX1 ABI and formatting constants."""

import struct

from irx import check_module, run


def verify(path):
    module, exports = check_module(path, 'stdio', b'Stdio', 0x0101)

    export = struct.pack('<IIHH8s', 0x41c00000, 0, 0x0102, 0, b'stdio')
    assert module.text.index(export) != 0, 'Export table must follow module entry code'
    slots = exports['stdio@0102']
    assert slots[2] == slots[3], 'Reserved exports must share a return-only stub'

    rodata = module.contents('.rodata')
    for value in (b'<NULL>\0', b'\r\n\0', b'        \0', b'\x08 \x08\0'):
        assert value in rodata
    print(f'{path}: STDIO identity, ABI, constants, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/STDIO.irx'])
