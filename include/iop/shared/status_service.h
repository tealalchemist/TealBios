// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

enum
{
    // The largest request a control function receives.
    OSD_STATUS_REQUEST_LIMIT = 128,
};

// control receives every request but OSD_STATUS_SET_DESTINATION: size bytes
// of words, at least 4. Its answer goes back as one word.
bool osd_status_start(u32 service, u32 interval_us,
                      bool (*sample)(u32 *first, u32 *second),
                      u32 (*control)(int function, const u32 *words, u32 size));
