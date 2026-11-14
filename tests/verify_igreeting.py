#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the IGREETING IRX1 identity, ABI, and greeting payload."""

from irx import check_module, run


def verify(path):
    module, _ = check_module(path, 'igreeting', b'tealbios_igreeting', 0x0100)

    assert b'TealBios IOP greeting\n\0' in module.contents('.rodata')
    print(f'{path}: IRX1 identity, ABI, payload, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/IGREETING.irx'])
