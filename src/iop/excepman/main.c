// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// EXCEPMAN installs the IOP exception vectors and runs the handlers registered
// for each exception code, in priority order.

#include <common/compiler.h>
#include <common/log.h>
#include <common/types.h>
#include <iop/excepman/excepman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sysmem/sysmem.h>
#include <iop/shared/exception_mailbox.h>

enum
{
    EXCEPTION_COUNT = 16,
    HANDLERS_PER_POOL = 32,
    HANDLER_PRIORITY_MASK = 3,
    // Stock EXCEPMAN callers distinguish invalid exception codes from
    // missing or already registered handlers by these return values.
    EXCEPMAN_ERROR_ILLEGAL_EXCEPTION = -50,
    EXCEPMAN_ERROR_HANDLER_NOT_FOUND = -51,
    EXCEPMAN_ERROR_HANDLER_IN_USE = -52,
    // A TealBios allocation failure can occur when the link pool grows.
    EXCEPMAN_ERROR_OUT_OF_MEMORY = -53,
};

struct exception_link
{
    struct exception_link *next;
    uptr tagged_handler;
};

struct exception_manager_state
{
    volatile uptr *dispatch;
    struct exception_link *handlers[EXCEPTION_COUNT];
    struct iop_exception_handler *default_handler;
    struct exception_link *free_links;
};

struct iop_module_identity _irx_id =
{
    .name = "Exception_Manager",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void *iop_excepman_exports();
extern const u32 excepman_debug_vector[];
extern const u32 excepman_debug_vector_end[];
extern const u32 excepman_general_vector[];
extern const u32 excepman_general_vector_end[];
extern struct iop_exception_handler excepman_default_handler;

static struct exception_manager_state state;

static struct iop_exception_handler *untag_handler(uptr tagged)
{
    return (struct iop_exception_handler *)(tagged &
                                             ~(uptr)HANDLER_PRIORITY_MASK);
}

static int handler_priority(uptr tagged)
{
    return (int)(tagged & HANDLER_PRIORITY_MASK);
}

static struct exception_link *allocate_link()
{
    struct exception_link *link;
    int index;

    if (state.free_links == 0)
    {
        link = iop_allocate_system_memory(IOP_ALLOCATE_LOW,
                                          sizeof(*link) * HANDLERS_PER_POOL,
                                          0);

        if (link == 0)
        {
            return 0;
        }

        state.free_links = link;

        for (index = 0; index < HANDLERS_PER_POOL - 1; ++index)
        {
            link[index].next = &link[index + 1];
        }

        link[HANDLERS_PER_POOL - 1].next = 0;
    }

    link = state.free_links;
    state.free_links = link->next;
    return link;
}

static void release_link(struct exception_link *link)
{
    link->next = state.free_links;
    state.free_links = link;
}

static struct iop_exception_handler *continuation(const struct exception_link *link)
{
    // SCPH-39001 handlers jump through word zero to the next entry at +8.
    if (link != 0)
    {
        return (struct iop_exception_handler *)untag_handler(link->tagged_handler)->code;
    }

    return state.default_handler;
}

static void update_default_continuations()
{
    for (int exception = 0; exception < EXCEPTION_COUNT; ++exception)
    {
        struct exception_link *tail = state.handlers[exception];

        if (tail == 0)
        {
            state.dispatch[exception] = (uptr)state.default_handler;
            continue;
        }

        while (tail->next != 0)
        {
            tail = tail->next;
        }

        untag_handler(tail->tagged_handler)->next = state.default_handler;
    }
}

void *iop_get_exception_handlers_table()
{
    return &state;
}

int iop_register_priority_exception_handler(
    int exception, int priority, struct iop_exception_handler *handler)
{
    struct exception_link **cursor;
    struct exception_link *previous = 0;
    struct exception_link *link;

    if (handler->next != 0)
    {
        return EXCEPMAN_ERROR_HANDLER_IN_USE;
    }

    if ((u32)exception >= EXCEPTION_COUNT)
    {
        return EXCEPMAN_ERROR_ILLEGAL_EXCEPTION;
    }

    link = allocate_link();

    if (link == 0)
    {
        return EXCEPMAN_ERROR_OUT_OF_MEMORY;
    }

    // SCPH-39001 excepman export 5 masks priorities to two bits and
    // inserts before equal priorities. Keep that order for handler chaining.
    priority &= HANDLER_PRIORITY_MASK;
    link->tagged_handler = (uptr)handler | (uptr)priority;
    cursor = &state.handlers[exception];

    while (*cursor != 0 && handler_priority((*cursor)->tagged_handler) < priority)
    {
        previous = *cursor;
        cursor = &previous->next;
    }

    link->next = *cursor;
    handler->next = continuation(link->next);
    *cursor = link;

    if (previous != 0)
    {
        untag_handler(previous->tagged_handler)->next = continuation(link);
    }
    else
    {
        state.dispatch[exception] = (uptr)handler->code;
    }

    log_debug("registered exception=%d priority=%d handler=%08x",
              exception, priority, (u32)(uptr)handler);
    return 0;
}

int iop_register_exception_handler(int exception,
                                   struct iop_exception_handler *handler)
{
    return iop_register_priority_exception_handler(exception, 2, handler);
}

int iop_register_default_exception_handler(
    struct iop_exception_handler *handler)
{
    if (handler->next != 0)
    {
        return EXCEPMAN_ERROR_HANDLER_IN_USE;
    }

