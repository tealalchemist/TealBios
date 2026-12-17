// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/bit.h>
#include <common/compiler.h>
#include <ee/eenull/eenull.h>
#include <ee/hw/cop0.h>
#include <ee/kernel/syscall.h>
#include <ee/kernel/thread_context.h>

void kernel_set_gs_crt(s16 interlace, u16 mode, s16 frame);

enum
{
    THREAD_RUNNING = 1,
    THREAD_READY = 2,
    THREAD_WAITING = 4,
    THREAD_SUSPENDED = 8,
    THREAD_DORMANT = 16,
    THREAD_WAIT_SLEEP = 1,
    THREAD_WAIT_SEMAPHORE = 2,
    THREAD_LIMIT = THREAD_COUNT,
    SEMA_LIMIT = 256,
};

struct thread_record
{
    u32 state;
    u32 entry;
    u32 stack;
    u32 stack_size;
    u32 gp;
    u32 initial_priority;
    u32 priority;
    u32 attributes;
    u32 option;
    u32 context_address;
    u32 wait_semaphore;
    u32 ready_order;
    u32 wait_type;
    u32 wakeup_count;
    u32 heap_end;
    u32 next_free;
};
STATIC_ASSERT(sizeof(struct thread_record) == 64, "Thread record layout changed");

struct semaphore
{
    union
    {
        u32 count;
        u32 next_free;
    };
    u32 maximum;
    u32 attributes;
    u32 option;
    bool allocated;
};

STATIC_ASSERT(sizeof(struct semaphore) == 20, "Semaphore record layout changed");

extern struct thread_record kernel_threads[THREAD_LIMIT];
extern struct thread_fpu_context kernel_thread_fpu[THREAD_LIMIT];
extern struct semaphore kernel_semas[SEMA_LIMIT];
extern u32 kernel_running_thread;
extern void kernel_thread_exit();
extern u8 kernel_idle_stack[2048];
extern u32 kernel_ready_order;

// A preempted thread's context must outlive the shared interrupt stack.
static struct thread_context interrupt_contexts[THREAD_LIMIT]
    __attribute__((section(".kernel_thread_state")));

// Thread IDs 0 and 1 belong to the idle and initial threads.
static u32 next_unused_thread = 2;
static u32 first_recycled_thread __attribute__((section(".data")));
static u32 last_recycled_thread __attribute__((section(".data")));

s32 kernel_create_thread(const u32 *parameters)
{
    if (parameters == 0 || parameters[1] == 0 || (s32)parameters[3] <= 0 || parameters[5] >= EE_THREAD_PRIORITY_COUNT)
    {
        return -1;
    }

    u32 id;

    if (next_unused_thread < THREAD_LIMIT)
    {
        id = next_unused_thread++;
    }
    else
    {
        if (first_recycled_thread == 0)
        {
            return -1;
        }

        id = first_recycled_thread;
        first_recycled_thread = kernel_threads[id].next_free;

        if (first_recycled_thread == 0)
        {
            last_recycled_thread = 0;
        }
    }

    struct thread_record *thread = &kernel_threads[id];
    thread->state = THREAD_DORMANT;
    thread->entry = parameters[1];
    thread->stack = parameters[2];
    thread->stack_size = parameters[3];
    thread->gp = parameters[4];
    thread->initial_priority = parameters[5];
    thread->priority = parameters[5];
    thread->attributes = parameters[7];
    thread->option = parameters[8];
    thread->context_address = 0;
    thread->wait_semaphore = 0;
    thread->ready_order = 0;
    thread->wait_type = 0;
    thread->wakeup_count = 0;
    thread->heap_end = kernel_threads[kernel_running_thread].heap_end;
    thread->next_free = 0;
    return (s32)id;
}

static void recycle_thread(u32 id)
{
    struct thread_record *thread = &kernel_threads[id];
    thread->state = 0;
    thread->context_address = 0;
    thread->next_free = 0;

    if (last_recycled_thread != 0)
    {
        kernel_threads[last_recycled_thread].next_free = id;
    }
    else
    {
        first_recycled_thread = id;
    }

    last_recycled_thread = id;
}

static u32 next_unused_semaphore __attribute__((section(".data")));
// Recycled IDs are stored one-based so zero represents an empty list.
static u32 recycled_semaphore __attribute__((section(".data")));

