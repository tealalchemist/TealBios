// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/log.h>
#include <ee/hw/addresses.h>
#include <ipc/memory_card.h>

#include <ee/osdsys/memory_card_browser.hpp>
#include <ee/osdsys/iop_module.hpp>
#include <ee/osdsys/strings.hpp>

alignas(64) static u8 memory_card_request_buffer[EE_MEMORY_CARD_REQUEST_SIZE];
alignas(64) static u8 memory_card_result_buffer[EE_MEMORY_CARD_RESULT_SIZE];
alignas(64) static u8 memory_card_end_parameter[
    EE_MEMORY_CARD_END_PARAMETER_SIZE];
alignas(64) static u8 memory_card_directory_request[
    EE_MEMORY_CARD_DIRECTORY_REQUEST_SIZE];
constexpr s32 memory_card_directory_batch_size = 16;
alignas(64) static u8 memory_card_directory_entries[
    EE_MEMORY_CARD_DIRECTORY_ENTRY_SIZE * memory_card_directory_batch_size];
alignas(64) static u8 memory_card_icon_entry[
    EE_MEMORY_CARD_DIRECTORY_ENTRY_SIZE];
alignas(64) static u8 memory_card_icon_system[1024];
// Presence checks keep their own buffers, so they never touch a request the
// browser has in flight.
alignas(64) static u8 presence_request_buffer[EE_MEMORY_CARD_REQUEST_SIZE];
alignas(64) static u8 presence_result_buffer[EE_MEMORY_CARD_RESULT_SIZE];
alignas(64) static u8 presence_end_parameter[EE_MEMORY_CARD_END_PARAMETER_SIZE];
// Frames between checks. Ports alternate, so each is checked every two intervals.
constexpr u32 presence_interval_frames = 30;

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
        memory_resource.Deallocate(save.m_model, save.m_icon_size, 64);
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

void MemoryCardBrowser::ResetIconLoader()
{
    const bool requested_load_failed =
        m_loader.m_active_save == m_loader.m_requested_save;

    if (m_loader.m_model != nullptr && m_loader.m_active_save != nullptr)
    {
        m_memory_resource.Deallocate(
            m_loader.m_model, m_loader.m_active_save->m_icon_size, 64);
    }

    m_loader.m_model = nullptr;
    m_loader.m_active_save = nullptr;
    m_loader.m_state = MemoryCardIconLoadState::Idle;

    if (requested_load_failed)
    {
        m_loader.m_requested_save = nullptr;
    }
}

bool MemoryCardBrowser::BeginIconLoad(MemoryCardSave& save)
{

    if (save.m_model != nullptr && save.m_texture != nullptr)
    {
        return true;
    }

    if (!save.m_icon_available || save.m_icon_load_failed)
    {
        return false;
    }

    if (save.m_icon_size + icon_texture_size > m_memory_resource.Available())
    {
        log_warning("selected icon does not fit in memory");
        save.m_icon_load_failed = true;
        return false;
    }

    m_loader.m_active_save = &save;
    m_loader.m_model = static_cast<u8 *>(
        m_memory_resource.Allocate(save.m_icon_size, 64));
    m_loader.m_descriptor = -1;
    m_loader.m_bytes_read = -1;
    bool succeeded = ee_memory_card_open_async(
        &m_sif, &m_client, memory_card_directory_request,
        memory_card_result_buffer, save.m_icon_path, static_cast<s32>(m_port), 0, 1,
        &m_loader.m_operation, 1000000);

    if (!succeeded)
    {
        log_warning("selected icon open failed");
        save.m_icon_load_failed = true;
        ResetIconLoader();
        return false;
    }

    m_loader.m_state = MemoryCardIconLoadState::Opening;
    return true;
}

