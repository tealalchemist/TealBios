// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// Expected values come from a reference implementation that reproduces the
// ECC of every written page on several memory card images made by other
// software.

#include <string.h>

#include <iop/mcman/ecc.h>

static int check_chunk(const u8 *data, u8 first, u8 second, u8 third)
{
    u8 ecc[MC_ECC_BYTES];
    mc_ecc_chunk(data, ecc);
    return ecc[0] == first && ecc[1] == second && ecc[2] == third;
}

int main()
{
    u8 chunk[MC_ECC_CHUNK_SIZE];
    u8 page[MC_ECC_PAGE_SIZE];
    u8 spare[MC_ECC_SPARE_SIZE];

    mc_ecc_initialize();

    memset(chunk, 0, sizeof(chunk));

    if (!check_chunk(chunk, 0x77, 0x7f, 0x7f))
    {
        return 1;
    }

    memset(chunk, 0xff, sizeof(chunk));

    if (!check_chunk(chunk, 0x77, 0x7f, 0x7f))
    {
        return 2;
    }

    for (u32 index = 0; index < sizeof(chunk); ++index)
    {
        chunk[index] = (u8)(index * 37 + 11);
    }

    if (!check_chunk(chunk, 0x07, 0x5e, 0x21))
    {
        return 3;
    }

    memset(chunk, 0, sizeof(chunk));
    chunk[5] = 0x01;

    if (!check_chunk(chunk, 0x70, 0x05, 0x7a))
    {
        return 4;
    }

    memset(chunk, 0, sizeof(chunk));
    chunk[3] = 0x3c;
    chunk[100] = 0x80;

    if (!check_chunk(chunk, 0x07, 0x64, 0x1b))
    {
        return 5;
    }

    for (u32 index = 0; index < sizeof(page); ++index)
    {
        page[index] = (u8)(index * 73 + 5);
    }

    memset(spare, 0xaa, sizeof(spare));
    mc_ecc_page(page, spare);

    static const u8 expected[MC_ECC_SPARE_SIZE] =
    {
        0x07, 0x63, 0x1c, 0x07, 0x63, 0x1c, 0x07, 0x63, 0x1c, 0x07, 0x63, 0x1c, 0, 0, 0, 0,
    };

    if (memcmp(spare, expected, sizeof(spare)) != 0)
    {
        return 6;
    }

    return 0;
}
