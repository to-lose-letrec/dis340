/*
 * boing18sum.c - a check for the J18: build the list at some hundreds
 * of moments and return a sum over every word, which the emulator shows
 * in R0 and R1 when the machine halts.  "make boing18-check" runs it
 * with boingi.c whole and with boingi18.s in its place, and the two
 * sums must agree.
 */

#include "boingi.h"
static boing_word list[2000];
long main(void)
{
    long ms; unsigned long sum = 0; int n, i;
    for (ms = 0; ms < 20000; ms += 61) {
        n = boingi(list, 2000, ms);
        for (i = 0; i < n; i++)
            sum = sum * 31 + list[i];
        sum = sum * 31 + (unsigned)n;
    }
    return (long)sum;
}