bool MemoryCardBrowser::FinishIconLoad()
{
    MemoryCardSave& save = *m_loader.m_active_save;
    const volatile u8 *icon_data = static_cast<const volatile u8 *>(ee_uncached(m_loader.m_model));
    IconModelSummary summary{};

    if (!ParseIconModel(icon_data, save.m_icon_size, summary))
    {
        log_warning("selected icon is invalid");
        save.m_icon_load_failed = true;
        ResetIconLoader();
        return false;
    }

    u16 *texture = static_cast<u16 *>(
        m_memory_resource.Allocate(icon_texture_size, 64));
    u32 encoded_size = 0;

    if (!DecodeIconTexture(icon_data, save.m_icon_size, summary, texture, encoded_size))
    {
        log_warning("selected icon texture decode failed");
        save.m_icon_load_failed = true;
        m_memory_resource.Deallocate(texture, icon_texture_size, 64);
        ResetIconLoader();
        return false;
    }

    save.m_model = m_loader.m_model;
    save.m_texture = texture;
    save.m_summary = summary;
    m_loader.m_model = nullptr;
    m_loader.m_active_save = nullptr;
    m_loader.m_state = MemoryCardIconLoadState::Idle;
    log_debug("selected icon loaded");
    return true;
}

void MemoryCardBrowser::UpdateIconLoader()
{
    if (m_loader.m_state == MemoryCardIconLoadState::Idle)
    {
        // The presence check shares the RPC client; start once it is done.
        if (m_presence.m_operation.active)
        {
            return;
        }

        if (m_loader.m_requested_save != nullptr && m_loader.m_requested_save->m_model == nullptr)
        {
            if (!BeginIconLoad(*m_loader.m_requested_save))
            {
                m_loader.m_requested_save = nullptr;
            }
        }

        return;
    }

    s32 result = -1;
    const ee_memory_card_async_status status = ee_memory_card_poll(
        &m_sif, &m_loader.m_operation, &result);

    if (status == EE_MEMORY_CARD_ASYNC_PENDING)
    {
        return;
    }

    if (status == EE_MEMORY_CARD_ASYNC_ERROR)
    {
        log_warning("selected icon RPC failed");

        if (m_loader.m_active_save != nullptr)
        {
            m_loader.m_active_save->m_icon_load_failed = true;
        }

        ResetIconLoader();
        return;
    }

    if (m_loader.m_state == MemoryCardIconLoadState::Opening)
    {
        m_loader.m_descriptor = result;

        if (result < 0)
        {
            log_warning("selected icon open failed");
            m_loader.m_active_save->m_icon_load_failed = true;
            ResetIconLoader();
            return;
        }

        if (m_loader.m_active_save != m_loader.m_requested_save)
        {
            bool succeeded = ee_memory_card_close_async(
                &m_sif, &m_client, memory_card_request_buffer,
                memory_card_result_buffer, m_loader.m_descriptor, &m_loader.m_operation, 1000000);

            if (!succeeded)
            {
                ResetIconLoader();
                return;
            }

            m_loader.m_state = MemoryCardIconLoadState::Closing;
            return;
        }

        bool succeeded = ee_memory_card_read_async(
            &m_sif, &m_client, memory_card_request_buffer,
            memory_card_result_buffer, memory_card_end_parameter, m_loader.m_descriptor,
            m_loader.m_model, m_loader.m_active_save->m_icon_size, &m_loader.m_operation, 1000000);

        if (!succeeded)
        {
            ResetIconLoader();
            return;
        }

        m_loader.m_state = MemoryCardIconLoadState::Reading;
        return;
    }

    if (m_loader.m_state == MemoryCardIconLoadState::Reading)
    {
        m_loader.m_bytes_read = result;
        bool succeeded = ee_memory_card_close_async(
            &m_sif, &m_client, memory_card_request_buffer,
            memory_card_result_buffer, m_loader.m_descriptor, &m_loader.m_operation, 1000000);

        if (!succeeded)
        {
            ResetIconLoader();
            return;
        }

        m_loader.m_state = MemoryCardIconLoadState::Closing;
        return;
    }

    const bool same_save = m_loader.m_active_save == m_loader.m_requested_save;

    if (same_save && m_loader.m_bytes_read == (s32)m_loader.m_active_save->m_icon_size)
    {
        FinishIconLoad();
    }
    else
    {
        if (m_loader.m_bytes_read >= 0 && m_loader.m_active_save == m_loader.m_requested_save)
        {
            log_warning("selected icon read failed");
            m_loader.m_active_save->m_icon_load_failed = true;
        }

        ResetIconLoader();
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
    if (!EnsureSio2ManLoaded(m_sif, loadfile, loadfile_buffer))
    {
        return false;
    }

    if (!LoadIopModule(m_sif, loadfile, loadfile_buffer, "rom0:MCMAN"))
    {
        return false;
    }

    if (!LoadIopModule(m_sif, loadfile, loadfile_buffer, "rom0:MCSERV"))
    {
        return false;
    }

    ee_memory_card_versions memory_card_versions{};
    ee_memory_card_initialize_stage memory_card_stage =
        EE_MEMORY_CARD_INITIALIZE_OK;
    const bool memory_card_initialized = ee_memory_card_initialize(
            &m_sif, &m_client,
            memory_card_request_buffer, memory_card_result_buffer,
            &memory_card_versions, &memory_card_stage, 1000000);

    if (memory_card_initialized)
    {
        log_debug("memory card RPC initialized");
        m_initialized = true;
        Scan(0);
        return true;
    }

    switch (memory_card_stage)
    {
    case EE_MEMORY_CARD_INITIALIZE_BIND:
        log_warning("MCSERV bind failed");
        break;
    case EE_MEMORY_CARD_INITIALIZE_COMMAND_10:
        log_warning("MCSERV command 10 failed");
        break;
    case EE_MEMORY_CARD_INITIALIZE_COMMAND_7A:
        log_warning("MCSERV command 7a failed");
        break;
    case EE_MEMORY_CARD_INITIALIZE_VERSION_QUERY:
        log_warning("MCSERV version query failed");
        break;
    case EE_MEMORY_CARD_INITIALIZE_LEGACY_COMMAND:
        log_warning("legacy MCSERV init failed");
        break;
    default:
        log_warning("MCSERV returned an error");
        break;
    }

    return false;
}

void MemoryCardBrowser::Scan(u32 port)
{
    auto& saves = m_card_saves[port];

    for (auto* save = saves.Begin(); save != saves.End(); ++save)
    {
        UnloadMemoryCardIcon(m_memory_resource, *save);
    }

    saves.Clear();
    m_scanned[port] = true;
    bool succeeded;
    s32 card_type = 0;
    s32 free_clusters = 0;
    s32 card_result = 0;
    succeeded = ee_memory_card_get_info(
        &m_sif, &m_client, memory_card_request_buffer,
        memory_card_result_buffer, memory_card_end_parameter, static_cast<s32>(port), 0,
        &card_type, &free_clusters, &card_result, 1000000);

    if (succeeded)
    {
        m_presence.m_present[port] = card_type == EE_MEMORY_CARD_TYPE_PS2;

        if (card_type == EE_MEMORY_CARD_TYPE_PS2)
        {
            log_debug("PS2 card detected");
        }
        else
        {
            log_debug("PS2 card not detected");
        }

        if (card_result == -2)
        {
            log_debug("card is unformatted");
        }
        else if (card_result >= -1)
        {
            log_debug("card is formatted");
        }
        else
        {
            log_warning("card access error");
        }
    }
    else
    {
        log_warning("card info RPC failed");
    }

    if (!succeeded || card_type != EE_MEMORY_CARD_TYPE_PS2)
    {
        return;
    }

    // Finish the root search before issuing any per-save path queries.
    for (s32 mode = 0;; mode = 1)
    {
        s32 entry_count = 0;
        succeeded = ee_memory_card_get_directory(
            &m_sif, &m_client, memory_card_directory_request,
            memory_card_result_buffer, "/*", static_cast<s32>(port), 0, mode,
            memory_card_directory_batch_size,
            memory_card_directory_entries, &entry_count, 10000000);

        if (!succeeded || entry_count < 0 || entry_count > memory_card_directory_batch_size)
        {
            log_warning("memory card directory query failed");
            break;
        }

        const volatile u8 *entries = static_cast<const volatile u8 *>(ee_uncached(memory_card_directory_entries));

        for (s32 index = 0; index < entry_count; ++index)
        {
            const volatile u8* record = entries + index * EE_MEMORY_CARD_DIRECTORY_ENTRY_SIZE;
            auto& save = saves.EmplaceBack();
            save.m_modified_minute = record[10];
            save.m_modified_hour = record[11];
            save.m_modified_day = record[12];
            save.m_modified_month = record[13];
            save.m_modified_year = ReadU16(record + 14);
            save.m_size_known = (ReadU16(record + 20) & MC_ATTRIBUTE_DIRECTORY) == 0;
            save.m_size_bytes = ReadU32(record + 16);

            for (u32 character = 0; character < EE_MEMORY_CARD_DIRECTORY_ENTRY_NAME_SIZE; ++character)
            {
                save.m_directory_name[character] = static_cast<char>(entries[
                    index * EE_MEMORY_CARD_DIRECTORY_ENTRY_SIZE
                    + EE_MEMORY_CARD_DIRECTORY_ENTRY_NAME_OFFSET + character]);
            }
        }

        if (entry_count < memory_card_directory_batch_size)
        {
            break;
        }
    }

    for (auto* entry = saves.Begin(); entry != saves.End(); ++entry)
    {
        auto& save = *entry;
        const auto& name = save.m_directory_name;
        log_debug("Memory card entry: %s", name);

        for (u32 character = 0; character < sizeof(save.m_title); ++character)
        {
            if (character < sizeof(name))
            {
                save.m_title[character] = name[character];
            }
            else
            {
                save.m_title[character] = '\0';
            }

            if (save.m_title[character] == '\0')
            {
                break;
            }
        }

        char icon_system_path[80];
        u32 path_length = 0;
        icon_system_path[path_length++] = '/';

        for (u32 character = 0; character < 32 && name[character] != '\0'; ++character)
        {
            icon_system_path[path_length++] = name[character];
        }

        constexpr char icon_system_suffix[] = "/icon.sys";

        for (u32 character = 0; character < sizeof(icon_system_suffix); ++character)
        {
            icon_system_path[path_length++] =
                icon_system_suffix[character];
        }

        s32 descriptor = -1;
        succeeded = ee_memory_card_open(
            &m_sif, &m_client, memory_card_directory_request,
            memory_card_result_buffer, icon_system_path, static_cast<s32>(port), 0, 1, &descriptor,
            1000000);

        if (!succeeded || descriptor < 0)
        {
            continue;
        }

        s32 bytes_read = -1;
        const bool icon_read = ee_memory_card_read(
            &m_sif, &m_client,
            memory_card_request_buffer,
            memory_card_result_buffer,
            memory_card_end_parameter,
            descriptor, memory_card_icon_system,
            sizeof(memory_card_icon_system),
            &bytes_read, 1000000);
        s32 close_result = -1;
        ee_memory_card_close(
            &m_sif, &m_client,
            memory_card_request_buffer,
            memory_card_result_buffer,
            descriptor, &close_result, 1000000);

        if (!icon_read || bytes_read < static_cast<s32>(icon_system_minimum_size))
        {
            continue;
        }

        const volatile u8 *icon_system = static_cast<const volatile u8 *>(ee_uncached(memory_card_icon_system));

        bool magic_valid = true;

        for (u32 index = 0; index < sizeof(icon_system_magic); ++index)
        {
            magic_valid = magic_valid && icon_system[index] == static_cast<u8>(icon_system_magic[index]);
        }

        if (!magic_valid)
        {
            continue;
        }

        char view_icon[icon_system_icon_name_size + 1];

        for (u32 character = 0; character < icon_system_icon_name_size; ++character)
        {
            view_icon[character] = static_cast<char>(icon_system[icon_system_list_icon + character]);
        }

        view_icon[icon_system_icon_name_size] = '\0';
        log_debug("Save icon: %s", view_icon);

        if (icon_system[icon_system_title] != 0)
        {
            DecodeShiftJis(icon_system + icon_system_title, MemoryCardSave::encoded_title_bytes,
                           ReadU16(icon_system + icon_system_title_line_break), save.m_title, sizeof(save.m_title));
        }

        log_debug("Save title: %s", save.m_title);

        char icon_path[145];
        u32 icon_path_length = 0;
        icon_path[icon_path_length++] = '/';

        for (u32 character = 0; character < 32 && name[character] != '\0'; ++character)
        {
            icon_path[icon_path_length++] = name[character];
        }

        icon_path[icon_path_length++] = '/';

        for (u32 character = 0; character < icon_system_icon_name_size && view_icon[character] != '\0'; ++character)
        {
            icon_path[icon_path_length++] = view_icon[character];
        }

        icon_path[icon_path_length] = '\0';

        s32 icon_entry_count = 0;
        succeeded = ee_memory_card_get_directory(
            &m_sif, &m_client, memory_card_directory_request,
            memory_card_result_buffer, icon_path, static_cast<s32>(port), 0, 0, 1,
            memory_card_icon_entry,
            &icon_entry_count, 1000000);

        if (!succeeded || icon_entry_count != 1)
        {
            log_debug("icon model metadata unavailable");
            continue;
        }

        const volatile u8 *icon_entry = static_cast<const volatile u8 *>(ee_uncached(memory_card_icon_entry));
        const u32 icon_size = (u32)icon_entry[16]
            | ((u32)icon_entry[17] << 8)
            | ((u32)icon_entry[18] << 16)
            | ((u32)icon_entry[19] << 24);
        log_debug("Save icon model size: %u bytes", icon_size);

        if (icon_size == 0)
        {
            continue;
        }

        for (u32 character = 0; character < sizeof(save.m_icon_path); ++character)
        {
            save.m_icon_path[character] = icon_path[character];

            if (icon_path[character] == '\0')
            {
                break;
            }
        }

        save.m_icon_size = icon_size;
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
            save.m_ambient[component] =
                ReadFloat(icon_system + icon_system_ambient + component * 4);
        }

    }
}

