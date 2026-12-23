// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/compiler.h>
#include <iop/loadcore/core.h>

enum
{
    EXPORT_MAGIC = 0x41c00000,
    IMPORT_MAGIC = 0x41e00000,
    MIPS_JR_RA = 0x03e00008,
    MIPS_IMPORT_ORDINAL = 0x24000000,
    MIPS_JUMP = 0x08000000,
};

static int names_equal(const char left[8], const char right[8])
{
    u32 index;

    for (index = 0; index < 8; ++index)
    {
        if (left[index] != right[index])
        {
            return 0;
        }
    }

    return 1;
}

static int version_compatible(u16 provided, u16 requested)
{
    // Stock LOADCORE matches major versions and checks each ordinal below.
    return (provided >> 8) == (requested >> 8);
}

static struct loadcore_library_table *find_export(
    struct loadcore_state *state,
    const struct loadcore_library_table *request)
{
    struct loadcore_library_table *library = state->libraries;

    while (library != 0)
    {
        if (names_equal(library->name, request->name) && version_compatible(library->version, request->version))
        {
            return library;
        }

        library = (struct loadcore_library_table *)(uptr)library->link;
    }

    return 0;
}

static void patch_import(struct loadcore_library_table *imports,
                         const struct loadcore_library_table *exports)
{
    u32 *stub = imports->entries;
    u32 export_count = 0;

    while (exports->entries[export_count] != 0)
    {
        ++export_count;
    }

    while (stub[0] == MIPS_JR_RA && (stub[1] & 0xffff0000) == MIPS_IMPORT_ORDINAL)
    {
        u32 ordinal = stub[1] & 0xffff;

        if (ordinal < export_count)
        {
            u32 target = exports->entries[ordinal];
            stub[0] = MIPS_JUMP | ((target >> 2) & 0x03ffffff);
        }

        stub += 2;
    }

    imports->flags = (u16)((imports->flags & ~7u) | 1u);
}

static void clean_import(struct loadcore_library_table *imports)
{
    u32 *stub = imports->entries;

    while (stub[0] == MIPS_JR_RA || (stub[0] & 0xfc000000) == MIPS_JUMP)
    {
        if ((stub[1] & 0xffff0000) != MIPS_IMPORT_ORDINAL)
        {
            break;
        }

        stub[0] = MIPS_JR_RA;
        stub += 2;
    }

    imports->flags = (u16)(imports->flags & ~7u);
}

void loadcore_state_initialize(struct loadcore_state *state)
{
    u32 index;

    state->public_information.library_tail = 0;
    state->public_information.library_head = 0;
    state->public_information.unresolved_tail = 0;
    state->public_information.unresolved_head = 0;
    state->public_information.modules = 0;
    state->public_information.module_count = 0;
    state->public_information.next_module_id = 1;
    state->public_information.reboot_handlers = 0;
    state->public_information.interrupt_callbacks = 0;
    state->libraries = 0;
    state->pending_count = 0;

    for (index = 0; index < LOADCORE_MAX_PENDING_IMPORTS; ++index)
    {
        state->pending[index] = 0;
    }

    state->modules = 0;
    state->module_count = 0;
    state->next_module_id = 1;
    state->boot_mode_words = 0;

    for (index = 0; index < ARRAY_SIZE(state->public_information.boot_modes); ++index)
    {
        state->public_information.boot_modes[index] = 0;
    }

    state->public_information.boot_mode_words = 0;

    for (index = 0; index < LOADCORE_BOOT_MODE_WORDS; ++index)
    {
        state->boot_modes[index] = 0;
    }
}

int loadcore_register_library(struct loadcore_state *state,
                              struct loadcore_library_table *library)
{
    struct loadcore_library_table *current;
    u32 index = 0;

    if (library == 0 || library->link != EXPORT_MAGIC)
    {
        return LOADCORE_LIBRARY_INVALID;
    }

    current = state->libraries;

    while (current != 0)
    {
        if (names_equal(current->name, library->name))
        {
            if ((current->version >> 8) == (library->version >> 8) && current->version >= library->version)
            {
                return LOADCORE_LIBRARY_REGISTERED;
            }
        }

        current = (struct loadcore_library_table *)(uptr)current->link;
    }

    library->link = (u32)(uptr)state->libraries;
    library->clients = 0;
    state->libraries = library;
    state->public_information.library_tail =
        (struct iop_library_information *)library;

    if (state->public_information.library_head == 0)
    {
        state->public_information.library_head =
            (struct iop_library_information *)library;
    }

    while (index < state->pending_count)
    {
        struct loadcore_library_table *imports = state->pending[index];

        if (names_equal(imports->name, library->name) && version_compatible(library->version, imports->version))
        {
            patch_import(imports, library);
            state->pending[index] = state->pending[--state->pending_count];
        }
        else
        {
            ++index;
        }
    }

    return 0;
}

int loadcore_release_library(struct loadcore_state *state,
                             struct loadcore_library_table *library)
{
    struct loadcore_library_table *current = state->libraries;
    struct loadcore_library_table *previous = 0;

    while (current != 0 && current != library)
    {
        previous = current;
        current = (struct loadcore_library_table *)(uptr)current->link;
    }

    if (current == 0)
    {
        return -1;
    }

    if (previous == 0)
    {
        state->libraries =
            (struct loadcore_library_table *)(uptr)library->link;
    }
    else
    {
        previous->link = library->link;
    }

