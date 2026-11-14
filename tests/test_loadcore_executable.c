// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include <iop/loadcore/executable.h>

static void test_image(const char *path)
{
    struct iop_executable_information information;
    unsigned char *image;
    long length;
    u32 detected_size;
    FILE *file = fopen(path, "rb");

    assert(file != 0);
    assert(fseek(file, 0, SEEK_END) == 0);
    length = ftell(file);
    assert(length > 0);
    assert(fseek(file, 0, SEEK_SET) == 0);
    image = malloc((size_t)length);
    assert(image != 0);
    assert(fread(image, 1, (size_t)length, file) == (size_t)length);
    fclose(file);

    assert(loadcore_probe_irx_image(image, &information, &detected_size) == 4);
    assert(detected_size <= (u32)length);
    assert(information.type == 4);
    assert(information.memory_size >= information.text_size);
    free(image);
}

int main(int argument_count, char **arguments)
{
    int index;

    assert(argument_count > 1);
    for (index = 1; index < argument_count; ++index)
    {
        test_image(arguments[index]);
    }

    return 0;
}
