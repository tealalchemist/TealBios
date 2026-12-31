// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// CDVDFSV provides the CD/DVD RPC services the EE calls: INIT, SCMD, NCMD,
// file search and disc readiness. It forwards requests to CDVDMAN and
// copies sector reads into EE memory over SIF DMA.

#include <common/bit.h>
#include <common/compiler.h>
#include <common/log.h>
#include <ipc/cdvd.h>
#include <iop/cdvdman/cdvdman.h>
#include <iop/hw/addresses.h>
#include <iop/intrman/intrman.h>
#include <iop/irx/module.h>
#include <iop/sifcmd/sifcmd.h>
#include <iop/sifman/sifman.h>
#include <iop/sysmem/sysmem.h>
#include <iop/threadman/thbase.h>
#include <iop/shared/sif_transfer.h>

enum
{
    CDVD_SECTOR_BYTES = 2048,
    CDVD_READ_BATCH = 8,
    EE_DMA_ALIGNMENT = 16,
    EE_RAM_BYTES = 32 * 1024 * 1024,
    CDVDFSV_THREAD_ATTRIBUTES = 0x02000000,
    CDVDFSV_THREAD_PRIORITY = 40,
    CDVDFSV_THREAD_STACK_SIZE = 2048,
};

static struct iop_sif_rpc_queue rpc_queue;
static struct iop_sif_rpc_server init_server;
static struct iop_sif_rpc_server scmd_server;
static struct iop_sif_rpc_server ncmd_server;
static struct iop_sif_rpc_server search_file_server;
static struct iop_sif_rpc_server disk_ready_server;
static u8 init_buffer[64] __attribute__((aligned(16)));
static u8 scmd_buffer[64] __attribute__((aligned(16)));
static u8 ncmd_buffer[64] __attribute__((aligned(16)));
static u8 disk_ready_buffer[64] __attribute__((aligned(16)));

struct cdvd_search_file_request
{
    struct iop_cdvd_file file;
    char path[256];
    u32 destination;
};

STATIC_ASSERT(sizeof(struct cdvd_search_file_request) == 292, "CDVD file search request ABI");
static u8 search_file_buffer[ALIGN_UP(sizeof(struct cdvd_search_file_request),
                                     EE_DMA_ALIGNMENT)] ALIGN(16);
static u32 search_file_result[16] ALIGN(16);

struct cdvd_read_request
{
    u32 sector;
    u32 count;
    u32 destination;
    struct iop_cdvd_read_mode mode;
    u32 edges_destination;
    u32 progress_destination;
};

struct cdvd_read_edges
{
    u32 prefix_size;
    u32 suffix_size;
    u32 prefix_destination;
    u32 suffix_destination;
    u8 prefix[EE_DMA_ALIGNMENT];
    u8 suffix[EE_DMA_ALIGNMENT];
};

STATIC_ASSERT(sizeof(struct cdvd_read_request) == 24, "CDVD read request ABI");
STATIC_ASSERT(sizeof(struct cdvd_read_edges) == 48, "CDVD read edges ABI");

static u8 read_buffer[CDVD_READ_BATCH * CDVD_SECTOR_BYTES] ALIGN(16);
static struct cdvd_read_edges read_edges ALIGN(16);
static u32 read_progress[4] ALIGN(16);

enum
{
    CDVDFSV_DEBUG_MODE_RETAIL = 0,
};

struct iop_module_identity _irx_id =
{
    .name = "TealBios CDVDFSV",
    .version = IOP_MODULE_MAKE_VERSION(1, 4),
};

static bool ee_ram_range(u32 address, u32 size)
{
    u32 physical = iop_physical(address);
    return physical < EE_RAM_BYTES && size <= EE_RAM_BYTES - physical;
}

