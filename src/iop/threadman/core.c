// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/threadman/core.h>

#include <common/bit.h>
#include <common/compiler.h>
#include <common/log.h>
#include <iop/irx/errors.h>
#include <iop/heaplib/heaplib.h>
#include <iop/intrman/intrman.h>
#include <iop/intrman/syscall.h>
#include <iop/hw/cop0.h>
#include <iop/sysmem/sysmem.h>
#include <iop/threadman/thbase.h>
#include <iop/threadman/thevent.h>
#include <iop/threadman/thfpool.h>
#include <iop/threadman/thmsgbx.h>
#include <iop/threadman/thsemap.h>
#include <iop/threadman/thvpool.h>
#include <iop/timeman/timrman.h>

struct alarm
{
    struct object_tag tag;
    struct list_node queue;
    u64 target;
    u32 (*callback)(void *argument);
    void *argument;
};

struct wait_object
{
    u32 attributes;
    u32 waiter_count;
    struct list_node waiters;
    u32 option;
};

struct event_flag
{
    struct object_tag tag;
    struct wait_object wait;
    u32 bits;
    u32 initial_bits;
};

struct semaphore
{
    struct object_tag tag;
    struct wait_object wait;
    u32 count;
    u32 maximum_count;
    u32 initial_count;
};

struct message_box
{
    struct object_tag tag;
    struct wait_object wait;
    u32 message_count;
    struct iop_message *first;
    struct iop_message *last;
};

struct fixed_block
{
    struct fixed_block *next;
};

struct fixed_pool
{
    struct object_tag tag;
    struct wait_object wait;
    void *memory;
    struct fixed_block *free;
    u32 block_size;
    u32 block_count;
    u32 free_count;
};

struct variable_pool
{
    struct object_tag tag;
    struct wait_object wait;
    void *heap;
    u32 size;
};

enum
{
    THREAD_OBJECT_TAG = 1,
    SEMAPHORE_OBJECT_TAG,
    EVENT_OBJECT_TAG,
    MESSAGE_BOX_OBJECT_TAG,
    VARIABLE_POOL_OBJECT_TAG,
    FIXED_POOL_OBJECT_TAG,
    ALARM_OBJECT_TAG,
};

enum
{
    WAIT_SLEEP = 1,
    WAIT_DELAY = 2,
    WAIT_SEMAPHORE = 3,
    WAIT_EVENT_FLAG = 4,
    WAIT_MESSAGE_BOX = 5,
    WAIT_VARIABLE_POOL = 6,
    WAIT_FIXED_POOL = 7,
};

struct threadman_state threadman;

STATIC_ASSERT(sizeof(struct register_context) == 0x98,
              "INTRMAN register context ABI changed");
// A user-mode thread's attribute bit doubles as its initial KUP bit.
STATIC_ASSERT(IOP_THREAD_USER_MODE == IOP_COP0_STATUS_KUP, "user mode attribute is not KUP");

static void list_initialize(struct list_node *head)
{
    head->next = head;
    head->previous = head;
}

static bool list_is_empty(const struct list_node *head)
{
    return head->next == head;
}

static void list_insert_before(struct list_node *position,
                               struct list_node *node)
{
    node->next = position;
    node->previous = position->previous;
    position->previous->next = node;
    position->previous = node;
}

static void list_remove(struct list_node *node)
{
    if (node->next == 0 || node->previous == 0)
    {
        return;
    }

    node->previous->next = node->next;
    node->next->previous = node->previous;
    node->next = 0;
    node->previous = 0;
}

static struct thread *queue_thread(struct list_node *node)
{
    return (struct thread *)((u8 *)node - OFFSETOF(struct thread,
                                                              queue));
}

static struct alarm *queue_alarm(struct list_node *node)
{
    return (struct alarm *)((u8 *)node - OFFSETOF(struct alarm,
                                                            queue));
}

static void *read_global_pointer()
{
    void *value;
    __asm__ volatile("or %0, $gp, $zero" : "=r"(value));
    return value;
}

static u32 delay_complete(void *argument);
static int cancel_alarm(u32 (*callback)(void *argument), void *argument);

static void *error_pointer(int error)
{
    return (void *)(uptr)(u32)error;
}

// THREADMAN clients pass object IDs back to the exported services.
// The ROM and PS2SDK derive these IDs from heap addresses. TealBios
// issues positive IDs independently of memory placement and resolves
// them only against live objects of the requested type. Host checks
// covered 256 allocations at one address, stale IDs and wrong types.
// DobieStation reached the three game Start screens and the Theme Park
// Roller Coaster memory-card prompt with identical checkpoint captures.
enum { OBJECT_BUCKET_COUNT = 32 };
static struct object_tag *objects[OBJECT_BUCKET_COUNT];
static int last_object_id;

static int make_handle(struct thread *thread)
{
    return thread->tag.id;
}

static void *decode_object(int handle, u16 type)
{
    if (handle <= 0)
    {
        return 0;
    }

    unsigned bucket = (unsigned)handle % OBJECT_BUCKET_COUNT;

    for (struct object_tag *tag = objects[bucket]; tag != 0; tag = tag->next)
    {
        if (tag->id == handle)
        {
            if (tag->type == type)
            {
                return tag;
            }

            return 0;
        }
    }

    return 0;
}

static struct thread *decode_handle(int handle)
{
    return decode_object(handle, THREAD_OBJECT_TAG);
}

static void *allocate_object(usize size, u16 type)
{
    // Never recycle an ID while this instance of THREADMAN is running.
    if (last_object_id == __INT_MAX__)
    {
        return 0;
    }

    u8 *memory = iop_allocate_heap_memory(threadman.heap, size);

    if (memory == 0)
    {
        return 0;
    }

    for (usize index = 0; index < size; ++index)
    {
        memory[index] = 0;
    }

    struct object_tag *tag = (struct object_tag *)memory;
    tag->id = ++last_object_id;
    tag->type = type;
    unsigned bucket = (unsigned)tag->id % OBJECT_BUCKET_COUNT;
    tag->next = objects[bucket];
    objects[bucket] = tag;
    return memory;
}

static void free_object(void *object)
{
    struct object_tag *tag = object;
    unsigned bucket = (unsigned)tag->id % OBJECT_BUCKET_COUNT;
    struct object_tag **link = &objects[bucket];

    while (*link != tag)
    {
        link = &(*link)->next;
    }

    *link = tag->next;
    iop_free_heap_memory(threadman.heap, object);
}

// Stock THREADMAN and PS2SDK expose lower-number-first scheduling and
// rotation within a priority. Keep equal priorities contiguous in one
// list so the next runnable thread is always at its head.
// A preempted thread returns to the front of its priority group;
// starting, waking, and rotating put a thread at the back.
// DobieStation boot checkpoints matched the prior queue implementation:
// Dark Cloud, Dark Cloud 2 and BT3 Start screens, and Theme Park Roller
// Coaster's memory-card prompt.
static struct list_node *ready_at_or_after(unsigned priority)
{
    struct list_node *node = threadman.ready.next;

    while (node != &threadman.ready && queue_thread(node)->priority < priority)
    {
        node = node->next;
    }

    return node;
}

static struct thread *ready_first_at(unsigned priority)
{
    struct list_node *node = ready_at_or_after(priority);

    if (node == &threadman.ready || queue_thread(node)->priority != priority)
    {
        return 0;
    }

    return queue_thread(node);
}

static void ready_insert_back(struct thread *thread)
{
    list_insert_before(ready_at_or_after(thread->priority + 1), &thread->queue);
}

static void ready_insert_front(struct thread *thread)
{
    list_insert_before(ready_at_or_after(thread->priority), &thread->queue);
}

static int highest_ready_priority()
{
    if (list_is_empty(&threadman.ready))
    {
        return THREAD_PRIORITY_COUNT;
    }

    return queue_thread(threadman.ready.next)->priority;
}

static void select_next_thread()
{
    struct thread *current = threadman.current;
    int priority = highest_ready_priority();

    if (priority >= THREAD_PRIORITY_COUNT)
    {
        log_error("no runnable thread");
        threadman.next = current;
        return;
    }

    if (current->status == IOP_THREAD_RUNNING && current->priority <= priority)
    {
        threadman.next = current;
        return;
    }

    struct thread *next = queue_thread(threadman.ready.next);
    list_remove(&next->queue);
    next->status = IOP_THREAD_RUNNING;

    if (current->status == IOP_THREAD_RUNNING)
    {
        current->status = IOP_THREAD_READY;
        ready_insert_front(current);
    }

    threadman.next = next;
}

static struct register_context *switch_context(
    struct register_context *registers)
{
    struct thread *current = threadman.current;
    current->registers = registers;

