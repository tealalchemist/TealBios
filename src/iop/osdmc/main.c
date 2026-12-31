// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// OSDMC is part of the TealBios menu, not the original BIOS. It does OSDSYS's
// memory card work through MCMAN on its own thread, so the menu never waits on
// the card: it lists saves with their icon.sys, reads icon files, deletes and
// copies saves, and reports card presence through the OSD status service.

#include <common/bit.h>
#include <common/compiler.h>
#include <common/types.h>
#include <ipc/memory_card.h>
#include <ipc/osd_memory_card.h>
#include <ipc/osd_status.h>
#include <iop/intrman/intrman.h>
#include <iop/irx/module.h>
#include <iop/mcman/mcman.h>
#include <iop/sysclib/sysclib.h>
#include <iop/threadman/thbase.h>

#include <iop/shared/sif_transfer.h>
#include <iop/shared/status_service.h>

struct iop_module_identity _irx_id =
{
    .name = "OSDMC",
    .version = IOP_MODULE_MAKE_VERSION(1, 0),
};

enum
{
    CARD_PORTS = 2,
    CARD_TYPE_PS2 = 2,
    DIRECTORY_FIRST = 0,
    DIRECTORY_NEXT = 1,
    READ_CHUNK = 8192,
    ICON_SYSTEM_LIST_ICON = 260,
    ICON_NAME_SIZE = 64,
    IDLE_POLL_US = 10000,
    // Idle polls between presence checks. Ports alternate.
    PRESENCE_POLLS = 25,
    FEED_INTERVAL_US = 16000,
    // MCMAN's write paths keep directory entries on the stack.
    WORKER_STACK_SIZE = 8192,
    // Files are created empty, or emptied if they exist.
    OPEN_WRITE_NEW = MC_OPEN_WRITE | MC_OPEN_CREATE | MC_OPEN_TRUNCATE,
    COPY_INFO = MC_INFO_CREATED | MC_INFO_MODIFIED | MC_INFO_ATTRIBUTES,
    CARD_CLUSTER_SIZE = 1024,
    CARD_ENTRIES_PER_CLUSTER = 2,
    // "." and ".." come before a directory's files.
    DIRECTORY_SPECIAL_ENTRIES = 2,
    WORKER_PRIORITY = 104,
    EE_MEMORY_LIMIT = 0x02000000,
    EE_DESTINATION_ALIGNMENT = 64,
    SIF_DMA_ALIGNMENT = 16,
};

// A directory entry as MCMAN lists it.
typedef struct card_time
{
    u8 reserved;
    u8 second;
    u8 minute;
    u8 hour;
    u8 day;
    u8 month;
    u16 year;
} card_time;

typedef struct card_entry
{
    card_time created;
    card_time modified;
    u32 size;
    u16 attributes;
    u16 reserved;
    u32 reserved_2;
    u32 pda_application;
    char name[32];
} card_entry;

STATIC_ASSERT(sizeof(card_entry) == 64, "memory card directory entry size changed");

typedef union job_request
{
    osd_card_scan_request scan;
    osd_card_read_request read;
    osd_card_delete_request remove;
    osd_card_copy_request copy;
    osd_card_free_request free;
} job_request;

static const char icon_system_magic[] = {'P', 'S', '2', 'D'};

// Root entries while scanning; a save's files while deleting or copying.
static card_entry root_entries[OSD_CARD_SAVE_LIMIT] ALIGN(16);
static card_entry entry ALIGN(16);
static osd_card_save_record record ALIGN(16);
static u8 read_buffer[READ_CHUNK] ALIGN(16);

static job_request job;
static volatile int job_function;
static volatile u32 job_ticket;
static volatile bool job_pending;
static volatile bool job_running;
static volatile bool stopping;
static volatile u32 presence;
static volatile u32 finished;
static u32 last_ticket;

static bool check_card(u32 port)
{
    iop_mc_detect_card((int)port, 0);
    const bool present = iop_mc_get_type((int)port, 0) == CARD_TYPE_PS2;

    if (present)
    {
        presence |= 1u << port;
    }
    else
    {
        presence &= ~(1u << port);
    }

    return present;
}

