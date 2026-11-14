#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify ADDDRV's IRX1 imports and expansion-ROM configuration contract."""

from irx import check_module, run


def verify(path):
    module, _ = check_module(path, 'adddrv', b'TealBios ADDDRV', 0x0100)

    words = module.text_words()
    assert 0x3c05be00 in words, 'Expansion ROM address 0xbe000000 is missing'
    assert 0x3c050018 in words
    assert 0x34a5344f in words or 0x24a5344f in words, 'SSBUSC timing value is missing'
    assert b'ADDDRV: volume 1 registration failed (%d)\n\0' in module.contents('.rodata')
    print(f'{path}: ADDDRV identity, ABI, constants, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/ADDDRV.irx'])