    if ((uptr)registers < (uptr)current->stack)
    {
        log_error("thread %08x stack overflow: sp=%08x base=%08x",
                  (u32)make_handle(current), (u32)(uptr)registers,
                  (u32)(uptr)current->stack);
        __builtin_trap();
    }

    if (threadman.next == 0)
    {
        select_next_thread();
    }

    threadman.current = threadman.next;
    threadman.next = threadman.current;
    return threadman.current->registers;
}

static int should_preempt(MAYBE_UNUSED int unused)
{
    /* A null next pointer is an explicit request for switch_context() to
       select the highest-priority runnable thread. */
    return threadman.next != threadman.current;
}

static int leave_thread(int result, int secondary, int interrupt_state)
{
    register int a0 __asm__("a0") = result;
    register int a1 __asm__("a1") = secondary;
    register int a2 __asm__("a2") = interrupt_state;
    register int output __asm__("v0");

    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "addiu $v0, $zero, %[number]\n\t"
                     "syscall\n\t"
                     ".set pop"
                     : "=r"(output)
                     : "r"(a0), "r"(a1), "r"(a2), [number] "i"(IOP_SYSCALL_SCHEDULE)
                     : "memory");
    return output;
}

static void initialize_registers(struct thread *thread)
{
    thread->wait_type = 0;
    thread->wakeup_count = 0;
    thread->priority = thread->initial_priority;
    thread->registers->reserved0 = (u32)-2;
    thread->registers->stack_pointer = (u32)(uptr)(thread->registers + 1);
    thread->registers->frame_pointer = thread->registers->stack_pointer;
    thread->registers->return_address = (u32)(uptr)iop_exit_thread;
    thread->registers->global_pointer = (u32)(uptr)thread->global_pointer;
    thread->registers->status = IOP_COP0_STATUS_PREVIOUS_INTERRUPTS | (thread->attributes & IOP_THREAD_USER_MODE);
    thread->registers->program_counter = (u32)(uptr)thread->entry;
    thread->registers->interrupt_control = 1;
}

