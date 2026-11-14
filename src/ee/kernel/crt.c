// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/bit.h>
#include <common/compiler.h>
#include <ee/hw/addresses.h>
#include <ee/hw/gs.h>
#include <ee/hw/cop0.h>
#include <ee/hw/mmio.h>
#include <ee/kernel/crt.h>

enum crt_family
{
    CRT_BROADCAST,
    CRT_VGA,
    CRT_DTV,
    CRT_DVD
};

enum
{
    GS_REVISION_EARLY = 0x19,
    // 2.5 ms of the 294.912 MHz CPU cycle counter.
    CRT_PLL_SETTLE_CYCLES = 294912000u / 400u,
    // Offsets for GS revision 0x19.
    EARLY_OFFSET_X_ADJUSTMENT = 25,
    EARLY_MODE_X = -4,
    EARLY_1080I_FINE_X = -2
};

// NTSC's SMODE1, also the base clock VGA modes start from.
#define SMODE1_NTSC 0x0740814504ull

struct crt_timing
{
    u64 smode1;
    u64 synch1;
    u64 synch1_early;
    u64 syncv;
    u32 synch2;
    u32 synch2_early;
    u16 mode;
    u8 srfsh;
    u8 family;
};

// GS register values observed in the SCPH-39001 ROM. The early variants
// apply to GS revision 0x19 and use different horizontal sync positions.
static const struct crt_timing crt_timings[] =
{
    // NTSC
    {
        .smode1 = SMODE1_NTSC,
        .synch1 = 0x7f5b61f06f040ull,
        .synch1_early = 0x0000000000000ull,
        .syncv = 0x0c7800601a01801ull,
        .synch2 = 0x33a4d8,
        .synch2_early = 0x000000,
        .mode = GS_CRT_MODE_NTSC,
        .srfsh = 8,
        .family = CRT_BROADCAST,
    },
    // PAL
    {
        .smode1 = 0x0740816504ull,
        .synch1 = 0x7f5c21fc83030ull,
        .synch1_early = 0x0000000000000ull,
        .syncv = 0x0a9000502101401ull,
        .synch2 = 0x3484bc,
        .synch2_early = 0x000000,
        .mode = GS_CRT_MODE_PAL,
        .srfsh = 8,
        .family = CRT_BROADCAST,
    },
    // 640x480 at 60 Hz
    {
        .smode1 = 0x134040047aull,
        .synch1 = 0x602603002a82bull,
        .synch1_early = 0x602603002882full,
        .syncv = 0x04780000210000aull,
        .synch2 = 0x17aa0b,
        .synch2_early = 0x178a0f,
        .mode = GS_CRT_MODE_VGA_640X480_60,
        .srfsh = 4,
        .family = CRT_VGA,
    },
    // 640x480 at 72 Hz
    {
        .smode1 = 0x13404004e3ull,
        .synch1 = 0x282f01407a83bull,
        .synch1_early = 0x282f01407883full,
        .syncv = 0x067800001c00009ull,
        .synch2 = 0x1829fb,
        .synch2_early = 0x1809ff,
        .mode = GS_CRT_MODE_VGA_640X480_72,
        .srfsh = 4,
        .family = CRT_VGA,
    },
    // 640x480 at 75 Hz
    {
        .smode1 = 0x13404004e3ull,
        .synch1 = 0x402c82007282bull,
        .synch1_early = 0x402c82007082full,
        .syncv = 0x067800001000001ull,
        .synch2 = 0x18e9e3,
        .synch2_early = 0x18c9e7,
        .mode = GS_CRT_MODE_VGA_640X480_75,
        .srfsh = 4,
        .family = CRT_VGA,
    },
    // 640x480 at 85 Hz
    {
        .smode1 = 0x1340400083ull,
        .synch1 = 0x382d01c04a87bull,
        .synch1_early = 0x382d01c04887full,
        .syncv = 0x067800001900001ull,
        .synch2 = 0x162a3b,
        .synch2_early = 0x160a3f,
        .mode = GS_CRT_MODE_VGA_640X480_85,
        .srfsh = 4,
        .family = CRT_VGA,
    },
    // 800x600 at 56 Hz
    {
        .smode1 = 0x1340400083ull,
        .synch1 = 0x483702407a83bull,
        .synch1_early = 0x483702407883full,
        .syncv = 0x049600001600001ull,
        .synch2 = 0x1e2a7b,
        .synch2_early = 0x1e0a7f,
        .mode = GS_CRT_MODE_VGA_800X600_56,
        .srfsh = 4,
        .family = CRT_VGA,
    },
    // 800x600 at 60 Hz
    {
        .smode1 = 0x134040063eull,
        .synch1 = 0x803204005285bull,
        .synch1_early = 0x803204005085full,
        .syncv = 0x089600001700001ull,
        .synch2 = 0x1e2a7b,
        .synch2_early = 0x1e0a7f,
        .mode = GS_CRT_MODE_VGA_800X600_60,
        .srfsh = 4,
        .family = CRT_VGA,
    },
    // 800x600 at 72 Hz
    {
        .smode1 = 0x1340400655ull,
        .synch1 = 0x783203c03a87bull,
        .synch1_early = 0x783203c03887full,
        .syncv = 0x0c9600001700025ull,
        .synch2 = 0x1caaab,
        .synch2_early = 0x1c8aaf,
        .mode = GS_CRT_MODE_VGA_800X600_72,
        .srfsh = 4,
        .family = CRT_VGA,
    },
    // 800x600 at 75 Hz
    {
        .smode1 = 0x1340400563ull,
        .synch1 = 0x503802809a82bull,
        .synch1_early = 0x503802809882full,
        .syncv = 0x069600001500001ull,
        .synch2 = 0x1faa4b,
        .synch2_early = 0x1f8a4f,
        .mode = GS_CRT_MODE_VGA_800X600_75,
        .srfsh = 4,
        .family = CRT_VGA,
    },
    // 800x600 at 85 Hz
    {
        .smode1 = 0x13404000cbull,
        .synch1 = 0x403982009284bull,
        .synch1_early = 0x403982009084full,
        .syncv = 0x069600001b00001ull,
        .synch2 = 0x1e6a73,
        .synch2_early = 0x1e4a77,
        .mode = GS_CRT_MODE_VGA_800X600_85,
        .srfsh = 2,
        .family = CRT_VGA,
    },
    // 1024x768 at 60 Hz
    {
        .smode1 = 0x13404000ebull,
        .synch1 = 0x884304409a83bull,
        .synch1_early = 0x884304409883full,
        .syncv = 0x0cc000001d00003ull,
        .synch2 = 0x282afb,
        .synch2_early = 0x280aff,
        .mode = GS_CRT_MODE_VGA_1024X768_60,
        .srfsh = 4,
        .family = CRT_VGA,
    },
    // 1024x768 at 70 Hz
    {
        .smode1 = 0x134020061eull,
        .synch1 = 0x4421022042823ull,
        .synch1_early = 0x4421022040827ull,
        .syncv = 0x0cc000001d00003ull,
        .synch2 = 0x13a98b,
        .synch2_early = 0x13898f,
        .mode = GS_CRT_MODE_VGA_1024X768_70,
        .srfsh = 2,
        .family = CRT_VGA,
    },
    // 1024x768 at 75 Hz
    {
        .smode1 = 0x134020051bull,
        .synch1 = 0x302301805281bull,
        .synch1_early = 0x302301805081bull,
        .syncv = 0x06c000001c00001ull,
        .synch2 = 0x13a98b,
        .synch2_early = 0x13a98f,
        .mode = GS_CRT_MODE_VGA_1024X768_75,
        .srfsh = 2,
        .family = CRT_VGA,
    },
    // 1024x768 at 85 Hz
    {
        .smode1 = 0x1340200039ull,
        .synch1 = 0x302501806283bull,
        .synch1_early = 0x302501806083full,
        .syncv = 0x06c000002400001ull,
        .synch2 = 0x13a98b,
        .synch2_early = 0x13898f,
        .mode = GS_CRT_MODE_VGA_1024X768_85,
        .srfsh = 2,
        .family = CRT_VGA,
    },
    // 1280x1024 at 60 Hz
    {
        .smode1 = 0x1340200041ull,
        .synch1 = 0x382dc1c07683bull,
        .synch1_early = 0x382dc1c07483full,
        .syncv = 0x070000002600001ull,
        .synch2 = 0x1889ef,
        .synch2_early = 0x1869f3,
        .mode = GS_CRT_MODE_VGA_1280X1024_60,
        .srfsh = 2,
        .family = CRT_VGA,
    },
    // 1280x1024 at 75 Hz
    {
        .smode1 = 0x1340200051ull,
        .synch1 = 0x482bc2407681bull,
        .synch1_early = 0x482bc2407481full,
        .syncv = 0x070000002600001ull,
        .synch2 = 0x1989cf,
        .synch2_early = 0x1969d3,
        .mode = GS_CRT_MODE_VGA_1280X1024_75,
        .srfsh = 2,
        .family = CRT_VGA,
    },
    // 480p
    {
        .smode1 = 0x1740410504ull,
        .synch1 = 0x402da2003482bull,
        .synch1_early = 0x402da2003282full,
        .syncv = 0x0c7800001e00009ull,
        .synch2 = 0x197a71,
        .synch2_early = 0x195a75,
        .mode = GS_CRT_MODE_DTV_480P,
        .srfsh = 4,
        .family = CRT_DTV,
    },
    // 1080i
    {
        .smode1 = 0x03402004b2ull,
        .synch1 = 0x344200b043829ull,
        .synch1_early = 0x344200b04182dull,
        .syncv = 0x150e00201c00005ull,
        .synch2 = 0x20eb63,
        .synch2_early = 0x1fa38c,
        .mode = GS_CRT_MODE_DTV_1080I,
        .srfsh = 4,
        .family = CRT_DTV,
    },
    // 720p
    {
        .smode1 = 0x13402004b2ull,
        .synch1 = 0x343110a063843ull,
        .synch1_early = 0x343110a061847ull,
        .syncv = 0x0ab400001400005ull,
        .synch2 = 0x178210,
        .synch2_early = 0x165a35,
        .mode = GS_CRT_MODE_DTV_720P,
        .srfsh = 4,
        .family = CRT_DTV,
    },
    // DVD NTSC
    {
        .smode1 = SMODE1_NTSC,
        .synch1 = 0x7f5b61f03d040ull,
        .synch1_early = 0x7f5b61f03d84full,
        .syncv = 0x0c7800601a01801ull,
        .synch2 = 0x33a53c,
        .synch2_early = 0x332d3b,
        .mode = GS_CRT_MODE_DVD_NTSC,
        .srfsh = 8,
        .family = CRT_DVD,
    },
    // DVD PAL
    {
        .smode1 = 0x0740816504ull,
        .synch1 = 0x7f5c21fc51030ull,
        .synch1_early = 0x7f5c21fc5183full,
        .syncv = 0x0a9000502101401ull,
        .synch2 = 0x348520,
        .synch2_early = 0x340d1f,
        .mode = GS_CRT_MODE_DVD_PAL,
        .srfsh = 8,
        .family = CRT_DVD,
    },
    // Alternate 480p timing
    {
        .smode1 = 0x1740410504ull,
        .synch1 = 0x402da20034020ull,
        .synch1_early = 0x402da2000282full,
        .syncv = 0x0c7800001e00009ull,
        .synch2 = 0x19d272,
        .synch2_early = 0x195ad5,
        .mode = GS_CRT_MODE_DTV_480P_ALTERNATE,
        .srfsh = 4,
        .family = CRT_DTV,
    },
};

