#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the minimal PADMAN IRX1 identity, ABI, and RPC service IDs."""

from irx import check_module, run


def verify(path):
    module, _ = check_module(path, 'padman', b'TealBios PADMAN', 0x0114)

    low_halves = {word & 0xffff for word in module.text_words()}
    for service_low in (0x010f, 0x011f):
        assert service_low in low_halves, f'Service ID low half {service_low:#06x} is missing'
    rodata = module.contents('.rodata')
    assert b'TealBios PADMAN RPC services ready\n\0' in rodata
    assert b'TealBios PADMAN port %d opened\n\0' in rodata
    print(f'{path}: PADMAN identity, ABI, service IDs, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/PADMAN.irx'])
