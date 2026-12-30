/*
 * boingi.c - the list boing340.c builds, without its floating point.
 *
 * Everything that took a sine or a square root there is a table here,
 * made by "boing340 -T" as boingtab.h.  What is left for each list is:
 * three long remainders, a long product and a long quotient, to place
 * and turn the ball; an add and a test for each of its dots; a table
 * read or two for each line of the grid; and copying.
 *
 * No int here goes past 16 bits and no long past 32.
 */

#include "boingi.h"

/*
 * With BOING_BY_HAND everything below but boingi() itself is
 * boingi18.s's, for the J18, and what that shares with this file has
 * names the assembler can see.
 */
#ifdef BOING_BY_HAND
#define BOING_TABLE
#define SHARED
#else
#define SHARED static
#endif

#include "boingtab.h"

#define W(x)      ((boing_word)(x))

/* Fields of 340 words */
#define M_POINT   W(0020000UL)  /* next word's mode, in 15-13 */
#define M_VECTOR  W(0100000UL)
#define M_INCR    W(0140000UL)
#define P_STOP    W(0002000UL)  /* parameter word */
#define P_SCALE   W(0000100UL)  /*   scale in 5-4 */
#define P_BRIGHT  W(0000010UL)  /*   brightness in 2-0 */
#define PT_Y      W(0200000UL)  /* point word: this is y */
#define PT_LIGHT  W(0002000UL)
#define ESCAPE    W(0400000UL)  /* vector or increment word: back to parameter mode */
#define LIGHT     W(0200000UL)

SHARED boing_word *at, *end;

#ifdef BOING_BY_HAND
void word(boing_word w);
void grid(int x0, int y0);
void ball(int x0, int y0, int spin);
void rim(int x0, int y0);
#else
static void word(boing_word w)
{
    if (at < end)
        *at++ = w;
}

/*
 * From parameter mode: set the scale and brightness and put the beam at
 * x,y, lit or not, with the word after in mode.
 */
static void go_to(int x, int y, int lit, boing_word mode, int scale, int bright)
{
    word(M_POINT | P_SCALE | W(scale) << 4 | P_BRIGHT | W(bright));
    word(PT_Y | M_POINT | W(y));
    word(mode | (lit ? PT_LIGHT : 0) | W(x));
}

/*
 * A lit line of n dots four units apart from x,y, along x (across) or
 * along y, forward or back.
 */
static void stroke(int x, int y, int n, int across, int back)
{
    int parts = n / 127 + 1, i, p = 0, q;
    boing_word step;

    if (n == 0)
        return;
    go_to(x, y, 0, M_VECTOR, 2, 3);
    for (i = 1; i <= parts; i++) {
        q = n * i / parts;
        step = W(q - p) | (back ? W(0200) : 0);
        word(LIGHT | (i == parts ? ESCAPE : 0) | (across ? step : step << 8));
        p = q;
    }
}

/*
 * One line of the wall, from lo to hi along its length and at the
 * distance d to one side of the ball's centre, which is at c along it.
 * The ball hides the stretch within a chord of c.
 */
static void wall_line(int fixed, int lo, int hi, int c, int d, int across)
{
    int down, up;

    if (d < 0)
        d = -d;
    if (d >= REACH) {
        stroke(across ? lo : fixed, across ? fixed : lo, (hi - lo) / 4, across, 0);
        return;
    }
    down = boing_chord_down[d];
    up = boing_chord_up[d];
    if (c - lo > down)
        stroke(across ? lo : fixed, across ? fixed : lo,
               (c - lo + 2 - up) / 4, across, 0);
    /* from the far end inward, so its dots stay put as the ball moves */
    if (hi - c > down)
        stroke(across ? hi : fixed, across ? fixed : hi,
               (hi - c + 1 - down) / 4, across, 1);
}

