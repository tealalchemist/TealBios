// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/loadcore/executable.h>

#include <iop/shared/elf.h>
#include <iop/shared/irx_loader.h>

// Sanity limits on the header tables of an image whose size is unknown.
enum
{
    PROGRAM_HEADER_LIMIT = 16,
    SECTION_HEADER_LIMIT = 64,
};

static int add_extent(u32 offset, u32 size, u32 *extent)
{
    if (offset > 0xffffffffu - size)
    {
        return -1;
    }

    if (offset + size > *extent)
    {
        *extent = offset + size;
    }

    return 0;
}

static int determine_image_size(const void *image, u32 *result)
{
    const struct elf_header *header = image;
    const struct elf_program_header *programs;
    const struct elf_section_header *sections;
    u32 extent = sizeof(*header);
    u32 index;

    if (header == 0 || result == 0 || !elf_identity_valid(header))
    {
        return -1;
    }

    if (header->program_entry_size != sizeof(*programs) || header->section_entry_size != sizeof(*sections))
    {
        return -1;
    }

    if (header->program_count > PROGRAM_HEADER_LIMIT || header->section_count > SECTION_HEADER_LIMIT)
    {
        return -1;
    }

    if (add_extent(header->program_offset, header->program_count * sizeof(*programs), &extent) < 0)
    {
        return -1;
    }

    if (add_extent(header->section_offset, header->section_count * sizeof(*sections), &extent) < 0)
    {
        return -1;
    }

    programs = elf_program_headers(header);

    for (index = 0; index < header->program_count; ++index)
    {
        if (add_extent(programs[index].offset, programs[index].file_size, &extent) < 0)
        {
            return -1;
        }
    }

    sections = elf_section_headers(header);

    for (index = 0; index < header->section_count; ++index)
    {
        if (sections[index].type == ELF_SECTION_NOBITS)
        {
            continue;
        }

        if (add_extent(sections[index].offset, sections[index].size, &extent) < 0)
        {
            return -1;
        }
    }

    *result = extent;
    return 0;
}

static void copy_information(
    const struct udnl_irx_information *source,
    struct iop_executable_information *destination)
{
    destination->type = IOP_EXECUTABLE_TYPE_IRX;
    destination->entry = (void *)(uptr)source->entry;
    destination->global_pointer = (void *)(uptr)source->global_pointer;
    destination->text_start = 0;
    destination->text_size = source->text_size;
    destination->data_size = source->data_size;
    destination->bss_size = source->bss_size;
    destination->memory_size = source->memory_size;
    destination->identity =
        (struct iop_module_identity *)(uptr)source->identity;
}

int loadcore_probe_irx_image(const void *image,
                             struct iop_executable_information *information,
                             u32 *image_size)
{
    struct udnl_irx_information probed;
    u32 size;

    if (information == 0 || determine_image_size(image, &size) < 0 || udnl_probe_irx(image, size, &probed) < 0)
    {
        return -1;
    }

    copy_information(&probed, information);
    *image_size = size;
    return IOP_EXECUTABLE_TYPE_IRX;
}

int loadcore_load_irx_image(const void *image, void *destination,
                            u32 load_address,
                            struct iop_executable_information *information)
{
    struct udnl_irx_information loaded;
    u32 size;

    if (information == 0 || determine_image_size(image, &size) < 0)
    {
        return -1;
    }

    if (udnl_load_irx(image, size, destination, load_address, &loaded) < 0)
    {
        return -1;
    }

    copy_information(&loaded, information);
    information->text_start = destination;
    return 0;
}
