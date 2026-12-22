// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/bit.h>
#include <common/log.h>
#include <ee/hw/addresses.h>
#include <ee/hw/mmio.h>
#include <ee/shared/memory.h>
#include <ee/shared/sif.h>
#include <ipc/memory_card.h>

#include <ee/osdsys/memory_card_browser.hpp>
#include <ee/osdsys/accessibility.hpp>
#include <ee/osdsys/iop_module.hpp>
#include <ee/osdsys/strings.hpp>

// OSDMC writes scan results here. The CPU only reads it, uncached.
alignas(64) static osd_card_save_record scan_records[OSD_CARD_SAVE_LIMIT];

static float ReadFloat(const volatile u8 *data)
{
    union
    {
        u32 bits;
        float value;
    } number = {.bits = ReadU32(data)};

    return number.value;
}

constexpr u32 icon_model_magic = 0x00010000;

// icon.sys layout, as far as OSDSYS reads it.
constexpr char icon_system_magic[] = {'P', 'S', '2', 'D'};
constexpr u32 icon_system_title_line_break = 6;
constexpr u32 icon_system_light_directions = 80;
constexpr u32 icon_system_light_colors = 128;
constexpr u32 icon_system_ambient = 176;
constexpr u32 icon_system_title = 192;
constexpr u32 icon_system_list_icon = 260;
constexpr u32 icon_system_icon_name_size = 64;
// The list, copy and delete icon names end the part OSDSYS needs.
constexpr u32 icon_system_minimum_size = icon_system_list_icon + 3 * icon_system_icon_name_size;

static bool ParseIconModel(const volatile u8 *data, u32 size,
                    IconModelSummary& summary)
{
    constexpr u32 header_size = 20;
    constexpr u32 vertex_coordinate_size = 8;
    constexpr u32 texture_data_size = 8;
    constexpr u32 animation_header_size = 20;
    constexpr u32 frame_data_size = 8;
    constexpr u32 frame_key_size = 8;

    if (size < header_size || ReadU32(data) != icon_model_magic)
    {
        return false;
    }

    summary.m_animation_shapes = ReadU32(data + 4);
    summary.m_texture_type = ReadU32(data + 8);
    summary.m_vertex_count = ReadU32(data + 16);

    if (summary.m_animation_shapes == 0 || summary.m_animation_shapes > 0xffff)
    {
        return false;
    }

    if (summary.m_vertex_count == 0 || summary.m_vertex_count % 3 != 0)
    {
        return false;
    }

    const u32 vertex_size =
        vertex_coordinate_size * (summary.m_animation_shapes + 1)
        + texture_data_size;

    if (summary.m_vertex_count > (size - header_size) / vertex_size)
    {
        return false;
    }

    const volatile u8 *first_vertex = data + header_size;
    float minimum_x = (float)ReadS16(first_vertex) / 4096.0f;
    float maximum_x = minimum_x;
    float minimum_y = (float)ReadS16(first_vertex + 2) / 4096.0f;
    float maximum_y = minimum_y;
    float minimum_z = (float)ReadS16(first_vertex + 4) / 4096.0f;
    float maximum_z = minimum_z;

    for (u32 index = 0; index < summary.m_vertex_count; ++index)
    {
        const volatile u8 *vertex = data + header_size
                                  + index * vertex_size;

        for (u32 shape = 0; shape < summary.m_animation_shapes; ++shape)
        {
            const volatile u8 *position = vertex + shape * 8;
            const float x = (float)ReadS16(position) / 4096.0f;
            const float y = (float)ReadS16(position + 2) / 4096.0f;
            const float z = (float)ReadS16(position + 4) / 4096.0f;

            if (x < minimum_x)
            {
                minimum_x = x;
            }

            if (x > maximum_x)
            {
                maximum_x = x;
            }

            if (y < minimum_y)
            {
                minimum_y = y;
            }

            if (y > maximum_y)
            {
                maximum_y = y;
            }

            if (z < minimum_z)
            {
                minimum_z = z;
            }

            if (z > maximum_z)
            {
                maximum_z = z;
            }
        }
    }

    summary.m_center_x = (minimum_x + maximum_x) * 0.5f;
    summary.m_center_y = (minimum_y + maximum_y) * 0.5f;
    summary.m_center_z = (minimum_z + maximum_z) * 0.5f;
    float half_extent = (maximum_x - minimum_x) * 0.5f;
    const float half_height = (maximum_y - minimum_y) * 0.5f;
    const float half_depth = (maximum_z - minimum_z) * 0.5f;

    if (half_height > half_extent)
    {
        half_extent = half_height;
    }

    if (half_depth > half_extent)
    {
        half_extent = half_depth;
    }

    if (half_extent < 0.001f)
    {
        return false;
    }

    summary.m_inverse_half_extent = 1.0f / half_extent;

    u32 offset = header_size + summary.m_vertex_count * vertex_size;

    if (offset > size || size - offset < animation_header_size)
    {
        return false;
    }

    summary.m_animation_offset = offset;
    summary.m_frame_length = ReadU32(data + offset + 4);
    summary.m_animation_speed = ReadFloat(data + offset + 8);
    summary.m_frame_count = ReadU32(data + offset + 16);
    offset += animation_header_size;

    for (u32 frame = 0; frame < summary.m_frame_count; ++frame)
    {
        if (offset > size || size - offset < frame_data_size)
        {
            return false;
        }

        const u32 key_count = ReadU32(data + offset + 4);
        offset += frame_data_size;

        if (key_count > (size - offset) / frame_key_size)
        {
            return false;
        }

        offset += key_count * frame_key_size;
    }

    summary.m_texture_offset = offset;

    if (summary.m_texture_type <= icon_texture_raw_max)
    {
        return size - offset >= icon_texture_size;
    }

    if (summary.m_texture_type == icon_texture_compressed)
    {
        return size - offset >= sizeof(u32);
    }

    return false;
}

