// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// VIF register blocks and the FIFOs that take VIF code streams.
#define EE_VIF0_BASE ((uptr)0x10003800u)
#define EE_VIF1_BASE ((uptr)0x10003c00u)
#define EE_VIF0_FIFO ((uptr)0x10004000u)
#define EE_VIF1_FIFO ((uptr)0x10005000u)

// Register offsets from a VIF base.
enum
{
    EE_VIF_REGISTER_STAT = 0x00,
    EE_VIF_REGISTER_FBRST = 0x10,
    EE_VIF_REGISTER_ERR = 0x20,
    EE_VIF_REGISTER_MARK = 0x30,
};

// FBRST bits.
enum
{
    EE_VIF_FBRST_RESET = 1u << 0,
};

// VIF code commands, in bits 24-31 of a VIF code.
enum ee_vif_command
{
    EE_VIF_NOP = 0x00,
    EE_VIF_STCYCL = 0x01,
    EE_VIF_OFFSET = 0x02,
    EE_VIF_BASE = 0x03,
    EE_VIF_ITOP = 0x04,
    EE_VIF_STMOD = 0x05,
    EE_VIF_MSKPATH3 = 0x06,
    EE_VIF_MARK = 0x07,
    EE_VIF_STMASK = 0x20,
    EE_VIF_STROW = 0x30,
    EE_VIF_STCOL = 0x31,
};

// A VIF code: command in bits 24-31, NUM in bits 16-23, immediate in bits 0-15.
#define EE_VIF_CODE(command, num, immediate) (((u32)(command) << 24) | ((u32)(num) << 16) | (u32)(immediate))

// STCYCL immediate: CL in bits 0-7, WL in bits 8-15.
#define EE_VIF_STCYCL_CL_WL(cycle, write) (((write) << 8) | (cycle))
