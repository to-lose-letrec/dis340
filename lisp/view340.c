/* view340.c - see view340.h */

#include <stddef.h>
#include <stdlib.h>

#include "../dis340.h"
#include "../p7link.h"
#include "view340.h"

struct view340 {
    struct dis340 dis;
    struct p7link link;
    const unsigned int *memory;         /* the caller's, during a run */
    unsigned long words;
};

static unsigned long fetch(void *ctx, unsigned long addr)
{
    struct p7link *p = ctx;
    struct view340 *v = (struct view340 *)((char *)p
                        - offsetof(struct view340, link));

    return addr < v->words ? v->memory[addr] : 0;
}

struct view340 *view340_new(int port)
{
    struct view340 *v;
    struct d340_host host;

    v = calloc(1, sizeof *v);
    if (v == NULL)
        return NULL;
    p7_init(&v->link);
    host.ctx = &v->link;                /* p7_plot's */
    host.fetch = fetch;
    host.plot = p7_plot;
    d340_init(&v->dis, &host);
    v->link.dis = &v->dis;
    if (p7_open(&v->link, port) < 0) {
        free(v);
        return NULL;
    }
    return v;
}

void view340_free(struct view340 *v)
{
    if (v != NULL) {
        p7_close(&v->link);
        free(v);
    }
}

void view340_reset(struct view340 *v)
{
    d340_reset(&v->dis);
}

unsigned long view340_read(const struct view340 *v, int reg)
{
    return d340_read(&v->dis, reg);
}

void view340_write(struct view340 *v, int reg, unsigned long value)
{
    d340_write(&v->dis, reg, value);
}

int view340_run(struct view340 *v, unsigned long ticks,
                const unsigned int *memory, unsigned long words)
{
    int attached;

    v->memory = memory;
    v->words = words;
    attached = p7_run(&v->link, ticks);
    v->memory = NULL;
    v->words = 0;
    return attached;
}

unsigned long view340_dots(const struct view340 *v)
{
    return v->link.dots;
}
