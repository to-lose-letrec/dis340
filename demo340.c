/*
 * demo340.c - a first picture: a border, two lines of text and a
 * turning cube, as a Type 340 display list rebuilt sixty times a second
 * and run in the host's time.
 *
 *   demo340                 wait on 127.0.0.1:3400 for "p7sim localhost"
 *   demo340 -d host         dial a p7sim that is listening
 *   demo340 -p port ...     another port
 *   demo340 -o file.pgm     no viewer: run a fifth of a second and
 *                           write the dots as a picture
 */

#define _POSIX_C_SOURCE 200112L

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "dis340.h"
#include "p7link.h"

#define LIST   0100
#define ROOM   4096

/* Fields of 340 words */
#define M_POINT   0020000UL     /* next word's mode, in 15-13 */
#define M_CHAR    0060000UL
#define M_VECTOR  0100000UL
#define P_STOP    0002000UL     /* parameter word */
#define P_SCALE   0000100UL     /*   scale in 5-4 */
#define P_BRIGHT  0000010UL     /*   brightness in 2-0 */
#define PT_Y      0200000UL     /* point word: this is y */
#define PT_LIGHT  0002000UL
#define V_ESCAPE  0400000UL     /* vector word: back to parameter mode */
#define V_LIGHT   0200000UL
#define C_ESCAPE  037

static unsigned long memory[ROOM];
static unsigned long at;

static void word(unsigned long w)
{
    if (at < ROOM)
        memory[at++] = w;
}

/* From parameter mode: the beam to x,y unlit, the word after in mode. */
static void go_to(int x, int y, unsigned long mode, int scale)
{
    word(M_POINT | P_SCALE | (unsigned long)scale << 4);
    word(PT_Y | M_POINT | (unsigned long)y);
    word(mode | (unsigned long)x);
}

static unsigned long signed7(int v)
{
    return v < 0 ? 0200UL | (unsigned long)-v : (unsigned long)v;
}

/* From vector mode: a lit line, in words of at most 127 a side. */
static void line(int dx, int dy, int last)
{
    int longest, n, i, x0, y0, x1, y1;
    unsigned long w;

    longest = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    n = (longest + 126) / 127;
    if (n == 0)
        n = 1;
    x0 = y0 = 0;
    for (i = 1; i <= n; i++) {
        x1 = dx * i / n;
        y1 = dy * i / n;
        w = V_LIGHT | signed7(y1 - y0) << 8 | signed7(x1 - x0);
        if (last && i == n)
            w |= V_ESCAPE;
        word(w);
        x0 = x1;
        y0 = y1;
    }
}

static int code(int c)
{
    return c >= 'A' && c <= 'Z' ? c & 077 : c;
}

/* From parameter mode: text with its lower left at x,y. */
static void text(int x, int y, int scale, const char *s)
{
    unsigned long w;
    int i;

    go_to(x, y, M_CHAR, scale);
    for (;;) {
        w = 0;
        for (i = 0; i < 3; i++)
            w = w << 6 | (unsigned long)(*s ? code(*s++) : C_ESCAPE);
        word(w);
        if ((w & 077) == C_ESCAPE)
            return;
    }
}

static void cube(double turn)
{
    static const int edge[12][2] = {
        { 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 },
        { 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 },
        { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }
    };
    int px[8], py[8], i, a, b;
    double x, y, z, t, depth;
    double c1 = cos(turn), s1 = sin(turn);
    double c2 = cos(turn * 0.37 + 0.5), s2 = sin(turn * 0.37 + 0.5);

    for (i = 0; i < 8; i++) {
        x = i & 1 ? 1 : -1;
        y = i & 2 ? 1 : -1;
        z = i & 4 ? 1 : -1;
        t = x * c1 + z * s1;            /* about y */
        z = z * c1 - x * s1;
        x = t;
        t = y * c2 - z * s2;            /* about x */
        z = z * c2 + y * s2;
        y = t;
        depth = 4.0 / (4.0 + z);
        px[i] = 512 + (int)floor(x * depth * 190 + 0.5);
        py[i] = 430 + (int)floor(y * depth * 190 + 0.5);
    }
    for (i = 0; i < 12; i++) {
        a = edge[i][0];
        b = edge[i][1];
        go_to(px[a], py[a], M_VECTOR, 0);
        line(px[b] - px[a], py[b] - py[a], 1);
    }
}

static unsigned long build(double turn)
{
    at = LIST;
    word(P_BRIGHT | 7);

    go_to(16, 16, M_VECTOR, 0);
    line(991, 0, 0);
    line(0, 991, 0);
    line(-991, 0, 0);
    line(0, -991, 1);

    text(368, 900, 2, "J18 TYPE 340");
    text(362, 850, 1, "HELLO FROM A DISPLAY LIST");
    cube(turn);

    word(P_STOP);
    return at - LIST;
}

