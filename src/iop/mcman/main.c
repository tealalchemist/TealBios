// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// MCMAN accesses memory cards through SIO2MAN: card detection, files and
// directories, and raw page and block access.

#include <common/compiler.h>
#include <common/types.h>
#include <ipc/memory_card.h>
#include <iop/loadcore/loadcore.h>
#include <iop/mcman/mcman.h>
#include <iop/ioman/ioman.h>
#include <iop/irx/module.h>
#include <iop/sio2man/sio2man.h>
#include <iop/sysclib/sysclib.h>
#include <iop/sysmem/sysmem.h>

enum
{
    MC_RESULT_SUCCESS = 0,
    MC_RESULT_NO_FORMAT = -2,
    MC_RESULT_DENIED = -5,
    MC_RESULT_FAIL_DETECT = -12,
    MC_TYPE_NONE = 0,
    MC_TYPE_PS2 = 2,
    MC_DMA_BLOCK_SIZE = 0x24,
    MC_DMA_BUFFER_SIZE = 0x90,
    MC_DMA_PACKET_LIMIT = 11,
    MC_PAGE_SIZE = 512,
    MC_CLUSTER_SIZE = 1024,
    MC_DESCRIPTOR_LIMIT = 4,
    MC_TRANSFER_ATTEMPTS = 5,
    MC_COMMAND_FLAGS = IOP_SIO2_COMMAND_BIT6 | IOP_SIO2_COMMAND_BITS_4_5,

    // Card protocol: address byte, then the command.
    MC_ADDRESS = 0x81,
    MC_COMMAND_PROBE = 0x11,
    MC_COMMAND_SET_READ_ADDRESS = 0x23,
    MC_COMMAND_GET_SPECIFICATION = 0x26,
    MC_COMMAND_SET_TERMINATOR = 0x27,
    MC_COMMAND_READ_DATA = 0x43,
    MC_COMMAND_CHECK_CHANGED = 0x52,
    MC_COMMAND_END_TRANSFER = 0x81,
    MC_TERMINATOR = 0x5a,
    // Reply byte 3 of a probe when no PS2 card answers.
    MC_PROBE_FAILED = 0x66,
    // A page is read in chunks, each followed by a checksum byte.
    MC_READ_CHUNK_SIZE = 128,
    MC_READ_CHUNKS = MC_PAGE_SIZE / MC_READ_CHUNK_SIZE,
};

static u8 input_buffer[MC_DMA_PACKET_LIMIT * MC_DMA_BUFFER_SIZE] ALIGN(16);
static u8 output_buffer[MC_DMA_PACKET_LIMIT * MC_DMA_BUFFER_SIZE] ALIGN(16);
static u8 page_buffer[MC_PAGE_SIZE] ALIGN(16);
static u8 cluster_buffer[1024] ALIGN(16);
static u8 indirect_fat_buffer[1024] ALIGN(16);
static u8 fat_buffer[1024] ALIGN(16);
static int fat_cache_valid;
static int fat_cache_port;
static int fat_cache_slot;
static u32 fat_cache_index;
static int card_type[2];
static int card_format[2];
static u16 card_page_size[2];
static u16 card_block_size[2];
static u32 card_size_pages[2];
static u8 card_flags[2];
static int ps1_card_enabled = 1;
static u32 directory_cursor[2];
static u32 subdirectory_cursor[2];

struct mc_file_descriptor
{
    int used;
    int port;
    int slot;
    u32 first_cluster;
    u32 size;
    u32 offset;
};

static struct mc_file_descriptor file_descriptors[MC_DESCRIPTOR_LIMIT];

struct mc_datetime
{
    u8 reserved;
    u8 second;
    u8 minute;
    u8 hour;
    u8 day;
    u8 month;
    u16 year;
};

struct mc_directory_result
{
    struct mc_datetime created;
    struct mc_datetime modified;
    u32 size;
    u16 attributes;
    u16 reserved1;
    u32 reserved2;
    u32 pda_application;
    char name[32];
};

STATIC_ASSERT(sizeof(struct mc_directory_result) == 64,
              "MCMAN directory result ABI changed");

struct iop_module_identity _irx_id =
{
    .name = "TealBios MCMAN",
    .version = 0x0101,
};

extern void *iop_mcman_exports();

