// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// Low-memory words where EXCEPMAN's vectors save the interrupted state.
// INTRMAN reads the general exception's slots to build its frame.
#define IOP_EXCEPTION_SAVED_AT     0x400
#define IOP_EXCEPTION_SAVED_EPC    0x404
#define IOP_EXCEPTION_SAVED_STATUS 0x408
#define IOP_EXCEPTION_SAVED_CAUSE  0x40c
#define IOP_EXCEPTION_SAVED_K0     0x410

#define IOP_DEBUG_SAVED_K0     0x420
#define IOP_DEBUG_SAVED_EPC    0x424
#define IOP_DEBUG_SAVED_CAUSE  0x428
#define IOP_DEBUG_SAVED_STATUS 0x42c
#define IOP_DEBUG_SAVED_DCIC   0x430

// One handler per exception code. The debug vector jumps through the last.
#define IOP_EXCEPTION_DISPATCH 0x440
#define IOP_DEBUG_HANDLER (IOP_EXCEPTION_DISPATCH + 15 * 4)
