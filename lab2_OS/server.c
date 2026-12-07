#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t hup_received;

static void on_hup(int signo)
{
    (void)signo;
    hup_received = 1;
}

static int open_listener(unsigned short port)
{
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }

    struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(port)
    };
    int reuse = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0)
        perror("setsockopt");
    else if (bind(fd, (struct sockaddr *)&address, sizeof(address)) < 0)
        perror("bind");
    else if (listen(fd, SOMAXCONN) < 0)
        perror("listen");
    else if (fd >= FD_SETSIZE)
        fprintf(stderr, "Listening socket exceeds the pselect descriptor limit\n");
    else
        return fd;

    close(fd);
    return -1;
}

static int serve(int listener, const sigset_t *wait_mask)
{
    int client = -1;
    for (;;) {

        if (hup_received) {
            hup_received = 0;
            puts("Received SIGHUP");
        }

        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(listener, &readable);
        if (client >= 0)
            FD_SET(client, &readable);
        int highest = client > listener ? client : listener;
        if (pselect(highest + 1, &readable, NULL, NULL, NULL, wait_mask) < 0) {
            if (errno == EINTR)
                continue;
            perror("pselect");
            break;
        }

        if (client >= 0 && FD_ISSET(client, &readable)) {
            char buffer[4096];
            ssize_t n = recv(client, buffer, sizeof(buffer), 0);
            if (n > 0) {
                printf("Received %zd bytes\n", n);
            } else if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
                if (n < 0)
                    perror("recv");
                close(client);
                client = -1;
                puts("Client disconnected");
            }
        }

        if (FD_ISSET(listener, &readable)) {
            int incoming = accept4(listener, NULL, NULL, SOCK_NONBLOCK);
            if (incoming < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ||
                    errno == ECONNABORTED)
                    continue;
                perror("accept4");
                break;
            }
            if (client >= 0 || incoming >= FD_SETSIZE) {
                close(incoming);
                puts("New connection closed");
            } else {
                client = incoming;
                puts("New connection accepted");
            }
        }
    }
    if (client >= 0)
        close(client);
    return EXIT_FAILURE;
}

int main(int argc, char **argv)
{
    long port = 8080;
    if (argc == 2) {
        char *end;
        port = strtol(argv[1], &end, 10);
        if (*end || port < 1 || port > 65535)
            port = 0;
    }
    if (argc > 2 || !port) {
        fprintf(stderr, "Usage: %s [port 1..65535]\n", argv[0]);
        return EXIT_FAILURE;
    }

    sigset_t blocked, wait_mask;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGHUP);
    if (sigprocmask(SIG_BLOCK, &blocked, &wait_mask) < 0) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }
    sigdelset(&wait_mask, SIGHUP);
    struct sigaction action = { .sa_handler = on_hup };
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGHUP, &action, NULL) < 0) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    setvbuf(stdout, NULL, _IOLBF, 0);
    int listener = open_listener((unsigned short)port);
    if (listener < 0)
        return EXIT_FAILURE;
    printf("Listening on port %ld (PID %ld)\n", port, (long)getpid());
    int status = serve(listener, &wait_mask);
    close(listener);
    return status;
}
