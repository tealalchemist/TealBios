// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// INTRMAN dispatches IOP interrupts, including DMA completion, to registered
// handlers, and exports calls to enable, disable, suspend and resume them. This
// source builds two modules, and only one stays resident: INTRMANP when the IOP
// reports a processor ID below 16 or hardware configuration bit 3, INTRMANI
// otherwise. INTRMANI also handles the second DMA interrupt bank (DICR2).

#include <common/compiler.h>
#include <common/log.h>
#include <iop/excepman/excepman.h>
#include <iop/intrman/interrupt_context.h>
#include <iop/intrman/intrman.h>
#include <iop/intrman/syscall.h>
#include <iop/irx/errors.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/hw/config.h>
#include <iop/hw/dmac.h>
#include <iop/hw/cop0.h>
#include <iop/hw/mmio.h>

#define INTERRUPT_STATUS ((uptr)0xbf801070u)
#define INTERRUPT_MASK ((uptr)0xbf801074u)
#define INTERRUPT_CONTROL ((uptr)0xbf801078u)

enum
{
    DMA_IRQ = 3,
    DMA_FIRST = 32,
    DMA_BUS_ERROR = 39,
    DMA_SECOND = 40,
    DMA_END = 46,
    SOFTWARE_FIRST = 62,
    INTERRUPT_COUNT = 64,
    // What suspend saves and resume restores: the interrupt enables plus
    // IEO.
    SAVED_INTERRUPT_STATE = IOP_COP0_STATUS_PREVIOUS_INTERRUPTS | IOP_COP0_STATUS_IEO,
    // DICR2 flags exist for its 6 channels only.
    DICR2_FLAGS = ((1 << (DMA_END - DMA_SECOND)) - 1) << IOP_DMAC_DICR_FLAG_SHIFT,
    // DICR2 bits 7-12 hold one bit per channel.
    DICR2_BITS_7_SHIFT = 7,
    // Phases of DMA dispatch that the gate mask can bracket with writes to
    // IOP_DMAC_ENABLE.
    DMA_GATE_DISPATCH = 1,
    DMA_GATE_ACKNOWLEDGE = 2,
    DMA_GATE_HANDLER = 4,
    IRQ_STACK_SIZE = 4096,
    INTERRUPT_DISABLED = -102,
    INTERRUPT_ALREADY_DISABLED = -103,
    UNKNOWN_INTERRUPT = -101,
    HANDLER_ALREADY_REGISTERED = -104,
    HANDLER_NOT_REGISTERED = -105,
};

struct irq_slot
{
    uptr handler_and_mode;
    void *argument;
};

struct interrupt_information
{
    struct irq_slot *slots;
    u32 dma_dispatch[2];
};

struct iop_module_identity _irx_id =
{
    .name = "Interrupt_Manager",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};
extern void *iop_intrman_exports();
extern struct iop_exception_handler intrman_interrupt;
extern struct iop_exception_handler intrman_syscall;
extern int intrman_syscall_enable_interrupts();

STATIC_ASSERT(sizeof(struct register_context) == 152, "Invalid interrupt frame size");
STATIC_ASSERT(OFFSETOF(struct register_context, program_counter) == 140,
              "Invalid interrupt frame EPC offset");

u8 intrman_stack[IRQ_STACK_SIZE] ALIGN(16);
static struct irq_slot slots[INTERRUPT_COUNT];
static struct interrupt_information information = {slots, {~0u, ~0u}};
static u32 dispatch_mask = ~0u;
static u32 dma_gate_mask;
static u32 active_interrupts;
static struct register_context *(*scheduler)(struct register_context *);
static int (*should_schedule)(int);

static bool valid_interrupt(unsigned interrupt)
{
    return interrupt < DMA_END || (interrupt >= SOFTWARE_FIRST
                                    && interrupt < INTERRUPT_COUNT);
}

int iop_cpu_suspend_interrupts(int *state)
{
    u32 previous = iop_mmio_read32(INTERRUPT_CONTROL);

    if (state)
    {
        *state = (int)previous;
    }

    if (previous)
    {
        return 0;
    }

    return INTERRUPT_DISABLED;
}

int iop_cpu_resume_interrupts(int state)
{
    iop_mmio_write32(INTERRUPT_CONTROL, (u32)state);
    return 0;
}

int iop_cpu_get_interrupt_control()
{
    return (int)iop_mmio_read32(INTERRUPT_CONTROL);
}

void iop_cpu_enable_interrupt_control()
{
    iop_mmio_write32(INTERRUPT_CONTROL, 1);
}

