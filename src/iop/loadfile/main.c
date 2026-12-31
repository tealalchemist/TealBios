// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// LOADFILE provides the RPC service the EE uses to load programs: it starts IRX
// modules through MODLOAD, and loads ELF executables, copying each segment into
// EE memory.

#include <common/compiler.h>
#include <common/types.h>
#include <ipc/loadfile.h>
#include <iop/intrman/intrman.h>
#include <iop/ioman/ioman.h>
#include <iop/modload/modload.h>
#include <iop/shared/elf.h>
#include <iop/irx/module.h>
#include <iop/sifcmd/sifcmd.h>
#include <iop/sifman/sifman.h>
#include <iop/sysclib/sysclib.h>
#include <iop/sysmem/sysmem.h>
#include <iop/threadman/thbase.h>
#include <iop/shared/sif_transfer.h>

enum
{
    LOADFILE_BUFFER_SIZE = 512,
    LOADFILE_RESPONSE_SIZE = 16,
    LOADFILE_READ_BUFFER_SIZE = 16384,
    LOADFILE_PROGRAM_HEADER_BATCH = 32,
    // Segments may not overwrite the EE kernel, which ends here.
    LOADFILE_EE_USER_MEMORY = 0x80000,
    LOADFILE_THREAD_ATTRIBUTES = 0x02000000,
    LOADFILE_THREAD_PRIORITY = 88,
    LOADFILE_THREAD_STACK_SIZE = 4096,
    LOADFILE_ERROR_IO = -5,
    LOADFILE_ERROR_INVALID = -22,
};

static struct iop_sif_rpc_queue rpc_queue;
static struct iop_sif_rpc_server rpc_server;
static u8 rpc_buffer[LOADFILE_BUFFER_SIZE] ALIGN(16);
static s32 response_buffer[4] ALIGN(16);
static u8 read_buffer[LOADFILE_READ_BUFFER_SIZE] ALIGN(16);
static struct elf_program_header program_headers[LOADFILE_PROGRAM_HEADER_BATCH];

