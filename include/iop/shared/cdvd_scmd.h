// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// Sends a CDVD S-command with its parameter bytes and reads the first
// output_size response bytes. Any extra response bytes are discarded by the
// next call. Returns false if the drive stays busy or the response is short.
// The caller must make sure no other S-command is in progress.
bool cdvd_s_command(u8 command, const u8 *input, u32 input_size, u8 *output, u32 output_size);
