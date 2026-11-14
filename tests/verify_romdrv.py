#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify ROMDRV's IRX1 ABI and IOMAN device descriptor."""

import struct

from irx import check_module, run


def verify(path):
    module, exports = check_module(path, 'romdrv', b'TealBios ROMDRV', 0x0100)

    export = struct.pack('<IIHH8s', 0x41c00000, 0, 0x0201, 0, b'romdrv')
    assert module.text.startswith(export), 'ROMDRV 2.1 export table must begin .text'
    slots = exports['romdrv@0201']
    assert slots[1] == slots[2] == slots[3]
    assert len({slots[0], slots[1], slots[4], slots[5]}) == 4

    rodata = module.contents('.rodata')
    assert b'RESET\0' in rodata and b'ROMDIR\0' in rodata
    rom_name = module.address_of('.rodata', b'rom\0')
    description = module.address_of('.rodata', b'TealBios ROM\0')
    device_prefix = struct.pack('<4I', rom_name, 0x10, 1, description)
    module_data = module.contents('.data')
    device_offset = module_data.index(device_prefix)
    operations, = struct.unpack_from('<I', module_data, device_offset + 16)
    operation_slots = struct.unpack('<17I', module.loaded(operations)[:17 * 4])
    assert all(operation_slots), 'All IOMAN operations require callbacks'
    assert len(set(operation_slots[8:])) == 1, 'Unsupported operations share one no-op callback'

    words = module.text_words()
    assert 0x3c04bfc0 in words and 0x3c05bfc4 in words
    print(f'{path}: ROMDRV identity, ABI, IOMAN driver, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/ROMDRV.irx'])