int iop_cpu_disable_interrupts()
{
    return iop_cpu_suspend_interrupts(0);
}

int iop_cpu_enable_interrupts()
{
    intrman_syscall_enable_interrupts();
    iop_cpu_enable_interrupt_control();
    return 0;
}

int iop_query_interrupt_stack(void *pointer)
{
    const uptr address = (uptr)pointer;
    return address >= (uptr)intrman_stack
        && address < (uptr)(intrman_stack + sizeof(intrman_stack));
}

int iop_query_interrupt_context()
{
    return active_interrupts != 0;
}

int iop_catch_nested_interrupt()
{
    uptr stack;
    __asm__ volatile("or %0, $sp, $zero" : "=r"(stack));

    if (!iop_query_interrupt_context() || stack < (uptr)intrman_stack + 512)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    u32 status = iop_cop0_read_status();

    if (!(status & 1u))
    {
        __asm__ volatile(".set push\n\t"
                         ".set noreorder\n\t"
                         ".set nomacro\n\t"
                         "mtc0 %0, $12\n\t"
                         "sll $zero, $zero, 0\n\t"
                         "sll $zero, $zero, 0\n\t"
                         "sll $zero, $zero, 0\n\t"
                         "mtc0 %1, $12\n\t"
                         "sll $zero, $zero, 0\n\t"
                         ".set pop"
                         :: "r"(status | 1u), "r"(status) : "memory");
    }

    return 0;
}

static bool dma_bit(unsigned interrupt, uptr *register_address, u32 *bit)
{
    if (interrupt >= DMA_FIRST && interrupt < DMA_BUS_ERROR)
    {
        *register_address = IOP_DMAC_DICR;
        *bit = 1u << (interrupt - DMA_FIRST);
        return true;
    }

    if (interrupt >= DMA_SECOND && interrupt < DMA_END)
    {
        *register_address = IOP_DMAC_DICR2;
        *bit = 1u << (interrupt - DMA_SECOND);
        return true;
    }

    return false;
}

int iop_register_interrupt_handler(int interrupt, int mode,
                                   iop_interrupt_handler handler, void *argument)
{
    if (!valid_interrupt((unsigned)interrupt) || !handler || (unsigned)mode > 3)
    {
        return UNKNOWN_INTERRUPT;
    }

    int saved;
    iop_cpu_suspend_interrupts(&saved);
    struct irq_slot *slot = &slots[interrupt];
    int result = HANDLER_ALREADY_REGISTERED;

    if (!slot->handler_and_mode)
    {
        slot->argument = argument;
        slot->handler_and_mode = (uptr)handler | (u32)mode;
        result = 0;
    }

    iop_cpu_resume_interrupts(saved);
    return result;
}

int iop_release_interrupt_handler(int interrupt)
{
    if (!valid_interrupt((unsigned)interrupt))
    {
        return UNKNOWN_INTERRUPT;
    }

    int saved;
    iop_cpu_suspend_interrupts(&saved);
    struct irq_slot *slot = &slots[interrupt];
    int result;

    if (slot->handler_and_mode)
    {
        result = 0;
    }
    else
    {
        result = HANDLER_NOT_REGISTERED;
    }

    slot->handler_and_mode = 0;
    slot->argument = 0;
    iop_cpu_resume_interrupts(saved);
    return result;
}

