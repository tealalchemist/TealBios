// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// VBLANK lets IOP threads wait for the start or end of vertical blank, and runs
// registered handlers on those interrupts.

#include <common/compiler.h>
#include <iop/intrman/intrman.h>
#include <iop/irx/errors.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/threadman/thevent.h>
#include <iop/threadman/thbase.h>

enum
{
    START_IRQ = 0,
    END_IRQ = 11,
    START_EDGE = 1,
    IN_BLANK = 2,
    END_EDGE = 4,
    OUTSIDE_BLANK = 8,
    CALLBACK_COUNT = 16,
    EVENT_PRIORITY = 128,
};

typedef int (*vblank_callback)(void *argument);

struct list
{
    struct list *next;
    struct list *previous;
};

struct callback_entry
{
    struct list link;
    int priority;
    vblank_callback function;
    void *argument;
};

static struct
{
    int event;
    u32 frames;
    struct list start;
    struct list end;
    struct list free;
    struct callback_entry callbacks[CALLBACK_COUNT];
} state;

struct iop_module_identity _irx_id =
{
    .name = "TealBios VBLANK",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};
extern void *iop_vblank_exports();

static void initialize_list(struct list *head)
{
    head->next = head;
    head->previous = head;
}

static void unlink(struct list *node)
{
    node->previous->next = node->next;
    node->next->previous = node->previous;
}

static void insert_before(struct list *position, struct list *node)
{
    node->previous = position->previous;
    node->next = position;
    position->previous->next = node;
    position->previous = node;
}

int vblank_register(int end, int priority, vblank_callback function,
                    void *argument)
{
    if (iop_query_interrupt_context())
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (!function)
    {
        return IOP_ERROR_HANDLER_ALREADY_REGISTERED;
    }

    int interrupts;
    iop_cpu_suspend_interrupts(&interrupts);
    struct list *head;

    if (end)
    {
        head = &state.end;
    }
    else
    {
        head = &state.start;
    }

    int result = IOP_ERROR_NO_MEMORY;

    if (state.free.next != &state.free)
    {
        struct list *position = head;
        result = 0;

        for (struct list *node = head->next; node != head; node = node->next)
        {
            struct callback_entry *entry = (struct callback_entry *)node;

            if (entry->function == function)
            {
                result = IOP_ERROR_HANDLER_ALREADY_REGISTERED;
                break;
            }

            if (position == head && priority < entry->priority)
            {
                position = node;
            }
        }

        if (result == 0)
        {
            struct callback_entry *entry =
                (struct callback_entry *)state.free.next;
            unlink(&entry->link);
            entry->priority = priority;
            entry->function = function;
            entry->argument = argument;
            insert_before(position, &entry->link);
        }
    }

    iop_cpu_resume_interrupts(interrupts);
    return result;
}

int vblank_release(int end, vblank_callback function)
{
    if (iop_query_interrupt_context())
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    int interrupts;
    iop_cpu_suspend_interrupts(&interrupts);
    struct list *head;

    if (end)
    {
        head = &state.end;
    }
    else
    {
        head = &state.start;
    }

    int result = IOP_ERROR_HANDLER_NOT_FOUND;

    for (struct list *node = head->next; node != head; node = node->next)
    {
        if (((struct callback_entry *)node)->function == function)
        {
            unlink(node);
            insert_before(&state.free, node);
            result = 0;
            break;
        }
    }

    iop_cpu_resume_interrupts(interrupts);
    return result;
}

void *vblank_get_state()
{
    return &state;
}

static int wake_start(MAYBE_UNUSED void *argument)
{
    iop_set_event_flag_interrupt(state.event, START_EDGE);
    iop_set_event_flag_interrupt(state.event, IN_BLANK);
    iop_clear_event_flag_interrupt(state.event, ~(START_EDGE | OUTSIDE_BLANK));
    return 1;
}

static int wake_end(MAYBE_UNUSED void *argument)
{
    iop_set_event_flag_interrupt(state.event, END_EDGE);
    iop_set_event_flag_interrupt(state.event, OUTSIDE_BLANK);
    iop_clear_event_flag_interrupt(state.event, ~(END_EDGE | IN_BLANK));
    return 1;
}

void vblank_wait_start()
{
    iop_wait_event_flag(state.event, START_EDGE, IOP_EVENT_WAIT_OR, 0);
}

void vblank_wait_end()
{
    iop_wait_event_flag(state.event, END_EDGE, IOP_EVENT_WAIT_OR, 0);
}

void vblank_wait_in()
{
    iop_wait_event_flag(state.event, IN_BLANK, IOP_EVENT_WAIT_OR, 0);
}

void vblank_wait_out()
{
    iop_wait_event_flag(state.event, OUTSIDE_BLANK, 1, 0);
}

static int dispatch(void *argument)
{
    struct list *head = argument;

    if (head == &state.start)
    {
        if (state.frames++ == 0)
        {
            iop_set_event_flag_interrupt(iop_get_system_status_flag(), 0x200);
        }
    }

    for (struct list *node = head->next; node != head;)
    {
        struct callback_entry *entry = (struct callback_entry *)node;
        node = node->next;

        if (entry->function(entry->argument) == 0)
        {
            unlink(&entry->link);
            insert_before(&state.free, &entry->link);
        }
    }

    return 1;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    struct iop_event_flag_parameters parameters = {.attributes = 2};
    initialize_list(&state.start);
    initialize_list(&state.end);
    initialize_list(&state.free);

    for (u32 index = 0; index < CALLBACK_COUNT; ++index)
    {
        insert_before(&state.free, &state.callbacks[index].link);
    }

    state.event = iop_create_event_flag(&parameters);

    if (state.event < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    vblank_register(0, EVENT_PRIORITY, wake_start, 0);
    vblank_register(1, EVENT_PRIORITY, wake_end, 0);

    int interrupts;
    iop_cpu_suspend_interrupts(&interrupts);

    if (iop_register_interrupt_handler(START_IRQ, 1, dispatch, &state.start) < 0)
    {
        goto fail;
    }

    if (iop_register_interrupt_handler(END_IRQ, 1, dispatch, &state.end) < 0)
    {
        goto release_start;
    }

    if (iop_register_library_entries(iop_vblank_exports()) != 0)
    {
        goto release_end;
    }

    iop_enable_interrupt(START_IRQ);
    iop_enable_interrupt(END_IRQ);
    iop_cpu_resume_interrupts(interrupts);
    return IOP_MODULE_RESIDENT;

release_end:
    iop_release_interrupt_handler(END_IRQ);
release_start:
    iop_release_interrupt_handler(START_IRQ);
fail:
    iop_cpu_resume_interrupts(interrupts);
    iop_delete_event_flag(state.event);
    return IOP_MODULE_NON_RESIDENT;
}