static bool valid_destination(u32 destination, u32 size)
{
    const bool aligned = destination != 0 && ALIGN_DOWN(destination, EE_DESTINATION_ALIGNMENT) == destination;
    const bool in_memory = size <= EE_MEMORY_LIMIT && destination <= EE_MEMORY_LIMIT - size;
    return aligned && in_memory;
}

static bool send(const void *source, u32 destination, u32 size)
{
    if (stopping)
    {
        return false;
    }

    return sif_transfer_to_ee(source, destination, size);
}

// Appends at most limit characters of text, keeping room for the terminator.
static u32 append(char *path, u32 length, const char *text, u32 limit)
{
    for (u32 index = 0; index < limit && text[index] != '\0'; ++index)
    {
        if (length + 1 >= OSD_CARD_PATH_SIZE)
        {
            break;
        }

        path[length++] = text[index];
    }

    path[length] = '\0';
    return length;
}

static void save_path(char *path, const char *name, const char *file, u32 file_limit)
{
    u32 length = append(path, 0, "/", 1);
    length = append(path, length, name, sizeof(entry.name));
    length = append(path, length, "/", 1);
    append(path, length, file, file_limit);
}

// The path of the save itself: "/name".
static void directory_path(char *path, const char *name)
{
    const u32 length = append(path, 0, "/", 1);
    append(path, length, name, sizeof(entry.name));
}

static void read_icon_system(u32 port, const char *name)
{
    char path[OSD_CARD_PATH_SIZE];
    save_path(path, name, "icon.sys", sizeof("icon.sys"));
    const int descriptor = iop_mc_open((int)port, 0, path, MC_OPEN_READ);

    if (descriptor < 0)
    {
        return;
    }

    const int bytes = iop_mc_read(descriptor, record.icon_system, sizeof(record.icon_system));
    iop_mc_close(descriptor);

    const bool long_enough = bytes >= (int)OSD_CARD_ICON_SYSTEM_MINIMUM;
    const bool has_magic = memcmp(record.icon_system, icon_system_magic, sizeof(icon_system_magic)) == 0;
    if (!long_enough || !has_magic)
    {
        return;
    }

    record.flags |= OSD_CARD_RECORD_ICON_SYSTEM;

    // The list icon's file name follows the title.
    save_path(path, name, (const char *)record.icon_system + ICON_SYSTEM_LIST_ICON, ICON_NAME_SIZE);

    if (iop_mc_get_directory((int)port, 0, path, DIRECTORY_FIRST, 1, &entry) == 1)
    {
        record.icon_size = entry.size;
    }
}

// Sums the sizes of the files in a save directory.
static void read_save_size(u32 port, const char *name)
{
    char path[OSD_CARD_PATH_SIZE];
    save_path(path, name, "*", 1);
    u32 bytes = 0;

    for (int mode = DIRECTORY_FIRST;; mode = DIRECTORY_NEXT)
    {
        if (stopping)
        {
            return;
        }

        const int count = iop_mc_get_directory((int)port, 0, path, mode, 1, &entry);

        if (count < 0)
        {
            return;
        }

        if (count == 0)
        {
            break;
        }

        if ((entry.attributes & MC_ATTRIBUTE_DIRECTORY) != 0)
        {
            continue;
        }

        if (entry.size > 0xffffffffu - bytes)
        {
            return;
        }

        bytes += entry.size;
    }

    record.size_bytes = bytes;
    record.flags |= OSD_CARD_RECORD_SIZE_KNOWN;
}

