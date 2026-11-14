// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <ee/types.h>

EXTERN_C_BEGIN

void gif_path3_reset();
void gif_path3_wait_idle();
void gif_path3_submit(const qword *packet, usize count);

EXTERN_C_END