extern u32 kernel_osd_config;

// Bits of kernel_osd_config that SetGsCrt reads, named by position.
enum
{
    OSD_CONFIG_BIT0 = 1u << 0,
    OSD_CONFIG_BIT1 = 1u << 1,
    OSD_CONFIG_BITS_3_5_SHIFT = 3,
    OSD_CONFIG_BITS_3_5_MASK = 7,
    OSD_CONFIG_BITS_3_5_PAL = 2,
};

// Firmware configuration defaults for the emulator's absent OSD device.
static u64 osd_device_config = 0x40;

// osd_device_config fields, named by position.
enum
{
    OSD_DEVICE_MODE = 1,
    OSD_DEVICE_OFFSET_X_FIRST = 12,
    OSD_DEVICE_OFFSET_Y_FIRST = 18,
    OSD_DEVICE_OFFSET_WIDTH = 6,
    OSD_DEVICE_FINE_X_FIRST = 24,
    OSD_DEVICE_FINE_X_WIDTH = 4,
    OSD_CAPABILITY_BIT7 = 0x80,
};

// Capability bits 0-1, 2-4 and 5 come from device config bits 0-1, 6-8 and
// 40. Bit 7 is always set.
u32 kernel_get_osd_capabilities()
{
    const u64 config = osd_device_config;
    return OSD_CAPABILITY_BIT7 | (config & 3) | ((config >> 4) & 0x1c)
        | ((config >> 35) & 0x20);
}

