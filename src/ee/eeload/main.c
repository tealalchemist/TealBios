// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// EELOAD is the first EE program the kernel runs. With no arguments it waits
// for the IOP to finish booting and loads rom0:OSDSYS through LOADFILE. Given a
// disc program, it reboots the IOP with UDNL first, then loads that program
// with the remaining arguments.

#include <ee/shared/kernel.h>
#include <ee/shared/loadfile.h>
#include <ee/shared/sif.h>

enum
{
    BOOT_ATTEMPTS = 8000000,
    BIND_ATTEMPTS = 100000,
    BIND_RETRIES = 32,
    // LOADFILE replies after reading every segment and transferring it to
    // EE memory. A CD executable can exceed the boot handshake budget.
    // Theme Park Roller Coaster's PCSX2 boot log showed the handshake
    // budget expiring while LOADFILE was still reading a 2.49 MiB segment.
    ELF_LOAD_ATTEMPTS = 128000000,
    MAX_ARGUMENTS = 16,
};

// SCPH-39001 EELOAD starts rom0:OSDSYS. Emulator fast boot also scans
// for this literal and can patch it before EELOAD runs.
static char default_path[256] ALIGN(16) = "rom0:OSDSYS";
static ee_sif_command_context command;
static ee_sif_rpc_client loader;
static u8 request[EE_LOADFILE_BUFFER_SIZE] ALIGN(64);

static bool bind_loader()
{
    ee_sif_command_header initialize ALIGN(16) =
    {
        .packet_size_and_data_size = sizeof(initialize),
        .command_id = SIF_COMMAND_INITIALIZE,
        .option = 1,
    };

    if (!ee_sif_command_send(&command, &initialize, sizeof(initialize), BOOT_ATTEMPTS))
    {
        return false;
    }

    for (int retry = 0; retry < BIND_RETRIES; ++retry)
    {
        if (ee_sif_rpc_bind(&command, &loader, LOADFILE_SERVICE_ID, BIND_ATTEMPTS))
        {
            // ExecPS2 keeps this kernel register for the loaded program.
            ee_sif_set_register(EE_SIF_SYSTEM_REGISTER_RPC_INITIALIZED, 1);
            return true;
        }
    }

    return false;
}

void eeload_main(int argc, const u32 *kernel_argv)
{
    // The stock kernel's argument vector uses 32-bit addresses.
    u32 arguments[MAX_ARGUMENTS + 1];
    bool disc_launch = argc >= 2;

    if (disc_launch)
    {
        --argc;

        if (argc > MAX_ARGUMENTS)
        {
            return;
        }

        for (int index = 0; index < argc; ++index)
        {
            arguments[index] = kernel_argv[index + 1];
        }

        // The stock EELOAD command passes the configuration path to UDNL.
        if (!ee_sif_reboot_iop("rom0:UDNL rom0:EELOADCNF", 0, BOOT_ATTEMPTS))
        {
            ee_kernel_print("TealBios EELOAD: IOP reboot failed\n");
            return;
        }
    }
    else
    {
        argc = 1;
        arguments[0] = (u32)(uptr)default_path;

        if (!ee_sif_wait_for_boot_complete(BOOT_ATTEMPTS))
        {
            ee_kernel_print("TealBios EELOAD: IOP boot timed out\n");
            return;
        }
    }

    arguments[argc] = 0;
    ee_loadfile_elf_result elf;

    if (!ee_sif_command_initialize(&command, BOOT_ATTEMPTS) || !bind_loader())
    {
        ee_kernel_print("TealBios EELOAD: LOADFILE initialization failed\n");
        ee_sif_command_shutdown(&command);
        return;
    }

    if (!ee_loadfile_load_elf(&command, &loader, request, (const char *)(uptr)arguments[0], &elf, ELF_LOAD_ATTEMPTS))
    {
        ee_kernel_print("TealBios EELOAD: executable load failed\n");
        ee_sif_command_shutdown(&command);
        return;
    }

    ee_sif_command_shutdown(&command);
    ee_kernel_exec((void *)(uptr)elf.entry, (void *)(uptr)elf.global_pointer,
                   argc, (char **)(void *)arguments);
}
