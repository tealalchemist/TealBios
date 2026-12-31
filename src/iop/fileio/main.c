// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// FILEIO provides the EE's file RPC service, running open, read, write, seek
// and the rest through IOMAN, and the IOP heap service that loads files into
// IOP memory.

#include <common/bit.h>
#include <common/compiler.h>
#include <common/log.h>
#include <common/types.h>
#include <ipc/fileio.h>
#include <ipc/unaligned_read.h>
#include <iop/intrman/intrman.h>
#include <iop/ioman/ioman.h>
#include <iop/irx/module.h>
#include <iop/sifcmd/sifcmd.h>
#include <iop/sifman/sifman.h>
#include <iop/sysclib/sysclib.h>
#include <iop/sysmem/sysmem.h>
#include <iop/threadman/thbase.h>
#include <iop/shared/sif_transfer.h>

enum
{
    IOPHEAP_SERVICE_ID = 0x80000003,
    IOPHEAP_ALLOCATE = 1,
    IOPHEAP_FREE = 2,
    IOPHEAP_LOAD = 3,
    IOPHEAP_REQUEST_SIZE = 256,
    FILEIO_RPC_BUFFER_SIZE = 288,
    FILEIO_RESPONSE_SIZE = 16,
    FILEIO_READ_BUFFER_SIZE = 8192,
    FILEIO_COMPLETION_SIZE = sizeof(struct unaligned_read_data),
    FILEIO_THREAD_ATTRIBUTES = 0x02000000,
    FILEIO_THREAD_PRIORITY = 96,
    FILEIO_THREAD_STACK_SIZE = 4096,
    FILEIO_RESULT_DENIED = -5,
};

static struct iop_sif_rpc_queue rpc_queue;
static struct iop_sif_rpc_server heap_server;
static u8 heap_request[IOPHEAP_REQUEST_SIZE] ALIGN(16);
static u8 heap_response[FILEIO_RESPONSE_SIZE] ALIGN(16);
static struct iop_sif_rpc_server rpc_server;
static u8 rpc_buffer[FILEIO_RPC_BUFFER_SIZE] ALIGN(16);
static u8 response_buffer[FILEIO_RESPONSE_SIZE] ALIGN(16);
static u8 read_buffer[FILEIO_READ_BUFFER_SIZE] ALIGN(16);
static u8 completion_buffer[FILEIO_COMPLETION_SIZE] ALIGN(16);

