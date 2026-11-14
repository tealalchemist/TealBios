// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// SCPH-39001 INTRMANI uses a 152-byte scheduler frame with GPR slots
// at four times their architectural numbers. INTRMAN and THREADMAN
// exchange a pointer to this frame when switching contexts. PS2SDK's
// IOP_RegFrame uses the same GPR ordering for its debugger, with a
// different control-register tail after HI/LO.
struct register_context
{
    u32 reserved0;
    u32 at;
    u32 v0;
    u32 v1;
    u32 a0;
    u32 a1;
    u32 a2;
    u32 a3;
    u32 t0;
    u32 t1;
    u32 t2;
    u32 t3;
    u32 t4;
    u32 t5;
    u32 t6;
    u32 t7;
    u32 s0;
    u32 s1;
    u32 s2;
    u32 s3;
    u32 s4;
    u32 s5;
    u32 s6;
    u32 s7;
    u32 t8;
    u32 t9;
    u32 reserved1;
    u32 reserved2;
    u32 global_pointer;
    u32 stack_pointer;
    u32 frame_pointer;
    u32 return_address;
    u32 hi;
    u32 lo;
    u32 status;
    u32 program_counter;
    u32 interrupt_control;
    u32 reserved3;
};
