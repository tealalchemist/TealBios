// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// SIO2MAN exports the SIO2 controller registers and transfers that the pad and
// memory card drivers use.

#include <common/compiler.h>
#include <iop/dmacman/dmacman.h>
#include <iop/intrman/intrman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sio2man/sio2man.h>
#include <iop/threadman/thbase.h>
#include <iop/threadman/thevent.h>
#include <iop/threadman/thsemap.h>
#include <iop/hw/mmio.h>

#define SIO2_BASE ((uptr)0xbf808200u)

enum
{
    SIO2_IRQ = 17,
    PAD_REQUEST = 1,
    PAD_READY = 2,
    CARD_REQUEST = 4,
    CARD_READY = 8,
    TRANSFER_REQUEST = 16,
    TRANSFER_COMPLETE = 32,
    TRANSFER_RELEASE = 64,
    HARDWARE_COMPLETE = 128,
};

struct iop_module_identity _irx_id =
{
    .name = "TealBios SIO2MAN",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void *iop_sio2man_exports();

static int transfer_owner;
static int transfer_event;
static int interrupt_event;
static int worker;
static struct iop_sio2_transfer *volatile pending_transfer;

// These exports exchange raw SIO2 register words with callers.
// Each getter and setter uses the register's 32-bit MMIO access.
void sio2_set_control(u32 value)
{
    iop_mmio_write32(SIO2_BASE + 0x68, value);
}

u32 sio2_get_control()
{
    return iop_mmio_read32(SIO2_BASE + 0x68);
}

u32 sio2_get_status_6c()
{
    return iop_mmio_read32(SIO2_BASE + 0x6c);
}

u32 sio2_get_status_70()
{
    return iop_mmio_read32(SIO2_BASE + 0x70);
}

u32 sio2_get_status_74()
{
    return iop_mmio_read32(SIO2_BASE + 0x74);
}

void sio2_set_aux_78(u32 value)
{
    iop_mmio_write32(SIO2_BASE + 0x78, value);
}

u32 sio2_get_aux_78()
{
    return iop_mmio_read32(SIO2_BASE + 0x78);
}

void sio2_set_aux_7c(u32 value)
{
    iop_mmio_write32(SIO2_BASE + 0x7c, value);
}

u32 sio2_get_aux_7c()
{
    return iop_mmio_read32(SIO2_BASE + 0x7c);
}

void sio2_set_irq_status(u32 value)
{
    iop_mmio_write32(SIO2_BASE + 0x80, value);
}

u32 sio2_get_irq_status()
{
    return iop_mmio_read32(SIO2_BASE + 0x80);
}

void sio2_set_port_control0(u32 index, u32 value)
{
    if (index < 4)
    {
        iop_mmio_write32(SIO2_BASE + 0x40 + index * 8, value);
    }
}

u32 sio2_get_port_control0(u32 index)
{
    if (index < 4)
    {
        return iop_mmio_read32(SIO2_BASE + 0x40 + index * 8);
    }

    return 0;
}

void sio2_set_port_control1(u32 index, u32 value)
{
    if (index < 4)
    {
        iop_mmio_write32(SIO2_BASE + 0x44 + index * 8, value);
    }
}

u32 sio2_get_port_control1(u32 index)
{
    if (index < 4)
    {
        return iop_mmio_read32(SIO2_BASE + 0x44 + index * 8);
    }

    return 0;
}

void sio2_set_command(u32 index, u32 value)
{
    if (index < 16)
    {
        iop_mmio_write32(SIO2_BASE + 0x0 + index * 4, value);
    }
}

u32 sio2_get_command(u32 index)
{
    if (index < 16)
    {
        return iop_mmio_read32(SIO2_BASE + 0x0 + index * 4);
    }

    return 0;
}

void sio2_write_fifo(u8 value)
{
    iop_mmio_write8(SIO2_BASE + 0x60, value);
}

u8 sio2_read_fifo()
{
    return iop_mmio_read8(SIO2_BASE + 0x64);
}

static void wait_and_clear(int event, u32 bit)
{
    iop_wait_event_flag(event, bit, IOP_EVENT_WAIT_AND, 0);
    iop_clear_event_flag(event, ~bit);
}

void iop_sio2_pad_transfer_initialize()
{
    iop_wait_semaphore(transfer_owner);
    iop_set_event_flag(transfer_event, PAD_REQUEST);
    wait_and_clear(transfer_event, PAD_READY);
}

void iop_sio2_memory_card_transfer_initialize()
{
    iop_wait_semaphore(transfer_owner);
    iop_set_event_flag(transfer_event, CARD_REQUEST);
    wait_and_clear(transfer_event, CARD_READY);
}

int iop_sio2_transfer(struct iop_sio2_transfer *transfer)
{
    pending_transfer = transfer;
    iop_set_event_flag(transfer_event, TRANSFER_REQUEST);
    wait_and_clear(transfer_event, TRANSFER_COMPLETE);
    iop_set_event_flag(transfer_event, TRANSFER_RELEASE);
    iop_signal_semaphore(transfer_owner);
    return 1;
}

static void start_dma(u32 channel, const struct iop_sio2_dma_argument *dma,
                      int direction)
{
    if (dma->address)
    {
        iop_dma_set_slice(channel, dma->address, dma->size, dma->count,
                          direction);
        iop_dma_start(channel);
    }
}

static void execute_transfer(struct iop_sio2_transfer *transfer)
{
    sio2_set_control(sio2_get_control() | IOP_SIO2_CONTROL_BITS_2_3);

    for (u32 port = 0; port < ARRAY_SIZE(transfer->port_control0); ++port)
    {
        sio2_set_port_control0(port, transfer->port_control0[port]);
        sio2_set_port_control1(port, transfer->port_control1[port]);
    }

    for (u32 command = 0; command < ARRAY_SIZE(transfer->commands); ++command)
    {
        sio2_set_command(command, transfer->commands[command]);
    }

    for (u32 byte = 0; byte < transfer->input_size; ++byte)
    {
        sio2_write_fifo(transfer->input[byte]);
    }

    start_dma(IOP_DMA_SIO2_IN, &transfer->input_dma, 1);
    start_dma(IOP_DMA_SIO2_OUT, &transfer->output_dma, 0);
    sio2_set_control(sio2_get_control() | IOP_SIO2_CONTROL_START);
    wait_and_clear(interrupt_event, HARDWARE_COMPLETE);

    transfer->status_6c = sio2_get_status_6c();
    transfer->status_70 = sio2_get_status_70();
    transfer->status_74 = sio2_get_status_74();

    for (u32 byte = 0; byte < transfer->output_size; ++byte)
    {
        transfer->output[byte] = sio2_read_fifo();
    }
}

static void transfer_worker(MAYBE_UNUSED void *argument)
{
    for (;;)
    {
        u32 requests = 0;
        iop_wait_event_flag(transfer_event, PAD_REQUEST | CARD_REQUEST,
                            IOP_EVENT_WAIT_OR, &requests);
        u32 request;

        if (requests & PAD_REQUEST)
        {
            request = PAD_REQUEST;
        }
        else
        {
            request = CARD_REQUEST;
        }

        iop_clear_event_flag(transfer_event, ~request);
        u32 ready;

        if (request == PAD_REQUEST)
        {
            ready = PAD_READY;
        }
        else
        {
            ready = CARD_READY;
        }

        iop_set_event_flag(transfer_event,
                           ready);
        wait_and_clear(transfer_event, TRANSFER_REQUEST);
        execute_transfer(pending_transfer);
        iop_set_event_flag(transfer_event, TRANSFER_COMPLETE);
        wait_and_clear(transfer_event, TRANSFER_RELEASE);
    }
}

static int interrupt_handler(MAYBE_UNUSED void *argument)
{
    sio2_set_irq_status(sio2_get_irq_status());
    iop_set_event_flag_interrupt(interrupt_event, HARDWARE_COMPLETE);
    return 1;
}

static void release_hardware()
{
    int state;
    iop_cpu_suspend_interrupts(&state);
    iop_disable_interrupt(SIO2_IRQ, 0);
    iop_release_interrupt_handler(SIO2_IRQ);
    iop_cpu_resume_interrupts(state);
    iop_dma_disable_channel(IOP_DMA_SIO2_IN);
    iop_dma_disable_channel(IOP_DMA_SIO2_OUT);
}

int sio2man_deinit()
{
    iop_terminate_thread(worker);
    release_hardware();
    iop_delete_thread(worker);
    iop_delete_event_flag(interrupt_event);
    iop_delete_event_flag(transfer_event);
    iop_delete_semaphore(transfer_owner);
    return 0;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    struct iop_semaphore_parameters owner =
    {
        .initial_count = 1,
        .maximum_count = 1,
    };

    struct iop_event_flag_parameters event = {.attributes = IOP_EVENT_MULTIPLE_WAITERS};

    struct iop_thread_parameters thread =
    {
        .attributes = IOP_THREAD_C,
        .entry = transfer_worker,
        .stack_size = 0x2000,
        .priority = 24,
    };

    int state;

    transfer_owner = iop_create_semaphore(&owner);

    if (transfer_owner < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    transfer_event = iop_create_event_flag(&event);

    if (transfer_event < 0)
    {
        goto delete_transfer_owner;
    }

    interrupt_event = iop_create_event_flag(&event);

    if (interrupt_event < 0)
    {
        goto delete_transfer_event;
    }

    worker = iop_create_thread(&thread);

    if (worker < 0)
    {
        goto delete_interrupt_event;
    }

    sio2_set_control(IOP_SIO2_CONTROL_INITIAL);
    iop_cpu_suspend_interrupts(&state);
    int result = iop_register_interrupt_handler(SIO2_IRQ, 1,
                                                interrupt_handler, 0);

    if (result >= 0)
    {
        iop_enable_interrupt(SIO2_IRQ);
    }

    iop_cpu_resume_interrupts(state);

    if (result < 0)
    {
        goto delete_worker;
    }

    iop_dma_set_priority(IOP_DMA_SIO2_IN, 3);
    iop_dma_set_priority(IOP_DMA_SIO2_OUT, 3);
    iop_dma_enable_channel(IOP_DMA_SIO2_IN);
    iop_dma_enable_channel(IOP_DMA_SIO2_OUT);

    if (iop_start_thread(worker, 0) < 0)
    {
        goto release_irq;
    }

    if (iop_register_library_entries(iop_sio2man_exports()) == 0)
    {
        return IOP_MODULE_RESIDENT;
    }

    iop_terminate_thread(worker);
release_irq:
    release_hardware();
delete_worker:
    iop_delete_thread(worker);
delete_interrupt_event:
    iop_delete_event_flag(interrupt_event);
delete_transfer_event:
    iop_delete_event_flag(transfer_event);
delete_transfer_owner:
    iop_delete_semaphore(transfer_owner);
    return IOP_MODULE_NON_RESIDENT;
}
