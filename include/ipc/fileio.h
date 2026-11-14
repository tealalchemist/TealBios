// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// FILEIO's RPC service and its function numbers.
enum
{
    FILEIO_SERVICE_ID = 0x80000001,
    FILEIO_COMMAND_OPEN = 0,
    FILEIO_COMMAND_CLOSE = 1,
    FILEIO_COMMAND_READ = 2,
    FILEIO_COMMAND_WRITE = 3,
    FILEIO_COMMAND_SEEK = 4,
};