static bool DecodeIconTexture(const volatile u8 *data, u32 size,
                       const IconModelSummary& summary,
                       u16 *texture, u32& encoded_size)
{
    u32 offset = summary.m_texture_offset;

    if (offset > size)
    {
        return false;
    }

    if (summary.m_texture_type <= icon_texture_raw_max)
    {
        if (size - offset < icon_texture_size)
        {
            return false;
        }

        for (u32 pixel = 0; pixel < icon_texture_pixel_count; ++pixel)
        {
            texture[pixel] = ReadU16(data + offset + pixel * 2);
        }

        encoded_size = icon_texture_size;
        return true;
    }

    if (summary.m_texture_type != icon_texture_compressed || size - offset < sizeof(u32))
    {
        return false;
    }

    const u32 stream_start = offset;
    offset += sizeof(u32);
    u32 pixel = 0;

    while (pixel < icon_texture_pixel_count)
    {
        if (offset > size || size - offset < sizeof(u16))
        {
            return false;
        }

        const u16 command = ReadU16(data + offset);
        offset += sizeof(u16);

        // A command with the high byte set is a negated count of literal
        // pixels; otherwise it repeats the next pixel command times.
        if ((command & 0xff00) == 0xff00)
        {
            const u32 count = (0u - command) & 0xffff;

            if (count == 0 || count > icon_texture_pixel_count - pixel || count > (size - offset) / sizeof(u16))
            {
                return false;
            }

            for (u32 index = 0; index < count; ++index)
            {
                texture[pixel++] = ReadU16(data + offset);
                offset += sizeof(u16);
            }
        }
        else
        {
            const u32 count = command;

            if (count == 0 || count > icon_texture_pixel_count - pixel || offset > size || size - offset < sizeof(u16))
            {
                return false;
            }

            const u16 value = ReadU16(data + offset);
            offset += sizeof(u16);

            for (u32 index = 0; index < count; ++index)
            {
                texture[pixel++] = value;
            }
        }
    }

    encoded_size = offset - stream_start;
    return true;
}

// Icon files are read whole quadwords at a time.
static u32 IconBufferSize(u32 icon_size)
{
    return ALIGN_UP(icon_size, 64);
}

static void UnloadMemoryCardIcon(MemoryResource& memory_resource,
                          MemoryCardSave& save)
{
    if (save.m_texture != nullptr)
    {
        memory_resource.Deallocate(save.m_texture, icon_texture_size, 64);
        save.m_texture = nullptr;
    }

    if (save.m_model != nullptr)
    {
        memory_resource.Deallocate(save.m_model, IconBufferSize(save.m_icon_size), 64);
        save.m_model = nullptr;
    }

    save.m_summary = {};
}