struct iop_module_identity _irx_id =
{
    .name = "TealBios FILEIO",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

static int handle_read(const u32 *request)
{
    const int descriptor = (int)request[0];
    u32 destination = request[1];
    u32 remaining = request[2];
    const u32 completion_destination = request[3];
    u32 prefix;
    u32 middle;
    u32 total = 0;
    int result;

    struct unaligned_read_data *completion = (struct unaligned_read_data *)completion_buffer;

    memset(completion_buffer, 0, sizeof(completion_buffer));
    prefix = unaligned_read_head_size(destination);

    if (prefix > remaining)
    {
        prefix = remaining;
    }

    middle = ALIGN_DOWN(remaining - prefix, UNALIGNED_READ_ALIGNMENT);

    if (prefix != 0)
    {
        result = iop_read(descriptor, completion->head, (int)prefix);

        if (result < 0)
        {
            return result;
        }

        prefix = (u32)result;
        completion->head_size = prefix;
        completion->head_destination = destination;
        destination += prefix;
        remaining -= prefix;
        total += prefix;

        if (prefix == 0 || !unaligned_read_is_aligned(destination))
        {
            middle = 0;
        }
    }

    while (middle != 0)
    {
        u32 amount;

        if (middle > FILEIO_READ_BUFFER_SIZE)
        {
            amount = FILEIO_READ_BUFFER_SIZE;
        }
        else
        {
            amount = middle;
        }

        result = iop_read(descriptor, read_buffer, (int)amount);

        if (result < 0)
        {
            return result;
        }

        if (result == 0)
        {
            break;
        }

        if (!sif_transfer_to_ee(read_buffer, destination, (u32)result))
        {
            return FILEIO_RESULT_DENIED;
        }

        destination += (u32)result;
        remaining -= (u32)result;
        middle -= (u32)result;
        total += (u32)result;

        if ((u32)result != amount)
        {
            break;
        }
    }

    if (remaining != 0 && remaining < UNALIGNED_READ_ALIGNMENT)
    {
        result = iop_read(descriptor, completion->tail, (int)remaining);

        if (result < 0)
        {
            return result;
        }

        completion->tail_size = (u32)result;
        completion->tail_destination = destination;
        total += (u32)result;
    }

    if (!sif_transfer_to_ee(completion_buffer, completion_destination, sizeof(completion_buffer)))
    {
        return FILEIO_RESULT_DENIED;
    }

    return (int)total;
}

static int handle_write(const u32 *request)
{
    const int descriptor = (int)request[0];
    u32 source = request[1];
    u32 remaining = request[2];
    const u32 prefix = request[3];
    int written = 0;

    const bool prefix_valid = prefix <= 16 && prefix <= remaining;
    const bool range_valid = remaining <= 0x7fffffffu && source + remaining >= source;

    if (!prefix_valid || !range_valid)
    {
        return FILEIO_RESULT_DENIED;
    }

    if (prefix != 0)
    {
        written = iop_write(descriptor, &request[4], (int)prefix);

        if (written != (int)prefix)
        {
            return written;
        }

        source += prefix;
        remaining -= prefix;
    }

    while (remaining != 0)
    {
        struct iop_sif_rpc_header transfer;
        u32 amount = sizeof(read_buffer);

        if (remaining < sizeof(read_buffer))
        {
            amount = remaining;
        }

        const int fetched = iop_sif_get_other_data(&transfer, (void *)(uptr)source, read_buffer, (int)amount, 0);

        if (fetched < 0)
        {
            if (written != 0)
            {
                return written;
            }

            return FILEIO_RESULT_DENIED;
        }

        const int result = iop_write(descriptor, read_buffer, (int)amount);

        if (result < 0)
        {
            if (written != 0)
            {
                return written;
            }

            return result;
        }

        written += result;

        if (result != (int)amount)
        {
            break;
        }

        source += amount;
        remaining -= amount;
    }

    return written;
}

static void *handle_rpc(int function, void *buffer, int size)
{
    const u32 *request = buffer;
    s32 *response = (s32 *)response_buffer;
    int result = FILEIO_RESULT_DENIED;

    memset(response_buffer, 0, sizeof(response_buffer));

    switch (function)
    {
    case FILEIO_COMMAND_OPEN:
    {
        const char *path = (const char *)&request[1];
        result = iop_open(path, (int)request[0], 0);

        if (result < 0)
        {
            log_warning("open failed: %s (%d)", path, result);
        }

        break;
    }
    case FILEIO_COMMAND_CLOSE:
        result = iop_close((int)request[0]);
        break;
    case FILEIO_COMMAND_READ:
        result = handle_read(request);
        break;
    case FILEIO_COMMAND_WRITE:
        if (size < 32)
        {
            log_warning("write request too short: %d bytes", size);
            break;
        }

        result = handle_write(request);
        break;
    case FILEIO_COMMAND_SEEK:
        result = iop_seek((int)request[0], (int)request[1], (int)request[2]);
        break;
    default:
        iop_kernel_printf("TealBios FILEIO unsupported command=%d\n", function);
        break;
    }

    response[0] = result;
    return response_buffer;
}

static int load_into_iop_heap(u32 address, const char *path, int path_size)
{
    int end;

    for (end = 0; end < path_size && path[end] != 0; ++end)
    {
    }

    if (address == 0 || end == path_size)
    {
        return -1;
    }

    void *destination = (void *)(uptr)address;
    const u32 block = (u32)(uptr)iop_query_block_top_address(destination);
    int capacity = iop_query_block_size(destination);

    if (capacity <= 0 || block > address || address - block >= (u32)capacity)
    {
        return -1;
    }

    capacity -= (int)(address - block);

    const int fd = iop_open(path, 1, 0);

    if (fd < 0)
    {
        return -1;
    }

    const int length = iop_seek(fd, 0, IOP_SEEK_END);
    int result = -1;

    if (length >= 0 && length <= capacity && iop_seek(fd, 0, IOP_SEEK_SET) == 0)
    {
        int remaining = length;
        u8 *cursor = destination;

        while (remaining != 0)
        {
            const int count = iop_read(fd, cursor, remaining);

            if (count <= 0 || count > remaining)
            {
                break;
            }

            remaining -= count;
            cursor += count;
        }

        if (remaining == 0)
        {
            result = 0;
        }
    }

    iop_close(fd);
    return result;
}

static void *handle_heap_rpc(int function, void *buffer, int size)
{
    const u32 *request = buffer;
    u32 result = (u32)-1;

    switch (function)
    {
    case IOPHEAP_ALLOCATE:
        result = 0;

        if (size >= 4 && request[0] != 0)
        {
            result = (u32)(uptr)iop_allocate_system_memory(IOP_ALLOCATE_LOW, request[0], 0);
        }

        break;
    case IOPHEAP_FREE:
        if (size >= 4)
        {
            result = (u32)iop_free_system_memory((void *)(uptr)request[0]);
        }

        break;
    case IOPHEAP_LOAD:
        if (size > 4 && size <= IOPHEAP_REQUEST_SIZE)
        {
            result = (u32)load_into_iop_heap(request[0], (const char *)(request + 1), size - 4);
        }

        break;
    default:
        break;
    }

    memset(heap_response, 0, sizeof(heap_response));
    ((u32 *)heap_response)[0] = result;
    return heap_response;
}

static void rpc_thread(MAYBE_UNUSED void *argument)
{
    iop_sif_init_rpc(0);
    iop_sif_set_rpc_queue(&rpc_queue, iop_get_thread_id());
    iop_sif_register_rpc(&rpc_server, FILEIO_SERVICE_ID, handle_rpc,
                         rpc_buffer, 0, 0, &rpc_queue);
    // Both American Chopper titles repeatedly bound this RPC before
    // loading game modules. SCPH-39001 FILEIO registers the service
    // independently of the local IOP heap exports.
    iop_sif_register_rpc(&heap_server, IOPHEAP_SERVICE_ID, handle_heap_rpc,
                         heap_request, 0, 0, &rpc_queue);
    iop_kernel_printf("TealBios FILEIO and IOPHEAP RPC services ready\n");
    iop_sif_rpc_loop(&rpc_queue);
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    struct iop_thread_parameters parameters;
    int thread_id;

    parameters.attributes = FILEIO_THREAD_ATTRIBUTES;
    parameters.option = 0;
    parameters.entry = rpc_thread;
    parameters.stack_size = FILEIO_THREAD_STACK_SIZE;
    parameters.priority = FILEIO_THREAD_PRIORITY;
    thread_id = iop_create_thread(&parameters);

    if (thread_id < 0 || iop_start_thread(thread_id, 0) < 0)
    {
        iop_kernel_printf("TealBios FILEIO thread creation failed\n");
        return IOP_MODULE_NON_RESIDENT;
    }

    return IOP_MODULE_RESIDENT;
}
