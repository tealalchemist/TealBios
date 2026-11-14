// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <stdio.h>
#include <stdlib.h>

#include <iop/shared/irx_loader.h>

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

// Probe and load a built module, then check relocation of its entry point
// and global pointer and that the area past text and data is zeroed.
static int test_module(const char *path, u32 load_address)
{
    struct udnl_irx_information probe;
    struct udnl_irx_information loaded;
    u32 image_size;
    u8 *image = read_file(path, &image_size);
    u8 *memory;
    u32 index;

    if (image == NULL || udnl_probe_irx(image, image_size, &probe) < 0)
    {
        return -1;
    }

    if (probe.memory_size < probe.text_size + probe.data_size)
    {
        return -1;
    }

    memory = malloc(probe.memory_size);
    if (memory == NULL || udnl_load_irx(image, image_size, memory, load_address, &loaded) < 0)
    {
        return -1;
    }

    if (loaded.entry != load_address + probe.entry)
    {
        return -1;
    }

    if (loaded.global_pointer != load_address + probe.global_pointer)
    {
        return -1;
    }

    if (loaded.memory_size != probe.memory_size)
    {
        return -1;
    }

    for (index = probe.text_size + probe.data_size; index < probe.memory_size; ++index)
    {
        if (memory[index] != 0)
        {
            return -1;
        }
    }

    free(memory);
    free(image);
    return 0;
}

int main(int argc, char **argv)
{
    int index;

    if (argc < 2)
    {
        fputs("usage: test_shared_irx_loader MODULE.irx...\n", stderr);
        return 2;
    }

    for (index = 1; index < argc; ++index)
    {
        if (test_module(argv[index], 0x830) < 0 || test_module(argv[index], 0x2000) < 0)
        {
            fprintf(stderr, "UDNL IRX loader: %s failed\n", argv[index]);
            return 1;
        }
    }

    puts("UDNL IRX loader: modules validated");
    return 0;
}