static bool scan(const osd_card_scan_request *request, u32 *result)
{
    *result = 0;

    if (!check_card(request->port))
    {
        return true;
    }

    u32 capacity = request->capacity;

    if (capacity > OSD_CARD_SAVE_LIMIT)
    {
        capacity = OSD_CARD_SAVE_LIMIT;
    }

    u32 count = 0;

    // Finish the root listing before any per-save query: MCMAN keeps one
    // listing position.
    for (int mode = DIRECTORY_FIRST; count < capacity; mode = DIRECTORY_NEXT)
    {
        if (stopping)
        {
            return false;
        }

        const int listed = iop_mc_get_directory((int)request->port, 0, "/*", mode, 1, &root_entries[count]);

        if (listed < 0)
        {
            return false;
        }

        if (listed == 0)
        {
            break;
        }

        ++count;
    }

    for (u32 index = 0; index < count; ++index)
    {
        if (stopping)
        {
            return false;
        }

        const card_entry *root = &root_entries[index];
        char name[sizeof(root->name) + 1];
        memcpy(name, root->name, sizeof(root->name));
        name[sizeof(root->name)] = '\0';

        memset(&record, 0, sizeof(record));
        memcpy(record.directory, root->name, sizeof(record.directory));
        record.modified_minute = root->modified.minute;
        record.modified_hour = root->modified.hour;
        record.modified_day = root->modified.day;
        record.modified_month = root->modified.month;
        record.modified_year = root->modified.year;

        if ((root->attributes & MC_ATTRIBUTE_DIRECTORY) != 0)
        {
            record.flags |= OSD_CARD_RECORD_DIRECTORY;
            read_icon_system(request->port, name);
            read_save_size(request->port, name);
        }
        else
        {
            record.size_bytes = root->size;
            record.flags |= OSD_CARD_RECORD_SIZE_KNOWN;
        }

        if (!send(&record, request->destination + index * sizeof(record), sizeof(record)))
        {
            return false;
        }
    }

    *result = count;
    return true;
}

static bool read_file(const osd_card_read_request *request, u32 *result)
{
    *result = 0;
    char path[OSD_CARD_PATH_SIZE];
    memcpy(path, request->path, sizeof(path));
    path[sizeof(path) - 1] = '\0';
    const int descriptor = iop_mc_open((int)request->port, 0, path, MC_OPEN_READ);

    if (descriptor < 0)
    {
        return false;
    }

    bool succeeded = true;
    u32 total = 0;

    while (total < request->capacity)
    {
        if (stopping)
        {
            succeeded = false;
            break;
        }

        u32 amount = request->capacity - total;

        if (amount > READ_CHUNK)
        {
            amount = READ_CHUNK;
        }

        const int bytes = iop_mc_read(descriptor, read_buffer, (int)amount);

        if (bytes < 0)
        {
            succeeded = false;
            break;
        }

        if (bytes == 0)
        {
            break;
        }

        // SIF DMA moves whole quadwords.
        const u32 transfer = ALIGN_UP((u32)bytes, SIF_DMA_ALIGNMENT);

        if (transfer > request->capacity - total)
        {
            succeeded = false;
            break;
        }

        if (!send(read_buffer, request->destination + total, transfer))
        {
            succeeded = false;
            break;
        }

        total += (u32)bytes;

        if ((u32)bytes != amount)
        {
            break;
        }
    }

    iop_mc_close(descriptor);
    *result = total;
    return succeeded;
}

// Terminates a directory name from a request.
static void copy_name(char *name, const char *source)
{
    memcpy(name, source, sizeof(entry.name));
    name[sizeof(entry.name)] = '\0';
}

// Maps a card's state to the reason a write request fails.
static u32 card_error(u32 port)
{
    if (!check_card(port))
    {
        return OSD_CARD_ERROR_NO_CARD;
    }

    if (iop_mc_get_free_clusters((int)port, 0) == MC_RESULT_NO_FORMAT)
    {
        return OSD_CARD_ERROR_UNFORMATTED;
    }

    return 0;
}

// Lists a save's files, skipping "." and "..", into root_entries.
static bool list_save_files(u32 port, const char *name, u32 *count)
{
    char path[OSD_CARD_PATH_SIZE];
    save_path(path, name, "*", 1);
    *count = 0;

    for (int mode = DIRECTORY_FIRST;; mode = DIRECTORY_NEXT)
    {
        card_entry *file = &root_entries[*count];
        const int listed = iop_mc_get_directory((int)port, 0, path, mode, 1, file);

        if (listed < 0)
        {
            return false;
        }

        if (listed == 0)
        {
            return true;
        }

        if ((file->attributes & MC_ATTRIBUTE_DIRECTORY) != 0)
        {
            continue;
        }

        if (*count + 1 >= OSD_CARD_SAVE_LIMIT)
        {
            return false;
        }

        ++*count;
    }
}

