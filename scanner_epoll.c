#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <sys/epoll.h>
#include <sys/resource.h>

#define MAX_EVENTS 64

void usage(char *prog)
{
    char buff[256];
    sprintf(buff, "Arguments incorrectes\nUs: %s IP port_inicial port_final\n", prog);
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

int llancar_connect(struct in_addr ip, int port)
{
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (fd < 0) error_y_exit("socket");

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr = ip;

    int ret = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
    if (ret == 0 || errno == EINPROGRESS) return fd; // connectat o en marxa

    if (errno != ECONNREFUSED && errno != EHOSTUNREACH) error_y_exit("connect"); // error de xarxa

    close(fd);
    return -1; // port tancat o sense resposta
}

int resultat_connect(int fd)
{
    int err;
    socklen_t mida = sizeof(err);
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &mida) < 0) error_y_exit("getsockopt");

    if (err == 0) return 1; // port obert
    if (err == ECONNREFUSED || err == ETIMEDOUT || err == EHOSTUNREACH) return 0; // port tancat o sense resposta

    errno = err;
    error_y_exit("connect"); // error de xarxa
    return 0;
}

void mostrar_rang(int first, int last)
{
    char buff[256];
    if (first == last) sprintf(buff, "range open ports: %d\n", first);
    else sprintf(buff, "range open ports: %d -> %d\n", first, last);
    if (write(1, buff, strlen(buff)) < 0) error_y_exit("write");
}

int main(int argc, char* argv[])
{
    if (argc != 4) usage(argv[0]);

    struct in_addr ip;
    if (inet_pton(AF_INET, argv[1], &ip) != 1) usage(argv[0]);

    int initPort = llegir_port(argv[2]);
    if (initPort <= 0) usage(argv[0]);

    int lastPort = llegir_port(argv[3]);
    if (lastPort < initPort) usage(argv[0]);

    int numPorts = lastPort - initPort + 1;
    char oberts[numPorts]; // oberts[i] = 1 si el port initPort + i es obert, 0 si no

    memset(oberts, 0, numPorts); // posar tot oberts a 0

    // cada socket obert gasta un fd: apugem el limit suau de fds fins al maxim permes
    struct rlimit lim;
    if (getrlimit(RLIMIT_NOFILE, &lim) < 0) error_y_exit("getrlimit");
    lim.rlim_cur = lim.rlim_max;
    if (setrlimit(RLIMIT_NOFILE, &lim) < 0) error_y_exit("setrlimit");

    int epfd = epoll_create1(0);
    if (epfd < 0) error_y_exit("epoll_create1");

    int fds[numPorts]; // fds[i] = fd del port initPort + i, -1 si ja esta tancat
    int pendents = 0; // connects dels quals encara no sabem el resultat

    for (int i = 0; i < numPorts; ++i)
    {
        fds[i] = llancar_connect(ip, initPort + i);
        if (fds[i] != -1) 
        {
            struct epoll_event ev = {0};
            ev.events = EPOLLOUT; // avisa quan el connect acabi
            ev.data.u32 = i;
            if (epoll_ctl(epfd, EPOLL_CTL_ADD, fds[i], &ev) < 0) error_y_exit("epoll_ctl");
            ++pendents;
        }
    }

    // recull resultats fins que acabin tots o passin 500 ms sense cap avis
    while (pendents > 0)
    {
        struct epoll_event events[MAX_EVENTS];
        int n = epoll_wait(epfd, events, MAX_EVENTS, 500);
        if (n < 0) error_y_exit("epoll_wait");
        if (n == 0) break; // els que queden no han respost

        for (int k = 0; k < n; ++k)
        {
            int i = events[k].data.u32;
            oberts[i] = resultat_connect(fds[i]);
            close(fds[i]);
            fds[i] = -1;
            --pendents;
        }
    }

    for (int i = 0; i < numPorts; ++i) if (fds[i] != -1) close(fds[i]);
    close(epfd);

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