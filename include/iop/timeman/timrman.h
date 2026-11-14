// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

struct iop_timer_descriptor
{
    uptr address;
    u8 sources;
    u8 width;
    u16 maximum_prescale;
    s8 users;
    u8 reserved[3];
};

struct iop_timer_descriptor *iop_get_timers_table();
int iop_allocate_hardware_timer(int source, int width, int prescale);
int iop_reference_hardware_timer(int source, int width, int mode,
                                 int mode_mask);
int iop_free_hardware_timer(int timer_id);
void iop_set_timer_mode(int timer_id, int mode);
u32 iop_get_timer_status(int timer_id);
void iop_set_timer_counter(int timer_id, u32 count);
u32 iop_get_timer_counter(int timer_id);
void iop_set_timer_compare(int timer_id, u32 compare);
u32 iop_get_timer_compare(int timer_id);
void iop_set_timer_hold_mode(int hold, int mode);
u32 iop_get_timer_hold_mode(int hold);
u32 iop_get_timer_hold_register(int hold);
int iop_get_hardware_timer_interrupt(int timer_id);
