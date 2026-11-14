#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the SIFINIT IRX1 ABI and boot-mode constants."""

from irx import check_module, run


def verify(path):
    module, _ = check_module(path, 'sifinit', b'TealBios SIFINIT', 0x0100)

    words = module.text_words()
    assert 0x24040003 in words, 'Boot mode 3 check is missing'
    assert 0x24040001 in words, 'DECI1 boot mode check is missing'
    assert b'TealBios: skip SIF init\n\0' in module.contents('.rodata')
    print(f'{path}: SIFINIT identity, ABI, constants, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/SIFINIT.irx'])