u32 kernel_set_osd_device_mode(u32 mode)
{
    osd_device_config = (osd_device_config & ~(u64)OSD_DEVICE_MODE) | (mode & OSD_DEVICE_MODE);
    return 0; // The emulator's OSD device has no encoder ID bytes.
}

// Output modes of kernel_set_osd_output, named by how it treats them.
enum
{
    OSD_OUTPUT_MODE_REJECTED = 0xff,
    OSD_OUTPUT_MODE_83 = 0x83,
    OSD_OUTPUT_MODE_83_OPTION_MASK = 0x030c,
};

// Halfword slots of the OSD device, named by use where the code shows one.
enum
{
    ENCODER_COMMAND = 0,
    ENCODER_SLOT_1 = 1,
    ENCODER_STATUS = 3,
    ENCODER_SLOT_8 = 8,
    ENCODER_CONTROL = 9,
    ENCODER_DATA = 12,
    ENCODER_OPTIONS = 16,
    ENCODER_COMMAND_SEND = 0x8a,
    ENCODER_SLOT_1_VALUE = 0x42,
    ENCODER_SLOT_8_VALUE = 0x80,
    ENCODER_STATUS_DONE = 1,
    ENCODER_STATUS_FAILED = 2,
    ENCODER_POLL_LIMIT = 1024,
};

