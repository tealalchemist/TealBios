// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// MCMAN accesses memory cards through SIO2MAN: card detection, files and
// directories, and raw page and block access.
//
// Writes go through a small cache of erase blocks. A block is read whole,
// changed in memory, then erased and programmed again when it is evicted or
// flushed. Every operation that changes the card flushes before it returns,
// and flushes before writing a directory entry, so file data and the FAT
// reach the card before the entry that refers to them. Deletion goes the
// other way: the entry is hidden first, then its clusters are freed.

#include <common/compiler.h>
#include <common/types.h>
#include <ipc/memory_card.h>
#include <iop/loadcore/loadcore.h>
#include <iop/mcman/ecc.h>
#include <iop/mcman/mcman.h>
#include <iop/ioman/ioman.h>
#include <iop/irx/module.h>
#include <iop/sio2man/sio2man.h>
#include <iop/sysclib/sysclib.h>
#include <iop/sysmem/sysmem.h>

enum
{
    MC_TYPE_NONE = 0,
    MC_TYPE_PS2 = 2,
    MC_PORTS = 2,
    MC_DMA_BLOCK_SIZE = 0x24,
    MC_DMA_BUFFER_SIZE = 0x90,
    MC_DMA_PACKET_LIMIT = 11,
    MC_PAGE_SIZE = 512,
    MC_CLUSTER_SIZE = 1024,
    MC_DESCRIPTOR_LIMIT = 4,
    MC_TRANSFER_ATTEMPTS = 5,
    // Polls for the card to finish an erase.
    MC_ERASE_WAIT_ATTEMPTS = 100,
    MC_COMMAND_FLAGS = IOP_SIO2_COMMAND_BIT6 | IOP_SIO2_COMMAND_BITS_4_5,

    // Card protocol: address byte, then the command.
    MC_ADDRESS = 0x81,
    MC_COMMAND_PROBE = 0x11,
    MC_COMMAND_WAIT_READY = 0x12,
    MC_COMMAND_SET_ERASE_ADDRESS = 0x21,
    MC_COMMAND_SET_WRITE_ADDRESS = 0x22,
    MC_COMMAND_SET_READ_ADDRESS = 0x23,
    MC_COMMAND_GET_SPECIFICATION = 0x26,
    MC_COMMAND_SET_TERMINATOR = 0x27,
    MC_COMMAND_WRITE_DATA = 0x42,
    MC_COMMAND_READ_DATA = 0x43,
    MC_COMMAND_CHECK_CHANGED = 0x52,
    MC_COMMAND_END_TRANSFER = 0x81,
    MC_COMMAND_ERASE = 0x82,
    MC_TERMINATOR = 0x5a,
    // Reply byte 3 of a probe when no PS2 card answers.
    MC_PROBE_FAILED = 0x66,
    // A page moves in chunks, each followed by a checksum byte.
    MC_DATA_CHUNK_SIZE = 128,
    MC_DATA_CHUNKS = MC_PAGE_SIZE / MC_DATA_CHUNK_SIZE,
    // Card specification flag: pages carry ECC in their spare area.
    MC_CARD_FLAG_ECC = 0x01,

    // The only erase block size writes support.
    MC_BLOCK_PAGES = 16,
    MC_BLOCK_CACHE_SLOTS = 2,

    MC_SUPERBLOCK_MAGIC_SIZE = 28,
    MC_INDIRECT_FAT_LIMIT = 32,

    // FAT entries. Bit 31 marks an allocated cluster; the rest links to the
    // next one. Freeing clears bit 31 and keeps the link.
    MC_FAT_ENTRIES_PER_CLUSTER = MC_CLUSTER_SIZE / 4,
    MC_FAT_ALLOCATED = 0x80000000,
    MC_FAT_LINK_MASK = 0x7fffffff,
    MC_FAT_END = 0xffffffff,
    // The first cluster of an empty file.
    MC_NO_CLUSTER = 0xffffffff,

    // Directory entries. A directory holds two per cluster. The root's entry
    // count is the length of its "." entry; any other directory's count is the
    // length of its entry in the parent.
    MC_ENTRY_SIZE = 512,
    MC_ENTRIES_PER_CLUSTER = MC_CLUSTER_SIZE / MC_ENTRY_SIZE,
    MC_NAME_SIZE = 32,
    // The first entry after "." and "..".
    MC_FIRST_ENTRY = 2,
    MC_MODE_NEW_DIRECTORY = 0x8427,
    MC_MODE_NEW_FILE = 0x8497,
    // Mode bits set_file_info leaves alone.
    MC_MODE_KIND_MASK = MC_ATTRIBUTE_EXISTS | MC_ATTRIBUTE_DIRECTORY | MC_ATTRIBUTE_FILE,
};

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

// The start of the superblock in page 0. Unnamed fields are reserved here.
struct mc_superblock
{
    char magic[MC_SUPERBLOCK_MAGIC_SIZE];
    u8 reserved0[14];
    u16 cluster_pages;
    u8 reserved1[8];
    u32 allocation_offset;
    u32 allocation_end;
    u32 root_cluster;
    u8 reserved2[16];
    u32 indirect_fat[MC_INDIRECT_FAT_LIMIT];
};

STATIC_ASSERT(OFFSETOF(struct mc_superblock, cluster_pages) == 0x2a, "superblock layout changed");
STATIC_ASSERT(OFFSETOF(struct mc_superblock, allocation_offset) == 0x34, "superblock layout changed");
STATIC_ASSERT(OFFSETOF(struct mc_superblock, root_cluster) == 0x3c, "superblock layout changed");
STATIC_ASSERT(OFFSETOF(struct mc_superblock, indirect_fat) == 0x50, "superblock layout changed");

struct mc_directory_entry
{
    u16 mode;
    u16 reserved1;
    u32 length;
    struct mc_datetime created;
    u32 cluster;
    // In a "." entry, the directory's index in its parent.
    u32 parent_index;
    struct mc_datetime modified;
    u8 reserved2[32];
    char name[MC_NAME_SIZE];
    u8 reserved3[416];
};

STATIC_ASSERT(sizeof(struct mc_directory_entry) == MC_ENTRY_SIZE, "directory entry layout changed");
STATIC_ASSERT(OFFSETOF(struct mc_directory_entry, cluster) == 16, "directory entry layout changed");
STATIC_ASSERT(OFFSETOF(struct mc_directory_entry, modified) == 24, "directory entry layout changed");
STATIC_ASSERT(OFFSETOF(struct mc_directory_entry, name) == 64, "directory entry layout changed");

union mc_page
{
    u8 bytes[MC_PAGE_SIZE];
    struct mc_superblock superblock;
};

// A cluster as raw data, FAT entries or directory entries.
union mc_cluster
{
    u8 bytes[MC_CLUSTER_SIZE];
    u32 fat[MC_FAT_ENTRIES_PER_CLUSTER];
    struct mc_directory_entry entries[MC_ENTRIES_PER_CLUSTER];
};