static void configure_card_port(struct iop_sio2_transfer *transfer, int port)
{
    const int sio2_port = IOP_SIO2_PORT_MEMORY_CARD + port;

    transfer->port_control0[sio2_port] = iop_sio2_port_control0(0xff, 2, 4, 5);
    transfer->port_control1[sio2_port] = iop_sio2_port_control1(5, 0xffff);
}

static bool transfer_complete(const struct iop_sio2_transfer *transfer)
{
    return (transfer->status_6c & IOP_SIO2_STATUS_RESULT_MASK) == IOP_SIO2_STATUS_COMPLETE;
}

static u8 *packet_buffer(u8 *buffer, u32 packet)
{
    return buffer + packet * MC_DMA_BUFFER_SIZE;
}

// Clears the transfer and both packet buffers, and sets up the card's port.
static void begin_transfer(struct iop_sio2_transfer *transfer, int port)
{
    memset(transfer, 0, sizeof(*transfer));
    memset(input_buffer, 0, sizeof(input_buffer));
    memset(output_buffer, 0, sizeof(output_buffer));
    configure_card_port(transfer, port);
}

// Sets up packet number `packet`: size bytes each way, starting with the card
// address and command.
static void prepare_command(struct iop_sio2_transfer *transfer, int port,
                            u32 packet, u32 size, u32 flags, u8 command)
{
    u8 *input = packet_buffer(input_buffer, packet);
    transfer->commands[packet] = iop_sio2_command(IOP_SIO2_PORT_MEMORY_CARD + port, size, size, flags);
    input[0] = MC_ADDRESS;
    input[1] = command;
}

static void prepare_packet(struct iop_sio2_transfer *transfer, int port,
                           u32 packet, u32 size, u8 command)
{
    prepare_command(transfer, port, packet, size, MC_COMMAND_FLAGS, command);
}

// Sends the first packet_count packets and returns whether SIO2 completed them.
static bool run_transfer(struct iop_sio2_transfer *transfer, u32 packet_count)
{
    transfer->input_dma.address = input_buffer;
    transfer->input_dma.size = MC_DMA_BLOCK_SIZE;
    transfer->input_dma.count = (int)packet_count;
    transfer->output_dma.address = output_buffer;
    transfer->output_dma.size = MC_DMA_BLOCK_SIZE;
    transfer->output_dma.count = (int)packet_count;
    iop_sio2_memory_card_transfer_initialize();
    iop_sio2_transfer(transfer);
    return transfer_complete(transfer);
}

int mc_unsupported()
{
    return MC_RESULT_DENIED;
}

static int probe_ps2_card(int port, int slot)
{
    struct iop_sio2_transfer transfer;
    int attempt;

    if ((u32)port >= 2 || slot != 0)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    for (attempt = 0; attempt < MC_TRANSFER_ATTEMPTS; ++attempt)
    {
        begin_transfer(&transfer, port);
        prepare_packet(&transfer, port, 0, 4, MC_COMMAND_PROBE);

        if (run_transfer(&transfer, 1) && output_buffer[3] != MC_PROBE_FAILED)
        {
            return MC_RESULT_SUCCESS;
        }
    }

    return MC_RESULT_FAIL_DETECT;
}

static int check_ps2_card_changed(int port, int slot)
{
    struct iop_sio2_transfer transfer;
    int attempt;

    if ((u32)port >= 2 || slot != 0)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    for (attempt = 0; attempt < MC_TRANSFER_ATTEMPTS; ++attempt)
    {
        begin_transfer(&transfer, port);
        prepare_command(&transfer, port, 0, 3, IOP_SIO2_COMMAND_BIT6, MC_COMMAND_CHECK_CHANGED);

        if (run_transfer(&transfer, 1) && output_buffer[2] == IOP_SIO2_ACKNOWLEDGE)
        {
            if (output_buffer[1] == 0)
            {
                return 0;
            }

            return 1;
        }
    }

    return MC_RESULT_FAIL_DETECT;
}

static u8 checksum(const u8 *data, u32 size)
{
    u8 result = 0;

    while (size-- != 0)
    {
        result ^= *data++;
    }

    return result;
}