u32 IconAnimationShape(const volatile u8 *model,
                       const IconModelSummary& summary, u32 frame_index)
{
    if (summary.m_frame_count == 0)
    {
        if (frame_index < summary.m_animation_shapes)
        {
            return frame_index;
        }

        return 0;
    }

    u32 offset = summary.m_animation_offset + 20;

    for (u32 frame = 0; frame < summary.m_frame_count; ++frame)
    {
        const u32 shape = ReadU32(model + offset);
        const u32 key_count = ReadU32(model + offset + 4);

        if (frame == frame_index)
        {
            if (shape < summary.m_animation_shapes)
            {
                return shape;
            }

            return 0;
        }

        offset += 8 + key_count * 8;
    }

    return 0;
}

// The length of text, which ends at a terminator or after limit characters.
static u32 TextLength(const char *text, u32 limit)
{
    u32 length = 0;

    while (length < limit && text[length] != '\0')
    {
        ++length;
    }

    return length;
}

// Fills a save from OSDMC's record of it.
static void BuildSave(const osd_card_save_record& record, MemoryCardSave& save)
{
    static_assert(sizeof(save.m_directory_name) == sizeof(record.directory) + 1);
    static_assert(sizeof(save.m_title) >= sizeof(save.m_directory_name));

    memcpy(save.m_directory_name, record.directory, sizeof(record.directory));
    save.m_directory_name[sizeof(record.directory)] = '\0';
    save.m_modified_minute = record.modified_minute;
    save.m_modified_hour = record.modified_hour;
    save.m_modified_day = record.modified_day;
    save.m_modified_month = record.modified_month;
    save.m_modified_year = record.modified_year;
    save.m_size_known = (record.flags & OSD_CARD_RECORD_SIZE_KNOWN) != 0;
    save.m_size_bytes = record.size_bytes;
    const auto& name = save.m_directory_name;
    log_debug("Memory card entry: %s", name);
    memcpy(save.m_title, name, sizeof(name));

    if ((record.flags & OSD_CARD_RECORD_ICON_SYSTEM) == 0)
    {
        return;
    }

    const u8 *icon_system = record.icon_system;

    if (icon_system[icon_system_title] != 0)
    {
        DecodeShiftJis(icon_system + icon_system_title, MemoryCardSave::encoded_title_bytes,
                       ReadU16(icon_system + icon_system_title_line_break), save.m_title,
                       sizeof(save.m_title));
    }

    log_debug("Save title: %s", save.m_title);

    if (record.icon_size == 0)
    {
        return;
    }

    static_assert(sizeof(save.m_icon_path) >= sizeof(record.directory) + icon_system_icon_name_size + 3);

    const auto *icon_name = reinterpret_cast<const char *>(icon_system + icon_system_list_icon);
    const u32 name_length = TextLength(name, sizeof(record.directory));
    const u32 icon_name_length = TextLength(icon_name, icon_system_icon_name_size);
    char *path = save.m_icon_path;
    path[0] = '/';
    memcpy(path + 1, name, name_length);
    path[name_length + 1] = '/';
    memcpy(path + name_length + 2, icon_name, icon_name_length);
    path[name_length + icon_name_length + 2] = '\0';
    save.m_icon_size = record.icon_size;
    save.m_icon_available = true;

    for (u32 light = 0; light < ARRAY_SIZE(save.m_light_directions); ++light)
    {
        for (u32 component = 0; component < ARRAY_SIZE(save.m_light_directions[0]); ++component)
        {
            save.m_light_directions[light][component] =
                ReadFloat(icon_system + icon_system_light_directions + light * 16 + component * 4);
            save.m_light_colors[light][component] =
                ReadFloat(icon_system + icon_system_light_colors + light * 16 + component * 4);
        }
    }

    for (u32 component = 0; component < ARRAY_SIZE(save.m_ambient); ++component)
    {
        save.m_ambient[component] = ReadFloat(icon_system + icon_system_ambient + component * 4);
    }
}

MemoryCardBrowser::MemoryCardBrowser(FreeListMemoryResource& memory_resource,
                                     ee_sif_command_context& sif)
  : m_memory_resource{memory_resource}
  , m_sif{sif}
  , m_card_saves{ DynamicArray<MemoryCardSave>{memory_resource},
                   DynamicArray<MemoryCardSave>{memory_resource} }
{
}

