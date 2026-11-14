// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/intrman/intrman.h>
#include <iop/sifman/sifman.h>
#include <iop/threadman/thbase.h>
#include <iop/shared/sif_transfer.h>

enum
{
    QUEUE_ATTEMPTS = 100,
    POLL_US = 100,
};

static int queue_transfer(struct iop_sif_dma_transfer *transfer)
{
    for (int attempt = 0; attempt < QUEUE_ATTEMPTS; ++attempt)
    {
        int interrupt_state;
        iop_cpu_suspend_interrupts(&interrupt_state);
        const int dma_id = iop_sif_set_dma(transfer, 1);
        iop_cpu_resume_interrupts(interrupt_state);

        if (dma_id != 0)
        {
            return dma_id;
        }

        iop_delay_thread(POLL_US);
    }

    return 0;
}

bool sif_transfer_to_ee(const void *source, u32 destination, u32 size)
{
    if (size == 0)
    {
        return true;
    }

    struct iop_sif_dma_transfer transfer =
    {
        .source = (void *)source,
        .destination = (void *)(uptr)destination,
        .size = (int)size,
        .attributes = 0,
    };

    const int dma_id = queue_transfer(&transfer);

    if (dma_id == 0)
    {
        return false;
    }

    // The source belongs to DMA until the transfer completes, so this wait
    // has no limit.
    while (iop_sif_dma_status(dma_id) >= 0)
    {
        iop_delay_thread(POLL_US);
    }

    return true;
}
