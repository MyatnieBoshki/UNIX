#include "broker.h"
#include <stddef.h>
#include <unistd.h>

static int is_prime(uint32_t n) {
    if (n < 2 || n % 2 == 0) return n == 2;
    for (uint32_t d = 3; d * d <= n; d += 2)
        if (n % d == 0) return 0;
    return 1;
}

int main(void) {
    setbuf(stdout, NULL);
    amqp_connection_state_t c = connect_broker();
    if (!c || !consume(c, QUEUE, 0) || !amqp_tx_select(c, 1)) return 1;
    Result result = {0};
    gethostname(result.worker, sizeof result.worker - 1);
    printf("%s ready\n", result.worker);
    for (;;) {
        amqp_maybe_release_buffers(c);
        amqp_envelope_t env;
        if (amqp_consume_message(c, &env, NULL, 0).reply_type != AMQP_RESPONSE_NORMAL)
            break;
        Task t = {0};
        if (env.message.body.len == sizeof t)
            memcpy(&t, env.message.body.bytes, sizeof t);
        uint64_t tag = env.delivery_tag;
        amqp_destroy_envelope(&env);
        if (!t.reply[0] || t.reply[sizeof t.reply - 1] || t.last > LIMIT ||
            t.first > t.last || t.last - t.first >= CHUNK) {
            if (amqp_basic_reject(c, 1, tag, 0) || !amqp_tx_commit(c, 1)) break;
            continue;
        }
        result.id = t.id;
        result.count = 0;
        for (uint32_t n = t.first; n <= t.last; ++n) {
            if (is_prime(n)) {
                if (t.list) result.primes[result.count] = n;
                result.count++;
            }
        }
        size_t len = offsetof(Result, primes);
        if (t.list) len += result.count * sizeof(uint32_t);
        // Commit the reply and the acknowledgement in one AMQP transaction.
        if (!publish(c, amqp_cstring_bytes(t.reply), &result, len) ||
            amqp_basic_ack(c, 1, tag, 0) || !amqp_tx_commit(c, 1)) break;
        printf("%s task=%u [%u,%u] primes=%u\n",
               result.worker, t.id, t.first, t.last, result.count);
    }
    fprintf(stderr, "Worker lost RabbitMQ channel\n");
    amqp_destroy_connection(c);
    return 1;
}
