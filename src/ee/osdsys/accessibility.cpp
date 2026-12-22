// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/accessibility.hpp>

#include <ee/osdsys/font.hpp>
#include <ipc/osd_status.h>

static bool g_reduced_motion;
static bool g_high_contrast;

void SetOsdAccessibility(u32 options)
{
    g_reduced_motion = (options & OSD_SETTING_REDUCED_MOTION) != 0;
    g_high_contrast = (options & OSD_SETTING_HIGH_CONTRAST) != 0;
    FontSetHighContrast(g_high_contrast);
}

bool OsdReducedMotion()
{
    return g_reduced_motion;
}

bool OsdHighContrast()
{
    return g_high_contrast;
}

float OsdApproach(float position, float target, float rate)
{
    if (g_reduced_motion)
    {
        return target;
    }

    return position + (target - position) * rate;
}