bool MemoryCardBrowser::Initialize(ee_sif_rpc_client& loadfile, u8* loadfile_buffer)
{
    if (m_initialized)
    {
        // Resuming after a boot that failed.
        u32 resumed = 0;

        if (!m_feed.Start(m_sif, OSD_CARD_SERVICE))
        {
            return false;
        }

        if (!m_feed.Call(m_sif, OSD_CARD_STOP, 0u, resumed))
        {
            return false;
        }

        m_stopping = false;
        m_stopped = false;
        return resumed == 1;
    }

    if (!EnsureSio2ManLoaded(m_sif, loadfile, loadfile_buffer))
    {
        return false;
    }

    if (!LoadIopModule(m_sif, loadfile, loadfile_buffer, "rom0:MCMAN"))
    {
        return false;
    }

    if (!LoadIopModule(m_sif, loadfile, loadfile_buffer, "rom0:OSDMC"))
    {
        return false;
    }

    if (!m_feed.Start(m_sif, OSD_CARD_SERVICE))
    {
        log_warning("OSDMC status registration failed");
        return false;
    }

    m_initialized = true;
    m_scan_wanted[0] = true;
    m_scan_wanted[1] = true;
    return true;
}

void MemoryCardBrowser::BeginStop()
{
    m_stopping = true;
}

bool MemoryCardBrowser::PollStop()
{
    if (!m_initialized || m_stopped)
    {
        return true;
    }

    m_stopping = true;
    u32 answer = 0;

    if (!m_feed.Call(m_sif, OSD_CARD_STOP, 1u, answer))
    {
        return false;
    }

    if (answer != 1)
    {
        return false;
    }

    // A stopped request never finishes; read it again after resuming.
    if (m_job == CardJob::Scan)
    {
        m_scan_wanted[m_job_port] = true;
    }

    FreeJobBuffer();
    m_job = CardJob::None;
    m_stopped = true;
    return true;
}

bool MemoryCardBrowser::Stop()
{
    if (!m_initialized)
    {
        return true;
    }

    if (!PollStop())
    {
        log_error("OSDMC did not stop");
        return false;
    }

    return m_feed.Stop(m_sif);
}

void MemoryCardBrowser::ReadFeed()
{
    u32 presence;
    u32 finished;

    if (!m_feed.Read(presence, finished))
    {
        return;
    }

    for (u32 port = 0; port < 2; ++port)
    {
        const bool present = (presence & (1u << port)) != 0;

        if (present == m_present[port])
        {
            continue;
        }

        m_present[port] = present;

        // A scan of this port reports the card it found.
        if (m_job == CardJob::Scan && m_job_port == port)
        {
            continue;
        }

        // A card was inserted or removed: read the slot again before showing it.
        Rescan(port);
    }

    if (m_job == CardJob::None || (finished & OSD_CARD_TICKET_MASK) != m_job_ticket)
    {
        return;
    }

    const CardJob job = m_job;
    m_job = CardJob::None;
    const u32 result = finished >> OSD_CARD_RESULT_SHIFT;
    const bool failed = (finished & OSD_CARD_FAILED) != 0;

    switch (job)
    {
    case CardJob::Scan:
        FinishScan(result, failed);
        break;
    case CardJob::Icon:
        FinishIconRead(result, failed);
        break;
    case CardJob::Action:
        FinishAction(result, failed);
        break;
    case CardJob::Free:
        m_free_known[m_job_port] = !failed;
        m_free_kilobytes[m_job_port] = result;
        break;
    default:
        break;
    }
}

void MemoryCardBrowser::StartJob()
{
    if (!m_initialized || m_stopping || m_job != CardJob::None)
    {
        return;
    }

    if (m_action_pending)
    {
        StartActionJob();
        return;
    }

    // The slot on screen goes first.
    for (u32 order = 0; order < 2; ++order)
    {
        const u32 port = m_port ^ order;

        if (m_scan_wanted[port])
        {
            StartScan(port);
            return;
        }
    }

    for (u32 order = 0; order < 2; ++order)
    {
        const u32 port = m_port ^ order;

        if (m_free_wanted[port] && m_present[port])
        {
            StartFreeCount(port);
            return;
        }
    }

    if (m_icon_request != nullptr)
    {
        StartIconRead(*m_icon_request);
    }
}

void MemoryCardBrowser::StartScan(u32 port)
{
    const osd_card_scan_request request =
    {
        .port = port,
        .destination = static_cast<u32>(reinterpret_cast<uptr>(scan_records)),
        .capacity = OSD_CARD_SAVE_LIMIT,
        .reserved = 0,
    };

    u32 ticket = 0;

    if (!m_feed.Call(m_sif, OSD_CARD_SCAN, &request, sizeof(request), ticket))
    {
        return;
    }

    // A refused request is sent again next frame.
    if (ticket == 0)
    {
        return;
    }

    m_scan_wanted[port] = false;
    m_job = CardJob::Scan;
    m_job_port = port;
    m_job_ticket = ticket;
}