static void grid(int x0, int y0)
{
    int i, k, x, y;

    for (i = 0; i <= COLS; i++) {
        x = WALL_L + i * CELL;
        wall_line(x, WALL_B, WALL_T, y0, x - x0, 0);
        for (k = 0; k < FAN; k++)
            word(boing_fan[i][k]);
    }
    for (i = 0; i <= ROWS; i++) {
        y = WALL_B + i * CELL;
        wall_line(y, WALL_L, WALL_R, x0, y - y0, 1);
    }
    for (k = 0; k < ACROSS; k++)
        word(boing_across[k]);
}

/*
 * The ball's dots, turned by spin: 2048 is one square, 4096 comes round.
 * Each row is a point at its first lit dot and then increments, in
 * stretches that are all lit or all not, as far as its last lit dot.
 * A lit word carries three steps, since the 340 leaves the fourth step
 * of a lit word dark, and an unlit one four; a stretch's first word has
 * the odd ones.
 *
 * This is where the time goes, so a row is read once, and its words are
 * stored without a call; a row is left out if there may not be room.
 */
static void ball(int x0, int y0, int spin)
{
    const unsigned short *dot = boing_fill, *stop;
    boing_word *kept, *first;
    int row, h, x, lit, now, run, k;

    for (row = -HALF; row <= HALF; row++) {
        h = boing_half[row + HALF];
        stop = dot + (2 * h + 1);
        if (end - at < 2 * HALF + 4) {
            dot = stop;
            continue;
        }
        x = x0 - h * PITCH;
        while (dot < stop && ((*dot + spin) & 04000) == 0) {
            dot++;
            x += PITCH;
        }
        if (dot >= stop)
            continue;
        dot++;
        go_to(x, y0 + row * PITCH, 1, M_INCR, 2, FILL);
        first = kept = at;              /* the row as far as a lit dot */
        lit = -1;
        run = 0;
        for (;;) {
            now = dot < stop ? (int)((*dot + spin) & 04000) : -1;
            dot++;
            if (now == lit) {
                run++;
                continue;
            }
            if (lit > 0) {
                *at++ = boing_lit_first[run];
                for (k = boing_lit_more[run]; k < 0; k++)
                    *at++ = W(LIT_FULL);
                kept = at;
            } else if (lit == 0 && now > 0) {
                *at++ = boing_dark_first[run];
                for (k = boing_dark_more[run]; k < 0; k++)
                    *at++ = W(DARK_FULL);
            }
            if (now < 0)
                break;
            lit = now;
            run = 1;
        }
        dot = stop;
        at = kept;
        if (at == first)
            at[-1] &= ~M_INCR;          /* one dot: nothing follows the point */
        else
            at[-1] |= ESCAPE;
    }
}

/* The ball's edge, in dots two units apart. */
static void rim(int x0, int y0)
{
    int px = (x0 + RADIUS + 1) >> 1, py = (y0 + 1) >> 1;
    int which = ((x0 + RADIUS + 1) & 1) << 1 | ((y0 + 1) & 1);
    const boing_word *from = boing_rim[which];
    int n = (int)boing_rim_n[which];

    if (end - at < n + 3)
        return;
    go_to(px * 2, py * 2, 1, M_INCR, 1, 7);
    while (n-- > 0)
        *at++ = *from++;
}
#endif

int boingi(boing_word *list, int room, long ms)
{
    long lap = 2L * SPAN * SPEED_D, m = ms % PERIOD_MS;
    int there, x0, y0, spin;

    /* sideways, in units / SPEED_D: out, and back again */
    there = (int)(ms % lap * SPEED_N % lap);
    if (there > SPAN * SPEED_D)
        there = (int)lap - there;
    x0 = LEFT + (there + SPEED_D / 2) / SPEED_D;
    y0 = LOW + (int)((4L * RISE * m * (PERIOD_MS - m)
                      + PERIOD_MS * PERIOD_MS / 2) / (PERIOD_MS * PERIOD_MS));
    /* it rolls the way it is going, so it turns back at each wall */
    spin = (int)(((long)(LEFT - WALL_L) * SPEED_D + there) * SPIN_K >> 14 & 4095);

    at = list;
    end = list + room;
    grid(x0, y0);
    ball(x0, y0, spin);
    rim(x0, y0);
    word(P_STOP);
    return (int)(at - list);
}
