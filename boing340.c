/*
 * boing340.c - a checkered ball bouncing in front of a grid, after the
 * Amiga's, as a Type 340 display list rebuilt for every pass and run in
 * the host's time.
 *
 *   boing340                wait on 127.0.0.1:3400 for "p7sim localhost"
 *   boing340 -d host        dial a p7sim that is listening
 *   boing340 -p port ...    another port
 *   boing340 -o file.pgm    no viewer: draw one list, write its dots as
 *                           a picture, and say how long it took
 *   boing340 -t seconds     with -o: the moment to draw (default 0.7)
 *   boing340 -T             write boingtab.h, the tables boingi.c is built
 *                           on, to standard output
 *
 * Built with -DINTEGER and boingi.c, the list comes from boingi(), which
 * has no floating point in it, and there is one more:
 *
 *   boingi340 -c [step]     no viewer: draw both lists every step
 *                           milliseconds (default 7) for one whole cycle
 *                           of the motion and count the places lit in
 *                           one picture and not the other
 *
 * The grid is vectors, cut where the ball is in front of it.  The ball
 * is rows of increments, lit over its dark squares and unlit over its
 * light ones, inside a circle.
 */

#define _POSIX_C_SOURCE 200112L

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "dis340.h"
#include "p7link.h"
#ifdef INTEGER
#include "boingi.h"
#endif

#define LIST   0100
#define ROOM   16384

/* Fields of 340 words */
#define M_POINT   0020000UL     /* next word's mode, in 15-13 */
#define M_VECTOR  0100000UL
#define M_INCR    0140000UL
#define P_STOP    0002000UL     /* parameter word */
#define P_SCALE   0000100UL     /*   scale in 5-4 */
#define P_BRIGHT  0000010UL     /*   brightness in 2-0 */
#define PT_Y      0200000UL     /* point word: this is y */
#define PT_LIGHT  0002000UL
#define ESCAPE    0400000UL     /* vector or increment word: back to parameter mode */
#define LIGHT     0200000UL

/* The scene, in screen units */
#define WALL_L    152
#define WALL_B    232
#define CELL      48
#define COLS      15
#define ROWS      12
#define WALL_R    (WALL_L + COLS * CELL)
#define WALL_T    (WALL_B + ROWS * CELL)
#define FLOOR_B   160
#define RADIUS    116
#define GAP       8             /* clear of the ball, where the grid is cut */
#define PITCH     4             /* the ball's dots are this far apart */
#define FILL      4             /* and this bright, of 7; its edge is 7 */
#define PI        3.14159265358979323846
#define PI2       (2 * PI)
#define TILE      (PI / 8)    /* a square of the ball: 22.5 degrees */
#define TILT      0.30          /* the ball's axis leans this far, radians */
#define PERIOD    2.2           /* seconds from one bounce to the next */
#define SPEED     150           /* units a second, sideways */
#define ROLL      1.6           /* how fast it turns as it goes sideways */
#define MARGIN_X  12            /* the ball turns this far from a side wall, */
#define MARGIN_B  6             /* this far above the floor, */
#define MARGIN_T  30            /* and this far below the top */
#define SPAN      (WALL_R - WALL_L - 2 * (RADIUS + MARGIN_X))
#define LEFT      (WALL_L + RADIUS + MARGIN_X)
#define LOW       (WALL_B + RADIUS + MARGIN_B)
#define HIGH      (WALL_T - RADIUS - MARGIN_T)



static unsigned long memory[ROOM];
static unsigned long at;

static void word(unsigned long w)
{
    if (at < ROOM)
        memory[at++] = w;
}

/*
 * From parameter mode: set the scale and brightness and put the beam at
 * x,y, lit or not, with the word after in mode.
 */
