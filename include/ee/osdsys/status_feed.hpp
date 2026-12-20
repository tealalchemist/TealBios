// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ipc/osd_status.h>
#include <ee/shared/sif_command.h>

class StatusFeed
{
public:
    bool Bind(ee_sif_command_context& sif, u32 service);
    bool Start(ee_sif_command_context& sif, u32 service);
    bool Stop(ee_sif_command_context& sif);
    bool Read(u32& first, u32& second) const;
    bool Call(ee_sif_command_context& sif, s32 function, u32 request, u32& result,
              u32 attempts = rpc_attempts);
    // Sends size bytes of request words, at most 128.
    bool Call(ee_sif_command_context& sif, s32 function, const void* request, u32 size,
              u32& result, u32 attempts = rpc_attempts);

private:
    static constexpr u32 rpc_attempts = 1000000;

    bool SetDestination(ee_sif_command_context& sif, u32 address);

    ee_sif_rpc_client m_client{};
    alignas(64) u32 m_request[32]{};
    alignas(64) u32 m_reply[16]{};
    // The IOP writes two packets in a dedicated EE cache line.
    alignas(64) osd_status_packet m_packets[4]{};
    bool m_destination_requested{};
};
