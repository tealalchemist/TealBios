// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// PADMAN provides the pad RPC services that games bind to. It polls the
// controllers through SIO2MAN and writes each pad's state into EE memory.

#include <common/compiler.h>
#include <common/types.h>
#include <ipc/pad.h>
#include <iop/irx/module.h>
#include <iop/sifcmd/sifcmd.h>
#include <iop/sifman/sifman.h>
#include <iop/sio2man/sio2man.h>
#include <iop/sysclib/sysclib.h>
#include <iop/sysmem/sysmem.h>
#include <iop/threadman/thbase.h>

enum
{
    PAD_THREAD_ATTRIBUTES = 0x02000000,
    PAD_RPC_THREAD_PRIORITY = 46,
    PAD_POLL_THREAD_PRIORITY = 20,
    PAD_THREAD_STACK_SIZE = 2048,
    PAD_POLL_INTERVAL_US = 16000,
};

enum pad_configuration_state
{
    PAD_CONFIGURATION_IDLE,
    PAD_CONFIGURATION_ENTER,
    PAD_CONFIGURATION_SET_MODE,
    PAD_CONFIGURATION_EXIT,
};

static struct iop_sif_rpc_queue rpc_queue;
static struct iop_sif_rpc_server initialize_server;
static struct iop_sif_rpc_server command_server;
static u8 initialize_buffer[128] ALIGN(16);
static u8 command_buffer[128] ALIGN(16);

static volatile u32 pad_area_address;
static volatile u32 pad_port;
static volatile u32 pad_slot;
static volatile int pad_open;
static struct pad_old_record records[PAD_RECORD_COUNT] ALIGN(16);
static u32 frame_number;
static int dma_id;
static volatile enum pad_configuration_state configuration_state;
static int analog_enabled;

struct iop_module_identity _irx_id =
{
    .name = "TealBios PADMAN",
    .version = IOP_MODULE_MAKE_VERSION(1, 20),
};

static void prepare_record(struct pad_old_record *record,
                           const u8 *response, int connected)
{
    u32 index;
    u32 response_length;

    memset(record, 0, sizeof(*record));
    record->frame = ++frame_number;
    record->request_state = PAD_REQUEST_COMPLETE;

    if (connected)
    {
        record->okay = 1;
        record->state = PAD_STATE_STABLE;
        record->model = 3;
        record->command_type = 1;
    }
    else
    {
        record->okay = 0;
        record->state = PAD_STATE_DISCONNECTED;
        record->model = 0;
        record->command_type = 0;
    }

    for (index = 0; index < sizeof(record->data); ++index)
    {
        record->data[index] = 0xff;
    }

    if (!connected)
    {
        record->length = 0;
        return;
    }

    response_length = 2 + (response[1] & PAD_ID_HALFWORD_MASK) * 2;

    if (response_length > sizeof(record->data))
    {
        response_length = sizeof(record->data);
    }

    record->data[0] = 0;
    record->data[1] = response[1];

    for (index = 2; index < response_length; ++index)
    {
        record->data[index] = response[index + 1];
    }

    record->length = response_length;
}

static int publish_record(struct pad_old_record *record, u32 destination)
{
    struct iop_sif_dma_transfer transfer;

    if (dma_id > 0 && iop_sif_dma_status(dma_id) >= 0)
    {
        return 0;
    }

    transfer.source = record;
    transfer.destination = (void *)(uptr)destination;
    transfer.size = sizeof(*record);
    transfer.attributes = 0;
    dma_id = iop_sif_set_dma(&transfer, 1);
    return dma_id != 0;
}

static int transfer_packet(struct iop_sio2_transfer *transfer,
                           const u8 *input, u8 *output, u32 size,
                           int configuration)
{
    memset(transfer, 0, sizeof(*transfer));
    memset(output, 0, PAD_ANALOG_TRANSFER_SIZE);

    if (pad_port == 0)
    {
        transfer->port_control0[pad_port] = iop_sio2_port_control0(0xff, 0xc0, 5, 5);

        if (configuration)
        {
            transfer->port_control1[pad_port] = iop_sio2_port_control1(2, 20);
        }
        else
        {
            transfer->port_control1[pad_port] = iop_sio2_port_control1(2, 10);
        }
    }
    else
    {
        transfer->port_control0[pad_port] = iop_sio2_port_control0(0xff, 6, 5, 5);
        transfer->port_control1[pad_port] = iop_sio2_port_control1(2, 300);
    }

    transfer->commands[0] = iop_sio2_command(pad_port, size, size, IOP_SIO2_COMMAND_BIT6);
    transfer->input_size = size;
    transfer->output_size = size;
    transfer->input = (void *)input;
    transfer->output = output;

    iop_sio2_pad_transfer_initialize();
    iop_sio2_transfer(transfer);
    return (transfer->status_6c & IOP_SIO2_STATUS_PAD_ERROR) == 0 && output[2] == IOP_SIO2_ACKNOWLEDGE;
}

