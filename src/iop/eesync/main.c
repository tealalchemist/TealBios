// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// EESYNC tells the EE that IOP boot has finished. On a normal boot it registers
// a post-boot callback that sets SIF_STATUS_BOOT_COMPLETE, which the EE waits for
// before it continues.

#include <common/compiler.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sifman/sifman.h>
#include <ipc/sif.h>

extern void *iop_eesync_exports();

struct iop_module_identity _irx_id =
{
    .name = "TealBios EESYNC",
    .version = IOP_MODULE_MAKE_VERSION(1, 0),
};

static int signal_ee(MAYBE_UNUSED void *unused, MAYBE_UNUSED int delayed)
{
    iop_sif_set_sm_flag(SIF_STATUS_BOOT_COMPLETE);
    return 0;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    int *boot_mode;

    boot_mode = iop_query_boot_mode(3);

    if (boot_mode != 0 && (boot_mode[1] & 3) != 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    if (iop_register_library_entries(iop_eesync_exports()) < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    iop_add_post_boot_callback(signal_ee, 2, 0);
    return IOP_MODULE_RESIDENT;
}
