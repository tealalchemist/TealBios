// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <ee/hw/addresses.h>
#include <ee/types.h>

enum
{
    GIF_CTRL = EE_GIF_BASE + 0x0000,
    GIF_MODE = EE_GIF_BASE + 0x0010,
    GIF_STAT = EE_GIF_BASE + 0x0020,
    GIF_TAG0 = EE_GIF_BASE + 0x0040,
    GIF_TAG1 = EE_GIF_BASE + 0x0050,
    GIF_TAG2 = EE_GIF_BASE + 0x0060,
    GIF_TAG3 = EE_GIF_BASE + 0x0070,
    GIF_CNT = EE_GIF_BASE + 0x0080,
    GIF_P3CNT = EE_GIF_BASE + 0x0090,
    GIF_P3TAG = EE_GIF_BASE + 0x00a0
};

enum gif_data_format
{
    GIF_FORMAT_PACKED = 0,
    GIF_FORMAT_REGLIST = 1,
    GIF_FORMAT_IMAGE = 2,
    GIF_FORMAT_IMAGE_2 = 3
};

enum gif_packed_register
{
    GIF_REG_PRIM = 0x0,
    GIF_REG_RGBAQ = 0x1,
    GIF_REG_ST = 0x2,
    GIF_REG_UV = 0x3,
    GIF_REG_XYZF2 = 0x4,
    GIF_REG_XYZ2 = 0x5,
    GIF_REG_TEX0_1 = 0x6,
    GIF_REG_TEX0_2 = 0x7,
    GIF_REG_CLAMP_1 = 0x8,
    GIF_REG_CLAMP_2 = 0x9,
    GIF_REG_FOG = 0xa,
    GIF_REG_XYZF3 = 0xc,
    GIF_REG_XYZ3 = 0xd,
    GIF_REG_A_D = 0xe,
    GIF_REG_NOP = 0xf
};

enum
{
    GIF_CTRL_RESET = 1u << 0,
    GIF_CTRL_PAUSE = 1u << 3,
    GIF_MODE_MASK_PATH3 = 1u << 0,
    GIF_MODE_INTERMITTENT = 1u << 2,
    GIF_STAT_OUTPUT_ACTIVE = 1u << 9,
    GIF_STAT_ACTIVE_PATH_SHIFT = 10,
    GIF_STAT_ACTIVE_PATH_MASK = 3u << GIF_STAT_ACTIVE_PATH_SHIFT,
    GIF_STAT_FIFO_COUNT_SHIFT = 24,
    GIF_STAT_FIFO_COUNT_MASK = 31u << GIF_STAT_FIFO_COUNT_SHIFT
};

typedef union gif_tag
{
    qword raw;
    struct
    {
        u64 loops : 15;
        u64 end_of_packet : 1;
        u64 reserved0 : 30;
        u64 use_primitive : 1;
        u64 primitive : 11;
        u64 format : 2;
        u64 register_count : 4;
        u64 registers;
    } bits;
} gif_tag_value;

STATIC_ASSERT(sizeof(gif_tag_value) == 16, "GIF tag size changed");
STATIC_ASSERT(alignof(gif_tag_value) == 16, "GIF tag alignment changed");

static inline qword gif_tag(u32 loops, bool end_of_packet,
                                   bool use_primitive, u32 primitive,
                                   enum gif_data_format format,
                                   u32 register_count, u64 registers)
{
    qword value;
    value.low = ((u64)loops & 0x7fff)
              | ((u64)end_of_packet << 15)
              | ((u64)use_primitive << 46)
              | (((u64)primitive & 0x7ff) << 47)
              | (((u64)format & 3) << 58)
              | (((u64)register_count & 15) << 60);
    value.high = registers;
    return value;
}

static inline qword gif_ad(u64 value, u8 register_id)
{
    qword result =
    {
        .low = value,
        .high = register_id,
    };

    return result;
}
