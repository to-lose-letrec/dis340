#!/usr/bin/env python3
"""conv340.py VIDEO OUT [options]: turn a black and white video into Type 340
display lists, one a frame, for play340.

  --mode outline|fill|both   what to draw of the white shapes (default outline)
  --fps N                    frames a second to take from the video (default 15)
  --width N                  picture width on the screen, of 1024 (default 960)
  --aspect W:H               picture shape (default 4:3)
  --outline-scale S          0-3: outline dots are 2^S apart (default 1)
  --fill-scale S             0-3: fill dots are 2^S apart (default 2)
  --row-pitch N              fill rows are N apart (default: as the dots)
  --lit luma|colour          what counts as white: brightness, or any colour
                             at all, for films of black on colour (default luma)
  --levels A,B               with these, lit dots get one of three brightnesses
                             by their luma: below A, below B, and above
  --bright N or L,M,H        the fill's brightness, 1-7: one for all of it, or
                             three to go with --levels (default 7, or 3,5,7)
  --stagger                  shift every other fill row half a dot along, so
                             the dots make a diamond pattern and not a square
  --min-outline N            leave out outlines of fewer than N dots
  --interlace                fill only every other row, the even ones on one
                             frame and the odd ones on the next
  --edges N                  for films in full colour: the outline is drawn
                             where the colour changes by more than N, of 255,
                             and not round the lit shapes
  --ink                      for films in full colour: each frame is split
                             into light and dark at its own best level, and
                             the fill lights whichever is the smaller part
  --vf FILTERS               ffmpeg filters to run first, such as a crop or blur
  --threshold N              white is above this, of 255 (default 128)

OUT is a line "340LIST fps frames" and then, for each frame, a count and that
many display words, each a 32-bit integer in the host's order.

How the lists are made.  Each list begins in parameter mode and ends with a
stop.  The beam is taken to a place with two point words.  An outline is the
white pixels that touch black, followed from neighbour to neighbour in
increment mode.  A word of increment mode moves the beam four times but
lights only the first three places, so a word carries three moves and its
fourth is left empty.  A fill is the white runs of each row: a short run in
increment mode, a long one as vectors, since a vector takes the time of 64 or
127 steps however short it is.
"""

import argparse
import struct
import subprocess
import sys

import numpy as np

M_POINT, M_VECTOR, M_INCR = 0o020000, 0o100000, 0o140000
P_STOP, P_SCALE, P_BRIGHT = 0o002000, 0o000100, 0o000010
PT_Y, PT_LIGHT = 0o200000, 0o002000
ESCAPE, LIGHT = 0o400000, 0o200000

# The eight neighbours as (drow, dcol), straight ones first.
NEIGHBOURS = [(0, 1), (1, 0), (0, -1), (-1, 0), (1, 1), (1, -1), (-1, -1), (-1, 1)]


def step_code(dx, dy):
    """Four bits of an increment word: x in the upper two, y in the lower."""
    def axis(d):
        return 2 if d > 0 else 3 if d < 0 else 0
    return axis(dx) << 2 | axis(dy)


class List:
    """A display list being written.  Positions are screen coordinates."""

    def __init__(self):
        self.words = [P_BRIGHT | 7]
        self.scale = None
        self.bright = 7

    def enter(self, mode, bright=None):
        """The parameter word that begins a run of words in a mode."""
        if bright is not None and bright != self.bright:
            mode |= P_BRIGHT | bright
            self.bright = bright
        self.words.append(mode)

    def set_scale(self, scale):
        if scale != self.scale:
            self.words.append(P_SCALE | scale << 4)
            self.scale = scale

    def go_to(self, x, y, light, bright=None):
        self.enter(M_POINT, bright if light else None)
        self.words.append(PT_Y | M_POINT | y)
        self.words.append((PT_LIGHT if light else 0) | x)

    def increments(self, steps, light=True, bright=None):
        """steps: (dx, dy) moves of one dot each.  Lit, three to a word."""
        if not steps:
            return
        per = 3 if light else 4
        self.enter(M_INCR, bright if light else None)
        for i in range(0, len(steps), per):
            w = LIGHT if light else 0
            group = steps[i:i + per]
            for k in range(4):
                w |= (step_code(*group[k]) if k < len(group) else 0) << (12 - 4 * k)
            self.words.append(w)
        self.words[-1] |= ESCAPE

    def vector_right(self, n, bright=None):
        """A lit run of n dots to the right, in words of at most 127."""
        self.enter(M_VECTOR, bright)
        while n > 0:
            m = min(n, 127)
            self.words.append(LIGHT | m)
            n -= m
        self.words[-1] |= ESCAPE

    def finish(self):
        self.words.append(P_STOP)
        return self.words


