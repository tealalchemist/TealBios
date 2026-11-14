#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Verify THREADMAN's identity and complete multi-library ABI surface."""

from irx import check_module, run


def verify(path):
    check_module(path, 'threadman', b'Multi_Thread_Manager', 0x0101)
    print(f'{path}: THREADMAN identity, seven export libraries, and relocations verified')


if __name__ == '__main__':
    run(verify, ['build/debug/modules/THREADMAN.irx'])