static int set_card_terminator(int port, int slot)
{
    struct iop_sio2_transfer transfer;
    int attempt;

    if ((u32)port >= 2 || slot != 0)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    for (attempt = 0; attempt < MC_TRANSFER_ATTEMPTS; ++attempt)
    {
        begin_transfer(&transfer, port);
        prepare_packet(&transfer, port, 0, 5, MC_COMMAND_SET_TERMINATOR);
        input_buffer[2] = MC_TERMINATOR;

        if (run_transfer(&transfer, 1) && output_buffer[4] == IOP_SIO2_ACKNOWLEDGE)
        {
            return MC_RESULT_SUCCESS;
        }
    }

    return MC_RESULT_FAIL_DETECT;
}

static int query_card_specification(int port, int slot)
{
    struct iop_sio2_transfer transfer;
    int attempt;

    if ((u32)port >= 2 || slot != 0)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    for (attempt = 0; attempt < MC_TRANSFER_ATTEMPTS; ++attempt)
    {
        begin_transfer(&transfer, port);
        prepare_packet(&transfer, port, 0, 13, MC_COMMAND_GET_SPECIFICATION);

        if (run_transfer(&transfer, 1) && output_buffer[12] == IOP_SIO2_ACKNOWLEDGE)
        {
            if (checksum(&output_buffer[3], 8) == output_buffer[11])
            {
                card_flags[port] = output_buffer[2];
                card_page_size[port] = (u16)output_buffer[3]
                                     | ((u16)output_buffer[4] << 8);
                card_block_size[port] = (u16)output_buffer[5]
                                      | ((u16)output_buffer[6] << 8);
                card_size_pages[port] = (u32)output_buffer[7]
                                      | ((u32)output_buffer[8] << 8)
                                      | ((u32)output_buffer[9] << 16)
                                      | ((u32)output_buffer[10] << 24);
                return MC_RESULT_SUCCESS;
            }
        }
    }

    iop_kernel_printf(
        "TealBios MCMAN card spec failed: stat=%08x data="
        "%02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x\n",
        transfer.status_6c,
        output_buffer[0], output_buffer[1], output_buffer[2],
        output_buffer[3], output_buffer[4], output_buffer[5],
        output_buffer[6], output_buffer[7], output_buffer[8],
        output_buffer[9], output_buffer[10], output_buffer[11],
        output_buffer[12]);
    return MC_RESULT_FAIL_DETECT;
}

static int read_page(int port, int slot, u32 page, u8 *destination)
{
    struct iop_sio2_transfer transfer;
    u32 packet;
    u32 chunk;
    u32 spare_size;
    u32 failure = 0;
    int attempt;

    if ((u32)port >= 2 || slot != 0 || destination == 0 || card_page_size[port] != MC_PAGE_SIZE)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    spare_size = (card_page_size[port] + 31) >> 5;

    for (attempt = 0; attempt < MC_TRANSFER_ATTEMPTS; ++attempt)
    {
        begin_transfer(&transfer, port);
        packet = 0;
        prepare_packet(&transfer, port, packet, 9, MC_COMMAND_SET_READ_ADDRESS);
        u8 *input = packet_buffer(input_buffer, packet++);
        input[2] = (u8)page;
        input[3] = (u8)(page >> 8);
        input[4] = (u8)(page >> 16);
        input[5] = (u8)(page >> 24);
        input[6] = checksum(&input[2], 4);

        for (chunk = 0; chunk < MC_READ_CHUNKS; ++chunk)
        {
            prepare_packet(&transfer, port, packet, 6 + MC_READ_CHUNK_SIZE, MC_COMMAND_READ_DATA);
            packet_buffer(input_buffer, packet)[2] = MC_READ_CHUNK_SIZE;
            ++packet;
        }

        prepare_packet(&transfer, port, packet, 6 + spare_size, MC_COMMAND_READ_DATA);
        packet_buffer(input_buffer, packet)[2] = (u8)spare_size;
        ++packet;
        prepare_packet(&transfer, port, packet, 4, MC_COMMAND_END_TRANSFER);
        ++packet;

        if (!run_transfer(&transfer, packet) || packet_buffer(output_buffer, 0)[8] != IOP_SIO2_ACKNOWLEDGE)
        {
            failure = 1;
            continue;
        }

        if (packet_buffer(output_buffer, packet - 1)[3] != IOP_SIO2_ACKNOWLEDGE)
        {
            failure = 1;
            continue;
        }

        for (chunk = 0; chunk < MC_READ_CHUNKS; ++chunk)
        {
            const u8 *output = packet_buffer(output_buffer, chunk + 1);

            if (checksum(&output[4], MC_READ_CHUNK_SIZE) != output[4 + MC_READ_CHUNK_SIZE])
            {
                break;
            }
        }

        if (chunk != MC_READ_CHUNKS)
        {
            failure = 2 + chunk;
            continue;
        }

        for (chunk = 0; chunk < MC_READ_CHUNKS; ++chunk)
        {
            const u8 *output = packet_buffer(output_buffer, chunk + 1);
            memcpy(&destination[chunk * MC_READ_CHUNK_SIZE], &output[4], MC_READ_CHUNK_SIZE);
        }

        return MC_RESULT_SUCCESS;
    }

    iop_kernel_printf(
        "TealBios MCMAN page read failed: page=%u reason=%u stat=%08x "
        "start=%02x end=%02x\n",
        page, failure, transfer.status_6c,
        packet_buffer(output_buffer, 0)[8],
        packet_buffer(output_buffer, packet - 1)[3]);
    return MC_RESULT_FAIL_DETECT;
}

