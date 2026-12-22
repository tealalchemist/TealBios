// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

enum
{
    // Results.
    MC_RESULT_SUCCESS = 0,
    MC_RESULT_NO_FORMAT = -2,
    MC_RESULT_FULL = -3,
    // The path does not name an entry, or names one that must not exist.
    MC_RESULT_NO_ENTRY = -4,
    MC_RESULT_DENIED = -5,
    MC_RESULT_NOT_EMPTY = -6,
    MC_RESULT_DESCRIPTORS = -7,
    MC_RESULT_FAIL_DETECT = -12,

    // iop_mc_open flags. MC_OPEN_CREATE_DIRECTORY alone makes a directory.
    MC_OPEN_READ = 0x0001,
    MC_OPEN_WRITE = 0x0002,
    MC_OPEN_ACCESS_MASK = 0x0003,
    MC_OPEN_CREATE_DIRECTORY = 0x0040,
    MC_OPEN_CREATE = 0x0200,
    MC_OPEN_TRUNCATE = 0x0400,

    // iop_mc_set_file_info flags: which fields of the listing entry to store.
    MC_INFO_CREATED = 0x01,
    MC_INFO_MODIFIED = 0x02,
    MC_INFO_ATTRIBUTES = 0x04,
};

int iop_mc_detect_card(int port, int slot);
int iop_mc_open(int port, int slot, const char *name, int flags);
int iop_mc_close(int descriptor);
int iop_mc_read(int descriptor, void *data, int size);
int iop_mc_write(int descriptor, void *data, int size);
int iop_mc_seek(int descriptor, int offset, int origin);
int iop_mc_get_directory(int port, int slot, const char *name, int flags,
                         int maximum, void *entries);
int iop_mc_delete(int port, int slot, const char *name, int flags);
int iop_mc_set_file_info(int port, int slot, const char *name, void *info, int flags);
int iop_mc_get_free_clusters(int port, int slot);
int iop_mc_get_type(int port, int slot);