static void go_to(int x, int y, int lit, unsigned long mode, int scale, int bright)
{
    word(M_POINT | P_SCALE | (unsigned long)scale << 4
         | P_BRIGHT | (unsigned long)bright);
    word(PT_Y | M_POINT | (unsigned long)y);
    word(mode | (lit ? PT_LIGHT : 0) | (unsigned long)x);
}

static unsigned long signed7(int v)
{
    return v < 0 ? 0200UL | (unsigned long)-v : (unsigned long)v;
}

/* A lit line, in dots four units apart. */
static void line(double x0, double y0, double x1, double y1, int bright)
{
    int dx, dy, n, i, px = 0, py = 0, qx, qy;

    dx = (int)floor((x1 - x0) / 4 + 0.5);
    dy = (int)floor((y1 - y0) / 4 + 0.5);
    n = (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) / 127 + 1;
    if (dx == 0 && dy == 0)
        return;
    go_to((int)(x0 + 0.5), (int)(y0 + 0.5), 0, M_VECTOR, 2, bright);
    for (i = 1; i <= n; i++) {
        qx = dx * i / n;
        qy = dy * i / n;
        word(LIGHT | (i == n ? ESCAPE : 0)
             | signed7(qy - py) << 8 | signed7(qx - px));
        px = qx;
        py = qy;
    }
}

/*
 * The part of a line that the ball does not hide.  The ball is a disc
 * here, so at most one stretch of the line is behind it.
 */
static void grid_line(double x0, double y0, double x1, double y1,
                      double cx, double cy)
{
    double dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    double r = RADIUS + GAP, fx = x0 - cx, fy = y0 - cy;
    double b = (fx * dx + fy * dy) / len2;
    double disc = b * b - (fx * fx + fy * fy - r * r) / len2;
    double t0, t1;

    if (disc <= 0) {
        line(x0, y0, x1, y1, 3);
        return;
    }
    t0 = -b - sqrt(disc);
    t1 = -b + sqrt(disc);
    if (t1 <= 0 || t0 >= 1) {
        line(x0, y0, x1, y1, 3);
        return;
    }
    if (t0 > 0)
        line(x0, y0, x0 + dx * t0, y0 + dy * t0, 3);
    /* from the far end inward, so its dots stay put as the ball moves */
    if (t1 < 1)
        line(x1, y1, x0 + dx * t1, y0 + dy * t1, 3);
}

static double floor_x(double x, double y)
{
    /* the floor spreads as it comes forward */
    return 512 + (x - 512) * (1 + 0.22 * (WALL_B - y) / (WALL_B - FLOOR_B));
}

static void grid(double cx, double cy)
{
    int i;
    double x, y;

    for (i = 0; i <= COLS; i++) {
        x = WALL_L + i * CELL;
        grid_line(x, WALL_B, x, WALL_T, cx, cy);
        grid_line(x, WALL_B, floor_x(x, FLOOR_B), FLOOR_B, cx, cy);
    }
    for (i = 0; i <= ROWS; i++) {
        y = WALL_B + i * CELL;
        grid_line(WALL_L, y, WALL_R, y, cx, cy);
    }
    for (i = 1; i <= 3; i++) {
        y = WALL_B - (WALL_B - FLOOR_B) * i * i / 9.0;
        grid_line(floor_x(WALL_L, y), y, floor_x(WALL_R, y), y, cx, cy);
    }
}

/*
 * Where on the ball a point of its disc is: latitude from 0 at one pole
 * to pi at the other, longitude from -pi/2 to pi/2.  u,v run -1 to 1.
 */
static void place(double u, double v, double *lat, double *lon)
{
    double w, a, b;

    w = sqrt(1 - u * u - v * v);
    a = u * cos(TILT) - v * sin(TILT);          /* stand the axis up */
    b = u * sin(TILT) + v * cos(TILT);
    if (b > 1)
        b = 1;
    if (b < -1)
        b = -1;
    *lat = asin(b) + PI / 2;
    *lon = atan2(a, w);
}

