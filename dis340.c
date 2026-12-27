/*
 * dis340.c - DEC Type 340 display with 342 character generator.
 *
 * The simulation of the 340 and 342 is by aap (Angelo Papenhoff), from
 * pdp6/dis340.c in https://github.com/aap/blincolnlights.  This version
 * puts it behind a J18 register block, fetches its list by DMA, and is
 * written in C89.  Changes in behavior are marked "J18:".
 *
 * MIT License
 *
 * Copyright (c) 2023 aap
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <string.h>

#include "dis340.h"
#include "chars340.h"

#define WORD_MASK   0777777UL
#define COORD_MASK  01777
#define MAX_ELAPSED 0x7FFFFFFFUL

/* The width bits of w that start at bit pos. */
#define FIELD(w, pos, width) \
    ((int)(((w) >> (pos)) & ((1UL << (width)) - 1)))

enum mode {
    PARAMETER,
    POINT,
    SLAVE,
    CHARACTER,
    VECTOR,
    VECTOR_CONT,
    INCREMENT,
    SUBROUTINE
};

enum state {
    IDLE,
    LOAD,
    LIGHT,
    DECODE,
    POINT_LIGHT,
    STEP_DONE,
    CHAR_STROKE,
    CHAR_LIGHT,
    NEXT_WORD
};

/* Delays, in ticks of 100 ns */
enum {
    T_LOAD   = 28,
    T_LIGHT  = 5,
    T_STEP   = 10,
    T_SETTLE = 350,             /* the beam crossing the screen */
    T_LOAD_Y = 2
};

/* Control strokes in the character table */
enum {
    S_ESCAPE    = 0040,
    S_RETURN    = 0100,
    S_SHIFT_IN  = 0200,
    S_SHIFT_OUT = 0400
};

/* ---- Time and light ------------------------------------------------- */

static void add_elapsed(struct dis340 *d, unsigned long ticks)
{
    if (ticks > MAX_ELAPSED - d->elapsed)
        d->elapsed = MAX_ELAPSED;
    else
        d->elapsed += ticks;
}

static void spend(struct dis340 *d, int ticks)
{
    d->credit -= ticks;
    add_elapsed(d, (unsigned long)ticks);
}

static void light(struct dis340 *d)
{
    int dx, dy;

    if (d->pen_down && d->pen_enable) {
        dx = d->pen_x - d->x;
        dy = d->pen_y - d->y;
        if (dx >= -2 && dx <= 2 && dy >= -2 && dy <= 2
            && dx * dx + dy * dy <= 4)
            d->pen_find = 1;
    }
    d->host.plot(d->host.ctx, d->x, d->y, d->bright, d->elapsed);
    d->elapsed = 0;
}

/* ---- Pieces of the 340 ---------------------------------------------- */

static void escape(struct dis340 *d)
{
    d->mode = PARAMETER;
    d->pen_find = 0;
}

static void check_pen(struct dis340 *d)
{
    if (d->pen_find && d->pen_enable)
        d->pen_flag = 1;
}

/* Bits 15-13 of parameter and point words choose the next word's mode. */
static void set_mode(struct dis340 *d)
{
    d->mode = FIELD(d->br, 13, 3);
    if (d->br & 010000)
        d->pen_enable = (d->br & 04000) != 0;
}

/*
 * The rate multiplier counts to 177 while a vector is drawn.  A short
 * vector counts by a larger power of two, so it takes fewer steps.
 */
static void init_multiplier(struct dis340 *d)
{
    int dx, dy, longest, bit;

    dx = FIELD(d->br, 0, 7);
    dy = FIELD(d->br, 8, 7);
    longest = dx > dy ? dx : dy;

    d->brm_add = 1;
    for (bit = 0100; bit > 040 && !(longest & bit); bit >>= 1)
        d->brm_add *= 2;
    d->brm_flip = d->brm_add - 1;
}

static void shift_word(struct dis340 *d)
{
    d->shift >>= 1;
    d->points = (d->points << 4) & 03777777UL;
    d->codes = (d->codes << 6) & WORD_MASK;
}

static void count_multiplier(struct dis340 *d)
{
    d->brm = ((d->brm + d->brm_add) ^ d->brm_flip) & 0177;
    shift_word(d);
}

/*
 * Which way does this axis move on this count?  delta is a sign and
 * seven bits; rising is the set of multiplier bits that went 0 to 1.
 * The first bit to rise is tried against the last bit of delta.
 */
static int vector_step(int delta, int rising)
{
    int i;

    for (i = 0; i < 7; i++)
        if ((rising & (1 << i)) && (delta & (0100 >> i)))
            return (delta & 0200) ? -1 : 1;
    return 0;
}

/* The two-bit direction codes of increment words and strokes */
static int code_step(int code)
{
    if (code == 2)
        return 1;
    if (code == 3)
        return -1;
    return 0;
}

