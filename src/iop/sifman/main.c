// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// SIFMAN drives the SIF, the link between the EE and IOP: DMA to and from the
// EE, and the shared mailbox and flag registers.

#include <common/compiler.h>
#include <common/log.h>
#include <common/types.h>
#include <iop/intrman/intrman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sifman/sifman.h>
#include <iop/hw/addresses.h>
#include <iop/hw/config.h>
#include <iop/hw/dmac.h>
#include <iop/hw/mmio.h>
#include <iop/hw/sif.h>
#include <ipc/sif.h>

#define SIF_DMA_TAG_LIMIT 32
#define SIF_DMA_PHYSICAL_MASK 0x00ffffffu
#define SIF_DMA_BLOCK_WORDS 32u

// The IOP half of a tag. Bit 30 is named by position.
#define SIF_TAG_BIT30 0x40000000u
#define SIF_TAG_LAST 0x80000000u

// The EE half of a tag is an EE DMA tag: ID cnt, with an optional interrupt.
#define SIF_EE_TAG_CNT 0x10000000u
#define SIF_EE_TAG_IRQ 0x80000000u

// Priority control slots of the SIF channels.
#define DPCR_SIF2_SLOT 2
#define DPCR2_SIF0_SLOT 2
#define DPCR2_SIF1_SLOT 3

struct sif_dma_tag
{
    u32 source;
    u32 words;
    u32 control;
    u32 destination;
};

struct sif_dma_state
{
    u16 pending_sequence;
    u16 pending_count;
    unsigned pending_bank;
    struct sif_dma_tag tags[2][SIF_DMA_TAG_LIMIT];
    void (*interrupt_handler)(void *argument);
    void *interrupt_argument;
};

static struct sif_dma_state dma_state ALIGN(16);
static int initialized;
static int dma2_initialized;

