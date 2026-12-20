// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/shared/fileio.h>
#include <ee/shared/sif_command.h>

// Reads the disc's SYSTEM.CNF and starts the program its BOOT2 line names.
class DiscBoot
{
public:
    DiscBoot(ee_sif_command_context& sif, ee_sif_rpc_client& fileio);
    bool ReadBootPath();
    const char* BootPath() const;
    // Writes the program's game ID, such as "SLUS-20184", when its file
    // name has that form.
    bool GameId(char (&id)[11]) const;

    // Returns only if the kernel could not start the program.
    void Execute();

private:
    bool FindBootPath(s32 bytes_read);

    ee_sif_command_context& m_sif;
    ee_sif_rpc_client& m_fileio;
    alignas(64) u8 m_fileio_request[EE_FILEIO_OPEN_BUFFER_SIZE];
    alignas(64) u8 m_fileio_result[64];
    alignas(64) u8 m_fileio_read_data[64];
    alignas(64) u8 m_system_configuration[1024];
    char m_boot_path[256];
};
