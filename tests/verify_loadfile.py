#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the LOADFILE IRX1 identity and ABI."""

from irx import check_module, run


def verify(path):
    check_module(path, 'loadfile', b'TealBios LOADFILE', 0x0101)
    print(f'{path}: LOADFILE identity, ABI, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/LOADFILE.irx'])
