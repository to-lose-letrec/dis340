CFLAGS = -std=c89 -pedantic -Wall -Wextra -Wconversion -Wshadow -O2

# Path to a copy of https://github.com/aap/blincolnlights, for "compare"
AAP = ../blincolnlights

test: test340
	./test340

test340: test340.c dis340.c dis340.h chars340.h
	$(CC) $(CFLAGS) -o test340 test340.c dis340.c

compare: dis340.c dis340.h chars340.h
	cp $(AAP)/pdp6/dis340.c compare/original.c
	cp $(AAP)/pdp6/chargen.inc compare/chargen.inc
	$(CC) -O2 -w -Icompare -o compare/compare340 compare/compare340.c dis340.c
	./compare/compare340

# A first picture.  Run ./demo340, then "p7sim localhost"; p7sim is at
# https://github.com/aap/p7sim.  "make picture" needs no viewer.
demo: demo340

demo340: demo340.c p7link.c p7link.h dis340.c dis340.h chars340.h
	$(CC) $(CFLAGS) -o demo340 demo340.c p7link.c dis340.c -lm

# A film: conv340.py makes a file of lists from a video, play340 plays it.
# "./play340 -t file" times the lists with no viewer.
play340: play340.c p7link.c p7link.h dis340.c dis340.h chars340.h
	$(CC) $(CFLAGS) -o play340 play340.c p7link.c dis340.c

picture: demo340
	./demo340 -o picture.pgm

clean:
	rm -f test340 demo340 play340 picture.pgm compare/compare340 compare/original.c compare/chargen.inc lisp/libdis340.so

.PHONY: test compare clean demo picture

# The shared library that lisp/dis340.lisp loads
lisp: lisp/libdis340.so

# shim340 is the display alone, for lisp/dis340.lisp; view340 is the
# display with p7link on it, for the J18 emulator's --display.
lisp/libdis340.so: dis340.c dis340.h chars340.h p7link.c p7link.h lisp/shim340.c lisp/shim340.h lisp/view340.c lisp/view340.h
	$(CC) $(CFLAGS) -fPIC -shared -o $@ dis340.c p7link.c lisp/shim340.c lisp/view340.c

test-lisp: lisp/libdis340.so
	cd lisp && sbcl --noinform --non-interactive --load test340.lisp

.PHONY: lisp test-lisp