static int set_enabled(unsigned interrupt, u32 flags, bool enable, int *previous)
{
    int saved;
    u32 old;
    u32 bit;
    u32 previous_flags = 0;
    uptr address;

    if (!valid_interrupt(interrupt) || interrupt == DMA_BUS_ERROR)
    {
        return UNKNOWN_INTERRUPT;
    }

    iop_cpu_suspend_interrupts(&saved);

    if (interrupt < DMA_FIRST)
    {
        bit = 1u << interrupt;
        old = iop_mmio_read32(INTERRUPT_MASK);
        u32 updated;

        if (enable)
        {
            updated = old | bit;
        }
        else
        {
            updated = old & ~bit;
        }

        iop_mmio_write32(INTERRUPT_MASK, updated);
    }
    else if (dma_bit(interrupt, &address, &bit))
    {
        u32 channel = bit;
        bit <<= IOP_DMAC_DICR_ENABLE_SHIFT;
        old = iop_mmio_read32(address) & IOP_DMAC_DICR_SETTINGS;

        if (address == IOP_DMAC_DICR)
        {
            if (old & channel)
            {
                previous_flags |= IOP_INTERRUPT_DMA_LOW_BIT;
            }

            u32 control = old & ~channel;

            if (enable && (flags & IOP_INTERRUPT_DMA_LOW_BIT))
            {
                control |= channel;
            }

            u32 updated;

            if (enable)
            {
                updated = control | bit | IOP_DMAC_DICR_MASTER_ENABLE;
            }
            else
            {
                updated = control & ~bit;
            }

            iop_mmio_write32(address, updated);
#ifdef INTRMAN_VARIANT_I
            u32 secondary = iop_mmio_read32(IOP_DMAC_DICR2) & IOP_DMAC_DICR_SETTINGS;

            if (secondary & channel)
            {
                previous_flags |= IOP_INTERRUPT_DMA_ENABLE;
            }

            secondary &= ~channel;

            if (enable && (flags & IOP_INTERRUPT_DMA_ENABLE))
            {
                secondary |= channel;
            }

            iop_mmio_write32(IOP_DMAC_DICR2, secondary);
#endif
        }
        else
        {
            if (old & (channel << DICR2_BITS_7_SHIFT))
            {
                previous_flags |= IOP_INTERRUPT_DMA_ENABLE;
            }

            u32 control = old & ~(channel << DICR2_BITS_7_SHIFT);

            if (enable && (flags & IOP_INTERRUPT_DMA_ENABLE))
            {
                control |= channel << DICR2_BITS_7_SHIFT;
            }

            u32 updated;

            if (enable)
            {
                updated = control | bit;
            }
            else
            {
                updated = control & ~bit;
            }

            iop_mmio_write32(address, updated);

            if (enable)
            {
                u32 primary = iop_mmio_read32(IOP_DMAC_DICR) & IOP_DMAC_DICR_SETTINGS;
                iop_mmio_write32(IOP_DMAC_DICR, primary | IOP_DMAC_DICR_MASTER_ENABLE);
            }
        }

        if (enable)
        {
            iop_mmio_write32(INTERRUPT_MASK,
                             iop_mmio_read32(INTERRUPT_MASK) | (1u << DMA_IRQ));
        }
    }
    else
    {
        bit = 1u << (8 + interrupt - SOFTWARE_FIRST);
        old = iop_cop0_read_status();
        u32 updated;

        if (enable)
        {
            updated = old | bit;
        }
        else
        {
            updated = old & ~bit;
        }

        iop_cop0_write_status(updated);
    }

    int prior_state;

    if (old & bit)
    {
        prior_state = (int)(interrupt | previous_flags);
    }
    else
    {
        prior_state = INTERRUPT_ALREADY_DISABLED;
    }

    if (previous)
    {
        *previous = prior_state;
    }

    iop_cpu_resume_interrupts(saved);

    if (enable || (old & bit))
    {
        return 0;
    }

    return INTERRUPT_ALREADY_DISABLED;
}

int iop_enable_interrupt(int interrupt)
{
    return set_enabled((unsigned)interrupt & 0xff, (u32)interrupt, true, 0);
}

int iop_disable_interrupt(int interrupt, int *state)
{
    return set_enabled((unsigned)interrupt & 0xff, 0, false, state);
}

static void set_dispatch(unsigned interrupt, bool enabled)
{
    u32 bit;
    u32 *mask;
    uptr address;

    if (interrupt < DMA_FIRST)
    {
        bit = 1u << interrupt;
        mask = &dispatch_mask;
    }
    else if (interrupt == DMA_BUS_ERROR)
    {
        bit = IOP_DMAC_DICR_BUS_ERROR;
        mask = &information.dma_dispatch[0];
    }
    else if (dma_bit(interrupt, &address, &bit))
    {
        bit <<= IOP_DMAC_DICR_FLAG_SHIFT;
        mask = &information.dma_dispatch[address == IOP_DMAC_DICR2];
    }
    else
    {
        return;
    }

    int saved;
    iop_cpu_suspend_interrupts(&saved);

    if (enabled)
    {
        *mask = *mask | bit;
    }
    else
    {
        *mask = *mask & ~bit;
    }

    iop_cpu_resume_interrupts(saved);
}

void iop_disable_interrupt_dispatch(int interrupt)
{
    set_dispatch((unsigned)interrupt, false);
}

void iop_enable_interrupt_dispatch(int interrupt)
{
    set_dispatch((unsigned)interrupt, true);
}

void iop_set_dma2_interrupt_handler_mask(int mask)
{
    dma_gate_mask = (u32)mask;
}

void iop_set_new_context_callback(void *callback)
{
    scheduler = callback;
}

void iop_reset_new_context_callback()
{
    scheduler = 0;
}

