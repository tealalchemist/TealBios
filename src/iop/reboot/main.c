// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// REBOOT waits for the EE's reboot command, acknowledges it, and restarts the
// IOP through MODLOAD with the image and arguments the EE sent.

#include <common/compiler.h>
#include <common/types.h>
#include <ipc/reboot.h>
#include <ipc/sif.h>
#include <iop/intrman/intrman.h>
#include <iop/modload/modload.h>
#include <iop/irx/module.h>
#include <iop/sifcmd/sifcmd.h>
#include <iop/sifman/sifman.h>
#include <iop/sysmem/sysmem.h>
#include <iop/threadman/thbase.h>
#include <iop/threadman/thevent.h>
#include <iop/hw/dmac.h>
#include <iop/hw/mmio.h>

enum
{
    REBOOT_EVENT = 0x00000400,
    REBOOT_EE_ACKNOWLEDGE = 0x00020000,
    REBOOT_THREAD_ATTRIBUTES = 0x02000000,
    REBOOT_THREAD_PRIORITY = 10,
    REBOOT_THREAD_STACK_SIZE = 2048,
};

struct iop_module_identity _irx_id =
{
    .name = "TealBios REBOOT",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

struct reboot_state
{
    int event_flag;
    u32 mode;
    char arguments[SIF_REBOOT_ARGUMENT_CAPACITY];
};

static struct reboot_state state;

static void receive_reboot(void *packet_data, void *argument)
{
    const struct sif_reboot_packet *packet = packet_data;
    struct reboot_state *reboot = argument;
    int length = packet->argument_length;
    int index;

    if (length < 0)
    {
        length = 0;
    }

    if (length >= SIF_REBOOT_ARGUMENT_CAPACITY)
    {
        length = SIF_REBOOT_ARGUMENT_CAPACITY - 1;
    }

    for (index = 0; index < length; ++index)
    {
        reboot->arguments[index] = packet->arguments[index];
    }

    reboot->arguments[length] = 0;
    reboot->mode = packet->mode;
    iop_set_event_flag_interrupt(reboot->event_flag, REBOOT_EVENT);
}

static void reboot_thread(MAYBE_UNUSED void *unused)
{
    if (!iop_sif_check_init())
    {
        iop_sif_init();
    }

    state.event_flag = iop_get_system_status_flag();
    iop_sif_init_command();
    iop_sif_add_command_handler(SIF_COMMAND_REBOOT, receive_reboot, &state);
    iop_kernel_printf("TealBios REBOOT service ready\n");
    iop_wait_event_flag(state.event_flag, REBOOT_EVENT, IOP_EVENT_WAIT_AND, 0);
    iop_sif_set_ms_flag(REBOOT_EE_ACKNOWLEDGE);
    iop_mmio_write32(IOP_DMAC_SIF1_CHCR, 0);
    iop_reboot_start(state.arguments, state.mode);
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    struct iop_thread_parameters parameters;
    int thread_id;

    iop_cpu_enable_interrupts();
    parameters.attributes = REBOOT_THREAD_ATTRIBUTES;
    parameters.option = 0;
    parameters.entry = reboot_thread;
    parameters.stack_size = REBOOT_THREAD_STACK_SIZE;
    parameters.priority = REBOOT_THREAD_PRIORITY;
    thread_id = iop_create_thread(&parameters);

    if (thread_id < 0 || iop_start_thread(thread_id, 0) < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    return IOP_MODULE_RESIDENT;
}
