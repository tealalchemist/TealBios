#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify REBOOT's IRX1 identity, ABI, and command contract."""

from irx import check_module, run


def verify(path):
    module, _ = check_module(path, 'reboot', b'TealBios REBOOT', 0x0101)

    low_halves = {word & 0xffff for word in module.text_words()}
    assert 0x0003 in low_halves
    assert 0x1538 in low_halves
    assert b'TealBios REBOOT service ready\n\0' in module.contents('.rodata')
    print(f'{path}: REBOOT identity, ABI, command, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/REBOOT.irx'])
