// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

struct iop_event_flag_parameters
{
    u32 attributes;
    u32 option;
    u32 bits;
};

struct iop_event_flag_status
{
    u32 attributes;
    u32 option;
    u32 initial_bits;
    u32 current_bits;
    int waiting_threads;
    int reserved[2];
};

enum
{
    // Event flag attribute: more than one thread may wait at once.
    IOP_EVENT_MULTIPLE_WAITERS = 0x02,

    // Wait modes: all bits or any bit, and whether a satisfied wait clears
    // the flag.
    IOP_EVENT_WAIT_AND = 0x00,
    IOP_EVENT_WAIT_OR = 0x01,
    IOP_EVENT_WAIT_CLEAR = 0x10,
};

int iop_create_event_flag(struct iop_event_flag_parameters *parameters);
int iop_delete_event_flag(int event_flag);
int iop_set_event_flag(int event_flag, u32 bits);
int iop_set_event_flag_interrupt(int event_flag, u32 bits);
int iop_clear_event_flag(int event_flag, u32 bits);
int iop_clear_event_flag_interrupt(int event_flag, u32 bits);
int iop_wait_event_flag(int event_flag, u32 bits, int mode,
                        u32 *result_bits);
int iop_poll_event_flag(int event_flag, u32 bits, int mode,
                        u32 *result_bits);
int iop_reference_event_flag_status(int event_flag,
                                    struct iop_event_flag_status *status);
int iop_reference_event_flag_status_interrupt(
    int event_flag, struct iop_event_flag_status *status);
