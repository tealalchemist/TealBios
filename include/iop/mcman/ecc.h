// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// PS2 memory card error correction. Each 128-byte chunk of a page gets three
// ECC bytes in the page's spare area: column parity, then two line parities.
enum
{
    MC_ECC_CHUNK_SIZE = 128,
    MC_ECC_BYTES = 3,
    MC_ECC_PAGE_SIZE = 512,
    // The spare area holds the four chunks' ECC, then zero padding.
    MC_ECC_SPARE_SIZE = 16,
};

// Builds the parity table. Call once before the other functions.
void mc_ecc_initialize();
void mc_ecc_chunk(const u8 *data, u8 *ecc);
void mc_ecc_page(const u8 *page, u8 *spare);