static int start_scheduled_thread(struct thread *thread, int interrupt_state)
{
    if (thread->priority < threadman.current->priority)
    {
        threadman.current->status = IOP_THREAD_READY;
        ready_insert_front(threadman.current);
        thread->status = IOP_THREAD_RUNNING;
        threadman.next = thread;
        return leave_thread(IOP_ERROR_OK, 0, interrupt_state);
    }

    thread->status = IOP_THREAD_READY;
    ready_insert_back(thread);
    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

static void wait_insert(struct wait_object *object, struct thread *thread)
{
    struct list_node *position = &object->waiters;

    if ((object->attributes & IOP_ATTRIBUTE_WAIT_PRIORITY) != 0)
    {
        position = object->waiters.next;

        while (position != &object->waiters && queue_thread(position)->priority <= thread->priority)
        {
            position = position->next;
        }
    }

    list_insert_before(position, &thread->queue);
    ++object->waiter_count;
}

static void make_thread_ready(struct thread *thread, int result,
                              int secondary)
{
    list_remove(&thread->queue);

    if (thread->registers != 0)
    {
        thread->registers->v0 = (u32)result;
        thread->registers->v1 = (u32)secondary;
    }

    thread->status = IOP_THREAD_READY;
    thread->wait_type = 0;
    thread->wait_object = 0;
    ready_insert_back(thread);
}

static int dispatch_after_wake(int interrupt_state)
{
    if (highest_ready_priority() < threadman.current->priority)
    {
        threadman.current->status = IOP_THREAD_READY;
        ready_insert_front(threadman.current);
        threadman.next = 0;
        return leave_thread(IOP_ERROR_OK, 0, interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

static void idle_thread(MAYBE_UNUSED void *argument)
{
    for (;;)
    {
        __asm__ volatile("sll $zero, $zero, 0");
    }
}

static u64 read_system_ticks()
{
    u32 counter = iop_get_timer_counter(threadman.timer);

    if (counter < threadman.last_counter)
    {
        ++threadman.time_high;
    }

    threadman.last_counter = counter;
    return ((u64)threadman.time_high << 32) | counter;
}

// Stock SCPH-39001 THREADMAN inserts a new alarm before the first
// strictly later deadline. Keep that order at dispatch by appending
// registrations and selecting the earliest deadline, first on ties.
// A host harness verified tie order and callback rescheduling. The
// DobieStation title and memory-card checkpoints matched the old queue.
static struct alarm *next_alarm()
{
    struct alarm *earliest = 0;

    for (struct list_node *node = threadman.alarms.next; node != &threadman.alarms; node = node->next)
    {
        struct alarm *alarm = queue_alarm(node);

        if (earliest == 0 || alarm->target < earliest->target)
        {
            earliest = alarm;
        }
    }

    return earliest;
}

static void program_next_alarm()
{
    struct alarm *alarm = next_alarm();

    if (alarm == 0)
    {
        iop_set_timer_compare(threadman.timer, 0xffffffff);
        return;
    }

    u64 now = read_system_ticks();
    u32 compare = (u32)alarm->target;

    if (alarm->target <= now + 74)
    {
        compare = (u32)now + 74;
    }

    iop_set_timer_compare(threadman.timer, compare);
}

static int timer_interrupt(MAYBE_UNUSED void *argument)
{
    u64 now = read_system_ticks();

    for (;;)
    {
        struct alarm *alarm = next_alarm();

        if (alarm == 0 || alarm->target > now)
        {
            break;
        }

        list_remove(&alarm->queue);
        u32 interval = alarm->callback(alarm->argument);

        if (interval == 0)
        {
            free_object(alarm);
        }
        else
        {
            alarm->target += interval;
            list_insert_before(&threadman.alarms, &alarm->queue);
        }
    }

    program_next_alarm();
    return 1;
}

static int initialize_timer()
{
    int interrupt;
    threadman.timer = iop_allocate_hardware_timer(1, 32, 1);

    if (threadman.timer < 0)
    {
        return threadman.timer;
    }

    interrupt = iop_get_hardware_timer_interrupt(threadman.timer);

    if (iop_register_interrupt_handler(interrupt, 1, timer_interrupt, 0) < 0)
    {
        return IOP_ERROR;
    }

    iop_set_timer_mode(threadman.timer, 0);
    iop_set_timer_counter(threadman.timer, 0);
    iop_set_timer_compare(threadman.timer, 0xffffffff);
    iop_set_timer_mode(threadman.timer, 0x70);
    return iop_enable_interrupt(interrupt);
}

int threadman_initialize()
{
    struct thread *idle;
    struct thread *current;
    int index;
    list_initialize(&threadman.ready);

    list_initialize(&threadman.all_threads);
    list_initialize(&threadman.dormant);
    list_initialize(&threadman.pending_delete);
    list_initialize(&threadman.alarms);
    threadman.heap = iop_create_heap(2048, IOP_HEAP_GROWABLE);

    if (threadman.heap == 0)
    {
        return IOP_ERROR_NO_MEMORY;
    }

    idle = allocate_object(sizeof(*idle), THREAD_OBJECT_TAG);

    if (idle == 0)
    {
        return IOP_ERROR_NO_MEMORY;
    }

    idle->stack_size = 512;
    idle->stack = iop_allocate_system_memory(IOP_ALLOCATE_HIGH, idle->stack_size, 0);

    if (idle->stack == 0)
    {
        return IOP_ERROR_NO_MEMORY;
    }

    idle->initial_priority = THREAD_PRIORITY_IDLE;
    idle->priority = THREAD_PRIORITY_IDLE;
    idle->attributes = IOP_THREAD_C;
    idle->status = IOP_THREAD_READY;
    idle->entry = idle_thread;
    idle->global_pointer = read_global_pointer();
    idle->registers = (struct register_context *)
        ((u8 *)idle->stack + idle->stack_size - THREAD_CONTEXT_RESERVATION);

    for (index = 0; index < THREAD_CONTEXT_RESERVATION; ++index)
    {
        ((u8 *)idle->registers)[index] = 0;
    }

    initialize_registers(idle);
    list_insert_before(&threadman.all_threads, &idle->all_threads);
    threadman.idle = idle;
    ready_insert_back(idle);

    current = allocate_object(sizeof(*current), THREAD_OBJECT_TAG);

    if (current == 0)
    {
        return IOP_ERROR_NO_MEMORY;
    }

    current->stack = iop_query_block_top_address(__builtin_frame_address(0));
    current->stack_size = (u32)iop_query_block_size(__builtin_frame_address(0));
    current->initial_priority = 8;
    current->priority = 1;
    current->attributes = IOP_THREAD_C;
    current->status = IOP_THREAD_RUNNING;
    current->global_pointer = read_global_pointer();
    list_insert_before(&threadman.all_threads, &current->all_threads);
    threadman.current = current;
    threadman.next = current;

    iop_set_new_context_callback(switch_context);
    iop_set_preemption_callback(should_preempt);

    if (initialize_timer() < 0)
    {
        return IOP_ERROR;
    }

    log_info("scheduler initialized: current=%08x idle=%08x",
             (u32)make_handle(current), (u32)make_handle(idle));
    return IOP_ERROR_OK;
}

void *iop_get_threadman_data()
{
    // Ordinal 3 remains callable and exposes implementation state.
    // Import scans found no users in SCPH-39001 or in the inspected
    // Dark Cloud reboot images.
    return &threadman;
}

int iop_get_system_status_flag()
{
    return threadman.system_status_flag;
}

int iop_create_thread(struct iop_thread_parameters *parameters)
{
    struct thread *thread;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (parameters == 0)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    const u32 known_attributes = IOP_THREAD_ASSEMBLY | IOP_THREAD_C | IOP_THREAD_USER_MODE
                               | IOP_THREAD_NO_FILL_STACK | IOP_THREAD_CLEAR_STACK;

    if ((parameters->attributes & ~known_attributes) != 0)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    if (parameters->priority > IOP_THREAD_PRIORITY_LOWEST)
    {
        return IOP_ERROR_ILLEGAL_PRIORITY;
    }

    if (((uptr)parameters->entry & 3) != 0)
    {
        return IOP_ERROR_ILLEGAL_ENTRY;
    }

    if (parameters->stack_size < IOP_THREAD_STACK_MINIMUM)
    {
        return IOP_ERROR_ILLEGAL_STACK_SIZE;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    thread = allocate_object(sizeof(*thread), THREAD_OBJECT_TAG);

    if (thread == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    parameters->stack_size = (parameters->stack_size + 255) & ~255u;
    thread->stack = iop_allocate_system_memory(IOP_ALLOCATE_HIGH, parameters->stack_size, 0);

    if (thread->stack == 0)
    {
        free_object(thread);
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    thread->entry = parameters->entry;
    thread->stack_size = parameters->stack_size;
    thread->initial_priority = parameters->priority;
    thread->attributes = parameters->attributes;
    thread->option = parameters->option;
    thread->status = IOP_THREAD_DORMANT;
    thread->global_pointer = read_global_pointer();
    list_insert_before(&threadman.all_threads, &thread->all_threads);
    list_insert_before(&threadman.dormant, &thread->queue);
    iop_cpu_resume_interrupts(interrupt_state);
    return make_handle(thread);
}

int iop_start_thread(int thread_id, void *argument)
{
    struct thread *thread;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (thread_id == 0)
    {
        return IOP_ERROR_ILLEGAL_THREAD;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    thread = decode_handle(thread_id);

    if (thread == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    if (thread->status != IOP_THREAD_DORMANT)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NOT_DORMANT;
    }

    thread->registers = (struct register_context *)
        ((u8 *)thread->stack + ALIGN_DOWN(thread->stack_size, 4) - THREAD_CONTEXT_RESERVATION);

    for (int index = 0; index < THREAD_CONTEXT_RESERVATION; ++index)
    {
        ((u8 *)thread->registers)[index] = 0;
    }

    thread->registers->a0 = (u32)(uptr)argument;
    initialize_registers(thread);
    list_remove(&thread->queue);
    return start_scheduled_thread(thread, interrupt_state);
}

int iop_get_thread_id()
{
    return make_handle(threadman.current);
}

int iop_change_thread_priority(int thread_id, int priority)
{
    struct thread *thread;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    if (thread_id == 0)
    {
        thread = threadman.current;
    }
    else
    {
        thread = decode_handle(thread_id);
    }

    if (thread == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    if (priority == 0)
    {
        priority = threadman.current->priority;
    }

    if (priority < IOP_THREAD_PRIORITY_HIGHEST || priority > IOP_THREAD_PRIORITY_LOWEST)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_ILLEGAL_PRIORITY;
    }

    if (thread == threadman.current && priority >= highest_ready_priority())
    {
        thread->priority = priority;
        thread->status = IOP_THREAD_READY;
        ready_insert_back(thread);
        threadman.next = 0;
        return leave_thread(IOP_ERROR_OK, 0, interrupt_state);
    }

    if (thread->status == IOP_THREAD_READY)
    {
        list_remove(&thread->queue);
    }

    thread->priority = priority;

    if (thread->status == IOP_THREAD_READY)
    {
        return start_scheduled_thread(thread, interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

static bool waits_by_priority(const struct thread *thread)
{
    const struct wait_object *object = thread->wait_object;

    if (thread->status != IOP_THREAD_WAITING || thread->wait_type == WAIT_DELAY)
    {
        return false;
    }

    return object != 0 && (object->attributes & IOP_ATTRIBUTE_WAIT_PRIORITY) != 0;
}

int iop_change_thread_priority_interrupt(int thread_id, int priority)
{
    struct thread *thread;

    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (thread_id == 0)
    {
        return IOP_ERROR_ILLEGAL_THREAD;
    }

    thread = decode_handle(thread_id);

    if (thread == 0)
    {
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    if (thread->status == IOP_THREAD_DORMANT)
    {
        return IOP_ERROR_DORMANT;
    }

    if (priority == 0)
    {
        priority = threadman.current->priority;
    }

    if (priority < IOP_THREAD_PRIORITY_HIGHEST || priority > IOP_THREAD_PRIORITY_LOWEST)
    {
        return IOP_ERROR_ILLEGAL_PRIORITY;
    }

    if (thread->status == IOP_THREAD_READY)
    {
        list_remove(&thread->queue);
    }
    else if (waits_by_priority(thread))
    {
        list_remove(&thread->queue);
    }

    thread->priority = (u16)priority;

    if (thread->status == IOP_THREAD_READY)
    {
        ready_insert_back(thread);
        threadman.next = 0;
    }
    else if (waits_by_priority(thread))
    {
        struct wait_object *object = thread->wait_object;
        --object->waiter_count;
        wait_insert(object, thread);
    }

    return IOP_ERROR_OK;
}

int iop_delete_thread(int thread_id)
{
    struct thread *thread;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (thread_id == 0)
    {
        return IOP_ERROR_ILLEGAL_THREAD;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    thread = decode_handle(thread_id);

    if (thread == 0 || thread == threadman.idle)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    if (thread->status != IOP_THREAD_DORMANT)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NOT_DORMANT;
    }

    list_remove(&thread->queue);
    list_remove(&thread->all_threads);
    iop_free_system_memory(thread->stack);
    free_object(thread);
    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

int iop_start_thread_args(int thread_id, int argument_size, void *arguments)
{
    struct thread *thread;
    u32 argument_offset;
    u32 register_offset;
    int interrupt_state;
    int index;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (thread_id == 0)
    {
        return IOP_ERROR_ILLEGAL_THREAD;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    thread = decode_handle(thread_id);

    if (thread == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    if (thread->status != IOP_THREAD_DORMANT)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NOT_DORMANT;
    }

    argument_offset = ALIGN_DOWN(thread->stack_size, 4) - ALIGN_UP((u32)argument_size, 4);

    if (argument_size > 0 && arguments != 0)
    {
        for (index = 0; index < argument_size; ++index)
        {
            ((u8 *)thread->stack)[argument_offset + index] =
                ((u8 *)arguments)[index];
        }
    }

    register_offset = argument_offset - THREAD_CONTEXT_RESERVATION;
    thread->registers = (struct register_context *)
        ((u8 *)thread->stack + register_offset);

    for (index = 0; index < THREAD_CONTEXT_RESERVATION; ++index)
    {
        ((u8 *)thread->registers)[index] = 0;
    }

    thread->registers->a0 = (u32)argument_size;
    thread->registers->a1 = (u32)(uptr)thread->stack + argument_offset;
    initialize_registers(thread);
    list_remove(&thread->queue);
    return start_scheduled_thread(thread, interrupt_state);
}

int iop_exit_thread()
{
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    threadman.current->status = IOP_THREAD_DORMANT;
    list_insert_before(&threadman.dormant, &threadman.current->queue);
    threadman.next = 0;
    leave_thread(0, 0, interrupt_state);
    __builtin_trap();
}

int iop_exit_delete_thread()
{
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    threadman.current->status = IOP_THREAD_DORMANT;
    list_insert_before(&threadman.pending_delete, &threadman.current->queue);
    threadman.next = 0;
    leave_thread(0, 0, interrupt_state);
    __builtin_trap();
}

static int terminate_thread(struct thread *thread)
{
    if (thread == 0 || thread == threadman.current || thread == threadman.idle)
    {
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    if (thread->status == IOP_THREAD_DORMANT)
    {
        return IOP_ERROR_DORMANT;
    }

    if (thread->status == IOP_THREAD_WAITING)
    {
        if (thread->wait_type == WAIT_DELAY)
        {
            cancel_alarm(delay_complete, thread);
        }
        else if (thread->wait_object != 0)
        {
            --((struct wait_object *)thread->wait_object)->waiter_count;
        }

        thread->wait_type = 0;
        thread->wait_object = 0;
    }

    list_remove(&thread->queue);
    thread->status = IOP_THREAD_DORMANT;
    list_insert_before(&threadman.dormant, &thread->queue);
    return IOP_ERROR_OK;
}

int iop_terminate_thread(int thread_id)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = terminate_thread(decode_handle(thread_id));
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

int iop_terminate_thread_interrupt(int thread_id)
{
    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    return terminate_thread(decode_handle(thread_id));
}

int iop_rotate_thread_ready_queue(int priority)
{
    struct thread *thread;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if ((u32)priority > IOP_THREAD_PRIORITY_LOWEST)
    {
        return IOP_ERROR_ILLEGAL_PRIORITY;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    if (priority == 0)
    {
        priority = threadman.current->priority;
    }

    thread = ready_first_at(priority);

    if (thread == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_OK;
    }

    if (priority != threadman.current->priority)
    {
        list_remove(&thread->queue);
        ready_insert_back(thread);
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_OK;
    }

    threadman.current->status = IOP_THREAD_READY;
    ready_insert_back(threadman.current);
    threadman.next = 0;
    return leave_thread(IOP_ERROR_OK, 0, interrupt_state);
}

int iop_rotate_thread_ready_queue_interrupt(int priority)
{
    struct thread *thread;

    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (priority != 0 && (u32)priority >= IOP_THREAD_PRIORITY_LOWEST)
    {
        return IOP_ERROR_ILLEGAL_PRIORITY;
    }

    if (priority == 0)
    {
        priority = (int)highest_ready_priority();

        if (threadman.current->priority < priority)
        {
            priority = threadman.current->priority;
        }
    }

    thread = ready_first_at(priority);

    if (thread == 0)
    {
        return IOP_ERROR_OK;
    }

    if (priority == threadman.current->priority)
    {
        threadman.current->status = IOP_THREAD_READY;
        ready_insert_back(threadman.current);
        threadman.next = 0;
    }
    else
    {
        list_remove(&thread->queue);
        ready_insert_back(thread);
    }

    return IOP_ERROR_OK;
}

static int release_wait_thread(struct thread *thread, bool interrupt,
                               int interrupt_state)
{
    if (thread == 0)
    {
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    if (thread == threadman.current)
    {
        return IOP_ERROR_ILLEGAL_THREAD;
    }

    if (thread->status != IOP_THREAD_WAITING)
    {
        return IOP_ERROR_NOT_WAITING;
    }

    if (thread->wait_type == WAIT_DELAY)
    {
        cancel_alarm(delay_complete, thread);
    }
    else if (thread->wait_object != 0)
    {
        --((struct wait_object *)thread->wait_object)->waiter_count;
    }

    make_thread_ready(thread, IOP_ERROR_RELEASED_WAIT, 0);

    if (interrupt)
    {
        threadman.next = 0;
        return IOP_ERROR_OK;
    }

    return dispatch_after_wake(interrupt_state);
}

int iop_release_wait_thread_interrupt(int thread_id)
{
    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (thread_id == 0)
    {
        return IOP_ERROR_ILLEGAL_THREAD;
    }

    return release_wait_thread(decode_handle(thread_id), true, 0);
}

int iop_release_wait_thread(int thread_id)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (thread_id == 0)
    {
        return IOP_ERROR_ILLEGAL_THREAD;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = release_wait_thread(decode_handle(thread_id), false,
                                 interrupt_state);

    if (result != IOP_ERROR_OK)
    {
        iop_cpu_resume_interrupts(interrupt_state);
    }

    return result;
}

int iop_sleep_thread()
{
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    if (threadman.current->wakeup_count != 0)
    {
        --threadman.current->wakeup_count;
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_OK;
    }

    threadman.current->status = IOP_THREAD_WAITING;
    threadman.current->wait_type = 1;
    threadman.next = 0;
    return leave_thread(IOP_ERROR_OK, 0, interrupt_state);
}

static int wake_thread(struct thread *thread, bool interrupt)
{
    if (thread == 0)
    {
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    if (thread->status == IOP_THREAD_DORMANT)
    {
        return IOP_ERROR_DORMANT;
    }

    if (thread->status == IOP_THREAD_WAITING && thread->wait_type == 1)
    {
        thread->status = IOP_THREAD_READY;
        thread->wait_type = 0;

        if (interrupt)
        {
            ready_insert_back(thread);

            if (thread->priority < threadman.current->priority)
            {
                threadman.next = 0;
            }

            return IOP_ERROR_OK;
        }

        return 1;
    }

    ++thread->wakeup_count;
    return IOP_ERROR_OK;
}

int iop_wakeup_thread(int thread_id)
{
    struct thread *thread;
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    thread = decode_handle(thread_id);
    result = wake_thread(thread, false);

    if (result == 1)
    {
        return start_scheduled_thread(thread, interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

int iop_wakeup_thread_interrupt(int thread_id)
{
    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    return wake_thread(decode_handle(thread_id), true);
}

int iop_cancel_wakeup_thread(int thread_id)
{
    struct thread *thread;
    int count;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    if (thread_id == 0)
    {
        thread = threadman.current;
    }
    else
    {
        thread = decode_handle(thread_id);
    }

    if (thread == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    count = thread->wakeup_count;
    thread->wakeup_count = 0;
    iop_cpu_resume_interrupts(interrupt_state);
    return count;
}

int iop_cancel_wakeup_thread_interrupt(int thread_id)
{
    struct thread *thread;
    int count;

    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (thread_id == 0)
    {
        return IOP_ERROR_ILLEGAL_THREAD;
    }

    thread = decode_handle(thread_id);

    if (thread == 0)
    {
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    count = thread->wakeup_count;
    thread->wakeup_count = 0;
    return count;
}

int iop_get_thread_id();

int iop_check_thread_stack()
{
    uptr stack_pointer = (uptr)__builtin_frame_address(0);
    return (int)(stack_pointer - (uptr)threadman.current->stack);
}

static void fill_thread_status(struct thread *thread,
                               struct iop_thread_status *status)
{
    status->attributes = thread->attributes;
    status->option = thread->option;
    status->status = thread->status;
    status->entry = thread->entry;
    status->stack = thread->stack;
    status->stack_size = thread->stack_size;
    status->global_pointer = thread->global_pointer;
    status->initial_priority = thread->initial_priority;
    status->current_priority = thread->priority;
    status->wait_type = thread->wait_type;

    if (thread->wait_object == 0)
    {
        status->wait_id = 0;
    }
    else
    {
        status->wait_id = (int)(uptr)thread->wait_object;
    }

    status->wakeup_count = thread->wakeup_count;
    status->register_context = (s32 *)thread->registers;
}

int iop_reference_thread_status(int thread_id,
                                struct iop_thread_status *status)
{
    struct thread *thread;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (status == 0)
    {
        return IOP_ERROR;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    if (thread_id == 0)
    {
        thread = threadman.current;
    }
    else
    {
        thread = decode_handle(thread_id);
    }

    if (thread == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    fill_thread_status(thread, status);
    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

int iop_reference_thread_status_interrupt(
    int thread_id, struct iop_thread_status *status)
{
    struct thread *thread;

    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (thread_id == 0)
    {
        return IOP_ERROR_ILLEGAL_THREAD;
    }

    if (status == 0)
    {
        return IOP_ERROR;
    }

    thread = decode_handle(thread_id);

    if (thread == 0)
    {
        return IOP_ERROR_UNKNOWN_THREAD;
    }

    fill_thread_status(thread, status);
    return IOP_ERROR_OK;
}

// Divide a 64-bit clock value without pulling in a compiler runtime helper.
static u64 divide_clock(u64 value, u32 divisor, u32 *remainder_out)
{
    u32 high = (u32)(value >> 32);
    u32 low = (u32)value;
    u32 remainder = high % divisor;
    u32 quotient = 0;

    for (int bit = 31; bit >= 0; --bit)
    {
        remainder = (remainder << 1) | ((low >> bit) & 1);

        if (remainder >= divisor)
        {
            remainder -= divisor;
            quotient |= 1u << bit;
        }
    }

    if (remainder_out != 0)
    {
        *remainder_out = remainder;
    }

    return ((u64)(high / divisor) << 32) | quotient;
}

void iop_microseconds_to_system_clock(u32 microseconds,
                                      struct iop_system_clock *clock)
{
    u64 ticks = divide_clock((u64)microseconds * 4608, 125, 0);
    clock->low = (u32)ticks;
    clock->high = (u32)(ticks >> 32);
}

void iop_system_clock_to_microseconds(struct iop_system_clock *clock,
                                      u32 *seconds, u32 *microseconds)
{
    u64 ticks = ((u64)clock->high << 32) | clock->low;
    u64 elapsed = divide_clock(ticks * 125, 4608, 0);
    u32 remainder;
    u64 whole_seconds = divide_clock(elapsed, 1000000, &remainder);

    if (seconds != 0)
    {
        *seconds = (u32)whole_seconds;
    }

    if (microseconds != 0)
    {
        *microseconds = remainder;
    }
}

int iop_get_system_time(struct iop_system_clock *clock)
{
    u64 ticks = read_system_ticks();

    if (clock != 0)
    {
        clock->low = (u32)ticks;
        clock->high = (u32)(ticks >> 32);
    }

    return IOP_ERROR_OK;
}

static struct alarm *find_alarm(u32 (*callback)(void *argument), void *argument)
{
    struct alarm *match = 0;

    for (struct list_node *node = threadman.alarms.next; node != &threadman.alarms; node = node->next)
    {
        struct alarm *alarm = queue_alarm(node);
        const bool same_alarm = alarm->callback == callback && alarm->argument == argument;

        if (same_alarm && (match == 0 || alarm->target < match->target))
        {
            match = alarm;
        }
    }

    return match;
}

static int schedule_alarm(struct iop_system_clock *clock,
                          u32 (*callback)(void *argument), void *argument)
{
    struct alarm *alarm;

    if (clock == 0 || callback == 0)
    {
        return IOP_ERROR;
    }

    if (find_alarm(callback, argument) != 0)
    {
        return IOP_ERROR_HANDLER_ALREADY_REGISTERED;
    }

    alarm = allocate_object(sizeof(*alarm), ALARM_OBJECT_TAG);

    if (alarm == 0)
    {
        return IOP_ERROR_NO_MEMORY;
    }

    alarm->target = read_system_ticks() +
        (((u64)clock->high << 32) | clock->low);
    alarm->callback = callback;
    alarm->argument = argument;
    list_insert_before(&threadman.alarms, &alarm->queue);
    program_next_alarm();
    // Stock thbase ordinals 35 and 36 report success with zero.
    return IOP_ERROR_OK;
}

int iop_set_alarm_interrupt(struct iop_system_clock *clock,
                            u32 (*callback)(void *argument), void *argument)
{
    // Stock ordinal 36 rejects thread context, even with IRQs masked.
    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    return schedule_alarm(clock, callback, argument);
}

int iop_set_alarm(struct iop_system_clock *clock,
                  u32 (*callback)(void *argument), void *argument)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = schedule_alarm(clock, callback, argument);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

static int cancel_alarm(u32 (*callback)(void *argument), void *argument)
{
    struct alarm *match = find_alarm(callback, argument);

    // SCPH-39001 thbase ordinals 37 and 38 return -105 for a missing match.
    if (match == 0)
    {
        return IOP_ERROR_HANDLER_NOT_FOUND;
    }

    list_remove(&match->queue);
    free_object(match);
    program_next_alarm();
    return IOP_ERROR_OK;
}

int iop_cancel_alarm_interrupt(u32 (*callback)(void *argument), void *argument)
{
    // Stock ordinal 38 returns -100 outside interrupt context.
    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    return cancel_alarm(callback, argument);
}

int iop_cancel_alarm(u32 (*callback)(void *argument), void *argument)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = cancel_alarm(callback, argument);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

static u32 delay_complete(void *argument)
{
    struct thread *thread = argument;
    thread->status = IOP_THREAD_READY;
    thread->wait_type = 0;
    ready_insert_back(thread);
    threadman.next = 0;
    return 0;
}

int iop_delay_thread(int microseconds)
{
    struct iop_system_clock delay;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (microseconds <= 0)
    {
        return IOP_ERROR_OK;
    }

    iop_microseconds_to_system_clock((u32)microseconds, &delay);
    iop_cpu_suspend_interrupts(&interrupt_state);

    if (schedule_alarm(&delay, delay_complete, threadman.current) < 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    threadman.current->status = IOP_THREAD_WAITING;
    threadman.current->wait_type = 2;
    threadman.next = 0;
    return leave_thread(IOP_ERROR_OK, 0, interrupt_state);
}

static bool event_matches(const struct event_flag *event, u32 bits, int mode)
{
    u32 shared = event->bits & bits;

    if ((mode & IOP_EVENT_WAIT_OR) != 0)
    {
        return shared != 0;
    }

    return shared == bits;
}

int iop_create_event_flag(struct iop_event_flag_parameters *parameters)
{
    struct event_flag *event;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (parameters == 0 || (parameters->attributes & ~(u32)IOP_EVENT_MULTIPLE_WAITERS) != 0)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    event = allocate_object(sizeof(*event), EVENT_OBJECT_TAG);

    if (event == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    event->wait.attributes = parameters->attributes;
    event->wait.option = parameters->option;
    list_initialize(&event->wait.waiters);
    event->bits = parameters->bits;
    event->initial_bits = parameters->bits;
    iop_cpu_resume_interrupts(interrupt_state);
    return event->tag.id;
}

int iop_delete_event_flag(int event_id)
{
    struct event_flag *event;
    int interrupt_state;
    bool woke = false;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    event = decode_object(event_id, EVENT_OBJECT_TAG);

    if (event == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_EVENT_FLAG;
    }

    while (!list_is_empty(&event->wait.waiters))
    {
        struct thread *thread = queue_thread(event->wait.waiters.next);
        make_thread_ready(thread, IOP_ERROR_WAIT_OBJECT_DELETED, 0);
        woke = true;
    }

    free_object(event);

    if (woke)
    {
        return dispatch_after_wake(interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

static int set_event_flag(struct event_flag *event, u32 bits, bool interrupt)
{
    struct list_node *node;

    if (bits == 0)
    {
        return IOP_ERROR_OK;
    }

    event->bits |= bits;
    node = event->wait.waiters.next;

    while (node != &event->wait.waiters && event->bits != 0)
    {
        struct thread *thread = queue_thread(node);
        u32 *result_bits;
        node = node->next;

        if (!event_matches(event, thread->event_bits, thread->event_mode))
        {
            continue;
        }

        result_bits = (u32 *)(uptr)thread->registers->v0;

        if (result_bits != 0)
        {
            *result_bits = event->bits;
        }

        if ((thread->event_mode & IOP_EVENT_WAIT_CLEAR) != 0)
        {
            event->bits = 0;
        }

        --event->wait.waiter_count;
        make_thread_ready(thread, IOP_ERROR_OK, 0);

        if (interrupt && thread->priority < threadman.current->priority)
        {
            threadman.next = 0;
        }
    }

    return IOP_ERROR_OK;
}

int iop_set_event_flag_interrupt(int event_id, u32 bits)
{
    struct event_flag *event;

    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    event = decode_object(event_id, EVENT_OBJECT_TAG);

    if (event == 0)
    {
        return IOP_ERROR_UNKNOWN_EVENT_FLAG;
    }

    return set_event_flag(event, bits, true);
}

int iop_set_event_flag(int event_id, u32 bits)
{
    struct event_flag *event;
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    event = decode_object(event_id, EVENT_OBJECT_TAG);

    if (event == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_EVENT_FLAG;
    }

    result = set_event_flag(event, bits, false);

    if (event->wait.waiter_count != 0 || highest_ready_priority() >= threadman.current->priority)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return result;
    }

    return dispatch_after_wake(interrupt_state);
}

static int clear_event_flag(int event_id, u32 bits)
{
    struct event_flag *event = decode_object(event_id, EVENT_OBJECT_TAG);

    if (event == 0)
    {
        return IOP_ERROR_UNKNOWN_EVENT_FLAG;
    }

    event->bits &= bits;
    return IOP_ERROR_OK;
}

int iop_clear_event_flag_interrupt(int event_id, u32 bits)
{
    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    return clear_event_flag(event_id, bits);
}

int iop_clear_event_flag(int event_id, u32 bits)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = clear_event_flag(event_id, bits);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

static int poll_event(struct event_flag *event, u32 bits, int mode,
                      u32 *result_bits)
{
    if (bits == 0)
    {
        return IOP_ERROR_EVENT_ILLEGAL_PATTERN;
    }

    if ((mode & ~(IOP_EVENT_WAIT_OR | IOP_EVENT_WAIT_CLEAR)) != 0)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    if (!event_matches(event, bits, mode))
    {
        return IOP_ERROR_EVENT_CONDITION;
    }

    if (result_bits != 0)
    {
        *result_bits = event->bits;
    }

    if ((mode & IOP_EVENT_WAIT_CLEAR) != 0)
    {
        event->bits = 0;
    }

    return IOP_ERROR_OK;
}

int iop_poll_event_flag(int event_id, u32 bits, int mode, u32 *result_bits)
{
    struct event_flag *event;
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    event = decode_object(event_id, EVENT_OBJECT_TAG);

    if (event == 0)
    {
        result = IOP_ERROR_UNKNOWN_EVENT_FLAG;
    }
    else
    {
        result = poll_event(event, bits, mode, result_bits);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

int iop_wait_event_flag(int event_id, u32 bits, int mode, u32 *result_bits)
{
    struct event_flag *event;
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    event = decode_object(event_id, EVENT_OBJECT_TAG);

    if (event == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_EVENT_FLAG;
    }

    if ((event->wait.attributes & IOP_EVENT_MULTIPLE_WAITERS) == 0 && event->wait.waiter_count != 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_EVENT_MULTIPLE_WAITERS;
    }

    result = poll_event(event, bits, mode, result_bits);

    if (result != IOP_ERROR_EVENT_CONDITION)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return result;
    }

    threadman.current->status = IOP_THREAD_WAITING;
    threadman.current->wait_type = WAIT_EVENT_FLAG;
    threadman.current->wait_object = &event->wait;
    threadman.current->event_bits = bits;
    threadman.current->event_mode = (u16)mode;
    wait_insert(&event->wait, threadman.current);
    threadman.next = 0;
    return leave_thread((int)(uptr)result_bits, 0, interrupt_state);
}

static void fill_event_status(struct event_flag *event,
                              struct iop_event_flag_status *status)
{
    status->attributes = event->wait.attributes;
    status->option = event->wait.option;
    status->initial_bits = event->initial_bits;
    status->current_bits = event->bits;
    status->waiting_threads = event->wait.waiter_count;
}

int iop_reference_event_flag_status_interrupt(
    int event_id, struct iop_event_flag_status *status)
{
    struct event_flag *event = decode_object(event_id, EVENT_OBJECT_TAG);

    if (event == 0)
    {
        return IOP_ERROR_UNKNOWN_EVENT_FLAG;
    }

    fill_event_status(event, status);
    return IOP_ERROR_OK;
}

int iop_reference_event_flag_status(
    int event_id, struct iop_event_flag_status *status)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = iop_reference_event_flag_status_interrupt(event_id, status);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

int iop_create_semaphore(struct iop_semaphore_parameters *parameters)
{
    struct semaphore *semaphore;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (parameters == 0 || (parameters->attributes & ~(IOP_ATTRIBUTE_WAIT_PRIORITY | 0x100u)) != 0)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    if (parameters->initial_count < 0 || parameters->maximum_count < 1)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    if (parameters->initial_count > parameters->maximum_count)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    semaphore = allocate_object(sizeof(*semaphore), SEMAPHORE_OBJECT_TAG);

    if (semaphore == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    semaphore->wait.attributes = parameters->attributes;
    semaphore->wait.option = parameters->option;
    list_initialize(&semaphore->wait.waiters);
    semaphore->count = parameters->initial_count;
    semaphore->initial_count = parameters->initial_count;
    semaphore->maximum_count = parameters->maximum_count;
    iop_cpu_resume_interrupts(interrupt_state);
    return semaphore->tag.id;
}

int iop_delete_semaphore(int semaphore_id)
{
    struct semaphore *semaphore;
    int interrupt_state;
    bool woke = false;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    semaphore = decode_object(semaphore_id, SEMAPHORE_OBJECT_TAG);

    if (semaphore == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_SEMAPHORE;
    }

    while (!list_is_empty(&semaphore->wait.waiters))
    {
        make_thread_ready(queue_thread(semaphore->wait.waiters.next),
                          IOP_ERROR_WAIT_OBJECT_DELETED, 0);
        woke = true;
    }

    free_object(semaphore);

    if (woke)
    {
        return dispatch_after_wake(interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

static int signal_semaphore(struct semaphore *semaphore, bool interrupt)
{
    if (!list_is_empty(&semaphore->wait.waiters))
    {
        struct thread *thread = queue_thread(semaphore->wait.waiters.next);
        --semaphore->wait.waiter_count;
        make_thread_ready(thread, IOP_ERROR_OK, 0);

        if (interrupt && thread->priority < threadman.current->priority)
        {
            threadman.next = 0;
        }

        return 1;
    }

    if (semaphore->count >= semaphore->maximum_count)
    {
        return IOP_ERROR_SEMAPHORE_OVERFLOW;
    }

    ++semaphore->count;
    return IOP_ERROR_OK;
}

int iop_signal_semaphore_interrupt(int semaphore_id)
{
    struct semaphore *semaphore;
    int result;

    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    semaphore = decode_object(semaphore_id, SEMAPHORE_OBJECT_TAG);

    if (semaphore == 0)
    {
        return IOP_ERROR_UNKNOWN_SEMAPHORE;
    }

    result = signal_semaphore(semaphore, true);

    if (result == 1)
    {
        return IOP_ERROR_OK;
    }

    return result;
}

int iop_signal_semaphore(int semaphore_id)
{
    struct semaphore *semaphore;
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    semaphore = decode_object(semaphore_id, SEMAPHORE_OBJECT_TAG);

    if (semaphore == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_SEMAPHORE;
    }

    result = signal_semaphore(semaphore, false);

    if (result == 1)
    {
        return dispatch_after_wake(interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

int iop_poll_semaphore(int semaphore_id)
{
    struct semaphore *semaphore;
    int result = IOP_ERROR_OK;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    semaphore = decode_object(semaphore_id, SEMAPHORE_OBJECT_TAG);

    if (semaphore == 0)
    {
        result = IOP_ERROR_UNKNOWN_SEMAPHORE;
    }
    else if (semaphore->count == 0)
    {
        result = IOP_ERROR_SEMAPHORE_ZERO;
    }
    else
    {
        --semaphore->count;
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

int iop_wait_semaphore(int semaphore_id)
{
    struct semaphore *semaphore;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    semaphore = decode_object(semaphore_id, SEMAPHORE_OBJECT_TAG);

    if (semaphore == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_SEMAPHORE;
    }

    if (semaphore->count != 0)
    {
        --semaphore->count;
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_OK;
    }

    threadman.current->status = IOP_THREAD_WAITING;
    threadman.current->wait_type = WAIT_SEMAPHORE;
    threadman.current->wait_object = &semaphore->wait;
    wait_insert(&semaphore->wait, threadman.current);
    threadman.next = 0;
    return leave_thread(IOP_ERROR_OK, 0, interrupt_state);
}

static void fill_semaphore_status(struct semaphore *semaphore,
                                  struct iop_semaphore_status *status)
{
    status->attributes = semaphore->wait.attributes;
    status->option = semaphore->wait.option;
    status->initial_count = semaphore->initial_count;
    status->maximum_count = semaphore->maximum_count;
    status->current_count = semaphore->count;
    status->waiting_threads = semaphore->wait.waiter_count;
}

int iop_reference_semaphore_status_interrupt(
    int semaphore_id, struct iop_semaphore_status *status)
{
    struct semaphore *semaphore =
        decode_object(semaphore_id, SEMAPHORE_OBJECT_TAG);

    if (semaphore == 0)
    {
        return IOP_ERROR_UNKNOWN_SEMAPHORE;
    }

    fill_semaphore_status(semaphore, status);
    return IOP_ERROR_OK;
}

int iop_reference_semaphore_status(
    int semaphore_id, struct iop_semaphore_status *status)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = iop_reference_semaphore_status_interrupt(semaphore_id, status);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

int iop_create_message_box(struct iop_message_box_parameters *parameters)
{
    struct message_box *box;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (parameters == 0 || (parameters->attributes & ~(u32)(IOP_ATTRIBUTE_WAIT_PRIORITY | IOP_MESSAGE_PRIORITY)) != 0)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    box = allocate_object(sizeof(*box), MESSAGE_BOX_OBJECT_TAG);

    if (box == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    box->wait.attributes = parameters->attributes;
    box->wait.option = parameters->option;
    list_initialize(&box->wait.waiters);
    iop_cpu_resume_interrupts(interrupt_state);
    return box->tag.id;
}

int iop_delete_message_box(int box_id)
{
    struct message_box *box;
    int interrupt_state;
    bool woke = false;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    box = decode_object(box_id, MESSAGE_BOX_OBJECT_TAG);

    if (box == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_MESSAGE_BOX;
    }

    while (!list_is_empty(&box->wait.waiters))
    {
        make_thread_ready(queue_thread(box->wait.waiters.next),
                          IOP_ERROR_WAIT_OBJECT_DELETED, 0);
        woke = true;
    }

    free_object(box);

    if (woke)
    {
        return dispatch_after_wake(interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

static void enqueue_message(struct message_box *box,
                            struct iop_message *message)
{
    struct iop_message **position = &box->first;
    bool append = (box->wait.attributes & IOP_MESSAGE_PRIORITY) == 0;

    if (box->last != 0)
    {
        struct iop_message **end = &box->last->next;

        if (append)
        {
            position = end;
        }
        else
        {
            while (position != end && (*position)->priority <= message->priority)
            {
                position = &(*position)->next;
            }
        }

        append = position == end;
    }

    message->next = *position;
    *position = message;

    if (box->last == 0 || append)
    {
        box->last = message;
    }

    // Status exposes the first message and callers can follow the ring.
    box->last->next = box->first;
    ++box->message_count;
}

static int send_message(struct message_box *box, struct iop_message *message,
                        bool interrupt)
{
    if (list_is_empty(&box->wait.waiters))
    {
        enqueue_message(box, message);
        return 0;
    }

    struct thread *thread = queue_thread(box->wait.waiters.next);
    struct iop_message **destination =
        (struct iop_message **)(uptr)thread->registers->v0;

    if (destination != 0)
    {
        *destination = message;
    }

    --box->wait.waiter_count;
    make_thread_ready(thread, IOP_ERROR_OK, 0);

    if (interrupt && thread->priority < threadman.current->priority)
    {
        threadman.next = 0;
    }

    return 1;
}

int iop_send_message_box_interrupt(int box_id, struct iop_message *message)
{
    struct message_box *box;

    if (iop_query_interrupt_context() == 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    box = decode_object(box_id, MESSAGE_BOX_OBJECT_TAG);

    if (box == 0)
    {
        return IOP_ERROR_UNKNOWN_MESSAGE_BOX;
    }

    send_message(box, message, true);
    return IOP_ERROR_OK;
}

int iop_send_message_box(int box_id, struct iop_message *message)
{
    struct message_box *box;
    int woke;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    box = decode_object(box_id, MESSAGE_BOX_OBJECT_TAG);

    if (box == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_MESSAGE_BOX;
    }

    woke = send_message(box, message, false);

    if (woke)
    {
        return dispatch_after_wake(interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

static int take_message(struct message_box *box, struct iop_message **message)
{
    struct iop_message *first;

    if (box->message_count == 0)
    {
        return IOP_ERROR_MESSAGE_BOX_EMPTY;
    }

    first = box->first;

    if (first == box->last)
    {
        box->first = 0;
        box->last = 0;
    }
    else
    {
        box->first = first->next;
        box->last->next = box->first;
    }

    --box->message_count;
    *message = first;
    return IOP_ERROR_OK;
}

int iop_poll_message_box(struct iop_message **message, int box_id)
{
    struct message_box *box;
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    box = decode_object(box_id, MESSAGE_BOX_OBJECT_TAG);

    if (box == 0)
    {
        result = IOP_ERROR_UNKNOWN_MESSAGE_BOX;
    }
    else
    {
        result = take_message(box, message);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

int iop_receive_message_box(struct iop_message **message, int box_id)
{
    struct message_box *box;
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    box = decode_object(box_id, MESSAGE_BOX_OBJECT_TAG);

    if (box == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_MESSAGE_BOX;
    }

    result = take_message(box, message);

    if (result == IOP_ERROR_OK)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return result;
    }

    threadman.current->status = IOP_THREAD_WAITING;
    threadman.current->wait_type = WAIT_MESSAGE_BOX;
    threadman.current->wait_object = &box->wait;
    wait_insert(&box->wait, threadman.current);
    threadman.next = 0;
    return leave_thread((int)(uptr)message, 0, interrupt_state);
}

static void fill_message_box_status(
    struct message_box *box, struct iop_message_box_status *status)
{
    status->attributes = box->wait.attributes;
    status->option = box->wait.option;
    status->waiting_threads = box->wait.waiter_count;
    status->message_count = box->message_count;
    status->first_message = box->first;
}

int iop_reference_message_box_status_interrupt(
    int box_id, struct iop_message_box_status *status)
{
    struct message_box *box = decode_object(box_id, MESSAGE_BOX_OBJECT_TAG);

    if (box == 0)
    {
        return IOP_ERROR_UNKNOWN_MESSAGE_BOX;
    }

    fill_message_box_status(box, status);
    return IOP_ERROR_OK;
}

int iop_reference_message_box_status(
    int box_id, struct iop_message_box_status *status)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = iop_reference_message_box_status_interrupt(box_id, status);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

static void fixed_pool_return(struct fixed_pool *pool, void *memory)
{
    struct fixed_block *block = memory;
    block->next = pool->free;
    pool->free = block;
    ++pool->free_count;
}

static void *fixed_pool_take(struct fixed_pool *pool)
{
    struct fixed_block *block = pool->free;

    if (block != 0)
    {
        pool->free = block->next;
        --pool->free_count;
    }

    return block;
}

int iop_create_fixed_pool(struct iop_fixed_pool_parameters *parameters)
{
    struct fixed_pool *pool;
    u32 stride;
    u32 size;
    int interrupt_state;
    int index;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (parameters == 0 || parameters->block_size <= 0 || parameters->block_count <= 0)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    if ((parameters->attributes & ~(u32)(IOP_ATTRIBUTE_WAIT_PRIORITY | IOP_POOL_MEMORY_HIGH)) != 0)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    stride = ALIGN_UP((u32)parameters->block_size, 4);

    if (stride < sizeof(struct fixed_block) || (u32)parameters->block_count > ~0u / stride)
    {
        return IOP_ERROR_ILLEGAL_MEMORY_SIZE;
    }

    size = stride * parameters->block_count;
    iop_cpu_suspend_interrupts(&interrupt_state);
    pool = allocate_object(sizeof(*pool), FIXED_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    int placement = IOP_ALLOCATE_LOW;

    if ((parameters->attributes & IOP_POOL_MEMORY_HIGH) != 0)
    {
        placement = IOP_ALLOCATE_HIGH;
    }

    pool->memory = iop_allocate_system_memory(placement, size, 0);

    if (pool->memory == 0)
    {
        free_object(pool);
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    pool->wait.attributes = parameters->attributes;
    pool->wait.option = parameters->option;
    list_initialize(&pool->wait.waiters);
    pool->block_size = parameters->block_size;
    pool->block_count = parameters->block_count;

    for (index = parameters->block_count - 1; index >= 0; --index)
    {
        fixed_pool_return(pool, (u8 *)pool->memory + index * stride);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return pool->tag.id;
}

static void *poll_fixed_pool(int pool_id)
{
    struct fixed_pool *pool = decode_object(pool_id, FIXED_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        return error_pointer(IOP_ERROR_UNKNOWN_FIXED_POOL);
    }

    void *memory = fixed_pool_take(pool);

    if (memory == 0)
    {
        return error_pointer(IOP_ERROR_NO_MEMORY);
    }

    return memory;
}

void *iop_poll_fixed_pool_interrupt(int pool_id)
{
    if (iop_query_interrupt_context() == 0)
    {
        return error_pointer(IOP_ERROR_ILLEGAL_CONTEXT);
    }

    return poll_fixed_pool(pool_id);
}

void *iop_poll_fixed_pool(int pool_id)
{
    void *result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return error_pointer(IOP_ERROR_ILLEGAL_CONTEXT);
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = poll_fixed_pool(pool_id);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

void *iop_allocate_fixed_pool(int pool_id)
{
    struct fixed_pool *pool;
    void *memory;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return error_pointer(IOP_ERROR_ILLEGAL_CONTEXT);
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    pool = decode_object(pool_id, FIXED_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return error_pointer(IOP_ERROR_UNKNOWN_FIXED_POOL);
    }

    memory = fixed_pool_take(pool);

    if (memory != 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return memory;
    }

    threadman.current->status = IOP_THREAD_WAITING;
    threadman.current->wait_type = WAIT_FIXED_POOL;
    threadman.current->wait_object = &pool->wait;
    wait_insert(&pool->wait, threadman.current);
    threadman.next = 0;
    return error_pointer(leave_thread(IOP_ERROR_OK, 0, interrupt_state));
}

int iop_free_fixed_pool(int pool_id, void *memory)
{
    struct fixed_pool *pool;
    struct fixed_block *free_block;
    uptr offset;
    u32 stride;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    pool = decode_object(pool_id, FIXED_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_FIXED_POOL;
    }

    stride = ALIGN_UP(pool->block_size, 4);

    if ((uptr)memory < (uptr)pool->memory)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR;
    }

    offset = (uptr)memory - (uptr)pool->memory;

    if (offset >= (uptr)stride * pool->block_count || offset % stride != 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR;
    }

    free_block = pool->free;

    while (free_block != 0)
    {
        if (free_block == memory)
        {
            iop_cpu_resume_interrupts(interrupt_state);
            return IOP_ERROR;
        }

        free_block = free_block->next;
    }

    if (!list_is_empty(&pool->wait.waiters))
    {
        struct thread *thread = queue_thread(pool->wait.waiters.next);
        --pool->wait.waiter_count;
        make_thread_ready(thread, (int)(uptr)memory, 0);
        return dispatch_after_wake(interrupt_state);
    }

    fixed_pool_return(pool, memory);
    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

int iop_delete_fixed_pool(int pool_id)
{
    struct fixed_pool *pool;
    int interrupt_state;
    bool woke = false;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    pool = decode_object(pool_id, FIXED_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_FIXED_POOL;
    }

    while (!list_is_empty(&pool->wait.waiters))
    {
        make_thread_ready(queue_thread(pool->wait.waiters.next),
                          IOP_ERROR_WAIT_OBJECT_DELETED, 0);
        woke = true;
    }

    iop_free_system_memory(pool->memory);
    free_object(pool);

    if (woke)
    {
        return dispatch_after_wake(interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

static void fill_fixed_pool_status(struct fixed_pool *pool,
                                   struct iop_fixed_pool_status *status)
{
    status->attributes = pool->wait.attributes;
    status->option = pool->wait.option;
    status->block_size = pool->block_size;
    status->block_count = pool->block_count;
    status->free_blocks = pool->free_count;
    status->waiting_threads = pool->wait.waiter_count;
}

int iop_reference_fixed_pool_status_interrupt(
    int pool_id, struct iop_fixed_pool_status *status)
{
    struct fixed_pool *pool = decode_object(pool_id, FIXED_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        return IOP_ERROR_UNKNOWN_FIXED_POOL;
    }

    fill_fixed_pool_status(pool, status);
    return IOP_ERROR_OK;
}

int iop_reference_fixed_pool_status(
    int pool_id, struct iop_fixed_pool_status *status)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = iop_reference_fixed_pool_status_interrupt(pool_id, status);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

// SCPH-39001 THREADMAN returns -400 on allocation failure. Callers
// can distinguish exhausted memory from invalid parameters.
int iop_create_variable_pool(struct iop_variable_pool_parameters *parameters)
{
    struct variable_pool *pool;
    int interrupt_state;
    int free_size;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    if (parameters == 0 || (parameters->attributes & ~(u32)(IOP_ATTRIBUTE_WAIT_PRIORITY | IOP_POOL_MEMORY_HIGH)) != 0)
    {
        return IOP_ERROR_ILLEGAL_ATTRIBUTE;
    }

    if (parameters->size <= 0)
    {
        return IOP_ERROR_ILLEGAL_MEMORY_SIZE;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    pool = allocate_object(sizeof(*pool), VARIABLE_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    int heap_flags;

    if ((parameters->attributes & IOP_POOL_MEMORY_HIGH) != 0)
    {
        heap_flags = IOP_HEAP_HIGH;
    }
    else
    {
        heap_flags = 0;
    }

    pool->heap = iop_create_heap(parameters->size,
                                 heap_flags);

    if (pool->heap == 0)
    {
        free_object(pool);
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    free_size = iop_heap_total_free_size(pool->heap);

    if (free_size < 0)
    {
        iop_delete_heap(pool->heap);
        free_object(pool);
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_NO_MEMORY;
    }

    pool->wait.attributes = parameters->attributes;
    pool->wait.option = parameters->option;
    list_initialize(&pool->wait.waiters);
    pool->size = (u32)free_size;
    iop_cpu_resume_interrupts(interrupt_state);
    return pool->tag.id;
}

static void *poll_variable_pool(int pool_id, int size)
{
    struct variable_pool *pool =
        decode_object(pool_id, VARIABLE_POOL_OBJECT_TAG);
    void *memory;

    if (pool == 0)
    {
        return error_pointer(IOP_ERROR_UNKNOWN_VARIABLE_POOL);
    }

    if (size <= 0 || (u32)size > pool->size)
    {
        return error_pointer(IOP_ERROR_ILLEGAL_MEMORY_SIZE);
    }

    memory = iop_allocate_heap_memory(pool->heap, (usize)size);

    if (memory == 0)
    {
        return error_pointer(IOP_ERROR_NO_MEMORY);
    }

    return memory;
}

void *iop_poll_variable_pool_interrupt(int pool_id, int size)
{
    if (iop_query_interrupt_context() == 0)
    {
        return error_pointer(IOP_ERROR_ILLEGAL_CONTEXT);
    }

    return poll_variable_pool(pool_id, size);
}

void *iop_poll_variable_pool(int pool_id, int size)
{
    void *result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return error_pointer(IOP_ERROR_ILLEGAL_CONTEXT);
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = poll_variable_pool(pool_id, size);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}

void *iop_allocate_variable_pool(int pool_id, int size)
{
    struct variable_pool *pool;
    void *memory;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return error_pointer(IOP_ERROR_ILLEGAL_CONTEXT);
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    pool = decode_object(pool_id, VARIABLE_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return error_pointer(IOP_ERROR_UNKNOWN_VARIABLE_POOL);
    }

    if (size <= 0 || (u32)size > pool->size)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return error_pointer(IOP_ERROR_ILLEGAL_MEMORY_SIZE);
    }

    memory = iop_allocate_heap_memory(pool->heap, (usize)size);

    if (memory != 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return memory;
    }

    threadman.current->status = IOP_THREAD_WAITING;
    threadman.current->wait_type = WAIT_VARIABLE_POOL;
    threadman.current->wait_object = &pool->wait;
    threadman.current->event_bits = (u32)size;
    wait_insert(&pool->wait, threadman.current);
    threadman.next = 0;
    return error_pointer(leave_thread(size, 0, interrupt_state));
}

int iop_free_variable_pool(int pool_id, void *memory)
{
    struct variable_pool *pool;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    pool = decode_object(pool_id, VARIABLE_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_VARIABLE_POOL;
    }

    if (iop_free_heap_memory(pool->heap, memory) < 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR;
    }

    if (!list_is_empty(&pool->wait.waiters))
    {
        struct thread *thread = queue_thread(pool->wait.waiters.next);
        void *allocation = iop_allocate_heap_memory(
            pool->heap, (usize)thread->event_bits);

        if (allocation != 0)
        {
            --pool->wait.waiter_count;
            make_thread_ready(thread, (int)(uptr)allocation, 0);
            return dispatch_after_wake(interrupt_state);
        }
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

int iop_delete_variable_pool(int pool_id)
{
    struct variable_pool *pool;
    int interrupt_state;
    bool woke = false;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    pool = decode_object(pool_id, VARIABLE_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return IOP_ERROR_UNKNOWN_VARIABLE_POOL;
    }

    while (!list_is_empty(&pool->wait.waiters))
    {
        make_thread_ready(queue_thread(pool->wait.waiters.next),
                          IOP_ERROR_WAIT_OBJECT_DELETED, 0);
        woke = true;
    }

    iop_delete_heap(pool->heap);
    free_object(pool);

    if (woke)
    {
        return dispatch_after_wake(interrupt_state);
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return IOP_ERROR_OK;
}

static void fill_variable_pool_status(
    struct variable_pool *pool, struct iop_variable_pool_status *status)
{
    status->attributes = pool->wait.attributes;
    status->option = pool->wait.option;
    status->size = (int)pool->size;
    status->free_size = iop_heap_total_free_size(pool->heap);
    status->waiting_threads = (int)pool->wait.waiter_count;
}

int iop_reference_variable_pool_status_interrupt(
    int pool_id, struct iop_variable_pool_status *status)
{
    struct variable_pool *pool =
        decode_object(pool_id, VARIABLE_POOL_OBJECT_TAG);

    if (pool == 0)
    {
        return IOP_ERROR_UNKNOWN_VARIABLE_POOL;
    }

    fill_variable_pool_status(pool, status);
    return IOP_ERROR_OK;
}

int iop_reference_variable_pool_status(
    int pool_id, struct iop_variable_pool_status *status)
{
    int result;
    int interrupt_state;

    if (iop_query_interrupt_context() != 0)
    {
        return IOP_ERROR_ILLEGAL_CONTEXT;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = iop_reference_variable_pool_status_interrupt(pool_id, status);
    iop_cpu_resume_interrupts(interrupt_state);
    return result;
}