struct iop_module_identity _irx_id =
{
    .name = "TealBios SIFMAN",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void *iop_sifman_exports();

static u32 stable_read(uptr address)
{
    u32 previous = iop_mmio_read32(address);
    u32 current;

    do
    {
        current = iop_mmio_read32(address);

        if (current == previous)
        {
            return current;
        }

        previous = current;
    } while (1);
}

static void enable_sbus_channel(u32 bit)
{
    u32 control = iop_mmio_read32(IOP_SBUS_CONTROL);

    if ((control & bit) == 0)
    {
        iop_mmio_write32(IOP_SBUS_CONTROL, bit);
    }
}

// Called with IOP interrupts suspended or from the DMA interrupt handler.
static void start_pending_dma(struct sif_dma_state *state)
{
    if (state->pending_count == 0)
    {
        return;
    }

    if ((iop_mmio_read32(IOP_DMAC_SIF0_CHCR) & IOP_DMAC_CHCR_START) != 0)
    {
        return;
    }

    struct sif_dma_tag *tags = state->tags[state->pending_bank];
    state->pending_bank ^= 1;
    state->pending_count = 0;
    ++state->pending_sequence;

    enable_sbus_channel(IOP_SBUS_CONTROL_SIF0);
    iop_mmio_write32(IOP_DMAC_SIF0_CHCR, 0);
    iop_mmio_write32(IOP_DMAC_SIF0_TADR,
                     (u32)(uptr)tags & SIF_DMA_PHYSICAL_MASK);
    iop_mmio_write16(IOP_DMAC_SIF0_BCR, SIF_DMA_BLOCK_WORDS);
    iop_mmio_write32_sync(IOP_DMAC_SIF0_CHCR, IOP_DMAC_CHCR_START | IOP_DMAC_CHCR_BIT8 | IOP_DMAC_CHCR_MODE_CHAIN
                                                | IOP_DMAC_CHCR_FROM_RAM);
}

static int dma_interrupt(void *argument)
{
    struct sif_dma_state *state = argument;

    if (state->interrupt_handler != 0)
    {
        state->interrupt_handler(state->interrupt_argument);
    }

    start_pending_dma(state);
    return 1;
}

static void initialize_dma_state()
{
    int interrupt_state;
    int result;

    dma_state.pending_sequence = 1;
    dma_state.pending_count = 0;
    dma_state.pending_bank = 0;
    dma_state.interrupt_handler = 0;
    dma_state.interrupt_argument = 0;

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = iop_register_interrupt_handler(IOP_INTERRUPT_DMA_SIF0, 1,
                                            dma_interrupt, &dma_state);

    if (result != 0)
    {
        log_error("IRQ %d registration failed: %d",
                  IOP_INTERRUPT_DMA_SIF0, result);
    }

    result = iop_enable_interrupt(IOP_INTERRUPT_DMA_ENABLE |
                                  IOP_INTERRUPT_DMA_SIF0);

    if (result != 0)
    {
        log_error("IRQ %d enable failed: %d", IOP_INTERRUPT_DMA_SIF0, result);
    }

    iop_cpu_resume_interrupts(interrupt_state);
}

int iop_sif_stub()
{
    return 0;
}

void iop_sif_dma2_init()
{
    u32 value;

    if (dma2_initialized)
    {
        return;
    }

    iop_mmio_write32(IOP_DMAC_SIF2_CHCR, 0);
    value = iop_mmio_read32(IOP_DMAC_DPCR);
    iop_mmio_write32(IOP_DMAC_DPCR, value | IOP_DMAC_DPCR_FIELD(DPCR_SIF2_SLOT, IOP_DMAC_DPCR_ENABLE));
    dma2_initialized = 1;
}

void iop_sif_init()
{
    int interrupt_state;
    u32 interrupt_status;

    if (initialized)
    {
        return;
    }

    log_info("initializing SIF hardware");
    iop_mmio_write32(IOP_DMAC_DPCR2, iop_mmio_read32(IOP_DMAC_DPCR2)
                                          | IOP_DMAC_DPCR_FIELD(DPCR2_SIF0_SLOT, IOP_DMAC_DPCR_ENABLE)
                                          | IOP_DMAC_DPCR_FIELD(DPCR2_SIF1_SLOT, IOP_DMAC_DPCR_ENABLE));
    iop_mmio_write32(IOP_DMAC_SIF0_CHCR, 0);
    iop_mmio_write32(IOP_DMAC_SIF1_CHCR, 0);
    iop_sif_dma2_init();

    interrupt_status = iop_mmio_read32(IOP_CONFIGURATION);

    if ((interrupt_status & IOP_CONFIGURATION_BIT4) != 0)
    {
        iop_mmio_write32(IOP_CONFIGURATION,
                         interrupt_status | IOP_CONFIGURATION_BIT4);
    }

    iop_mmio_write32(IOP_CONFIGURATION,
                     iop_mmio_read32(IOP_CONFIGURATION) | IOP_CONFIGURATION_BIT0);

    initialize_dma_state();

    iop_cpu_suspend_interrupts(&interrupt_state);

    while ((stable_read(IOP_SBUS_MS_FLAG) & SIF_STATUS_INITIALIZED) == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        iop_cpu_suspend_interrupts(&interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);

    iop_sif_set_dma_chain();
    iop_sif_set_sub_address(0);
    iop_mmio_write32_sync(IOP_SBUS_SM_FLAG, SIF_STATUS_INITIALIZED);
    initialized = 1;

    log_info("initialized: ms=%08x sm=%08x sub=%08x",
             stable_read(IOP_SBUS_MS_FLAG), stable_read(IOP_SBUS_SM_FLAG),
             iop_sif_get_sub_address());
}

void iop_sif_shutdown()
{
    int interrupt_state;
    int disable_state;

    iop_cpu_suspend_interrupts(&interrupt_state);
    iop_disable_interrupt(IOP_INTERRUPT_DMA_SIF0, &disable_state);
    iop_release_interrupt_handler(IOP_INTERRUPT_DMA_SIF0);
    iop_mmio_write32(IOP_DMAC_SIF0_CHCR, 0);
    iop_mmio_write32(IOP_DMAC_SIF1_CHCR, 0);
    initialized = 0;
    iop_cpu_resume_interrupts(interrupt_state);
    log_info("shut down");
}

int iop_sif_check_init()
{
    return initialized;
}

void iop_sif_set_dma_chain()
{
    enable_sbus_channel(IOP_SBUS_CONTROL_SIF1);
    iop_mmio_write32(IOP_DMAC_SIF1_CHCR, 0);
    iop_mmio_write16(IOP_DMAC_SIF1_BCR, SIF_DMA_BLOCK_WORDS);
    iop_mmio_write32(IOP_DMAC_SIF1_CHCR, IOP_DMAC_CHCR_START | IOP_DMAC_CHCR_BIT30 | IOP_DMAC_CHCR_BIT8
                                         | IOP_DMAC_CHCR_MODE_SLICE);
}

static void build_dma_tag(struct sif_dma_tag *tag,
                          const struct iop_sif_dma_transfer *transfer,
                          int last)
{
    u32 size = (u32)transfer->size;
    u32 source = (u32)(uptr)transfer->source & SIF_DMA_PHYSICAL_MASK;

    if ((transfer->attributes & IOP_SIF_DMA_ATTRIBUTE_BIT1) != 0)
    {
        source |= SIF_TAG_BIT30;
    }

    if (last)
    {
        source |= SIF_TAG_LAST;
    }

    tag->source = source;
    tag->words = ((size + 3u) >> 2) & SIF_DMA_PHYSICAL_MASK;
    tag->control = SIF_EE_TAG_CNT | ((size + 15u) >> 4);

    if ((transfer->attributes & IOP_SIF_DMA_INTERRUPT_EE) != 0)
    {
        tag->control |= SIF_EE_TAG_IRQ;
    }

    tag->destination = iop_physical((uptr)transfer->destination);
}

int iop_sif_set_dma(struct iop_sif_dma_transfer *transfers, int count)
{
    int index;
    int interrupt_state;

    if (transfers == 0 || count <= 0 || count > SIF_DMA_TAG_LIMIT)
    {
        log_warning("rejected DMA request: transfers=%p count=%d",
                    transfers, count);
        return 0;
    }

    for (index = 0; index < count; ++index)
    {
        if (transfers[index].size <= 0)
        {
            log_warning("rejected DMA transfer %d with size %d",
                        index, transfers[index].size);
            return 0;
        }
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    // Grandia II still stalled after the stream buffer allocation succeeded.
    // Stock and TealBios DMA traces showed that submitting while DMA was
    // active needed to queue the transfers for the next chain.
    const unsigned first = dma_state.pending_count;

    if ((unsigned)count > SIF_DMA_TAG_LIMIT - first)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return 0;
    }

    struct sif_dma_tag *tags = dma_state.tags[dma_state.pending_bank];

    if (first != 0)
    {
        tags[first - 1].source &= ~SIF_TAG_LAST;
    }

    for (index = 0; index < count; ++index)
    {
        build_dma_tag(&tags[first + index], &transfers[index], index == count - 1);
    }

    const u32 transfer_id = ((u32)dma_state.pending_sequence << 16)
                          | (first << 8) | (u32)count;
    dma_state.pending_count = first + count;
    start_pending_dma(&dma_state);
    iop_cpu_resume_interrupts(interrupt_state);

    return transfer_id;
}

int iop_sif_dma_status(int transfer_id)
{
    const u16 sequence = (u16)((u32)transfer_id >> 16);
    int interrupt_state;
    int status = -1;

    iop_cpu_suspend_interrupts(&interrupt_state);
    start_pending_dma(&dma_state);
    const bool next_pending = (u16)(sequence + 1) == dma_state.pending_sequence;

    if (dma_state.pending_count != 0 && sequence == dma_state.pending_sequence)
    {
        status = 0;
    }
    else if (next_pending && (iop_mmio_read32(IOP_DMAC_SIF0_CHCR) & IOP_DMAC_CHCR_START) != 0)
    {
        status = 1;
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return status;
}

int iop_sif_set_one_dma(void *source, void *destination, int size,
                        int attributes)
{
    struct iop_sif_dma_transfer transfer =
    {
        .source = source,
        .destination = destination,
        .size = size,
        .attributes = attributes,
    };

    return iop_sif_set_dma(&transfer, 1);
}

void iop_sif_send_sync()
{
    while (iop_sif_is_sending())
    {
    }
}

int iop_sif_is_sending()
{
    return iop_mmio_read32(IOP_DMAC_SIF0_CHCR) & IOP_DMAC_CHCR_START;
}

static int direct_dma(uptr madr, uptr bcr, uptr chcr, u32 sbus_bit,
                      void *address, int size, int attributes)
{
    u32 blocks = ((u32)size + 3u) >> 2;
    u32 control;

    if ((attributes & IOP_SIF_DMA_ATTRIBUTE_BIT4) != 0)
    {
        control = IOP_DMAC_CHCR_START | IOP_DMAC_CHCR_BIT30 | IOP_DMAC_CHCR_MODE_SLICE;
    }
    else
    {
        control = IOP_DMAC_CHCR_START | IOP_DMAC_CHCR_MODE_SLICE;
    }

    enable_sbus_channel(sbus_bit);
    iop_mmio_write32(chcr, 0);
    iop_mmio_write32(madr, (u32)(uptr)address & SIF_DMA_PHYSICAL_MASK);
    iop_mmio_write16(bcr, SIF_DMA_BLOCK_WORDS);
    iop_mmio_write16(bcr + 2, (u16)((blocks + SIF_DMA_BLOCK_WORDS - 1u) / SIF_DMA_BLOCK_WORDS));
    iop_mmio_write32(chcr, control);
    return 0;
}

void iop_sif_dma0_sync()
{
    while (iop_sif_dma0_sending())
{
}
}

int iop_sif_dma0_sending()
{
    return iop_mmio_read32(IOP_DMAC_SIF0_CHCR) & IOP_DMAC_CHCR_START;
}

int iop_sif_dma0_transfer(void *address, int size, int attributes)
{
    return direct_dma(IOP_DMAC_SIF0_MADR, IOP_DMAC_SIF0_BCR,
                    IOP_DMAC_SIF0_CHCR, IOP_SBUS_CONTROL_SIF0,
                    address, size, attributes);
}

void iop_sif_dma1_sync()
{
    while (iop_sif_dma1_sending())
{
}
}

int iop_sif_dma1_sending()
{
    return iop_mmio_read32(IOP_DMAC_SIF1_CHCR) & IOP_DMAC_CHCR_START;
}

int iop_sif_dma1_transfer(void *address, int size, int attributes)
{
    return direct_dma(IOP_DMAC_SIF1_MADR, IOP_DMAC_SIF1_BCR,
                    IOP_DMAC_SIF1_CHCR, IOP_SBUS_CONTROL_SIF1,
                    address, size, attributes);
}

void iop_sif_dma2_sync()
{
    while (iop_sif_dma2_sending())
{
}
}

int iop_sif_dma2_sending()
{
    return iop_mmio_read32(IOP_DMAC_SIF2_CHCR) & IOP_DMAC_CHCR_START;
}

int iop_sif_dma2_transfer(void *address, int size, int attributes)
{
    return direct_dma(IOP_DMAC_SIF2_MADR, IOP_DMAC_SIF2_BCR, IOP_DMAC_SIF2_CHCR,
                    IOP_SBUS_CONTROL_SIF2, address, size, attributes);
}

u32 iop_sif_get_ms_flag()
{
    return stable_read(IOP_SBUS_MS_FLAG);
}

u32 iop_sif_set_ms_flag(u32 value)
{
    iop_mmio_write32(IOP_SBUS_MS_FLAG, value);
    return iop_sif_get_ms_flag();
}

u32 iop_sif_get_sm_flag()
{
    return stable_read(IOP_SBUS_SM_FLAG);
}

u32 iop_sif_set_sm_flag(u32 value)
{
    iop_mmio_write32(IOP_SBUS_SM_FLAG, value);
    return iop_sif_get_sm_flag();
}

u32 iop_sif_get_main_address()
{
    return iop_mmio_read32(IOP_SBUS_MAIN_ADDRESS);
}

u32 iop_sif_get_sub_address()
{
    return iop_mmio_read32(IOP_SBUS_SUB_ADDRESS);
}

u32 iop_sif_set_sub_address(u32 value)
{
    iop_mmio_write32(IOP_SBUS_SUB_ADDRESS, value);
    return iop_sif_get_sub_address();
}

void iop_sif_interrupt_main()
{
    u32 value = iop_mmio_read32(IOP_CONFIGURATION);
    iop_mmio_write32(IOP_CONFIGURATION, value | IOP_CONFIGURATION_INTERRUPT_EE);
    iop_mmio_write32_sync(IOP_CONFIGURATION, iop_mmio_read32(IOP_CONFIGURATION) & ~IOP_CONFIGURATION_INTERRUPT_EE);
}

void iop_sif_set_dma_interrupt_handler(void (*handler)(void *),
                                       void *argument)
{
    dma_state.interrupt_handler = handler;
    dma_state.interrupt_argument = argument;
}

void iop_sif_reset_dma_interrupt_handler()
{
    dma_state.interrupt_handler = 0;
    dma_state.interrupt_argument = 0;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (iop_register_library_entries(iop_sifman_exports()) != 0)
    {
        log_error("failed to register exports");
        return IOP_MODULE_NON_RESIDENT;
    }

    log_info("exports registered");
    return IOP_MODULE_RESIDENT;
}