void MemoryCardBrowser::ReadSelectedSize()
{
    if (!HasSaves() || IsLoading())
    {
        return;
    }

    auto& save = Saves()[m_selection];

    if (save.m_size_known)
    {
        return;
    }

    char path[36] = {'/'};
    u32 length = 1;

    for (char character : save.m_directory_name)
    {
        if (character == 0)
        {
            break;
        }

        path[length++] = character;
    }

    path[length++] = '/';
    path[length] = '*';

    u32 bytes = 0;

    for (s32 mode = 0;; mode = 1)
    {
        s32 count = 0;
        const bool listed = ee_memory_card_get_directory(
            &m_sif, &m_client, memory_card_directory_request, memory_card_result_buffer,
            path, static_cast<s32>(m_port), 0, mode, memory_card_directory_batch_size,
            memory_card_directory_entries, &count, 10000000);
        const bool count_valid = count >= 0 && count <= memory_card_directory_batch_size;

        if (!listed || !count_valid)
        {
            return;
        }

        const auto* entries = static_cast<const volatile u8*>(ee_uncached(memory_card_directory_entries));

        for (s32 index = 0; index < count; ++index)
        {
            const auto* entry = entries + index * EE_MEMORY_CARD_DIRECTORY_ENTRY_SIZE;
            const u32 file_size = ReadU32(entry + 16);

            if ((ReadU16(entry + 20) & MC_ATTRIBUTE_DIRECTORY) != 0 || file_size > 0xffffffffu - bytes)
            {
                return;
            }

            bytes += file_size;
        }

        if (count < memory_card_directory_batch_size)
        {
            save.m_size_bytes = bytes;
            save.m_size_known = true;
            return;
        }
    }
}