/* ---- Running it ----------------------------------------------------- */

static unsigned long fetch(void *ctx, unsigned long addr)
{
    (void)ctx;
    return memory[addr % ROOM];
}

static void start(struct dis340 *d, double turn)
{
    unsigned long n;

    n = build(turn);
    d340_write(d, D340_ADDR, LIST);
    d340_write(d, D340_CNT, n);
    d340_write(d, D340_GO, D340_START);
}

static void report(struct dis340 *d)
{
    unsigned long csr = d340_read(d, D340_CSR);

    if (!(csr & D340_STOP) || (csr & D340_ERROR))
        fprintf(stderr, "list ended oddly: CSR %06lo, DPERR %lu, beam %lu,%lu\n",
                csr, d340_read(d, D340_ERR),
                d340_read(d, D340_X), d340_read(d, D340_Y));
}

/* Ticks of 100 ns on a clock that only goes forward. */
static double now_ticks(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e7 + (double)ts.tv_nsec / 100.0;
}

/* -o: no viewer.  Draw a fifth of a second and write what was lit. */
static unsigned char picture[1024][1024];
static unsigned long ndots;

static void paint(void *ctx, int x, int y, int bright, unsigned long elapsed)
{
    (void)ctx;
    (void)elapsed;
    picture[1023 - y][x] = (unsigned char)(95 + bright * 20);
    ndots++;
}

static int to_file(const char *path)
{
    struct dis340 d;
    struct d340_host host;
    unsigned long ticks, list_ticks = 0, lists = 0;
    double turn = 0.6;
    FILE *f;

    host.ctx = NULL;
    host.fetch = fetch;
    host.plot = paint;
    d340_init(&d, &host);
    start(&d, turn);
    for (ticks = 0; ticks < 2000000UL; ticks += 100) {
        d340_run(&d, 100);
        if (d340_read(&d, D340_CSR) & D340_READY) {
            report(&d);
            if (lists++ == 0)
                list_ticks = ticks;
            turn += 0.02;
            start(&d, turn);
        }
    }
    f = fopen(path, "wb");
    if (f == NULL) {
        perror(path);
        return 1;
    }
    fprintf(f, "P5\n1024 1024\n255\n");
    fwrite(picture, 1, sizeof picture, f);
    fclose(f);
    printf("%lu words; one list takes %.1f ms and lights %lu dots; "
           "%lu lists in 200 ms\n",
           at - LIST, (double)list_ticks / D340_TICKS_PER_MS,
           ndots / (lists ? lists : 1), lists);
    return 0;
}

int main(int argc, char **argv)
{
    struct dis340 d;
    struct d340_host host;
    struct p7link link;
    struct timespec nap;
    const char *dial = NULL, *out = NULL;
    int port = 3400, i;
    double then, now, frame_at, turn = 0, second_at;
    unsigned long frames = 0, dots_then = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-d") == 0 && i + 1 < argc)
            dial = argv[++i];
        else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc)
            port = atoi(argv[++i]);
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
            out = argv[++i];
        else {
            fprintf(stderr, "usage: %s [-p port] [-d host | -o file.pgm]\n",
                    argv[0]);
            return 2;
        }
    }
    if (out != NULL)
        return to_file(out);

    p7_init(&link);
    host.ctx = &link;
    host.fetch = fetch;
    host.plot = p7_plot;
    d340_init(&d, &host);
    link.dis = &d;

    if (dial != NULL) {
        if (p7_dial(&link, dial, port) < 0) {
            fprintf(stderr, "no viewer at %s:%d\n", dial, port);
            return 1;
        }
    } else {
        fprintf(stderr, "waiting on 127.0.0.1:%d; run: p7sim -p %d localhost\n",
                port, port);
        if (p7_listen(&link, port) < 0) {
            perror("listen");
            return 1;
        }
    }
    fprintf(stderr, "viewer connected\n");

    nap.tv_sec = 0;
    nap.tv_nsec = 1000000L;             /* a millisecond */
    then = frame_at = second_at = now_ticks();
    start(&d, turn);
    for (;;) {
        nanosleep(&nap, NULL);
        now = now_ticks();
        if (now - then > 1e6)           /* stopped for a while: do not race */
            then = now - 1e6;
        if (!p7_run(&link, (unsigned long)(now - then)))
            break;
        then = now;

        if ((d340_read(&d, D340_CSR) & D340_READY)
            && now - frame_at >= 1e7 / 60) {
            report(&d);
            frame_at = now;
            frames++;
            turn += 0.015;
            start(&d, turn);
        }
        if (now - second_at >= 1e7) {
            fprintf(stderr, "%lu lists and %lu dots a second\n",
                    frames, link.dots - dots_then);
            frames = 0;
            dots_then = link.dots;
            second_at = now;
        }
    }
    fprintf(stderr, "viewer gone\n");
    p7_close(&link);
    return 0;
}
