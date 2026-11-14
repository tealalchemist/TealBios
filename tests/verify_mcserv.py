#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the read-only MCSERV IRX1 identity and ABI."""

from irx import check_module, run


def verify(path):
    check_module(path, 'mcserv', b'TealBios MCSERV', 0x0101)
    print(f'{path}: MCSERV identity, ABI, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/MCSERV.irx'])