def outline(lst, white, scale, x0, ytop, shortest=0, as_given=False):
    """Follow the white pixels that touch black, at full brightness.
    as_given: white is already the pixels to follow."""
    if as_given:
        edge = white
    else:
        p = np.pad(white, 1)
        inside = p[:-2, 1:-1] & p[2:, 1:-1] & p[1:-1, :-2] & p[1:-1, 2:]
        edge = white & ~inside
    todo = set(zip(*np.nonzero(edge)))
    if not todo:
        return
    lst.set_scale(scale)
    size = 1 << scale
    order = sorted(todo)
    last = None
    for start in order:
        if start not in todo:
            continue
        todo.discard(start)
        r, c = start
        r0, c0 = start
        steps = []
        while True:
            for d in ([last] if last else []) + NEIGHBOURS:
                n = (r + d[0], c + d[1])
                if n in todo:
                    break
            else:
                break
            todo.discard(n)
            steps.append((d[1], -d[0]))
            r, c = n
            last = d
        last = None
        if len(steps) + 1 < shortest:
            continue
        lst.go_to(x0 + c0 * size, ytop - r0 * size, True, 7)
        lst.increments(steps, bright=7)


def fill(lst, level, scale, pitch, x0, ytop, stagger=False, field=None):
    """Light each row's runs of one brightness, left to right.  level is
    0 for dark and 1-7 for lit; rows are pitch apart on the screen."""
    if not level.any():
        return
    lst.set_scale(scale)
    size = 1 << scale
    for r in np.nonzero(level.any(axis=1))[0]:
        if field is not None and r % 2 != field:
            continue
        row = np.concatenate(([0], level[r], [0])).astype(np.int16)
        change = np.nonzero(np.diff(row))[0]    # run k is change[k] to change[k+1]-1
        at = None                               # the column the beam is in
        left = x0 + (size // 2 if stagger and r % 2 else 0)
        for a, b in zip(change[:-1], change[1:]):
            bright = int(level[r, a])
            if bright == 0:
                continue
            # Put the beam one dot before the run, so that every dot of
            # the run is a move and is lit.  Across a short gap it is
            # quicker to walk unlit than to settle after a jump.
            if at is not None and a - 1 - at <= 16:
                lst.increments([(1, 0)] * (a - 1 - at), light=False)
            else:
                lst.go_to(left + (a - 1) * size, ytop - r * pitch, False)
            if b - a >= 37:
                lst.vector_right(b - a, bright)
            else:
                lst.increments([(1, 0)] * (b - a), bright=bright)
            at = b - 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("video")
    ap.add_argument("out")
    ap.add_argument("--mode", choices=["outline", "fill", "both"], default="outline")
    ap.add_argument("--fps", type=float, default=15)
    ap.add_argument("--width", type=int, default=960)
    ap.add_argument("--aspect", default="4:3")
    ap.add_argument("--outline-scale", type=int, default=1)
    ap.add_argument("--fill-scale", type=int, default=2)
    ap.add_argument("--row-pitch", type=int, default=0)
    ap.add_argument("--lit", choices=["luma", "colour"], default="luma")
    ap.add_argument("--levels", default="")
    ap.add_argument("--bright", default="")
    ap.add_argument("--stagger", action="store_true")
    ap.add_argument("--min-outline", type=int, default=0)
    ap.add_argument("--interlace", action="store_true")
    ap.add_argument("--edges", type=int, default=0)
    ap.add_argument("--ink", action="store_true")
    ap.add_argument("--vf", default="")
    ap.add_argument("--threshold", type=int, default=128)
    a = ap.parse_args()

    aw, ah = (int(v) for v in a.aspect.split(":"))
    height = a.width * ah // aw
    x0 = (1024 - a.width) // 2
    ytop = 1023 - (1024 - height) // 2

    pitch = a.row_pitch or 1 << a.fill_scale
    edges_at = [int(v) for v in a.levels.split(",")] if a.levels else None
    tones = [int(v) for v in a.bright.split(",")] if a.bright else ([3, 5, 7] if edges_at else [7])
    if len(tones) != (3 if edges_at else 1):
        ap.error("--bright wants three values with --levels, and one without")

    def video(w, h):
        """Every frame as RGB, w by h."""
        vf = ",".join(f for f in [a.vf, "fps=%g" % a.fps,
                                  "scale=%d:%d:flags=area" % (w, h), "format=rgb24"] if f)
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", a.video, "-vf", vf,
                              "-f", "rawvideo", "-"], capture_output=True, check=True).stdout
        return np.frombuffer(raw, dtype=np.uint8).reshape(-1, h, w, 3)

    def luma_of(part):
        return (part[..., 0] * 77 + part[..., 1] * 150 + part[..., 2] * 29) >> 8

    def frames(w, h):
        """Every frame as brightness levels: 0 dark, 1-7 lit."""
        rgb = video(w, h)
        out = np.empty(rgb.shape[:3], dtype=np.uint8)
        for i in range(0, len(rgb), 64):        # a few frames at a time, for memory
            part = rgb[i:i + 64].astype(np.uint16)
            luma = luma_of(part)
            lit = (part.max(axis=3) if a.lit == "colour" else luma) > a.threshold
            if edges_at:
                bright = np.where(luma < edges_at[0], tones[0],
                                  np.where(luma < edges_at[1], tones[1], tones[2]))
            else:
                bright = tones[0]
            out[i:i + 64] = lit * bright
        return out

    def ink_frames(w, h):
        """Every frame split at its own level; the smaller part is lit."""
        rgb = video(w, h)
        out = np.empty(rgb.shape[:3], dtype=np.uint8)
        dark_lit = False
        for k in range(len(rgb)):
            luma = luma_of(rgb[k].astype(np.uint16))
            # Otsu's level: the split that best separates two groups
            hist = np.bincount(luma.ravel(), minlength=256).astype(np.float64)
            n = np.cumsum(hist)
            m = np.cumsum(hist * np.arange(256))
            with np.errstate(divide="ignore", invalid="ignore"):
                between = (m[-1] * n - m * n[-1]) ** 2 / (n * (n[-1] - n))
            level = int(np.nan_to_num(between[:-1]).argmax())
            light = luma > level
            share = light.mean()
            # light the smaller part, and do not change sides for a trifle
            if share > 0.6:
                dark_lit = True
            elif share < 0.4:
                dark_lit = False
            out[k] = (~light if dark_lit else light) * tones[0]
        return out

    def edge_frames(w, h):
        """Every frame as the thin lines where its colour changes."""
        rgb = video(w, h)
        out = np.zeros(rgb.shape[:3], dtype=bool)
        for i in range(0, len(rgb), 64):
            part = np.pad(rgb[i:i + 64].astype(np.int16),
                          ((0, 0), (1, 1), (1, 1), (0, 0)), mode="edge")
            gx = np.abs(part[:, 1:-1, 2:] - part[:, 1:-1, :-2]).max(axis=3)
            gy = np.abs(part[:, 2:, 1:-1] - part[:, :-2, 1:-1]).max(axis=3)
            mag = np.pad(np.maximum(gx, gy), ((0, 0), (1, 1), (1, 1)))
            mid = mag[:, 1:-1, 1:-1]
            # keep only the ridge: the strongest pixel across the edge
            across = (mid >= mag[:, 1:-1, :-2]) & (mid > mag[:, 1:-1, 2:])
            down = (mid >= mag[:, :-2, 1:-1]) & (mid > mag[:, 2:, 1:-1])
            out[i:i + 64] = (mid > a.edges) & np.where(gx >= gy, across, down)
        return out

    want_outline = a.mode in ("outline", "both")
    want_fill = a.mode in ("fill", "both")
    ow, oh = a.width >> a.outline_scale, height >> a.outline_scale
    if not want_outline:
        edges = None
    elif a.edges:
        edges = edge_frames(ow, oh)
    elif a.ink:
        edges = ink_frames(ow, oh) > 0
    else:
        edges = frames(ow, oh) > 0
    if not want_fill:
        solid = None
    elif a.ink:
        solid = ink_frames(a.width >> a.fill_scale, height // pitch)
    else:
        solid = frames(a.width >> a.fill_scale, height // pitch)
    count = len(edges if want_outline else solid)

    cache = {}
    total = longest = 0
    with open(a.out, "wb") as out:
        out.write(b"340LIST %g %d\n" % (a.fps, count))
        for k in range(count):
            field = k % 2 if a.interlace else None
            key = (field, edges[k].tobytes() if want_outline else b"",
                   solid[k].tobytes() if want_fill else b"")
            words = cache.get(key)
            if words is None:
                lst = List()
                if want_fill:
                    fill(lst, solid[k], a.fill_scale, pitch, x0, ytop, a.stagger, field)
                if want_outline:
                    outline(lst, edges[k], a.outline_scale, x0, ytop, a.min_outline, bool(a.edges))
                words = lst.finish()
                cache.clear()               # only the frame before is likely
                cache[key] = words
            out.write(struct.pack("=I", len(words)))
            out.write(struct.pack("=%dI" % len(words), *words))
            total += len(words)
            longest = max(longest, len(words))
    print("%d frames, %d words in all, %d a frame, %d in the longest"
          % (count, total, total // max(count, 1), longest), file=sys.stderr)


if __name__ == "__main__":
    main()
