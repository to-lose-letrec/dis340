/*
 * shim340.h - dis340 for callers that are not C, such as Lisp by CFFI.
 *
 * It hides the size of struct dis340 and collects dots in an array, so
 * the caller crosses into C once a frame and not once a dot.  It needs
 * malloc; dis340.c itself does not.
 */

#ifndef SHIM340_H
#define SHIM340_H

struct shim340;

typedef unsigned long (*shim340_fetch)(void *ctx, unsigned long addr);

struct shim340 *shim340_new(shim340_fetch fetch, void *ctx);
void shim340_free(struct shim340 *s);
void shim340_reset(struct shim340 *s);

unsigned long shim340_read(const struct shim340 *s, int reg);
void shim340_write(struct shim340 *s, int reg, unsigned long value);
void shim340_pen(struct shim340 *s, int x, int y, int down);
int shim340_request(const struct shim340 *s);

/*
 * Run for a time, in ticks of 100 ns, and return how many dots were lit.
 * Each is four unsigned ints: x, y, brightness, and ticks since the dot
 * before.  They stay valid until the next run, reset or free.
 */
unsigned long shim340_run(struct shim340 *s, unsigned long ticks);
const unsigned int *shim340_dots(const struct shim340 *s);

/* Dots dropped because there was no memory for them; normally 0 */
unsigned long shim340_lost(const struct shim340 *s);

#endif