void iop_set_preemption_callback(void *callback)
{
    should_schedule = callback;
}

void iop_reset_preemption_callback()
{
    should_schedule = 0;
}

void *iop_get_intrman_internal_data()
{
    return &information;
}

static int invoke_handler(unsigned interrupt)
{
    const struct irq_slot *slot = &slots[interrupt];
    iop_interrupt_handler handler = (iop_interrupt_handler)(slot->handler_and_mode & ~3u);

    if (handler)
    {
        return handler(slot->argument);
    }

    return 0;
}

static void gate_dma(MAYBE_UNUSED u32 phase, MAYBE_UNUSED bool enabled)
{
#ifdef INTRMAN_VARIANT_I
    if (dma_gate_mask & phase)
    {
        iop_mmio_write32_sync(IOP_DMAC_ENABLE, enabled);
    }
#else
#endif
}

static void dispatch_dma_bank(uptr address, unsigned first, u32 dispatch)
{
    u32 value = iop_mmio_read32(address);
    u32 pending = ((value & dispatch) >> IOP_DMAC_DICR_FLAG_SHIFT) & IOP_DMAC_DICR_CHANNEL_BITS;

    if (address == IOP_DMAC_DICR && (value & dispatch & IOP_DMAC_DICR_BUS_ERROR))
    {
        iop_mmio_write32(address, (value & IOP_DMAC_DICR_SETTINGS) & ~IOP_DMAC_DICR_BUS_ERROR);
        invoke_handler(DMA_BUS_ERROR);
    }

    for (unsigned channel = 0; pending != 0; ++channel, pending >>= 1)
    {
        if (!(pending & 1u))
        {
            continue;
        }

        gate_dma(DMA_GATE_ACKNOWLEDGE, false);
        // Acknowledge this channel without clearing another channel's flag.
        iop_mmio_write32(address, (iop_mmio_read32(address) & IOP_DMAC_DICR_SETTINGS)
                                  | (1u << (IOP_DMAC_DICR_FLAG_SHIFT + channel)));
        gate_dma(DMA_GATE_HANDLER, true);
        int keep_enabled = invoke_handler(first + channel);
        gate_dma(DMA_GATE_HANDLER, false);

        if (!keep_enabled)
        {
            iop_disable_interrupt((int)(first + channel), 0);
        }

        gate_dma(DMA_GATE_ACKNOWLEDGE, true);
    }
}

static int dispatch_dma(MAYBE_UNUSED void *unused)
{
    gate_dma(DMA_GATE_DISPATCH, false);
    gate_dma(DMA_GATE_ACKNOWLEDGE, false);
    dispatch_dma_bank(IOP_DMAC_DICR, DMA_FIRST, information.dma_dispatch[0]);
#ifdef INTRMAN_VARIANT_I
    dispatch_dma_bank(IOP_DMAC_DICR2, DMA_SECOND, information.dma_dispatch[1] & DICR2_FLAGS);
#endif
    gate_dma(DMA_GATE_ACKNOWLEDGE, false);
    gate_dma(DMA_GATE_DISPATCH, true);
    return 1;
}

static void dispatch_interrupts(u32 cause, u32 status)
{
    u32 software = (cause & status) & (IOP_COP0_STATUS_IM_SOFTWARE0 | IOP_COP0_STATUS_IM_SOFTWARE1);

    if (software)
    {
        unsigned interrupt;

        if (software & IOP_COP0_STATUS_IM_SOFTWARE0)
        {
            interrupt = SOFTWARE_FIRST;
        }
        else
        {
            interrupt = SOFTWARE_FIRST + 1;
        }

        u32 bit = 1u << (8 + interrupt - SOFTWARE_FIRST);
        iop_cop0_write_cause(iop_cop0_read_cause() & ~bit);
        invoke_handler(interrupt);
        return;
    }

    u32 pending = iop_mmio_read32(INTERRUPT_STATUS)
                & iop_mmio_read32(INTERRUPT_MASK) & dispatch_mask;

    for (unsigned irq = 0; pending != 0; ++irq, pending >>= 1)
    {
        if (!(pending & 1u))
        {
            continue;
        }

        u32 bit = 1u << irq;
        u32 mask = iop_mmio_read32(INTERRUPT_MASK);
        iop_mmio_write32(INTERRUPT_MASK, mask & ~bit);
        iop_mmio_write32(INTERRUPT_STATUS, ~bit);

        if (invoke_handler(irq))
        {
            iop_mmio_write32(INTERRUPT_MASK, iop_mmio_read32(INTERRUPT_MASK) | bit);
        }

        break;
    }
}

