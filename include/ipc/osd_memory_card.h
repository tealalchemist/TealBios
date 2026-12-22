// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

// OSDMC runs memory card work for OSDSYS on the IOP. OSDSYS sends one request
// at a time; OSDMC answers at once with a ticket and does the card I/O on its
// own thread. Results go to the EE buffer the request names, and the status
// feed reports card presence and the last finished ticket.
enum
{
    OSD_CARD_SERVICE = 0x8000544d,

    // Requests, numbered after OSD_STATUS_SET_DESTINATION. Each answers with a
    // ticket, or 0 when a request is still running or this one is invalid.
    // Lists a card's saves: an osd_card_scan_request.
    OSD_CARD_SCAN = 1,
    // Reads a file: an osd_card_read_request.
    OSD_CARD_READ = 2,
    // With a nonzero word, ends the current request and refuses new ones, so
    // no more DMA reaches the EE. Answers at once: 1 when OSDMC is idle, or
    // OSD_CARD_STOP_BUSY while a card operation finishes, so send it again.
    // With 0, accepts requests again.
    OSD_CARD_STOP = 3,
    OSD_CARD_STOP_BUSY = 2,
    // Deletes a save and every file in it: an osd_card_delete_request.
    OSD_CARD_DELETE = 4,
    // Copies a save to the other card: an osd_card_copy_request. The copy
    // keeps the files' times and attributes. A copy that fails partway is
    // removed.
    OSD_CARD_COPY = 5,
    // Counts a card's free space: an osd_card_free_request. The result is
    // the free space in KB.
    OSD_CARD_FREE = 6,

    // Feed first word: bit n is set while a PS2 memory card is in port n.
    OSD_CARD_PRESENT_MASK = 3,
    // Feed second word: the last finished ticket, whether it failed, and its
    // result: the number of saves listed or bytes read.
    OSD_CARD_TICKET_MASK = 0xff,
    OSD_CARD_FAILED = 1 << 8,
    OSD_CARD_RESULT_SHIFT = 12,
    OSD_CARD_RESULT_LIMIT = 0xfffff,

    // A failed delete, copy or free request's result says why.
    OSD_CARD_ERROR_FAILED = 1,
    OSD_CARD_ERROR_NO_CARD = 2,
    OSD_CARD_ERROR_UNFORMATTED = 3,
    OSD_CARD_ERROR_FULL = 4,
    OSD_CARD_ERROR_EXISTS = 5,
    // The save has more files than OSDMC can copy.
    OSD_CARD_ERROR_TOO_MANY_FILES = 6,

    OSD_CARD_TICKET_LIMIT = OSD_CARD_TICKET_MASK,
    // A scan lists at most this many root entries.
    OSD_CARD_SAVE_LIMIT = 128,
    OSD_CARD_PATH_SIZE = 112,
    // The leading part of icon.sys that OSDSYS reads, through the list, copy
    // and delete icon names.
    OSD_CARD_ICON_SYSTEM_SIZE = 512,
    OSD_CARD_ICON_SYSTEM_MINIMUM = 452,

    // Record flags.
    // icon.sys was read and starts with its magic.
    OSD_CARD_RECORD_ICON_SYSTEM = 1,
    // size_bytes holds the save's total size.
    OSD_CARD_RECORD_SIZE_KNOWN = 2,
    // The entry is a directory.
    OSD_CARD_RECORD_DIRECTORY = 4,
};

typedef struct osd_card_scan_request
{
    u32 port;
    // 64-byte aligned EE address for capacity records.
    u32 destination;
    u32 capacity;
    u32 reserved;
} osd_card_scan_request;

typedef struct osd_card_read_request
{
    u32 port;
    // 64-byte aligned EE address. The last 16 bytes written may run past
    // the file, so capacity should be a multiple of 16.
    u32 destination;
    u32 capacity;
    u32 reserved;
    char path[OSD_CARD_PATH_SIZE];
} osd_card_read_request;

typedef struct osd_card_delete_request
{
    u32 port;
    u32 reserved[3];
    // The save's directory name, not necessarily terminated.
    char name[32];
} osd_card_delete_request;

typedef struct osd_card_copy_request
{
    u32 source_port;
    u32 destination_port;
    u32 reserved[2];
    char name[32];
} osd_card_copy_request;

typedef struct osd_card_free_request
{
    u32 port;
    u32 reserved[3];
} osd_card_free_request;

// One root entry of a card, as OSDSYS lists it.
typedef struct osd_card_save_record
{
    char directory[32];
    u32 size_bytes;
    // The size of the list icon file icon.sys names, or 0.
    u32 icon_size;
    u16 modified_year;
    u8 modified_month;
    u8 modified_day;
    u8 modified_hour;
    u8 modified_minute;
    u8 flags;
    u8 reserved[17];
    u8 icon_system[OSD_CARD_ICON_SYSTEM_SIZE];
} osd_card_save_record;

STATIC_ASSERT(sizeof(osd_card_scan_request) == 16, "OSD card scan request size changed");
STATIC_ASSERT(sizeof(osd_card_read_request) == 128, "OSD card read request size changed");
STATIC_ASSERT(sizeof(osd_card_save_record) == 576, "OSD card record size changed");
STATIC_ASSERT(sizeof(osd_card_delete_request) == 48, "OSD card delete request size changed");
STATIC_ASSERT(sizeof(osd_card_copy_request) == 48, "OSD card copy request size changed");
STATIC_ASSERT(sizeof(osd_card_free_request) == 16, "OSD card free request size changed");
