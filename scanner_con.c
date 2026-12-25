#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <sys/time.h>
#include <pthread.h>
#include <sys/resource.h>

struct arguments {
    struct in_addr ip;
    int initPort;
    char *oberts;
    int inici;
    int quants;
};

void usage(char *prog)
{
    char buff[256];
    sprintf(buff, "Arguments incorrectes\nUs: %s IP port_inicial port_final num_threads\n", prog);
    write(2, buff, strlen(buff));
    exit(1);
}

void error_y_exit(char *msg)
{
    char buff[256];
    sprintf(buff, "%s: %s\n", msg, strerror(errno));
    write(2, buff, strlen(buff));
    exit(1);
}

int llegir_port(char *text)
{
    char *endptr;
    long port = strtol(text, &endptr, 10);

    if (endptr == text || *endptr != '\0') return -1;
    if (port < 1 || port > 65535) return -1;
    return port;
}

int port_obert(struct in_addr ip, int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) error_y_exit("socket");

    struct timeval timeout = {0};
    timeout.tv_sec = 0;
    timeout.tv_usec = 500000;
    if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (struct timeval *)&timeout, sizeof(timeout)) < 0) error_y_exit("setsockopt");

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr = ip;

    int ret = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
    int errnoConnect = errno;

    close(fd);

    if (ret == 0) return 1; // port obert
    else
    {
        if (errnoConnect == ECONNREFUSED || errnoConnect == ETIMEDOUT || errnoConnect == EHOSTUNREACH || errnoConnect == EINPROGRESS) return 0; // port tancat o sense resposta
        else return -errnoConnect; // altre error
    }
}

void mostrar_rang(int first, int last)
{
    char buff[256];
    if (first == last) sprintf(buff, "range open ports: %d\n", first);
    else sprintf(buff, "range open ports: %d -> %d\n", first, last);
    if (write(1, buff, strlen(buff)) < 0) error_y_exit("write");
}

void *escanejar(void *arg)
{
    struct arguments *a = arg;

    for (int i = a->inici; i < a->inici + a->quants; ++i)
    {
        int isOpen = port_obert(a->ip, i + a->initPort);

        if (isOpen < 0)
        {
            errno = -isOpen;
            error_y_exit("connect");
        }
        else
        {
            a->oberts[i] = isOpen;
        }
    }
    return NULL;
}

int main(int argc, char* argv[])
{
    if (argc != 5) usage(argv[0]);

    struct in_addr ip;
    if (inet_pton(AF_INET, argv[1], &ip) != 1) usage(argv[0]);

    int initPort = llegir_port(argv[2]);
    if (initPort <= 0) usage(argv[0]);

    int lastPort = llegir_port(argv[3]);
    if (lastPort < initPort) usage(argv[0]);

    int num_threads = llegir_port(argv[4]);
    if (num_threads <= 0) usage(argv[0]);

    int numPorts = lastPort - initPort + 1;
    if (num_threads > numPorts) num_threads = numPorts;
    char oberts[numPorts]; // oberts[i] = 1 si el port initPort + i es obert, 0 si no

    // cada socket obert gasta un fd: apugem el limit suau de fds fins al maxim permes
    struct rlimit lim;
    if (getrlimit(RLIMIT_NOFILE, &lim) < 0) error_y_exit("getrlimit");
    lim.rlim_cur = lim.rlim_max;
    if (setrlimit(RLIMIT_NOFILE, &lim) < 0) error_y_exit("setrlimit");

    pthread_t threads[num_threads];
    struct arguments args[num_threads];
    int base = numPorts/num_threads;
    int sobren = numPorts%num_threads;

    for (int i = 0; i < num_threads; ++i)
    {
        args[i].ip = ip;
        args[i].initPort = initPort;
        args[i].oberts = oberts;

        if (i < sobren) args[i].quants = base + 1;
        else args[i].quants = base;

        if (i < sobren) args[i].inici = i * base + i;
        else args[i].inici = i * base + sobren;

        int err = pthread_create(&threads[i], NULL, escanejar, &args[i]);
        if (err != 0)
        {
            errno = err;
            error_y_exit("pthread_create");
        }
    }

    for (int i = 0; i < num_threads; ++i) pthread_join(threads[i], NULL);

    int openPorts = 0; // comptador de ports oberts
    int firstPortRange = -1; // inici del rang, -1 si no n'hi ha cap

    for (int port = initPort; port <= lastPort; ++port)
    {
        if (oberts[port - initPort])
        {
            ++openPorts;
            if (firstPortRange == -1) firstPortRange = port; // inici del rang
        }
        else if (firstPortRange != -1) // fi del rang: l'ultim obert es l'anterior
        {
            mostrar_rang(firstPortRange, port - 1);
            firstPortRange = -1;
        }
    }
    if (firstPortRange != -1) mostrar_rang(firstPortRange, lastPort); // rang que arriba al final

    char buff[256];
    sprintf(buff, "total open ports: %d\n", openPorts);
    if (write(1, buff, strlen(buff)) < 0) error_y_exit("write");
    return 0;
}