static int has_superblock_magic(const u8 *page)
{
    static const char magic[] = "Sony PS2 Memory Card Format ";
    return memcmp(page, magic, sizeof(magic) - 1) == 0;
}

static u16 read_u16(const u8 *data)
{
    return (u16)data[0] | ((u16)data[1] << 8);
}

static u32 read_u32(const u8 *data)
{
    return (u32)data[0] | ((u32)data[1] << 8)
         | ((u32)data[2] << 16) | ((u32)data[3] << 24);
}

static int names_equal(const u8 *entry_name, const char *name, u32 length)
{
    if (length > 32 || memcmp(entry_name, name, length) != 0)
    {
        return 0;
    }

    return length == 32 || entry_name[length] == 0;
}

static int read_cluster(int port, int slot, u32 cluster, u8 *destination)
{
    const u32 pages_per_cluster = read_u16(&page_buffer[0x2a]);
    u32 page;

    if (pages_per_cluster == 0 || pages_per_cluster * card_page_size[port] > 1024)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    for (page = 0; page < pages_per_cluster; ++page)
    {
        int result = read_page(port, slot,
                               cluster * pages_per_cluster + page,
                               destination + page * card_page_size[port]);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }
    }

    return MC_RESULT_SUCCESS;
}

static int next_allocated_cluster(int port, int slot, u32 cluster,
                                  u32 *next)
{
    const u32 entries_per_cluster = 1024 / 4;
    const u32 fat_cluster_index = cluster / entries_per_cluster;
    const u32 indirect_index = fat_cluster_index / entries_per_cluster;
    const u32 indirect_entry = fat_cluster_index % entries_per_cluster;
    u32 indirect_cluster;
    u32 fat_cluster;
    int result;

    if (indirect_index >= 32)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    if (!fat_cache_valid || fat_cache_port != port || fat_cache_slot != slot || fat_cache_index != fat_cluster_index)
    {
        indirect_cluster = read_u32(&page_buffer[0x50 + indirect_index * 4]);
        result = read_cluster(port, slot, indirect_cluster,
                              indirect_fat_buffer);

        if (result != MC_RESULT_SUCCESS)
        {
            iop_kernel_printf(
                "TealBios MCMAN indirect FAT read failed: "
                "cluster=%u result=%d\n",
                indirect_cluster, result);
            return result;
        }

        fat_cluster = read_u32(&indirect_fat_buffer[indirect_entry * 4]);
        result = read_cluster(port, slot, fat_cluster, fat_buffer);

        if (result != MC_RESULT_SUCCESS)
        {
            iop_kernel_printf(
                "TealBios MCMAN FAT read failed: cluster=%u result=%d\n",
                fat_cluster, result);
            return result;
        }

        fat_cache_valid = 1;
        fat_cache_port = port;
        fat_cache_slot = slot;
        fat_cache_index = fat_cluster_index;
    }

    *next = read_u32(&fat_buffer[(cluster % entries_per_cluster) * 4])
          & 0x7fffffff;
    return MC_RESULT_SUCCESS;
}

