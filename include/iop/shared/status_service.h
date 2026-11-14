// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

bool osd_status_start(u32 service, u32 interval_us,
                      bool (*sample)(u32 *first, u32 *second),
                      u32 (*control)(int function, u32 input));
