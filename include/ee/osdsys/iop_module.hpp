// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/shared/loadfile.h>

bool LoadIopModule(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                   u8* buffer, const char* path);

bool EnsureSio2ManLoaded(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                         u8* buffer);