void MemoryCardBrowser::StartActionJob()
{
    u32 ticket = 0;
    bool called = false;

    if (m_action == SaveAction::Delete)
    {
        osd_card_delete_request request{};
        request.port = m_action_port;
        memcpy(request.name, m_action_name, sizeof(request.name));
        called = m_feed.Call(m_sif, OSD_CARD_DELETE, &request, sizeof(request), ticket);
    }
    else
    {
        osd_card_copy_request request{};
        request.source_port = m_action_port;
        request.destination_port = m_action_port ^ 1;
        memcpy(request.name, m_action_name, sizeof(request.name));
        called = m_feed.Call(m_sif, OSD_CARD_COPY, &request, sizeof(request), ticket);
    }

    // A refused request is sent again next frame.
    if (!called || ticket == 0)
    {
        return;
    }

    m_action_pending = false;
    m_job = CardJob::Action;
    m_job_port = m_action_port;
    m_job_ticket = ticket;
}

void MemoryCardBrowser::StartFreeCount(u32 port)
{
    osd_card_free_request request{};
    request.port = port;
    u32 ticket = 0;

    if (!m_feed.Call(m_sif, OSD_CARD_FREE, &request, sizeof(request), ticket) || ticket == 0)
    {
        return;
    }

    m_free_wanted[port] = false;
    m_job = CardJob::Free;
    m_job_port = port;
    m_job_ticket = ticket;
}

void MemoryCardBrowser::Rescan(u32 port)
{
    if (port == m_port)
    {
        UnloadSelectedIcon();
        m_icon_request = nullptr;
        m_icon_load_pending = false;
        m_icon_transition = 0.0f;
    }

    m_scanned[port] = false;
    m_scan_wanted[port] = true;
    m_free_known[port] = false;
}

void MemoryCardBrowser::FinishAction(u32 result, bool failed)
{
    m_action_state = SaveActionState::Succeeded;
    m_action_error = 0;

    if (failed)
    {
        m_action_state = SaveActionState::Failed;
        m_action_error = result;
    }

    // A failed copy removes what it wrote, but a failed delete may have
    // removed some files.
    u32 changed_port = m_action_port;

    if (m_action == SaveAction::Copy)
    {
        changed_port = m_action_port ^ 1;
    }

    if (failed && m_action == SaveAction::Copy)
    {
        return;
    }

    if (changed_port == m_port)
    {
        m_rescan_on_clear = true;
    }
    else
    {
        Rescan(changed_port);
    }
}

bool MemoryCardBrowser::StartAction(SaveAction action)
{
    if (!HasSaves() || m_action_pending || m_action_state == SaveActionState::Working)
    {
        return false;
    }

    const MemoryCardSave& save = Saves()[m_selection];
    memcpy(m_action_name, save.m_directory_name, sizeof(m_action_name));
    m_action = action;
    m_action_port = m_port;
    m_action_error = 0;
    m_action_state = SaveActionState::Working;
    m_action_pending = true;
    return true;
}

SaveActionState MemoryCardBrowser::ActionState() const
{
    return m_action_state;
}

u32 MemoryCardBrowser::ActionError() const
{
    return m_action_error;
}

void MemoryCardBrowser::ClearAction()
{
    if (m_action_state == SaveActionState::Working)
    {
        return;
    }

    m_action_state = SaveActionState::Idle;

    if (m_rescan_on_clear)
    {
        m_rescan_on_clear = false;
        Rescan(m_port);
    }
}

bool MemoryCardBrowser::FreeSpaceKnown(u32 port) const
{
    return m_free_known[port];
}

u32 MemoryCardBrowser::FreeKilobytes(u32 port) const
{
    return m_free_kilobytes[port];
}

