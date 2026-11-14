// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

/* LOADCORE 1.1 imports used by TealBios modules. */
extern int iop_register_library_entries(void *exports);
extern int iop_register_non_auto_link_entries(void *exports);
extern int *iop_query_boot_mode(int mode);
extern int iop_add_post_boot_callback(int (*callback)(void *, int),
                                      int priority, void *status);

struct iop_module_identity;

struct iop_library_information
{
    struct iop_library_information *previous;
    void *caller;
    unsigned short version;
    unsigned short flags;
    char name[8];
    void *exports[];
};

struct iop_loadcore_information
{
    struct iop_library_information *library_tail;
    struct iop_library_information *library_head;
    struct iop_library_information *unresolved_tail;
    struct iop_library_information *unresolved_head;
    struct iop_module_information *modules;
    int module_count;
    int next_module_id;
    void *reboot_handlers;
    void *interrupt_callbacks;
    int boot_modes[16];
    int boot_mode_words;
};

struct iop_module_information
{
    struct iop_module_information *next;
    char *name;
    unsigned short version;
    unsigned short new_flags;
    unsigned short id;
    unsigned short flags;
    unsigned int entry;
    unsigned int global_pointer;
    unsigned int text_start;
    unsigned int text_size;
    unsigned int data_size;
    unsigned int bss_size;
    unsigned int reserved[2];
};

// iop_module_information.new_flags, named by where TealBios sets each value.
enum
{
    IOP_MODULE_STATE_LOADED = 1,
    IOP_MODULE_STATE_STARTING = 2,
    IOP_MODULE_STATE_RESIDENT = 3,
    IOP_MODULE_STATE_REMOVABLE = 0x10,
};

enum
{
    IOP_EXECUTABLE_TYPE_IRX = 4,
};

// A boot mode record is a header word followed by its extra data words.
// Header: extra word count in bits 24-31, identifier in bits 16-23 and a
// value in bits 0-15.
enum
{
    IOP_BOOT_MODE_RESET = 4,
    IOP_BOOT_MODE_COMMAND = 5,

    // IOP_BOOT_MODE_RESET value: the start type in the low byte, reboot
    // flags from MODLOAD's caller in the high byte.
    IOP_BOOT_TYPE_MASK = 0xff,
    IOP_BOOT_REBOOT = 1,
    IOP_BOOT_REBOOT_COMMAND = 2,
    IOP_BOOT_COLD = 3,
};

static inline u32 iop_boot_mode_header(u32 identifier, u32 extra_words, u32 value)
{
    return (extra_words << 24) | (identifier << 16) | (value & 0xffff);
}

static inline u32 iop_boot_mode_extra_words(u32 header)
{
    return (header >> 24) & 0xff;
}

static inline u32 iop_boot_mode_identifier(u32 header)
{
    return (header >> 16) & 0xff;
}

static inline u32 iop_boot_mode_value(u32 header)
{
    return header & 0xffff;
}

struct iop_executable_information
{
    unsigned int type;
    void *entry;
    void *global_pointer;
    void *text_start;
    unsigned int text_size;
    unsigned int data_size;
    unsigned int bss_size;
    unsigned int memory_size;
    struct iop_module_identity *identity;
};

void iop_flush_instruction_cache();
struct iop_loadcore_information *iop_get_loadcore_information();
void iop_set_cache_control(unsigned int value);
int iop_link_library_entries(void *address, int size);
int iop_unlink_library_entries(void *address, int size);
void iop_register_module(struct iop_module_information *module);
void iop_release_module(struct iop_module_information *module);
int iop_probe_executable(void *image,
                         struct iop_executable_information *information);
int iop_load_executable(void *image,
                        struct iop_executable_information *information);
