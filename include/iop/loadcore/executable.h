// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <iop/loadcore/loadcore.h>

int loadcore_probe_irx_image(const void *image,
                             struct iop_executable_information *information,
                             u32 *image_size);
int loadcore_load_irx_image(const void *image, void *destination,
                            u32 load_address,
                            struct iop_executable_information *information);
