#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the replacement TIMEMANP/TIMEMANI IRX1 modules."""

import struct

from irx import check_module, run

TIMER2 = (0xbf801120, 0x01, 16, 8)
TIMER5 = (0xbf8014a0, 0x01, 32, 256)
TIMER4 = (0xbf801490, 0x01, 32, 256)
TIMER3 = (0xbf801480, 0x05, 32, 1)
TIMER0 = (0xbf801100, 0x0b, 16, 1)
TIMER1 = (0xbf801110, 0x0d, 16, 1)


def descriptor(values):
    address, sources, width, prescale = values
    return struct.pack('<IBBHb3B', address, sources, width, prescale, 0, 0, 0, 0)


def verify(path):
    primary = path.name.upper().startswith('TIMEMANP')
    kind = 'TIMEMANP' if primary else 'TIMEMANI'
    module, exports = check_module(path, kind.lower(), f'TealBios {kind}'.encode(), 0x0101)

    slots = exports['timrman@0101']
    assert slots[1] == slots[2], 'Reserved slots must share the zero stub'

    if primary:
        expected_table = b''.join(descriptor(item) for item in (TIMER2, TIMER0, TIMER1))
        expected_table += bytes(12) * 3
    else:
        expected_table = b''.join(descriptor(item)
                                  for item in (TIMER2, TIMER5, TIMER4, TIMER3, TIMER0, TIMER1))
    assert expected_table in module.allocated(), 'hardware timer descriptor table differs'
    print(f'{path}: {kind} identity, ABI, timer map, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/TIMEMANP.irx', 'build/debug/modules/TIMEMANI.irx'])
