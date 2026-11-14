// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

enum
{
    SIF_REBOOT_ARGUMENT_CAPACITY = 80
};

struct sif_reboot_packet
{
    u32 size;
    u32 destination;
    u32 command;
    u32 option;
    s32 argument_length;
    u32 mode;
    char arguments[SIF_REBOOT_ARGUMENT_CAPACITY];
};

STATIC_ASSERT(sizeof(struct sif_reboot_packet) == 104,
              "SIF reboot packet ABI changed");
