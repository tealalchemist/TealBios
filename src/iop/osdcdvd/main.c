// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// OSDCDVD is part of the TealBios menu, not the original BIOS. It reports the
// disc state to OSDSYS through the OSD status service, and reads and writes the
// console settings stored by the CDVD controller.

#include <common/compiler.h>
#include <ipc/osd_status.h>
#include <iop/cdvdman/cdvdman.h>
#include <iop/irx/module.h>

#include <iop/shared/status_service.h>

struct iop_module_identity _irx_id =
{
    .name = "OSDCDVD",
    .version = IOP_MODULE_MAKE_VERSION(1, 0),
};

u32 osd_disc_settings_rpc(int function, const u32 *words, u32 size);

enum { CDVD_MAN_READY = 2 };

static bool sample_disc(u32 *first, u32 *second)
{
    *first = iop_cdvd_get_disk_type();
    *second = 0;

    if (iop_cdvd_disk_ready(1) == CDVD_MAN_READY)
    {
        *second = OSD_DISC_READY;
    }

    return true;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (osd_status_start(OSD_DISC_SERVICE, 16000, sample_disc, osd_disc_settings_rpc))
    {
        return IOP_MODULE_RESIDENT;
    }

    return IOP_MODULE_NON_RESIDENT;
}