static bool file_path(char *path, const char *save, const card_entry *file)
{
    char file_name[sizeof(file->name) + 1];
    memcpy(file_name, file->name, sizeof(file->name));
    file_name[sizeof(file->name)] = '\0';
    save_path(path, save, file_name, sizeof(file->name));
    return true;
}

// Deletes a save's files, then the save. A root file is deleted alone.
static bool remove_save(u32 port, const char *name)
{
    char path[OSD_CARD_PATH_SIZE];
    directory_path(path, name);

    if (iop_mc_get_directory((int)port, 0, path, DIRECTORY_FIRST, 1, &entry) != 1)
    {
        return false;
    }

    if ((entry.attributes & MC_ATTRIBUTE_DIRECTORY) != 0)
    {
        u32 count;

        if (!list_save_files(port, name, &count))
        {
            return false;
        }

        for (u32 index = 0; index < count; ++index)
        {
            char file[OSD_CARD_PATH_SIZE];
            file_path(file, name, &root_entries[index]);

            if (iop_mc_delete((int)port, 0, file, 0) != MC_RESULT_SUCCESS)
            {
                return false;
            }
        }
    }

    return iop_mc_delete((int)port, 0, path, 0) == MC_RESULT_SUCCESS;
}

static bool delete_save(const osd_card_delete_request *request, u32 *result)
{
    char name[sizeof(entry.name) + 1];
    copy_name(name, request->name);
    *result = card_error(request->port);

    if (*result != 0)
    {
        return false;
    }

    if (!remove_save(request->port, name))
    {
        *result = OSD_CARD_ERROR_FAILED;
        return false;
    }

    return true;
}

static u32 clusters_for(u32 bytes)
{
    return (bytes + CARD_CLUSTER_SIZE - 1) / CARD_CLUSTER_SIZE;
}

static bool copy_file(const osd_card_copy_request *request, const char *name, const card_entry *file)
{
    char path[OSD_CARD_PATH_SIZE];
    file_path(path, name, file);
    const int source = iop_mc_open((int)request->source_port, 0, path, MC_OPEN_READ);

    if (source < 0)
    {
        return false;
    }

    const int destination = iop_mc_open((int)request->destination_port, 0, path, OPEN_WRITE_NEW);
    bool succeeded = destination >= 0;

    for (u32 copied = 0; succeeded && copied < file->size;)
    {
        u32 amount = file->size - copied;

        if (amount > READ_CHUNK)
        {
            amount = READ_CHUNK;
        }

        const int bytes = iop_mc_read(source, read_buffer, (int)amount);
        succeeded = bytes == (int)amount && iop_mc_write(destination, read_buffer, bytes) == bytes;
        copied += amount;
    }

    iop_mc_close(source);

    if (destination >= 0 && iop_mc_close(destination) != MC_RESULT_SUCCESS)
    {
        succeeded = false;
    }

    if (!succeeded)
    {
        return false;
    }

    card_entry info = *file;
    return iop_mc_set_file_info((int)request->destination_port, 0, path, &info, COPY_INFO) == MC_RESULT_SUCCESS;
}

