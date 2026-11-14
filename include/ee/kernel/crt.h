// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// Video modes accepted by the SetGsCrt syscall.
enum gs_crt_mode
{
    // NTSC or PAL, chosen from the console's video output setting.
    GS_CRT_MODE_AUTO = 0x00,
    // The console region's default; NTSC on SCPH-39001.
    GS_CRT_MODE_REGION_DEFAULT = 0x01,

    GS_CRT_MODE_NTSC = 0x02,
    GS_CRT_MODE_PAL = 0x03,

    GS_CRT_MODE_VGA_640X480_60 = 0x1a,
    GS_CRT_MODE_VGA_640X480_72 = 0x1b,
    GS_CRT_MODE_VGA_640X480_75 = 0x1c,
    GS_CRT_MODE_VGA_640X480_85 = 0x1d,
    GS_CRT_MODE_VGA_800X600_56 = 0x2a,
    GS_CRT_MODE_VGA_800X600_60 = 0x2b,
    GS_CRT_MODE_VGA_800X600_72 = 0x2c,
    GS_CRT_MODE_VGA_800X600_75 = 0x2d,
    GS_CRT_MODE_VGA_800X600_85 = 0x2e,
    GS_CRT_MODE_VGA_1024X768_60 = 0x3b,
    GS_CRT_MODE_VGA_1024X768_70 = 0x3c,
    GS_CRT_MODE_VGA_1024X768_75 = 0x3d,
    GS_CRT_MODE_VGA_1024X768_85 = 0x3e,
    GS_CRT_MODE_VGA_1280X1024_60 = 0x4a,
    GS_CRT_MODE_VGA_1280X1024_75 = 0x4b,

    GS_CRT_MODE_DTV_480P = 0x50,
    GS_CRT_MODE_DTV_1080I = 0x51,
    GS_CRT_MODE_DTV_720P = 0x52,

    // NTSC and PAL timing without resetting the PCRTC through SMODE1.
    GS_CRT_MODE_NTSC_TIMING_ONLY = 0x72,
    GS_CRT_MODE_PAL_TIMING_ONLY = 0x73,

    GS_CRT_MODE_DVD_NTSC = 0x82,
    GS_CRT_MODE_DVD_PAL = 0x83,

    GS_CRT_MODE_DTV_480P_ALTERNATE = 0xd0,
};

enum
{
    // Subtracting this from a timing-only mode gives its NTSC or PAL mode.
    GS_CRT_MODE_TIMING_ONLY_OFFSET = GS_CRT_MODE_NTSC_TIMING_ONLY - GS_CRT_MODE_NTSC,
};