/* Is the ball dark there, turned by spin? */
static int dark(double u, double v, double spin)
{
    double lat, lon;

    place(u, v, &lat, &lon);
    lon += spin;
    lon -= PI2 * floor(lon / PI2);
    return ((int)(lat / TILE) + (int)(lon / TILE)) & 1;
}

/*
 * Steps of one dot to the right, lit or not.  A lit word carries three,
 * since the 340 leaves the fourth step of a lit word dark; an unlit one
 * carries four.  The odd steps go in the first word.
 */
static void steps(int n, int lit, int last)
{
    int per = lit ? 3 : 4, k, m = (n - 1) % per + 1;
    unsigned long w;

    for (; n > 0; m = per) {
        w = lit ? LIGHT : 0;
        for (k = 0; k < m; k++)
            w |= 010UL << (12 - 4 * k);         /* x + 1 */
        n -= m;
        if (n == 0 && last)
            w |= ESCAPE;
        word(w);
    }
}

static void ball(double cx, double cy, double spin)
{
    int row, col, rows = RADIUS / PITCH, first, lastlit, run, lit, c;
    int x0 = (int)(cx + 0.5), y0 = (int)(cy + 0.5);
    double u, v, half;
    static char mark[2 * RADIUS / PITCH + 3];

    for (row = -rows; row <= rows; row++) {
        v = (double)row * PITCH / RADIUS;
        half = sqrt(1 - v * v) * RADIUS / PITCH;
        first = -1;
        lastlit = -1;
        for (col = -(int)half; col <= (int)half; col++) {
            u = (double)col * PITCH / RADIUS;
            c = col + rows + 1;
            mark[c] = (char)(u * u + v * v < 1 && dark(u, v, spin));
            if (mark[c]) {
                if (first < 0)
                    first = c;
                lastlit = c;
            }
        }
        if (first < 0)
            continue;
        go_to(x0 + (first - rows - 1) * PITCH, y0 + row * PITCH, 1,
              first == lastlit ? 0 : M_INCR, 2, FILL);
        /* the rest of the row, in stretches that are all lit or all not */
        for (c = first + 1; c <= lastlit; c += run) {
            lit = mark[c];
            for (run = 1; c + run <= lastlit && mark[c + run] == lit; run++)
                ;
            steps(run, lit, c + run > lastlit);
        }
    }
}

/* The ball's edge, in dots two units apart. */
static void rim(double cx, double cy)
{
    int n = (int)(PI2 * RADIUS), i, x, y, px, py, count = 0, k = 0;
    unsigned long w = LIGHT;

    px = (int)floor((cx + RADIUS) / 2 + 0.5);
    py = (int)floor(cy / 2 + 0.5);
    go_to(px * 2, py * 2, 1, M_INCR, 1, 7);
    for (i = 1; i <= n; i++) {
        x = (int)floor((cx + RADIUS * cos(PI2 * i / n)) / 2 + 0.5);
        y = (int)floor((cy + RADIUS * sin(PI2 * i / n)) / 2 + 0.5);
        if (x == px && y == py)
            continue;
        w |= ((x > px ? 010UL : x < px ? 014UL : 0)
              | (y > py ? 002UL : y < py ? 003UL : 0)) << (12 - 4 * k);
        px = x;
        py = y;
        count++;
        if (++k == 3) {
            word(w);
            w = LIGHT;
            k = 0;
        }
    }
    if (k > 0)
        word(w);
    if (count > 0)
        memory[at - 1] |= ESCAPE;
    else
        word(ESCAPE);
}

static double ball_x, ball_y;           /* where build last put the ball */

/* The list for the moment t, in seconds.  Returns its length. */
static unsigned long build(double t)
{
    double span = SPAN, travel, phase, cx, cy;
    double low = LOW, high = HIGH;

    travel = fmod(t * SPEED, 2 * span);
    cx = LEFT + (travel < span ? travel : 2 * span - travel);
    phase = fmod(t, PERIOD) / PERIOD;
    cy = low + (high - low) * 4 * phase * (1 - phase);
    ball_x = cx;
    ball_y = cy;

    at = LIST;
    grid(cx, cy);
    /* it rolls the way it is going, so it turns back at each wall */
    ball(cx, cy, (cx - WALL_L) / RADIUS * ROLL);
    rim(cx, cy);
    word(P_STOP);
    return at - LIST;
}

