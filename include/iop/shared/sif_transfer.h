// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// Copies size bytes to EE memory over SIF DMA and waits for the copy to
// finish, so the caller can reuse source afterwards. Returns false if the
// transfer could not be queued. A zero-size transfer succeeds at once.
bool sif_transfer_to_ee(const void *source, u32 destination, u32 size);
