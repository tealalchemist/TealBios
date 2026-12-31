// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// MCSERV provides the memory card RPC service the EE binds to. It answers card
// info, directory and read requests through MCMAN.

#include <common/bit.h>
#include <common/compiler.h>
#include <common/types.h>
#include <ipc/memory_card.h>
#include <ipc/unaligned_read.h>
#include <iop/intrman/intrman.h>
#include <iop/mcman/mcman.h>
#include <iop/irx/module.h>
#include <iop/sifcmd/sifcmd.h>
#include <iop/sifman/sifman.h>
#include <iop/sysclib/sysclib.h>
#include <iop/sysmem/sysmem.h>
#include <iop/threadman/thbase.h>
#include <iop/shared/sif_transfer.h>

enum
{
    MCSERV_RPC_BUFFER_SIZE = 1056,
    MCSERV_DIRECTORY_ENTRY_SIZE = 64,
    MCSERV_DIRECTORY_LIMIT = 16,
    MCSERV_READ_BUFFER_SIZE = 8192,
    MCSERV_COMPLETION_SIZE = 64,
    MCSERV_THREAD_ATTRIBUTES = 0x02000000,
    MCSERV_THREAD_PRIORITY = 104,
    MCSERV_THREAD_STACK_SIZE = 4096,
    MCSERV_RESULT_DENIED = -5,
};

static struct iop_sif_rpc_queue rpc_queue;
static struct iop_sif_rpc_server rpc_server;
static u8 rpc_buffer[MCSERV_RPC_BUFFER_SIZE] ALIGN(16);
static u8 response_buffer[16] ALIGN(16);
static u8 directory_buffer[MCSERV_DIRECTORY_ENTRY_SIZE
                           * MCSERV_DIRECTORY_LIMIT] ALIGN(16);
static u8 read_buffer[MCSERV_READ_BUFFER_SIZE] ALIGN(16);
static u8 completion_buffer[MCSERV_COMPLETION_SIZE] ALIGN(16);
STATIC_ASSERT(MCSERV_COMPLETION_SIZE >= sizeof(struct unaligned_read_data), "MCSERV completion block too small");

struct iop_module_identity _irx_id =
{
    .name = "TealBios MCSERV",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

static int handle_get_info(u32 *request)
{
    s32 *completion = (s32 *)completion_buffer;
    const int port = (int)request[1];
    const int slot = (int)request[2];
    int result;

    memset(completion_buffer, 0, sizeof(completion_buffer));
    result = iop_mc_detect_card(port, slot);
    completion[0] = iop_mc_get_type(port, slot);

    if (result >= 0)
    {
        completion[1] = iop_mc_get_free_clusters(port, slot);
    }
    else
    {
        completion[1] = 0;
    }

    if (!sif_transfer_to_ee(completion_buffer, request[7], sizeof(completion_buffer)))
    {
        return MCSERV_RESULT_DENIED;
    }

    return result;
}

static int handle_get_directory(u32 *request)
{
    const int port = (int)request[0];
    const int slot = (int)request[1];
    const int mode = (int)request[2];
    int maximum = (int)request[3];
    const u32 destination = request[4];
    const char *path = (const char *)&request[5];
    int count = 0;
    int result;

    if (maximum < 0 || destination == 0)
    {
        return MCSERV_RESULT_DENIED;
    }

    if (maximum > MCSERV_DIRECTORY_LIMIT)
    {
        maximum = MCSERV_DIRECTORY_LIMIT;
    }

    while (count < maximum)
    {
        memset(directory_buffer, 0, MCSERV_DIRECTORY_ENTRY_SIZE);
        int directory_mode;

        if (count == 0)
        {
            directory_mode = mode;
        }
        else
        {
            directory_mode = 1;
        }

        result = iop_mc_get_directory(
            port, slot, path, directory_mode, 1,
            directory_buffer);

        if (result < 0)
        {
            iop_kernel_printf(
                "TealBios MCSERV get directory failed: "
                "path=%s index=%d result=%d\n",
                path, count, result);
            return result;
        }

        if (result == 0)
        {
            break;
        }

        if (!sif_transfer_to_ee(directory_buffer,
                                destination + (u32)count * MCSERV_DIRECTORY_ENTRY_SIZE,
                                MCSERV_DIRECTORY_ENTRY_SIZE))
        {
            return MCSERV_RESULT_DENIED;
        }

        ++count;
    }

    return count;
}

static int handle_read(u32 *request)
{
    const int descriptor = (int)request[0];
    u32 remaining = request[3];
    u32 destination = request[6];
    const u32 completion_destination = request[7];
    u32 prefix;
    u32 middle;
    u32 suffix;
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
        result = iop_mc_read(descriptor, completion->head, prefix);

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

        if (middle > MCSERV_READ_BUFFER_SIZE)
        {
            amount = MCSERV_READ_BUFFER_SIZE;
        }
        else
        {
            amount = middle;
        }

        result = iop_mc_read(descriptor, read_buffer, (int)amount);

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
            return MCSERV_RESULT_DENIED;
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
        result = iop_mc_read(descriptor, completion->tail, remaining);

        if (result < 0)
        {
            return result;
        }

        suffix = (u32)result;
        completion->tail_size = suffix;
        completion->tail_destination = destination;
        total += suffix;
    }