void MemoryCardBrowser::Open()
{
    m_open = true;
    m_slot_slide = 0.0f;
    // Open on slot 1 unless only slot 2 holds a card.
    ShowSlot(!m_presence.m_present[0] && m_presence.m_present[1] ? 1 : 0);
}

void MemoryCardBrowser::Close()
{
    m_open = false;
    UnloadSelectedIcon();
    m_icon_transition = 0.0f;
    m_icon_load_pending = false;
    m_icon_load_delay = 0;
    m_loader.m_requested_save = nullptr;
}

bool MemoryCardBrowser::SwitchSlot(int direction)
{
    const u32 port = direction < 0 ? 0 : 1;

    if (port == m_port || m_scan_pending)
    {
        return false;
    }

    UnloadSelectedIcon();
    ShowSlot(port);
    m_slot_slide = direction < 0 ? -1.0f : 1.0f;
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
    m_loader.m_requested_save = nullptr;
    m_icon_load_pending = false;

    if (!m_scanned[port])
    {
        RequestScan();
        return;
    }

    m_icon_load_delay = 8;
    m_icon_load_pending = HasSaves();
}

void MemoryCardBrowser::RequestScan()
{
    UnloadSelectedIcon();
    m_icon_transition = 0.0f;
    m_icon_load_pending = false;
    m_loader.m_requested_save = nullptr;
    m_scan_pending = true;
    // Show "Reading..." for a frame before the scan blocks the menu.
    m_scan_delay = 2;
}

