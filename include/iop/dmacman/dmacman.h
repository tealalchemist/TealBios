// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

enum iop_dma_channel
{
    IOP_DMA_MDEC_IN = 0,
    IOP_DMA_MDEC_OUT = 1,
    IOP_DMA_SIF2 = 2,
    IOP_DMA_CDVD = 3,
    IOP_DMA_SPU = 4,
    IOP_DMA_PIO = 5,
    IOP_DMA_OTC = 6,
    IOP_DMA_SPU2 = 7,
    IOP_DMA_DEV9 = 8,
    IOP_DMA_SIF0 = 9,
    IOP_DMA_SIF1 = 10,
    IOP_DMA_SIO2_IN = 11,
    IOP_DMA_SIO2_OUT = 12,
    IOP_DMA_FDMA0 = 13,
    IOP_DMA_FDMA1 = 14,
    IOP_DMA_FDMA2 = 15,
    IOP_DMA_CPU = 67,
    IOP_DMA_USB = 85,
};

void iop_dma_set_memory_address(u32 channel, u32 value);
u32 iop_dma_get_memory_address(u32 channel);
void iop_dma_set_block_control(u32 channel, u32 value);
u32 iop_dma_get_block_control(u32 channel);
void iop_dma_set_channel_control(u32 channel, u32 value);
u32 iop_dma_get_channel_control(u32 channel);
void iop_dma_set_tag_address(u32 channel, u32 value);
u32 iop_dma_get_tag_address(u32 channel);
void iop_dma_set_channel_auxiliary(u32 channel, u32 value);
u32 iop_dma_get_channel_auxiliary(u32 channel);

void iop_dma_set_priority_control(u32 value);
u32 iop_dma_get_priority_control();
void iop_dma_set_priority_control2(u32 value);
u32 iop_dma_get_priority_control2();
void iop_dma_set_priority_control3(u32 value);
u32 iop_dma_get_priority_control3();
void iop_dma_set_interrupt_control(u32 value);
u32 iop_dma_get_interrupt_control();
void iop_dma_set_interrupt_control2(u32 value);
u32 iop_dma_get_interrupt_control2();
void iop_dma_set_register_157c(u32 value);
u32 iop_dma_get_register_157c();
void iop_dma_set_register_1578(u32 value);
u32 iop_dma_get_register_1578();

int iop_dma_set_slice(u32 channel, void *address, u32 size, u32 count,
                      int direction);
int iop_dma_set_chained_spu_sif0(u32 channel, u32 size, u32 tag_address);
int iop_dma_set_sif0(u32 channel, u32 size, u32 tag_address);
int iop_dma_set_sif1(u32 channel, u32 size);
void iop_dma_start(u32 channel);
void iop_dma_set_priority(u32 channel, u32 priority);
void iop_dma_enable_channel(u32 channel);
void iop_dma_disable_channel(u32 channel);
