// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/hw/addresses.h>
#include <ee/hw/cop0.h>
#include <ee/hw/intc.h>
#include <ee/hw/mmio.h>

enum
{
    ALARM_LIMIT = 64,
    ALARM_INTERRUPT = EE_INTC_TIMER3,
    TIMER3_COUNT = 0xb0001800u,
    TIMER3_MODE = 0xb0001810u,
    TIMER3_COMPARE = 0xb0001820u,
    TIMER_RUN = 0x83,
    TIMER_COMPARE_INTERRUPT = 0x100,
    TIMER_CLEAR_COMPARE = 0x400,
    TIMER_CLEAR_OVERFLOW = 0x800,
};

struct alarm
{
    u32 callback;
    u32 argument;
    u32 gp;
    u32 order;
    u16 start;
    u16 delay;
};

static struct alarm alarms[ALARM_LIMIT] __attribute__((section(".data")));
static u32 alarm_order __attribute__((section(".data")));
static bool clock_started __attribute__((section(".data")));

extern s32 kernel_call_interrupt(u32 entry, u32 channel, u32 gp, u32 argument, u32 epc);

static s32 remaining(const struct alarm *alarm, u16 now)
{
    return (s32)alarm->delay - (u16)(now - alarm->start);
}

static s32 next_alarm(u16 now)
{
    s32 next = -1;
    s32 next_ticks = 0;

    for (u32 id = 0; id < ALARM_LIMIT; ++id)
    {
        if (alarms[id].callback == 0)
        {
            continue;
        }

        const s32 ticks = remaining(&alarms[id], now);

        if (next < 0 || ticks < next_ticks || (ticks == next_ticks && (s32)(alarms[id].order - alarms[next].order) < 0))
        {
            next = (s32)id;
            next_ticks = ticks;
        }
    }

    return next;
}

static void arm_timer()
{
    const u16 now = ee_mmio_read32(TIMER3_COUNT);
    const s32 next = next_alarm(now);
    u32 mode = TIMER_RUN | TIMER_CLEAR_COMPARE;

    if (next >= 0)
    {
        const s32 ticks = remaining(&alarms[next], now);
        s32 delay;

        if (ticks > 0)
        {
            delay = ticks;
        }
        else
        {
            delay = 1;
        }

        ee_mmio_write32(TIMER3_COMPARE, (u16)(now + delay));
        mode |= TIMER_COMPARE_INTERRUPT;
    }

    ee_mmio_write32(TIMER3_MODE, mode);
}

s32 kernel_alarm_set(u32 ticks, u32 callback, u32 argument, u32 gp)
{
    if (callback == 0)
    {
        return -1;
    }

    for (u32 id = 0; id < ALARM_LIMIT; ++id)
    {
        if (alarms[id].callback != 0)
        {
            continue;
        }

        if (!clock_started)
        {
            ee_mmio_write32(TIMER3_MODE, TIMER_RUN | TIMER_CLEAR_COMPARE);

            if ((ee_mmio_read32(EE_INTC_MASK) & ALARM_INTERRUPT) == 0)
            {
                ee_mmio_write32(EE_INTC_MASK, ALARM_INTERRUPT);
            }

            ee_cop0_write_status(ee_cop0_read_status() | EE_COP0_STATUS_INTC_ENABLE);
            clock_started = true;
        }

        alarms[id] = (struct alarm)
        {
            .callback = callback,
            .argument = argument,
            .gp = gp,
            .order = ++alarm_order,
            .start = ee_mmio_read32(TIMER3_COUNT),
            .delay = ticks,
        };

        arm_timer();
        return (s32)id;
    }

    return -1;
}

s32 kernel_alarm_release(u32 id)
{
    if (id >= ALARM_LIMIT || alarms[id].callback == 0)
    {
        return -1;
    }

    const u16 elapsed = ee_mmio_read32(TIMER3_COUNT) - alarms[id].start;
    alarms[id].callback = 0;
    arm_timer();
    return elapsed;
}

u32 kernel_alarm_count()
{
    u32 count = 0;

    for (u32 id = 0; id < ALARM_LIMIT; ++id)
    {
        count += alarms[id].callback != 0;
    }

    return count;
}

void kernel_alarm_reset()
{
    for (u32 id = 0; id < ALARM_LIMIT; ++id)
    {
        alarms[id].callback = 0;
    }

    alarm_order = 0;
    clock_started = false;
    ee_mmio_write32(TIMER3_MODE, TIMER_RUN | TIMER_CLEAR_COMPARE | TIMER_CLEAR_OVERFLOW);
    ee_mmio_write32(TIMER3_COUNT, 0);
    ee_mmio_write32(TIMER3_COMPARE, 0xffff);
    ee_mmio_write32(EE_INTC_STAT, ALARM_INTERRUPT);
}

void kernel_alarm_dispatch()
{
    if (!clock_started)
    {
        return;
    }

    for (;;)
    {
        const u16 now = ee_mmio_read32(TIMER3_COUNT);
        const s32 id = next_alarm(now);

        if (id < 0 || remaining(&alarms[id], now) > 0)
        {
            break;
        }

        const struct alarm expired = alarms[id];
        alarms[id].callback = 0;
        const u16 deadline = expired.start + expired.delay;
        kernel_call_interrupt(expired.callback, id, expired.gp,
                              deadline, expired.argument);
    }

    arm_timer();
}