static unsigned long fetch(void *ctx, unsigned long addr)
{
    (void)ctx;
    return memory[addr % ROOM];
}

#ifdef INTEGER
/* The same, from boingi(). */
static unsigned long build_integer(double t)
{
    at = LIST + (unsigned long)boingi(memory + LIST, ROOM - LIST,
                                      (long)floor(t * 1000 + 0.5));
    return at - LIST;
}
#define BUILD build_integer
#else
#define BUILD build
#endif

static void start(struct dis340 *d, double t)
{
    unsigned long n;

    n = BUILD(t);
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

static double now_ticks(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e7 + (double)ts.tv_nsec / 100.0;
}

/* ---- A picture with no viewer --------------------------------------- */

static unsigned char picture[1024 * 1024];
static unsigned long ndots;

static void paint(void *ctx, int x, int y, int bright, unsigned long elapsed)
{
    (void)ctx;
    (void)elapsed;
    picture[(1023 - y) * 1024 + x] = (unsigned char)(95 + 20 * bright);
    ndots++;
}

static int to_file(const char *path, double t)
{
    struct dis340 d;
    struct d340_host host;
    unsigned long ticks = 0;
    FILE *f;

    host.ctx = NULL;
    host.fetch = fetch;
    host.plot = paint;
    d340_init(&d, &host);
    start(&d, t);
    while (!(d340_read(&d, D340_CSR) & D340_READY) && ticks < 10000000UL) {
        d340_run(&d, 100);
        ticks += 100;
    }
    report(&d);
    f = fopen(path, "wb");
    if (f == NULL) {
        perror(path);
        return 1;
    }
    fprintf(f, "P5\n1024 1024\n255\n");
    fwrite(picture, 1, sizeof picture, f);
    fclose(f);
    printf("%lu words; the list takes %.1f ms and lights %lu dots\n",
           at - LIST, (double)ticks / D340_TICKS_PER_MS, ndots);
    return 0;
}

/* ---- The tables boingi.c is built on -------------------------------- */

static void tables(void)
{
    static unsigned long rims[4][512];
    unsigned long len[4], longest = 0, k;
    int rows = RADIUS / PITCH, reach = RADIUS + GAP;
    int row, col, h, d, p, i, s, lo, n = 0, a = SPEED, b = 1000, r;
    double u, v, half, lat, lon, x, y;

    while (b != 0) {                    /* SPEED / 1000 in lowest terms */
        r = a % b;
        a = b;
        b = r;
    }
    printf("/* boingtab.h - made by \"boing340 -T\"; do not edit. */\n\n");
    printf("/* The tables are private unless the builder says otherwise. */\n"
           "#ifndef BOING_TABLE\n#define BOING_TABLE static\n#endif\n\n");
    printf("#define WALL_L %d\n#define WALL_R %d\n", WALL_L, WALL_R);
    printf("#define WALL_B %d\n#define WALL_T %d\n", WALL_B, WALL_T);
    printf("#define CELL %d\n#define COLS %d\n#define ROWS %d\n", CELL, COLS, ROWS);
    printf("#define RADIUS %d\n#define PITCH %d\n#define FILL %d\n",
           RADIUS, PITCH, FILL);
    printf("#define HALF %d\t\t/* rows of dots above the ball's middle */\n", rows);
    printf("#define REACH %d\t/* the grid is cut this far from its centre */\n", reach);
    printf("#define LEFT %d\t/* the centre's least x, */\n", LEFT);
    printf("#define SPAN %d\t/* how far it goes from there, */\n", SPAN);
    printf("#define LOW %d\t\t/* its least y, */\n", LOW);
    printf("#define RISE %d\t/* and how high it bounces */\n", HIGH - LOW);
    printf("#define SPEED_N %d\t/* it goes SPEED_N / SPEED_D units a millisecond */\n",
           SPEED / a);
    printf("#define SPEED_D %d\n", 1000 / a);
    printf("#define PERIOD_MS %ldL\n", (long)floor(PERIOD * 1000 + 0.5));
    printf("/* turn, in 2048ths of a square, for each 1 / SPEED_D of a unit\n"
           "   from the left wall, times 16384 */\n");
    printf("#define SPIN_K %ldL\n\n",
           (long)floor(ROLL / RADIUS / (1000 / a) * 2048 / TILE * 16384 + 0.5));

    printf("/* For each row of the ball's dots, bottom to top: the dots either\n"
           "   side of the middle one, or -1 for a row with none. */\n");
    printf("BOING_TABLE const short boing_half[%d] = {", 2 * rows + 1);
    for (row = -rows; row <= rows; row++) {
        v = (double)row * PITCH / RADIUS;
        half = sqrt(1 - v * v) * RADIUS / PITCH;
        h = -1;
        for (col = 0; col <= (int)half; col++) {
            u = (double)col * PITCH / RADIUS;
            if (u * u + v * v < 1)
                h = col;
        }
        printf("%s%d,", (row + rows) % 16 == 0 ? "\n    " : " ", h);
    }
    printf("\n};\n\n");

    printf("/* For each dot, row by row and left to right: its longitude in\n"
           "   2048ths of a square, from 8192 at the middle, and a square more\n"
           "   where its band of latitude is an odd one.  Add the turn, and\n"
           "   bit 11 says whether the dot is dark. */\n");
    printf("BOING_TABLE const unsigned short boing_fill[] = {");
    for (row = -rows; row <= rows; row++) {
        v = (double)row * PITCH / RADIUS;
        half = sqrt(1 - v * v) * RADIUS / PITCH;
        for (col = -(int)half; col <= (int)half; col++) {
            u = (double)col * PITCH / RADIUS;
            if (!(u * u + v * v < 1))
                continue;
            place(u, v, &lat, &lon);
            printf("%s%ld,", n++ % 12 == 0 ? "\n    " : " ",
                   (long)floor(lon * 2048 / TILE) + 8192
                   + 2048 * ((int)(lat / TILE) & 1));
        }
    }
    printf("\n};\n\n");

    printf("/* A stretch of n dots of a row, as increment words: the first,\n"
           "   which has the steps left over from threes if lit and fours if\n"
           "   dark, and minus the number of full words after it. */\n");
    for (p = 0; p < 2; p++) {
        int per = p ? 4 : 3;
        unsigned long full = p ? 0104210UL : 0304200UL;

        printf("#define %s_FULL 0%06lo\n", p ? "DARK" : "LIT", full);
        printf("BOING_TABLE const boing_word boing_%s_first[%d] = {\n    0,",
               p ? "dark" : "lit", 2 * rows + 2);
        for (i = 1; i <= 2 * rows + 1; i++) {
            unsigned long w = p ? 0 : LIGHT;

            for (d = 0; d <= (i - 1) % per; d++)
                w |= 010UL << (12 - 4 * d);
            printf("%s0%06lo,", i % 8 == 0 ? "\n    " : " ", w);
        }
        printf("\n};\n");
        printf("BOING_TABLE const short boing_%s_more[%d] = {\n    0,",
               p ? "dark" : "lit", 2 * rows + 2);
        for (i = 1; i <= 2 * rows + 1; i++)
            printf("%s%d,", i % 16 == 0 ? "\n    " : " ", -((i - 1) / per));
        printf("\n};\n\n");
    }

    printf("/* Half the stretch of a grid line that is cut, for each distance\n"
           "   of the line from the ball's centre: rounded down, and up. */\n");
    for (p = 0; p < 2; p++) {
        printf("BOING_TABLE const unsigned char boing_chord_%s[REACH] = {",
               p ? "up" : "down");
        for (d = 0; d < reach; d++) {
            s = reach * reach - d * d;
            lo = (int)sqrt((double)s);
            while (lo * lo > s)
                lo--;
            while ((lo + 1) * (lo + 1) <= s)
                lo++;
            printf("%s%d,", d % 16 == 0 ? "\n    " : " ",
                   p && lo * lo != s ? lo + 1 : lo);
        }
        printf("\n};\n\n");
    }

    /* the rim's steps depend only on whether its start is odd or even */
    for (p = 0; p < 4; p++) {
        x = 400 + (((400 + RADIUS + 1) & 1) ^ (p >> 1));
        y = 400 + (1 ^ (p & 1));
        at = LIST;
        rim(x, y);
        len[p] = at - LIST - 3;
        if (len[p] > 512) {
            fprintf(stderr, "the rim is too long\n");
            exit(1);
        }
        memcpy(rims[p], memory + LIST + 3, len[p] * sizeof memory[0]);
        if (len[p] > longest)
            longest = len[p];
    }
    printf("/* The ball's edge, as increment words from its rightmost point,\n"
           "   for a centre that puts that point on an even or odd dot: index\n"
           "   2 for x odd, plus 1 for y odd. */\n");
    printf("#define RIM %lu\n", longest);
    printf("BOING_TABLE const unsigned short boing_rim_n[4] = { %lu, %lu, %lu, %lu };\n",
           len[0], len[1], len[2], len[3]);
    printf("BOING_TABLE const boing_word boing_rim[4][RIM] = {");
    for (p = 0; p < 4; p++) {
        printf("\n  {");
        for (k = 0; k < len[p]; k++)
            printf("%s0%06lo,", k % 8 == 0 ? "\n    " : " ", rims[p][k]);
        printf("\n  },");
    }
    printf("\n};\n\n");

    printf("/* The floor: the line forward from the foot of each upright ... */\n");
    printf("#define FAN 4\n");
    printf("BOING_TABLE const boing_word boing_fan[COLS + 1][FAN] = {\n");
    for (i = 0; i <= COLS; i++) {
        x = WALL_L + i * CELL;
        at = LIST;
        line(x, WALL_B, floor_x(x, FLOOR_B), FLOOR_B, 3);
        if (at - LIST != 4) {
            fprintf(stderr, "a floor line is not four words\n");
            exit(1);
        }
        printf("    { 0%06lo, 0%06lo, 0%06lo, 0%06lo },\n", memory[LIST],
               memory[LIST + 1], memory[LIST + 2], memory[LIST + 3]);
    }
    printf("};\n\n");

    at = LIST;
    for (i = 1; i <= 3; i++) {
        y = WALL_B - (WALL_B - FLOOR_B) * i * i / 9.0;
        line(floor_x(WALL_L, y), y, floor_x(WALL_R, y), y, 3);
    }
    printf("/* ... and the lines across it. */\n");
    printf("#define ACROSS %lu\n", at - LIST);
    printf("BOING_TABLE const boing_word boing_across[ACROSS] = {");
    for (k = LIST; k < at; k++)
        printf("%s0%06lo,", (k - LIST) % 8 == 0 ? "\n    " : " ", memory[k]);
    printf("\n};\n");
}

#ifdef INTEGER
/* ---- The two lists, dot for dot ------------------------------------- */

struct sheet {
    unsigned char map[1024 * 1024];     /* brightness + 1 where a dot fell */
    unsigned long where[1L << 16];
    unsigned long n;                    /* places lit */
};

static void mark_dot(void *ctx, int x, int y, int bright, unsigned long elapsed)
{
    struct sheet *s = ctx;
    unsigned long i = (unsigned long)y * 1024 + (unsigned long)x;

    (void)elapsed;
    if (s->map[i] == 0 && s->n < sizeof s->where / sizeof s->where[0])
        s->where[s->n++] = i;
    s->map[i] = (unsigned char)(bright + 1);
}

/* Draw the list now in memory onto a sheet; returns the ticks it took. */
static unsigned long draw(struct sheet *s)
{
    struct dis340 d;
    struct d340_host host;
    unsigned long ticks = 0;

    host.ctx = s;
    host.fetch = fetch;
    host.plot = mark_dot;
    d340_init(&d, &host);
    d340_write(&d, D340_ADDR, LIST);
    d340_write(&d, D340_CNT, at - LIST);
    d340_write(&d, D340_GO, D340_START);
    while (!(d340_read(&d, D340_CSR) & D340_READY) && ticks < 10000000UL) {
        d340_run(&d, 100);
        ticks += 100;
    }
    report(&d);
    return ticks;
}

/* Is a place within two units of this one lit on the sheet? */
static int near(const struct sheet *s, unsigned long i)
{
    long x = (long)(i % 1024), y = (long)(i / 1024), dx, dy;

    for (dy = -2; dy <= 2; dy++)
        for (dx = -2; dx <= 2; dx++)
            if (x + dx >= 0 && x + dx < 1024 && y + dy >= 0 && y + dy < 1024
                && s->map[(y + dy) * 1024 + x + dx] != 0)
                return 1;
    return 0;
}

/* Is the ball's centre halfway between two units, where rounding is luck? */
static int halfway(double v)
{
    return fabs(v - floor(v) - 0.5) < 1e-6;
}

/* 0 inside the ball, 1 on its edge, 2 beyond it */
static int part(unsigned long i)
{
    double dx = (double)(i % 1024) - ball_x, dy = (double)(i / 1024) - ball_y;
    double r = sqrt(dx * dx + dy * dy);

    return r < RADIUS - 3 ? 0 : r <= RADIUS + 3 ? 1 : 2;
}

static int compare(long step)
{
    static struct sheet one, two;
    static unsigned long list[ROOM];
    long ms, cycle, frames = 0, same = 0, same_words = 0, halves = 0, worst_at = 0;
    unsigned long k, n1, differ, worst = 0, by[3], far[3], dots = 0, t1 = 0, t2 = 0;
    unsigned long words1 = 0, words2 = 0;
    double sum = 0;
    int a = SPEED, b = 1000, r;

    while (b != 0) {
        r = a % b;
        a = b;
        b = r;
    }
    /* the sideways motion repeats, in milliseconds, every ... */
    cycle = 2L * SPAN * (1000 / a);
    /* ... and both motions together when that and PERIOD both divide */
    a = (int)cycle;
    b = (int)floor(PERIOD * 1000 + 0.5);
    while (b != 0) {
        r = a % b;
        a = b;
        b = r;
    }
    cycle = cycle / a * (long)floor(PERIOD * 1000 + 0.5);

    by[0] = by[1] = by[2] = 0;
    far[0] = far[1] = far[2] = 0;
    for (ms = 0; ms < cycle; ms += step) {
        n1 = build((double)ms / 1000);
        if (halfway(ball_x) || halfway(ball_y)) {
            halves++;
            continue;
        }
        memcpy(list, memory + LIST, n1 * sizeof list[0]);
        t1 += draw(&one);
        words1 += n1;
        build_integer((double)ms / 1000);
        t2 += draw(&two);
        words2 += at - LIST;
        if (at - LIST == n1 && memcmp(list, memory + LIST, n1 * sizeof list[0]) == 0)
            same_words++;

        differ = 0;
        for (k = 0; k < one.n; k++)
            if (two.map[one.where[k]] != one.map[one.where[k]]) {
                differ++;
                by[part(one.where[k])]++;
                if (!near(&two, one.where[k]))
                    far[part(one.where[k])]++;
            }
        for (k = 0; k < two.n; k++)
            if (one.map[two.where[k]] == 0) {
                differ++;
                by[part(two.where[k])]++;
                if (!near(&one, two.where[k]))
                    far[part(two.where[k])]++;
            }
        dots += one.n;
        for (k = 0; k < one.n; k++)
            one.map[one.where[k]] = 0;
        for (k = 0; k < two.n; k++)
            two.map[two.where[k]] = 0;
        one.n = two.n = 0;

        frames++;
        if (differ == 0)
            same++;
        if (differ > worst) {
            worst = differ;
            worst_at = ms;
        }
        sum += (double)differ;
    }
    printf("%ld moments, %ld ms apart, over a cycle of %ld ms\n", frames, step, cycle);
    printf("(and %ld passed over, the centre being halfway between two units)\n",
           halves);
    printf("the same picture at %ld of them, the same words at %ld\n",
           same, same_words);
    printf("places lit: %.0f a picture\n", (double)dots / (double)frames);
    printf("places lit in one and not the other: %.2f a picture, %lu at worst (at %ld ms)\n",
           sum / (double)frames, worst, worst_at);
    printf("  inside the ball %.2f, on its edge %.2f, in the grid %.2f\n",
           (double)by[0] / (double)frames, (double)by[1] / (double)frames,
           (double)by[2] / (double)frames);
    printf("of those, with nothing lit within two units in the other:\n");
    printf("  inside the ball %.2f, on its edge %.2f, in the grid %.2f\n",
           (double)far[0] / (double)frames, (double)far[1] / (double)frames,
           (double)far[2] / (double)frames);
    printf("words: %.0f and %.0f; time: %.2f and %.2f ms\n",
           (double)words1 / (double)frames, (double)words2 / (double)frames,
           (double)t1 / (double)frames / D340_TICKS_PER_MS,
           (double)t2 / (double)frames / D340_TICKS_PER_MS);
    return 0;
}
#endif

int main(int argc, char **argv)
{
    struct dis340 d;
    struct d340_host host;
    struct p7link link;
    struct timespec nap;
    const char *dial = NULL, *out = NULL;
    int port = 3400, i;
    double then, now, began, second_at, t = 0.7;
    unsigned long lists = 0, dots_then = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-d") == 0 && i + 1 < argc)
            dial = argv[++i];
        else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc)
            port = atoi(argv[++i]);
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
            out = argv[++i];
        else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc)
            t = atof(argv[++i]);
        else if (strcmp(argv[i], "-T") == 0) {
            tables();
            return 0;
        }
