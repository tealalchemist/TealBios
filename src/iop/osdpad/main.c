// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// OSDPAD is part of the TealBios menu, not the original BIOS. It polls the
// port 1 controller through SIO2MAN, switching it to analog mode, checks
// whether a controller is in port 2, and reports both to OSDSYS through the
// OSD status service. Games use PADMAN instead.

#include <common/compiler.h>
#include <ipc/osd_status.h>
#include <ipc/pad.h>
#include <iop/irx/module.h>
#include <iop/sio2man/sio2man.h>
#include <iop/sysclib/sysclib.h>

#include <iop/shared/status_service.h>

struct iop_module_identity _irx_id =
{
    .name = "OSDPAD",
    .version = IOP_MODULE_MAKE_VERSION(1, 0),
};

static bool analog_mode;
static bool was_connected;

static bool exchange_port(u32 port, u8 *input, u8 *output, u32 size, bool configuring)
{
    struct iop_sio2_transfer transfer;
    memset(&transfer, 0, sizeof(transfer));

    transfer.port_control0[port] = iop_sio2_port_control0(0xff, 0xc0, 5, 5);
    transfer.port_control1[port] = iop_sio2_port_control1(2, 10);

    if (configuring)
    {
        transfer.port_control1[port] = iop_sio2_port_control1(2, 20);
    }

    transfer.commands[0] = iop_sio2_command(port, size, size, IOP_SIO2_COMMAND_BIT6);
    transfer.input_size = size;
    transfer.output_size = size;
    transfer.input = input;
    transfer.output = output;
    output[2] = 0;
    iop_sio2_pad_transfer_initialize();
    iop_sio2_transfer(&transfer);
    return (transfer.status_6c & IOP_SIO2_STATUS_PAD_ERROR) == 0 && output[2] == IOP_SIO2_ACKNOWLEDGE;
}

static bool exchange(u8 *input, u8 *output, u32 size, bool configuring)
{
    return exchange_port(IOP_SIO2_PORT_PAD, input, output, size, configuring);
}

// Only presence matters for port 2, so a short digital read is enough.
static bool port2_connected()
{
    u8 input[PAD_ANALOG_TRANSFER_SIZE] ALIGN(16) = {PAD_ADDRESS, PAD_READ};
    u8 output[PAD_ANALOG_TRANSFER_SIZE] ALIGN(16);
    return exchange_port(IOP_SIO2_PORT_PAD + 1, input, output, PAD_DIGITAL_TRANSFER_SIZE, false);
}

static bool enable_analog(u8 *output)
{
    u8 enter[PAD_ANALOG_TRANSFER_SIZE] ALIGN(16) = {PAD_ADDRESS, PAD_CONFIGURE, 0, PAD_CONFIGURE_ENTER};

    if (!exchange(enter, output, PAD_DIGITAL_TRANSFER_SIZE, false))
    {
        return false;
    }

    u8 mode[PAD_ANALOG_TRANSFER_SIZE] ALIGN(16) = {PAD_ADDRESS, PAD_SET_MODE, 0, PAD_MODE_ANALOG, PAD_MODE_LOCKED};
    const bool configured = exchange(mode, output, PAD_ANALOG_TRANSFER_SIZE, true);
    u8 leave[PAD_ANALOG_TRANSFER_SIZE] ALIGN(16) = {PAD_ADDRESS, PAD_CONFIGURE, 0, PAD_CONFIGURE_LEAVE,
                                                  PAD_PADDING, PAD_PADDING, PAD_PADDING, PAD_PADDING, PAD_PADDING};
    return exchange(leave, output, PAD_ANALOG_TRANSFER_SIZE, true) && configured;
}

static bool sample_pad(u32 *first, u32 *second)
{
    u8 input[PAD_ANALOG_TRANSFER_SIZE] ALIGN(16) = {PAD_ADDRESS, PAD_READ};
    u8 output[PAD_ANALOG_TRANSFER_SIZE] ALIGN(16);
    u32 size = PAD_DIGITAL_TRANSFER_SIZE;

    if (analog_mode)
    {
        size = PAD_ANALOG_TRANSFER_SIZE;
    }

    const bool connected = exchange(input, output, size, false);
    *first = 0;
    // All four stick axes at rest.
    *second = PAD_STICK_CENTER * 0x01010101u;

    if (connected)
    {
        *first = OSD_PAD_CONNECTED | (u16)~((u16)output[3] | ((u16)output[4] << 8));

        if (analog_mode && (output[1] & PAD_ID_HALFWORD_MASK) >= PAD_ANALOG_HALFWORDS)
        {
            *second = (u32)output[5] | ((u32)output[6] << 8)
                    | ((u32)output[7] << 16) | ((u32)output[8] << 24);
        }

        if (!was_connected)
        {
            analog_mode = enable_analog(output);
        }
    }
    else
    {
        analog_mode = false;
    }

    was_connected = connected;

    if (port2_connected())
    {
        *first |= OSD_PAD2_CONNECTED;
    }

    return true;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (osd_status_start(OSD_PAD_SERVICE, 16000, sample_pad, nullptr))
    {
        return IOP_MODULE_RESIDENT;
    }

    return IOP_MODULE_NON_RESIDENT;
}
