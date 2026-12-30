/*
 * boingi.h - the bouncing ball of boing340.c as a Type 340 display list,
 * built with integers alone.
 */

#ifndef BOINGI_H
#define BOINGI_H

/*
 * A word of the list: 18 bits or more.  The J18 builds this with
 * -DBOING_WORD="unsigned int", so that the list is one word a word.
 */
#ifndef BOING_WORD
#define BOING_WORD unsigned long
#endif
typedef BOING_WORD boing_word;

/*
 * Write the list for the moment ms, in milliseconds, at list, which has
 * room for that many words.  Returns its length; the last word stops
 * the display.  About 1,450 words.
 */
int boingi(boing_word *list, int room, long ms);

#endif
