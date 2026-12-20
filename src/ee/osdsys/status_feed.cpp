// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/status_feed.hpp>

#include <common/bit.h>
#include <ee/hw/addresses.h>
#include <ee/shared/memory.h>

static constexpr u32 rpc_attempts = 1000000;
static constexpr u32 bind_retries = 3;

bool StatusFeed::Bind(ee_sif_command_context& sif, u32 service)
{
    for (u32 attempt = 0; !m_client.bound && attempt < bind_retries; ++attempt)
    {
        ee_sif_rpc_bind(&sif, &m_client, service, rpc_attempts);
    }

    return m_client.bound;
}

bool StatusFeed::Start(ee_sif_command_context& sif, u32 service)
{
    if (!Bind(sif, service))
    {
        return false;
    }

    // A timed-out registration may still reach the IOP and need revoking.
    m_destination_requested = true;
    return SetDestination(sif, static_cast<u32>(reinterpret_cast<uptr>(m_packets)));
}

bool StatusFeed::Stop(ee_sif_command_context& sif)
{
    if (!m_destination_requested)
    {
        return true;
    }

    if (!SetDestination(sif, 0))
    {
        return false;
    }

    m_destination_requested = false;
    return true;
}

bool StatusFeed::SetDestination(ee_sif_command_context& sif, u32 address)
{
    u32 reply;
    return Call(sif, OSD_STATUS_SET_DESTINATION, address, reply) && reply == 1;
}

bool StatusFeed::Call(ee_sif_command_context& sif, s32 function, u32 request, u32& result)
{
    return Call(sif, function, &request, sizeof(request), result);
}

bool StatusFeed::Call(ee_sif_command_context& sif, s32 function, const void* request, u32 size,
                      u32& result)
{
    const bool whole_words = ALIGN_DOWN(size, sizeof(u32)) == size;
    if (size == 0 || size > sizeof(m_request) || !whole_words)
    {
        return false;
    }

    memcpy(m_request, request, size);
    const bool called = ee_sif_rpc_call(&sif, &m_client, function, m_request, size, m_reply,
                                        sizeof(u32), rpc_attempts);

    if (!called)
    {
        return false;
    }

    const auto* reply = static_cast<const volatile u32*>(ee_uncached(m_reply));
    result = reply[0];
    return true;
}

bool StatusFeed::Read(u32& first, u32& second) const
{
    const auto* packets = static_cast<const volatile osd_status_packet*>(ee_uncached(m_packets));
    const u32 first_sequence = packets[0].sequence;
    const u32 second_sequence = packets[1].sequence;
    const bool second_is_newer = first_sequence == 0
        || (second_sequence != 0 && static_cast<s32>(second_sequence - first_sequence) > 0);
    u32 sequence = first_sequence;
    u32 newest = 0;

    if (second_is_newer)
    {
        sequence = second_sequence;
        newest = 1;
    }

    const auto& packet = packets[newest];
    const u32 sample_first = packet.first;
    const u32 sample_second = packet.second;

    if (sequence == 0 || packet.end_sequence != sequence || packet.sequence != sequence)
    {
        return false;
    }

    first = sample_first;
    second = sample_second;
    return true;
}