static int read_directory_entry(int port, int slot, u32 first_cluster,
                                u32 entry_index, u8 *entry)
{
    const u32 alloc_offset = read_u32(&page_buffer[0x34]);
    u32 relative_cluster = first_cluster;
    u32 cluster_index;
    int result;

    for (cluster_index = 0; cluster_index < entry_index / 2; ++cluster_index)
    {
        result = next_allocated_cluster(port, slot, relative_cluster,
                                        &relative_cluster);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }
    }

    result = read_cluster(port, slot, alloc_offset + relative_cluster,
                          cluster_buffer);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    memcpy(entry, &cluster_buffer[(entry_index & 1) * 512], 512);
    return MC_RESULT_SUCCESS;
}

static int find_directory_entry(int port, int slot, u32 first_cluster,
                                u32 entry_count, const char *name,
                                u32 name_length, u8 *entry)
{
    u32 entry_index;
    int result;

    for (entry_index = 2; entry_index < entry_count; ++entry_index)
    {
        result = read_directory_entry(port, slot, first_cluster,
                                      entry_index, entry);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if ((read_u16(entry) & MC_ATTRIBUTE_EXISTS) != 0 && names_equal(&entry[64], name, name_length))
        {
            return MC_RESULT_SUCCESS;
        }
    }

    return MC_RESULT_DENIED;
}

// The exact match with stock MCMAN at the end of this
// function is the compiled callee-saved register restore and return.
static int resolve_path(int port, int slot, const char *path, u8 *entry)
{
    u32 directory_cluster = read_u32(&page_buffer[0x3c]);
    u32 directory_entries;
    const char *component;
    int result;

    if (path == 0 || path[0] != '/')
    {
        return MC_RESULT_DENIED;
    }

    result = read_directory_entry(port, slot, directory_cluster, 0, entry);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    directory_entries = read_u32(&entry[4]);
    component = path + 1;

    while (*component != 0)
    {
        const char *end = component;
        u32 length;

        while (*end != 0 && *end != '/')
        {
            ++end;
        }

        length = (u32)(end - component);

        if (length == 0)
        {
            return MC_RESULT_DENIED;
        }

        result = find_directory_entry(port, slot, directory_cluster,
                                      directory_entries, component, length,
                                      entry);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if (*end == 0)
        {
            return MC_RESULT_SUCCESS;
        }

        if ((read_u16(entry) & MC_ATTRIBUTE_DIRECTORY) == 0)
        {
            return MC_RESULT_DENIED;
        }

        directory_cluster = read_u32(&entry[16]);
        directory_entries = read_u32(&entry[4]);
        component = end + 1;
    }

    return MC_RESULT_DENIED;
}

static void translate_directory_entry(struct mc_directory_result *result,
                                      const u8 *entry)
{
    u32 index;
    memset(result, 0, sizeof(*result));
    memcpy(&result->created, &entry[8], sizeof(result->created));
    memcpy(&result->modified, &entry[24], sizeof(result->modified));
    result->attributes = read_u16(&entry[0]);
    result->reserved1 = read_u16(&entry[2]);

    if ((result->attributes & MC_ATTRIBUTE_DIRECTORY) == 0)
    {
        result->size = read_u32(&entry[4]);
    }

    for (index = 0; index < sizeof(result->name); ++index)
    {
        result->name[index] = (char)entry[64 + index];
    }
}

