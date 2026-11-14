// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <assert.h>
#include <stdint.h>
#include <string.h>

#include <iop/loadcore/core.h>

struct table_storage
{
    struct loadcore_library_table table;
    u32 entries[8];
};

static void initialize_table(struct table_storage *storage, u32 magic,
                             u16 version, const char *name)
{
    memset(storage, 0, sizeof(*storage));
    storage->table.link = magic;
    storage->table.version = version;
    memcpy(storage->table.name, name, strlen(name));
}

int main()
{
    struct loadcore_state state;
    struct table_storage exports;
    struct table_storage newer_exports;
    struct table_storage imports;
    struct iop_module_information module;
    u32 boot_mode[] = {iop_boot_mode_header(3, 2, 0), 0x12345678, 0xabcdef01};

    loadcore_state_initialize(&state);
    initialize_table(&exports, 0x41c00000, 0x0102, "example");
    exports.entries[0] = 0x00123400;
    exports.entries[1] = 0x00123410;
    exports.entries[2] = 0x00123420;
    exports.entries[3] = 0x00123450;
    initialize_table(&imports, 0x41e00000, 0x0103, "example");
    imports.entries[0] = 0x03e00008;
    imports.entries[1] = 0x24000004;
    imports.entries[2] = 0x03e00008;
    imports.entries[3] = 0x24000003;

    assert(loadcore_link_imports(&state, &imports, sizeof(imports), false) < 0);
    assert(state.pending_count == 0);
    assert(loadcore_link_imports(&state, &imports, sizeof(imports), true) == 0);
    assert(state.pending_count == 1);
    assert(loadcore_register_library(&state, &exports.table) == 0);
    assert(state.pending_count == 0);
    assert(imports.entries[0] == 0x03e00008);
    assert(imports.entries[2] == (0x08000000 | (0x00123450 >> 2)));
    assert(loadcore_unlink_imports(&state, &imports, sizeof(imports)) == 0);
    assert(imports.entries[2] == 0x03e00008);
    assert(loadcore_query_library(&state, &imports.table)
           == exports.table.entries);

    struct table_storage runtime_imports[2];
    initialize_table(&runtime_imports[0], 0x41e00000, 0x0103, "example");
    initialize_table(&runtime_imports[1], 0x41e00000, 0x0101, "missing");
    runtime_imports[0].entries[0] = 0x03e00008;
    runtime_imports[0].entries[1] = 0x24000003;
    runtime_imports[1].entries[0] = 0x03e00008;
    runtime_imports[1].entries[1] = 0x24000004;

    assert(loadcore_link_imports(&state, runtime_imports, sizeof(runtime_imports), false) < 0);
    assert(runtime_imports[0].entries[0] == 0x03e00008);
    assert(runtime_imports[0].table.flags == 0);
    assert(runtime_imports[1].entries[0] == 0x03e00008);
    assert(state.pending_count == 0);

    memset(&newer_exports, 0, sizeof(newer_exports));
    newer_exports.table.link = 0x41c00000;
    newer_exports.table.version = 0x0101;
    memcpy(newer_exports.table.name, "second", 7);
    assert(loadcore_register_library(&state, &newer_exports.table) == 0);
    assert(state.public_information.library_tail
           == (struct iop_library_information *)&newer_exports.table);
    assert(newer_exports.table.link == (u32)(uintptr_t)&exports.table);
    assert(state.public_information.library_head
           == (struct iop_library_information *)&exports.table);

    assert(loadcore_register_boot_mode(&state, boot_mode) == 0);
    assert(loadcore_query_boot_mode(&state, 3)[1] == 0x12345678);

    memset(&module, 0, sizeof(module));
    module.text_start = 0x1000;
    module.text_size = 0x100;
    module.data_size = 0x20;
    module.bss_size = 0x10;
    loadcore_register_module_record(&state, &module);
    assert(loadcore_find_module(&state, (void *)(uintptr_t)0x1100) == &module);
    loadcore_release_module_record(&state, &module);
    assert(loadcore_find_module(&state, (void *)(uintptr_t)0x1100) == 0);
    return 0;
}
