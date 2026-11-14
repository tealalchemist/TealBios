// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>

struct iop_module_identity
{
    const char *name;
    unsigned short version;
};

STATIC_ASSERT(sizeof(struct iop_module_identity) == 8,
              "IRX identity ABI changed");

enum iop_module_result
{
    IOP_MODULE_RESIDENT = 0,
    IOP_MODULE_NON_RESIDENT = 1,
    IOP_MODULE_REMOVABLE = 2,
};
