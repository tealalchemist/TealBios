// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

// Transfer attributes. Bits 1 and 4 are named by position.
enum
{
    IOP_SIF_DMA_ATTRIBUTE_BIT1 = 0x02,
    IOP_SIF_DMA_INTERRUPT_EE = 0x04,
    IOP_SIF_DMA_ATTRIBUTE_BIT4 = 0x10,
};

struct iop_sif_dma_transfer
{
    void *source;
    void *destination;
    int size;
    int attributes;
};

STATIC_ASSERT(sizeof(struct iop_sif_dma_transfer) == 16,
              "SIF DMA transfer ABI changed");

void iop_sif_init();
void iop_sif_shutdown();
int iop_sif_check_init();
void iop_sif_set_dma_chain();
int iop_sif_set_dma(struct iop_sif_dma_transfer *transfers, int count);
int iop_sif_dma_status(int transfer_id);
int iop_sif_set_one_dma(void *source, void *destination, int size,
                        int attributes);
void iop_sif_send_sync();
int iop_sif_is_sending();
int iop_sif_dma0_transfer(void *address, int size, int attributes);
void iop_sif_dma0_sync();
int iop_sif_dma0_sending();
int iop_sif_dma1_transfer(void *address, int size, int attributes);
void iop_sif_dma1_sync();
int iop_sif_dma1_sending();
int iop_sif_dma2_transfer(void *address, int size, int attributes);
void iop_sif_dma2_sync();
int iop_sif_dma2_sending();
u32 iop_sif_get_ms_flag();
u32 iop_sif_set_ms_flag(u32 value);
u32 iop_sif_get_sm_flag();
u32 iop_sif_set_sm_flag(u32 value);
u32 iop_sif_get_main_address();
u32 iop_sif_get_sub_address();
u32 iop_sif_set_sub_address(u32 value);
void iop_sif_interrupt_main();
void iop_sif_set_dma_interrupt_handler(void (*handler)(void *),
                                       void *argument);
void iop_sif_reset_dma_interrupt_handler();