void kernel_prepare_exec(u32 entry, u32 gp)
{
    for (u32 id = 2; id < next_unused_thread; ++id)
    {
        if (id != kernel_running_thread && kernel_threads[id].state != 0)
        {
            recycle_thread(id);
        }
    }

    for (u32 id = 0; id < next_unused_semaphore; ++id)
    {
        kernel_semas[id].allocated = false;
    }

    next_unused_semaphore = 0;
    recycled_semaphore = 0;

    struct thread_record *current = &kernel_threads[kernel_running_thread];
    current->entry = entry;
    current->gp = gp;
    current->initial_priority = 0;
    current->priority = 0;
    current->wait_type = 0;
    current->wait_semaphore = 0;
    current->wakeup_count = 0;
}

enum
{
    EXEC_ARG_LIMIT = 16, EXEC_ARG_BYTES = 1024
};

struct exec_arguments
{
    u32 count;
    u32 values[EXEC_ARG_LIMIT];
};
STATIC_ASSERT(sizeof(struct exec_arguments) == 68, "Startup argument layout changed");

extern struct exec_arguments kernel_exec_args;
extern char kernel_exec_strings[EXEC_ARG_BYTES];

s32 kernel_stage_exec_arguments(u32 count, const u32 *arguments)
{
    if (count > EXEC_ARG_LIMIT || (count != 0 && arguments == 0))
    {
        return -1;
    }

    u32 offsets[EXEC_ARG_LIMIT];
    u32 used = 0;

    for (u32 i = 0; i < count; ++i)
    {
        const char *source = (const char *)(uptr)(s32)arguments[i];

        if (source == 0)
        {
            return -1;
        }

        offsets[i] = used;

        do
        {
            if (used == EXEC_ARG_BYTES)
            {
                return -1;
            }

            ++used;
        } while (*source++ != '\0');
    }

    for (u32 i = 0; i < count; ++i)
    {
        const char *source = (const char *)(uptr)(s32)arguments[i];
        char *destination = kernel_exec_strings + offsets[i];
        u32 end;

        if (i + 1 == count)
        {
            end = used;
        }
        else
        {
            end = offsets[i + 1];
        }

        for (u32 byte = offsets[i]; byte < end; ++byte)
        {
            *destination++ = *source++;
        }

        kernel_exec_args.values[i] = (uptr)(kernel_exec_strings + offsets[i]);
    }

    kernel_exec_args.count = count;
    return 0;
}

u32 kernel_setup_thread(u32 gp, u32 stack, u32 size, u32 *arguments)
{
    struct thread_record *thread = &kernel_threads[kernel_running_thread];

    if (stack == (u32)-1)
    {
        stack = 0x01fff000 - size;
    }

    thread->stack = stack;
    thread->stack_size = size;
    thread->gp = gp;

    if (arguments != 0)
    {
        const u32 count = kernel_exec_args.count;
        arguments[0] = count;
        char *text = (char *)(arguments + 1 + EXEC_ARG_LIMIT);

        for (u32 i = 0; i < count; ++i)
        {
            const char *source = (const char *)(uptr)(s32)kernel_exec_args.values[i];
            arguments[i + 1] = (uptr)text;
            char byte;

            do
            {
                byte = *source++;
                *text++ = byte;
            } while (byte != '\0');
        }
    }

    return stack + size - THREAD_STACK_RESERVE;
}

u32 kernel_setup_heap(u32 base, s32 size)
{
    struct thread_record *thread = &kernel_threads[kernel_running_thread];

    if (size < 0)
    {
        thread->heap_end = thread->stack;
    }
    else
    {
        thread->heap_end = base + (u32)size;
    }

    return thread->heap_end;
}

u32 kernel_end_of_heap()
{
    return kernel_threads[kernel_running_thread].heap_end;
}

u32 kernel_thread_count()
{
    // The idle slot belongs to the kernel even before its first dispatch.
    u32 count = 1;

    for (u32 id = 1; id < next_unused_thread; ++id)
    {
        count += kernel_threads[id].state != 0;
    }

    return count;
}

u32 kernel_semaphore_count()
{
    u32 count = 0;

    for (u32 id = 0; id < SEMA_LIMIT; ++id)
    {
        count += kernel_semas[id].allocated;
    }

    return count;
}

