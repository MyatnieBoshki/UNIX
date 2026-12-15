#include "broker.h"

amqp_connection_state_t connect_broker(void) {
    amqp_connection_state_t c = amqp_new_connection();
    if (!c) return NULL;
    amqp_socket_t *s = amqp_tcp_socket_new(c);
    struct timeval timeout = {5, 0};
    if (!s || amqp_socket_open_noblock(s, "rabbitmq", 5672, &timeout)) goto fail;
    if (amqp_login(c, "/", 0, 131072, 30, AMQP_SASL_METHOD_PLAIN,
                   getenv("RABBITMQ_DEFAULT_USER"), getenv("RABBITMQ_DEFAULT_PASS"))
        .reply_type != AMQP_RESPONSE_NORMAL) goto fail;
    if (!amqp_channel_open(c, 1)) goto fail;
    if (!amqp_queue_declare(c, 1, QUEUE, 0, 1, 0, 0, amqp_empty_table)) goto fail;
    return c;
fail:
    fprintf(stderr, "RabbitMQ connection or queue setup failed\n");
    amqp_destroy_connection(c);
    return NULL;
}

int consume(amqp_connection_state_t c, amqp_bytes_t queue, int auto_ack) {
    if (!auto_ack && !amqp_basic_qos(c, 1, 0, 1, 0)) return 0;
    return amqp_basic_consume(c, 1, queue, amqp_empty_bytes, 0, auto_ack, 0,
                              amqp_empty_table) != NULL;
}

int publish(amqp_connection_state_t c, amqp_bytes_t queue, void *data, size_t len) {
    amqp_basic_properties_t props = {
        ._flags = AMQP_BASIC_EXPIRATION_FLAG,
        .expiration = amqp_cstring_bytes("120000")
    };
    return amqp_basic_publish(c, 1, amqp_empty_bytes, queue, 0, 0,
                              &props, (amqp_bytes_t){len, data}) == AMQP_STATUS_OK;
}
