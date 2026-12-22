// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// MCSERV's RPC service and its function numbers.
enum
{
    MCSERV_SERVICE_ID = 0x80000400,
    MCSERV_COMMAND_INITIALIZE = 10,
    MCSERV_COMMAND_LEGACY_INITIALIZE = 0x70,
    MCSERV_COMMAND_OPEN = 0x71,
    MCSERV_COMMAND_CLOSE = 0x72,
    MCSERV_COMMAND_READ = 0x73,
    MCSERV_COMMAND_SEEK = 0x75,
    MCSERV_COMMAND_GET_DIRECTORY = 0x76,
    MCSERV_COMMAND_GET_INFO = 0x78,
    MCSERV_COMMAND_INITIALIZE_7A = 0x7a,
    MCSERV_COMMAND_VERSION = 0xfe,
};

// Attribute bits of a memory card directory entry, as stored on the card and
// returned to the EE by a directory listing.
enum
{
    MC_ATTRIBUTE_FILE = 0x0010,
    MC_ATTRIBUTE_DIRECTORY = 0x0020,
    MC_ATTRIBUTE_EXISTS = 0x8000,
};