s32 kernel_set_osd_output(u32 control, u32 options, u32 data, u32 mode)
{
    if (mode == OSD_OUTPUT_MODE_REJECTED)
    {
        return -1;
    }

    volatile u16 *const encoder = (volatile u16 *)ee_kseg1(EE_OSD_DEVICE_BASE);
    const u32 inverted_control = ~control;

    if (mode == OSD_OUTPUT_MODE_83)
    {
        options &= OSD_OUTPUT_MODE_83_OPTION_MASK;
    }

    encoder[ENCODER_STATUS] = ENCODER_STATUS_DONE | ENCODER_STATUS_FAILED;
    encoder[ENCODER_SLOT_1] = ENCODER_SLOT_1_VALUE;
    encoder[ENCODER_SLOT_8] = ENCODER_SLOT_8_VALUE;

    for (u32 byte = 0; byte < 3; ++byte)
    {
        encoder[ENCODER_CONTROL + byte] = (inverted_control >> (8 * byte)) & 0xff;
    }

    for (u32 byte = 0; byte < 4; ++byte)
    {
        encoder[ENCODER_DATA + byte] = (data >> (8 * byte)) & 0xff;
    }

    encoder[ENCODER_OPTIONS] = options & 0xff;
    encoder[ENCODER_OPTIONS + 1] = (options >> 8) & 0xff;
    encoder[ENCODER_COMMAND] = ENCODER_COMMAND_SEND;
    ee_sync();

    // Some emulators leave the encoder absent. Keep the syscall bounded.
    for (u32 attempt = 0; attempt < ENCODER_POLL_LIMIT; ++attempt)
    {
        const u16 status = encoder[ENCODER_STATUS] & (ENCODER_STATUS_DONE | ENCODER_STATUS_FAILED);

        if ((status & ENCODER_STATUS_DONE) != 0)
        {
            encoder[ENCODER_STATUS] = ENCODER_STATUS_DONE;
            return 0;
        }

        if ((status & ENCODER_STATUS_FAILED) != 0)
        {
            break;
        }
    }

    return -1;
}

