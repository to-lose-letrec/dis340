/* shim340.c - see shim340.h */

#include <stdlib.h>

#include "../dis340.h"
#include "shim340.h"

struct shim340 {
    struct dis340 dis;
    shim340_fetch fetch;                /* the caller's */
    void *fetch_ctx;
    unsigned int *dots;
    unsigned long count;
    unsigned long room;
    unsigned long lost;
};

static unsigned long fetch(void *ctx, unsigned long addr)
{
    struct shim340 *s = ctx;

    return s->fetch(s->fetch_ctx, addr);
}

static void plot(void *ctx, int x, int y, int bright, unsigned long elapsed)
{
    struct shim340 *s = ctx;
    unsigned int *p;
    unsigned long room;

    if (s->count == s->room) {
        room = s->room ? s->room * 2 : 4096;
        p = realloc(s->dots, room * 4 * sizeof *p);
        if (p == NULL) {
            s->lost++;
            return;
        }
        s->dots = p;
        s->room = room;
    }
    p = s->dots + s->count * 4;
    p[0] = (unsigned int)x;
    p[1] = (unsigned int)y;
    p[2] = (unsigned int)bright;
    p[3] = (unsigned int)elapsed;
    s->count++;
}

struct shim340 *shim340_new(shim340_fetch user_fetch, void *ctx)
{
    struct shim340 *s;
    struct d340_host host;

    s = calloc(1, sizeof *s);
    if (s == NULL)
        return NULL;
    s->fetch = user_fetch;
    s->fetch_ctx = ctx;
    host.ctx = s;
    host.fetch = fetch;
    host.plot = plot;
    d340_init(&s->dis, &host);
    return s;
}

void shim340_free(struct shim340 *s)
{
    if (s != NULL) {
        free(s->dots);
        free(s);
    }
}

void shim340_reset(struct shim340 *s)
{
    d340_reset(&s->dis);
    s->count = 0;
    s->lost = 0;
}

unsigned long shim340_read(const struct shim340 *s, int reg)
{
    return d340_read(&s->dis, reg);
}

void shim340_write(struct shim340 *s, int reg, unsigned long value)
{
    d340_write(&s->dis, reg, value);
}

void shim340_pen(struct shim340 *s, int x, int y, int down)
{
    d340_pen(&s->dis, x, y, down);
}

int shim340_request(const struct shim340 *s)
{
    return d340_request(&s->dis);
}

unsigned long shim340_run(struct shim340 *s, unsigned long ticks)
{
    s->count = 0;
    d340_run(&s->dis, ticks);
    return s->count;
}

const unsigned int *shim340_dots(const struct shim340 *s)
{
    return s->dots;
}

unsigned long shim340_lost(const struct shim340 *s)
{
    return s->lost;
}
