// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

// Register layouts follow https://ziemas.github.io/ps2doc/iop/sio2/.
enum
{
    IOP_SIO2_PORT_PAD = 0,
    IOP_SIO2_PORT_MEMORY_CARD = 2,

    // Command bits 4-6 are undocumented. Pads use bit 6; memory card
    // transfers add bits 4-5, except the card-changed check.
    IOP_SIO2_COMMAND_BITS_4_5 = 0x30,
    IOP_SIO2_COMMAND_BIT6 = 0x40,

    IOP_SIO2_STATUS_RESULT_MASK = 0xf000,
    IOP_SIO2_STATUS_COMPLETE = 0x1000,
    IOP_SIO2_STATUS_PAD_ERROR = 0x00012000,

    // Byte a pad or memory card sends to show it answered.
    IOP_SIO2_ACKNOWLEDGE = 0x5a,

    // Control register. Only START is named by its effect: setting it runs
    // the queued transfer. The rest are undocumented.
    IOP_SIO2_CONTROL_START = 0x001,
    IOP_SIO2_CONTROL_BITS_2_3 = 0x00c,
    IOP_SIO2_CONTROL_INITIAL = 0x3bc,
};

// Port control 0: two 48 MHz clock divisors, and the delays before and after
// the attention signal, in clock periods.
static inline u32 iop_sio2_port_control0(u32 baud_divisor1, u32 baud_divisor0,
                                         u32 attention_active, u32 attention_inactive)
{
    return (baud_divisor1 << 24) | (baud_divisor0 << 16) | (attention_active << 8) | attention_inactive;
}

// Port control 1: extra cycles between bytes and how long to wait for the
// device to acknowledge, in clock periods.
static inline u32 iop_sio2_port_control1(u32 byte_delay, u32 acknowledge_timeout)
{
    return (byte_delay << 16) | acknowledge_timeout;
}

// One entry of the command queue: port, bytes sent and bytes received.
static inline u32 iop_sio2_command(u32 port, u32 send_size, u32 receive_size, u32 flags)
{
    return (port & 3) | flags | (send_size << 8) | (receive_size << 18);
}

struct iop_sio2_dma_argument
{
    void *address;
    int size;
    int count;
};

struct iop_sio2_transfer
{
    u32 status_6c;
    u32 port_control0[4];
    u32 port_control1[4];
    u32 status_70;
    u32 commands[16];
    u32 status_74;
    u32 input_size;
    u32 output_size;
    u8 *input;
    u8 *output;
    struct iop_sio2_dma_argument input_dma;
    struct iop_sio2_dma_argument output_dma;
};

STATIC_ASSERT(sizeof(struct iop_sio2_transfer) == 148,
              "SIO2 transfer ABI changed");

void iop_sio2_pad_transfer_initialize();
void iop_sio2_memory_card_transfer_initialize();
int iop_sio2_transfer(struct iop_sio2_transfer *transfer);
