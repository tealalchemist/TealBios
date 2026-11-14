// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// SIF command packets, shared by the EE library and SIFCMD.
enum
{
    SIF_COMMAND_HEADER_SIZE = 16,
    // The largest packet either side sends or accepts.
    SIF_COMMAND_PACKET_LIMIT = 112,
};

// System commands have bit 31 set. The low bits index the receiver's system
// handler table.
#define SIF_COMMAND_SYSTEM         0x80000000u
#define SIF_COMMAND_CHANGE_ADDRESS 0x80000000u
#define SIF_COMMAND_SET_REGISTER   0x80000001u
#define SIF_COMMAND_INITIALIZE     0x80000002u
#define SIF_COMMAND_REBOOT         0x80000003u
#define SIF_COMMAND_RPC_END        0x80000008u
#define SIF_COMMAND_RPC_BIND       0x80000009u
#define SIF_COMMAND_RPC_CALL       0x8000000au
#define SIF_COMMAND_RPC_DATA       0x8000000cu

// Handshake bits in the SIF flag registers.
enum
{
    SIF_STATUS_INITIALIZED = 0x00010000,
    SIF_STATUS_COMMAND_INITIALIZED = 0x00020000,
    SIF_STATUS_BOOT_COMPLETE = 0x00040000,
};