struct iop_module_identity _irx_id =
{
    .name = "TealBios LOADFILE",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

static int read_exact(int descriptor, void *destination, u32 size)
{
    u8 *bytes = destination;
    u32 total = 0;

    while (total != size)
    {
        int result = iop_read(descriptor, bytes + total, (int)(size - total));

        if (result <= 0)
        {
            return 0;
        }

        total += (u32)result;
    }

    return 1;
}

static int validate_elf(const struct elf_header *header)
{
    if (!elf_identity_valid(header) || header->type != ELF_TYPE_EXECUTABLE)
    {
        return 0;
    }

    if (header->machine != ELF_MACHINE_MIPS || header->header_size != sizeof(*header))
    {
        return 0;
    }

    if (header->program_entry_size != sizeof(struct elf_program_header))
    {
        return 0;
    }

    const u32 table_size = (u32)header->program_count * sizeof(struct elf_program_header);

    if (header->program_offset > 0x7fffffffu - table_size)
    {
        return 0;
    }

    return 1;
}

static int load_segment(int descriptor,
                        const struct elf_program_header *segment)
{
    u32 destination = segment->virtual_address;
    u32 remaining = segment->file_size;

    if (destination < LOADFILE_EE_USER_MEMORY)
    {
        return LOADFILE_ERROR_INVALID;
    }

    if (iop_seek(descriptor, (int)segment->offset, IOP_SEEK_SET) < 0)
    {
        return LOADFILE_ERROR_IO;
    }

    while (remaining != 0)
    {
        u32 amount;

        if (remaining > sizeof(read_buffer))
        {
            amount = sizeof(read_buffer);
        }
        else
        {
            amount = remaining;
        }

        if (!read_exact(descriptor, read_buffer, amount))
        {
            iop_kernel_printf("TealBios LOADFILE: segment read failed at EE address %08x size=%u\n",
                              destination, amount);
            return LOADFILE_ERROR_IO;
        }

        if (!sif_transfer_to_ee(read_buffer, destination, amount))
        {
            iop_kernel_printf("TealBios LOADFILE: segment DMA failed at EE address %08x size=%u\n",
                              destination, amount);
            return LOADFILE_ERROR_IO;
        }

        destination += amount;
        remaining -= amount;
    }

    return 0;
}

static int load_elf(const char *path, u32 *entry, u32 *global_pointer)
{
    struct elf_header header;
    int descriptor;
    int result = LOADFILE_ERROR_IO;
    u32 first;

    *entry = 0;
    *global_pointer = 0;
    descriptor = iop_open(path, IOP_OPEN_READ_ONLY, 0);

    if (descriptor < 0)
    {
        return descriptor;
    }

    if (!read_exact(descriptor, &header, sizeof(header)) || !validate_elf(&header))
    {
        result = LOADFILE_ERROR_INVALID;
        goto finish;
    }

    iop_kernel_printf("TealBios LOADFILE: loading %s\n", path);

    // Raw Danger has 129 program headers. Read the table in batches so
    // the working buffer size does not limit the ELF's header count.
    for (first = 0; first < header.program_count;)
    {
        u32 count = header.program_count - first;
        u32 offset = header.program_offset
                   + first * sizeof(program_headers[0]);

        if (count > LOADFILE_PROGRAM_HEADER_BATCH)
        {
            count = LOADFILE_PROGRAM_HEADER_BATCH;
        }

        if (iop_seek(descriptor, (int)offset, IOP_SEEK_SET) < 0)
        {
            result = LOADFILE_ERROR_IO;
            goto finish;
        }

        if (!read_exact(descriptor, program_headers, count * sizeof(program_headers[0])))
        {
            result = LOADFILE_ERROR_IO;
            goto finish;
        }

        for (u32 index = 0; index < count; ++index)
        {
            const struct elf_program_header *segment = &program_headers[index];

            if (segment->type != ELF_PROGRAM_LOAD || segment->file_size == 0)
            {
                continue;
            }

            result = load_segment(descriptor, segment);

            if (result < 0)
            {
                goto finish;
            }
        }

        first += count;
    }

    *entry = header.entry;
    result = 0;

finish:
    iop_close(descriptor);
    if (result < 0)
    {
        iop_kernel_printf("TealBios LOADFILE: ELF load failed result=%d\n", result);
    }
    else
    {
        iop_kernel_printf("TealBios LOADFILE: ELF loaded entry=%08x\n", *entry);
    }
    return result;
}

static void *handle_rpc(int function, void *buffer, MAYBE_UNUSED int size)
{
    const u8 *request = buffer;

    memset(response_buffer, 0, sizeof(response_buffer));

    switch (function)
    {
    case LOADFILE_COMMAND_MODULE:
    {
        const s32 argument_size = *(const s32 *)&request[0];
        const char *path = (const char *)&request[8];
        const char *arguments = (const char *)&request[260];
        response_buffer[0] = iop_load_start_module(
            path, argument_size, arguments, &response_buffer[1]);
        break;
    }
    case LOADFILE_COMMAND_ELF:
    {
        u32 entry;
        u32 global_pointer;
        int result = load_elf((const char *)&request[8], &entry,
                              &global_pointer);

        if (result < 0)
        {
            response_buffer[3] = result;
        }
        else
        {
            response_buffer[0] = (s32)entry;
            response_buffer[1] = (s32)global_pointer;
        }

        break;
    }
    default:
        response_buffer[0] = LOADFILE_ERROR_INVALID;
        iop_kernel_printf("TealBios LOADFILE unsupported command=%d\n",
                          function);
        break;
    }

    return response_buffer;
}

static void rpc_thread(MAYBE_UNUSED void *argument)
{
    iop_sif_init_rpc(0);
    iop_sif_set_rpc_queue(&rpc_queue, iop_get_thread_id());
    iop_sif_register_rpc(&rpc_server, LOADFILE_SERVICE_ID, handle_rpc,
                         rpc_buffer, 0, 0, &rpc_queue);
    iop_kernel_printf("TealBios LOADFILE RPC service ready\n");
    iop_sif_rpc_loop(&rpc_queue);
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    struct iop_thread_parameters parameters;
    int thread_id;

    parameters.attributes = LOADFILE_THREAD_ATTRIBUTES;
    parameters.option = 0;
    parameters.entry = rpc_thread;
    parameters.stack_size = LOADFILE_THREAD_STACK_SIZE;
    parameters.priority = LOADFILE_THREAD_PRIORITY;
    thread_id = iop_create_thread(&parameters);

    if (thread_id < 0 || iop_start_thread(thread_id, 0) < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    return IOP_MODULE_RESIDENT;
}