static u32 read_to_ee(const struct cdvd_read_request *request)
{
    const bool count_valid = request->count != 0 && request->count <= EE_RAM_BYTES / CDVD_SECTOR_BYTES;
    const bool sectors_valid = request->sector <= 0xffffffffu - (request->count - 1);

    if (request->mode.sector_format != 0 || !count_valid || !sectors_valid)
    {
        return 0;
    }

    u32 total = request->count * CDVD_SECTOR_BYTES;
    const bool destination_valid = ee_ram_range(request->destination, total);
    const bool edges_valid = request->edges_destination == 0
                             || ee_ram_range(request->edges_destination, sizeof(read_edges));
    const bool progress_valid = request->progress_destination == 0
                                || ee_ram_range(request->progress_destination, sizeof(u32));

    if (!destination_valid || !edges_valid || !progress_valid)
    {
        return 0;
    }

    u32 prefix = (0u - request->destination) & (EE_DMA_ALIGNMENT - 1);
    u32 suffix = (total - prefix) & (EE_DMA_ALIGNMENT - 1);

    if ((prefix || suffix) && request->edges_destination == 0)
    {
        return 0;
    }

    read_edges.prefix_size = 0;
    read_edges.suffix_size = 0;
    read_edges.prefix_destination = request->destination;
    read_edges.suffix_destination = request->destination + total - suffix;
    read_progress[0] = 0;

    u32 position = 0;

    while (position < total)
    {
        u32 first_sector = position / CDVD_SECTOR_BYTES;
        u32 count = request->count - first_sector;

        if (count > CDVD_READ_BATCH)
        {
            count = CDVD_READ_BATCH;
        }

        if (!iop_cdvd_read(request->sector + first_sector, count, read_buffer, &request->mode))
        {
            break;
        }

        iop_cdvd_sync(0);

        if (iop_cdvd_get_error() != 0)
        {
            break;
        }

        if (position == 0)
        {
            for (u32 index = 0; index < prefix; ++index)
            {
                read_edges.prefix[index] = read_buffer[index];
            }

            read_edges.prefix_size = prefix;
            position += prefix;
        }

        u32 offset = position - first_sector * CDVD_SECTOR_BYTES;
        u32 end = (first_sector + count) * CDVD_SECTOR_BYTES;
        u32 size = (end - position) & ~(EE_DMA_ALIGNMENT - 1u);

        if (end == total)
        {
            for (u32 index = 0; index < suffix; ++index)
            {
                read_edges.suffix[index] = read_buffer[offset + size + index];
            }
        }

        // Unaligned destinations can leave a partial sector for the next
        // batch. Shift this batch's aligned DMA payload down in the buffer.
        if ((offset & (EE_DMA_ALIGNMENT - 1)) != 0)
        {
            for (u32 index = 0; index < size; ++index)
            {
                read_buffer[index] = read_buffer[offset + index];
            }

            offset = 0;
        }

        if (!sif_transfer_to_ee(read_buffer + offset, request->destination + position, size))
        {
            break;
        }

        position += size;

        if (end == total)
        {
            read_edges.suffix_size = suffix;
            position += suffix;
        }

        read_progress[0] = position;
        const bool progress_sent = request->progress_destination == 0
                                   || sif_transfer_to_ee(read_progress, request->progress_destination, sizeof(u32));

        if (!progress_sent)
        {
            break;
        }
    }

    const bool edges_sent = request->edges_destination == 0
                            || sif_transfer_to_ee(&read_edges, request->edges_destination, sizeof(read_edges));

    if (!edges_sent)
    {
        return 0;
    }

    return position;
}

static void *handle_init(MAYBE_UNUSED int function, void *buffer, int size)
{
    int *words = buffer;
    int mode;

    if (size >= 4)
    {
        mode = words[0];
    }
    else
    {
        mode = 0;
    }

    // The sceCdInit reply: init result, CDVDFSV and CDVDMAN module versions,
    // and debug mode.
    words[0] = iop_cdvd_init(mode);
    words[1] = _irx_id.version;
    words[2] = IOP_CDVDMAN_MODULE_VERSION;
    words[3] = CDVDFSV_DEBUG_MODE_RETAIL;
    iop_kernel_printf("TealBios CDVDFSV initialized mode=%d result=%d\n",
                      mode, words[0]);
    return buffer;
}

static void *handle_scmd(int function, void *buffer, MAYBE_UNUSED int size)
{
    int *result = buffer;
    int input_value = *result;
    u32 value;

    *result = -1;

    switch (function)
    {
    case CDVD_SCMD_READ_CLOCK:
    {
        struct iop_cdvd_clock *clock = (struct iop_cdvd_clock *)(result + 1);
        *result = iop_cdvd_read_clock(clock);
        break;
    }
    case CDVD_SCMD_GET_DISK_TYPE:
        *result = iop_cdvd_get_disk_type();
        break;
    case CDVD_SCMD_GET_ERROR:
        *result = iop_cdvd_get_error();
        break;
    case CDVD_SCMD_TRAY_REQUEST:
        value = 0;
        *result = iop_cdvd_tray_request(input_value, &value);
        result[1] = (int)value;
        break;
    case CDVD_SCMD_STATUS:
        *result = iop_cdvd_status();
        break;
    case CDVD_SCMD_BREAK:
        *result = iop_cdvd_break();
        break;
    default:
        break;
    }

    return buffer;
}

