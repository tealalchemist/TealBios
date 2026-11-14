// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

enum iop_exception
{
    IOP_EXCEPTION_INTERRUPT = 0,
    IOP_EXCEPTION_TLB_MODIFICATION = 1,
    IOP_EXCEPTION_TLB_LOAD = 2,
    IOP_EXCEPTION_TLB_STORE = 3,
    IOP_EXCEPTION_ADDRESS_LOAD = 4,
    IOP_EXCEPTION_ADDRESS_STORE = 5,
    IOP_EXCEPTION_BUS_INSTRUCTION = 6,
    IOP_EXCEPTION_BUS_DATA = 7,
    IOP_EXCEPTION_SYSCALL = 8,
    IOP_EXCEPTION_BREAKPOINT = 9,
    IOP_EXCEPTION_RESERVED_INSTRUCTION = 10,
    IOP_EXCEPTION_COPROCESSOR = 11,
    IOP_EXCEPTION_OVERFLOW = 12,
    IOP_EXCEPTION_RESERVED_13 = 13,
    IOP_EXCEPTION_RESERVED_14 = 14,
    IOP_EXCEPTION_HARDWARE_DEBUG = 15,
};

struct iop_exception_handler
{
    struct iop_exception_handler *next;
    int information;
    u32 code[];
};

void *iop_get_exception_handlers_table();
int iop_register_exception_handler(int exception,
                                   struct iop_exception_handler *handler);
int iop_register_priority_exception_handler(
    int exception, int priority, struct iop_exception_handler *handler);
int iop_register_default_exception_handler(
    struct iop_exception_handler *handler);
int iop_release_exception_handler(int exception,
                                  struct iop_exception_handler *handler);
int iop_release_default_exception_handler(
    struct iop_exception_handler *handler);
