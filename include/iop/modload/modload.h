// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

int iop_load_start_module(const char *path, int argument_size,
                          const char *arguments, int *module_result);
int iop_reboot_start(const char *command, unsigned int flags);