s32 kernel_get_crt_offsets(s32 *first_x, s32 *second_x, s32 *first_y, s32 *second_y)
{
    const u32 config = osd_device_config;
    const u32 revision = GS_CSR_REVISION(ee_mmio_read64(GS_CSR));
    const s32 fine_x = SIGNED_FIELD(config, OSD_DEVICE_FINE_X_FIRST, OSD_DEVICE_FINE_X_WIDTH);
    s32 adjustment;

    if (revision == GS_REVISION_EARLY)
    {
        adjustment = EARLY_OFFSET_X_ADJUSTMENT;
    }
    else
    {
        adjustment = 0;
    }

    *first_x = SIGNED_FIELD(config, OSD_DEVICE_OFFSET_X_FIRST, OSD_DEVICE_OFFSET_WIDTH) - adjustment;
    *second_x = fine_x;
    *first_y = SIGNED_FIELD(config, OSD_DEVICE_OFFSET_Y_FIRST, OSD_DEVICE_OFFSET_WIDTH);
    *second_y = fine_x;
    return fine_x;
}

s32 kernel_get_crt_mode_offsets(u32 mode, s32 *first_x, s32 *second_x,
                                s32 *first_y, s32 *second_y)
{
    s32 horizontal = 0;
    s32 fine_x = 0;
    s32 result = GS_REVISION_EARLY;

    if (GS_CSR_REVISION(ee_mmio_read64(GS_CSR)) == GS_REVISION_EARLY)
    {
        switch (mode)
        {
        case GS_CRT_MODE_DTV_1080I:
            fine_x = EARLY_1080I_FINE_X;
            /* fall through */
        case GS_CRT_MODE_NTSC:
        case GS_CRT_MODE_PAL:
        case GS_CRT_MODE_VGA_640X480_60:
        case GS_CRT_MODE_VGA_640X480_72:
        case GS_CRT_MODE_VGA_640X480_75:
        case GS_CRT_MODE_VGA_640X480_85:
        case GS_CRT_MODE_VGA_800X600_56:
        case GS_CRT_MODE_VGA_800X600_60:
        case GS_CRT_MODE_VGA_800X600_72:
        case GS_CRT_MODE_VGA_800X600_75:
        case GS_CRT_MODE_VGA_800X600_85:
        case GS_CRT_MODE_VGA_1024X768_60:
        case GS_CRT_MODE_VGA_1024X768_70:
        case GS_CRT_MODE_VGA_1024X768_75:
        case GS_CRT_MODE_VGA_1024X768_85:
        case GS_CRT_MODE_VGA_1280X1024_60:
        case GS_CRT_MODE_VGA_1280X1024_75:
        case GS_CRT_MODE_DTV_480P:
        case GS_CRT_MODE_DTV_720P:
        case GS_CRT_MODE_NTSC_TIMING_ONLY:
        case GS_CRT_MODE_PAL_TIMING_ONLY:
            horizontal = EARLY_MODE_X;
            result = EARLY_MODE_X;
            break;
        default:
            result = mode >= GS_CRT_MODE_NTSC && mode <= GS_CRT_MODE_PAL_TIMING_ONLY;
            break;
        }
    }

    *first_x = horizontal;
    *second_x = fine_x;
    *first_y = 0;
    *second_y = 0;
    return result;
}

static void write_crt_register(uptr address, u64 value)
{
    ee_mmio_write64(ee_kseg1(address), value);
}

static void wait_for_crt_pll()
{
    const u32 start = ee_cop0_read_count();

    while (ee_cop0_read_count() - start < CRT_PLL_SETTLE_CYCLES)
    {
    }
}