static int get_directory_entries(int port, int slot, int maximum,
                                 struct mc_directory_result *results,
                                 u32 *cursor, u32 relative_cluster, u32 entry_count)
{
    const u32 alloc_offset = read_u32(&page_buffer[0x34]);
    u32 entry_index;
    int written = 0;
    int result;

    result = read_cluster(port, slot, alloc_offset + relative_cluster,
                          cluster_buffer);

    if (result != MC_RESULT_SUCCESS)
    {
        iop_kernel_printf(
            "TealBios MCMAN directory read failed: physical=%u result=%d\n",
            alloc_offset + relative_cluster, result);
        return result;
    }

    if (entry_count == 0)
    {
        entry_count = read_u32(&cluster_buffer[4]);
    }

    for (entry_index = 2; entry_index < entry_count && written < maximum; ++entry_index)
    {
        const u32 entry_in_cluster = entry_index & 1;
        const u8 *entry;

        if (entry_in_cluster == 0)
        {
            result = next_allocated_cluster(port, slot, relative_cluster,
                                            &relative_cluster);

            if (result != MC_RESULT_SUCCESS)
            {
                return result;
            }

            result = read_cluster(port, slot, alloc_offset + relative_cluster,
                                  cluster_buffer);

            if (result != MC_RESULT_SUCCESS)
            {
                iop_kernel_printf(
                    "TealBios MCMAN directory cluster read failed: "
                    "relative=%u physical=%u result=%d\n",
                    relative_cluster, alloc_offset + relative_cluster,
                    result);
                return result;
            }
        }

        entry = &cluster_buffer[entry_in_cluster * 512];

        if (entry_index < *cursor || (read_u16(entry) & MC_ATTRIBUTE_EXISTS) == 0)
        {
            continue;
        }

        translate_directory_entry(&results[written], entry);
        ++written;
        *cursor = entry_index + 1;
    }

    if (entry_index >= entry_count)
    {
        *cursor = entry_count;
    }

    return written;
}

int iop_mc_detect_card(int port, int slot)
{
    int result;

    if ((u32)port >= 2)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    if (card_type[port] == MC_TYPE_PS2 && card_format[port])
    {
        result = check_ps2_card_changed(port, slot);

        if (result == MC_RESULT_SUCCESS)
        {
            return MC_RESULT_SUCCESS;
        }
    }

    result = probe_ps2_card(port, slot);
    fat_cache_valid = 0;

    if (result == MC_RESULT_SUCCESS)
    {
        result = set_card_terminator(port, slot);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        result = query_card_specification(port, slot);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        card_type[port] = MC_TYPE_PS2;
        result = read_page(port, slot, 0, page_buffer);
        card_format[port] = result == MC_RESULT_SUCCESS
                         && has_superblock_magic(page_buffer);
    }
    else
    {
        card_type[port] = MC_TYPE_NONE;
        card_format[port] = 0;
    }

    return result;
}

int iop_mc_open(int port, int slot, const char *name, int flags)
{
    u8 entry[512];
    int descriptor;
    int result;

    if ((u32)port >= 2 || slot != 0 || name == 0 || flags != 1)
    {
        return MC_RESULT_DENIED;
    }

    result = iop_mc_detect_card(port, slot);

    if (result != MC_RESULT_SUCCESS || !card_format[port])
    {
        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        return MC_RESULT_NO_FORMAT;
    }

    result = resolve_path(port, slot, name, entry);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    if ((read_u16(entry) & MC_ATTRIBUTE_DIRECTORY) != 0)
    {
        return MC_RESULT_DENIED;
    }

    for (descriptor = 0; descriptor < MC_DESCRIPTOR_LIMIT; ++descriptor)
    {
        if (!file_descriptors[descriptor].used)
        {
            file_descriptors[descriptor].used = 1;
            file_descriptors[descriptor].port = port;
            file_descriptors[descriptor].slot = slot;
            file_descriptors[descriptor].first_cluster = read_u32(&entry[16]);
            file_descriptors[descriptor].size = read_u32(&entry[4]);
            file_descriptors[descriptor].offset = 0;
            return descriptor;
        }
    }

    return MC_RESULT_DENIED;
}

int iop_mc_close(int descriptor)
{
    if ((u32)descriptor >= MC_DESCRIPTOR_LIMIT || !file_descriptors[descriptor].used)
    {
        return MC_RESULT_DENIED;
    }

    file_descriptors[descriptor].used = 0;
    return MC_RESULT_SUCCESS;
}

