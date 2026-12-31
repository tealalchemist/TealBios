// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// ADDDRV maps the ROM window at IOP_ROM1_BASE through SSBUSC and registers it with
// ROMDRV as volume 1. If no ROMDIR is found there, it restores the SSBUSC
// registers it changed. It exits non-resident.

#include <common/compiler.h>
#include <iop/intrman/intrman.h>
#include <iop/irx/module.h>
#include <iop/romdrv/romdrv.h>
#include <iop/ssbusc/ssbusc.h>
#include <iop/sysmem/sysmem.h>
#include <iop/hw/addresses.h>

enum
{
    // SSBUS port DEV1 and the delay/size word written for the ROM window.
    // Fields, assuming the PS1 SSBUS delay/size layout: bits 0-3 write delay
    // (15), bits 4-7 read delay (4), bits 8-15 control (0x34: floating,
    // 16-bit bus, auto-increment), bits 16-20 window size as a power of two
    // (2^24 bytes, 16 MiB).
    ROM1_SSBUS_PORT = 1,
    ROM1_DELAY = 0x0018344f,
};

struct iop_module_identity _irx_id =
{
    .name = "TealBios ADDDRV",
    .version = IOP_MODULE_MAKE_VERSION(1, 0),
};

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    int interrupt_state;
    const unsigned int port = ROM1_SSBUS_PORT;
    const unsigned int base = IOP_ROM1_BASE;

    iop_cpu_suspend_interrupts(&interrupt_state);
    const unsigned int previous_base = iop_ssbusc_get_port_base(port);
    const unsigned int previous_delay = iop_ssbusc_get_port_delay(port);
    iop_ssbusc_set_port_base(port, base);
    iop_ssbusc_set_port_delay(port, ROM1_DELAY);

    const int result = iop_romdrv_register_volume(port, (const void *)base);

    if (result != 0)
    {
        iop_ssbusc_set_port_delay(port, previous_delay);
        iop_ssbusc_set_port_base(port, previous_base);
    }

    iop_cpu_resume_interrupts(interrupt_state);

    if (result != 0)
    {
        iop_kernel_printf("ADDDRV: volume 1 registration failed (%d)\n", result);
    }

    return IOP_MODULE_NON_RESIDENT;
}
