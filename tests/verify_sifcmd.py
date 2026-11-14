#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the replacement SIFCMD IRX1 identity and generated ABI tables."""

from irx import check_module, run


def verify(path):
    check_module(path, 'sifcmd', b'TealBios SIFCMD', 0x0101)
    print(f'{path}: SIFCMD identity, ABI, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/SIFCMD.irx'])
