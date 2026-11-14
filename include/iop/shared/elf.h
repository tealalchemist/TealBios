// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

// 32-bit little-endian MIPS ELF, as used by IRX modules and EE executables.
// The structures are packed because loaders read them straight out of
// image buffers.

enum
{
    ELF_CLASS_32 = 1,
    ELF_DATA_LITTLE_ENDIAN = 1,
    ELF_TYPE_EXECUTABLE = 2,
    ELF_TYPE_IRX = 0xff80,
    ELF_MACHINE_MIPS = 8,
    ELF_PROGRAM_LOAD = 1,
    ELF_PROGRAM_IOPMOD = 0x70000080,
    ELF_SECTION_NOBITS = 8,
    ELF_SECTION_REL = 9,
};

struct elf_header
{
    u8 identity[16];
    u16 type;
    u16 machine;
    u32 version;
    u32 entry;
    u32 program_offset;
    u32 section_offset;
    u32 flags;
    u16 header_size;
    u16 program_entry_size;
    u16 program_count;
    u16 section_entry_size;
    u16 section_count;
    u16 string_section;
} PACKED;

struct elf_program_header
{
    u32 type;
    u32 offset;
    u32 virtual_address;
    u32 physical_address;
    u32 file_size;
    u32 memory_size;
    u32 flags;
    u32 alignment;
} PACKED;

struct elf_section_header
{
    u32 name;
    u32 type;
    u32 flags;
    u32 address;
    u32 offset;
    u32 size;
    u32 link;
    u32 information;
    u32 alignment;
    u32 entry_size;
} PACKED;

struct elf_relocation
{
    u32 offset;
    u32 information;
} PACKED;

STATIC_ASSERT(sizeof(struct elf_header) == 52, "ELF header size changed");
STATIC_ASSERT(sizeof(struct elf_program_header) == 32, "ELF program header size changed");
STATIC_ASSERT(sizeof(struct elf_section_header) == 40, "ELF section header size changed");

// Magic number, 32-bit class and little-endian byte order.
static inline bool elf_identity_valid(const struct elf_header *header)
{
    return header->identity[0] == 0x7f && header->identity[1] == 'E' && header->identity[2] == 'L'
        && header->identity[3] == 'F' && header->identity[4] == ELF_CLASS_32
        && header->identity[5] == ELF_DATA_LITTLE_ENDIAN;
}

// The program and section header tables of an ELF image in memory. Callers
// check the table ranges first.
static inline const struct elf_program_header *elf_program_headers(const struct elf_header *header)
{
    return (const struct elf_program_header *)((const u8 *)header + header->program_offset);
}

static inline const struct elf_section_header *elf_section_headers(const struct elf_header *header)
{
    return (const struct elf_section_header *)((const u8 *)header + header->section_offset);
}

static inline u32 elf_relocation_type(const struct elf_relocation *relocation)
{
    return relocation->information & 0xff;
}