void MemoryCardBrowser::StartIconRead(MemoryCardSave& save)
{
    if (save.m_model != nullptr || !save.m_icon_available || save.m_icon_load_failed)
    {
        m_icon_request = nullptr;
        return;
    }

    const u32 buffer_size = IconBufferSize(save.m_icon_size);
    osd_card_read_request request =
    {
        .port = m_port,
        .destination = 0,
        .capacity = buffer_size,
        .reserved = 0,
        .path = {},
    };

    const u32 path_length = TextLength(save.m_icon_path, sizeof(save.m_icon_path));
    const bool path_fits = path_length < sizeof(request.path);
    const bool memory_fits = buffer_size + icon_texture_size <= m_memory_resource.Available();
    if (!path_fits || !memory_fits)
    {
        log_warning("selected icon cannot be read");
        save.m_icon_load_failed = true;
        m_icon_request = nullptr;
        return;
    }

    memcpy(request.path, save.m_icon_path, path_length);
    u8* buffer = static_cast<u8*>(m_memory_resource.Allocate(buffer_size, 64));
    request.destination = static_cast<u32>(reinterpret_cast<uptr>(buffer));
    // Write back dirty lines first so they cannot land on the file later.
    ee_sif_writeback_data_cache();
    u32 ticket = 0;

    const bool called = m_feed.Call(m_sif, OSD_CARD_READ, &request, sizeof(request), ticket);

    if (!called || ticket == 0)
    {
        m_memory_resource.Deallocate(buffer, buffer_size, 64);
        return;
    }

    m_job = CardJob::Icon;
    m_job_port = m_port;
    m_job_ticket = ticket;
    m_job_save = &save;
    m_job_buffer = buffer;
    m_job_buffer_size = buffer_size;
}

void MemoryCardBrowser::FreeJobBuffer()
{
    if (m_job_buffer != nullptr)
    {
        m_memory_resource.Deallocate(m_job_buffer, m_job_buffer_size, 64);
    }

    m_job_buffer = nullptr;
    m_job_save = nullptr;
}

void MemoryCardBrowser::FinishScan(u32 count, bool failed)
{
    const u32 port = m_job_port;
    auto& saves = m_card_saves[port];

    for (auto* save = saves.Begin(); save != saves.End(); ++save)
    {
        UnloadMemoryCardIcon(m_memory_resource, *save);
    }

    saves.Clear();

    if (failed)
    {
        log_warning("memory card scan failed");
    }
    else
    {
        // Read the records only after the feed that reported them.
        ee_sync();
        const auto* records = static_cast<const osd_card_save_record*>(ee_uncached(scan_records));

        for (u32 index = 0; index < count && index < OSD_CARD_SAVE_LIMIT; ++index)
        {
            BuildSave(records[index], saves.EmplaceBack());
        }
    }

    m_scanned[port] = true;
    m_free_wanted[port] = !failed;

    if (port != m_port)
    {
        return;
    }

    m_icon_request = nullptr;
    m_icon_transition = 0.0f;

    if (m_selection >= saves.Size())
    {
        m_selection = 0;
        m_menu_position = 0.0f;
    }

    m_icon_selection = m_selection;
    m_icon_load_delay = 8;
    m_icon_load_pending = m_open && HasSaves();
}

void MemoryCardBrowser::FinishIconRead(u32 bytes, bool failed)
{
    MemoryCardSave& save = *m_job_save;
    const bool wanted = &save == m_icon_request;

    if (!wanted)
    {
        FreeJobBuffer();
        return;
    }

    m_icon_request = nullptr;

    if (failed || bytes != save.m_icon_size)
    {
        log_warning("selected icon read failed");
        save.m_icon_load_failed = true;
        FreeJobBuffer();
        return;
    }

    const volatile u8 *icon_data = static_cast<const volatile u8 *>(ee_uncached(m_job_buffer));
    IconModelSummary summary{};

    if (!ParseIconModel(icon_data, save.m_icon_size, summary))
    {
        log_warning("selected icon is invalid");
        save.m_icon_load_failed = true;
        FreeJobBuffer();
        return;
    }

    u16 *texture = static_cast<u16 *>(m_memory_resource.Allocate(icon_texture_size, 64));
    u32 encoded_size = 0;

    if (!DecodeIconTexture(icon_data, save.m_icon_size, summary, texture, encoded_size))
    {
        log_warning("selected icon texture decode failed");
        save.m_icon_load_failed = true;
        m_memory_resource.Deallocate(texture, icon_texture_size, 64);
        FreeJobBuffer();
        return;
    }

    save.m_model = m_job_buffer;
    save.m_texture = texture;
    save.m_summary = summary;
    m_job_buffer = nullptr;
    m_job_save = nullptr;
    log_debug("selected icon loaded");
}

void MemoryCardBrowser::Open()
{
    m_open = true;
    m_slot_slide = 0.0f;
    u32 port = 0;

    // Open on slot 1 unless only slot 2 holds a card.
    if (!m_present[0] && m_present[1])
    {
        port = 1;
    }

    ShowSlot(port);
}