static bool copy_save(const osd_card_copy_request *request, u32 *result)
{
    char name[sizeof(entry.name) + 1];
    char path[OSD_CARD_PATH_SIZE];
    card_entry save;
    copy_name(name, request->name);
    directory_path(path, name);

    *result = card_error(request->source_port);

    if (*result == 0)
    {
        *result = card_error(request->destination_port);
    }

    if (*result != 0)
    {
        return false;
    }

    *result = OSD_CARD_ERROR_FAILED;
    const bool listed = iop_mc_get_directory((int)request->source_port, 0, path, DIRECTORY_FIRST, 1, &save) == 1;
    if (!listed || (save.attributes & MC_ATTRIBUTE_DIRECTORY) == 0)
    {
        return false;
    }

    if (iop_mc_get_directory((int)request->destination_port, 0, path, DIRECTORY_FIRST, 1, &entry) == 1)
    {
        *result = OSD_CARD_ERROR_EXISTS;
        return false;
    }

    u32 count;

    if (!list_save_files(request->source_port, name, &count))
    {
        *result = OSD_CARD_ERROR_TOO_MANY_FILES;
        return false;
    }

    // The files, the save's directory, and room for the root to grow.
    u32 needed = clusters_for((count + DIRECTORY_SPECIAL_ENTRIES) * (CARD_CLUSTER_SIZE / CARD_ENTRIES_PER_CLUSTER)) + 1;

    for (u32 index = 0; index < count; ++index)
    {
        needed += clusters_for(root_entries[index].size);
    }

    const int free_clusters = iop_mc_get_free_clusters((int)request->destination_port, 0);

    if (free_clusters < 0)
    {
        return false;
    }

    if ((u32)free_clusters < needed)
    {
        *result = OSD_CARD_ERROR_FULL;
        return false;
    }

    if (iop_mc_open((int)request->destination_port, 0, path, MC_OPEN_CREATE_DIRECTORY) != MC_RESULT_SUCCESS)
    {
        return false;
    }

    bool succeeded = true;

    for (u32 index = 0; succeeded && index < count; ++index)
    {
        succeeded = copy_file(request, name, &root_entries[index]);
    }

    if (succeeded)
    {
        succeeded = iop_mc_set_file_info((int)request->destination_port, 0, path, &save, COPY_INFO) == MC_RESULT_SUCCESS;
    }

    if (!succeeded)
    {
        remove_save(request->destination_port, name);
        return false;
    }

    *result = 0;
    return true;
}

static bool count_free(const osd_card_free_request *request, u32 *result)
{
    *result = card_error(request->port);

    if (*result != 0)
    {
        return false;
    }

    const int free_clusters = iop_mc_get_free_clusters((int)request->port, 0);

    if (free_clusters < 0)
    {
        *result = OSD_CARD_ERROR_FAILED;
        return false;
    }

    *result = (u32)free_clusters * (CARD_CLUSTER_SIZE / 1024);
    return true;
}

static void run_job()
{
    u32 result = 0;
    bool succeeded = false;

    switch (job_function)
    {
    case OSD_CARD_SCAN:
        succeeded = scan(&job.scan, &result);
        break;
    case OSD_CARD_READ:
        succeeded = read_file(&job.read, &result);
        break;
    case OSD_CARD_DELETE:
        succeeded = delete_save(&job.remove, &result);
        break;
    case OSD_CARD_COPY:
        succeeded = copy_save(&job.copy, &result);
        break;
    case OSD_CARD_FREE:
        succeeded = count_free(&job.free, &result);
        break;
    default:
        break;
    }

    if (result > OSD_CARD_RESULT_LIMIT)
    {
        result = OSD_CARD_RESULT_LIMIT;
    }

    u32 word = (job_ticket & OSD_CARD_TICKET_MASK) | (result << OSD_CARD_RESULT_SHIFT);

    if (!succeeded)
    {
        word |= OSD_CARD_FAILED;
    }

    finished = word;
}

static void worker_thread(MAYBE_UNUSED void *argument)
{
    u32 idle_polls = 0;
    u32 port = 0;

    for (;;)
    {
        // Publish ownership before the RPC thread can cancel a queued job.
        int interrupt_state;
        iop_cpu_suspend_interrupts(&interrupt_state);
        const bool have_job = job_pending && !stopping;

        if (have_job)
        {
            job_running = true;
            job_pending = false;
        }

        iop_cpu_resume_interrupts(interrupt_state);

        if (have_job)
        {
            run_job();
            job_running = false;
            continue;
        }

        ++idle_polls;

        if (!stopping && idle_polls >= PRESENCE_POLLS)
        {
            idle_polls = 0;
            check_card(port);
            port ^= 1;
        }

        iop_delay_thread(IDLE_POLL_US);
    }
}

static bool sample_card(u32 *first, u32 *second)
{
    *first = presence;
    *second = finished;
    return true;
}

static bool accept_scan(const u32 *words, u32 size)
{
    const osd_card_scan_request *request = (const osd_card_scan_request *)words;

    if (size != sizeof(*request))
    {
        return false;
    }

    const u32 bytes = request->capacity * sizeof(osd_card_save_record);
    const bool fields_valid = request->port < CARD_PORTS && request->capacity <= OSD_CARD_SAVE_LIMIT;
    if (!fields_valid || !valid_destination(request->destination, bytes))
    {
        return false;
    }

    job.scan = *request;
    return true;
}

