/*
 * boing18.c - the bouncing ball on the J18 itself: boingi() builds each
 * list and the Type 340 at block 10 draws it.  Compiled by pcc for the
 * J18 with -DBOING_WORD="unsigned int"; see "make boing18.img".
 *
 * There are two lists.  While the display draws one, the next is built
 * in the other, so the display waits only if building is the slower.
 * Time is the clock's sixty ticks a second, polled; a tick is lost if
 * building a list takes longer than one.
 */

#include "boingi.h"

/*
 * A device register.  An integer made into a pointer is a byte index
 * here, twice the word address.
 */
#define REG(a)   (*(volatile unsigned *)((a) * 2))
#define CKCSR    REG(010120)    /* clock: READY at bit 17 on a tick */
#define CKTAKE   REG(010121)    /* written with anything, takes the tick */
#define DPCSR    REG(010240)    /* display: READY at bit 17 while idle */
#define DPGO     REG(010241)    /* 1 starts a list */
#define DPADDR   REG(010242)    /* the list's address */
#define DPCNT    REG(010243)    /* the most words it may fetch */
#define READY    0400000

#define ROOM     2000

static boing_word lists[2][ROOM];

int main(void)
{
    long ticks = 0;
    int which = 0, n;

    CKTAKE = 0;
    for (;;) {
        n = boingi(lists[which], ROOM, ticks * 50 / 3);
        do {
            if (CKCSR & READY) {
                CKTAKE = 0;
                ticks++;
            }
        } while (!(DPCSR & READY));
        DPADDR = (unsigned)lists[which] / 2;
        DPCNT = (unsigned)n;
        DPGO = 1;
        which ^= 1;
    }
}