int iop_mc_read(int descriptor, void *data, int size)
{
    struct mc_file_descriptor *file;
    u8 *destination = data;
    u32 remaining;
    u32 relative_cluster;
    u32 cluster_index;
    int result;

    if ((u32)descriptor >= MC_DESCRIPTOR_LIMIT || !file_descriptors[descriptor].used || data == 0 || size < 0)
    {
        return MC_RESULT_DENIED;
    }

    file = &file_descriptors[descriptor];

    if (file->offset >= file->size || size == 0)
    {
        return 0;
    }

    remaining = (u32)size;

    if (remaining > file->size - file->offset)
    {
        remaining = file->size - file->offset;
    }

    relative_cluster = file->first_cluster;

    for (cluster_index = 0; cluster_index < file->offset / MC_CLUSTER_SIZE; ++cluster_index)
    {
        result = next_allocated_cluster(file->port, file->slot,
                                        relative_cluster,
                                        &relative_cluster);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }
    }

    size = (int)remaining;

    while (remaining != 0)
    {
        const u32 cluster_offset = file->offset % MC_CLUSTER_SIZE;
        u32 amount = MC_CLUSTER_SIZE - cluster_offset;
        result = read_cluster(file->port, file->slot,
                              read_u32(&page_buffer[0x34]) + relative_cluster,
                              cluster_buffer);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if (amount > remaining)
        {
            amount = remaining;
        }

        memcpy(destination, &cluster_buffer[cluster_offset], amount);
        destination += amount;
        file->offset += amount;
        remaining -= amount;

        if (remaining != 0)
        {
            result = next_allocated_cluster(file->port, file->slot,
                                            relative_cluster,
                                            &relative_cluster);

            if (result != MC_RESULT_SUCCESS)
            {
                return result;
            }
        }
    }

    return size;
}

int iop_mc_write(MAYBE_UNUSED int descriptor, MAYBE_UNUSED void *data, MAYBE_UNUSED int size)
{
    return MC_RESULT_DENIED;
}

int iop_mc_seek(int descriptor, int offset, int origin)
{
    struct mc_file_descriptor *file;
    s32 position;

    if ((u32)descriptor >= MC_DESCRIPTOR_LIMIT || !file_descriptors[descriptor].used)
    {
        return MC_RESULT_DENIED;
    }

    file = &file_descriptors[descriptor];

    switch (origin)
    {
    case IOP_SEEK_SET:
        position = offset;
        break;
    case IOP_SEEK_CURRENT:
        position = (s32)file->offset + offset;
        break;
    case IOP_SEEK_END:
        position = (s32)file->size + offset;
        break;
    default:
        return MC_RESULT_DENIED;
    }

    if (position < 0 || (u32)position > file->size)
    {
        return MC_RESULT_DENIED;
    }

    file->offset = (u32)position;
    return position;
}

int iop_mc_format(MAYBE_UNUSED int port, MAYBE_UNUSED int slot)
{
    return MC_RESULT_DENIED;
}

int iop_mc_get_directory(int port, int slot, const char *name, int flags, int maximum,
             void *entries)
{
    u8 entry[512];
    int detect_result;
    int wildcard;
    int result;

    if (name == 0 || entries == 0 || (flags != 0 && flags != 1) || maximum < 0 || name[0] != '/')
    {
        return MC_RESULT_DENIED;
    }

    if ((u32)port >= 2 || slot != 0)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    wildcard = name[1] == '*' && name[2] == 0;

    if (flags == 0 && wildcard)
    {
        directory_cursor[port] = 2;
    }

    detect_result = iop_mc_detect_card(port, slot);

    if (detect_result != MC_RESULT_SUCCESS)
    {
        iop_kernel_printf(
            "TealBios MCMAN get directory detect failed: "
            "port=%d flags=%d cursor=%u result=%d\n",
            port, flags, directory_cursor[port], detect_result);
        return detect_result;
    }

    if (!card_format[port])
    {
        iop_kernel_printf(
            "TealBios MCMAN get directory found unformatted card: "
            "port=%d flags=%d cursor=%u\n",
            port, flags, directory_cursor[port]);
        return MC_RESULT_NO_FORMAT;
    }

    // A trailing /* enumerates the resolved directory using the same
    // continuation rules as the root search.
    u32 length = 0;

    while (length < 1024 && name[length] != 0)
    {
        ++length;
    }

    if (length > 3 && length < 1024 && name[length - 2] == '/' && name[length - 1] == '*')
    {
        char directory[512];

        if (length - 2 >= sizeof(directory))
        {
            return MC_RESULT_DENIED;
        }

        memcpy(directory, name, length - 2);
        directory[length - 2] = 0;
        result = resolve_path(port, slot, directory, entry);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if ((read_u16(entry) & MC_ATTRIBUTE_DIRECTORY) == 0)
        {
            return MC_RESULT_DENIED;
        }

        if (flags == 0)
        {
            subdirectory_cursor[port] = 2;
        }

        return get_directory_entries(port, slot, maximum, entries,
                                     &subdirectory_cursor[port], read_u32(&entry[16]),
                                     read_u32(&entry[4]));
    }

    if (!wildcard)
    {
        if (flags != 0 || maximum == 0)
        {
            result = MC_RESULT_DENIED;
        }
        else
        {
            result = resolve_path(port, slot, name, entry);

            if (result == MC_RESULT_SUCCESS)
            {
                translate_directory_entry(entries, entry);
                result = 1;
            }
        }
    }
    else
    {
        result = get_directory_entries(port, slot, maximum, entries,
                                       &directory_cursor[port], read_u32(&page_buffer[0x3c]), 0);
    }

    if (result < 0)
    {
        iop_kernel_printf(
            "TealBios MCMAN get directory failed: "
            "port=%d flags=%d cursor=%u result=%d\n",
            port, flags, directory_cursor[port], result);
    }

    return result;
}

