// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/log.h>

void log_prefix(int level, const char *component)
{
    static const char *const names[] =
    {
        "TRACE", "DEBUG", "INFO", "WARN", "ERROR"
    };

    const char *name = "UNKNOWN";

    if (level >= LOG_LEVEL_TRACE && level <= LOG_LEVEL_ERROR)
    {
        name = names[level];
    }

    iop_kernel_printf("[IOP][%s][%s] ", component, name);
}
