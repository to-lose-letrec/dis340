/*
 * test340.c - tests for the J18's Type 340 that need nothing else.
 * The dot-for-dot comparison with aap's original is in compare340.c.
 */

#include <stdio.h>

#include "dis340.h"

static unsigned long memory[4096];
static int dots, last_x, last_y;
static int failures;

static unsigned long fetch(void *ctx, unsigned long addr)
{
    (void)ctx;
    return memory[addr & 4095];
}

static void plot(void *ctx, int x, int y, int bright, unsigned long elapsed)
{
    (void)ctx;
    (void)bright;
    (void)elapsed;
    dots++;
    last_x = x;
    last_y = y;
}

static void check(int ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}

static unsigned long finish_list(struct dis340 *d)
{
    long n;

    for (n = 0; n < 100000L; n++) {
        if (d340_read(d, D340_CSR) & D340_READY)
            break;
        d340_run(d, 100);
    }
    return d340_read(d, D340_CSR);
}

static unsigned long run_list(struct dis340 *d, unsigned long count)
{
    dots = 0;
    d340_write(d, D340_ADDR, 0100);
    d340_write(d, D340_CNT, count);
    d340_write(d, D340_GO, D340_START);
    return finish_list(d);
}

int main(void)
{
    struct dis340 d;
    struct d340_host host;
    unsigned long csr;

    host.ctx = NULL;
    host.fetch = fetch;
    host.plot = plot;
    d340_init(&d, &host);
    check(d340_read(&d, D340_CSR) == 0400004, "reset: READY, level 4");

    /* One point at 100,200, then stop */
    memory[0100] = 0020017;             /* point mode next, bright 7 */
    memory[0101] = 0220000 + 200;       /* y */
    memory[0102] = 0002000 + 100;       /* x, light it, parameter next */
    memory[0103] = 0002000;             /* stop */
    d340_write(&d, D340_CSR, 0105);
    csr = run_list(&d, 100);
    check(csr == (D340_READY | D340_STOP | 0105), "a list stops with READY and STOP");
    check(dots == 1 && last_x == 100 && last_y == 200, "one dot at 100,200");
    check(d340_read(&d, D340_X) == 100 && d340_read(&d, D340_Y) == 200, "the beam registers agree");
    check(d340_request(&d) == 5, "it requests its level when enabled");
    d340_write(&d, D340_CSR, 5);
    check(d340_request(&d) == 0, "and not when disabled");

    /* A resume after a stop goes on with the next word */
    memory[0104] = 0002000;
    d340_write(&d, D340_GO, D340_RESUME);
    check(d340_request(&d) == 0 && !(d340_read(&d, D340_CSR) & D340_READY), "resume drops READY");
    d340_write(&d, D340_GO, D340_START);        /* ignored: busy */
    csr = finish_list(&d);
    check((csr & D340_STOP) && d.next == 0105, "resume takes the next word, GO while busy is ignored");

    /* No stop: the count catches it */
    memory[0103] = 0;
    csr = run_list(&d, 4);
    check((csr & D340_ERROR) && d340_read(&d, D340_ERR) == D340_ECOUNT, "a runaway list ends with ERROR");

    /* Unimplemented modes report, and do not hang */
    memory[0100] = 0040000;
    csr = run_list(&d, 100);
    check((csr & D340_ERROR) && d340_read(&d, D340_ERR) == D340_EMODE, "slave mode ends with ERROR");
    memory[0100] = 0160000;
    csr = run_list(&d, 100);
    check((csr & D340_ERROR) && d340_read(&d, D340_ERR) == D340_EMODE, "subroutine mode ends with ERROR");

    /* A plain vector off the right edge stops; a continued one goes on */
    memory[0100] = 0020000;
    memory[0101] = 0220000 + 512;
    memory[0102] = 0100000 + 1000;
    memory[0103] = 0200000 + 40;
    memory[0104] = 0002000;
    csr = run_list(&d, 100);
    check((csr & D340_XEDGE) && !(csr & D340_STOP), "a vector over the edge stops with XEDGE");
    memory[0102] = 0120000 + 1000;
    csr = run_list(&d, 100);
    check((csr & D340_STOP) && !(csr & D340_XEDGE), "a continued vector ends at the edge and goes on");

    /* A continued vector of length zero never ends by itself */
    memory[0103] = 0200000;
    csr = run_list(&d, 100);
    check(!(csr & D340_READY), "a zero-length continued vector never ends");
    d340_write(&d, D340_GO, D340_HALT);
    check((d340_read(&d, D340_CSR) & D340_READY) != 0, "and halt stops it");

    /* The light pen */
    memory[0100] = 0034000;             /* point mode, pen on */
    memory[0102] = 0100000 + 100;       /* x, vector mode next */
    memory[0103] = 0600000 + 100;       /* escape, light, 100 right */
    d340_pen(&d, 150, 512, 1);
    csr = run_list(&d, 100);
    check((csr & D340_PEN) && last_x > 145 && last_x < 155, "a pen hit stops the vector near the pen");
    d340_write(&d, D340_GO, D340_RESUME);
    csr = finish_list(&d);
    check((csr & D340_STOP) && last_x >= 198, "and resume finishes it");

    if (failures)
        printf("\n%d FAILED\n", failures);
    else
        printf("\nALL PASSED\n");
    return failures != 0;
}
