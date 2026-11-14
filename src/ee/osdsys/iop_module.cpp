// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/iop_module.hpp>

#include <common/log.h>

bool LoadIopModule(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                   u8* buffer, const char* path)
{
    s32 module_id = -1;
    s32 module_result = -1;
    const bool loaded = ee_loadfile_load_module(&sif, &loadfile, buffer, path, &module_id, &module_result,
                                                1000000);
    const bool started = module_id >= 0 && module_result == 0;

    if (!loaded || !started)
    {
        log_warning("%s load failed (id=%d, result=%d)", path, module_id, module_result);
        return false;
    }

    log_debug("%s loaded", path);
    return true;
}

bool EnsureSio2ManLoaded(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                         u8* buffer)
{
    static bool loaded;

    if (!loaded)
    {
        loaded = LoadIopModule(sif, loadfile, buffer, "rom0:SIO2MAN");
    }

    return loaded;
}