    if (!sif_transfer_to_ee(completion_buffer, completion_destination, sizeof(completion_buffer)))
    {
        return MCSERV_RESULT_DENIED;
    }

    return (int)total;
}

static void *handle_rpc(int function, void *buffer, MAYBE_UNUSED int size)
{
    u32 *request = buffer;
    u32 *response = (u32 *)response_buffer;
    int result = MCSERV_RESULT_DENIED;

    memset(response_buffer, 0, sizeof(response_buffer));

    switch (function)
    {
    case MCSERV_COMMAND_INITIALIZE:
    case MCSERV_COMMAND_LEGACY_INITIALIZE:
    case MCSERV_COMMAND_INITIALIZE_7A:
        result = 0;
        break;
    case MCSERV_COMMAND_VERSION:
        response[0] = 0;
        response[1] = 0x0101;
        response[2] = 0x0101;
        return response_buffer;
    case MCSERV_COMMAND_GET_INFO:
        result = handle_get_info(request);
        break;
    case MCSERV_COMMAND_GET_DIRECTORY:
        result = handle_get_directory(request);
        break;
    case MCSERV_COMMAND_OPEN:
        result = iop_mc_open((int)request[0], (int)request[1],
                             (const char *)&request[5], (int)request[2]);
        break;
    case MCSERV_COMMAND_CLOSE:
        result = iop_mc_close((int)request[0]);
        break;
    case MCSERV_COMMAND_READ:
        result = handle_read(request);
        break;
    case MCSERV_COMMAND_SEEK:
        result = iop_mc_seek((int)request[0], (int)request[1],
                             (int)request[2]);
        break;
    default:
        iop_kernel_printf("TealBios MCSERV unsupported command=%02x\n",
                          function);
        break;
    }

    response[0] = (u32)result;
    return response_buffer;
}

static void rpc_thread(MAYBE_UNUSED void *argument)
{
    iop_sif_init_rpc(0);
    iop_sif_set_rpc_queue(&rpc_queue, iop_get_thread_id());
    iop_sif_register_rpc(&rpc_server, MCSERV_SERVICE_ID, handle_rpc,
                         rpc_buffer, 0, 0, &rpc_queue);
    iop_kernel_printf("TealBios MCSERV RPC service ready\n");
    iop_sif_rpc_loop(&rpc_queue);
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    struct iop_thread_parameters parameters;
    int thread_id;

    parameters.attributes = MCSERV_THREAD_ATTRIBUTES;
    parameters.option = 0;
    parameters.entry = rpc_thread;
    parameters.stack_size = MCSERV_THREAD_STACK_SIZE;
    parameters.priority = MCSERV_THREAD_PRIORITY;
    thread_id = iop_create_thread(&parameters);

    if (thread_id < 0 || iop_start_thread(thread_id, 0) < 0)
    {
        iop_kernel_printf("TealBios MCSERV thread creation failed\n");
        return IOP_MODULE_NON_RESIDENT;
    }

    return IOP_MODULE_RESIDENT;
}
