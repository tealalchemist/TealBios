#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify the MODLOAD IRX1 identity, ABI, and supported entry points."""

import struct

from irx import check_module, run


def verify(path):
    module, exports = check_module(path, 'modload', b'TealBios MODLOAD', 0x0209)

    export = struct.pack('<IIHH8s', 0x41c00000, 0, 0x0101, 0, b'modload')
    assert module.text.startswith(export), 'MODLOAD 1.1 export table must begin .text'
    slots = exports['modload@0101']
    assert slots[6] != slots[7]
    assert slots[4] != slots[3], 'ReBootStart must not be stubbed'
    assert slots[11] == slots[3], 'KELF loading must remain explicitly unsupported'
    assert slots[15] != slots[3], 'boot-device check must remain permissive'
    print(f'{path}: MODLOAD identity, ABI, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/MODLOAD.irx'])
