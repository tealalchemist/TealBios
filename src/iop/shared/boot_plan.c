// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/shared/boot_plan.h>

static int is_space(char value)
{
    return value == ' ' || value == '\t';
}

static const char *skip_space(const char *cursor, const char *end)
{
    while (cursor < end && is_space(*cursor))
    {
        ++cursor;
    }

    return cursor;
}

static const char *line_end(const char *cursor, const char *end)
{
    while (cursor < end && *cursor != '\r' && *cursor != '\n')
    {
        ++cursor;
    }

    return cursor;
}

static const char *next_line(const char *cursor, const char *end)
{
    while (cursor < end && (*cursor == '\r' || *cursor == '\n'))
    {
        ++cursor;
    }

    return cursor;
}

static int copy_token(const char *cursor, const char *end,
                      char *destination, u32 capacity)
{
    u32 length = 0;
    cursor = skip_space(cursor, end);

    while (cursor < end && !is_space(*cursor) && *cursor != '\r' && *cursor != '\n')
    {
        if (length + 1 >= capacity)
        {
            return -1;
        }

        destination[length++] = *cursor++;
    }

    if (length == 0)
    {
        return -1;
    }

    destination[length] = 0;
    return 0;
}

static int starts_with(const char *cursor, const char *end,
                       const char *prefix)
{
    while (*prefix != 0)
    {
        if (cursor == end || *cursor++ != *prefix++)
        {
            return 0;
        }
    }

    return 1;
}

static int parse_hex(const char *cursor, const char *end, uptr *value)
{
    uptr result = 0;
    int digits = 0;

    cursor = skip_space(cursor, end);

    while (cursor < end)
    {
        unsigned int digit;
        char character = *cursor;

        if (character >= '0' && character <= '9')
        {
            digit = (unsigned int)(character - '0');
        }
        else if (character >= 'A' && character <= 'F')
        {
            digit = (unsigned int)(character - 'A' + 10);
        }
        else if (character >= 'a' && character <= 'f')
        {
            digit = (unsigned int)(character - 'a' + 10);
        }
        else
        {
            break;
        }

        result = (result << 4) | digit;
        ++cursor;
        ++digits;
    }

    if (digits == 0)
    {
        return -1;
    }

    *value = result;
    return 0;
}

static int find_file(const struct udnl_image_set *images, const char *name,
                     struct udnl_rom_file *file)
{
    u32 index = images->count;

    while (index != 0)
    {
        --index;

        if (udnl_find_rom_file(&images->images[index], name, file) == 0)
        {
            return 0;
        }
    }

    return -1;
}

static int append_module(const struct udnl_image_set *images,
                         struct udnl_boot_plan *plan,
                         const char *name)
{
    struct udnl_rom_file module;

    if (plan->module_count >= UDNL_MAX_MODULES || find_file(images, name, &module) < 0)
    {
        return -1;
    }

    plan->modules[plan->module_count] = module.data;
    plan->module_sizes[plan->module_count] = module.entry->size;
    ++plan->module_count;
    return 0;
}

static int parse_configuration(const struct udnl_image_set *images,
                               struct udnl_boot_plan *plan,
                               const struct udnl_rom_file *configuration,
                               u32 depth)
{
    const char *cursor = (const char *)configuration->data;
    const char *end = cursor + configuration->entry->size;

    if (depth >= UDNL_MAX_INCLUDE_DEPTH)
    {
        return -1;
    }

    while (cursor < end)
    {
        const char *finish = line_end(cursor, end);
        const char *content = skip_space(cursor, finish);

        if (content != finish && *content != '#')
        {
            if (*content == '@')
            {
                uptr address;

                if (parse_hex(content + 1, finish, &address) < 0)
                {
                    return -1;
                }

                plan->start_address = (void *)address;
            }
            else if (starts_with(content, finish, "!include"))
            {
                char name[UDNL_ROM_NAME_LENGTH + 1];
                struct udnl_rom_file included;

                if (copy_token(content + 8, finish, name, sizeof(name)) < 0)
                {
                    return -1;
                }

                if (find_file(images, name, &included) < 0)
                {
                    return -1;
                }

                if (parse_configuration(images, plan, &included, depth + 1) < 0)
                {
                    return -1;
                }
            }
            else if (starts_with(content, finish, "!addr"))
            {
                uptr address;

                if (parse_hex(content + 5, finish, &address) < 0 || plan->module_count >= UDNL_MAX_MODULES)
                {
                    return -1;
                }

                plan->modules[plan->module_count++] =
                    (const void *)((address << 2) | 1);
            }
            else if (*content != '!')
            {
                char name[UDNL_ROM_NAME_LENGTH + 1];

                if (copy_token(content, finish, name, sizeof(name)) < 0 || append_module(images, plan, name) < 0)
                {
                    return -1;
                }
            }
        }

        cursor = next_line(finish, end);
    }

    return 0;
}

int udnl_build_boot_plan(const struct udnl_image_set *images,
                         struct udnl_boot_plan *plan)
{
    struct udnl_rom_file configuration;
    u32 index;

    if (images == 0 || plan == 0 || images->count == 0 || images->count > UDNL_MAX_IMAGES)
    {
        return -1;
    }

    plan->start_address = 0;
    plan->module_count = 0;

    for (index = 0; index < UDNL_MAX_MODULES; ++index)
    {
        plan->modules[index] = 0;
    }

    for (index = 0; index < UDNL_MAX_MODULES; ++index)
    {
        plan->module_sizes[index] = 0;
    }

    if (find_file(images, "IOPBTCONF", &configuration) < 0)
    {
        return -1;
    }

    if (parse_configuration(images, plan, &configuration, 0) < 0 || plan->start_address == 0)
    {
        return -1;
    }

    if (plan->module_count < 2)
    {
        return -1;
    }

    return 0;
}