int iop_mc_delete(MAYBE_UNUSED int port, MAYBE_UNUSED int slot, MAYBE_UNUSED const char *name, MAYBE_UNUSED int flags)
{
    return MC_RESULT_DENIED;
}

int iop_mc_flush(MAYBE_UNUSED int descriptor)
{
    return MC_RESULT_DENIED;
}

int iop_mc_change_directory(MAYBE_UNUSED int port, MAYBE_UNUSED int slot,
                            MAYBE_UNUSED const char *name, MAYBE_UNUSED char *current)
{
    return MC_RESULT_DENIED;
}

int iop_mc_set_file_info(MAYBE_UNUSED int port, MAYBE_UNUSED int slot, MAYBE_UNUSED const char *name,
                  MAYBE_UNUSED void *info, MAYBE_UNUSED int flags)
{
    return MC_RESULT_DENIED;
}

int iop_mc_erase_block(MAYBE_UNUSED int port, MAYBE_UNUSED int block, MAYBE_UNUSED void **pages, MAYBE_UNUSED void *ecc)
{
    return MC_RESULT_DENIED;
}

int iop_mc_read_page(int port, int slot, int page, void *data)
{
    return read_page(port, slot, (u32)page, data);
}

int iop_mc_write_page(MAYBE_UNUSED int port, MAYBE_UNUSED int slot, MAYBE_UNUSED int page,
                MAYBE_UNUSED void *data, MAYBE_UNUSED void *ecc)
{
    return MC_RESULT_DENIED;
}

void iop_mc_data_checksum(MAYBE_UNUSED void *data, MAYBE_UNUSED void *ecc)
{
}

int iop_mc_read_ps1_pda_card(MAYBE_UNUSED int port, MAYBE_UNUSED int slot,
                             MAYBE_UNUSED int page, MAYBE_UNUSED void *data)
{
    return MC_RESULT_DENIED;
}

int iop_mc_write_ps1_pda_card(MAYBE_UNUSED int port, MAYBE_UNUSED int slot,
                              MAYBE_UNUSED int page, MAYBE_UNUSED void *data)
{
    return MC_RESULT_DENIED;
}

int iop_mc_unformat(MAYBE_UNUSED int port, MAYBE_UNUSED int slot)
{
    return MC_RESULT_DENIED;
}

int iop_mc_return_only(MAYBE_UNUSED int descriptor)
{
    return MC_RESULT_SUCCESS;
}

int iop_mc_get_free_clusters(int port, int slot)
{
    if ((u32)port >= 2 || slot != 0 || card_type[port] != MC_TYPE_PS2)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    if (card_format[port])
    {
        return 0;
    }

    return MC_RESULT_NO_FORMAT;
}

int iop_mc_get_type(int port, MAYBE_UNUSED int slot)
{
    if ((u32)port < 2)
    {
        return card_type[port];
    }

    return MC_TYPE_NONE;
}

void iop_mc_set_ps1_card_flag(int enabled)
{
    ps1_card_enabled = enabled;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (iop_register_library_entries(iop_mcman_exports()) != 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    iop_kernel_printf("TealBios MCMAN exports registered\n");
    return IOP_MODULE_RESIDENT;
}