static void move(struct dis340 *d, int xstep, int ystep)
{
    int size;

    size = 1 << d->scale;
    d->x += xstep * size;
    d->y += ystep * size;
    if (xstep || ystep)
        d->moved = d->mode != CHARACTER;

    if (d->x < 0 || d->x > COORD_MASK)
        d->xedge = 1;
    if (d->y < 0 || d->y > COORD_MASK)
        d->yedge = 1;
    d->x &= COORD_MASK;
    d->y &= COORD_MASK;

    check_pen(d);
    if (d->mode == INCREMENT && (d->shift & 1))
        d->halt = 1;
}

/* ---- The end of a list ---------------------------------------------- */

static void finish(struct dis340 *d, int error)
{
    d->busy = 0;
    d->error = error;
    d->state = IDLE;
}

/* ---- One state of the sequencer ------------------------------------- */

/* J18: words come by DMA, one at a time, where the PDP-6 sent pairs. */
static void do_idle(struct dis340 *d)
{
    if (!d->want_word) {
        finish(d, D340_OK);
        return;
    }
    if (d->left == 0) {
        finish(d, D340_ECOUNT);
        return;
    }
    d->br = d->host.fetch(d->host.ctx, d->next) & WORD_MASK;
    d->next = (d->next + 1) & WORD_MASK;
    d->left--;

    d->want_word = 0;
    d->brm = 0;
    d->halt = 0;
    d->moved = 0;
    d->shift = 0;
    d->xedge = 0;
    d->yedge = 0;

    spend(d, T_LOAD);
    d->state = LOAD;
}

static void do_load(struct dis340 *d)
{
    check_pen(d);
    if (d->mode == INCREMENT)
        d->shift = 010;
    if (d->mode == CHARACTER)
        d->shift = 004;
    d->points = d->br;
    d->codes = d->br;
    init_multiplier(d);
    d->state = LIGHT;
}

static void decode_parameter(struct dis340 *d)
{
    set_mode(d);
    if (d->br & 010)
        d->bright = FIELD(d->br, 0, 3);
    if (d->br & 0100)
        d->scale = FIELD(d->br, 4, 2);
    if (d->br & 02000) {
        d->stop = 1;
        d->state = IDLE;
    } else {
        d->state = NEXT_WORD;
    }
}

static void decode_point(struct dis340 *d)
{
    if (d->pen_flag) {
        d->state = IDLE;
        return;
    }
    set_mode(d);
    if (d->br & 0200000UL) {
        d->y = FIELD(d->br, 0, 10);
        spend(d, T_LOAD_Y);
        if (d->br & 02000)
            spend(d, T_SETTLE);
    } else {
        d->x = FIELD(d->br, 0, 10);
        spend(d, T_SETTLE);
    }
    d->state = POINT_LIGHT;
}

static void decode_line(struct dis340 *d)
{
    int halt, before, rising, code, xstep, ystep;

    halt = d->halt;
    before = d->brm;
    count_multiplier(d);

    if (d->mode == INCREMENT) {
        code = FIELD(d->points, 16, 4);
        xstep = code_step(code >> 2);
        ystep = code_step(code & 3);
    } else {
        rising = ~before & d->brm;
        xstep = vector_step(FIELD(d->br, 0, 8), rising);
        ystep = vector_step(FIELD(d->br, 8, 8), rising);
    }
    move(d, xstep, ystep);

    if (halt) {
        if (d->br & 0400000UL)
            escape(d);
        d->state = NEXT_WORD;
    } else {
        spend(d, T_STEP);
        d->state = STEP_DONE;
    }
}

static void do_decode(struct dis340 *d)
{
    switch (d->mode) {
    case PARAMETER:
        decode_parameter(d);
        break;
    case POINT:
        decode_point(d);
        break;
    case VECTOR:
    case VECTOR_CONT:
    case INCREMENT:
        decode_line(d);
        break;
    case CHARACTER:
        d->stroke = chars[FIELD(d->codes, 12, 6) + d->char_case];
        d->state = CHAR_STROKE;
        break;
    default:
        /* J18: the original waits forever here. */
        finish(d, D340_EMODE);
        break;
    }
}

static void do_step_done(struct dis340 *d)
{
    int mode;

    d->state = IDLE;
    if (d->mode == VECTOR && d->brm == 0177)
        d->halt = 1;
    if (d->xedge || d->yedge) {
        /*
         * J18: the original clears the mode before testing it, so a
         * vector drawn to the edge never asks for the next word.
         */
        mode = d->mode;
        escape(d);
        if (mode == VECTOR_CONT)
            d->state = NEXT_WORD;
    } else if (!d->pen_flag) {
        d->state = LIGHT;
    }
}

static void end_char(struct dis340 *d)
{
    if (d->shift & 1) {
        d->state = NEXT_WORD;
    } else {
        shift_word(d);
        d->state = LIGHT;
    }
}

