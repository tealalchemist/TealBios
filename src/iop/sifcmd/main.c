// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// SIFCMD implements SIF commands and RPC on top of SIFMAN: command handlers,
// RPC servers, and the bind and call handshakes with the EE. Every IOP service
// the EE calls, such as FILEIO or CDVDFSV, is an RPC server here.

#include <common/compiler.h>
#include <common/log.h>
#include <common/types.h>
#include <ipc/sif.h>
#include <iop/intrman/intrman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sifcmd/sifcmd.h>
#include <iop/sifman/sifman.h>
#include <iop/sysclib/sysclib.h>
#include <iop/threadman/thbase.h>
#include <iop/threadman/thevent.h>
#include <iop/hw/sif.h>

enum
{
    // Wait between retries of a send or a pending RPC transfer.
    SIFCMD_RETRY_US = 100,
    SIF_COMMAND_HANDLER_LIMIT = 32,
    SIF_COMMAND_PACKET_SIZE = 128,
    SIF_RPC_PACKET_SIZE = 64,
    SIF_RPC_RESPONSE_COUNT = 32,
    SIF_EVENT_COMMAND_INITIALIZED = 0x00000100,
    SIF_EVENT_RPC_INITIALIZED = 0x00000800,
};

struct command_address_packet
{
    struct iop_sif_command_header header;
    u32 address;
};

struct command_register_packet
{
    struct iop_sif_command_header header;
    int index;
    u32 value;
};

struct rpc_packet_header
{
    struct iop_sif_command_header command;
    int record_id;
    void *packet_address;
    int rpc_id;
};

struct rpc_bind_packet
{
    struct rpc_packet_header header;
    struct iop_sif_rpc_client *client;
    int service_id;
};

struct rpc_call_packet
{
    struct rpc_packet_header header;
    struct iop_sif_rpc_client *client;
    int function;
    int send_size;
    void *receive_buffer;
    int receive_size;
    int receive_mode;
    struct iop_sif_rpc_server *server;
};

struct rpc_end_packet
{
    struct rpc_packet_header header;
    struct iop_sif_rpc_client *client;
    u32 command;
    struct iop_sif_rpc_server *server;
    void *buffer;
    void *copy_buffer;
};

struct rpc_data_packet
{
    struct rpc_packet_header header;
    void *client;
    void *source;
    void *destination;
    int size;
    u8 padding[20];
};

STATIC_ASSERT(sizeof(struct rpc_data_packet) == SIF_RPC_PACKET_SIZE,
              "SIF RPC data request ABI changed");

union rpc_response
{
    u8 bytes[SIF_RPC_PACKET_SIZE];
    struct rpc_end_packet end;
} ALIGN(16);

struct command_state
{
    u8 receive[SIF_COMMAND_PACKET_SIZE] ALIGN(16);
    struct iop_sif_command_handler_entry system[SIF_COMMAND_HANDLER_LIMIT];
    struct iop_sif_command_handler_entry *user;
    int user_count;
    u32 registers[SIF_COMMAND_HANDLER_LIMIT];
    u32 ee_receive_address;
    int event_flag;
    int initialized;
};

struct rpc_state
{
    struct iop_sif_rpc_queue *queues;
    union rpc_response responses[SIF_RPC_RESPONSE_COUNT];
    u32 next_response;
    int initialized;
};

// Keep the request in persistent memory until the EE acknowledges the DMA.
static struct rpc_data_packet data_request ALIGN(16);
static volatile int data_request_active;
static volatile int data_request_complete;

static struct command_state command_state ALIGN(16);
static struct rpc_state rpc_state ALIGN(16);

struct iop_module_identity _irx_id =
{
    .name = "TealBios SIFCMD",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void *iop_sifcmd_exports();

static union rpc_response *allocate_response()
{
    union rpc_response *response;
    int interrupt_state;

