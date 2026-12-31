// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// THREADMAN is the IOP thread scheduler. It exports threads (`thbase`,
// `thrdman`), event flags (`thevent`), semaphores (`thsemap`), message boxes
// (`thmsgbx`), and fixed and variable memory pools (`thfpool`, `thvpool`).

#include <common/compiler.h>
#include <common/log.h>
#include <common/types.h>
#include <iop/irx/module.h>
#include <iop/irx/errors.h>
#include <iop/intrman/intrman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/threadman/thbase.h>
#include <iop/threadman/thevent.h>
#include <iop/threadman/thfpool.h>
#include <iop/threadman/thmsgbx.h>
#include <iop/threadman/thsemap.h>
#include <iop/threadman/thvpool.h>

#include <iop/threadman/core.h>

// The idle post-boot thread sleeps in one-second periods.
#define IDLE_SLEEP_US 1000000

struct iop_module_identity _irx_id =
{
    .name = "Multi_Thread_Manager",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void *iop_thbase_exports();
extern void *iop_thrdman_exports();
extern void *iop_thevent_exports();
extern void *iop_thsemap_exports();
extern void *iop_thmsgbx_exports();
extern void *iop_thfpool_exports();
extern void *iop_thvpool_exports();

static int post_boot_enable_interrupts(MAYBE_UNUSED void *next, MAYBE_UNUSED int delayed)
{
    iop_cpu_enable_interrupts();
    log_info("post-boot interrupt state enabled");
    return IOP_ERROR_OK;
}

static int post_boot_scheduler(void *next, MAYBE_UNUSED int delayed)
{
    iop_cpu_enable_interrupts();
    iop_change_thread_priority(IOP_THREAD_SELF, IOP_THREAD_PRIORITY_LOWEST);

    if (*(void **)next == 0)
    {
        for (;;)
        {
            iop_delay_thread(IDLE_SLEEP_US);
        }
    }

    return IOP_ERROR_OK;
}

static int register_exports()
{
    void *libraries[] =
    {
        iop_thevent_exports(),
        iop_thsemap_exports(),
        iop_thmsgbx_exports(),
        iop_thfpool_exports(),
        iop_thvpool_exports(),
    };

    usize index;

    if (iop_register_non_auto_link_entries(iop_thrdman_exports()) != 0)
    {
        return IOP_ERROR;
    }

    if (iop_register_library_entries(iop_thbase_exports()) != 0)
    {
        return IOP_ERROR;
    }

    for (index = 0; index < ARRAY_SIZE(libraries); ++index)
    {
        if (iop_register_library_entries(libraries[index]) != 0)
        {
            return IOP_ERROR;
        }
    }

    return IOP_ERROR_OK;
}

int _start(MAYBE_UNUSED int argument_count, MAYBE_UNUSED char **arguments)
{
    struct iop_event_flag_parameters system_status =
    {
        .attributes = IOP_EVENT_MULTIPLE_WAITERS,
        .option = 0,
        .bits = 0,
    };

    int *boot_mode;

    if (register_exports() != IOP_ERROR_OK)
    {
        log_error("failed to register scheduler exports");
        return IOP_MODULE_NON_RESIDENT;
    }

    if (threadman_initialize() != IOP_ERROR_OK)
    {
        log_error("failed to initialize scheduler core");
        return IOP_MODULE_NON_RESIDENT;
    }

    threadman.system_status_flag = iop_create_event_flag(&system_status);

    if (threadman.system_status_flag < 0)
    {
        log_error("failed to create system status event flag: %d",
                  threadman.system_status_flag);
        return IOP_MODULE_NON_RESIDENT;
    }

    boot_mode = iop_query_boot_mode(4);

    if (boot_mode != 0)
    {
        iop_set_event_flag(threadman.system_status_flag,
                           1u << (*boot_mode & 3));
    }

    if (iop_add_post_boot_callback(post_boot_enable_interrupts, 2, 0) < 0)
    {
        log_error("failed to register scheduler post-boot callbacks");
        return IOP_MODULE_NON_RESIDENT;
    }

    if (iop_add_post_boot_callback(post_boot_scheduler, 3, 0) < 0)
    {
        log_error("failed to register scheduler post-boot callbacks");
        return IOP_MODULE_NON_RESIDENT;
    }

    iop_cpu_enable_interrupts();
    log_info("scheduler services ready");
    return IOP_MODULE_RESIDENT;
}

int iop_disable_thread_dispatch()
{
    return IOP_ERROR;
}

int iop_enable_thread_dispatch()
{
    return IOP_ERROR;
}

int iop_suspend_thread(MAYBE_UNUSED int thread_id)
{
    return IOP_ERROR;
}

int iop_suspend_thread_interrupt(MAYBE_UNUSED int thread_id)
{
    return IOP_ERROR;
}

int iop_resume_thread(MAYBE_UNUSED int thread_id)
{
    return IOP_ERROR;
}

int iop_resume_thread_interrupt(MAYBE_UNUSED int thread_id)
{
    return IOP_ERROR;
}
