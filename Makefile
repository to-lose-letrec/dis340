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

# A checkered ball bouncing in front of a grid, after the Amiga's.  Run
# ./boing340, then "p7sim -a 0.5 -b 0.01 localhost"; those options are in
# the fork at https://github.com/to-lose-letrec/p7sim.  "./boing340 -o
# file.pgm" needs no viewer.
boing340: boing340.c p7link.c p7link.h dis340.c dis340.h chars340.h
	$(CC) $(CFLAGS) -o boing340 boing340.c p7link.c dis340.c -lm

# The same ball with no floating point in the making of its list:
# boingi.c, on tables that boing340 writes.  "make boing-compare" draws
# both lists through a cycle of the motion and counts the dots that differ.
boingtab.h: boing340
	./boing340 -T > boingtab.h

boingi340: boing340.c boingi.c boingi.h boingtab.h p7link.c p7link.h dis340.c dis340.h chars340.h
	$(CC) $(CFLAGS) -DINTEGER -o boingi340 boing340.c boingi.c p7link.c dis340.c -lm

boing-compare: boingi340
	./boingi340 -c

# The ball on the J18 itself: boing18.c and boingi.c through pcc's J18
# back end and the J18's assembler, with boingi18.s, written by hand, in
# place of the four functions of boingi.c where the time goes.  Run it
# with "$(J18)/bin/j18 --display boing18.img", which finds boing18.sym
# beside the image for the entry point, and then p7sim as above.
#
# "make boing18-check" builds a list at some hundreds of moments on the
# J18, with boingi.c whole and with boingi18.s, and compares the sums.
PCC = ../pcc
J18 = ../j18
PCCBIN = $(PCC)/build-j18/cc
PCCOPT = -xtemps -xdeljumps -xinline -xdce -xssa
PCC18 = sh -c '$(PCCBIN)/cpp/j18-unknown-none-cpp "-DBOING_WORD=unsigned int" $$2 -I. $$0 > $$1.i && \
	$(PCCBIN)/ccom/j18-unknown-none-ccom -xuchar $(PCCOPT) < $$1.i > $$1 && rm -f $$1.i'
AS18 = $(J18)/bin/j18as -q

boingi18c.s: boingi.c boingi.h boingtab.h
	$(PCC18) boingi.c $@ -DBOING_BY_HAND

boingiall.s: boingi.c boingi.h boingtab.h
	$(PCC18) boingi.c $@

boing18.s: boing18.c boingi.h
	$(PCC18) boing18.c $@

boing18sum.s: boing18sum.c boingi.h
	$(PCC18) boing18sum.c $@

boing18.img: boing18.s boingi18c.s boingi18.s
	$(AS18) -o $@ -s boing18.sym $(PCC)/arch/j18/crt0.s boingi18c.s boingi18.s boing18.s

boing18-check: boing18sum.s boingiall.s boingi18c.s boingi18.s
	$(AS18) -o sumall.img -s sumall.sym $(PCC)/arch/j18/crt0.s boingiall.s boing18sum.s
	$(AS18) -o sumhand.img -s sumhand.sym $(PCC)/arch/j18/crt0.s boingi18c.s boingi18.s boing18sum.s
	$(J18)/bin/j18 sumall.img | grep -e halted -e '^R0' > sumall.out; cat sumall.out
	$(J18)/bin/j18 sumhand.img | grep -e halted -e '^R0' > sumhand.out; cat sumhand.out
	grep -q 'halted 0 ' sumall.out && grep '^R0' sumall.out | cut -c1-22 > sumall.r && \
	grep '^R0' sumhand.out | cut -c1-22 | cmp -s - sumall.r && echo "the same lists" || { echo "the lists differ"; exit 1; }

# A film: conv340.py makes a file of lists from a video, play340 plays it.
# "./play340 -t file" times the lists with no viewer.
play340: play340.c p7link.c p7link.h dis340.c dis340.h chars340.h
	$(CC) $(CFLAGS) -o play340 play340.c p7link.c dis340.c

picture: demo340
	./demo340 -o picture.pgm

clean:
	rm -f test340 demo340 boing340 boingi340 boingtab.h boing18.img boing18.sym boing18.s boing18sum.s boingi18c.s boingiall.s sumall.* sumhand.* play340 picture.pgm compare/compare340 compare/original.c compare/chargen.inc lisp/libdis340.so

.PHONY: test compare clean demo picture boing-compare boing18-check

# The shared library that lisp/dis340.lisp loads
lisp: lisp/libdis340.so

# shim340 is the display alone, for lisp/dis340.lisp; view340 is the
# display with p7link on it, for the J18 emulator's --display.
lisp/libdis340.so: dis340.c dis340.h chars340.h p7link.c p7link.h lisp/shim340.c lisp/shim340.h lisp/view340.c lisp/view340.h
	$(CC) $(CFLAGS) -fPIC -shared -o $@ dis340.c p7link.c lisp/shim340.c lisp/view340.c

test-lisp: lisp/libdis340.so
	cd lisp && sbcl --noinform --non-interactive --load test340.lisp

.PHONY: lisp test-lisp
