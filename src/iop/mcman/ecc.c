// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/mcman/ecc.h>

enum
{
    // Bit 7 of a table entry is the parity of the whole byte.
    ECC_BYTE_PARITY = 0x80,
    ECC_COLUMN_MASK = 0x77,
    ECC_LINE_MASK = 0x7f,
};

// Table bit n is the parity of the byte's bits under mask n. Bit 3 is unused.
static const u8 parity_masks[8] = {0x55, 0x33, 0x0f, 0x00, 0xaa, 0xcc, 0xf0, 0xff};

static u8 parity_table[256];

static u8 parity(u8 value)
{
    value ^= value >> 4;
    value ^= value >> 2;
    value ^= value >> 1;
    return value & 1;
}

void mc_ecc_initialize()
{
    for (u32 value = 0; value < 256; ++value)
    {
        u8 bits = 0;

        for (u32 bit = 0; bit < 8; ++bit)
        {
            bits |= (u8)(parity((u8)(value & parity_masks[bit])) << bit);
        }

        parity_table[value] = bits;
    }
}

void mc_ecc_chunk(const u8 *data, u8 *ecc)
{
    u8 column = 0;
    u8 line_low = 0;
    u8 line_high = 0;

    for (u32 index = 0; index < MC_ECC_CHUNK_SIZE; ++index)
    {
        const u8 bits = parity_table[data[index]];
        column ^= bits;

        if ((bits & ECC_BYTE_PARITY) != 0)
        {
            line_low ^= (u8)~index;
            line_high ^= (u8)index;
        }
    }

    ecc[0] = (u8)~column & ECC_COLUMN_MASK;
    ecc[1] = (u8)~line_low & ECC_LINE_MASK;
    ecc[2] = (u8)~line_high & ECC_LINE_MASK;
}

void mc_ecc_page(const u8 *page, u8 *spare)
{
    u32 chunk = 0;

    for (; chunk < MC_ECC_PAGE_SIZE / MC_ECC_CHUNK_SIZE; ++chunk)
    {
        mc_ecc_chunk(&page[chunk * MC_ECC_CHUNK_SIZE], &spare[chunk * MC_ECC_BYTES]);
    }

    for (u32 index = chunk * MC_ECC_BYTES; index < MC_ECC_SPARE_SIZE; ++index)
    {
        spare[index] = 0;
    }
}
