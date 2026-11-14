// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

int iop_mc_detect_card(int port, int slot);
int iop_mc_open(int port, int slot, const char *name, int flags);
int iop_mc_close(int descriptor);
int iop_mc_read(int descriptor, void *data, int size);
int iop_mc_seek(int descriptor, int offset, int origin);
int iop_mc_get_directory(int port, int slot, const char *name, int flags,
                         int maximum, void *entries);
int iop_mc_get_free_clusters(int port, int slot);
int iop_mc_get_type(int port, int slot);
