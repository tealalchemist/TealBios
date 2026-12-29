// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <ee/kernel/syscall.h>

s32 kernel_reset_ee(u32 mask);

// Acknowledges pending INTC lines and toggles enabled ones, except the lines
// in keep.
void kernel_reset_interrupts(u32 keep);

void kernel_reset_vif0();
void kernel_reset_vif1();
void kernel_reset_vu0();
void kernel_reset_vu1();
bool kernel_reset_ipu();