static struct register_context *dispatch_syscall(struct register_context *frame)
{
    frame->program_counter += 4;

    switch (frame->v0)
    {
    case IOP_SYSCALL_DISABLE_INTERRUPTS:
        if ((frame->status & IOP_COP0_STATUS_PREVIOUS_INTERRUPTS) == IOP_COP0_STATUS_PREVIOUS_INTERRUPTS)
        {
            frame->v0 = IOP_COP0_STATUS_PREVIOUS_INTERRUPTS;
        }
        else
        {
            frame->v0 = 0;
        }

        frame->status &= ~(u32)IOP_COP0_STATUS_PREVIOUS_INTERRUPTS;
        break;
    case IOP_SYSCALL_ENABLE_INTERRUPTS:
        frame->status |= IOP_COP0_STATUS_PREVIOUS_INTERRUPTS;
        frame->v0 = 0;
        break;
    case IOP_SYSCALL_CALL_KERNEL_MODE:
    {
        int (*function)(u32, u32, u32) = (void *)(uptr)frame->a0;
        frame->v0 = (u32)function(frame->a1, frame->a2, frame->a3);
        break;
    }
    case IOP_SYSCALL_SUSPEND_INTERRUPTS:
        frame->v0 = frame->status & SAVED_INTERRUPT_STATE;
        frame->status &= ~(u32)IOP_COP0_STATUS_PREVIOUS_INTERRUPTS;
        break;
    case IOP_SYSCALL_RESUME_INTERRUPTS:
        frame->status = (frame->status & ~(u32)SAVED_INTERRUPT_STATE) | (frame->a0 & SAVED_INTERRUPT_STATE);
        frame->v0 = 0;
        break;
    case IOP_SYSCALL_SCHEDULE:
        frame->v0 = frame->a0;
        frame->v1 = frame->a1;
        frame->interrupt_control = frame->a2;

        if (scheduler)
        {
            return scheduler(frame);
        }

        break;
    default:
        frame->v0 = (u32)-1;
        break;
    }

    return frame;
}

struct register_context *intrman_dispatch(struct register_context *frame, u32 cause)
{
    frame->interrupt_control = iop_mmio_read32(INTERRUPT_CONTROL);

    if (cause & IOP_COP0_CAUSE_EXCEPTION_CODE)
    {
        return dispatch_syscall(frame);
    }

    iop_mmio_write32(INTERRUPT_CONTROL, frame->interrupt_control);
    ++active_interrupts;
    dispatch_interrupts(cause, frame->status);
    --active_interrupts;

    if (!active_interrupts && scheduler && should_schedule && should_schedule(0))
    {
        return scheduler(frame);
    }

    return frame;
}

int intrman_deinit()
{
    iop_mmio_write32(INTERRUPT_MASK, 0);
    iop_mmio_write32(IOP_DMAC_DICR, IOP_DMAC_DICR_FLAGS);
#ifdef INTRMAN_VARIANT_I
    iop_mmio_write32(IOP_DMAC_DICR2, IOP_DMAC_DICR_FLAGS);
#endif
    return 0;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    u32 processor = iop_cop0_read_processor_id();
    bool primary = processor < 16
        || (iop_mmio_read32(IOP_CONFIGURATION) & IOP_CONFIGURATION_BIT3) != 0;
#ifdef INTRMAN_VARIANT_P
    if (!primary)
    {
        return IOP_MODULE_NON_RESIDENT;
    }
#else
    if (primary)
    {
        return IOP_MODULE_NON_RESIDENT;
    }
#endif
    intrman_deinit();

    if (iop_register_exception_handler(IOP_EXCEPTION_INTERRUPT, &intrman_interrupt) < 0)
    {
        log_error("interrupt manager initialization failed");
        return IOP_MODULE_NON_RESIDENT;
    }

    if (iop_register_exception_handler(IOP_EXCEPTION_SYSCALL, &intrman_syscall) < 0)
    {
        log_error("interrupt manager initialization failed");
        return IOP_MODULE_NON_RESIDENT;
    }

    if (iop_register_interrupt_handler(DMA_IRQ, 1, dispatch_dma, 0) < 0)
    {
        log_error("interrupt manager initialization failed");
        return IOP_MODULE_NON_RESIDENT;
    }

    if (iop_register_library_entries(iop_intrman_exports()) != 0)
    {
        log_error("interrupt manager initialization failed");
        return IOP_MODULE_NON_RESIDENT;
    }

    log_info("interrupt manager initialized");
    return IOP_MODULE_RESIDENT;
}