    handler->next = state.default_handler;
    state.default_handler = (struct iop_exception_handler *)handler->code;
    update_default_continuations();
    return 0;
}

int iop_release_exception_handler(int exception,
                                  struct iop_exception_handler *handler)
{
    struct exception_link **cursor;
    struct exception_link *previous = 0;

    if ((u32)exception >= EXCEPTION_COUNT)
    {
        return EXCEPMAN_ERROR_ILLEGAL_EXCEPTION;
    }

    cursor = &state.handlers[exception];

    while (*cursor != 0 && untag_handler((*cursor)->tagged_handler) != handler)
    {
        previous = *cursor;
        cursor = &previous->next;
    }

    if (*cursor == 0)
    {
        return EXCEPMAN_ERROR_HANDLER_NOT_FOUND;
    }

    struct exception_link *released = *cursor;
    *cursor = released->next;

    if (previous != 0)
    {
        untag_handler(previous->tagged_handler)->next = continuation(*cursor);
    }
    else
    {
        state.dispatch[exception] = (uptr)continuation(*cursor);
    }

    handler->next = 0;
    release_link(released);
    return 0;
}

int iop_release_default_exception_handler(
    struct iop_exception_handler *handler)
{
    struct iop_exception_handler **cursor = &state.default_handler;
    struct iop_exception_handler *code =
        (struct iop_exception_handler *)handler->code;

    while (*cursor != 0 && *cursor != code)
    {
        struct iop_exception_handler *owner =
            (struct iop_exception_handler *)((u8 *)(*cursor) -
                                             sizeof(void *) - sizeof(int));
        cursor = &owner->next;
    }

    if (*cursor == 0)
    {
        return EXCEPMAN_ERROR_HANDLER_NOT_FOUND;
    }

    *cursor = handler->next;
    handler->next = 0;
    update_default_continuations();
    return 0;
}

int iop_shutdown_exception_manager()
{
    return 0;
}

static void install_vector(uptr address, const u32 *source, const u32 *end)
{
    volatile u32 *destination = (volatile u32 *)address;

    while (source != end)
    {
        *destination++ = *source++;
    }
}

int iop_initialize_exception_manager()
{
    int exception;
    int result;

    for (exception = 0; exception < EXCEPTION_COUNT; ++exception)
    {
        state.handlers[exception] = 0;
    }

    state.dispatch = (volatile uptr *)IOP_EXCEPTION_DISPATCH;
    state.default_handler = 0;
    state.free_links = 0;

    // DobieStation showed byte-identical no-card prompts before and after
    // the chain update in Dark Cloud, Dark Cloud 2, Budokai Tenkaichi 3,
    // and Theme Park Roller Coaster. The first three also reached their
    // Start-button screens after accepting the no-card prompt.
    install_vector(0x40, excepman_debug_vector, excepman_debug_vector_end);
    install_vector(0x80, excepman_general_vector, excepman_general_vector_end);

    excepman_default_handler.next = 0;
    result = iop_register_default_exception_handler(
        &excepman_default_handler);

    if (result != 0)
    {
        return result;
    }

    log_info("initialized dispatch=%08x", IOP_EXCEPTION_DISPATCH);
    return 0;
}

int iop_reinitialize_exception_manager()
{
    iop_shutdown_exception_manager();
    return iop_initialize_exception_manager();
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    int result;

    result = iop_initialize_exception_manager();

    if (result != 0)
    {
        log_error("initialization failed: %d", result);
        return IOP_MODULE_NON_RESIDENT;
    }

    result = iop_register_library_entries(iop_excepman_exports());

    if (result != 0)
    {
        log_error("failed to register exports: %d", result);
        return IOP_MODULE_NON_RESIDENT;
    }

    log_info("exports registered");
    return IOP_MODULE_RESIDENT;
}
