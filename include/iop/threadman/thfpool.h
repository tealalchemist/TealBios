// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

struct iop_fixed_pool_parameters
{
    u32 attributes;
    u32 option;
    int block_size;
    int block_count;
};

struct iop_fixed_pool_status
{
    u32 attributes;
    u32 option;
    int block_size;
    int block_count;
    int free_blocks;
    int waiting_threads;
    int reserved[4];
};

int iop_create_fixed_pool(struct iop_fixed_pool_parameters *parameters);
int iop_delete_fixed_pool(int pool);
void *iop_allocate_fixed_pool(int pool);
void *iop_poll_fixed_pool(int pool);
void *iop_poll_fixed_pool_interrupt(int pool);
int iop_free_fixed_pool(int pool, void *memory);
int iop_reference_fixed_pool_status(int pool,
                                    struct iop_fixed_pool_status *status);
int iop_reference_fixed_pool_status_interrupt(
    int pool, struct iop_fixed_pool_status *status);
