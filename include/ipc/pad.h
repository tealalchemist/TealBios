// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

// PADMAN's RPC services, old protocol only. The first request word selects
// the command.
enum
{
    PAD_OLD_INITIALIZE_SERVICE_ID = 0x8000010f,
    PAD_OLD_COMMAND_SERVICE_ID = 0x8000011f,
    PAD_OLD_OPEN = 0x80000100,
    PAD_OLD_SET_MAIN_MODE = 0x80000105,
};

// Controller protocol bytes. PADMAN and OSDPAD send these commands over SIO2;
// PADMAN forwards the replies to the EE in its records.
enum
{
    // Request: address, command, then command arguments from byte 3.
    PAD_ADDRESS = 0x01,
    PAD_READ = 0x42,
    PAD_CONFIGURE = 0x43,
    PAD_SET_MODE = 0x44,

    // PAD_CONFIGURE argument.
    PAD_CONFIGURE_LEAVE = 0,
    PAD_CONFIGURE_ENTER = 1,

    // PAD_SET_MODE arguments: the mode, then whether the Analog button may
    // change it.
    PAD_MODE_ANALOG = 1,
    PAD_MODE_LOCKED = 3,

    // Filler the host sends in unused argument bytes.
    PAD_PADDING = 0x5a,

    // Reply byte 1 is the mode ID: controller type in the high nibble and
    // the number of data halfwords in the low nibble.
    PAD_ID_HALFWORD_MASK = 0x0f,

    // Buttons only, and buttons plus both sticks.
    PAD_DIGITAL_HALFWORDS = 1,
    PAD_ANALOG_HALFWORDS = 3,

    // Three header bytes, then the data halfwords.
    PAD_DIGITAL_TRANSFER_SIZE = 3 + PAD_DIGITAL_HALFWORDS * 2,
    PAD_ANALOG_TRANSFER_SIZE = 3 + PAD_ANALOG_HALFWORDS * 2,

    // Stick position at rest.
    PAD_STICK_CENTER = 0x80,
};

enum
{
    PAD_PORT_COUNT = 2,

    // Record state and request state.
    PAD_STATE_DISCONNECTED = 0,
    PAD_STATE_STABLE = 6,
    PAD_REQUEST_COMPLETE = 0,

    // The IOP double-buffers records in the EE pad area; the one with the
    // higher frame number is current.
    PAD_RECORD_COUNT = 2,
    PAD_RECORD_DATA_SIZE = 32,
};

// Old protocol record, the one PADMAN publishes.
struct pad_old_record
{
    u32 frame;
    u8 state;
    u8 request_state;
    u8 okay;
    u8 unknown_7;
    u8 data[PAD_RECORD_DATA_SIZE];
    u32 length;
    u8 request;
    u8 command_type;
    u8 model;
    u8 correction;
    u8 error_count;
    u8 unknown_49[15];
};

STATIC_ASSERT(sizeof(struct pad_old_record) == 64, "old pad record ABI changed");
