// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

struct iop_semaphore_parameters
{
    u32 attributes;
    u32 option;
    int initial_count;
    int maximum_count;
};

struct iop_semaphore_status
{
    u32 attributes;
    u32 option;
    int initial_count;
    int maximum_count;
    int current_count;
    int waiting_threads;
    int reserved[2];
};

int iop_create_semaphore(struct iop_semaphore_parameters *parameters);
int iop_delete_semaphore(int semaphore);
int iop_signal_semaphore(int semaphore);
int iop_signal_semaphore_interrupt(int semaphore);
int iop_wait_semaphore(int semaphore);
int iop_poll_semaphore(int semaphore);
int iop_reference_semaphore_status(int semaphore,
                                   struct iop_semaphore_status *status);
int iop_reference_semaphore_status_interrupt(
    int semaphore, struct iop_semaphore_status *status);