    library->link = EXPORT_MAGIC;
    library->clients = 0;
    state->public_information.library_tail =
        (struct iop_library_information *)state->libraries;

    if (state->libraries == 0)
    {
        state->public_information.library_head = 0;
        state->public_information.library_tail = 0;
    }
    else if ((struct iop_library_information *)library == state->public_information.library_head)
    {
        struct loadcore_library_table *oldest = state->libraries;

        while (oldest->link != 0)
        {
            oldest = (struct loadcore_library_table *)(uptr)oldest->link;
        }

        state->public_information.library_head =
            (struct iop_library_information *)oldest;
    }

    return 0;
}

int loadcore_link_imports(struct loadcore_state *state, void *address,
                          u32 size, bool defer_missing)
{
    u8 *bytes = address;
    u32 offset;

    if (address == 0)
    {
        return -1;
    }

    for (offset = 0; offset + sizeof(struct loadcore_library_table) <= size; offset += 4)
    {
        struct loadcore_library_table *imports =
            (struct loadcore_library_table *)(bytes + offset);
        struct loadcore_library_table *exports;

        if (imports->link != IMPORT_MAGIC)
        {
            continue;
        }

        exports = find_export(state, imports);

        if (exports != 0)
        {
            patch_import(imports, exports);
        }
        else
        {
            if (!defer_missing || state->pending_count == LOADCORE_MAX_PENDING_IMPORTS)
            {
                loadcore_unlink_imports(state, address, offset);
                return -1;
            }

            state->pending[state->pending_count++] = imports;
        }
    }

    return 0;
}

int loadcore_unlink_imports(struct loadcore_state *state, void *address,
                            u32 size)
{
    u8 *start = address;
    u8 *end = start + size;
    u32 index = 0;

    while (index < state->pending_count)
    {
        u8 *pending = (u8 *)state->pending[index];

        if (pending >= start && pending < end)
        {
            state->pending[index] = state->pending[--state->pending_count];
        }
        else
        {
            ++index;
        }
    }

    for (index = 0; index + sizeof(struct loadcore_library_table) <= size; index += 4)
    {
        struct loadcore_library_table *imports =
            (struct loadcore_library_table *)(start + index);

        if (imports->link == IMPORT_MAGIC && (imports->flags & 7) != 0)
        {
            clean_import(imports);
        }
    }

    return 0;
}

void *loadcore_query_library(struct loadcore_state *state,
                             const struct loadcore_library_table *request)
{
    struct loadcore_library_table *library = find_export(state, request);

    if (library != 0)
    {
        return library->entries;
    }

    return 0;
}

int loadcore_register_boot_mode(struct loadcore_state *state,
                                const u32 *mode)
{
    u32 count;
    u32 index;

    if (mode == 0)
    {
        return -1;
    }

    count = iop_boot_mode_extra_words(mode[0]) + 1;

    if (count == 0 || count > LOADCORE_BOOT_MODE_WORDS || state->boot_mode_words > LOADCORE_BOOT_MODE_WORDS - count)
    {
        return -1;
    }

    for (index = 0; index < count; ++index)
    {
        state->boot_modes[state->boot_mode_words + index] = mode[index];
    }

    state->boot_mode_words += count;
    state->public_information.boot_mode_words = (int)state->boot_mode_words;

    for (index = 0; index < state->boot_mode_words && index < 16; ++index)
    {
        state->public_information.boot_modes[index] =
            (int)state->boot_modes[index];
    }

    return 0;
}

int *loadcore_query_boot_mode(struct loadcore_state *state, u32 identifier)
{
    u32 offset = 0;

    while (offset < state->boot_mode_words)
    {
        u32 *mode = &state->boot_modes[offset];
        u32 count = iop_boot_mode_extra_words(mode[0]) + 1;

        if (iop_boot_mode_identifier(mode[0]) == identifier)
        {
            return (int *)mode;
        }

        offset += count;
    }

    return 0;
}

void loadcore_register_module_record(struct loadcore_state *state,
                                     struct iop_module_information *module)
{
    struct iop_module_information **cursor = &state->modules;

    while (*cursor != 0 && *cursor < module)
    {
        cursor = &(*cursor)->next;
    }

    module->next = *cursor;
    *cursor = module;
    module->id = (u16)state->next_module_id++;
    ++state->module_count;
    state->public_information.modules = state->modules;
    state->public_information.module_count = (int)state->module_count;
    state->public_information.next_module_id = (int)state->next_module_id;
}

void loadcore_release_module_record(struct loadcore_state *state,
                                    struct iop_module_information *module)
{
    struct iop_module_information **cursor = &state->modules;

    while (*cursor != 0 && *cursor != module)
    {
        cursor = &(*cursor)->next;
    }

    if (*cursor == module)
    {
        *cursor = module->next;
        module->next = 0;
        --state->module_count;
        state->public_information.modules = state->modules;
        state->public_information.module_count = (int)state->module_count;
    }
}

struct iop_module_information *loadcore_find_module(
    struct loadcore_state *state, const void *address)
{
    u32 needle = (u32)(uptr)address;
    struct iop_module_information *module = state->modules;

    while (module != 0)
    {
        u32 size = module->text_size + module->data_size + module->bss_size;

        if (needle >= module->text_start && needle - module->text_start < size)
        {
            return module;
        }

        module = module->next;
    }

    return 0;
}
