// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <assert.h>

#include <common/compiler.h>

// The host test exercises callbacks without serializing the IRX identity.
#undef STATIC_ASSERT
#define STATIC_ASSERT(condition, message) \
    _Static_assert(sizeof(void *) != 4 || (condition), message)
#include <iop/irx/module.h>
#undef STATIC_ASSERT
#define STATIC_ASSERT(condition, message) _Static_assert(condition, message)

#define _start vblank_module_start
#include "../src/iop/vblank/main.c"
#undef _start

static iop_interrupt_handler handlers[12];
static void *arguments[12];
static u32 enabled;
static u32 flags;
static u32 observed_edges;
static u32 wait_bit;
static int boot_notifications;
static int in_interrupt;
static int sequence[8];
static int count;

void *iop_vblank_exports()
{
    return &state;
}

int iop_register_library_entries(void *exports)
{
    assert(exports == &state);
    return 0;
}

int iop_query_interrupt_context()
{
    return in_interrupt;
}

int iop_cpu_suspend_interrupts(int *saved)
{
    *saved = 0;
    return 0;
}

int iop_cpu_resume_interrupts(int saved)
{
    assert(saved == 0);
    return 0;
}

int iop_register_interrupt_handler(int irq, int mode,
                                   iop_interrupt_handler handler, void *argument)
{
    assert(mode == 1 && (irq == START_IRQ || irq == END_IRQ));
    handlers[irq] = handler;
    arguments[irq] = argument;
    return 0;
}

int iop_release_interrupt_handler(int irq)
{
    handlers[irq] = 0;
    return 0;
}

int iop_enable_interrupt(int irq)
{
    enabled |= 1u << irq;
    return 0;
}

int iop_create_event_flag(struct iop_event_flag_parameters *parameters)
{
    assert(parameters->attributes == 2 && parameters->bits == 0);
    return 1;
}

int iop_delete_event_flag(int event)
{
    assert(event == 1);
    return 0;
}

int iop_get_system_status_flag()
{
    return 2;
}

int iop_set_event_flag_interrupt(int event, u32 bits)
{
    assert(in_interrupt);
    if (event == 2)
    {
        assert(bits == 0x200);
        ++boot_notifications;
    }
    else
    {
        assert(event == 1);
        flags |= bits;
        observed_edges |= bits & (START_EDGE | END_EDGE);
    }

    return 0;
}

int iop_clear_event_flag_interrupt(int event, u32 mask)
{
    assert(in_interrupt && event == 1);
    flags &= mask;
    return 0;
}

int iop_wait_event_flag(int event, u32 bits, int mode, u32 *result_bits)
{
    assert(event == 1 && mode == 1 && !result_bits);
    wait_bit = bits;
    return 0;
}

static void dispatch_irq(int irq)
{
    assert(enabled & (1u << irq));
    in_interrupt = 1;
    assert(handlers[irq](arguments[irq]) == 1);
    in_interrupt = 0;
}

static int early(void *argument)
{
    assert(!argument && !(flags & IN_BLANK));
    sequence[count++] = 1;
    return 0;
}

static int late(void *argument)
{
    assert(argument == &count && (flags & IN_BLANK));
    sequence[count++] = 2;
    return 1;
}

static int same_priority(void *argument)
{
    assert(!argument && (flags & IN_BLANK));
    sequence[count++] = 3;
    return 1;
}

int main()
{
    assert(vblank_module_start(0, 0) == IOP_MODULE_RESIDENT);
    assert(vblank_register(0, 200, late, &count) == 0);
    assert(vblank_register(0, 200, same_priority, 0) == 0);
    assert(vblank_register(0, 10, early, 0) == 0);
    assert(vblank_register(0, 10, early, 0) == -104);

    dispatch_irq(START_IRQ);
    assert(count == 3 && sequence[0] == 1 && sequence[1] == 2
           && sequence[2] == 3);
    assert(flags == IN_BLANK && observed_edges == START_EDGE);
    assert(boot_notifications == 1 && state.frames == 1);

    dispatch_irq(END_IRQ);
    assert(flags == OUTSIDE_BLANK && observed_edges == (START_EDGE | END_EDGE));
    assert(vblank_release(0, early) == -105);
    assert(vblank_release(0, late) == 0);
    dispatch_irq(START_IRQ);
    assert(count == 4 && sequence[3] == 3);
    assert(boot_notifications == 1 && state.frames == 2);

    vblank_wait_start();
    assert(wait_bit == START_EDGE);
    vblank_wait_end();
    assert(wait_bit == END_EDGE);
    vblank_wait_in();
    assert(wait_bit == IN_BLANK);
    vblank_wait_out();
    assert(wait_bit == OUTSIDE_BLANK);
    return 0;
}