static void enqueue_thread(struct thread_record *thread)
{
    thread->wait_type = 0;
    thread->ready_order = ++kernel_ready_order;
    thread->state = THREAD_READY;
}

static void finish_thread_wait(struct thread_record *thread)
{
    if ((thread->state & THREAD_SUSPENDED) != 0)
    {
        thread->wait_type = 0;
        thread->state = THREAD_SUSPENDED;
    }
    else
    {
        enqueue_thread(thread);
    }
}

static void cancel_thread_wait(struct thread_record *thread)
{
    struct thread_context *saved =
        (struct thread_context *)(uptr)thread->context_address;
    saved->registers[2].low = (u64)-1;
    finish_thread_wait(thread);
}

static bool start_thread(struct thread_record *thread, u32 argument, u32 status)
{
    if (thread->state != THREAD_DORMANT || thread->stack_size < THREAD_STACK_RESERVE)
    {
        return false;
    }

    const u32 stack_top = ALIGN_DOWN(thread->stack + thread->stack_size, 16);
    struct thread_context *context =
        (struct thread_context *)(uptr)(stack_top - THREAD_STACK_RESERVE);

    for (u32 index = 0; index < THREAD_CONTEXT_SIZE / sizeof(u32); ++index)
    {
        ((u32 *)context)[index] = 0;
    }

    u32 *fpu = (u32 *)&kernel_thread_fpu[thread - kernel_threads];

    for (u32 index = 0; index < THREAD_FPU_CONTEXT_SIZE / sizeof(u32); ++index)
    {
        fpu[index] = 0;
    }

    context->registers[4].low = argument;
    context->registers[28].low = thread->gp;
    context->registers[29].low = stack_top - 32;
    context->registers[30].low = stack_top - 32;
    context->registers[31].low = (u32)(uptr)kernel_thread_exit;
    context->status = status;
    context->pc = thread->entry;
    thread->context_address = (u32)(uptr)context;
    thread->priority = thread->initial_priority;
    thread->wakeup_count = 0;
    enqueue_thread(thread);
    return true;
}

static bool runs_before(u32 id, u32 best)
{
    if (best == 0 || kernel_threads[id].priority < kernel_threads[best].priority)
    {
        return true;
    }

    if (kernel_threads[id].priority != kernel_threads[best].priority)
    {
        return false;
    }

    return (s32)(kernel_threads[id].ready_order - kernel_threads[best].ready_order) < 0;
}

static u32 best_ready_thread()
{
    u32 best = 0;

    for (u32 id = 1; id < next_unused_thread; ++id)
    {
        if (kernel_threads[id].state == THREAD_READY)
        {
            if (runs_before(id, best))
            {
                best = id;
            }
        }
    }

    return best;
}

static bool semaphore_waiter(const struct thread_record *thread, u32 id)
{
    return (thread->state & THREAD_WAITING) != 0
        && thread->wait_type == THREAD_WAIT_SEMAPHORE
        && thread->wait_semaphore == id;
}

static struct thread_record *first_semaphore_waiter(u32 id)
{
    struct thread_record *first = 0;

    for (u32 i = 1; i < next_unused_thread; ++i)
    {
        struct thread_record *thread = &kernel_threads[i];

        if (semaphore_waiter(thread, id) && (first == 0 || (s32)(thread->ready_order - first->ready_order) < 0))
        {
            first = thread;
        }
    }

    return first;
}

static bool valid_semaphore(u32 id)
{
    return id < SEMA_LIMIT && kernel_semas[id].allocated;
}

static s32 create_semaphore(const u32 *parameters)
{
    if (parameters == 0 || (s32)parameters[2] < 0)
    {
        return -1;
    }

    u32 id;

    if (recycled_semaphore != 0)
    {
        id = recycled_semaphore - 1;
        recycled_semaphore = kernel_semas[id].next_free;
    }
    else
    {
        if (next_unused_semaphore == SEMA_LIMIT)
        {
            return -1;
        }

        id = next_unused_semaphore++;
    }

    kernel_semas[id] = (struct semaphore)
    {
        .count = parameters[2],
        .maximum = parameters[1],
        .attributes = parameters[4],
        .option = parameters[5],
        .allocated = true
    };

    return (s32)id;
}

