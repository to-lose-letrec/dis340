/*
 * compare340.c - run random display lists through aap's Type 340 and
 * this one, and compare every dot.  Not C89: it includes his source,
 * unmodified, as original.c.  See the Makefile.
 */

#include <unistd.h>

static long capture(int fd, const void *buf, unsigned long n);
#define write capture
#include "original.c"
#undef write
#include "../dis340.h"

#define WORDS 80
#define MAXDOTS 200000
#define CAP 2000000L          /* ticks: longer than any list that ends */

struct dot { int x, y, i; };
static struct dot a[MAXDOTS], b[MAXDOTS];
static int na, nb;
static u32 list[WORDS];

static long capture(int fd, const void *buf, unsigned long n)
{
    static int age;
    const u32 *c = buf;
    unsigned long k;

    (void)fd;
    for (k = 0; k < n / 4; k++) {
        if (age) { age = 0; continue; }
        if (c[k] == (511u << 23)) { age = 1; continue; }
        a[na].x = c[k] & 1023;
        a[na].y = c[k] >> 10 & 1023;
        a[na++].i = c[k] >> 20 & 7;
    }
    return (long)n;
}

static unsigned long fetch(void *ctx, unsigned long addr)
{
    (void)ctx;
    return list[addr];
}

static void plot(void *ctx, int x, int y, int bright, unsigned long t)
{
    (void)ctx; (void)t;
    b[nb].x = x; b[nb].y = y; b[nb++].i = bright;
}

static u32 rnd(void)
{
    static u32 s = 2463534242u;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s >> 3;
}

/* Mostly sensible words, so that lists live long enough to matter */
static void make_list(int wild)
{
    static const int modes[] = { 0, 1, 1, 3, 4, 4, 5, 6 };
    int i, m = 0, k;
    u32 w;

    for (i = 0; i < WORDS; i++) {
        w = rnd() & 0777777;
        if (!wild) {
            if (m <= 1) {
                k = modes[rnd() % 8];
                w = (w & 0617777) | (u32)k << 13;
                if (m == 0 && rnd() % 16) w &= ~02000u;
                m = k;
            } else if (m == 3) {
                if (rnd() % 4 == 0) { w = (w & 0777700) | 037; m = 0; }
            } else {
                if (rnd() % 3) w &= 0607617;    /* short strokes */
                if (w & 0400000) m = 0;
            }
        }
        list[i] = w;
    }
}

int main(void)
{
    static PDP6 pdp;
    static struct dis340 d;
    struct d340_host host = { NULL, fetch, plot };
    long run, runs = 10000, nendless = 0, zero_vcm = 0, total = 0, pens = 0, edges = 0, stops = 0;
    long continued = 0, errors = 0, ta, tb, slack, worst = 0;
    int fed, i, endless, stuck_ok, seen[8] = { 0 };

    for (run = 0; run < runs; run++) {
        int px = rnd() & 1023, py = rnd() & 1023, pen = run % 3 == 0;
        make_list(run % 5 == 0);
        if (pen) {
            /* a dry run, to aim the pen at a dot that will be drawn */
            for (i = 0; i < WORDS; i += 7) list[i] |= 014000;
            nb = 0;
            d340_init(&d, &host);
            d340_write(&d, D340_CNT, WORDS);
            d340_write(&d, D340_GO, D340_START);
            d340_run(&d, CAP);
            if (nb) { i = rnd() % nb; px = b[i].x; py = b[i].y; }
        }
        na = nb = 0;

        /* his */
        memset(&dis, 0, sizeof dis);
        dis.fd.fd = 99;
        dis.pen = pen; dis.penx = px; dis.peny = py;
        simtime = 0;
        initiate(&dis);
        fed = 0;
        for (;;) {
            if (simtime / 100 > CAP) break;
            simtime += 100;
            cycle_dis(&pdp, &dis_dev, 1);
            if (dis.state != ST_IDLE || dis.ibc) continue;
            if (!dis.rfd || fed == WORDS) break;
            seen[dis.mode]++;
            dis.ib = (Word)list[fed++] << 18;
            dis.ibc = 1;
        }
        ta = (long)(simtime / 100);
        flushdis(&dis);
        endless = ta > CAP;
        if (endless) {
            nendless++;
            zero_vcm += dis.mode == VCM && (dis.br & 0077577) == 0;
        }

        /* mine */
        d340_init(&d, &host);
        d340_pen(&d, px, py, pen);
        d340_write(&d, D340_CNT, WORDS);
        d340_write(&d, D340_GO, D340_START);
        for (tb = 0; !(d340_read(&d, D340_CSR) & D340_READY) && tb <= CAP; tb++)
            d340_run(&d, 1);

        if (endless) {
            if (d340_read(&d, D340_CSR) & D340_READY) goto bad;
            if (na != nb || memcmp(a, b, na * sizeof a[0])) goto bad;
            d340_write(&d, D340_GO, D340_HALT);
            if (!(d340_read(&d, D340_CSR) & D340_READY)) goto bad;
            total += na;
            continue;
        }

        /* the one intended difference: his stalls at a continued edge */
        stuck_ok = (dis.hef || dis.vef)
            && (d.next != (unsigned long)fed || d.error == D340_ECOUNT);
        if (stuck_ok) continued++;
        pens += dis.lp_flag != 0;

        if (nb < na || (!stuck_ok && nb != na)) goto bad;
        for (i = 0; i < na; i++)
            if (a[i].x != b[i].x || a[i].y != b[i].y || a[i].i != b[i].i)
                goto bad;
        total += na;
        if (stuck_ok) continue;
        if (d.x != dis.x || d.y != dis.y || d.bright != dis.i || d.scale != dis.sz
            || d.stop != dis.stop || d.pen_flag != dis.lp_flag) goto bad;
        if (d.error != D340_EMODE
            && (d.xedge != dis.hef || d.yedge != dis.vef)) goto bad;
        slack = ta > tb ? ta - tb : tb - ta;
        if (slack > worst) worst = slack;
        if (slack > 3L * fed + 60) { printf("time %ld %ld\n", ta, tb); goto bad; }
        edges += d.xedge || d.yedge;
        stops += d.stop;
        errors += d.error == D340_EMODE;
    }
    printf("%ld lists, %ld dots, all the same\n", runs, total);
    printf("ended by: stop %ld, edge %ld, unsupported mode %ld; pen hits %ld\n",
           stops, edges, errors, pens);
    printf("lists where only his stalled at a continued edge: %ld\n", continued);
    printf("lists that never end: %ld, of which zero-length continued vectors: %ld\n",
           nendless, zero_vcm);
    printf("words by mode:");
    for (i = 0; i < 8; i++) printf(" %d", seen[i]);
    printf("\nworst total time difference: %ld ticks of 100 ns\n", worst);
    return 0;
bad:
    printf("list %ld differs: his %d dots, mine %d; fed %d, next %lu; pos %d,%d / %d,%d\n",
           run, na, nb, fed, d.next, dis.x, dis.y, d.x, d.y);
    printf("flags his stop%d h%d v%d lp%d mode%d  mine stop%d x%d y%d p%d mode%d err%d\n",
           dis.stop, dis.hef, dis.vef, dis.lp_flag, dis.mode,
           d.stop, d.xedge, d.yedge, d.pen_flag, d.mode, d.error);
    return 1;
}
