/* p7link.c - see p7link.h */

#define _POSIX_C_SOURCE 200112L

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/types.h>

#include "p7link.h"

#define TICKS_PER_US 10
#define DT_ESCAPE    511UL
#define IDLE_TICKS   (50L * D340_TICKS_PER_MS)  /* aap's first interval */

/* ---- Words out ------------------------------------------------------ */

static void drop(struct p7link *p)
{
    if (p->fd >= 0)
        close(p->fd);
    p->fd = -1;
    p->nout = 0;
}

/* Whole words in one write: the viewer exits on a read that splits one. */
static void flush(struct p7link *p)
{
    const char *at;
    size_t left;
    ssize_t n;

    at = (const char *)p->out;
    left = (size_t)p->nout * sizeof p->out[0];
    p->nout = 0;
    while (p->fd >= 0 && left > 0) {
        n = write(p->fd, at, left);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            drop(p);
            return;
        }
        at += n;
        left -= (size_t)n;
    }
}

static void put(struct p7link *p, unsigned long word)
{
    p->out[p->nout++] = (unsigned int)word;
    if (p->nout == P7_WORDS)
        flush(p);
}

/*
 * Tell the viewer of all the whole microseconds in lag, and keep the
 * rest.  Returns what is left to go in a dot's own field, under 511.
 */
static unsigned long tell_time(struct p7link *p, int force)
{
    unsigned long us;

    us = p->lag > 0 ? (unsigned long)p->lag / TICKS_PER_US : 0;
    p->lag -= (long)(us * TICKS_PER_US);
    if (us >= DT_ESCAPE || (force && us > 0)) {
        put(p, DT_ESCAPE << 23);
        put(p, us & 0xFFFFFFFFUL);
        return 0;
    }
    return us;
}

void p7_plot(void *ctx, int x, int y, int bright, unsigned long elapsed)
{
    struct p7link *p = ctx;
    unsigned long dt;

    p->lag += (long)elapsed;
    if (p->fd < 0) {
        p->lag = 0;
        return;
    }
    dt = tell_time(p, 0);
    put(p, (unsigned long)(x & 01777)
         | (unsigned long)(y & 01777) << 10
         | (unsigned long)(bright & 7) << 20
         | dt << 23);
    p->dots++;
}

/* ---- The link ------------------------------------------------------- */

void p7_init(struct p7link *p)
{
    memset(p, 0, sizeof *p);
    p->fd = -1;
    p->lfd = -1;
}

/*
 * Writes block, so that a viewer that falls behind holds the display
 * back and nothing is dropped.  Reads are tried and never waited on.
 */
static int adopt(struct p7link *p, int fd)
{
    int on = 1;

    signal(SIGPIPE, SIG_IGN);
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
    p->fd = fd;
    p->nout = 0;
    p->nin = 0;
    p->lag = 0;
    return 0;
}

/* A socket listening on the loopback address, or -1. */
static int loopback(int port)
{
    struct sockaddr_in addr;
    int s, on = 1;

    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0)
        return -1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((unsigned short)port);
    if (bind(s, (struct sockaddr *)&addr, sizeof addr) < 0
        || listen(s, 1) < 0) {
        close(s);
        return -1;
    }
    return s;
}

int p7_listen(struct p7link *p, int port)
{
    int s, fd;

    s = loopback(port);
    if (s < 0)
        return -1;
    do
        fd = accept(s, NULL, NULL);
    while (fd < 0 && errno == EINTR);
    close(s);
    if (fd < 0)
        return -1;
    return adopt(p, fd);
}

int p7_open(struct p7link *p, int port)
{
    int s, flags;

    s = loopback(port);
    if (s < 0)
        return -1;
    flags = fcntl(s, F_GETFL, 0);
    if (flags < 0 || fcntl(s, F_SETFL, flags | O_NONBLOCK) < 0) {
        close(s);
        return -1;
    }
    p->lfd = s;
    return 0;
}

/* Take a viewer that has dialled in, if one has.  Never waits. */
static void take_viewer(struct p7link *p)
{
    int fd, flags;

    if (p->fd >= 0 || p->lfd < 0)
        return;
    fd = accept(p->lfd, NULL, NULL);
    if (fd < 0)
        return;
    /* some systems hand on the listener's O_NONBLOCK; writes must block */
    flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
        fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
    adopt(p, fd);
}

int p7_dial(struct p7link *p, const char *host, int port)
{
    struct addrinfo hints, *list, *a;
    char service[16];
    int fd = -1;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    sprintf(service, "%d", port);
    if (getaddrinfo(host, service, &hints, &list) != 0)
        return -1;
    for (a = list; a != NULL; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0)
            continue;
        if (connect(fd, a->ai_addr, a->ai_addrlen) == 0)
            break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(list);
    if (fd < 0)
        return -1;
    return adopt(p, fd);
}

/* ---- The pen, in ---------------------------------------------------- */

/*
 * Never waits.  The socket itself is left blocking, for the writes, so
 * each recv says it will not wait.
 */
static void take_pen(struct p7link *p)
{
    char probe;
    ssize_t n;

    if (p->fd < 0)
        return;
    n = recv(p->fd, &probe, 1, MSG_PEEK | MSG_DONTWAIT);
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
        return;
    if (n <= 0) {
        drop(p);
        return;
    }
    /* something is there: read what has come, a word at a time */
    for (;;) {
        n = recv(p->fd, p->in + p->nin, sizeof p->in - (size_t)p->nin,
                 MSG_DONTWAIT);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return;
        if (n <= 0) {
            drop(p);
            return;
        }
        p->nin += (int)n;
        if (p->nin == (int)sizeof p->in) {
            unsigned int word;

            memcpy(&word, p->in, sizeof word);
            p->nin = 0;
            d340_pen(p->dis, (int)(word >> 10 & 01777),
                     (int)(word & 01777), (int)(word >> 20 & 1));
        }
    }
}

int p7_run(struct p7link *p, unsigned long ticks)
{
    take_viewer(p);
    take_pen(p);
    d340_run(p->dis, ticks);

    /*
     * Time since the last dot that the viewer has not heard of.  The
     * dot that ends it will add all of elapsed to lag, so what is told
     * now is taken off in advance, and lag goes below zero.
     */
    if (p->fd >= 0 && p->lag + (long)p->dis->elapsed >= IDLE_TICKS) {
        long ahead = (long)p->dis->elapsed;

        p->lag += ahead;
        tell_time(p, 1);
        p->lag -= ahead;
    }
    if (p->nout > 0)
        flush(p);
    return p->fd >= 0;
}

void p7_close(struct p7link *p)
{
    if (p->nout > 0)
        flush(p);
    drop(p);
    if (p->lfd >= 0)
        close(p->lfd);
    p->lfd = -1;
}