    iop_cpu_suspend_interrupts(&interrupt_state);
    response = &rpc_state.responses[
        rpc_state.next_response++ % SIF_RPC_RESPONSE_COUNT];
    iop_cpu_resume_interrupts(interrupt_state);
    memset(response, 0, sizeof(*response));
    return response;
}

static u32 send_command_internal(int command, void *packet_data,
                                 int packet_size, void *source,
                                 void *destination, int size,
                                 int interrupt_context)
{
    struct iop_sif_command_header *packet = packet_data;
    struct iop_sif_dma_transfer transfers[2];
    int count = 0;
    int interrupt_state;
    int result;

    if (packet == 0 || packet_size < SIF_COMMAND_HEADER_SIZE || packet_size > SIF_COMMAND_PACKET_LIMIT)
    {
        return 0;
    }

    if (size > 0)
    {
        if (source == 0 || destination == 0)
        {
            return 0;
        }

        transfers[count].source = source;
        transfers[count].destination = destination;
        transfers[count].size = size;
        transfers[count].attributes = 0;
        ++count;
        packet->destination = destination;
        packet->size = ((u32)size << 8) | (u32)packet_size;
    }
    else
    {
        packet->destination = 0;
        packet->size = (u32)packet_size;
    }

    packet->command = command;
    transfers[count].source = packet;
    transfers[count].destination = (void *)(uptr)command_state.ee_receive_address;
    transfers[count].size = packet_size;
    transfers[count].attributes = IOP_SIF_DMA_INTERRUPT_EE;
    ++count;

    if (command_state.ee_receive_address == 0)
    {
        return 0;
    }

    if (interrupt_context)
    {
        return (u32)iop_sif_set_dma(transfers, count);
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    result = iop_sif_set_dma(transfers, count);
    iop_cpu_resume_interrupts(interrupt_state);
    return (u32)result;
}

static void change_address(void *packet_data, MAYBE_UNUSED void *argument)
{
    struct command_address_packet *packet = packet_data;
    command_state.ee_receive_address = packet->address;
    log_debug("EE command address=%08x", packet->address);
}

static void set_register(void *packet_data, MAYBE_UNUSED void *argument)
{
    struct command_register_packet *packet = packet_data;

    if ((u32)packet->index < SIF_COMMAND_HANDLER_LIMIT)
    {
        command_state.registers[packet->index] = packet->value;
    }
}

static void initialize_from_ee(void *packet_data, MAYBE_UNUSED void *argument)
{
    struct command_address_packet *packet = packet_data;

    if (packet->header.option != 0)
    {
        iop_set_event_flag_interrupt(command_state.event_flag,
                                     SIF_EVENT_RPC_INITIALIZED);
        return;
    }

    command_state.ee_receive_address = packet->address;
    iop_sif_set_ms_flag(SIF_STATUS_COMMAND_INITIALIZED);
    iop_set_event_flag_interrupt(command_state.event_flag,
                                 SIF_EVENT_COMMAND_INITIALIZED);
    log_debug("command handshake received: address=%08x",
              packet->address);
}

static struct iop_sif_rpc_server *find_server(int service_id)
{
    struct iop_sif_rpc_queue *queue;
    struct iop_sif_rpc_server *server;

    for (queue = rpc_state.queues; queue != 0; queue = queue->next)
    {
        for (server = queue->link; server != 0; server = server->link)
        {
            if (server->service_id == service_id)
            {
                return server;
            }
        }
    }

    return 0;
}

static void receive_bind(void *packet_data, MAYBE_UNUSED void *argument)
{
    struct rpc_bind_packet *request = packet_data;
    union rpc_response *response = allocate_response();
    struct iop_sif_rpc_server *server = find_server(request->service_id);

    response->end.header.packet_address = request->header.packet_address;
    response->end.client = request->client;
    response->end.command = SIF_COMMAND_RPC_BIND;
    response->end.server = server;

    if (server != 0)
    {
        response->end.buffer = server->buffer;
    }
    else
    {
        response->end.buffer = 0;
    }

    if (send_command_internal(SIF_COMMAND_RPC_END, response, sizeof(*response), 0, 0, 0, 1) == 0)
    {
        log_warning("RPC bind response dropped: sid=%08x",
                    (u32)request->service_id);
    }
}

static void receive_call(void *packet_data, MAYBE_UNUSED void *argument)
{
    struct rpc_call_packet *request = packet_data;
    struct iop_sif_rpc_server *server = request->server;
    struct iop_sif_rpc_queue *queue;

    if (server == 0 || server->queue == 0)
    {
        log_warning("RPC call without server: function=%d", request->function);
        return;
    }

    queue = server->queue;
    // Preserve the request fields the RPC worker consumes from the shared
    // server record after dequeuing it.
    server->packet_address = request->header.packet_address;
    server->client = request->client;
    server->rpc_function = request->function;
    server->size = request->send_size;
    server->receive_buffer = request->receive_buffer;
    server->receive_size = request->receive_size;
    server->receive_mode = request->receive_mode;
    server->receive_id = request->header.rpc_id;
    server->next = 0;

    if (queue->start == 0)
    {
        queue->start = server;
    }
    else
    {
        queue->end->next = server;
    }

    queue->end = server;

    // A negative thread ID lets the caller poll the queue for requests.
    if (queue->thread_id >= 0 && !queue->active)
    {
        iop_wakeup_thread_interrupt(queue->thread_id);
    }
}

static void receive_data_end(void *packet_data, MAYBE_UNUSED void *argument)
{
    const struct rpc_end_packet *reply = packet_data;

    const bool complete_packet = (reply->header.command.size & 0xff) >= OFFSETOF(struct rpc_end_packet, server);
    const bool data_reply = reply->command == SIF_COMMAND_RPC_DATA;
    const bool same_request = (void *)reply->client == data_request.client
                              && reply->header.packet_address == &data_request;

    if (data_request_active && complete_packet && data_reply && same_request)
    {
        data_request_complete = 1;
    }
}

static int command_interrupt(MAYBE_UNUSED void *argument)
{
    u8 packet_copy[112] ALIGN(16);
    struct iop_sif_command_header *packet;
    struct iop_sif_command_handler_entry *entry = 0;
    u32 packet_size;
    u32 index;
    u32 word_count;
    u32 word;

    packet_size = command_state.receive[0];

    if (packet_size < SIF_COMMAND_HEADER_SIZE || packet_size > sizeof(packet_copy))
    {
        command_state.receive[0] = 0;
        iop_sif_set_dma_chain();
        return 1;
    }

    word_count = (packet_size + 3) >> 2;

    for (word = 0; word < word_count; ++word)
    {
        ((u32 *)packet_copy)[word] = ((volatile u32 *)command_state.receive)[word];
    }

    command_state.receive[0] = 0;
    iop_sif_set_dma_chain();
    iop_sif_set_sub_address((u32)(uptr)command_state.receive);

    packet = (struct iop_sif_command_header *)packet_copy;
    index = (u32)packet->command & ~SIF_COMMAND_SYSTEM;

    if (packet->command < 0)
    {
        if (index < SIF_COMMAND_HANDLER_LIMIT)
        {
            entry = &command_state.system[index];
        }
    }
    else if ((int)index < command_state.user_count)
    {
        entry = &command_state.user[index];
    }

    if (entry != 0 && entry->handler != 0)
    {
        entry->handler(packet, entry->argument);
    }
    else
    {
        log_warning("unhandled command=%08x", (u32)packet->command);
    }

    return 1;
}

void iop_sif_init_command()
{
    if (!command_state.initialized)
    {
        return;
    }

    log_debug("command handshake requested: sm=%08x ms=%08x sub=%08x",
              iop_sif_get_sm_flag(), iop_sif_get_ms_flag(),
              iop_sif_get_sub_address());
    iop_sif_set_sm_flag(SIF_STATUS_COMMAND_INITIALIZED);
    iop_wait_event_flag(command_state.event_flag,
                        SIF_EVENT_COMMAND_INITIALIZED, IOP_EVENT_WAIT_AND, 0);
    log_debug("command handshake complete");
}

void iop_sif_exit_command()
{
    int state;
    iop_disable_interrupt(IOP_INTERRUPT_DMA_SIF1, &state);
    iop_release_interrupt_handler(IOP_INTERRUPT_DMA_SIF1);
    command_state.initialized = 0;
}

u32 iop_sif_get_software_register(int index)
{
    if ((u32)index >= SIF_COMMAND_HANDLER_LIMIT)
    {
        return 0;
    }

    return command_state.registers[index];
}

void iop_sif_set_software_register(int index, u32 value)
{
    if ((u32)index < SIF_COMMAND_HANDLER_LIMIT)
    {
        command_state.registers[index] = value;
    }
}

void iop_sif_set_command_buffer(struct iop_sif_command_handler_entry *entries,
                                int count)
{
    command_state.user = entries;

    if (count > 0)
    {
        command_state.user_count = count;
    }
    else
    {
        command_state.user_count = 0;
    }
}

void iop_sif_set_system_command_buffer(
    struct iop_sif_command_handler_entry *entries, int count)
{
    int index;

    if (entries == 0 || count <= 0)
    {
        return;
    }

    if (count > SIF_COMMAND_HANDLER_LIMIT)
    {
        count = SIF_COMMAND_HANDLER_LIMIT;
    }

    for (index = 0; index < count; ++index)
    {
        command_state.system[index] = entries[index];
    }
}

void iop_sif_add_command_handler(int command,
                                 iop_sif_command_handler handler,
                                 void *argument)
{
    u32 index = (u32)command & ~SIF_COMMAND_SYSTEM;
    struct iop_sif_command_handler_entry *entry;

    if (command < 0)
    {
        if (index >= SIF_COMMAND_HANDLER_LIMIT)
        {
            return;
        }

        entry = &command_state.system[index];
    }
    else
    {
        if ((int)index >= command_state.user_count || command_state.user == 0)
        {
            return;
        }

        entry = &command_state.user[index];
    }

    entry->handler = handler;
    entry->argument = argument;
}

void iop_sif_remove_command_handler(int command)
{
    iop_sif_add_command_handler(command, 0, 0);
}

u32 iop_sif_send_command(int command, void *packet, int packet_size,
                         void *source, void *destination, int size)
{
    return send_command_internal(command, packet, packet_size, source,
                                 destination, size, 0);
}

u32 iop_sif_send_command_interrupt(int command, void *packet,
                                   int packet_size, void *source,
                                   void *destination, int size)
{
    return send_command_internal(command, packet, packet_size, source,
                                 destination, size, 1);
}

void iop_sif_init_rpc(MAYBE_UNUSED int mode)
{
    struct command_register_packet packet ALIGN(16);
    int interrupt_state;
    bool send_registration;

    iop_sif_init_command();
    iop_cpu_suspend_interrupts(&interrupt_state);
    send_registration = !rpc_state.initialized;

    if (send_registration)
    {
        iop_sif_add_command_handler(SIF_COMMAND_RPC_BIND, receive_bind, 0);
        iop_sif_add_command_handler(SIF_COMMAND_RPC_CALL, receive_call, 0);
        iop_sif_add_command_handler(SIF_COMMAND_RPC_END, receive_data_end, 0);
        rpc_state.initialized = 1;
    }

    iop_cpu_resume_interrupts(interrupt_state);

    if (send_registration)
    {
        memset(&packet, 0, sizeof(packet));
        packet.index = 0;
        packet.value = 1;

        while (iop_sif_send_command(SIF_COMMAND_SET_REGISTER, &packet, sizeof(packet), 0, 0, 0) == 0)
        {
            iop_delay_thread(SIFCMD_RETRY_US);
        }
    }

    iop_wait_event_flag(command_state.event_flag,
                        SIF_EVENT_RPC_INITIALIZED, IOP_EVENT_WAIT_AND, 0);
}

int iop_sif_bind_rpc(MAYBE_UNUSED struct iop_sif_rpc_client *client, MAYBE_UNUSED int service_id,
                     MAYBE_UNUSED int mode)
{
    return -1;
}

int iop_sif_call_rpc(MAYBE_UNUSED struct iop_sif_rpc_client *client, MAYBE_UNUSED int function,
                     MAYBE_UNUSED int mode, MAYBE_UNUSED void *send_buffer, MAYBE_UNUSED int send_size,
                     MAYBE_UNUSED void *receive_buffer, MAYBE_UNUSED int receive_size,
                     MAYBE_UNUSED void (*end_function)(void *argument),
                     MAYBE_UNUSED void *end_argument)
{
    return -1;
}

void iop_sif_set_rpc_queue(struct iop_sif_rpc_queue *queue, int thread_id)
{
    struct iop_sif_rpc_queue **link = &rpc_state.queues;
    int interrupt_state;
    iop_cpu_suspend_interrupts(&interrupt_state);
    memset(queue, 0, sizeof(*queue));
    queue->thread_id = thread_id;

    while (*link != 0)
    {
        link = &(*link)->next;
    }

    *link = queue;
    iop_cpu_resume_interrupts(interrupt_state);
}

void iop_sif_register_rpc(struct iop_sif_rpc_server *server, int service_id,
                          iop_sif_rpc_function function, void *buffer,
                          iop_sif_rpc_function copy_function, void *copy_buffer,
                          struct iop_sif_rpc_queue *queue)
{
    struct iop_sif_rpc_server **link = &queue->link;
    int interrupt_state;
    iop_cpu_suspend_interrupts(&interrupt_state);
    memset(server, 0, sizeof(*server));
    server->service_id = service_id;
    server->function = function;
    server->buffer = buffer;
    server->copy_function = copy_function;
    server->copy_buffer = copy_buffer;
    server->queue = queue;

    while (*link != 0)
    {
        link = &(*link)->link;
    }

    *link = server;
    iop_cpu_resume_interrupts(interrupt_state);
}

int iop_sif_check_rpc(struct iop_sif_rpc_client *client)
{
    return client != 0 && client->header.packet_address != 0;
}

struct iop_sif_rpc_server *iop_sif_get_next_request(
    struct iop_sif_rpc_queue *queue)
{
    struct iop_sif_rpc_server *server;
    int interrupt_state;
    iop_cpu_suspend_interrupts(&interrupt_state);
    server = queue->start;

    if (server != 0)
    {
        queue->start = server->next;

        if (queue->start == 0)
        {
            queue->end = 0;
        }

        server->next = 0;
        queue->active = 1;
    }
    else
    {
        queue->active = 0;
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return server;
}

void iop_sif_execute_request(struct iop_sif_rpc_server *server)
{
    union rpc_response *response;
    void *result;
    u32 transfer;

    result = server->function(server->rpc_function, server->buffer,
                              server->size);
    response = allocate_response();
    response->end.header.packet_address = server->packet_address;
    response->end.header.rpc_id = server->receive_id;
    response->end.client = server->client;
    response->end.command = SIF_COMMAND_RPC_CALL;

    do
    {
        u32 receive_size;

        if (result != 0)
        {
            receive_size = server->receive_size;
        }
        else
        {
            receive_size = 0;
        }

        transfer = send_command_internal(
            SIF_COMMAND_RPC_END, response, sizeof(*response), result,
            server->receive_buffer, receive_size, 0);

        if (transfer == 0)
        {
            iop_delay_thread(SIFCMD_RETRY_US);
        }
    } while (transfer == 0);
}

void iop_sif_rpc_loop(struct iop_sif_rpc_queue *queue)
{
    struct iop_sif_rpc_server *server;

    for (;;)
    {
        server = iop_sif_get_next_request(queue);

        if (server != 0)
        {
            iop_sif_execute_request(server);
        }
        else
        {
            // A wakeup arriving between checking the queue and sleeping is
            // retained by THREADMAN and consumed by SleepThread.
            iop_sleep_thread();
        }
    }
}

int iop_sif_get_other_data(void *receive, void *source, void *destination,
                           int size, int mode)
{
    struct iop_sif_rpc_header *client = receive;
    int interrupt_state;

    if (client == 0 || source == 0 || destination == 0 || size <= 0 || mode != 0)
    {
        return -1;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    if (data_request_active)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return -1;
    }

    data_request_active = 1;
    data_request_complete = 0;
    iop_cpu_resume_interrupts(interrupt_state);

    memset(&data_request, 0, sizeof(data_request));
    data_request.header.record_id = 1;
    data_request.header.packet_address = &data_request;
    data_request.header.rpc_id = 1;
    data_request.client = client;
    data_request.source = source;
    data_request.destination = destination;
    data_request.size = size;
    client->packet_address = &data_request;
    client->rpc_id = 1;
    client->event_id = -1;

    if (iop_sif_send_command(SIF_COMMAND_RPC_DATA, &data_request, sizeof(data_request), 0, 0, 0) == 0)
    {
        client->packet_address = 0;
        data_request_active = 0;
        return IOP_SIF_OTHER_DATA_SEND_FAILED;
    }

    while (!data_request_complete)
    {
        iop_delay_thread(SIFCMD_RETRY_US);
    }

    client->packet_address = 0;
    data_request_active = 0;
    return 0;
}

struct iop_sif_rpc_server *iop_sif_remove_rpc(
    struct iop_sif_rpc_server *server, struct iop_sif_rpc_queue *queue)
{
    struct iop_sif_rpc_server **link = &queue->link;

    while (*link != 0 && *link != server)
    {
        link = &(*link)->link;
    }

    if (*link == 0)
    {
        return 0;
    }

    *link = server->link;
    return server;
}

struct iop_sif_rpc_queue *iop_sif_remove_rpc_queue(
    struct iop_sif_rpc_queue *queue)
{
    struct iop_sif_rpc_queue **link = &rpc_state.queues;

    while (*link != 0 && *link != queue)
    {
        link = &(*link)->next;
    }

    if (*link == 0)
    {
        return 0;
    }

    *link = queue->next;
    return queue;
}

void iop_sif_set_dma_callback(void (*callback)(void *argument),
                              void *argument)
{
    iop_sif_set_dma_interrupt_handler(callback, argument);
}

void iop_sif_clear_dma_callback()
{
    iop_sif_reset_dma_interrupt_handler();
}

static void initialize_command_state()
{
    int result;

    memset(&command_state, 0, sizeof(command_state));
    command_state.event_flag = iop_get_system_status_flag();
    iop_sif_add_command_handler(SIF_COMMAND_CHANGE_ADDRESS, change_address, 0);
    iop_sif_add_command_handler(SIF_COMMAND_SET_REGISTER, set_register, 0);
    iop_sif_add_command_handler(SIF_COMMAND_INITIALIZE, initialize_from_ee, 0);
    result = iop_register_interrupt_handler(IOP_INTERRUPT_DMA_SIF1, 1,
                                            command_interrupt, 0);

    if (result != 0)
    {
        log_error("IRQ registration failed: %d", result);
    }

    result = iop_enable_interrupt(IOP_INTERRUPT_DMA_ENABLE |
                                  IOP_INTERRUPT_DMA_SIF1);

    if (result != 0)
    {
        log_error("IRQ enable failed: %d", result);
    }

    /* command_state was cleared before the receive address became visible to
       the EE.  Do not touch the receive buffer after publishing it: the EE
       may immediately DMA the initialization packet into that buffer. */
    iop_sif_set_sub_address((u32)(uptr)command_state.receive);
    command_state.initialized = 1;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (!iop_sif_check_init())
    {
        iop_sif_init();
    }

    if (iop_register_library_entries(iop_sifcmd_exports()) != 0)
    {
        log_error("failed to register exports");
        return IOP_MODULE_NON_RESIDENT;
    }

    initialize_command_state();
    log_info("command and RPC service ready");
    return IOP_MODULE_RESIDENT;
}