void MemoryCardBrowser::Close()
{
    m_open = false;
    UnloadSelectedIcon();
    m_icon_transition = 0.0f;
    m_icon_load_pending = false;
    m_icon_load_delay = 0;
    m_icon_request = nullptr;
}

bool MemoryCardBrowser::SwitchSlot(int direction)
{
    u32 port = 1;
    float slide = 1.0f;

    if (direction < 0)
    {
        port = 0;
        slide = -1.0f;
    }

    if (port == m_port)
    {
        return false;
    }

    UnloadSelectedIcon();
    ShowSlot(port);
    m_slot_slide = slide;
    return true;
}

// Shows a slot's saves, keeping the selection when the slot stays the same.
void MemoryCardBrowser::ShowSlot(u32 port)
{
    if (port != m_port)
    {
        m_selection = 0;
        m_menu_position = 0.0f;
    }

    m_port = port;
    m_preview = {};
    m_icon_selection = m_selection;
    m_icon_transition = 0.0f;
    m_marquee_time = 0.0f;
    m_icon_request = nullptr;
    m_icon_load_pending = false;

    // An unread slot shows "Reading..." until its scan finishes.
    if (!m_scanned[port])
    {
        return;
    }

    m_icon_load_delay = 8;
    m_icon_load_pending = HasSaves();
}

void MemoryCardBrowser::UnloadSelectedIcon()
{
    if (HasSaves())
    {
        UnloadMemoryCardIcon(m_memory_resource, Saves()[m_icon_selection]);
    }
}

int MemoryCardBrowser::MoveSelection(int direction)
{
    if (direction < 0 && m_selection > 0)
    {
        --m_selection;
    }
    else if (direction > 0 && m_selection + 1 < Saves().Size())
    {
        ++m_selection;
    }
    else
    {
        return 0;
    }

    m_marquee_time = 0.0f;
    m_icon_load_pending = false;
    m_icon_request = nullptr;
    return direction;
}

void MemoryCardBrowser::Update()
{
    ReadFeed();
    m_slot_slide *= 0.8f;

    if (m_slot_slide > -0.01f && m_slot_slide < 0.01f)
    {
        m_slot_slide = 0.0f;
    }

    if (m_icon_load_pending)
    {
        if (m_icon_load_delay != 0)
        {
            --m_icon_load_delay;
        }
        else
        {
            m_icon_request = &Saves()[m_selection];
            m_icon_load_pending = false;
        }
    }

    StartJob();

    if (m_open && HasSaves() && m_icon_selection != m_selection)
    {
        m_icon_transition -= 0.10f;

        if (m_icon_transition <= 0.001f)
        {
            m_icon_transition = 0.0f;
            UnloadMemoryCardIcon(
                m_memory_resource,
                Saves()[m_icon_selection]);
            m_icon_selection = m_selection;
            m_preview = {};
            m_animation_time = 0.0f;
            m_icon_load_delay = 8;
            m_icon_load_pending = true;
        }
    }
    else if (m_open && HasSaves() && Saves()[m_icon_selection].m_model != nullptr)
    {
        m_icon_transition += 0.10f;

        if (m_icon_transition > 1.0f)
        {
            m_icon_transition = 1.0f;
        }
    }

    const float memory_card_menu_distance =
        static_cast<float>(m_selection)
        - m_menu_position;

    if (memory_card_menu_distance > -0.001f && memory_card_menu_distance < 0.001f)
    {
        m_menu_position =
            static_cast<float>(m_selection);
    }
    else
    {
        m_menu_position = OsdApproach(m_menu_position, static_cast<float>(m_selection), 0.14f);
    }
}

static float PreviewStickAxis(float axis)
{
    constexpr float dead_zone = 0.16f;

    if (axis > dead_zone)
    {
        return (axis - dead_zone) / (1.0f - dead_zone);
    }

    if (axis < -dead_zone)
    {
        return (axis + dead_zone) / (1.0f - dead_zone);
    }

    return 0.0f;
}