void MemoryCardBrowser::UnloadSelectedIcon()
{
    if (HasSaves())
    {
        UnloadMemoryCardIcon(m_memory_resource, Saves()[m_icon_selection]);
    }
}

void MemoryCardBrowser::FinishScan()
{
    if (m_scan_delay != 0)
    {
        --m_scan_delay;
        return;
    }

    if (IsLoading())
    {
        return;
    }

    Scan(m_port);
    m_scan_pending = false;

    if (!m_open)
    {
        return;
    }

    if (m_selection >= Saves().Size())
    {
        m_selection = 0;
        m_menu_position = 0.0f;
    }

    m_icon_selection = m_selection;
    m_icon_load_delay = 8;
    m_icon_load_pending = HasSaves();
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
    m_loader.m_requested_save = nullptr;
    return direction;
}

void MemoryCardBrowser::Update()
{
    if (m_scan_pending)
    {
        FinishScan();
    }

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
            m_loader.m_requested_save =
                &Saves()[m_selection];
            m_icon_load_pending = false;
        }
    }

    UpdateIconLoader();
    UpdatePresence();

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
        m_menu_position += memory_card_menu_distance * 0.14f;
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
    if (m_scan_pending)
    {
        return MemoryCardSlotState::Reading;
    }

    if (!m_presence.m_present[m_port])
    {
        return MemoryCardSlotState::NoCard;
    }

    return HasSaves() ? MemoryCardSlotState::Saves : MemoryCardSlotState::Empty;
}

