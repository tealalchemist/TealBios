// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

enum
{
    IOP_OPEN_READ_ONLY = 1,
    // The read/write bits of an open's flags.
    IOP_OPEN_ACCESS_MASK = 3,
    IOP_DEVICE_FILESYSTEM = 0x10,
};

// Errors returned by IOMAN and its devices: negated errno values.
enum
{
    IOMAN_ERROR_NO_ENTRY = -2,
    IOMAN_ERROR_IO = -5,
    IOMAN_ERROR_BAD_FILE = -9,
    IOMAN_ERROR_NO_DEVICE = -19,
    IOMAN_ERROR_INVALID = -22,
    IOMAN_ERROR_TOO_MANY_FILES = -24,
};

enum iop_seek_origin
{
    IOP_SEEK_SET = 0,
    IOP_SEEK_CURRENT = 1,
    IOP_SEEK_END = 2,
};

struct iop_device;

struct iop_file
{
    int mode;
    int unit;
    struct iop_device *device;
    void *private_data;
};

struct iop_device_operations
{
    int (*initialize)(struct iop_device *device);
    int (*deinitialize)(struct iop_device *device);
    int (*format)(struct iop_file *file);
    int (*open)(struct iop_file *file, const char *name, int flags, int mode);
    int (*close)(struct iop_file *file);
    int (*read)(struct iop_file *file, void *buffer, int size);
    int (*write)(struct iop_file *file, const void *buffer, int size);
    int (*seek)(struct iop_file *file, int offset, int origin);
    int (*control)(struct iop_file *file, int command, void *argument);
    int (*remove)(struct iop_file *file, const char *name);
    int (*make_directory)(struct iop_file *file, const char *name);
    int (*remove_directory)(struct iop_file *file, const char *name);
    int (*open_directory)(struct iop_file *file, const char *name);
    int (*close_directory)(struct iop_file *file);
    int (*read_directory)(struct iop_file *file, void *entry);
    int (*get_status)(struct iop_file *file, const char *name, void *status);
    int (*change_status)(struct iop_file *file, const char *name,
                         void *status, unsigned int mask);
};

struct iop_device
{
    const char *name;
    unsigned int type;
    unsigned int version;
    const char *description;
    struct iop_device_operations *operations;
};

int iop_open(const char *path, int flags, int mode);
int iop_close(int descriptor);
int iop_read(int descriptor, void *destination, int size);
int iop_write(int descriptor, const void *source, int size);
int iop_seek(int descriptor, int offset, int origin);
int iop_control(int descriptor, int command, void *argument);
int iop_remove(const char *path);
int iop_make_directory(const char *path);
int iop_remove_directory(const char *path);
int iop_open_directory(const char *path, int mode);
int iop_close_directory(int descriptor);
int iop_read_directory(int descriptor, void *entry);
int iop_get_status(const char *path, void *status);
int iop_change_status(const char *path, void *status, unsigned int mask);
int iop_format_device(const char *path);

int iop_add_driver(struct iop_device *device);
int iop_delete_driver(const char *name);
