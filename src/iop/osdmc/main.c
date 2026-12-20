// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// OSDMC is part of the TealBios menu, not the original BIOS. It does OSDSYS's
// memory card work through MCMAN on its own thread, so the menu never waits on
// the card: it lists saves with their icon.sys, reads icon files, and reports
// card presence through the OSD status service.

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
    .version = 0x0100,
};

enum
{
    CARD_PORTS = 2,
    CARD_TYPE_PS2 = 2,
    OPEN_READ = 1,
    DIRECTORY_FIRST = 0,
    DIRECTORY_NEXT = 1,
    READ_CHUNK = 8192,
    ICON_SYSTEM_LIST_ICON = 260,
    ICON_NAME_SIZE = 64,
    IDLE_POLL_US = 10000,
    // Idle polls between presence checks. Ports alternate.
    PRESENCE_POLLS = 25,
    STOP_POLL_US = 1000,
    STOP_POLLS = 3000,
    FEED_INTERVAL_US = 16000,
    WORKER_STACK_SIZE = 4096,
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
} job_request;

static const char icon_system_magic[] = {'P', 'S', '2', 'D'};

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

static void read_icon_system(u32 port, const char *name)
{
    char path[OSD_CARD_PATH_SIZE];
    save_path(path, name, "icon.sys", sizeof("icon.sys"));
    const int descriptor = iop_mc_open((int)port, 0, path, OPEN_READ);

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
    const int descriptor = iop_mc_open((int)request->port, 0, path, OPEN_READ);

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

static u32 accept(int function, const u32 *words, u32 size)
{
    if (stopping || job_pending || job_running)
    {
        return 0;
    }

    bool accepted = false;

    if (function == OSD_CARD_SCAN)
    {
        accepted = accept_scan(words, size);
    }
    else
    {
        accepted = accept_read(words, size);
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

// Stopping ends the current request and refuses new ones; it answers 1 once
// OSDMC is idle, or 0 if a request is still running. Resuming answers 1.
static u32 stop(bool resume)
{
    if (resume)
    {
        stopping = false;
        return 1;
    }

    stopping = true;
    job_pending = false;

    for (u32 poll = 0; job_running && poll < STOP_POLLS; ++poll)
    {
        iop_delay_thread(STOP_POLL_US);
    }

    if (job_running)
    {
        return 0;
    }

    return 1;
}

static u32 control_card(int function, const u32 *words, u32 size)
{
    switch (function)
    {
    case OSD_CARD_SCAN:
    case OSD_CARD_READ:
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
