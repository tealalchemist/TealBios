#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the CDVDFSV IRX1 identity, ABI, and RPC service IDs."""

from irx import check_module, run


def verify(path):
    module, _ = check_module(path, 'cdvdfsv', b'TealBios CDVDFSV', 0x0104)

    low_halves = {word & 0xffff for word in module.text_words()}
    for service_low in (0x8000, 0x0592, 0x0593, 0x0595, 0x059a):
        assert service_low in low_halves, f'Service ID low half {service_low:#06x} is missing'
    assert b'RPC services ready\0' in module.contents('.rodata')
    print(f'{path}: CDVDFSV identity, ABI, service IDs, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/CDVDFSV.irx'])