static s32 delete_semaphore(u32 id)
{
    if (!valid_semaphore(id))
    {
        return -1;
    }

    struct thread_record *waiter;

    while ((waiter = first_semaphore_waiter(id)) != 0)
    {
        cancel_thread_wait(waiter);
    }

    kernel_semas[id].allocated = false;
    kernel_semas[id].next_free = recycled_semaphore;
    recycled_semaphore = id + 1;
    return (s32)id;
}

static s32 refer_semaphore(u32 id, u32 *status)
{
    if (!valid_semaphore(id) || status == 0)
    {
        return -1;
    }

    u32 waiters = 0;

    for (u32 waiter = 1; waiter < next_unused_thread; ++waiter)
    {
        waiters += semaphore_waiter(&kernel_threads[waiter], id);
    }

    status[0] = kernel_semas[id].count;
    status[1] = kernel_semas[id].maximum;
    // SCPH-39001 skips the initial-count field in the output descriptor.
    status[3] = waiters;
    status[4] = kernel_semas[id].attributes;
    status[5] = kernel_semas[id].option;
    return (s32)id;
}

static s32 signal_semaphore(u32 id)
{
    if (!valid_semaphore(id))
    {
        return -1;
    }

    struct thread_record *waiter = first_semaphore_waiter(id);

    if (waiter != 0)
    {
        finish_thread_wait(waiter);
        return (s32)id;
    }

    // SCPH-39001 reports the configured maximum but does not clamp signals.
    ++kernel_semas[id].count;
    return (s32)id;
}

static s32 refer_thread(u32 id, u32 *status)
{
    if (id >= THREAD_LIMIT)
    {
        return -1;
    }

    const struct thread_record *thread = &kernel_threads[id];

    if (status == 0)
    {
        return (s32)thread->state;
    }

    status[0] = thread->state;
    status[1] = thread->entry;
    status[2] = thread->stack;
    status[3] = thread->stack_size;
    status[4] = thread->gp;
    status[5] = thread->initial_priority;
    status[6] = thread->priority;
    status[7] = thread->attributes;
    status[8] = thread->option;

    if ((thread->state & THREAD_WAITING) != 0)
    {
        status[9] = thread->wait_type;
    }
    else
    {
        status[9] = 0;
    }

    if (status[9] == THREAD_WAIT_SEMAPHORE)
    {
        status[10] = thread->wait_semaphore;
    }
    else
    {
        status[10] = 0;
    }

    status[11] = thread->wakeup_count;
    return (s32)thread->state;
}

static struct thread_context *reschedule(struct thread_context *context, bool from_interrupt)
{
    const u32 running = kernel_running_thread;
    struct thread_record *current = &kernel_threads[running];
    const u32 next = best_ready_thread();

    if (current->state == THREAD_RUNNING && (next == 0 || !runs_before(next, running)))
    {
        return context;
    }

    struct thread_record *selected = &kernel_threads[next];

    if (next == 0 && selected->context_address == 0)
    {
        selected->state = THREAD_DORMANT;
        selected->entry = EE_NULL_ADDRESS;
        selected->stack = (u32)(uptr)kernel_idle_stack;
        selected->stack_size = sizeof(kernel_idle_stack);
        selected->initial_priority = EE_THREAD_PRIORITY_COUNT;
        start_thread(selected, 0, context->status);
    }

    if (current->state == THREAD_RUNNING)
    {
        // ICO's VBlank wait exposed this ordering rule. A DobieStation
        // trace showed the interrupted initializer requeued behind a peer,
        // which allocated the display buffers again. SCPH-39001's
        // dispatcher preserves the interrupted thread's list position.
        // Preemption by a higher priority preserves the running thread's
        // position among its peers. Wakeups and explicit yields enqueue anew.
        current->state = THREAD_READY;
    }

    if (current->state != 0)
    {
        if (from_interrupt)
        {
            // Copy aligned quadwords without a C runtime dependency.
            const u8 *source = (const u8 *)context;
            u8 *destination = (u8 *)&interrupt_contexts[running];
            for (u32 offset = 0; offset < sizeof(*context); offset += sizeof(qword))
            {
                __asm__ volatile(".set push\n\t"
                                 ".set noreorder\n\t"
                                 ".set nomacro\n\t"
                                 "lq $8, 0(%0)\n\t"
                                 "sq $8, 0(%1)\n\t"
                                 ".set pop"
                                 :: "r"(source + offset), "r"(destination + offset)
                                 : "$8", "memory");
            }
            context = &interrupt_contexts[running];
        }
        current->context_address = (u32)(uptr)context;
    }

