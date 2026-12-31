// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// TIMEMAN allocates the IOP hardware timers and exports their counter, mode and
// compare registers. This source builds TIMEMANP and TIMEMANI, which choose
// which one stays resident the same way INTRMANP and INTRMANI do. TIMEMANP
// manages three timers; TIMEMANI manages six and also exports the timer hold
// registers.

#include <common/compiler.h>
#include <common/log.h>
#include <common/types.h>
#include <iop/intrman/intrman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/timeman/timrman.h>
#include <iop/hw/cop0.h>
#include <iop/hw/mmio.h>
#include <iop/hw/config.h>
#include <iop/hw/timer.h>

enum
{
    TIMER_COUNT = 6,
    TIMER_DESCRIPTOR_SIZE = 12,
    TIMER_ERROR_ILLEGAL_CONTEXT = -100,
    TIMER_ERROR_NO_TIMER = -150,
};

#ifdef TIMEMAN_PRIMARY
#define TIMER_MODULE_NAME "TealBios TIMEMANP"
#define ACTIVE_TIMER_COUNT 3
#else
#define TIMER_MODULE_NAME "TealBios TIMEMANI"
#define ACTIVE_TIMER_COUNT 6
#endif

static struct iop_timer_descriptor timers[TIMER_COUNT] =
{
    {
        .address = IOP_TIMER2_COUNT,
        .sources = 0x01,
        .width = 16,
        .maximum_prescale = 8,
        .users = 0,
        .reserved = {0, 0, 0},
    },
#ifdef TIMEMAN_PRIMARY
    {
        .address = IOP_TIMER0_COUNT,
        .sources = 0x0b,
        .width = 16,
        .maximum_prescale = 1,
        .users = 0,
        .reserved = {0, 0, 0},
    },
    {
        .address = IOP_TIMER1_COUNT,
        .sources = 0x0d,
        .width = 16,
        .maximum_prescale = 1,
        .users = 0,
        .reserved = {0, 0, 0},
    },
    {
        .address = 0,
        .sources = 0,
        .width = 0,
        .maximum_prescale = 0,
        .users = 0,
        .reserved = {0, 0, 0},
    },
    {
        .address = 0,
        .sources = 0,
        .width = 0,
        .maximum_prescale = 0,
        .users = 0,
        .reserved = {0, 0, 0},
    },
    {
        .address = 0,
        .sources = 0,
        .width = 0,
        .maximum_prescale = 0,
        .users = 0,
        .reserved = {0, 0, 0},
    },
#else
    {
        .address = IOP_TIMER5_COUNT,
        .sources = 0x01,
        .width = 32,
        .maximum_prescale = 256,
        .users = 0,
        .reserved = {0, 0, 0},
    },
    {
        .address = IOP_TIMER4_COUNT,
        .sources = 0x01,
        .width = 32,
        .maximum_prescale = 256,
        .users = 0,
        .reserved = {0, 0, 0},
    },
    {
        .address = IOP_TIMER3_COUNT,
        .sources = 0x05,
        .width = 32,
        .maximum_prescale = 1,
        .users = 0,
        .reserved = {0, 0, 0},
    },
    {
        .address = IOP_TIMER0_COUNT,
        .sources = 0x0b,
        .width = 16,
        .maximum_prescale = 1,
        .users = 0,
        .reserved = {0, 0, 0},
    },
    {
        .address = IOP_TIMER1_COUNT,
        .sources = 0x0d,
        .width = 16,
        .maximum_prescale = 1,
        .users = 0,
        .reserved = {0, 0, 0},
    },
#endif
};

struct iop_module_identity _irx_id =
{
    .name = TIMER_MODULE_NAME,
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void *iop_timrman_exports();

STATIC_ASSERT(sizeof(struct iop_timer_descriptor) == TIMER_DESCRIPTOR_SIZE,
              "TIMEMAN descriptor ABI changed");

static uptr timer_address(int timer_id)
{
    return (uptr)((u32)timer_id << 2);
}

static struct iop_timer_descriptor *find_timer(int timer_id)
{
    uptr address = timer_address(timer_id);
    int index;