static void do_char_stroke(struct dis340 *d)
{
    int s;

    s = *d->stroke++;
    d->cur_stroke = s;

    if (s == 0) {
        end_char(d);
    } else if (s & S_ESCAPE) {
        escape(d);
        d->state = NEXT_WORD;
    } else if (s & S_RETURN) {
        d->x = 0;
        end_char(d);
    } else if (s & S_SHIFT_IN) {
        d->char_case = 0;
        end_char(d);
    } else if (s & S_SHIFT_OUT) {
        d->char_case = 64;
        end_char(d);
    } else {
        move(d, code_step((s >> 2) & 3), code_step(s & 3));
        spend(d, T_STEP);
        d->state = CHAR_LIGHT;
    }
}

static void step(struct dis340 *d)
{
    switch (d->state) {
    case IDLE:
        do_idle(d);
        break;
    case LOAD:
        do_load(d);
        break;
    case LIGHT:
        if (d->moved && (d->br & 0200000UL))
            light(d);
        spend(d, T_LIGHT);
        d->state = DECODE;
        break;
    case DECODE:
        do_decode(d);
        break;
    case POINT_LIGHT:
        if (d->br & 02000)
            light(d);
        spend(d, T_LIGHT);
        d->state = NEXT_WORD;
        break;
    case STEP_DONE:
        do_step_done(d);
        break;
    case CHAR_STROKE:
        do_char_stroke(d);
        break;
    case CHAR_LIGHT:
        if (d->cur_stroke & I)
            light(d);
        spend(d, T_LIGHT);
        d->state = CHAR_STROKE;
        break;
    case NEXT_WORD:
        d->want_word = 1;
        d->xedge = 0;
        d->yedge = 0;
        d->state = IDLE;
        break;
    }
}

/* ---- The J18 side --------------------------------------------------- */

static void go(struct dis340 *d, unsigned long command)
{
    if (command == D340_HALT) {
        if (d->busy)
            finish(d, D340_OK);
        return;
    }
    if (d->busy)
        return;

    if (command == D340_START) {
        d->next = d->addr;
        d->left = d->count;
        d->char_case = 0;
        d->pen_enable = 0;
        escape(d);
        d->state = NEXT_WORD;
    } else if (command == D340_RESUME) {
        d->pen_enable = 0;
        d->pen_find = 0;
        /*
         * J18: after a pen hit, take up the interrupted word as the
         * original does.  After a stop or an edge, go on to the next.
         */
        if (d->pen_flag && !d->stop && !d->xedge && !d->yedge
            && d->error == D340_OK) {
            spend(d, T_STEP);
            d->state = STEP_DONE;
        } else {
            d->state = NEXT_WORD;
        }
    } else {
        return;
    }
    d->pen_flag = 0;
    d->stop = 0;
    d->error = D340_OK;
    d->busy = 1;
}

void d340_init(struct dis340 *d, const struct d340_host *host)
{
    memset(d, 0, sizeof *d);
    d->host = *host;
    d340_reset(d);
}

void d340_reset(struct dis340 *d)
{
    struct d340_host host;

    host = d->host;
    memset(d, 0, sizeof *d);
    d->host = host;
    d->csr = 4;
    d->state = IDLE;
}

unsigned long d340_read(const struct dis340 *d, int reg)
{
    unsigned long v;

    switch (reg) {
    case D340_CSR:
        v = d->csr;
        if (!d->busy)
            v |= D340_READY;
        if (d->error != D340_OK)
            v |= D340_ERROR;
        if (d->stop)
            v |= D340_STOP;
        if (d->xedge)
            v |= D340_XEDGE;
        if (d->yedge)
            v |= D340_YEDGE;
        if (d->pen_flag)
            v |= D340_PEN;
        return v;
    case D340_ADDR:
        return d->addr;
    case D340_CNT:
        return d->count;
    case D340_X:
        return (unsigned long)d->x;
    case D340_Y:
        return (unsigned long)d->y;
    case D340_ERR:
        return (unsigned long)d->error;
    default:
        return 0;
    }
}

void d340_write(struct dis340 *d, int reg, unsigned long value)
{
    value &= WORD_MASK;
    switch (reg) {
    case D340_CSR:
        d->csr = value & (D340_IE | 7);
        break;
    case D340_GO:
        go(d, value);
        break;
    case D340_ADDR:
        d->addr = value;
        break;
    case D340_CNT:
        d->count = value;
        break;
    default:
        break;
    }
}

void d340_run(struct dis340 *d, unsigned long ticks)
{
    if (ticks > MAX_ELAPSED)
        ticks = MAX_ELAPSED;
    if (!d->busy) {
        add_elapsed(d, ticks);
        d->credit = 0;
        return;
    }
    if (d->credit > 0)
        d->credit = 0;
    d->credit += (long)ticks;
    while (d->busy && d->credit > 0)
        step(d);
    if (!d->busy) {
        if (d->credit > 0)
            add_elapsed(d, (unsigned long)d->credit);
        d->credit = 0;
    }
}

void d340_pen(struct dis340 *d, int x, int y, int down)
{
    d->pen_x = x;
    d->pen_y = y;
    d->pen_down = down;
}

int d340_request(const struct dis340 *d)
{
    if (!d->busy && (d->csr & D340_IE))
        return (int)(d->csr & 7);
    return 0;
}