    selected->state = THREAD_RUNNING;
    kernel_running_thread = next;
    struct thread_context *resume =
        (struct thread_context *)(uptr)selected->context_address;
    // The hardware interrupt lines are shared across all threads.
    resume->status = (resume->status & ~(u32)EE_COP0_STATUS_INTERRUPT_LINES)
                   | (context->status & EE_COP0_STATUS_INTERRUPT_LINES);
    return resume;
}

struct thread_context *kernel_reschedule_interrupt(struct thread_context *context)
{
    return reschedule(context, true);
}

// Calls that go straight back to the calling thread. Any other call may
// switch threads before it returns.
static bool returns_to_caller(s32 call)
{
    if (call < 0)
    {
        return true;
    }

    switch (call)
    {
    case EE_SYSCALL_I_TERMINATE_THREAD:
    case EE_SYSCALL_I_CHANGE_THREAD_PRIORITY:
    case EE_SYSCALL_I_ROTATE_THREAD_READY_QUEUE:
    case EE_SYSCALL_I_RELEASE_WAIT_THREAD:
    case EE_SYSCALL_REFER_THREAD_STATUS:
    case EE_SYSCALL_I_REFER_THREAD_STATUS:
    case EE_SYSCALL_I_WAKEUP_THREAD:
    case EE_SYSCALL_CANCEL_WAKEUP_THREAD:
    case EE_SYSCALL_I_CANCEL_WAKEUP_THREAD:
    case EE_SYSCALL_I_SUSPEND_THREAD:
    case EE_SYSCALL_I_RESUME_THREAD:
    case EE_SYSCALL_CREATE_SEMAPHORE:
    case EE_SYSCALL_POLL_SEMAPHORE:
    case EE_SYSCALL_I_POLL_SEMAPHORE:
    case EE_SYSCALL_REFER_SEMAPHORE_STATUS:
    case EE_SYSCALL_I_REFER_SEMAPHORE_STATUS:
    case EE_SYSCALL_I_DELETE_SEMAPHORE:
        return true;
    default:
        return false;
    }
}

struct thread_context *kernel_schedule(struct thread_context *context)
{
    const s32 call = (s32)context->registers[3].dwords[0];
    const u32 id = context->registers[4].dwords[0];
    const u32 value = context->registers[5].dwords[0];
    struct thread_record *current = &kernel_threads[kernel_running_thread];
    s32 result = -1;

