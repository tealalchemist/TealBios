// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

typedef void (*iop_sif_command_handler)(void *packet, void *argument);

struct iop_sif_command_header
{
    u32 size;
    void *destination;
    int command;
    u32 option;
};

struct iop_sif_command_handler_entry
{
    iop_sif_command_handler handler;
    void *argument;
};

void iop_sif_init_command();
void iop_sif_exit_command();
u32 iop_sif_get_software_register(int index);
void iop_sif_set_software_register(int index, u32 value);
void iop_sif_set_command_buffer(struct iop_sif_command_handler_entry *entries,
                                int count);
void iop_sif_set_system_command_buffer(
    struct iop_sif_command_handler_entry *entries, int count);
void iop_sif_add_command_handler(int command,
                                 iop_sif_command_handler handler,
                                 void *argument);
void iop_sif_remove_command_handler(int command);
u32 iop_sif_send_command(int command, void *packet, int packet_size,
                         void *source, void *destination, int size);
u32 iop_sif_send_command_interrupt(int command, void *packet,
                                   int packet_size, void *source,
                                   void *destination, int size);

// Remote procedure calls.

typedef void *(*iop_sif_rpc_function)(int function, void *buffer, int size);

// iop_sif_get_other_data result when its request can't be sent.
enum
{
    IOP_SIF_OTHER_DATA_SEND_FAILED = -2,
};

struct iop_sif_rpc_server;
struct iop_sif_rpc_client;
struct iop_sif_rpc_queue;

struct iop_sif_rpc_header
{
    void *packet_address;
    u32 rpc_id;
    int event_id;
    u32 mode;
};

struct iop_sif_rpc_client
{
    struct iop_sif_rpc_header header;
    u32 command;
    void *buffer;
    void *copy_buffer;
    void (*end_function)(void *argument);
    void *end_argument;
    struct iop_sif_rpc_server *server;
};

struct iop_sif_rpc_server
{
    int service_id;
    iop_sif_rpc_function function;
    void *buffer;
    int size;
    iop_sif_rpc_function copy_function;
    void *copy_buffer;
    int copy_size;
    struct iop_sif_rpc_client *client;
    void *packet_address;
    int rpc_function;
    void *receive_buffer;
    int receive_size;
    int receive_mode;
    int receive_id;
    struct iop_sif_rpc_server *link;
    struct iop_sif_rpc_server *next;
    struct iop_sif_rpc_queue *queue;
};

struct iop_sif_rpc_queue
{
    int thread_id;
    int active;
    struct iop_sif_rpc_server *link;
    struct iop_sif_rpc_server *start;
    struct iop_sif_rpc_server *end;
    struct iop_sif_rpc_queue *next;
};

STATIC_ASSERT(sizeof(struct iop_sif_rpc_server) == 68,
              "SIF RPC server ABI changed");
STATIC_ASSERT(sizeof(struct iop_sif_rpc_queue) == 24,
              "SIF RPC queue ABI changed");

void iop_sif_init_rpc(int mode);
int iop_sif_bind_rpc(struct iop_sif_rpc_client *client, int service_id,
                     int mode);
int iop_sif_call_rpc(struct iop_sif_rpc_client *client, int function,
                     int mode, void *send_buffer, int send_size,
                     void *receive_buffer, int receive_size,
                     void (*end_function)(void *argument),
                     void *end_argument);
void iop_sif_register_rpc(struct iop_sif_rpc_server *server, int service_id,
                          iop_sif_rpc_function function, void *buffer,
                          iop_sif_rpc_function copy_function, void *copy_buffer,
                          struct iop_sif_rpc_queue *queue);
int iop_sif_check_rpc(struct iop_sif_rpc_client *client);
void iop_sif_set_rpc_queue(struct iop_sif_rpc_queue *queue, int thread_id);
struct iop_sif_rpc_server *iop_sif_get_next_request(
    struct iop_sif_rpc_queue *queue);
void iop_sif_execute_request(struct iop_sif_rpc_server *server);
void iop_sif_rpc_loop(struct iop_sif_rpc_queue *queue);
// Returns -1 for bad arguments or a request already running, and
// IOP_SIF_OTHER_DATA_SEND_FAILED when the request can't be sent.
int iop_sif_get_other_data(void *receive, void *source, void *destination,
                           int size, int mode);
struct iop_sif_rpc_server *iop_sif_remove_rpc(
    struct iop_sif_rpc_server *server, struct iop_sif_rpc_queue *queue);
struct iop_sif_rpc_queue *iop_sif_remove_rpc_queue(
    struct iop_sif_rpc_queue *queue);
void iop_sif_set_dma_callback(void (*callback)(void *argument),
                              void *argument);
void iop_sif_clear_dma_callback();
