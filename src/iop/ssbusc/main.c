// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// SSBUSC exports the SSBUS controller's address and delay registers, which
// configure the expansion bus windows. ADDDRV uses it to map the second ROM.

#include <common/compiler.h>
#include <common/log.h>
#include <common/types.h>
#include <iop/intrman/intrman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/ssbusc/ssbusc.h>
#include <iop/hw/mmio.h>
#include <iop/hw/ssbus.h>

enum
{
    SSBUS_PORT_COUNT = 13,
};

// SCPH-39001 SSBUSC maps ABI port indices to these registers.
// A zero entry marks a port that does not expose the requested register.
static const uptr delay_addresses[SSBUS_PORT_COUNT] =
{
    IOP_SSBUS_DEV0_DELAY,
    IOP_SSBUS_DEV1_DELAY,
    IOP_SSBUS_DEV2_DELAY,
    0,
    IOP_SSBUS_DEV4_DELAY,
    IOP_SSBUS_DEV5_DELAY,
    0,
    0,
    IOP_SSBUS_DEV8_DELAY,
    IOP_SSBUS_DEV9_DELAY,
    IOP_SSBUS_DEV10_DELAY,
    IOP_SSBUS_DEV11_DELAY,
    IOP_SSBUS_DEV12_DELAY,
};

static const uptr base_addresses[SSBUS_PORT_COUNT] =
{
    IOP_SSBUS_DEV0_BASE,
    IOP_SSBUS_DEV1_BASE,
    0,
    0,
    IOP_SSBUS_DEV4_BASE,
    IOP_SSBUS_DEV5_BASE,
    0,
    0,
    IOP_SSBUS_DEV8_BASE,
    IOP_SSBUS_DEV9_BASE,
    0,
    IOP_SSBUS_DEV11_BASE,
    0,
};

struct iop_module_identity _irx_id =
{
    .name = "TealBios SSBUSC",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void *iop_ssbusc_exports();

static int set_port_register(const uptr *addresses, int port, u32 value)
{
    if ((u32)port >= SSBUS_PORT_COUNT || addresses[port] == 0)
    {
        return -1;
    }

    iop_mmio_write32(addresses[port], value);
    return (int)value;
}

static int get_port_register(const uptr *addresses, int port)
{
    if ((u32)port >= SSBUS_PORT_COUNT || addresses[port] == 0)
    {
        return -1;
    }

    return (int)iop_mmio_read32(addresses[port]);
}

static int set_delay_field(u32 shift, u32 value)
{
    u32 control = iop_mmio_read32(IOP_SSBUS_COM_DELAY);
    control = (control & ~(IOP_SSBUS_COM_DELAY_FIELD_MASK << shift))
        | ((value & IOP_SSBUS_COM_DELAY_FIELD_MASK) << shift);
    iop_mmio_write32(IOP_SSBUS_COM_DELAY, control);
    return (int)value;
}

static u32 get_delay_field(u32 shift)
{
    return (iop_mmio_read32(IOP_SSBUS_COM_DELAY) >> shift) & IOP_SSBUS_COM_DELAY_FIELD_MASK;
}

int iop_ssbusc_initialize()
{
    return 0;
}

int iop_ssbusc_set_port_delay(int port, u32 value)
{
    return set_port_register(delay_addresses, port, value);
}

int iop_ssbusc_get_port_delay(int port)
{
    return get_port_register(delay_addresses, port);
}

int iop_ssbusc_set_port_base(int port, u32 value)
{
    return set_port_register(base_addresses, port, value);
}

int iop_ssbusc_get_port_base(int port)
{
    return get_port_register(base_addresses, port);
}

int iop_ssbusc_set_delay0(u32 value)
{
    return set_delay_field(0 * IOP_SSBUS_COM_DELAY_FIELD_BITS, value);
}

u32 iop_ssbusc_get_delay0()
{
    return get_delay_field(0 * IOP_SSBUS_COM_DELAY_FIELD_BITS);
}

int iop_ssbusc_set_delay1(u32 value)
{
    return set_delay_field(1 * IOP_SSBUS_COM_DELAY_FIELD_BITS, value);
}

u32 iop_ssbusc_get_delay1()
{
    return get_delay_field(1 * IOP_SSBUS_COM_DELAY_FIELD_BITS);
}

int iop_ssbusc_set_delay2(u32 value)
{
    return set_delay_field(2 * IOP_SSBUS_COM_DELAY_FIELD_BITS, value);
}

u32 iop_ssbusc_get_delay2()
{
    return get_delay_field(2 * IOP_SSBUS_COM_DELAY_FIELD_BITS);
}

int iop_ssbusc_set_delay3(u32 value)
{
    return set_delay_field(3 * IOP_SSBUS_COM_DELAY_FIELD_BITS, value);
}

u32 iop_ssbusc_get_delay3()
{
    return get_delay_field(3 * IOP_SSBUS_COM_DELAY_FIELD_BITS);
}

int iop_ssbusc_set_delay_control(u32 value)
{
    iop_mmio_write32(IOP_SSBUS_COM_DELAY, value);
    return (int)value;
}

u32 iop_ssbusc_get_delay_control()
{
    return iop_mmio_read32(IOP_SSBUS_COM_DELAY);
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    int interrupt_state;
    int result;

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = iop_register_library_entries(iop_ssbusc_exports());
    iop_cpu_resume_interrupts(interrupt_state);

    if (result != 0)
    {
        log_error("failed to register exports: %d", result);
        return IOP_MODULE_NON_RESIDENT;
    }

    log_info("exports registered");
    return IOP_MODULE_RESIDENT;
}
