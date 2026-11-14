#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the replacement SYSCLIB's identity and two exported ABIs."""

from irx import check_module, run


def verify(path):
    module, exports = check_module(path, 'sysclib', b'System_C_lib', 0x0101)

    sysclib = exports['sysclib@0101']
    stdio = exports['stdio@0101']
    assert sysclib[0] == module.entry
    assert sysclib[2] == sysclib[3] == sysclib[39]
    assert sysclib[25] == sysclib[21]
    assert sysclib[32] == sysclib[26]
    assert len(set(stdio)) == 1
    print(f'{path}: SYSCLIB identity, sysclib and stdio placeholder ABIs, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/SYSCLIB.irx'])