    switch (call)
    {
    case EE_SYSCALL_SET_GS_CRT:
        kernel_set_gs_crt((s16)id, (u16)value, (s16)context->registers[6].dwords[0]);
        return context;
    case EE_SYSCALL_DELETE_THREAD:
        if (id > 1 && id < THREAD_LIMIT && kernel_threads[id].state == THREAD_DORMANT)
        {
            recycle_thread(id);
            result = (s32)id;
        }

        break;
    case EE_SYSCALL_START_THREAD:
        if (id > 1 && id < THREAD_LIMIT && start_thread(&kernel_threads[id], value, context->status))
        {
            result = (s32)id;
        }

        break;
    case EE_SYSCALL_EXIT_THREAD:
        if (kernel_running_thread > 1)
        {
            current->priority = current->initial_priority;
            current->state = THREAD_DORMANT;
        }

        break;
    case EE_SYSCALL_EXIT_DELETE_THREAD:
        if (kernel_running_thread > 1)
        {
            recycle_thread(kernel_running_thread);
        }

        break;
    case EE_SYSCALL_TERMINATE_THREAD:
    case EE_SYSCALL_I_TERMINATE_THREAD:
    case -EE_SYSCALL_I_TERMINATE_THREAD:
        if (id > 1 && id < THREAD_LIMIT && id != kernel_running_thread)
        {
            if (kernel_threads[id].state != 0 && kernel_threads[id].state != THREAD_DORMANT)
            {
                kernel_threads[id].priority = kernel_threads[id].initial_priority;
                kernel_threads[id].state = THREAD_DORMANT;
                kernel_threads[id].wait_type = 0;
                kernel_threads[id].wait_semaphore = 0;
                kernel_threads[id].wakeup_count = 0;
                kernel_threads[id].context_address = 0;
                result = (s32)id;
            }
        }

        break;
    case EE_SYSCALL_CHANGE_THREAD_PRIORITY:
    case EE_SYSCALL_I_CHANGE_THREAD_PRIORITY:
    case -EE_SYSCALL_I_CHANGE_THREAD_PRIORITY:
    {
        u32 target;

        if (id == 0)
        {
            target = kernel_running_thread;
        }
        else
        {
            target = id;
        }

        if (target < THREAD_LIMIT && value < EE_THREAD_PRIORITY_COUNT && kernel_threads[target].state != 0)
        {
            if (kernel_threads[target].state != THREAD_DORMANT)
            {
                result = (s32)kernel_threads[target].priority;
                kernel_threads[target].priority = value;

                if (kernel_threads[target].state == THREAD_READY)
                {
                    enqueue_thread(&kernel_threads[target]);
                }
                else if (kernel_threads[target].state == THREAD_RUNNING)
                {
                    // Forbidden Siren 2's alarm callback gives its request
                    // worker and main thread the same priority. SCPH-39001's
                    // iChangeThreadPriority removes and reinserts the running
                    // thread in the ready list. Preserve that order when the
                    // interrupt returns so the queued worker can run first.
                    kernel_threads[target].ready_order = ++kernel_ready_order;
                }
            }
        }

        break;
    }
    case EE_SYSCALL_ROTATE_THREAD_READY_QUEUE:
    case EE_SYSCALL_I_ROTATE_THREAD_READY_QUEUE:
    case -EE_SYSCALL_I_ROTATE_THREAD_READY_QUEUE:
    {
        if (id >= EE_THREAD_PRIORITY_COUNT)
        {
            break;
        }

        u32 first = 0;

        for (u32 candidate = 1; candidate < next_unused_thread; ++candidate)
        {
            const struct thread_record *thread = &kernel_threads[candidate];

            if (thread->state == THREAD_READY && thread->priority == id)
            {
                if (first == 0 || (s32)(thread->ready_order - kernel_threads[first].ready_order) < 0)
                {
                    first = candidate;
                }
            }
        }

        if (first != 0)
        {
            // The interrupt variant rotates the queue without yielding.
            if (call == EE_SYSCALL_ROTATE_THREAD_READY_QUEUE && current->priority == id)
            {
                enqueue_thread(current);
            }
            else
            {
                enqueue_thread(&kernel_threads[first]);
            }
        }

        result = (s32)id;
        break;
    }
    case EE_SYSCALL_REFER_THREAD_STATUS:
    case EE_SYSCALL_I_REFER_THREAD_STATUS:
    case -EE_SYSCALL_I_REFER_THREAD_STATUS:
        u32 thread_id;

        if (id == 0)
        {
            thread_id = kernel_running_thread;
        }
        else
        {
            thread_id = id;
        }

        result = refer_thread(thread_id,
                              (u32 *)(uptr)value);
        break;
    case EE_SYSCALL_RELEASE_WAIT_THREAD:
    case EE_SYSCALL_I_RELEASE_WAIT_THREAD:
    case -EE_SYSCALL_I_RELEASE_WAIT_THREAD:
        if (id > 0 && id < THREAD_LIMIT && kernel_threads[id].state != 0)
        {
            struct thread_record *thread = &kernel_threads[id];

            if ((thread->state & THREAD_WAITING) != 0)
            {
                cancel_thread_wait(thread);
            }

            result = (s32)id;
        }

        break;
    case EE_SYSCALL_SLEEP_THREAD:
        if (current->wakeup_count != 0)
        {
            --current->wakeup_count;
        }
        else
        {
            current->wait_type = THREAD_WAIT_SLEEP;
            current->state = THREAD_WAITING;
        }

        result = (s32)kernel_running_thread;
        break;
    case EE_SYSCALL_WAKEUP_THREAD:
    case EE_SYSCALL_I_WAKEUP_THREAD:
    case -EE_SYSCALL_I_WAKEUP_THREAD:
    {
        const u32 target = id;

        if (target > 0 && target < THREAD_LIMIT && target != kernel_running_thread)
        {
            struct thread_record *thread = &kernel_threads[target];

            if (thread->state != 0 && thread->state != THREAD_DORMANT)
            {
                if ((thread->state & THREAD_WAITING) != 0 && thread->wait_type == THREAD_WAIT_SLEEP)
                {
                    finish_thread_wait(thread);
                }
                else
                {
                    ++thread->wakeup_count;
                }

                result = (s32)target;
            }
        }

        break;
    }
    case EE_SYSCALL_CANCEL_WAKEUP_THREAD:
    case EE_SYSCALL_I_CANCEL_WAKEUP_THREAD:
    case -EE_SYSCALL_I_CANCEL_WAKEUP_THREAD:
    {
        u32 target;

        if (id == 0)
        {
            target = kernel_running_thread;
        }
        else
        {
            target = id;
        }

        if (target < THREAD_LIMIT && kernel_threads[target].state != 0)
        {
            result = (s32)kernel_threads[target].wakeup_count;
            kernel_threads[target].wakeup_count = 0;
        }

        break;
    }
    case EE_SYSCALL_SUSPEND_THREAD:
    case EE_SYSCALL_I_SUSPEND_THREAD:
    case -EE_SYSCALL_I_SUSPEND_THREAD:
        if (id > 0 && id < THREAD_LIMIT)
        {
            struct thread_record *thread = &kernel_threads[id];

            if (thread->state == THREAD_READY || thread->state == THREAD_RUNNING || thread->state == THREAD_WAITING)
            {
                thread->state = (thread->state & THREAD_WAITING) | THREAD_SUSPENDED;
                result = (s32)id;

                // A thread can observe its own suspended status before
                // the next blocking operation.
                if (id == kernel_running_thread)
                {
                    context->registers[2].low = id;
                    return context;
                }
            }
        }

        break;
    case EE_SYSCALL_RESUME_THREAD:
    case EE_SYSCALL_I_RESUME_THREAD:
    case -EE_SYSCALL_I_RESUME_THREAD:
        if (id > 0 && id < THREAD_LIMIT)
        {
            struct thread_record *thread = &kernel_threads[id];

            if ((thread->state & THREAD_SUSPENDED) != 0)
            {
                if ((thread->state & THREAD_WAITING) != 0)
                {
                    thread->state = THREAD_WAITING;
                }
                else
                {
                    enqueue_thread(thread);
                }

                result = (s32)id;
            }
        }

        break;
    case EE_SYSCALL_CREATE_SEMAPHORE:
        result = create_semaphore((const u32 *)(uptr)id);
        break;
    case EE_SYSCALL_DELETE_SEMAPHORE:
    case EE_SYSCALL_I_DELETE_SEMAPHORE:
    case -EE_SYSCALL_I_DELETE_SEMAPHORE:
        result = delete_semaphore(id);
        break;
    case EE_SYSCALL_REFER_SEMAPHORE_STATUS:
    case EE_SYSCALL_I_REFER_SEMAPHORE_STATUS:
    case -EE_SYSCALL_I_REFER_SEMAPHORE_STATUS:
        result = refer_semaphore(id, (u32 *)(uptr)value);
        break;
    case EE_SYSCALL_I_SIGNAL_SEMAPHORE:
    case -EE_SYSCALL_I_SIGNAL_SEMAPHORE:
        context->registers[2].low = (u64)(s64)signal_semaphore(id);
        return context;
    case EE_SYSCALL_SIGNAL_SEMAPHORE:
        result = signal_semaphore(id);
        break;
    case EE_SYSCALL_WAIT_SEMAPHORE:
    case EE_SYSCALL_POLL_SEMAPHORE:
    case EE_SYSCALL_I_POLL_SEMAPHORE:
    case -EE_SYSCALL_I_POLL_SEMAPHORE:
        if (valid_semaphore(id))
        {
            if (kernel_semas[id].count != 0)
            {
                --kernel_semas[id].count;
                // Acquiring an available semaphore does not schedule.
                context->registers[2].low = id;
                return context;
            }
            else if (call == EE_SYSCALL_WAIT_SEMAPHORE)
            {
                current->ready_order = ++kernel_ready_order;
                current->wait_semaphore = id;
                current->wait_type = THREAD_WAIT_SEMAPHORE;
                current->state = THREAD_WAITING;
                result = (s32)id;
            }
        }

        break;
    }

    context->registers[2].low = (u64)(s64)result;

    if (returns_to_caller(call))
    {
        return context;
    }

    return reschedule(context, false);
}
