// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <iop/loadcore/loadcore.h>

enum
{
    LOADCORE_MAX_PENDING_IMPORTS = 64,
    LOADCORE_BOOT_MODE_WORDS = 32,
};

// loadcore_register_library results.
enum
{
    LOADCORE_LIBRARY_INVALID = -1,
    // A same-or-newer compatible version is already registered.
    LOADCORE_LIBRARY_REGISTERED = -2,
};

struct loadcore_library_table
{
    u32 link;
    u32 clients;
    u16 version;
    u16 flags;
    char name[8];
    u32 entries[];
};

struct loadcore_state
{
    struct iop_loadcore_information public_information;
    struct loadcore_library_table *libraries;
    struct loadcore_library_table *pending[LOADCORE_MAX_PENDING_IMPORTS];
    u32 pending_count;
    struct iop_module_information *modules;
    u32 module_count;
    u32 next_module_id;
    u32 boot_modes[LOADCORE_BOOT_MODE_WORDS];
    u32 boot_mode_words;
};

void loadcore_state_initialize(struct loadcore_state *state);
int loadcore_register_library(struct loadcore_state *state,
                              struct loadcore_library_table *library);
int loadcore_release_library(struct loadcore_state *state,
                             struct loadcore_library_table *library);
int loadcore_link_imports(struct loadcore_state *state, void *address,
                          u32 size, bool defer_missing);
int loadcore_unlink_imports(struct loadcore_state *state, void *address,
                            u32 size);
void *loadcore_query_library(struct loadcore_state *state,
                             const struct loadcore_library_table *request);
int loadcore_register_boot_mode(struct loadcore_state *state,
                                const u32 *mode);
int *loadcore_query_boot_mode(struct loadcore_state *state, u32 identifier);
void loadcore_register_module_record(struct loadcore_state *state,
                                     struct iop_module_information *module);
void loadcore_release_module_record(struct loadcore_state *state,
                                    struct iop_module_information *module);
struct iop_module_information *loadcore_find_module(
    struct loadcore_state *state, const void *address);
