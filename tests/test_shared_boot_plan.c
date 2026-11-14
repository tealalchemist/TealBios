// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <iop/shared/boot_plan.h>

// Synthetic ROM images: a base ROM and an IOPRP-style overlay. Each image starts
// with RESET (size 0), so ROMDIR's data is the directory itself at offset 0.
enum
{
    IMAGE_CAPACITY = 0x1000,
    MAX_TEST_FILES = 8,
};

struct test_file
{
    const char *name;
    const char *data;
};

static int failures;

static void check(int condition, const char *message)
{
    if (!condition)
    {
        fprintf(stderr, "UDNL plan: %s\n", message);
        ++failures;
    }
}

static u32 align16(u32 value)
{
    return (value + 15) & ~15u;
}

static void set_entry(struct udnl_rom_directory_entry *entry, const char *name, u32 size)
{
    memset(entry, 0, sizeof(*entry));
    memcpy(entry->name, name, strlen(name));
    entry->size = size;
}

static u32 build_image(u8 *image, const struct test_file *files, u32 count)
{
    struct udnl_rom_directory_entry *directory = (struct udnl_rom_directory_entry *)image;
    u32 directory_size = (count + 4) * sizeof(*directory);
    u32 offset = align16(directory_size);
    u32 index;

    memset(image, 0, IMAGE_CAPACITY);
    set_entry(&directory[0], "RESET", 0);
    set_entry(&directory[1], "ROMDIR", directory_size);
    set_entry(&directory[2], "EXTINFO", 0);
    for (index = 0; index < count; ++index)
    {
        u32 size = (u32)strlen(files[index].data);
        set_entry(&directory[index + 3], files[index].name, size);
        memcpy(image + offset, files[index].data, size);
        offset += align16(size);
    }

    return offset;
}

static int within(const void *pointer, const u8 *image, u32 size)
{
    const u8 *byte = pointer;
    return byte >= image && byte < image + size;
}

static void test_base_image()
{
    static u8 base[IMAGE_CAPACITY];
    static const struct test_file files[] = {
        {"SYSMEM", "sysmem module"},
        {"LOADCORE", "loadcore module"},
        {"MODLIST", "SYSMEM\r\nLOADCORE\r\n"},
        {"IOPBTCONF", "# boot list\n@800\n!include MODLIST\n"},
    };
    struct udnl_image_set images = {0};
    struct udnl_boot_plan plan;
    u32 size = build_image(base, files, 4);

    check(udnl_open_rom_image(base, size, &images.images[0]) == 0, "base image did not open");
    // RESET, ROMDIR, EXTINFO, four files, and the terminator.
    check(images.images[0].extended_information == base + 8 * 16, "base EXTINFO is misplaced");
    images.count = 1;
    check(udnl_build_boot_plan(&images, &plan) == 0, "base plan failed");
    check((uptr)plan.start_address == 0x800, "base start address");
    check(plan.module_count == 2, "base module count");
    check(plan.module_sizes[0] == strlen("sysmem module"), "SYSMEM size");
    check(memcmp(plan.modules[1], "loadcore module", 15) == 0, "LOADCORE data");
}

static void test_overlay_image()
{
    static u8 base[IMAGE_CAPACITY];
    static u8 overlay[IMAGE_CAPACITY];
    static const struct test_file base_files[] = {
        {"SYSMEM", "sysmem module"},
        {"LOADCORE", "old loadcore"},
        {"IOPBTCONF", "@800\nSYSMEM\nLOADCORE\n"},
    };
    static const struct test_file overlay_files[] = {
        {"LOADCORE", "new loadcore"},
        {"EXTRA", "extra module"},
        {"IOPBTCONF", "@a00\nSYSMEM\nLOADCORE\nEXTRA\n!addr 1234\n"},
    };
    struct udnl_image_set images = {0};
    struct udnl_boot_plan plan;
    u32 base_size = build_image(base, base_files, 3);
    u32 overlay_size = build_image(overlay, overlay_files, 3);

    check(udnl_open_rom_image(base, base_size, &images.images[0]) == 0, "overlay base did not open");
    check(udnl_open_rom_image(overlay, overlay_size, &images.images[1]) == 0, "overlay did not open");
    images.count = 2;
    check(udnl_build_boot_plan(&images, &plan) == 0, "overlay plan failed");
    check((uptr)plan.start_address == 0xa00, "overlay IOPBTCONF must replace the base list");
    check(plan.module_count == 4, "overlay module count");
    check(within(plan.modules[0], base, base_size), "SYSMEM must come from the base image");
    check(within(plan.modules[1], overlay, overlay_size), "LOADCORE must come from the overlay");
    check(within(plan.modules[2], overlay, overlay_size), "EXTRA must come from the overlay");
    check((uptr)plan.modules[3] == ((0x1234u << 2) | 1), "!addr entry encoding");
}

static void test_missing_module()
{
    static u8 base[IMAGE_CAPACITY];
    static const struct test_file files[] = {
        {"SYSMEM", "sysmem module"},
        {"IOPBTCONF", "@800\nSYSMEM\nMISSING\n"},
    };
    struct udnl_image_set images = {0};
    struct udnl_boot_plan plan;
    u32 size = build_image(base, files, 2);

    check(udnl_open_rom_image(base, size, &images.images[0]) == 0, "missing-module image did not open");
    images.count = 1;
    check(udnl_build_boot_plan(&images, &plan) < 0, "a missing module must fail the plan");
}

static void *read_file(const char *path, u32 *size)
{
    FILE *file = fopen(path, "rb");
    long length;
    void *data;

    if (file == NULL || fseek(file, 0, SEEK_END) != 0)
    {
        return NULL;
    }

    length = ftell(file);
    if (length <= 0 || fseek(file, 0, SEEK_SET) != 0)
    {
        fclose(file);
        return NULL;
    }

    data = malloc((size_t)length);
    if (data == NULL || fread(data, 1, (size_t)length, file) != (size_t)length)
    {
        free(data);
        fclose(file);
        return NULL;
    }

    fclose(file);
    *size = (u32)length;
    return data;
}

// The built TealBios ROM's own boot list must produce a plan.
static void test_rom(const char *path)
{
    struct udnl_image_set images = {0};
    struct udnl_boot_plan plan;
    u32 size;
    u8 *rom = read_file(path, &size);

    check(rom != NULL, "ROM could not be read");
    if (rom == NULL)
    {
        return;
    }

    check(udnl_open_rom_image(rom, size, &images.images[0]) == 0, "ROM did not open");
    images.count = 1;
    check(udnl_build_boot_plan(&images, &plan) == 0, "ROM plan failed");
    check((uptr)plan.start_address == 0x800, "ROM start address");
    check(plan.module_count >= 2, "ROM module count");
    check(within(plan.modules[0], rom, size), "ROM modules must come from the ROM");
    free(rom);
}

int main(int argc, char **argv)
{
    test_base_image();
    test_overlay_image();
    test_missing_module();
    if (argc > 1)
    {
        test_rom(argv[1]);
    }

    if (failures != 0)
    {
        return 1;
    }

    puts("UDNL plan: base, overlay, include, and failure cases validated");
    return 0;
}
