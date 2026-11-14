#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the replacement HEAPLIB IRX identity and ABI."""

from irx import check_module, run


def verify(path):
    module, exports = check_module(path, 'heaplib', b'Heap_lib', 0x0101)

    slots = exports['heaplib@0101']
    assert slots[0] == module.entry
    assert slots[1] == slots[2] == slots[3] == slots[9] == slots[10]
    assert slots[9] == slots[16] == slots[17]
    print(f'{path}: HEAPLIB identity, 18 exports, imports, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/HEAPLIB.irx'])
