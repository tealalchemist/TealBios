#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the MCMAN IRX1 identity and library ABI."""

import struct

from irx import check_module, run


def verify(path):
    module, exports = check_module(path, 'mcman', b'TealBios MCMAN', 0x0101)

    export = struct.pack('<IIHH8s', 0x41c00000, 0, 0x0101, 0, b'mcman')
    assert module.text.startswith(export), 'MCMAN export table must begin .text'
    slots = exports['mcman@0101']
    assert slots[0] == slots[4]
    print(f'{path}: MCMAN identity, ABI, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/MCMAN.irx'])
