# dis340

A DEC Type 340 display, with its 342 character generator, as a device
for the [J18](https://github.com/to-lose-letrec/j18).

This is a fork. The simulation of the 340 and the 342 is aap's (Angelo
Papenhoff's), taken from `pdp6/dis340.c` in
[blincolnlights](https://github.com/aap/blincolnlights), where it serves
a PDP-6; his licence is in `LICENSE-aap` and at the head of `dis340.c`.
Here it is made to serve a machine DEC didn't make. The display's
behaviour is his, and `make compare` checks it dot for dot against his
source. What differs is how a machine reaches it:

- It sits behind a J18 register block, not the PDP-6's I/O bus.
- It fetches its list by DMA, from an address and a count.
- It is C89 and asks its surroundings for two functions: fetch a word,
  light a dot.

Changes in behaviour are marked `J18:` in `dis340.c`.

Everything else here is under the MIT licence in `LICENSE`, the same as
the J18's.

The picture is drawn by aap's [p7sim](https://github.com/aap/p7sim),
which is a program of its own; `p7link.c` speaks its stream.

The ball wants two options aap's does not have: `-a` for the half-life
of the afterglow and `-b` for that of a dot's flash, both in seconds.
They are in a fork, <https://github.com/to-lose-letrec/p7sim>, which
is otherwise aap's and behaves as his does when neither is given.

## The block

Sixteen words, of which seven are used:

| Word | Name | |
|---|---|---|
| 0 | DPCSR | READY 17, ERROR 16, STOP 15, XEDGE 14, YEDGE 13, PEN 12, enable 6, level 2-0 |
| 1 | DPGO | write 1 to start a list, 2 to resume, 3 to halt; reads 0 |
| 2 | DPADDR | address of the list |
| 3 | DPCNT | most words to fetch before giving up with ERROR |
| 4 | DPX | the beam, read-only |
| 5 | DPY | |
| 6 | DPERR | why ERROR is set |

A list is 18-bit words in the 340's own format. `dis340.h` has the rest.

## What is here

| | |
|---|---|
| `dis340.c`, `dis340.h`, `chars340.h` | the display |
| `test340.c` | `make test` |
| `compare/` | `make compare`, against a copy of blincolnlights |
| `p7link.c`, `p7link.h` | dots to p7sim and its pen back; POSIX, for the sockets |
| `demo340.c` | `make demo`: a first picture. Run `./demo340`, then `p7sim localhost` |
| `conv340.py`, `play340.c` | a video as a file of lists, and a player for it |
| `boing340.c` | `make boing340`: a checkered ball bouncing in front of a grid, after the Amiga's, its list built anew for every pass |
| `boingi.c`, `boingi.h` | the same list built with integers alone, on tables `boing340 -T` writes; `make boing-compare` counts the dots by which the two differ |
| `boing18.c` | `make boing18.img`: the ball on the J18 itself, its main compiled by pcc's J18 back end; run with `j18 --display boing18.img` |
| `boingi18.s` | `boingi.c`'s grid, ball and rim by hand in J18 assembly, which is what `boing18.img` uses: a third of the instructions |
| `boing18sum.c` | `make boing18-check`: the lists built on the J18 by `boingi.c` and by `boingi18.s`, compared |
| `lisp/` | `make lisp`: `libdis340.so`, for callers that are not C |

In `lisp/`, `shim340` is the display alone, with `dis340.lisp` over it
by CFFI (`make test-lisp`), and `view340` is the display with `p7link`
on it, which is what the J18 emulator's `--display` loads.