void MemoryCardBrowser::UpdatePreview(float idle_yaw, float stick_x, float stick_y,
                                      int zoom_direction)
{
    // The icon rests facing forward under reduced motion.
    if (OsdReducedMotion())
    {
        idle_yaw = 0.0f;
    }

    if (!m_open || !HasSaves() || m_icon_selection != m_selection)
    {
        return;
    }

    if (Saves()[m_icon_selection].m_model == nullptr)
    {
        return;
    }

    constexpr float full_turn = 6.283185307f;
    stick_x = PreviewStickAxis(stick_x);
    stick_y = PreviewStickAxis(stick_y);

    if (stick_x != 0.0f || stick_y != 0.0f || zoom_direction != 0)
    {
        if (!m_preview.m_active)
        {
            m_preview.m_yaw = idle_yaw;
            m_preview.m_pitch = default_icon_pitch;
            m_preview.m_active = true;
        }

        m_preview.m_idle_frames = 120;
        m_preview.m_returning = false;
        m_preview.m_yaw += stick_x * 0.052f;
        m_preview.m_pitch += stick_y * 0.042f;
        m_preview.m_zoom += zoom_direction * 0.018f;

        if (m_preview.m_pitch > 1.2f)
        {
            m_preview.m_pitch = 1.2f;
        }
        else if (m_preview.m_pitch < -1.2f)
        {
            m_preview.m_pitch = -1.2f;
        }

        if (m_preview.m_zoom > 1.55f)
        {
            m_preview.m_zoom = 1.55f;
        }
        else if (m_preview.m_zoom < 0.65f)
        {
            m_preview.m_zoom = 0.65f;
        }
    }
    else if (!m_preview.m_active || m_preview.m_idle_frames != 0)
    {
        if (m_preview.m_active)
        {
            --m_preview.m_idle_frames;
        }

        return;
    }
    else
    {
        if (!m_preview.m_returning)
        {
            float offset = m_preview.m_yaw - idle_yaw;

            if (offset > full_turn * 0.5f)
            {
                offset -= full_turn;
            }
            else if (offset < -full_turn * 0.5f)
            {
                offset += full_turn;
            }

            m_preview.m_return_yaw_offset = offset;
            m_preview.m_returning = true;
        }

        // Decay the offset from the moving idle pose so the spin resumes smoothly.
        constexpr float settle_rate = 0.075f;
        m_preview.m_return_yaw_offset *= 1.0f - settle_rate;
        m_preview.m_yaw = idle_yaw + m_preview.m_return_yaw_offset;
        const float pitch_delta = default_icon_pitch - m_preview.m_pitch;
        const float zoom_delta = 1.0f - m_preview.m_zoom;
        m_preview.m_pitch += pitch_delta * settle_rate;
        m_preview.m_zoom += zoom_delta * settle_rate;

        const float yaw_offset = m_preview.m_return_yaw_offset;

        if (yaw_offset * yaw_offset + pitch_delta * pitch_delta + zoom_delta * zoom_delta < 0.0001f)
        {
            m_preview = {};
            return;
        }
    }

    if (m_preview.m_yaw >= full_turn)
    {
        m_preview.m_yaw -= full_turn;
    }
    else if (m_preview.m_yaw < 0.0f)
    {
        m_preview.m_yaw += full_turn;
    }
}

void MemoryCardBrowser::AdvanceAnimation()
{
    // Under reduced motion icons hold their pose and long titles stay at
    // their start; Details shows the whole title.
    if (OsdReducedMotion())
    {
        return;
    }

    m_animation_time += 1.0f / 60.0f;

    if (m_animation_time >= 600.0f)
    {
        m_animation_time -= 600.0f;
    }

    if (m_open)
    {
        m_marquee_time += 1.0f / 60.0f;
    }
}

bool MemoryCardBrowser::HasSaves() const
{
    return Saves().Size() != 0;
}

DynamicArray<MemoryCardSave>& MemoryCardBrowser::Saves()
{
    return m_card_saves[m_port];
}

const DynamicArray<MemoryCardSave>& MemoryCardBrowser::Saves() const
{
    return m_card_saves[m_port];
}

u32 MemoryCardBrowser::Slot() const
{
    return m_port;
}

MemoryCardSlotState MemoryCardBrowser::SlotState() const
{
    if (!m_scanned[m_port])
    {
        return MemoryCardSlotState::Reading;
    }

    if (!m_present[m_port])
    {
        return MemoryCardSlotState::NoCard;
    }

    if (!HasSaves())
    {
        return MemoryCardSlotState::Empty;
    }

    return MemoryCardSlotState::Saves;
}

bool MemoryCardBrowser::IsOpen() const
{
    return m_open;
}

bool MemoryCardBrowser::IsCardPresent(u32 port) const
{
    return port < 2 && m_present[port];
}
