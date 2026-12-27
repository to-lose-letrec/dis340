/*
 * play340.c - play a file of display lists from conv340.py, one list a
 * frame, on the Type 340 in the host's time.  No J18 is involved: this
 * is the display given its lists as fast as it can take them.
 *
 *   play340 file            wait on 127.0.0.1:3400 for "p7sim localhost"
 *   play340 -d host file    dial a p7sim that is listening
 *   play340 -p port ...     another port
 *   play340 -s seconds ...  begin that far into the film
 *   play340 -t file         no viewer: time every list and report
 *
 * A list is drawn again and again until its frame's time is up, at most
 * sixty times a second.  A list that takes longer than a frame is
 * finished, and the frames it ran over are dropped.
 */

#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "dis340.h"
#include "p7link.h"

static unsigned int *words;     /* every list, end to end */
static unsigned long *first;    /* where frame k begins */
static unsigned long *length;
static unsigned long nframes;
static double fps;
static unsigned long base;      /* of the list being drawn */

static unsigned long fetch(void *ctx, unsigned long addr)
{
    (void)ctx;
    return words[base + addr];
}

static int load(const char *path)
{
    FILE *f;
    unsigned long k, total = 0, room = 0;
    unsigned int n;
    unsigned int *grown;

    f = fopen(path, "rb");
    if (f == NULL) {
        perror(path);
        return -1;
    }
    if (fscanf(f, "340LIST %lf %lu", &fps, &nframes) != 2 || getc(f) != '\n'
        || fps <= 0) {
        fprintf(stderr, "%s is not a file of display lists\n", path);
        return -1;
    }
    first = malloc((nframes + 1) * sizeof *first);
    length = malloc((nframes + 1) * sizeof *length);
    if (first == NULL || length == NULL)
        return -1;
    for (k = 0; k < nframes; k++) {
        if (fread(&n, sizeof n, 1, f) != 1)
            break;
        if (total + n > room) {
            room = (total + n) * 2;
            grown = realloc(words, room * sizeof *words);
            if (grown == NULL)
                return -1;
            words = grown;
        }
        if (fread(words + total, sizeof *words, n, f) != n)
            break;
        first[k] = total;
        length[k] = n;
        total += n;
    }
    fclose(f);
    if (k < nframes) {
        fprintf(stderr, "%s ends early, at frame %lu\n", path, k);
        nframes = k;
    }
    return nframes > 0 ? 0 : -1;
}

static void start(struct dis340 *d, unsigned long k)
{
    base = first[k];
    d340_write(d, D340_ADDR, 0);
    d340_write(d, D340_CNT, length[k]);
    d340_write(d, D340_GO, D340_START);
}

static int ended_well(struct dis340 *d)
{
    unsigned long csr = d340_read(d, D340_CSR);

    return (csr & D340_STOP) && !(csr & D340_ERROR);
}

static double now_ticks(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e7 + (double)ts.tv_nsec / 100.0;
}

/* ---- -t: how long is each list? ------------------------------------- */

static unsigned long lit;

static void count_dot(void *ctx, int x, int y, int bright, unsigned long e)
{
    (void)ctx;
    (void)x;
    (void)y;
    (void)bright;
    (void)e;
    lit++;
}

static int time_lists(void)
{
    struct dis340 d;
    struct d340_host host;
    unsigned long k, t, worst = 0, worst_at = 0, over = 0, odd = 0;
    unsigned long over60 = 0, most = 0;
    double sum = 0, dots = 0, frame = 1e7 / fps;

    host.ctx = NULL;
    host.fetch = fetch;
    host.plot = count_dot;
    d340_init(&d, &host);
    for (k = 0; k < nframes; k++) {
        lit = 0;
        start(&d, k);
        for (t = 0; !(d340_read(&d, D340_CSR) & D340_READY) && t < 100000000UL;
             t += 50)
            d340_run(&d, 50);
        if (!ended_well(&d))
            odd++;
        if (t > worst) {
            worst = t;
            worst_at = k;
        }
        if (lit > most)
            most = lit;
        if ((double)t > frame)
            over++;
        if (t > 10000000UL / 60)
            over60++;
        sum += (double)t;
        dots += (double)lit;
    }
    printf("%lu frames at %g a second\n", nframes, fps);
    printf("a list takes %.1f ms on average, %.1f ms at worst (frame %lu, %.0f s in)\n",
           sum / (double)nframes / D340_TICKS_PER_MS,
           (double)worst / D340_TICKS_PER_MS, worst_at, (double)worst_at / fps);
    printf("and lights %.0f dots on average, %lu at most\n",
           dots / (double)nframes, most);
    printf("lists too long to redraw sixty times a second: %lu (%.0f%%)\n",
           over60, 100.0 * (double)over60 / (double)nframes);
    printf("lists longer than their frame: %lu;  lists that ended oddly: %lu\n",
           over, odd);
    return odd != 0;
}

/* ---- Playing -------------------------------------------------------- */

int main(int argc, char **argv)
{
    struct dis340 d;
    struct d340_host host;
    struct p7link link;
    struct timespec nap;
    const char *dial = NULL, *file = NULL;
    int port = 3400, timing = 0, i;
    double skip = 0, began, then, now, drawn_at, second_at;
    unsigned long k, due, passes = 0, shown = 0, dropped = 0, dots_then = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-d") == 0 && i + 1 < argc)
            dial = argv[++i];
        else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc)
            port = atoi(argv[++i]);
        else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc)
            skip = atof(argv[++i]);
        else if (strcmp(argv[i], "-t") == 0)
            timing = 1;
        else if (argv[i][0] != '-' && file == NULL)
            file = argv[i];
        else
            file = NULL, i = argc;
    }
    if (file == NULL) {
        fprintf(stderr, "usage: %s [-t] [-s seconds] [-p port] [-d host] file\n",
                argv[0]);
        return 2;
    }
    if (load(file) < 0)
        return 1;
    if (timing)
        return time_lists();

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

    nap.tv_sec = 0;
    nap.tv_nsec = 500000L;
    k = (unsigned long)(skip * fps);
    if (k >= nframes)
        k = nframes - 1;
    began = now_ticks() - (double)k * 1e7 / fps;
    then = second_at = now_ticks();
    drawn_at = then;
    start(&d, k);
    for (;;) {
        nanosleep(&nap, NULL);
        now = now_ticks();
        if (now - then > 1e6)
            then = now - 1e6;
        if (!p7_run(&link, (unsigned long)(now - then)))
            break;
        then = now;

        if (d340_read(&d, D340_CSR) & D340_READY) {
            due = (unsigned long)((now - began) * fps / 1e7);
            if (due >= nframes)
                break;
            if (due != k) {
                dropped += due - k - 1;
                k = due;
                shown++;
                passes++;
                drawn_at = now;
                start(&d, k);
            } else if (now - drawn_at >= 1e7 / 60) {
                passes++;
                drawn_at = now;
                start(&d, k);
            }
        }
        if (now - second_at >= 1e7) {
            fprintf(stderr, "%5.0f s: %lu frames, %lu dropped, %lu passes, %lu dots\n",
                    (now - began) / 1e7, shown, dropped, passes,
                    link.dots - dots_then);
            shown = dropped = passes = 0;
            dots_then = link.dots;
            second_at = now;
        }
    }
    p7_close(&link);
    return 0;
}