#ifdef INTEGER
        else if (strcmp(argv[i], "-c") == 0)
            return compare(i + 1 < argc && atol(argv[i + 1]) > 0
                           ? atol(argv[i + 1]) : 7);
#endif
        else {
            fprintf(stderr, "usage: %s [-p port] [-d host | -o file.pgm [-t seconds] | -T]\n",
                    argv[0]);
            return 2;
        }
    }
    if (out != NULL)
        return to_file(out, t);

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
    then = began = second_at = now_ticks();
    start(&d, 0);
    for (;;) {
        nanosleep(&nap, NULL);
        now = now_ticks();
        if (now - then > 1e6)           /* stopped for a while: do not race */
            then = now - 1e6;
        if (!p7_run(&link, (unsigned long)(now - then)))
            break;
        then = now;

        /* a new list as soon as the last is done, for the moment it is */
        if (d340_read(&d, D340_CSR) & D340_READY) {
            report(&d);
            lists++;
            start(&d, (now - began) / 1e7);
        }
        if (now - second_at >= 1e7) {
            fprintf(stderr, "%lu lists and %lu dots a second\n",
                    lists, link.dots - dots_then);
            lists = 0;
            dots_then = link.dots;
            second_at = now;
        }
    }
    fprintf(stderr, "viewer gone\n");
    p7_close(&link);
    return 0;
}