static u8 input_buffer[MC_DMA_PACKET_LIMIT * MC_DMA_BUFFER_SIZE] ALIGN(16);
static u8 output_buffer[MC_DMA_PACKET_LIMIT * MC_DMA_BUFFER_SIZE] ALIGN(16);
static union mc_page page_buffer ALIGN(16);
static union mc_cluster cluster_buffer ALIGN(16);
static union mc_cluster directory_buffer ALIGN(16);
static u8 write_buffer[MC_CLUSTER_SIZE] ALIGN(16);
static union mc_cluster indirect_fat_buffer ALIGN(16);
static union mc_cluster fat_buffer ALIGN(16);
static int fat_cache_valid;
static int fat_cache_port;
static u32 fat_cache_index;
static u32 fat_cache_cluster;
static int card_type[MC_PORTS];
static int card_format[MC_PORTS];
static u16 card_page_size[MC_PORTS];
static u16 card_block_size[MC_PORTS];
static u32 card_size_pages[MC_PORTS];
static u8 card_flags[MC_PORTS];
static u16 card_cluster_pages[MC_PORTS];
static u32 card_allocation_offset[MC_PORTS];
static u32 card_allocation_end[MC_PORTS];
static u32 card_root_cluster[MC_PORTS];
static u32 card_indirect_fat[MC_PORTS][MC_INDIRECT_FAT_LIMIT];
static u32 card_free_hint[MC_PORTS];
static int ps1_card_enabled = 1;
static u32 directory_cursor[MC_PORTS];
static u32 subdirectory_cursor[MC_PORTS];

struct mc_block_cache
{
    int used;
    int dirty;
    int port;
    u32 block;
    u32 last_use;
    u8 pages[MC_BLOCK_PAGES * MC_PAGE_SIZE];
};

static struct mc_block_cache block_cache[MC_BLOCK_CACHE_SLOTS] ALIGN(16);
static u32 block_cache_clock;

struct mc_file_descriptor
{
    int used;
    int port;
    int slot;
    int writable;
    int changed;
    u32 first_cluster;
    u32 size;
    u32 offset;
    // Where the file's entry is: its directory's first cluster and index.
    u32 directory_cluster;
    u32 entry_index;
    // The last cluster reached, so sequential access need not walk the chain.
    u32 cursor_index;
    u32 cursor_cluster;
};

static struct mc_file_descriptor file_descriptors[MC_DESCRIPTOR_LIMIT];

// Where an entry is, and its directory's size.
struct mc_place
{
    u32 directory_cluster;
    u32 entry_index;
};