bool MemoryCardBrowser::IsOpen() const
{
    return m_open;
}

bool MemoryCardBrowser::IsLoading() const
{
    return m_loader.m_state != MemoryCardIconLoadState::Idle || m_presence.m_operation.active;
}

bool MemoryCardBrowser::IsCardPresent(u32 port) const
{
    return port < 2 && m_presence.m_present[port];
}

void MemoryCardBrowser::UpdatePresence()
{
    if (!m_initialized)
    {
        return;
    }

    if (m_presence.m_operation.active)
    {
        s32 result;
        const ee_memory_card_async_status status = ee_memory_card_poll(&m_sif, &m_presence.m_operation, &result);

        if (status == EE_MEMORY_CARD_ASYNC_PENDING)
        {
            return;
        }

        if (status == EE_MEMORY_CARD_ASYNC_COMPLETE)
        {
            const u32 port = m_presence.m_port;
            const bool present = m_presence.m_operation.card_type == EE_MEMORY_CARD_TYPE_PS2;

            // A card was inserted or removed: read the slot again before showing it.
            if (present != m_presence.m_present[port])
            {
                m_scanned[port] = false;

                if (m_open && port == m_port && !m_scan_pending)
                {
                    RequestScan();
                }
            }

            m_presence.m_present[port] = present;
        }

        m_presence.m_port ^= 1;
        m_presence.m_delay = presence_interval_frames;
        return;
    }

    if (m_presence.m_delay != 0)
    {
        --m_presence.m_delay;
        return;
    }

    if (m_loader.m_state != MemoryCardIconLoadState::Idle || m_scan_pending)
    {
        return;
    }

    const bool started = ee_memory_card_get_info_async(
        &m_sif, &m_client, presence_request_buffer, presence_result_buffer, presence_end_parameter,
        static_cast<s32>(m_presence.m_port), 0, &m_presence.m_operation, 1000000);

    if (!started)
    {
        m_presence.m_delay = presence_interval_frames;
    }
}
