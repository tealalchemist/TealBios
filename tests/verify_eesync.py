#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the EESYNC IRX1 ABI and boot-handshake constants."""

import struct

from irx import check_module, run


def verify(path):
    module, _ = check_module(path, 'eesync', b'TealBios EESYNC', 0x0100)

    export = struct.pack('<IIHH8s', 0x41c00000, 0, 0x0101, 0, b'eesync')
    assert module.text.startswith(export), 'EESYNC 1.1 export table must begin .text'

    words = module.text_words()
    assert 0x24040003 in words, 'QueryBootMode must request mode 3'
    assert 0x24050002 in words, 'Post-boot callback priority must be 2'
    assert 0x3c040004 in words, 'Callback must pass SIF flag 0x00040000'
    print(f'{path}: EESYNC identity, ABI, constants, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/EESYNC.irx'])
