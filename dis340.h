/*
 * dis340.h - DEC Type 340 display, as a J18 device.
 *
 * Derived from aap's PDP-6 emulator; see dis340.c for the notice.
 *
 * The block, sixteen words, of which the first seven are used:
 *
 *   0  DPCSR   READY 17, ERROR 16, STOP 15, XEDGE 14, YEDGE 13, PEN 12,
 *              IE 6, level 2-0.  Only IE and the level can be written.
 *   1  DPGO    write 1 to start a list, 2 to resume one, 3 to halt; reads 0.
 *              1 and 2 are ignored while READY is clear.
 *   2  DPADDR  address of the list
 *   3  DPCNT   most words to fetch before giving up with ERROR
 *   4  DPX     beam position, read-only
 *   5  DPY
 *   6  DPERR   why ERROR is set, read-only
 *
 * A list is 18-bit words in the 340's own format.  A parameter word with
 * the stop bit, 2000, ends it and READY returns.  READY also returns
 * at an edge of the screen or a light pen hit, with the flag to say so.
 *
 * A continued vector of length zero never reaches an edge, and so never
 * ends, on this display as on aap's.  DPCNT does not catch it, since no
 * further words are fetched.  Halt does.
 */

#ifndef DIS340_H
#define DIS340_H

#define D340_READY  0400000UL
#define D340_ERROR  0200000UL
#define D340_STOP   0100000UL
#define D340_XEDGE  0040000UL
#define D340_YEDGE  0020000UL
#define D340_PEN    0010000UL
#define D340_IE     0000100UL

enum { D340_CSR, D340_GO, D340_ADDR, D340_CNT, D340_X, D340_Y, D340_ERR };

enum { D340_START = 1, D340_RESUME = 2, D340_HALT = 3 };

enum {
    D340_OK,
    D340_ECOUNT,                /* DPCNT words fetched and no stop */
    D340_EMODE                  /* slave or subroutine mode */
};

/* Time is counted in ticks of 100 ns. */
#define D340_TICKS_PER_MS 10000

/* What the display needs from its surroundings. */
struct d340_host {
    void *ctx;

    /* Read one word of J18 memory. */
    unsigned long (*fetch)(void *ctx, unsigned long addr);

    /*
     * Light a dot.  x and y run 0-1023 from the lower left, bright 0-7.
     * elapsed is the time in ticks since the previous dot.
     */
    void (*plot)(void *ctx, int x, int y, int bright, unsigned long elapsed);
};

struct dis340 {
    struct d340_host host;

    /* J18 registers */
    unsigned long csr;          /* IE and level only */
    unsigned long addr;
    unsigned long count;
    int error;

    /* the transfer under way, latched by DPGO */
    int busy;
    unsigned long next;
    unsigned long left;

    /* time */
    long credit;                /* ticks owed to the display */
    unsigned long elapsed;      /* ticks since the last dot */
    int state;

    /* 340 registers */
    unsigned long br;           /* buffer register, 18 bits */
    int mode;                   /* 3 bits */
    int bright;                 /* 3 bits */
    int scale;                  /* 2 bits */
    int brm;                    /* rate multiplier, 7 bits */
    int brm_add;
    int brm_flip;
    int shift;                  /* 4 bits */
    int x, y;                   /* 10 bits each */
    unsigned long points;       /* BR as increment mode shifts it */
    unsigned long codes;        /* BR as character mode shifts it */

    /* 340 flip-flops */
    int want_word;
    int stop;
    int halt;
    int moved;
    int xedge, yedge;
    int pen_enable, pen_find, pen_flag;

    /* light pen, from the host */
    int pen_down, pen_x, pen_y;

    /* 342 character generator */
    int char_case;              /* 0, or 64 after shift out */
    const unsigned short *stroke;
    int cur_stroke;
};

void d340_init(struct dis340 *d, const struct d340_host *host);
void d340_reset(struct dis340 *d);
unsigned long d340_read(const struct dis340 *d, int reg);
void d340_write(struct dis340 *d, int reg, unsigned long value);
void d340_run(struct dis340 *d, unsigned long ticks);
void d340_pen(struct dis340 *d, int x, int y, int down);
int d340_request(const struct dis340 *d);       /* level wanted, or 0 */

#endif