// A directory, and the entry whose length holds its entry count.
struct mc_directory
{
    u32 first_cluster;
    u32 entries;
    struct mc_place count_holder;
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

// Entries for the write paths, kept off the caller's stack.
static struct mc_directory_entry entry_scratch ALIGN(16);
static struct mc_directory_entry parent_scratch ALIGN(16);

struct iop_module_identity _irx_id =
{
    .name = "TealBios MCMAN",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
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

static bool valid_port(int port, int slot)
{
    return (u32)port < MC_PORTS && slot == 0;
}

static int probe_ps2_card(int port, int slot)
{
    struct iop_sio2_transfer transfer;
    u32 attempt;

    if (!valid_port(port, slot))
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
    u32 attempt;

    if (!valid_port(port, slot))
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
    u32 attempt;

    if (!valid_port(port, slot))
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
    u32 attempt;

    if (!valid_port(port, slot))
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

static u32 spare_size(int port)
{
    return (card_page_size[port] + 31u) >> 5;
}

// Writes a page address and its checksum after the command bytes.
static void put_page_address(u8 *input, u32 page)
{
    input[2] = (u8)page;
    input[3] = (u8)(page >> 8);
    input[4] = (u8)(page >> 16);
    input[5] = (u8)(page >> 24);
    input[6] = checksum(&input[2], 4);
}

static int read_card_page(int port, int slot, u32 page, u8 *destination)
{
    struct iop_sio2_transfer transfer;
    u32 packet;
    u32 chunk;
    u32 failure = 0;
    u32 attempt;

    if (!valid_port(port, slot) || destination == 0 || card_page_size[port] != MC_PAGE_SIZE)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    for (attempt = 0; attempt < MC_TRANSFER_ATTEMPTS; ++attempt)
    {
        begin_transfer(&transfer, port);
        packet = 0;
        prepare_packet(&transfer, port, packet, 9, MC_COMMAND_SET_READ_ADDRESS);
        put_page_address(packet_buffer(input_buffer, packet++), page);

        for (chunk = 0; chunk < MC_DATA_CHUNKS; ++chunk)
        {
            prepare_packet(&transfer, port, packet, 6 + MC_DATA_CHUNK_SIZE, MC_COMMAND_READ_DATA);
            packet_buffer(input_buffer, packet)[2] = MC_DATA_CHUNK_SIZE;
            ++packet;
        }

        prepare_packet(&transfer, port, packet, 6 + spare_size(port), MC_COMMAND_READ_DATA);
        packet_buffer(input_buffer, packet)[2] = (u8)spare_size(port);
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

        for (chunk = 0; chunk < MC_DATA_CHUNKS; ++chunk)
        {
            const u8 *output = packet_buffer(output_buffer, chunk + 1);

            if (checksum(&output[4], MC_DATA_CHUNK_SIZE) != output[4 + MC_DATA_CHUNK_SIZE])
            {
                break;
            }
        }

        if (chunk != MC_DATA_CHUNKS)
        {
            failure = 2 + chunk;
            continue;
        }

        for (chunk = 0; chunk < MC_DATA_CHUNKS; ++chunk)
        {
            const u8 *output = packet_buffer(output_buffer, chunk + 1);
            memcpy(&destination[chunk * MC_DATA_CHUNK_SIZE], &output[4], MC_DATA_CHUNK_SIZE);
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

// Programs one page and its spare area. The page must be erased.
static int write_card_page(int port, int slot, u32 page, const u8 *data, const u8 *spare)
{
    struct iop_sio2_transfer transfer;
    const bool with_spare = (card_flags[port] & MC_CARD_FLAG_ECC) != 0;
    const u32 spare_bytes = spare_size(port);
    u32 attempt;

    if (!valid_port(port, slot) || card_page_size[port] != MC_PAGE_SIZE)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    for (attempt = 0; attempt < MC_TRANSFER_ATTEMPTS; ++attempt)
    {
        u32 packet = 0;
        begin_transfer(&transfer, port);
        prepare_packet(&transfer, port, packet, 9, MC_COMMAND_SET_WRITE_ADDRESS);
        put_page_address(packet_buffer(input_buffer, packet++), page);

        for (u32 chunk = 0; chunk < MC_DATA_CHUNKS; ++chunk)
        {
            u8 *input = packet_buffer(input_buffer, packet);
            prepare_packet(&transfer, port, packet, 6 + MC_DATA_CHUNK_SIZE, MC_COMMAND_WRITE_DATA);
            input[2] = MC_DATA_CHUNK_SIZE;
            memcpy(&input[3], &data[chunk * MC_DATA_CHUNK_SIZE], MC_DATA_CHUNK_SIZE);
            input[3 + MC_DATA_CHUNK_SIZE] = checksum(&input[3], MC_DATA_CHUNK_SIZE);
            ++packet;
        }

        if (with_spare)
        {
            u8 *input = packet_buffer(input_buffer, packet);
            prepare_packet(&transfer, port, packet, 6 + spare_bytes, MC_COMMAND_WRITE_DATA);
            input[2] = (u8)spare_bytes;
            memcpy(&input[3], spare, spare_bytes);
            input[3 + spare_bytes] = checksum(&input[3], spare_bytes);
            ++packet;
        }

        if (!run_transfer(&transfer, packet) || packet_buffer(output_buffer, 0)[8] != IOP_SIO2_ACKNOWLEDGE)
        {
            continue;
        }

        u32 chunk = 0;

        while (chunk < MC_DATA_CHUNKS && packet_buffer(output_buffer, chunk + 1)[5 + MC_DATA_CHUNK_SIZE] == IOP_SIO2_ACKNOWLEDGE)
        {
            ++chunk;
        }

        if (chunk != MC_DATA_CHUNKS)
        {
            continue;
        }

        if (with_spare && packet_buffer(output_buffer, MC_DATA_CHUNKS + 1)[5 + spare_bytes] != IOP_SIO2_ACKNOWLEDGE)
        {
            continue;
        }

        begin_transfer(&transfer, port);
        prepare_packet(&transfer, port, 0, 4, MC_COMMAND_END_TRANSFER);

        if (run_transfer(&transfer, 1) && output_buffer[3] == IOP_SIO2_ACKNOWLEDGE)
        {
            return MC_RESULT_SUCCESS;
        }
    }

    iop_kernel_printf("TealBios MCMAN page write failed: page=%u stat=%08x\n", page, transfer.status_6c);
    return MC_RESULT_FAIL_DETECT;
}

// Erases the block that starts at page `first_page`, then waits for the card.
static int erase_card_block(int port, int slot, u32 first_page)
{
    struct iop_sio2_transfer transfer;
    u32 attempt;

    if (!valid_port(port, slot))
    {
        return MC_RESULT_FAIL_DETECT;
    }

    for (attempt = 0; attempt < MC_TRANSFER_ATTEMPTS; ++attempt)
    {
        begin_transfer(&transfer, port);
        prepare_packet(&transfer, port, 0, 9, MC_COMMAND_SET_ERASE_ADDRESS);
        put_page_address(packet_buffer(input_buffer, 0), first_page);
        prepare_packet(&transfer, port, 1, 4, MC_COMMAND_ERASE);

        const bool sent = run_transfer(&transfer, 2);
        const bool acknowledged = packet_buffer(output_buffer, 0)[8] == IOP_SIO2_ACKNOWLEDGE
            && packet_buffer(output_buffer, 1)[3] == IOP_SIO2_ACKNOWLEDGE;
        if (sent && acknowledged)
        {
            break;
        }
    }

    if (attempt == MC_TRANSFER_ATTEMPTS)
    {
        iop_kernel_printf("TealBios MCMAN erase failed: page=%u stat=%08x\n", first_page, transfer.status_6c);
        return MC_RESULT_FAIL_DETECT;
    }

    for (attempt = 0; attempt < MC_ERASE_WAIT_ATTEMPTS; ++attempt)
    {
        begin_transfer(&transfer, port);
        prepare_packet(&transfer, port, 0, 4, MC_COMMAND_WAIT_READY);

        if (run_transfer(&transfer, 1) && output_buffer[3] == IOP_SIO2_ACKNOWLEDGE)
        {
            return MC_RESULT_SUCCESS;
        }
    }

    iop_kernel_printf("TealBios MCMAN erase wait timed out: page=%u\n", first_page);
    return MC_RESULT_FAIL_DETECT;
}

static void drop_cached_blocks(int port)
{
    for (u32 index = 0; index < MC_BLOCK_CACHE_SLOTS; ++index)
    {
        if (block_cache[index].port == port)
        {
            block_cache[index].used = 0;
            block_cache[index].dirty = 0;
        }
    }

    if (fat_cache_port == port)
    {
        fat_cache_valid = 0;
    }
}

// Erases a cached block and programs its pages back with fresh ECC.
static int flush_cached_block(struct mc_block_cache *cache)
{
    u8 spare[MC_ECC_SPARE_SIZE];

    if (!cache->used || !cache->dirty)
    {
        return MC_RESULT_SUCCESS;
    }

    const u32 first_page = cache->block * MC_BLOCK_PAGES;
    int result = erase_card_block(cache->port, 0, first_page);

    for (u32 page = 0; page < MC_BLOCK_PAGES && result == MC_RESULT_SUCCESS; ++page)
    {
        const u8 *data = &cache->pages[page * MC_PAGE_SIZE];
        mc_ecc_page(data, spare);
        result = write_card_page(cache->port, 0, first_page + page, data, spare);
    }

    cache->dirty = 0;

    if (result != MC_RESULT_SUCCESS)
    {
        // The block's contents on the card are unknown now.
        cache->used = 0;
    }

    return result;
}

static int flush_cache()
{
    int result = MC_RESULT_SUCCESS;

    for (u32 index = 0; index < MC_BLOCK_CACHE_SLOTS; ++index)
    {
        const int flushed = flush_cached_block(&block_cache[index]);

        if (flushed != MC_RESULT_SUCCESS)
        {
            result = flushed;
        }
    }

    return result;
}

static struct mc_block_cache *find_cached_block(int port, u32 block)
{
    for (u32 index = 0; index < MC_BLOCK_CACHE_SLOTS; ++index)
    {
        struct mc_block_cache *cache = &block_cache[index];

        if (cache->used && cache->port == port && cache->block == block)
        {
            return cache;
        }
    }

    return nullptr;
}

// Returns the cache slot holding a block, reading it in if needed.
static int load_cached_block(int port, int slot, u32 block, struct mc_block_cache **loaded)
{
    struct mc_block_cache *cache = find_cached_block(port, block);

    if (cache == nullptr)
    {
        cache = &block_cache[0];

        for (u32 index = 1; index < MC_BLOCK_CACHE_SLOTS; ++index)
        {
            const bool older = block_cache[index].last_use < cache->last_use;

            if (!block_cache[index].used || (cache->used && older))
            {
                cache = &block_cache[index];
            }
        }

        int result = flush_cached_block(cache);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        cache->used = 0;

        for (u32 page = 0; page < MC_BLOCK_PAGES; ++page)
        {
            result = read_card_page(port, slot, block * MC_BLOCK_PAGES + page, &cache->pages[page * MC_PAGE_SIZE]);

            if (result != MC_RESULT_SUCCESS)
            {
                return result;
            }
        }

        cache->used = 1;
        cache->dirty = 0;
        cache->port = port;
        cache->block = block;
    }

    cache->last_use = ++block_cache_clock;
    *loaded = cache;
    return MC_RESULT_SUCCESS;
}

// Reads a page, preferring a cached copy that may not be on the card yet.
static int read_page(int port, int slot, u32 page, u8 *destination)
{
    const struct mc_block_cache *cache = find_cached_block(port, page / MC_BLOCK_PAGES);

    if (cache != nullptr && destination != 0)
    {
        memcpy(destination, &cache->pages[(page % MC_BLOCK_PAGES) * MC_PAGE_SIZE], MC_PAGE_SIZE);
        return MC_RESULT_SUCCESS;
    }

    return read_card_page(port, slot, page, destination);
}

static int has_superblock_magic(const struct mc_superblock *superblock)
{
    static const char magic[] = "Sony PS2 Memory Card Format ";
    STATIC_ASSERT(sizeof(magic) - 1 == MC_SUPERBLOCK_MAGIC_SIZE, "superblock magic size changed");
    return memcmp(superblock->magic, magic, MC_SUPERBLOCK_MAGIC_SIZE) == 0;
}

// Keeps the superblock fields the file system needs, for each port.
static int load_superblock(int port, const struct mc_superblock *superblock)
{
    const u32 cluster_pages = superblock->cluster_pages;

    if (!has_superblock_magic(superblock) || cluster_pages == 0 || cluster_pages * card_page_size[port] > MC_CLUSTER_SIZE)
    {
        return 0;
    }

    card_cluster_pages[port] = (u16)cluster_pages;
    card_allocation_offset[port] = superblock->allocation_offset;
    card_allocation_end[port] = superblock->allocation_end;
    card_root_cluster[port] = superblock->root_cluster;
    card_free_hint[port] = 0;

    for (u32 index = 0; index < MC_INDIRECT_FAT_LIMIT; ++index)
    {
        card_indirect_fat[port][index] = superblock->indirect_fat[index];
    }

    return 1;
}

// Whether writes can work on this card: 512-byte pages, 16-page blocks and
// 1 KB clusters, the layout of every standard card.
static bool writable_card(int port)
{
    const bool pages = card_page_size[port] == MC_PAGE_SIZE && card_block_size[port] == MC_BLOCK_PAGES;
    return pages && card_cluster_pages[port] * MC_PAGE_SIZE == MC_CLUSTER_SIZE;
}

static int names_equal(const char *entry_name, const char *name, u32 length)
{
    if (length > MC_NAME_SIZE || memcmp(entry_name, name, length) != 0)
    {
        return 0;
    }

    return length == MC_NAME_SIZE || entry_name[length] == 0;
}

static int read_cluster(int port, int slot, u32 cluster, u8 *destination)
{
    const u32 pages_per_cluster = card_cluster_pages[port];

    if (pages_per_cluster == 0 || pages_per_cluster * card_page_size[port] > MC_CLUSTER_SIZE)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    for (u32 page = 0; page < pages_per_cluster; ++page)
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

// Stores a whole cluster in the block cache; the card sees it on a flush.
static int write_cluster(int port, int slot, u32 cluster, const u8 *source)
{
    const u32 pages_per_cluster = card_cluster_pages[port];

    for (u32 page = 0; page < pages_per_cluster; ++page)
    {
        const u32 card_page = cluster * pages_per_cluster + page;
        struct mc_block_cache *cache;
        const int result = load_cached_block(port, slot, card_page / MC_BLOCK_PAGES, &cache);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        memcpy(&cache->pages[(card_page % MC_BLOCK_PAGES) * MC_PAGE_SIZE], &source[page * MC_PAGE_SIZE], MC_PAGE_SIZE);
        cache->dirty = 1;
    }

    return MC_RESULT_SUCCESS;
}

// Loads the FAT cluster holding the entry for relative cluster `cluster`
// into fat_buffer, and returns the entry's index there.
static int load_fat_cluster(int port, int slot, u32 cluster, u32 *entry)
{
    const u32 fat_cluster_index = cluster / MC_FAT_ENTRIES_PER_CLUSTER;
    const u32 indirect_index = fat_cluster_index / MC_FAT_ENTRIES_PER_CLUSTER;
    const u32 indirect_entry = fat_cluster_index % MC_FAT_ENTRIES_PER_CLUSTER;
    int result;

    if (indirect_index >= MC_INDIRECT_FAT_LIMIT)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    if (!fat_cache_valid || fat_cache_port != port || fat_cache_index != fat_cluster_index)
    {
        const u32 indirect_cluster = card_indirect_fat[port][indirect_index];
        result = read_cluster(port, slot, indirect_cluster, indirect_fat_buffer.bytes);

        if (result != MC_RESULT_SUCCESS)
        {
            iop_kernel_printf(
                "TealBios MCMAN indirect FAT read failed: "
                "cluster=%u result=%d\n",
                indirect_cluster, result);
            return result;
        }

        const u32 fat_cluster = indirect_fat_buffer.fat[indirect_entry];
        fat_cache_valid = 0;
        result = read_cluster(port, slot, fat_cluster, fat_buffer.bytes);

        if (result != MC_RESULT_SUCCESS)
        {
            iop_kernel_printf(
                "TealBios MCMAN FAT read failed: cluster=%u result=%d\n",
                fat_cluster, result);
            return result;
        }

        fat_cache_valid = 1;
        fat_cache_port = port;
        fat_cache_index = fat_cluster_index;
        fat_cache_cluster = fat_cluster;
    }

    *entry = cluster % MC_FAT_ENTRIES_PER_CLUSTER;
    return MC_RESULT_SUCCESS;
}

static int read_fat_entry(int port, int slot, u32 cluster, u32 *value)
{
    u32 entry;
    const int result = load_fat_cluster(port, slot, cluster, &entry);

    if (result == MC_RESULT_SUCCESS)
    {
        *value = fat_buffer.fat[entry];
    }

    return result;
}

static int write_fat_entry(int port, int slot, u32 cluster, u32 value)
{
    u32 entry;
    const int result = load_fat_cluster(port, slot, cluster, &entry);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    fat_buffer.fat[entry] = value;
    return write_cluster(port, slot, fat_cache_cluster, fat_buffer.bytes);
}

static int next_allocated_cluster(int port, int slot, u32 cluster,
                                  u32 *next)
{
    u32 value;
    const int result = read_fat_entry(port, slot, cluster, &value);

    if (result == MC_RESULT_SUCCESS)
    {
        *next = value & MC_FAT_LINK_MASK;
    }

    return result;
}

// Claims a free cluster as the end of a chain.
static int allocate_cluster(int port, int slot, u32 *cluster)
{
    const u32 end = card_allocation_end[port];
    u32 candidate = card_free_hint[port];

    for (u32 checked = 0; checked < end; ++checked)
    {
        if (candidate >= end)
        {
            candidate = 0;
        }

        u32 value;
        int result = read_fat_entry(port, slot, candidate, &value);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if ((value & MC_FAT_ALLOCATED) == 0)
        {
            result = write_fat_entry(port, slot, candidate, MC_FAT_END);

            if (result == MC_RESULT_SUCCESS)
            {
                *cluster = candidate;
                card_free_hint[port] = candidate + 1;
            }

            return result;
        }

        ++candidate;
    }

    return MC_RESULT_FULL;
}

// Frees a chain, keeping its links as stock MCMAN does.
static int free_chain(int port, int slot, u32 cluster)
{
    for (u32 count = 0; count < card_allocation_end[port]; ++count)
    {
        u32 value;
        int result = read_fat_entry(port, slot, cluster, &value);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if ((value & MC_FAT_ALLOCATED) == 0)
        {
            return MC_RESULT_SUCCESS;
        }

        result = write_fat_entry(port, slot, cluster, value & MC_FAT_LINK_MASK);

        if (result != MC_RESULT_SUCCESS || value == MC_FAT_END)
        {
            return result;
        }

        cluster = value & MC_FAT_LINK_MASK;
    }

    return MC_RESULT_SUCCESS;
}

static int count_free_clusters(int port, int slot)
{
    int count = 0;

    for (u32 cluster = 0; cluster < card_allocation_end[port]; ++cluster)
    {
        u32 value;
        const int result = read_fat_entry(port, slot, cluster, &value);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if ((value & MC_FAT_ALLOCATED) == 0)
        {
            ++count;
        }
    }

    return count;
}

// Follows a chain `steps` links from `cluster`.
static int walk_chain(int port, int slot, u32 cluster, u32 steps, u32 *result_cluster)
{
    for (u32 step = 0; step < steps; ++step)
    {
        const int result = next_allocated_cluster(port, slot, cluster, &cluster);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }
    }

    *result_cluster = cluster;
    return MC_RESULT_SUCCESS;
}

static int read_directory_entry(int port, int slot, u32 first_cluster,
                                u32 entry_index, struct mc_directory_entry *entry)
{
    u32 relative_cluster = 0;
    int result = walk_chain(port, slot, first_cluster, entry_index / MC_ENTRIES_PER_CLUSTER, &relative_cluster);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    result = read_cluster(port, slot, card_allocation_offset[port] + relative_cluster,
                          cluster_buffer.bytes);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    memcpy(entry, &cluster_buffer.entries[entry_index % MC_ENTRIES_PER_CLUSTER], sizeof(*entry));
    return MC_RESULT_SUCCESS;
}

static int write_directory_entry(int port, int slot, const struct mc_place *place,
                                 const struct mc_directory_entry *entry)
{
    u32 relative_cluster = 0;
    int result = walk_chain(port, slot, place->directory_cluster,
                            place->entry_index / MC_ENTRIES_PER_CLUSTER, &relative_cluster);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    const u32 cluster = card_allocation_offset[port] + relative_cluster;
    result = read_cluster(port, slot, cluster, directory_buffer.bytes);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    memcpy(&directory_buffer.entries[place->entry_index % MC_ENTRIES_PER_CLUSTER], entry, sizeof(*entry));
    return write_cluster(port, slot, cluster, directory_buffer.bytes);
}

static int find_directory_entry(int port, int slot, u32 first_cluster,
                                u32 entry_count, const char *name,
                                u32 name_length, struct mc_directory_entry *entry, u32 *found_index)
{
    u32 entry_index;
    int result;

    for (entry_index = MC_FIRST_ENTRY; entry_index < entry_count; ++entry_index)
    {
        result = read_directory_entry(port, slot, first_cluster,
                                      entry_index, entry);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if ((entry->mode & MC_ATTRIBUTE_EXISTS) != 0 && names_equal(entry->name, name, name_length))
        {
            *found_index = entry_index;
            return MC_RESULT_SUCCESS;
        }
    }

    return MC_RESULT_DENIED;
}

// Finds the entry a path names. `place`, when given, receives where the
// entry is.
static int resolve_path(int port, int slot, const char *path, struct mc_directory_entry *entry,
                        struct mc_place *place)
{
    u32 directory_cluster = card_root_cluster[port];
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

    directory_entries = entry->length;
    component = path + 1;

    while (*component != 0)
    {
        const char *end = component;
        u32 length;
        u32 index;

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
                                      entry, &index);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if (*end == 0)
        {
            if (place != nullptr)
            {
                place->directory_cluster = directory_cluster;
                place->entry_index = index;
            }

            return MC_RESULT_SUCCESS;
        }

        if ((entry->mode & MC_ATTRIBUTE_DIRECTORY) == 0)
        {
            return MC_RESULT_DENIED;
        }

        directory_cluster = entry->cluster;
        directory_entries = entry->length;
        component = end + 1;
    }

    return MC_RESULT_DENIED;
}

// Splits "/A/B" into its parent path "/A" and the name "B". The parent of a
// root entry is "/".
static int split_path(const char *path, char *parent, u32 parent_size, const char **name)
{
    u32 length = 0;
    u32 last_slash = 0;

    if (path == 0 || path[0] != '/')
    {
        return MC_RESULT_DENIED;
    }

    while (path[length] != 0)
    {
        if (path[length] == '/')
        {
            last_slash = length;
        }

        ++length;

        if (length >= parent_size)
        {
            return MC_RESULT_DENIED;
        }
    }

    const u32 name_length = length - last_slash - 1;

    if (name_length == 0 || name_length > MC_NAME_SIZE)
    {
        return MC_RESULT_DENIED;
    }

    u32 parent_length = last_slash;

    if (parent_length == 0)
    {
        parent_length = 1;
    }

    memcpy(parent, path, parent_length);
    parent[parent_length] = 0;
    *name = &path[last_slash + 1];
    return MC_RESULT_SUCCESS;
}

static int open_directory(int port, int slot, const char *path, struct mc_directory *directory)
{
    int result;

    if (path[0] == '/' && path[1] == 0)
    {
        directory->first_cluster = card_root_cluster[port];
        directory->count_holder.directory_cluster = card_root_cluster[port];
        directory->count_holder.entry_index = 0;
        result = read_directory_entry(port, slot, card_root_cluster[port], 0, &parent_scratch);
    }
    else
    {
        result = resolve_path(port, slot, path, &parent_scratch, &directory->count_holder);

        if (result == MC_RESULT_SUCCESS && (parent_scratch.mode & MC_ATTRIBUTE_DIRECTORY) == 0)
        {
            result = MC_RESULT_NO_ENTRY;
        }

        directory->first_cluster = parent_scratch.cluster;
    }

    directory->entries = parent_scratch.length;
    return result;
}

// Finds where a new entry goes: a deleted entry's place, or the end.
static int find_free_entry(int port, int slot, const struct mc_directory *directory, u32 *index)
{
    for (u32 entry_index = MC_FIRST_ENTRY; entry_index < directory->entries; ++entry_index)
    {
        const int result = read_directory_entry(port, slot, directory->first_cluster, entry_index, &entry_scratch);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if ((entry_scratch.mode & MC_ATTRIBUTE_EXISTS) == 0)
        {
            *index = entry_index;
            return MC_RESULT_SUCCESS;
        }
    }

    *index = directory->entries;
    return MC_RESULT_SUCCESS;
}

// Grows a directory's chain by one zeroed cluster when `index` starts one.
static int prepare_entry_cluster(int port, int slot, const struct mc_directory *directory, u32 index)
{
    if (index < directory->entries || index % MC_ENTRIES_PER_CLUSTER != 0)
    {
        return MC_RESULT_SUCCESS;
    }

    u32 last = 0;
    int result = walk_chain(port, slot, directory->first_cluster, index / MC_ENTRIES_PER_CLUSTER - 1, &last);
    u32 added = 0;

    if (result == MC_RESULT_SUCCESS)
    {
        result = allocate_cluster(port, slot, &added);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        memset(&directory_buffer, 0, sizeof(directory_buffer));
        result = write_cluster(port, slot, card_allocation_offset[port] + added, directory_buffer.bytes);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        result = write_fat_entry(port, slot, last, MC_FAT_ALLOCATED | added);
    }

    return result;
}

// Writes `entry` at `index`, then counts it if it is past the old end.
static int add_entry(int port, int slot, const struct mc_directory *directory, u32 index,
                     const struct mc_directory_entry *entry)
{
    const struct mc_place place = {directory->first_cluster, index};
    int result = flush_cache();

    if (result == MC_RESULT_SUCCESS)
    {
        result = write_directory_entry(port, slot, &place, entry);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        result = flush_cache();
    }

    if (result != MC_RESULT_SUCCESS || index < directory->entries)
    {
        return result;
    }

    result = read_directory_entry(port, slot, directory->count_holder.directory_cluster,
                                  directory->count_holder.entry_index, &parent_scratch);

    if (result == MC_RESULT_SUCCESS)
    {
        parent_scratch.length = index + 1;
        result = write_directory_entry(port, slot, &directory->count_holder, &parent_scratch);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        result = flush_cache();
    }

    return result;
}

static void build_entry(struct mc_directory_entry *entry, u16 mode, u32 length, u32 cluster,
                        const char *name, u32 name_length)
{
    memset(entry, 0, sizeof(*entry));
    entry->mode = mode;
    entry->length = length;
    entry->cluster = cluster;
    memcpy(entry->name, name, name_length);
}

static u32 name_length(const char *name)
{
    u32 length = 0;

    while (length < MC_NAME_SIZE && name[length] != 0)
    {
        ++length;
    }

    return length;
}

// Checks the card can take a write and splits the path. Leaves the parent
// directory in `directory` and fails when the name already exists.
static int begin_create(int port, int slot, const char *path, struct mc_directory *directory, const char **name)
{
    char parent[MC_ENTRY_SIZE];
    int result = iop_mc_detect_card(port, slot);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    if (!card_format[port])
    {
        return MC_RESULT_NO_FORMAT;
    }

    if (!writable_card(port))
    {
        return MC_RESULT_DENIED;
    }

    result = split_path(path, parent, sizeof(parent), name);

    if (result == MC_RESULT_SUCCESS)
    {
        result = open_directory(port, slot, parent, directory);
    }

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    u32 existing;
    const bool exists = find_directory_entry(port, slot, directory->first_cluster, directory->entries, *name,
                                             name_length(*name), &entry_scratch, &existing) == MC_RESULT_SUCCESS;

    if (exists)
    {
        return MC_RESULT_NO_ENTRY;
    }

    return MC_RESULT_SUCCESS;
}

static int make_directory(int port, int slot, const char *path)
{
    struct mc_directory parent;
    const char *name;
    u32 index;
    u32 cluster;
    int result = begin_create(port, slot, path, &parent, &name);

    if (result == MC_RESULT_SUCCESS)
    {
        result = find_free_entry(port, slot, &parent, &index);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        result = prepare_entry_cluster(port, slot, &parent, index);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        result = allocate_cluster(port, slot, &cluster);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        // "." records the directory's index in its parent; ".." is plain.
        memset(&directory_buffer, 0, sizeof(directory_buffer));
        build_entry(&directory_buffer.entries[0], MC_MODE_NEW_DIRECTORY, 0, 0, ".", 1);
        directory_buffer.entries[0].parent_index = index;
        build_entry(&directory_buffer.entries[1], MC_MODE_NEW_DIRECTORY, 0, 0, "..", 2);
        result = write_cluster(port, slot, card_allocation_offset[port] + cluster, directory_buffer.bytes);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        build_entry(&entry_scratch, MC_MODE_NEW_DIRECTORY, MC_FIRST_ENTRY, cluster, name, name_length(name));
        result = add_entry(port, slot, &parent, index, &entry_scratch);
    }

    flush_cache();
    return result;
}

static int create_file(int port, int slot, const char *path, struct mc_place *place)
{
    struct mc_directory parent;
    const char *name;
    u32 index;
    int result = begin_create(port, slot, path, &parent, &name);

    if (result == MC_RESULT_SUCCESS)
    {
        result = find_free_entry(port, slot, &parent, &index);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        result = prepare_entry_cluster(port, slot, &parent, index);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        build_entry(&entry_scratch, MC_MODE_NEW_FILE, 0, MC_NO_CLUSTER, name, name_length(name));
        result = add_entry(port, slot, &parent, index, &entry_scratch);
        place->directory_cluster = parent.first_cluster;
        place->entry_index = index;
    }

    flush_cache();
    return result;
}

static void translate_directory_entry(struct mc_directory_result *result,
                                      const struct mc_directory_entry *entry)
{
    memset(result, 0, sizeof(*result));
    result->created = entry->created;
    result->modified = entry->modified;
    result->attributes = entry->mode;
    result->reserved1 = entry->reserved1;

    if ((result->attributes & MC_ATTRIBUTE_DIRECTORY) == 0)
    {
        result->size = entry->length;
    }

    memcpy(result->name, entry->name, sizeof(result->name));
}

static int get_directory_entries(int port, int slot, int maximum,
                                 struct mc_directory_result *results,
                                 u32 *cursor, u32 relative_cluster, u32 entry_count)
{
    const u32 allocation_offset = card_allocation_offset[port];
    u32 entry_index;
    int written = 0;
    int result;

    result = read_cluster(port, slot, allocation_offset + relative_cluster,
                          cluster_buffer.bytes);

    if (result != MC_RESULT_SUCCESS)
    {
        iop_kernel_printf(
            "TealBios MCMAN directory read failed: physical=%u result=%d\n",
            allocation_offset + relative_cluster, result);
        return result;
    }

    if (entry_count == 0)
    {
        entry_count = cluster_buffer.entries[0].length;
    }

    for (entry_index = MC_FIRST_ENTRY; entry_index < entry_count && written < maximum; ++entry_index)
    {
        const u32 entry_in_cluster = entry_index % MC_ENTRIES_PER_CLUSTER;
        const struct mc_directory_entry *entry;

        if (entry_in_cluster == 0)
        {
            result = next_allocated_cluster(port, slot, relative_cluster,
                                            &relative_cluster);

            if (result != MC_RESULT_SUCCESS)
            {
                return result;
            }

            result = read_cluster(port, slot, allocation_offset + relative_cluster,
                                  cluster_buffer.bytes);

            if (result != MC_RESULT_SUCCESS)
            {
                iop_kernel_printf(
                    "TealBios MCMAN directory cluster read failed: "
                    "relative=%u physical=%u result=%d\n",
                    relative_cluster, allocation_offset + relative_cluster,
                    result);
                return result;
            }
        }

        entry = &cluster_buffer.entries[entry_in_cluster];

        if (entry_index < *cursor || (entry->mode & MC_ATTRIBUTE_EXISTS) == 0)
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

    if ((u32)port >= MC_PORTS)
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
    drop_cached_blocks(port);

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
        result = read_card_page(port, slot, 0, page_buffer.bytes);
        card_format[port] = result == MC_RESULT_SUCCESS
                         && load_superblock(port, &page_buffer.superblock);
    }
    else
    {
        card_type[port] = MC_TYPE_NONE;
        card_format[port] = 0;
    }

    return result;
}

// Detects the card and checks that it is formatted.
static int use_card(int port, int slot)
{
    const int result = iop_mc_detect_card(port, slot);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    if (!card_format[port])
    {
        return MC_RESULT_NO_FORMAT;
    }

    return MC_RESULT_SUCCESS;
}

static int claim_descriptor(int port, int slot, const struct mc_directory_entry *entry,
                            const struct mc_place *place, int writable)
{
    for (u32 descriptor = 0; descriptor < MC_DESCRIPTOR_LIMIT; ++descriptor)
    {
        struct mc_file_descriptor *file = &file_descriptors[descriptor];

        if (!file->used)
        {
            memset(file, 0, sizeof(*file));
            file->used = 1;
            file->port = port;
            file->slot = slot;
            file->writable = writable;
            file->first_cluster = entry->cluster;
            file->size = entry->length;
            file->directory_cluster = place->directory_cluster;
            file->entry_index = place->entry_index;
            file->cursor_cluster = MC_NO_CLUSTER;
            return (int)descriptor;
        }
    }

    return MC_RESULT_DESCRIPTORS;
}

int iop_mc_open(int port, int slot, const char *name, int flags)
{
    struct mc_directory_entry entry;
    struct mc_place place;
    int result;

    if (!valid_port(port, slot) || name == 0)
    {
        return MC_RESULT_DENIED;
    }

    if (flags == MC_OPEN_CREATE_DIRECTORY)
    {
        return make_directory(port, slot, name);
    }

    const int access = flags & MC_OPEN_ACCESS_MASK;
    const int known = MC_OPEN_ACCESS_MASK | MC_OPEN_CREATE | MC_OPEN_TRUNCATE;
    const int writable = (access & MC_OPEN_WRITE) != 0;

    if (access == 0 || (flags & ~known) != 0)
    {
        return MC_RESULT_DENIED;
    }

    result = use_card(port, slot);

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    if (writable && !writable_card(port))
    {
        return MC_RESULT_DENIED;
    }

    result = resolve_path(port, slot, name, &entry, &place);

    if (result != MC_RESULT_SUCCESS && writable && (flags & MC_OPEN_CREATE) != 0)
    {
        result = create_file(port, slot, name, &place);

        if (result == MC_RESULT_SUCCESS)
        {
            result = read_directory_entry(port, slot, place.directory_cluster, place.entry_index, &entry);
        }
    }

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    if ((entry.mode & MC_ATTRIBUTE_DIRECTORY) != 0)
    {
        return MC_RESULT_DENIED;
    }

    const int descriptor = claim_descriptor(port, slot, &entry, &place, writable);
    const bool truncate = writable && (flags & MC_OPEN_TRUNCATE) != 0;

    if (descriptor < 0 || !truncate || file_descriptors[descriptor].first_cluster == MC_NO_CLUSTER)
    {
        return descriptor;
    }

    // Truncating frees the clusters now; close records the empty entry.
    struct mc_file_descriptor *file = &file_descriptors[descriptor];
    result = free_chain(port, slot, file->first_cluster);
    file->first_cluster = MC_NO_CLUSTER;
    file->size = 0;
    file->changed = 1;

    if (result == MC_RESULT_SUCCESS)
    {
        result = flush_cache();
    }

    if (result != MC_RESULT_SUCCESS)
    {
        file->used = 0;
        return result;
    }

    return descriptor;
}

int iop_mc_close(int descriptor)
{
    if ((u32)descriptor >= MC_DESCRIPTOR_LIMIT || !file_descriptors[descriptor].used)
    {
        return MC_RESULT_DENIED;
    }

    struct mc_file_descriptor *file = &file_descriptors[descriptor];
    file->used = 0;

    if (!file->changed)
    {
        return MC_RESULT_SUCCESS;
    }

    // Data and FAT first, then the entry that points at them.
    const struct mc_place place = {file->directory_cluster, file->entry_index};
    int result = flush_cache();

    if (result == MC_RESULT_SUCCESS)
    {
        result = read_directory_entry(file->port, file->slot, place.directory_cluster, place.entry_index, &entry_scratch);
    }

    if (result == MC_RESULT_SUCCESS)
    {
        entry_scratch.length = file->size;
        entry_scratch.cluster = file->first_cluster;
        result = write_directory_entry(file->port, file->slot, &place, &entry_scratch);
    }

    const int flushed = flush_cache();

    if (result == MC_RESULT_SUCCESS)
    {
        result = flushed;
    }

    return result;
}

// Finds the relative cluster holding byte `index * 1 KB` of a file. With
// `allocate`, extends the chain to reach it.
static int locate_file_cluster(struct mc_file_descriptor *file, u32 index, bool allocate, u32 *cluster)
{
    int result;

    if (file->first_cluster == MC_NO_CLUSTER)
    {
        if (!allocate)
        {
            return MC_RESULT_DENIED;
        }

        result = allocate_cluster(file->port, file->slot, &file->first_cluster);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        file->cursor_index = 0;
        file->cursor_cluster = file->first_cluster;
    }

    u32 current_index = 0;
    u32 current = file->first_cluster;

    if (file->cursor_cluster != MC_NO_CLUSTER && file->cursor_index <= index)
    {
        current_index = file->cursor_index;
        current = file->cursor_cluster;
    }

    while (current_index < index)
    {
        u32 value;
        result = read_fat_entry(file->port, file->slot, current, &value);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if (value == MC_FAT_END || (value & MC_FAT_ALLOCATED) == 0)
        {
            if (!allocate)
            {
                return MC_RESULT_DENIED;
            }

            u32 added;
            result = allocate_cluster(file->port, file->slot, &added);

            if (result == MC_RESULT_SUCCESS)
            {
                result = write_fat_entry(file->port, file->slot, current, MC_FAT_ALLOCATED | added);
            }

            if (result != MC_RESULT_SUCCESS)
            {
                return result;
            }

            value = added;
        }

        current = value & MC_FAT_LINK_MASK;
        ++current_index;
    }

    file->cursor_index = index;
    file->cursor_cluster = current;
    *cluster = current;
    return MC_RESULT_SUCCESS;
}

int iop_mc_read(int descriptor, void *data, int size)
{
    struct mc_file_descriptor *file;
    u8 *destination = data;
    u32 remaining;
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

    size = (int)remaining;

    while (remaining != 0)
    {
        const u32 cluster_offset = file->offset % MC_CLUSTER_SIZE;
        u32 amount = MC_CLUSTER_SIZE - cluster_offset;
        u32 relative_cluster = 0;
        result = locate_file_cluster(file, file->offset / MC_CLUSTER_SIZE, false, &relative_cluster);

        if (result == MC_RESULT_SUCCESS)
        {
            result = read_cluster(file->port, file->slot,
                                  card_allocation_offset[file->port] + relative_cluster,
                                  cluster_buffer.bytes);
        }

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if (amount > remaining)
        {
            amount = remaining;
        }

        memcpy(destination, &cluster_buffer.bytes[cluster_offset], amount);
        destination += amount;
        file->offset += amount;
        remaining -= amount;
    }

    return size;
}

int iop_mc_write(int descriptor, void *data, int size)
{
    const u8 *source = data;

    if ((u32)descriptor >= MC_DESCRIPTOR_LIMIT || !file_descriptors[descriptor].used || data == 0 || size < 0)
    {
        return MC_RESULT_DENIED;
    }

    struct mc_file_descriptor *file = &file_descriptors[descriptor];

    if (!file->writable)
    {
        return MC_RESULT_DENIED;
    }

    u32 remaining = (u32)size;

    while (remaining != 0)
    {
        const u32 cluster_offset = file->offset % MC_CLUSTER_SIZE;
        u32 amount = MC_CLUSTER_SIZE - cluster_offset;

        if (amount > remaining)
        {
            amount = remaining;
        }

        u32 relative_cluster = 0;
        int result = locate_file_cluster(file, file->offset / MC_CLUSTER_SIZE, true, &relative_cluster);
        const u32 cluster = card_allocation_offset[file->port] + relative_cluster;
        const u32 cluster_start = file->offset - cluster_offset;
        // Keep bytes the write leaves alone, if the file already has them.
        const bool partial = amount != MC_CLUSTER_SIZE && cluster_start < file->size;

        memset(write_buffer, 0, sizeof(write_buffer));

        if (result == MC_RESULT_SUCCESS && partial)
        {
            result = read_cluster(file->port, file->slot, cluster, write_buffer);
        }

        if (result == MC_RESULT_SUCCESS)
        {
            memcpy(&write_buffer[cluster_offset], source, amount);
            result = write_cluster(file->port, file->slot, cluster, write_buffer);
        }

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        source += amount;
        file->offset += amount;
        remaining -= amount;
        file->changed = 1;

        if (file->offset > file->size)
        {
            file->size = file->offset;
        }
    }

    return size;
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
    struct mc_directory_entry entry;
    int detect_result;
    int wildcard;
    int result;

    if (name == 0 || entries == 0 || (flags != 0 && flags != 1) || maximum < 0 || name[0] != '/')
    {
        return MC_RESULT_DENIED;
    }

    if (!valid_port(port, slot))
    {
        return MC_RESULT_FAIL_DETECT;
    }

    wildcard = name[1] == '*' && name[2] == 0;

    if (flags == 0 && wildcard)
    {
        directory_cursor[port] = MC_FIRST_ENTRY;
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
        char directory[MC_ENTRY_SIZE];

        if (length - 2 >= sizeof(directory))
        {
            return MC_RESULT_DENIED;
        }

        memcpy(directory, name, length - 2);
        directory[length - 2] = 0;
        result = resolve_path(port, slot, directory, &entry, nullptr);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if ((entry.mode & MC_ATTRIBUTE_DIRECTORY) == 0)
        {
            return MC_RESULT_DENIED;
        }

        if (flags == 0)
        {
            subdirectory_cursor[port] = MC_FIRST_ENTRY;
        }

        return get_directory_entries(port, slot, maximum, entries,
                                     &subdirectory_cursor[port], entry.cluster, entry.length);
    }

    if (!wildcard)
    {
        if (flags != 0 || maximum == 0)
        {
            result = MC_RESULT_DENIED;
        }
        else
        {
            result = resolve_path(port, slot, name, &entry, nullptr);

            if (result == MC_RESULT_SUCCESS)
            {
                translate_directory_entry(entries, &entry);
                result = 1;
            }
        }
    }
    else
    {
        result = get_directory_entries(port, slot, maximum, entries,
                                       &directory_cursor[port], card_root_cluster[port], 0);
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

// Whether a directory has no entries besides "." and "..".
static int directory_empty(int port, int slot, const struct mc_directory_entry *directory_entry, bool *empty)
{
    const u32 first_cluster = directory_entry->cluster;
    const u32 entries = directory_entry->length;
    *empty = true;

    for (u32 index = MC_FIRST_ENTRY; index < entries; ++index)
    {
        const int result = read_directory_entry(port, slot, first_cluster, index, &parent_scratch);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if ((parent_scratch.mode & MC_ATTRIBUTE_EXISTS) != 0)
        {
            *empty = false;
            return MC_RESULT_SUCCESS;
        }
    }

    return MC_RESULT_SUCCESS;
}

int iop_mc_delete(int port, int slot, const char *name, int flags)
{
    struct mc_place place;

    if (!valid_port(port, slot) || name == 0 || flags != 0)
    {
        return MC_RESULT_DENIED;
    }

    int result = use_card(port, slot);

    if (result == MC_RESULT_SUCCESS && !writable_card(port))
    {
        result = MC_RESULT_DENIED;
    }

    if (result == MC_RESULT_SUCCESS)
    {
        result = resolve_path(port, slot, name, &entry_scratch, &place);
    }

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    const u16 mode = entry_scratch.mode;
    const bool directory = (mode & MC_ATTRIBUTE_DIRECTORY) != 0;

    if (directory)
    {
        bool empty;
        result = directory_empty(port, slot, &entry_scratch, &empty);

        if (result != MC_RESULT_SUCCESS)
        {
            return result;
        }

        if (!empty)
        {
            return MC_RESULT_NOT_EMPTY;
        }
    }

    // Hide the entry, then free what it pointed at.
    const u32 first_cluster = entry_scratch.cluster;
    entry_scratch.mode = (u16)(mode & ~MC_ATTRIBUTE_EXISTS);
    result = write_directory_entry(port, slot, &place, &entry_scratch);

    if (result == MC_RESULT_SUCCESS)
    {
        result = flush_cache();
    }

    if (result == MC_RESULT_SUCCESS && first_cluster != MC_NO_CLUSTER)
    {
        result = free_chain(port, slot, first_cluster);
    }

    const int flushed = flush_cache();

    if (result == MC_RESULT_SUCCESS)
    {
        result = flushed;
    }

    return result;
}

int iop_mc_flush(int descriptor)
{
    if ((u32)descriptor >= MC_DESCRIPTOR_LIMIT || !file_descriptors[descriptor].used)
    {
        return MC_RESULT_DENIED;
    }

    return flush_cache();
}

int iop_mc_change_directory(MAYBE_UNUSED int port, MAYBE_UNUSED int slot,
                            MAYBE_UNUSED const char *name, MAYBE_UNUSED char *current)
{
    return MC_RESULT_DENIED;
}

int iop_mc_set_file_info(int port, int slot, const char *name, void *info, int flags)
{
    const struct mc_directory_result *details = info;
    struct mc_place place;
    const int known = MC_INFO_CREATED | MC_INFO_MODIFIED | MC_INFO_ATTRIBUTES;

    if (!valid_port(port, slot) || name == 0 || info == 0 || (flags & ~known) != 0)
    {
        return MC_RESULT_DENIED;
    }

    int result = use_card(port, slot);

    if (result == MC_RESULT_SUCCESS && !writable_card(port))
    {
        result = MC_RESULT_DENIED;
    }

    if (result == MC_RESULT_SUCCESS)
    {
        result = resolve_path(port, slot, name, &entry_scratch, &place);
    }

    if (result != MC_RESULT_SUCCESS)
    {
        return result;
    }

    if ((flags & MC_INFO_CREATED) != 0)
    {
        entry_scratch.created = details->created;
    }

    if ((flags & MC_INFO_MODIFIED) != 0)
    {
        entry_scratch.modified = details->modified;
    }

    if ((flags & MC_INFO_ATTRIBUTES) != 0)
    {
        const u16 kind = entry_scratch.mode & MC_MODE_KIND_MASK;
        entry_scratch.mode = (u16)((details->attributes & ~MC_MODE_KIND_MASK) | kind);
    }

    result = write_directory_entry(port, slot, &place, &entry_scratch);
    const int flushed = flush_cache();

    if (result == MC_RESULT_SUCCESS)
    {
        result = flushed;
    }

    return result;
}

int iop_mc_erase_block(int port, int block, void **pages, void *ecc)
{
    if ((u32)port >= MC_PORTS || block < 0 || card_block_size[port] == 0)
    {
        return MC_RESULT_DENIED;
    }

    drop_cached_blocks(port);
    const int result = erase_card_block(port, 0, (u32)block * card_block_size[port]);

    if (result != MC_RESULT_SUCCESS || pages == 0 || ecc == 0)
    {
        return result;
    }

    // Callers that pass pages get the ECC for each one.
    u8 *spare = ecc;

    for (u32 page = 0; page < card_block_size[port]; ++page)
    {
        if (pages[page] != 0)
        {
            mc_ecc_page(pages[page], &spare[page * MC_ECC_SPARE_SIZE]);
        }
    }

    return result;
}

int iop_mc_read_page(int port, int slot, int page, void *data)
{
    return read_page(port, slot, (u32)page, data);
}

int iop_mc_write_page(int port, int slot, int page, void *data, void *ecc)
{
    if (!valid_port(port, slot) || page < 0 || data == 0 || ecc == 0)
    {
        return MC_RESULT_DENIED;
    }

    drop_cached_blocks(port);
    return write_card_page(port, slot, (u32)page, data, ecc);
}

void iop_mc_data_checksum(void *data, void *ecc)
{
    mc_ecc_chunk(data, ecc);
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
    if (!valid_port(port, slot) || card_type[port] != MC_TYPE_PS2)
    {
        return MC_RESULT_FAIL_DETECT;
    }

    if (!card_format[port])
    {
        return MC_RESULT_NO_FORMAT;
    }

    return count_free_clusters(port, slot);
}

int iop_mc_get_type(int port, MAYBE_UNUSED int slot)
{
    if ((u32)port < MC_PORTS)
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
    mc_ecc_initialize();

    if (iop_register_library_entries(iop_mcman_exports()) != 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    iop_kernel_printf("TealBios MCMAN exports registered\n");
    return IOP_MODULE_RESIDENT;
}
