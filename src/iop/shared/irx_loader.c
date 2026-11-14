// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/shared/irx_loader.h>

#include <iop/shared/elf.h>

enum
{
    MIPS_RELOCATION_NONE = 0,
    MIPS_RELOCATION_16 = 1,
    MIPS_RELOCATION_32 = 2,
    MIPS_RELOCATION_REL32 = 3,
    MIPS_RELOCATION_26 = 4,
    MIPS_RELOCATION_HI16 = 5,
    MIPS_RELOCATION_LO16 = 6,
};

struct iop_module_header
{
    u32 identity;
    u32 entry;
    u32 global_pointer;
    u32 text_size;
    u32 data_size;
    u32 bss_size;
} PACKED;

struct irx_layout
{
    const struct elf_header *header;
    const struct elf_program_header *load;
    const struct iop_module_header *module;
    u32 memory_size;
};

static int range_valid(u32 offset, u32 length, u32 size)
{
    return offset <= size && length <= size - offset;
}

static int inspect(const void *image_address, u32 image_size,
                   struct irx_layout *layout)
{
    const u8 *image = image_address;
    const struct elf_header *header;
    const struct elf_program_header *programs;
    const struct elf_program_header *load = 0;
    const struct iop_module_header *module = 0;
    u32 index;

    if (image == 0 || layout == 0 || image_size < sizeof(*header))
    {
        return -1;
    }

    header = (const struct elf_header *)image;

    if (!elf_identity_valid(header))
    {
        return -1;
    }

    if (header->type != ELF_TYPE_IRX || header->machine != ELF_MACHINE_MIPS)
    {
        return -1;
    }

    if (header->program_entry_size != sizeof(*programs) || header->program_count != 2)
    {
        return -1;
    }

    if (!range_valid(header->program_offset, header->program_count * sizeof(*programs), image_size))
    {
        return -1;
    }

    programs = elf_program_headers(header);

    for (index = 0; index < header->program_count; ++index)
    {
        if (programs[index].type == ELF_PROGRAM_IOPMOD)
        {
            if (!range_valid(programs[index].offset, sizeof(*module), image_size))
            {
                return -1;
            }

            module = (const struct iop_module_header *)(image
                                                      + programs[index].offset);
        }
        else if (programs[index].type == ELF_PROGRAM_LOAD)
        {
            load = &programs[index];
        }
    }

    if (module == 0 || load == 0 || load->file_size > load->memory_size)
    {
        return -1;
    }

    if (!range_valid(load->offset, load->file_size, image_size))
    {
        return -1;
    }

    if (module->text_size > load->memory_size)
    {
        return -1;
    }

    if (module->data_size > load->memory_size - module->text_size)
    {
        return -1;
    }

    u32 initialized_size = module->text_size + module->data_size;
    u32 segment_bss = load->memory_size - initialized_size;
    u32 memory_size = load->memory_size;

    if (module->bss_size > segment_bss)
    {
        // ATV Offroad Fury's 989SND.IRX loaded on SCPH-39001 but returned
        // -22 here. Its load segment ends at 0x19718 and its BSS accounting
        // reaches 0x19720, the next 16-byte boundary.
        // Older IRX headers can count the final alignment padding in BSS
        // even though the load segment stops before it.
        u32 padding = module->bss_size - segment_bss;
        const bool within_alignment = padding <= ((0u - memory_size) & 15u);
        const bool fits = padding <= 0xffffffffu - memory_size;

        if (!within_alignment || !fits)
        {
            return -1;
        }

        memory_size += padding;
    }

    layout->header = header;
    layout->load = load;
    layout->module = module;
    layout->memory_size = memory_size;
    return 0;
}

static void fill_information(const struct irx_layout *layout, u32 base,
                             struct udnl_irx_information *information)
{
    information->entry = base + layout->module->entry;
    information->global_pointer = base + layout->module->global_pointer;

    if (layout->module->identity == IRX_NO_IDENTITY)
    {
        information->identity = IRX_NO_IDENTITY;
    }
    else
    {
        information->identity = base + layout->module->identity;
    }

    information->text_size = layout->module->text_size;
    information->data_size = layout->module->data_size;
    information->bss_size = layout->module->bss_size;
    information->memory_size = layout->memory_size;
}

int udnl_probe_irx(const void *image, u32 image_size,
                   struct udnl_irx_information *information)
{
    struct irx_layout layout;