static bool accept_read(const u32 *words, u32 size)
{
    const osd_card_read_request *request = (const osd_card_read_request *)words;

    if (size != sizeof(*request))
    {
        return false;
    }

    const bool capacity_aligned = ALIGN_DOWN(request->capacity, SIF_DMA_ALIGNMENT) == request->capacity;
    const bool fields_valid = request->port < CARD_PORTS && capacity_aligned;
    if (!fields_valid || !valid_destination(request->destination, request->capacity))
    {
        return false;
    }

    job.read = *request;
    return true;
}

static bool accept_delete(const u32 *words, u32 size)
{
    const osd_card_delete_request *request = (const osd_card_delete_request *)words;

    if (size != sizeof(*request) || request->port >= CARD_PORTS || request->name[0] == '\0')
    {
        return false;
    }

    job.remove = *request;
    return true;
}

static bool accept_copy(const u32 *words, u32 size)
{
    const osd_card_copy_request *request = (const osd_card_copy_request *)words;

    if (size != sizeof(*request) || request->name[0] == '\0')
    {
        return false;
    }

    const bool ports_valid = request->source_port < CARD_PORTS && request->destination_port < CARD_PORTS;
    if (!ports_valid || request->source_port == request->destination_port)
    {
        return false;
    }

    job.copy = *request;
    return true;
}

static bool accept_free(const u32 *words, u32 size)
{
    const osd_card_free_request *request = (const osd_card_free_request *)words;

    if (size != sizeof(*request) || request->port >= CARD_PORTS)
    {
        return false;
    }

    job.free = *request;
    return true;
}

static u32 accept(int function, const u32 *words, u32 size)
{
    if (stopping || job_pending || job_running)
    {
        return 0;
    }

    bool accepted = false;

    switch (function)
    {
    case OSD_CARD_SCAN:
        accepted = accept_scan(words, size);
        break;
    case OSD_CARD_READ:
        accepted = accept_read(words, size);
        break;
    case OSD_CARD_DELETE:
        accepted = accept_delete(words, size);
        break;
    case OSD_CARD_COPY:
        accepted = accept_copy(words, size);
        break;
    case OSD_CARD_FREE:
        accepted = accept_free(words, size);
        break;
    default:
        break;
    }

    if (!accepted)
    {
        return 0;
    }

    last_ticket = last_ticket % OSD_CARD_TICKET_LIMIT + 1;
    job_function = function;
    job_ticket = last_ticket;
    job_pending = true;
    return last_ticket;
}

// Stopping ends the current request and refuses new ones without waiting: it
// answers 1 when OSDMC is idle, or OSD_CARD_STOP_BUSY while the worker
// finishes its card operation. Resuming answers 1.
static u32 stop(bool resume)
{
    if (resume)
    {
        stopping = false;
        return 1;
    }

    stopping = true;
    job_pending = false;

    if (job_running)
    {
        return OSD_CARD_STOP_BUSY;
    }

    return 1;
}

static u32 control_card(int function, const u32 *words, u32 size)
{
    switch (function)
    {
    case OSD_CARD_SCAN:
    case OSD_CARD_READ:
    case OSD_CARD_DELETE:
    case OSD_CARD_COPY:
    case OSD_CARD_FREE:
        return accept(function, words, size);
    case OSD_CARD_STOP:
        if (size != sizeof(u32))
        {
            return 0;
        }

        return stop(words[0] == 0);
    default:
        return 0;
    }
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    struct iop_thread_parameters parameters =
    {
        .attributes = IOP_THREAD_C,
        .entry = worker_thread,
        .stack_size = WORKER_STACK_SIZE,
        .priority = WORKER_PRIORITY,
    };

    const int thread = iop_create_thread(&parameters);

    if (thread < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    if (iop_start_thread(thread, nullptr) < 0)
    {
        iop_delete_thread(thread);
        return IOP_MODULE_NON_RESIDENT;
    }

    if (!osd_status_start(OSD_CARD_SERVICE, FEED_INTERVAL_US, sample_card, control_card))
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    return IOP_MODULE_RESIDENT;
}
