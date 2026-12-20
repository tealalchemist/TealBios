// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/bit.h>
#include <common/compiler.h>
#include <ipc/osd_status.h>
#include <iop/sifcmd/sifcmd.h>
#include <iop/sifman/sifman.h>
#include <iop/threadman/thbase.h>

#include <iop/shared/status_service.h>

enum
{
    EE_DMA_ATTEMPTS = 32,
    EE_DMA_POLL_US = 1000,
};

static struct iop_sif_rpc_queue queue;
static struct iop_sif_rpc_server server;
static u32 rpc_buffer[OSD_STATUS_REQUEST_LIMIT / 4] ALIGN(16);
static osd_status_packet packet ALIGN(16);
static u32 destination;
static u32 sequence;
static int dma_id;
static u32 service_id;
static u32 poll_interval;
static u32 (*control_status)(int function, const u32 *words, u32 size);
static bool (*sample_status)(u32 *first, u32 *second);

static bool dma_pending()
{
    return dma_id != 0 && iop_sif_dma_status(dma_id) >= 0;
}

static void *handle_request(int function, void *buffer, int size)
{
    u32 *words = buffer;

    const bool whole_words = ALIGN_DOWN((u32)size, sizeof(u32)) == (u32)size;
    const bool size_valid = size >= (int)sizeof(u32) && size <= OSD_STATUS_REQUEST_LIMIT && whole_words;
    if (!size_valid)
    {
        words[0] = 0;
        return buffer;
    }

    if (function != OSD_STATUS_SET_DESTINATION)
    {
        u32 answer = 0;

        if (control_status != nullptr)
        {
            answer = control_status(function, words, (u32)size);
        }

        words[0] = answer;
        return buffer;
    }

    const u32 address = words[0];
    words[0] = 0;

    if (size != sizeof(u32))
    {
        return buffer;
    }

    if (sample_status == nullptr || (address & 63) != 0 || address > 0x02000000 - 64)
    {
        return buffer;
    }

    destination = 0;

    for (int attempt = 0; dma_pending(); ++attempt)
    {
        if (attempt == EE_DMA_ATTEMPTS)
        {
            return buffer;
        }

        iop_delay_thread(EE_DMA_POLL_US);
    }

    destination = address;
    words[0] = 1;
    return buffer;
}

static void publisher_thread(MAYBE_UNUSED void *argument)
{
    iop_sif_init_rpc(0);
    iop_sif_set_rpc_queue(&queue, iop_get_thread_id());
    iop_sif_register_rpc(&server, service_id, handle_request, rpc_buffer,
                         nullptr, nullptr, &queue);
    bool publish_first = true;

    for (;;)
    {
        struct iop_sif_rpc_server *request = iop_sif_get_next_request(&queue);

        if (request != nullptr)
        {
            iop_sif_execute_request(request);
            publish_first = true;
            continue;
        }

        if (destination == 0)
        {
            iop_sleep_thread();
            continue;
        }

        if (!dma_pending())
        {
            u32 first = 0;
            u32 second = 0;

            const bool sampled = sample_status(&first, &second);
            const bool changed = first != packet.first || second != packet.second;
            const bool publish = sampled && (publish_first || changed);

            if (publish)
            {
                u32 next = sequence + 1;

                if (next == 0)
                {
                    next = 2;
                }

                packet = (osd_status_packet)
                {
                    .sequence = next,
                    .first = first,
                    .second = second,
                    .end_sequence = next,
                };

                struct iop_sif_dma_transfer transfer =
                {
                    .source = &packet,
                    .destination = (void *)(uptr)(destination + (next & 1) * sizeof(packet)),
                    .size = sizeof(packet),
                    .attributes = 0,
                };

                dma_id = iop_sif_set_dma(&transfer, 1);

                if (dma_id != 0)
                {
                    sequence = next;
                    publish_first = false;
                }
                else
                {
                    publish_first = true;
                }
            }
        }

        iop_delay_thread(poll_interval);
    }
}

bool osd_status_start(u32 service, u32 interval_us,
                      bool (*sample)(u32 *first, u32 *second),
                      u32 (*control)(int function, const u32 *words, u32 size))
{
    service_id = service;
    poll_interval = interval_us;
    sample_status = sample;
    control_status = control;

    struct iop_thread_parameters parameters =
    {
        .attributes = IOP_THREAD_C,
        .entry = publisher_thread,
        .stack_size = 2048,
        .priority = 46,
    };

    const int thread = iop_create_thread(&parameters);

    if (thread < 0)
    {
        return false;
    }

    if (iop_start_thread(thread, nullptr) < 0)
    {
        iop_delete_thread(thread);
        return false;
    }

    return true;
}
