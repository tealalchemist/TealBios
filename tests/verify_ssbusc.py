#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the replacement SSBUSC IRX1 identity, ABI, and MMIO map."""

import struct

from irx import check_module, run

REGISTER4 = (
    0xbf801008, 0xbf80100c, 0xbf801010, 0,
    0xbf801014, 0xbf801018, 0, 0,
    0xbf80101c, 0xbf801414, 0xbf801418, 0xbf80141c, 0xbf801420,
)
REGISTER6 = (
    0xbf801000, 0xbf801400, 0, 0,
    0xbf801404, 0xbf801408, 0, 0,
    0xbf801004, 0xbf80140c, 0, 0xbf801410, 0,
)


def verify(path):
    module, exports = check_module(path, 'ssbusc', b'TealBios SSBUSC', 0x0101)

    slots = exports['ssbusc@0101']
    assert slots[1] == slots[3], 'Reserved slots must share the zero stub'
    allocated = module.allocated()
    assert struct.pack('<13I', *REGISTER4) in allocated
    assert struct.pack('<13I', *REGISTER6) in allocated
    print(f'{path}: SSBUSC identity, ABI, MMIO map, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/SSBUSC.irx'])
