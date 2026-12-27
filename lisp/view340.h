/*
 * view340.h - a dis340 with a viewer on it, for callers that are not C.
 *
 * It is the display and its p7link behind one pointer.  It listens on
 * 127.0.0.1 for aap's p7sim, "p7sim -p port localhost", which may come
 * and go.  The display fetches its lists from an array of words the
 * caller lends it for the length of each run, so no call comes back
 * out of C.  It needs malloc; dis340.c itself does not.
 */

#ifndef VIEW340_H
#define VIEW340_H

struct view340;

/* NULL if there is no memory or the port cannot be listened on */
struct view340 *view340_new(int port);
void view340_free(struct view340 *v);
void view340_reset(struct view340 *v);

unsigned long view340_read(const struct view340 *v, int reg);
void view340_write(struct view340 *v, int reg, unsigned long value);

/*
 * Run for a time, in ticks of 100 ns.  memory is words unsigned ints
 * long, one J18 word in each; an address past the end reads zero.
 * Returns 1 while a viewer is attached.
 */
int view340_run(struct view340 *v, unsigned long ticks,
                const unsigned int *memory, unsigned long words);

/* Dots sent to viewers since the display was made */
unsigned long view340_dots(const struct view340 *v);

#endif