    for (index = 0; index < TIMER_COUNT; ++index)
    {
        if (timers[index].address == address)
        {
            return &timers[index];
        }
    }

    return 0;
}

static bool has_wide_registers(uptr address)
{
    return address >= IOP_TIMER3_COUNT;
}

struct iop_timer_descriptor *iop_get_timers_table()
{
    return timers;
}

int iop_allocate_hardware_timer(int source, int width, int prescale)
{
    int interrupt_state;
    int index;

    if (iop_query_interrupt_context() != 0)
    {
        return TIMER_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    for (index = 0; index < TIMER_COUNT; ++index)
    {
        struct iop_timer_descriptor *timer = &timers[index];

        if (timer->users != 0 || (timer->sources & source) == 0 || timer->width != width)
        {
            continue;
        }

        if (timer->maximum_prescale < prescale)
        {
            continue;
        }

        ++timer->users;
        iop_cpu_resume_interrupts(interrupt_state);
        log_debug("allocated source=%d width=%d prescale=%d id=%08x address=%08x",
                  source, width, prescale, (u32)(timer->address >> 2),
                  (u32)timer->address);
        return (int)(timer->address >> 2);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    log_error("allocation failed: source=%d width=%d prescale=%d",
              source, width, prescale);
    return TIMER_ERROR_NO_TIMER;
}

int iop_reference_hardware_timer(int source, int width, int mode,
                                 int mode_mask)
{
    int interrupt_state;
    int index;

    if (iop_query_interrupt_context() != 0)
    {
        return TIMER_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    for (index = 0; index < TIMER_COUNT; ++index)
    {
        struct iop_timer_descriptor *timer = &timers[index];
        int timer_id;

        if (timer->users == 0 || (timer->sources & source) == 0 || timer->width != width)
        {
            continue;
        }

        timer_id = (int)(timer->address >> 2);

        if (((int)iop_get_timer_status(timer_id) & mode_mask) != mode)
        {
            continue;
        }

        ++timer->users;
        iop_cpu_resume_interrupts(interrupt_state);
        return timer_id;
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return TIMER_ERROR_NO_TIMER;
}

int iop_free_hardware_timer(int timer_id)
{
    struct iop_timer_descriptor *timer;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return TIMER_ERROR_ILLEGAL_CONTEXT;
    }

    timer = find_timer(timer_id);

    if (timer == 0 || timer->users == 0)
    {
        return TIMER_ERROR_NO_TIMER;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    --timer->users;
    iop_cpu_resume_interrupts(interrupt_state);
    return 0;
}

static inline u32 read_register(uptr timer, uptr address)
{
    if (has_wide_registers(timer))
    {
        return iop_mmio_read32(address);
    }

    return iop_mmio_read16(address);
}

void iop_set_timer_mode(int timer_id, int mode)
{
    uptr address = timer_address(timer_id) + 4;
    iop_mmio_write16(address, (u16)mode);
    log_debug("mode: id=%08x address=%08x value=%04x readback=%04x",
              (u32)timer_id, (u32)address, (u32)mode & 0xffffu,
              (u32)iop_mmio_read16(address));
}

u32 iop_get_timer_status(int timer_id)
{
    return iop_mmio_read16(timer_address(timer_id) + 4);
}

void iop_set_timer_counter(int timer_id, u32 count)
{
    uptr address = timer_address(timer_id);

    if (has_wide_registers(address))
    {
        iop_mmio_write32(address, count);
    }
    else
    {
        iop_mmio_write16(address, (u16)count);
    }

    log_debug("counter: id=%08x address=%08x value=%08x readback=%08x",
              (u32)timer_id, (u32)address, count,
              read_register(address, address));
}

u32 iop_get_timer_counter(int timer_id)
{
    uptr address = timer_address(timer_id);

    if (has_wide_registers(address))
    {
        return iop_mmio_read32(address);
    }

    return iop_mmio_read16(address);
}

void iop_set_timer_compare(int timer_id, u32 compare)
{
    uptr timer = timer_address(timer_id);
    uptr address = timer + 8;

    if (has_wide_registers(timer))
    {
        iop_mmio_write32(address, compare);
    }
    else
    {
        iop_mmio_write16(address, (u16)compare);
    }

    log_debug("compare: id=%08x address=%08x value=%08x readback=%08x",
              (u32)timer_id, (u32)address, compare,
              read_register(timer, address));
}

u32 iop_get_timer_compare(int timer_id)
{
    uptr address = timer_address(timer_id) + 8;

    if (has_wide_registers(address))
    {
        return iop_mmio_read32(address);
    }

    return iop_mmio_read16(address);
}

void iop_set_timer_hold_mode(MAYBE_UNUSED int hold, MAYBE_UNUSED int mode)
{
#ifndef TIMEMAN_PRIMARY
    u32 shift = (u32)hold * 4u;
    u32 value = iop_mmio_read32(IOP_TIMER_HOLD_MODE);
    value = (value & ~(0xfu << shift)) | (((u32)mode & 0xfu) << shift);
    iop_mmio_write32(IOP_TIMER_HOLD_MODE, value);
#else
#endif
}

u32 iop_get_timer_hold_mode(MAYBE_UNUSED int hold)
{
#ifndef TIMEMAN_PRIMARY
    return (iop_mmio_read32(IOP_TIMER_HOLD_MODE) >> ((u32)hold * 4u)) & 0xfu;
#else
    return 0;
#endif
}

u32 iop_get_timer_hold_register(MAYBE_UNUSED int hold)
{
#ifndef TIMEMAN_PRIMARY
    return iop_mmio_read32(IOP_TIMER_HOLD_REGISTER + (uptr)hold * 4u);
#else
    return 0;
#endif
}

int iop_get_hardware_timer_interrupt(int timer_id)
{
    int interrupt;

    switch (timer_address(timer_id))
    {
    case IOP_TIMER0_COUNT:
        interrupt = 4;
        break;
    case IOP_TIMER1_COUNT:
        interrupt = 5;
        break;
    case IOP_TIMER2_COUNT:
        interrupt = 6;
        break;
    case IOP_TIMER3_COUNT:
        interrupt = 14;
        break;
    case IOP_TIMER4_COUNT:
        interrupt = 15;
        break;
    case IOP_TIMER5_COUNT:
        interrupt = 16;
        break;
    default:
        interrupt = -1;
        break;
    }

    log_debug("interrupt: id=%08x address=%08x irq=%d", (u32)timer_id,
              (u32)timer_address(timer_id), interrupt);
    return interrupt;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    u32 processor_id = iop_cop0_read_processor_id();
    u32 configuration = iop_mmio_read32(IOP_CONFIGURATION);
    int index;

#ifdef TIMEMAN_PRIMARY
    if (processor_id >= 16u && (configuration & IOP_CONFIGURATION_BIT3) == 0)
    {
        log_debug("declined provider: prid=%08x status=%08x", processor_id,
                  configuration);
        return IOP_MODULE_NON_RESIDENT;
    }
#else
    if (processor_id < 16u || (configuration & IOP_CONFIGURATION_BIT3) != 0)
    {
        log_debug("declined provider: prid=%08x status=%08x", processor_id,
                  configuration);
        return IOP_MODULE_NON_RESIDENT;
    }
#endif

    for (index = 0; index < TIMER_COUNT; ++index)
    {
        timers[index].users = 0;
    }

    if (iop_register_library_entries(iop_timrman_exports()) != 0)
    {
        log_error("failed to register exports");
        return IOP_MODULE_NON_RESIDENT;
    }

    log_info("registered %d hardware timers: prid=%08x status=%08x",
             ACTIVE_TIMER_COUNT, processor_id, configuration);
    return IOP_MODULE_RESIDENT;
}
