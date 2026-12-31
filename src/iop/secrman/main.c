// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// SECRMAN is a stub. Memory card authentication reports success without being
// performed, and other protected operations log that they are unavailable. It
// contains no keys.

#include <common/compiler.h>
#include <common/log.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>

struct iop_module_identity _irx_id =
{
    .name = "TealBios SECRMAN",
    .version = IOP_MODULE_MAKE_VERSION(1, 3),
};

extern void *iop_secrman_exports();

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (iop_register_library_entries(iop_secrman_exports()) < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    return IOP_MODULE_RESIDENT;
}

int iop_secrman_stop()
{
    return IOP_MODULE_NON_RESIDENT;
}

// Ordinals 4 and 5 accept callbacks used by hardware card authentication.
void iop_secrman_set_handler(MAYBE_UNUSED void *handler)
{
}

// Emulated memory cards are mounted by the host. Disc-bundled MCMAN
// requires this result before it can probe the card and read saves.
int iop_secrman_auth_card()
{
    return 1;
}

// The remaining protected calls use zero or NULL for failure.
int iop_secrman_unsupported()
{
    log_debug("Protected operation unavailable");
    return 0;
}