static void *handle_ncmd(int function, void *buffer, int size)
{
    int *result = buffer;

    switch (function)
    {
    case CDVD_NCMD_READ:
        // Hasbro's LBA 16 read became LBA 0 when the result was written
        // before consuming the request. Both fields share the first word.
        if (size < (int)sizeof(struct cdvd_read_request))
        {
            *result = 0;
        }
        else
        {
            *result = (int)read_to_ee(buffer);
        }

        break;
    case CDVD_NCMD_DISK_READY:
        *result = iop_cdvd_disk_ready(1);
        break;
    default:
        *result = -1;
        iop_kernel_printf("TealBios CDVDFSV unsupported NCMD=%d\n", function);
        break;
    }

    return buffer;
}

static void *handle_disk_ready(MAYBE_UNUSED int function, void *buffer, int size)
{
    int *result = buffer;
    int mode;

    if (size >= 4)
    {
        mode = *result;
    }
    else
    {
        mode = 0;
    }

    *result = iop_cdvd_disk_ready(mode);
    return buffer;
}

static void *handle_search_file(int function, void *buffer, int size)
{
    struct cdvd_search_file_request *request = buffer;
    search_file_result[0] = 0;

    const bool request_valid = function == 0 && size >= (int)sizeof(*request);
    const bool destination_valid = request_valid && request->destination != 0
        && ee_ram_range(request->destination, sizeof(request->file));

    if (!destination_valid)
    {
        return search_file_result;
    }

    u32 length = 0;
    while (length < sizeof(request->path) && request->path[length] != '\0')
    {
        ++length;
    }
    if (length == sizeof(request->path))
    {
        return search_file_result;
    }

    // Red Faction (SLUS-20073) retries this bind before it can search for
    // IOPRP214.IMG. Stock CDVDFSV sends the file record by DMA and returns
    // a separate RPC status word.
    const int result = iop_cdvd_search_file(&request->file, request->path);
    if (sif_transfer_to_ee(&request->file, request->destination, sizeof(request->file)))
    {
        search_file_result[0] = result;
    }
    return search_file_result;
}

static void rpc_thread(MAYBE_UNUSED void *argument)
{
    int thread_id;

    thread_id = iop_get_thread_id();
    iop_sif_init_rpc(0);
    iop_sif_set_rpc_queue(&rpc_queue, thread_id);
    iop_sif_register_rpc(&init_server, CDVD_INIT_SERVICE_ID, handle_init,
                         init_buffer, 0, 0, &rpc_queue);
    iop_sif_register_rpc(&scmd_server, CDVD_SCMD_SERVICE_ID, handle_scmd,
                         scmd_buffer, 0, 0, &rpc_queue);
    iop_sif_register_rpc(&ncmd_server, CDVD_NCMD_SERVICE_ID, handle_ncmd,
                         ncmd_buffer, 0, 0, &rpc_queue);
    iop_sif_register_rpc(&search_file_server, CDVD_SEARCH_FILE_SERVICE_ID, handle_search_file,
                         search_file_buffer, 0, 0, &rpc_queue);
    iop_sif_register_rpc(&disk_ready_server, CDVD_DISK_READY_SERVICE_ID,
                         handle_disk_ready, disk_ready_buffer,
                         0, 0, &rpc_queue);
    log_info("RPC services ready");
    iop_sif_rpc_loop(&rpc_queue);
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    struct iop_thread_parameters parameters;
    int thread_id;

    parameters.attributes = CDVDFSV_THREAD_ATTRIBUTES;
    parameters.option = 0;
    parameters.entry = rpc_thread;
    parameters.stack_size = CDVDFSV_THREAD_STACK_SIZE;
    parameters.priority = CDVDFSV_THREAD_PRIORITY;

    thread_id = iop_create_thread(&parameters);

    if (thread_id < 0 || iop_start_thread(thread_id, 0) < 0)
    {
        iop_kernel_printf("TealBios CDVDFSV thread creation failed\n");
        return IOP_MODULE_NON_RESIDENT;
    }

    return IOP_MODULE_RESIDENT;
}
