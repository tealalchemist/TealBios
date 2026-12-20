// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/disc_boot.hpp>

#include <common/log.h>
#include <ee/hw/addresses.h>
#include <ee/shared/kernel.h>

DiscBoot::DiscBoot(ee_sif_command_context& sif, ee_sif_rpc_client& fileio)
    : m_sif{ sif }
    , m_fileio{ fileio }
{
}

const char* DiscBoot::BootPath() const
{
    return m_boot_path;
}

static bool IsUpper(char character)
{
    return character >= 'A' && character <= 'Z';
}

static bool IsDigit(char character)
{
    return character >= '0' && character <= '9';
}

bool DiscBoot::GameId(char (&id)[11]) const
{
    const char* name = m_boot_path;

    for (const char* cursor = m_boot_path; *cursor != '\0'; ++cursor)
    {
        if (*cursor == '\\' || *cursor == '/' || *cursor == ':')
        {
            name = cursor + 1;
        }
    }

    // The form is AAAA_DDD.DD, then an optional ";1".
    for (u32 index = 0; index < 11; ++index)
    {
        const char character = name[index];
        bool valid;

        if (index < 4)
        {
            valid = IsUpper(character);
        }
        else if (index == 4)
        {
            valid = character == '_';
        }
        else if (index == 8)
        {
            valid = character == '.';
        }
        else
        {
            valid = IsDigit(character);
        }

        if (!valid)
        {
            return false;
        }
    }

    if (name[11] != '\0' && name[11] != ';')
    {
        return false;
    }

    u32 length = 0;

    for (u32 index = 0; index < 11; ++index)
    {
        if (index == 4)
        {
            id[length++] = '-';
        }
        else if (index != 8)
        {
            id[length++] = name[index];
        }
    }

    id[length] = '\0';
    return true;
}

void DiscBoot::Execute()
{
    // EELOAD supplies argv[0]. A stock boot trace of Prince Caspian
    // showed argc=1. Passing a second copy of the path here made the
    // game skip its default DVD and IOP reboot setup and enter host mode.
    ee_kernel_load_exec(m_boot_path, 0, nullptr);
    log_error("LoadExecPS2 returned");
}

bool DiscBoot::ReadBootPath()
{
    // Opening a disc file can seek to the volume descriptor and directory.
    constexpr u32 disc_io_attempts = 8000000;
    s32 descriptor = -1;

    if (!m_fileio.bound)
    {
        log_error("SYSTEM.CNF: FILEIO is unavailable");
        return false;
    }

    const bool opened = ee_fileio_open(&m_sif, &m_fileio,
                           m_fileio_request, m_fileio_result,
                           "cdrom0:\\SYSTEM.CNF;1",
                           EE_FILEIO_OPEN_READ,
                           &descriptor, disc_io_attempts);

    if (!opened || descriptor < 0)
    {
        log_error("SYSTEM.CNF: open failed (rpc=%d descriptor=%d)",
                  (int)opened, descriptor);
        return false;
    }

    s32 bytes_read = -1;
    const bool read = ee_fileio_read(
        &m_sif, &m_fileio,
        m_fileio_request, m_fileio_result, m_fileio_read_data,
        descriptor, m_system_configuration,
        sizeof(m_system_configuration) - 1, &bytes_read, disc_io_attempts);
    s32 close_result = -1;
    ee_fileio_close(&m_sif, &m_fileio,
                    m_fileio_request, m_fileio_result,
                    descriptor, &close_result, 1000000);

    if (!read || bytes_read <= 0 || bytes_read >= (s32)sizeof(m_system_configuration))
    {
        log_error("SYSTEM.CNF: read failed (rpc=%d bytes=%d)", (int)read, bytes_read);
        return false;
    }

    return FindBootPath(bytes_read);
}

bool DiscBoot::FindBootPath(s32 bytes_read)
{
    volatile u8 *configuration = static_cast<volatile u8 *>(ee_uncached(m_system_configuration));
    configuration[bytes_read] = 0;

    for (s32 index = 0; index + 5 < bytes_read; ++index)
    {
        if (configuration[index] != 'B' || configuration[index + 1] != 'O')
        {
            continue;
        }

        if (configuration[index + 2] != 'O' || configuration[index + 3] != 'T')
        {
            continue;
        }

        if (configuration[index + 4] != '2')
        {
            continue;
        }

        s32 cursor = index + 5;

        while (cursor < bytes_read && (configuration[cursor] == ' ' || configuration[cursor] == '\t'))
        {
            ++cursor;
        }

        if (cursor >= bytes_read || configuration[cursor] != '=')
        {
            continue;
        }

        ++cursor;

        while (cursor < bytes_read && (configuration[cursor] == ' ' || configuration[cursor] == '\t'))
        {
            ++cursor;
        }

        u32 path_length = 0;

        while (cursor < bytes_read && path_length < sizeof(m_boot_path) - 1)
        {
            if (configuration[cursor] == '\r' || configuration[cursor] == '\n')
            {
                break;
            }

            m_boot_path[path_length] = (char)configuration[cursor];
            ++path_length;
            ++cursor;
        }

        while (path_length != 0 && (m_boot_path[path_length - 1] == ' ' || m_boot_path[path_length - 1] == '\t'))
        {
            --path_length;
        }

        m_boot_path[path_length] = '\0';
        return path_length != 0;
    }

    return false;
}