void kernel_set_gs_crt(s16 interlace, u16 mode, s16 frame)
{
    const u32 config = kernel_osd_config;
    const bool timing_only = mode == GS_CRT_MODE_NTSC_TIMING_ONLY
                          || mode == GS_CRT_MODE_PAL_TIMING_ONLY;

    if (mode == GS_CRT_MODE_AUTO)
    {
        if (((config >> OSD_CONFIG_BITS_3_5_SHIFT) & OSD_CONFIG_BITS_3_5_MASK) == OSD_CONFIG_BITS_3_5_PAL)
        {
            mode = GS_CRT_MODE_PAL;
        }
        else
        {
            mode = GS_CRT_MODE_NTSC;
        }
    }
    else if (mode == GS_CRT_MODE_REGION_DEFAULT)
    {
        mode = GS_CRT_MODE_NTSC; // SCPH-39001 default region.
    }
    else if (timing_only)
    {
        mode -= GS_CRT_MODE_TIMING_ONLY_OFFSET;
    }

    const struct crt_timing *timing = 0;

    for (u32 index = 0; index < ARRAY_SIZE(crt_timings); ++index)
    {
        if (crt_timings[index].mode == mode)
        {
            timing = &crt_timings[index];
            break;
        }
    }

    if (timing == 0)
    {
        return;
    }

    const bool television = timing->family == CRT_BROADCAST
                         || timing->family == CRT_DVD;
    u64 gcont;

    if (config & OSD_CONFIG_BIT0)
    {
        gcont = GS_SMODE1_GCONT;
    }
    else
    {
        gcont = 0;
    }

    u64 smode1 = timing->smode1;
    u64 syncv = timing->syncv;
    u64 smode2;

    if (mode == GS_CRT_MODE_DTV_1080I)
    {
        smode2 = GS_SMODE2_INT;
    }
    else
    {
        smode2 = 0;
    }

    if (television && interlace)
    {
        smode2 = ((u64)(s64)frame << GS_SMODE2_FFMD_SHIFT) | GS_SMODE2_INT;
    }
    else if (television)
    {
        u64 front_porch;

        if (timing->family == CRT_DVD)
        {
            front_porch = 0;
        }
        else if (mode == GS_CRT_MODE_NTSC)
        {
            front_porch = 2;
        }
        else
        {
            front_porch = 4;
        }

        syncv = (syncv & ~GS_SYNCV_VFP) | front_porch;

        if (timing->family == CRT_DVD)
        {
            smode1 |= GS_SMODE1_BIT37;
        }

        if (config & OSD_CONFIG_BIT1)
        {
            smode1 |= GS_SMODE1_VHP;
        }
    }

    const u64 csr = ee_mmio_read64(ee_kseg1(GS_CSR));
    const bool early = GS_CSR_REVISION(csr) == GS_REVISION_EARLY
                    && timing->synch1_early != 0;

    if (timing->family == CRT_VGA)
    {
        write_crt_register(GS_SMODE1, SMODE1_NTSC | gcont);
    }
    else
    {
        smode1 |= gcont;

        if (!timing_only)
        {
            write_crt_register(GS_SMODE1, smode1 | GS_SMODE1_PRST | GS_SMODE1_SINT);
        }
    }

    u64 synch1;

    if (early)
    {
        synch1 = timing->synch1_early;
    }
    else
    {
        synch1 = timing->synch1;
    }

    write_crt_register(GS_SYNCH1, synch1);
    u64 synch2;

    if (early)
    {
        synch2 = timing->synch2_early;
    }
    else
    {
        synch2 = timing->synch2;
    }

    write_crt_register(GS_SYNCH2, synch2);
    write_crt_register(GS_SYNCV, syncv);
    write_crt_register(GS_SMODE2, smode2);
    write_crt_register(GS_SRFSH, timing->srfsh);

    if (timing->family == CRT_VGA || mode == GS_CRT_MODE_DTV_1080I || mode == GS_CRT_MODE_DTV_720P)
    {
        write_crt_register(GS_SMODE1, smode1 | GS_SMODE1_SINT);
        wait_for_crt_pll();
    }

    write_crt_register(GS_SMODE1, smode1);
}
