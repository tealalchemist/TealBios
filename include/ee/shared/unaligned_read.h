// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

EXTERN_C_BEGIN

// Copies the head and tail of a FILEIO or MCSERV read into place. Returns
// false if the IOP reported impossible sizes.
bool ee_finish_unaligned_read(const void *data);

EXTERN_C_END
