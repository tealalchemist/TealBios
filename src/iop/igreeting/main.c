// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// IGREETING runs once at boot, prints a greeting and exits. The original BIOS
// runs hardware diagnostics here; TealBios does not reproduce them.

#include <common/compiler.h>
#include <iop/irx/module.h>
#include <iop/stdio/stdio.h>

/* The converter recognizes this symbol and creates the IRX module header. */
struct iop_module_identity _irx_id =
{
    .name = "tealbios_igreeting",
    .version = IOP_MODULE_MAKE_VERSION(1, 0),
};

/* Bound to the BIOS stdio library by the generated IOP ABI table. */
int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    printf("TealBios IOP greeting\n");
    return IOP_MODULE_NON_RESIDENT;
}
