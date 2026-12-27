/*
 * p7link.h - carry a dis340's dots to aap's p7sim, and its pen back.
 *
 * The stream is p7sim's own: 32-bit words in host order over TCP.
 *
 *   to the viewer    x 0-9, y 10-19, brightness 20-22, and in 23-31 the
 *                    microseconds since the word before, 0-510.  511
 *                    there is an escape: the next word is a count of
 *                    microseconds and no dot.
 *   from the viewer  y 0-9, x 10-19, pen down 20.
 *
 * The viewer's clock is the stream, so p7_run must be called with the
 * host's time whether or not anything is being drawn.
 *
 * This file is POSIX, for the sockets; dis340.c stays C89.
 */

#ifndef P7LINK_H
#define P7LINK_H

#include "dis340.h"

#define P7_WORDS 128            /* aap writes at most this many at once */

struct p7link {
    struct dis340 *dis;
    int fd;                     /* the viewer, or -1 */
    int lfd;                    /* where viewers dial in, or -1 */
    unsigned int out[P7_WORDS];
    int nout;
    long lag;                   /* ticks not yet told to the viewer */
    unsigned char in[4];        /* a pen word, as it arrives */
    int nin;
    unsigned long dots;         /* sent since the link was made */
};

/*
 * The plot function for a d340_host whose ctx is the struct p7link.
 * Set the link's dis once the display is initialised.
 */
void p7_plot(void *ctx, int x, int y, int bright, unsigned long elapsed);

void p7_init(struct p7link *p);

/* Wait on 127.0.0.1 for a viewer to dial in: "p7sim -p port localhost". */
int p7_listen(struct p7link *p, int port);

/*
 * Listen on 127.0.0.1 and return at once.  p7_run then takes a viewer
 * when one dials in, and another after that one has gone, so it is
 * true only while one is attached.  What is drawn with no viewer is
 * not kept.
 */
int p7_open(struct p7link *p, int port);

/* Dial a viewer that is listening: "p7sim -p port". */
int p7_dial(struct p7link *p, const char *host, int port);

/*
 * Run the display for ticks of 100 ns, send what it drew, keep the
 * viewer's clock moving, and take in the pen.  Returns 0 once the
 * viewer has gone.
 */
int p7_run(struct p7link *p, unsigned long ticks);

void p7_close(struct p7link *p);

#endif
