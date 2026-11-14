// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

struct iop_variable_pool_parameters
{
    u32 attributes;
    u32 option;
    int size;
};

struct iop_variable_pool_status
{
    u32 attributes;
    u32 option;
    int size;
    int free_size;
    int waiting_threads;
    int reserved[3];
};

int iop_create_variable_pool(struct iop_variable_pool_parameters *parameters);
int iop_delete_variable_pool(int pool);
void *iop_allocate_variable_pool(int pool, int size);
void *iop_poll_variable_pool(int pool, int size);
void *iop_poll_variable_pool_interrupt(int pool, int size);
int iop_free_variable_pool(int pool, void *memory);
int iop_reference_variable_pool_status(int pool,
                                       struct iop_variable_pool_status *status);
int iop_reference_variable_pool_status_interrupt(
    int pool, struct iop_variable_pool_status *status);
