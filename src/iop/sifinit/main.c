// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// SIFINIT initializes the SIF through SIFMAN at boot. It skips that after an
// IOP reboot or when a DECI1 debugger is attached, and always exits non-
// resident.

#include <common/compiler.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sifman/sifman.h>
#include <iop/stdio/stdio.h>

struct iop_module_identity _irx_id =
{
    .name = "TealBios SIFINIT",
    .version = IOP_MODULE_MAKE_VERSION(1, 0),
};

static bool boot_flag_matches(int mode, unsigned word, u32 mask, u32 value)
{
    const int *record = iop_query_boot_mode(mode);
    return record != 0 && ((u32)record[word] & mask) == value;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    // SCPH-39001 SIFINIT uses LOADCORE boot records to honor the skip
    // flag in mode 3 and leave the SIF alone in DECI1 (mode 1).
    // QueryBootMode returns packed little-endian words. Mode 1's
    // selector occupies the low halfword of its first word.
    // A flagged mode 3 short-circuits the mode 1 lookup. Stub tests
    // exercised both skip cases and initialization with no matching record.
    if (boot_flag_matches(3, 1, 1, 1) || boot_flag_matches(1, 0, 0xffff, 1))
    {
        printf("TealBios: skip SIF init\n");
    }
    else
    {
        iop_sif_init();
    }

    return IOP_MODULE_NON_RESIDENT;
}