static void poll_thread(MAYBE_UNUSED void *argument)
{
    struct iop_sio2_transfer transfer;
    u8 input[PAD_ANALOG_TRANSFER_SIZE] ALIGN(16);
    u8 output[PAD_ANALOG_TRANSFER_SIZE] ALIGN(16);

    for (;;)
    {
        if (pad_open)
        {
            memset(input, 0, sizeof(input));
            input[0] = PAD_ADDRESS;

            switch (configuration_state)
            {
            case PAD_CONFIGURATION_ENTER:
                input[1] = PAD_CONFIGURE;
                input[3] = PAD_CONFIGURE_ENTER;

                if (transfer_packet(&transfer, input, output, PAD_DIGITAL_TRANSFER_SIZE, 0))
                {
                    configuration_state = PAD_CONFIGURATION_SET_MODE;
                }

                break;
            case PAD_CONFIGURATION_SET_MODE:
                input[1] = PAD_SET_MODE;
                input[3] = PAD_MODE_ANALOG;
                input[4] = PAD_MODE_LOCKED;

                if (transfer_packet(&transfer, input, output, PAD_ANALOG_TRANSFER_SIZE, 1))
                {
                    configuration_state = PAD_CONFIGURATION_EXIT;
                }

                break;
            case PAD_CONFIGURATION_EXIT:
                input[1] = PAD_CONFIGURE;
                input[3] = PAD_CONFIGURE_LEAVE;
                input[4] = PAD_PADDING;
                input[5] = PAD_PADDING;
                input[6] = PAD_PADDING;
                input[7] = PAD_PADDING;
                input[8] = PAD_PADDING;

                if (transfer_packet(&transfer, input, output, PAD_ANALOG_TRANSFER_SIZE, 1))
                {
                    analog_enabled = 1;
                    configuration_state = PAD_CONFIGURATION_IDLE;
                    iop_kernel_printf("TealBios PADMAN analog mode enabled\n");
                }

                break;
            default:
            {
                input[1] = PAD_READ;
                u32 transfer_size;

                if (analog_enabled)
                {
                    transfer_size = PAD_ANALOG_TRANSFER_SIZE;
                }
                else
                {
                    transfer_size = PAD_DIGITAL_TRANSFER_SIZE;
                }

                const int connected = transfer_packet(
                    &transfer, input, output, transfer_size, 0);
                struct pad_old_record *record =
                    &records[(frame_number + 1) & 1];
                prepare_record(record, output, connected);
                publish_record(record, pad_area_address + (record->frame & 1) * sizeof(*record));
                break;
            }
            }
        }

        iop_delay_thread(PAD_POLL_INTERVAL_US);
    }
}

static bool is_main_mode_request(const u32 *words)
{
    if (words[0] != PAD_OLD_SET_MAIN_MODE || !pad_open)
    {
        return false;
    }

    return words[1] == pad_port && words[2] == pad_slot && words[3] == 1;
}

static void *handle_initialize(MAYBE_UNUSED int function, void *buffer, MAYBE_UNUSED int size)
{
    u32 *words = buffer;

    if (words[0] == PAD_OLD_OPEN && words[1] < PAD_PORT_COUNT && words[2] == 0 && words[4] != 0 && (words[4] & 15) == 0)
    {
        pad_port = words[1];
        pad_slot = words[2];
        pad_area_address = words[4];
        pad_open = 1;
        words[3] = 1;
        words[5] = (u32)(uptr)&records[0];
        iop_kernel_printf("TealBios PADMAN port %d opened\n", pad_port);
    }
    else if (is_main_mode_request(words))
    {
        configuration_state = PAD_CONFIGURATION_ENTER;
        words[5] = 1;
    }
    else
    {
        words[3] = 0;
        words[5] = 0;
        iop_kernel_printf("TealBios PADMAN unsupported command=%08x\n",
                          words[0]);
    }

    return buffer;
}

static void *handle_command(MAYBE_UNUSED int function, void *buffer, MAYBE_UNUSED int size)
{
    return buffer;
}

static void rpc_thread(MAYBE_UNUSED void *argument)
{
    iop_sif_init_rpc(0);
    iop_sif_set_rpc_queue(&rpc_queue, iop_get_thread_id());
    iop_sif_register_rpc(&initialize_server, PAD_OLD_INITIALIZE_SERVICE_ID,
                         handle_initialize, initialize_buffer,
                         0, 0, &rpc_queue);
    iop_sif_register_rpc(&command_server, PAD_OLD_COMMAND_SERVICE_ID,
                         handle_command, command_buffer,
                         0, 0, &rpc_queue);
    iop_kernel_printf("TealBios PADMAN RPC services ready\n");
    iop_sif_rpc_loop(&rpc_queue);
}

static int start_thread(void (*entry)(void *), int priority)
{
    struct iop_thread_parameters parameters;
    int thread_id;

    parameters.attributes = PAD_THREAD_ATTRIBUTES;
    parameters.option = 0;
    parameters.entry = entry;
    parameters.stack_size = PAD_THREAD_STACK_SIZE;
    parameters.priority = priority;
    thread_id = iop_create_thread(&parameters);

    if (thread_id < 0)
    {
        return 0;
    }

    return iop_start_thread(thread_id, 0) >= 0;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    dma_id = -1;

    if (!start_thread(rpc_thread, PAD_RPC_THREAD_PRIORITY) || !start_thread(poll_thread, PAD_POLL_THREAD_PRIORITY))
    {
        iop_kernel_printf("TealBios PADMAN thread creation failed\n");
        return IOP_MODULE_NON_RESIDENT;
    }

    return IOP_MODULE_RESIDENT;
}
