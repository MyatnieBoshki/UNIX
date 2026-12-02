#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { EVENT_COUNT = 5 };

typedef struct {
    unsigned number;
} Event;

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    const Event *pending;
    bool stopping;
} Monitor;

static void check(int error, const char *operation)
{
    if (error != 0) {
        fprintf(stderr, "%s: %s\n", operation, strerror(error));
        exit(EXIT_FAILURE);
    }
}

static void provide(Monitor *monitor, const Event *event)
{
    pthread_mutex_lock(&monitor->mutex);
    while (monitor->pending != NULL)
        pthread_cond_wait(&monitor->changed, &monitor->mutex);

    monitor->pending = event;
    printf("Поставщик: отправлено событие %u\n", event->number);
    pthread_cond_signal(&monitor->changed);
    pthread_mutex_unlock(&monitor->mutex);
}

static void stop_monitor(Monitor *monitor)
{
    pthread_mutex_lock(&monitor->mutex);
    monitor->stopping = true;
    pthread_cond_broadcast(&monitor->changed);
    pthread_mutex_unlock(&monitor->mutex);
}

static void *producer(void *arg)
{
    Monitor *monitor = arg;
    static Event events[EVENT_COUNT];

    for (unsigned i = 0; i < EVENT_COUNT; ++i) {
        struct timespec delay = { .tv_sec = 1 };
        while (nanosleep(&delay, &delay) == -1) {
            if (errno != EINTR)
                check(errno, "nanosleep");
        }
        events[i].number = i + 1;
        provide(monitor, &events[i]);
    }
    stop_monitor(monitor);
    return NULL;
}

static void *consumer(void *arg)
{
    Monitor *monitor = arg;
    pthread_mutex_lock(&monitor->mutex);
    for (;;) {
        while (monitor->pending == NULL && !monitor->stopping)
            pthread_cond_wait(&monitor->changed, &monitor->mutex);

        if (monitor->pending == NULL)
            break;

        printf("Потребитель: обработано событие %u\n", monitor->pending->number);
        monitor->pending = NULL;
        pthread_cond_signal(&monitor->changed);
    }
    pthread_mutex_unlock(&monitor->mutex);
    return NULL;
}

int main(void)
{
    Monitor monitor = {
        .mutex = PTHREAD_MUTEX_INITIALIZER,
        .changed = PTHREAD_COND_INITIALIZER
    };
    pthread_t supplier, receiver;
    setvbuf(stdout, NULL, _IOLBF, 0);

    check(pthread_create(&receiver, NULL, consumer, &monitor), "pthread_create");
    check(pthread_create(&supplier, NULL, producer, &monitor), "pthread_create");
    check(pthread_join(supplier, NULL), "pthread_join");
    check(pthread_join(receiver, NULL), "pthread_join");
    check(pthread_cond_destroy(&monitor.changed), "pthread_cond_destroy");
    check(pthread_mutex_destroy(&monitor.mutex), "pthread_mutex_destroy");
    return EXIT_SUCCESS;
}
