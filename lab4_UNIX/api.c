#define _GNU_SOURCE
#include "broker.h"
#include <microhttpd.h>
#include <stddef.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    char worker[64];
    unsigned count;
    uint32_t *values;
} Part;

static long milliseconds(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

static char *format_result(Part *parts, unsigned jobs, Task t, long elapsed) {
    char *json = NULL;
    size_t length;
    FILE *f = open_memstream(&json, &length);
    if (!f) return NULL;
    unsigned total = 0;
    for (unsigned i = 0; i < jobs; i++) total += parts[i].count;
    fprintf(f, "{\"from\":%u,\"to\":%u,\"count\":%u,\"tasks\":%u,"
               "\"elapsed_ms\":%ld,\"workers\":{", t.first, t.last, total, jobs, elapsed);
    for (unsigned i = 0; i < jobs; i++) {
        if (!parts[i].worker[0]) continue;
        unsigned n = 1;
        for (unsigned j = i + 1; j < jobs; j++) {
            if (!strcmp(parts[i].worker, parts[j].worker)) {
                parts[j].worker[0] = 0;
                n++;
            }
        }
        fprintf(f, "%s\"%s\":%u", i ? "," : "", parts[i].worker, n);
    }
    fputc('}', f);
    if (t.list) {
        fputs(",\"primes\":[", f);
        unsigned printed = 0;
        for (unsigned i = 0; i < jobs; i++)
            for (unsigned j = 0; j < parts[i].count; j++)
                fprintf(f, "%s%u", printed++ ? "," : "", parts[i].values[j]);
        fputc(']', f);
    }
    fputs("}\n", f);
    fclose(f);
    return json;
}

static int save_part(Part *parts, unsigned jobs, int list, amqp_bytes_t body) {
    Result r;
    size_t header = offsetof(Result, primes);
    if (body.len < header || body.len > sizeof r) return -1;
    memcpy(&r, body.bytes, body.len);
    if (r.id >= jobs || r.count > CHUNK || !r.worker[0] || r.worker[63] ||
        body.len != header + (list ? r.count * sizeof(uint32_t) : 0)) return -1;
    Part *p = &parts[r.id];
    if (p->worker[0]) return 0; // Duplicate delivery.
    memcpy(p->worker, r.worker, sizeof p->worker);
    p->count = r.count;
    if (list && r.count) {
        p->values = malloc(body.len - header);
        if (!p->values) return -1;
        memcpy(p->values, r.primes, body.len - header);
    }
    return 1;
}

static char *search(Task range, unsigned *status) {
    long start = milliseconds();
    unsigned jobs = (range.last - range.first) / CHUNK + 1;
    Part *parts = calloc(jobs, sizeof *parts);
    char *json = NULL;
    *status = 503;
    if (!parts) return NULL;
    amqp_connection_state_t c = connect_broker();
    if (!c) goto done;
    amqp_queue_declare_ok_t *q = amqp_queue_declare(
        c, 1, amqp_empty_bytes, 0, 0, 1, 1, amqp_empty_table);
    Task task = range;
    if (!q || q->queue.len >= sizeof task.reply) goto done;
    memcpy(task.reply, q->queue.bytes, q->queue.len);
    if (!consume(c, amqp_cstring_bytes(task.reply), 1)) goto done;

    for (task.id = 0; task.id < jobs; task.id++) {
        task.first = range.first + task.id * CHUNK;
        task.last = task.first + CHUNK - 1;
        if (task.last > range.last) task.last = range.last;
        if (!publish(c, QUEUE, &task, sizeof task)) goto done;
    }
    for (unsigned received = 0; received < jobs;) {
        long left = 120000 - (milliseconds() - start);
        if (left <= 0) { *status = 504; goto done; }
        struct timeval timeout = {left / 1000, (left % 1000) * 1000};
        amqp_maybe_release_buffers(c);
        amqp_envelope_t env;
        amqp_rpc_reply_t reply = amqp_consume_message(c, &env, &timeout, 0);
        if (reply.reply_type != AMQP_RESPONSE_NORMAL) {
            if (reply.library_error == AMQP_STATUS_TIMEOUT) *status = 504;
            goto done;
        }
        int added = save_part(parts, jobs, range.list, env.message.body);
        amqp_destroy_envelope(&env);
        if (added < 0) goto done;
        received += added;
    }
    json = format_result(parts, jobs, range, milliseconds() - start);
    if (json) *status = 200;
    amqp_connection_close(c, AMQP_REPLY_SUCCESS);
done:
    if (c) amqp_destroy_connection(c);
    for (unsigned i = 0; i < jobs; i++) free(parts[i].values);
    free(parts);
    return json;
}

static unsigned parameter(struct MHD_Connection *conn, const char *key, unsigned fallback) {
    const char *s = MHD_lookup_connection_value(conn, MHD_GET_ARGUMENT_KIND, key);
    if (!s) return fallback;
    if (!*s || s[strspn(s, "0123456789")]) return LIMIT + 1;
    unsigned long n = strtoul(s, NULL, 10);
    return n > LIMIT ? LIMIT + 1 : n;
}

static enum MHD_Result handle(void *cls, struct MHD_Connection *conn,
    const char *url, const char *method, const char *version,
    const char *data, size_t *size, void **context) {
    (void)cls; (void)version; (void)data; (void)size; (void)context;
    unsigned status = 400;
    char *body = NULL;
    Task t = {.first = parameter(conn, "from", 1),
              .last = parameter(conn, "to", LIMIT + 1)};
    t.list = parameter(conn, "list", t.last - t.first < LIST_LIMIT);
    if (strcmp(url, "/primes")) status = 404;
    else if (strcmp(method, "GET")) status = 405;
    else if (t.first <= t.last && t.last <= LIMIT && t.list <= 1 &&
             (!t.list || t.last - t.first < LIST_LIMIT))
        body = search(t, &status);

    if (!body) {
        const char *error = status == 504 ? "worker timeout" :
            status == 503 ? "service unavailable" :
            status == 400 ? "expected 0 <= from <= to <= 100000000, list=0 or 1, list limited to 100000 numbers" :
            "use GET /primes?from=1&to=100";
        if (asprintf(&body, "{\"error\":\"%s\"}\n", error) < 0) return MHD_NO;
    }
    struct MHD_Response *response = MHD_create_response_from_buffer(
        strlen(body), body, MHD_RESPMEM_MUST_FREE);
    if (!response) { free(body); return MHD_NO; }
    MHD_add_response_header(response, "Content-Type", "application/json");
    enum MHD_Result result = MHD_queue_response(conn, status, response);
    MHD_destroy_response(response);
    return result;
}

int main(void) {
    struct MHD_Daemon *daemon = MHD_start_daemon(
        MHD_USE_INTERNAL_POLLING_THREAD | MHD_USE_THREAD_PER_CONNECTION,
        8080, NULL, NULL, handle, NULL, MHD_OPTION_CONNECTION_LIMIT, 16u,
        MHD_OPTION_CONNECTION_TIMEOUT, 150u, MHD_OPTION_END);
    if (!daemon) return 1;
    for (;;) pause();
}
