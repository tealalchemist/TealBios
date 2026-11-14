// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

struct iop_message
{
    struct iop_message *next;
    u8 priority;
    u8 reserved[3];
};

struct iop_message_box_parameters
{
    u32 attributes;
    u32 option;
};

struct iop_message_box_status
{
    u32 attributes;
    u32 option;
    int waiting_threads;
    int message_count;
    struct iop_message *first_message;
    int reserved[2];
};

enum
{
    // Message box attribute: messages are sorted by priority, not appended.
    IOP_MESSAGE_PRIORITY = 0x04,
};

int iop_create_message_box(struct iop_message_box_parameters *parameters);
int iop_delete_message_box(int message_box);
int iop_send_message_box(int message_box, struct iop_message *message);
int iop_send_message_box_interrupt(int message_box,
                                   struct iop_message *message);
int iop_receive_message_box(struct iop_message **message, int message_box);
int iop_poll_message_box(struct iop_message **message, int message_box);
int iop_reference_message_box_status(int message_box,
                                     struct iop_message_box_status *status);
int iop_reference_message_box_status_interrupt(
    int message_box, struct iop_message_box_status *status);