    if (information == 0 || inspect(image, image_size, &layout) < 0)
    {
        return -1;
    }

    fill_information(&layout, 0, information);
    return 0;
}

static void copy_bytes(u8 *destination, const u8 *source, u32 size)
{
    while (size-- != 0)
    {
        *destination++ = *source++;
    }
}

static void zero_bytes(u8 *destination, u32 size)
{
    while (size-- != 0)
    {
        *destination++ = 0;
    }
}

static int apply_relocations(const u8 *image, u32 image_size,
                             const struct elf_header *header,
                             u8 *destination, u32 memory_size,
                             u32 load_address)
{
    const struct elf_section_header *sections;
    u32 section_index;

    if (header->section_entry_size != sizeof(*sections))
    {
        return -1;
    }

    if (!range_valid(header->section_offset, header->section_count * sizeof(*sections), image_size))
    {
        return -1;
    }

    sections = elf_section_headers(header);

    for (section_index = 0; section_index < header->section_count; ++section_index)
    {
        const struct elf_section_header *section = &sections[section_index];
        const struct elf_relocation *relocations;
        u32 count;
        u32 index;

        if (section->type != ELF_SECTION_REL)
        {
            continue;
        }

        if (section->entry_size != sizeof(*relocations) || section->size % sizeof(*relocations) != 0)
        {
            return -1;
        }

        if (!range_valid(section->offset, section->size, image_size))
        {
            return -1;
        }

        relocations = (const struct elf_relocation *)(image + section->offset);
        count = section->size / sizeof(*relocations);

        for (index = 0; index < count; ++index)
        {
            const struct elf_relocation *relocation = &relocations[index];
            u32 type = elf_relocation_type(relocation);
            u32 *word;

            if (!range_valid(relocation->offset, sizeof(*word), memory_size))
            {
                return -1;
            }

            word = (u32 *)(destination + relocation->offset);

            switch (type)
            {
            case MIPS_RELOCATION_NONE:
            case MIPS_RELOCATION_REL32:
            case MIPS_RELOCATION_LO16:
                break;
            case MIPS_RELOCATION_16:
            {
                s16 value = (s16)(*word & 0xffff);
                *word = (*word & 0xffff0000)
                      | ((load_address + (u32)(s32)value) & 0xffff);
                break;
            }
            case MIPS_RELOCATION_32:
                *word += load_address;
                break;
            case MIPS_RELOCATION_26:
            {
                u32 target = ((*word & 0x03ffffff) << 2)
                           | ((load_address + relocation->offset) & 0xf0000000);
                target += load_address;
                *word = (*word & 0xfc000000) | ((target >> 2) & 0x03ffffff);
                break;
            }
            case MIPS_RELOCATION_HI16:
            {
                u32 *low_word;
                s32 low;
                u32 value;

                if (index + 1 >= count || elf_relocation_type(&relocations[index + 1]) != MIPS_RELOCATION_LO16)
                {
                    return -1;
                }

                if (!range_valid(relocations[index + 1].offset, sizeof(*low_word), memory_size))
                {
                    return -1;
                }

                low_word = (u32 *)(destination
                                 + relocations[index + 1].offset);
                low = (s16)(*low_word & 0xffff);
                value = ((*word & 0xffff) << 16) + (u32)low + load_address;
                *word = (*word & 0xffff0000) | ((value + 0x8000) >> 16);
                *low_word = (*low_word & 0xffff0000) | (value & 0xffff);
                ++index;
                break;
            }
            default:
                return -1;
            }
        }
    }

    return 0;
}

int udnl_load_irx(const void *image_address, u32 image_size,
                  void *destination_address, u32 load_address,
                  struct udnl_irx_information *information)
{
    const u8 *image = image_address;
    u8 *destination = destination_address;
    struct irx_layout layout;

    if (destination == 0 || information == 0 || inspect(image, image_size, &layout) < 0)
    {
        return -1;
    }

    copy_bytes(destination, image + layout.load->offset,
               layout.load->file_size);
    zero_bytes(destination + layout.load->file_size,
               layout.memory_size - layout.load->file_size);

    if (apply_relocations(image, image_size, layout.header, destination, layout.load->memory_size, load_address) < 0)
    {
        return -1;
    }

    fill_information(&layout, load_address, information);
    return 0;
}
