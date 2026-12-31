// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <iop/irx/module.h>

// CDVDMAN's module version, matching SCPH-39001.
#define IOP_CDVDMAN_MODULE_VERSION IOP_MODULE_MAKE_VERSION(1, 4)

struct iop_cdvd_clock
{
    u8 status;
    u8 second;
    u8 minute;
    u8 hour;
    u8 padding;
    u8 day;
    u8 month;
    u8 year;
};

STATIC_ASSERT(sizeof(struct iop_cdvd_clock) == 8,
              "CDVD clock ABI changed");

int iop_cdvd_init(int mode);
struct iop_cdvd_read_mode
{
    u8 retries;
    u8 speed;
    u8 sector_format;
    u8 reserved;
};

int iop_cdvd_read(u32 sector, u32 count, void *destination,
                  const struct iop_cdvd_read_mode *mode);
int iop_cdvd_sync(int mode);

struct iop_cdvd_file
{
    u32 sector;
    u32 size;
    char name[16];
    u8 date[8];
};

STATIC_ASSERT(sizeof(struct iop_cdvd_file) == 32, "CDVD file result ABI");

int iop_cdvd_search_file(struct iop_cdvd_file *file, const char *path);
int iop_cdvd_read_clock(struct iop_cdvd_clock *clock);
int iop_cdvd_get_disk_type();
int iop_cdvd_disk_ready(int mode);
int iop_cdvd_get_error();
int iop_cdvd_tray_request(int request, u32 *changed);
int iop_cdvd_status();
int iop_cdvd_break();
