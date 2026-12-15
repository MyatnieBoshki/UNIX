#pragma once
#include <amqp.h>
#include <amqp_tcp_socket.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QUEUE amqp_cstring_bytes("primes.tasks")
#define CHUNK 10000
#define LIMIT 100000000
#define LIST_LIMIT 100000

// API and workers share this binary message layout.
typedef struct {
    uint32_t id, first, last, list;
    char reply[128];
} Task;

typedef struct {
    uint32_t id, count;
    char worker[64];
    uint32_t primes[CHUNK];
} Result;

amqp_connection_state_t connect_broker(void);
int consume(amqp_connection_state_t c, amqp_bytes_t queue, int auto_ack);
int publish(amqp_connection_state_t c, amqp_bytes_t queue, void *data, size_t len);
