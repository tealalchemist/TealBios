// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

EXTERN_C_BEGIN

// Register IDs for ee_sif_get_register and ee_sif_set_register. These four
// name the SIF hardware registers.
enum ee_sif_register
{
    EE_SIF_REGISTER_MAIN_ADDRESS = 1,
    EE_SIF_REGISTER_SUB_ADDRESS = 2,
    EE_SIF_REGISTER_MAIN_FLAG = 3,
    EE_SIF_REGISTER_SUB_FLAG = 4,
};

// IDs with bit 31 set name the kernel's own software registers, not the
// hardware ones above.
enum
{
    EE_SIF_SYSTEM_REGISTER_SUB_ADDRESS = 0x80000000,
    EE_SIF_SYSTEM_REGISTER_MAIN_ADDRESS = 0x80000001,
    EE_SIF_SYSTEM_REGISTER_RPC_INITIALIZED = 0x80000002,
};

typedef struct ee_sif_dma_transfer
{
    u32 source;
    u32 destination;
    s32 size;
    s32 attributes;
} ee_sif_dma_transfer;

STATIC_ASSERT(sizeof(ee_sif_dma_transfer) == 16,
              "SIF DMA transfer ABI size changed");

s32 ee_sif_dma_status(s32 transfer_id);
s32 ee_sif_set_dma(ee_sif_dma_transfer *transfers, s32 count);
void ee_sif_enable_receive_chain();
s32 ee_sif_set_register(u32 register_id, s32 value);
s32 ee_sif_get_register(u32 register_id);
void ee_sif_writeback_data_cache();
bool ee_sif_wait_for_boot_complete(u32 attempts);
bool ee_sif_reboot_iop(const char *command, u32 mode, u32 attempts);
bool ee_sif_wait_for_sub_address(u32 *address, u32 attempts);
// Send a packet, optionally preceded by data, and wait for the DMA to finish.
// attempts limits how many times queueing is tried; the wait has no limit.
bool ee_sif_send_packet(void *packet, u32 destination,
                        u32 size, u32 attempts);
bool ee_sif_send_packet_with_data(void *packet, u32 destination,
                                  u32 packet_size, void *data,
                                  u32 data_destination, u32 data_size,
                                  u32 attempts);

EXTERN_C_END
