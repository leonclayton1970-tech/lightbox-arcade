#!/usr/bin/env python3
"""cut.py : turn the image AI's sheets (art/raw/*.png, magenta ground, strict grid) into the engine's pictures.

For each sheet: key out the magenta, find each cell's figure, shrink it, stand every figure on one baseline, pack the
cells into one power-of-two sheet, cut the colours to a small palette, and write it all to ../art.h as a palette and
run-length rows that the game unpacks when it starts. Also writes art/cut/<name>.png (on a dark ground) to look at.

Run:  python3 -I games/thrashold/art/cut.py      (from gpu/; needs Pillow and numpy)
"""
import os, sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
RAW, OUT = os.path.join(HERE, "raw"), os.path.join(HERE, "cut")

# name, file, columns, rows, sheet size, cells: (col, row, target w, target h, label, mode, scale)
#   scale: how much the AI's cell is shrunk before it is laid in the target cell (what falls outside is cut off and reported)
#   mode "foot": stand the figure on the cell's baseline, centred on its feet; "flame": the same, centred on its top (a torch's flame);
#        "bottom": runs off the bottom edge of the cell; "mid": on the baseline, centred on the whole figure (one that carries something to one side)
SHEETS = [
    ("husk", "th_husk.png", 6, 2, (1024, 512), [(c, r, 160, 256, "HUSK_%d" % (r * 6 + c), "foot", 0.62) for r in range(2) for c in range(6)]),
    ("gun", "th_weapon.png", 3, 2, (1024, 512), [(c, r, 256, 256, "GUN_%d" % (r * 3 + c), "bottom", 0.5) for r in range(2) for c in range(3)]),
    ("thing", "th_things.png", 4, 2, (1024, 512),
     [(0, 0, 192, 256, "MOULD_0", "foot", 0.5), (1, 0, 192, 256, "MOULD_1", "foot", 0.5), (2, 0, 192, 256, "MOULD_2", "foot", 0.5),
      (3, 0, 144, 192, "KEY", "foot", 0.375), (0, 1, 144, 192, "FOOD", "foot", 0.375), (1, 1, 144, 192, "RIVETS", "foot", 0.375),
      (2, 1, 144, 192, "TORCH_0", "flame", 0.375), (3, 1, 144, 192, "TORCH_1", "flame", 0.375)]),
    ("bell", "th_bellman.png", 6, 2, (1024, 512), [(c, r, 160, 256, "BELL_%d" % (r * 6 + c), "foot", 0.57) for r in range(2) for c in range(6)]),
    ("small", "th_small.png", 4, 2, (1024, 512),
     [(0, 0, 160, 128, "CINDER_0", "foot", 0.5), (1, 0, 160, 128, "CINDER_1", "foot", 0.5), (2, 0, 160, 128, "CINDER_2", "foot", 0.5), (3, 0, 160, 128, "CINDER_3", "foot", 0.5),
      (0, 1, 176, 144, "CINDER_4", "foot", 0.5), (1, 1, 176, 176, "BURST", "mid", 0.5), (2, 1, 176, 64, "ASH", "foot", 0.5), (3, 1, 144, 144, "BOLT", "mid", 0.41)]),
    ("founder", "th_founder.png", 4, 2, (1024, 1024), [(c, r, 256, 320, "FOUNDER_%d" % (r * 4 + c), "mid", 0.66) for r in range(2) for c in range(4)]),
]
NCOL = 96        # colours kept a sheet


def key(im):
    """Solid where a dot is not the ground. The ground is whatever the corners are (the AI's magenta is rarely exact)."""
    a = np.asarray(im.convert("RGB")).astype(np.int32)
    g = np.median(np.concatenate([a[:8, :8].reshape(-1, 3), a[:8, -8:].reshape(-1, 3), a[-8:, :8].reshape(-1, 3), a[-8:, -8:].reshape(-1, 3)]), axis=0)
    d = np.abs(a - g).sum(axis=2)
    # magenta-like: red and blue both well above green; catches the pink fringe where a figure's edge blends into the ground
    pink = (a[..., 0] - a[..., 1] > 70) & (a[..., 2] - a[..., 1] > 70) & (np.abs(a[..., 0] - a[..., 2]) < 90)
    solid = (d > 110) & ~pink
    return a.astype(np.uint8), solid, g


def shrink(rgb, solid, tw, th):
    """Area-average an RGB cell with its mask down to tw x th; colour comes only from solid dots."""
    h, w = solid.shape
    m = Image.fromarray((solid * 255).astype(np.uint8)).resize((tw, th), Image.BOX)
    pre = (rgb.astype(np.float32) * solid[..., None])
    chans = [Image.fromarray(pre[..., k]).resize((tw, th), Image.BOX) for k in range(3)]
    m = np.asarray(m).astype(np.float32) / 255.0
    col = np.stack([np.asarray(c) for c in chans], axis=2) / np.maximum(m[..., None], 1e-3)
    return np.clip(col, 0, 255), m


def runs(on, want, join=10):
    """Stretches of a row or column profile that hold something, joined across small gaps. None unless there are `want`."""
    out = []; start = None
    for i, v in enumerate(list(on) + [False]):
        if v and start is None: start = i
        elif not v and start is not None: out.append([start, i]); start = None
    merged = []
    for r in out:
        if merged and r[0] - merged[-1][1] < join: merged[-1][1] = r[1]
        else: merged.append(r)
    merged = [r for r in merged if r[1] - r[0] >= 12]
    return merged if len(merged) == want else None


def bleed(col, alpha, rounds=6):
    """Carry edge colours outwards into the empty dots, so smoothing at the edge never pulls in black."""
    col = col.copy(); have = alpha > 0.5
    for _ in range(rounds):
        acc = np.zeros_like(col); n = np.zeros(have.shape, np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            s = np.roll(have, (dy, dx), (0, 1)); c = np.roll(col, (dy, dx), (0, 1))
            if dy == 1: s[0] = False
            if dy == -1: s[-1] = False
            if dx == 1: s[:, 0] = False
            if dx == -1: s[:, -1] = False
            acc += c * s[..., None]; n += s
        new = (~have) & (n > 0)
        col[new] = acc[new] / n[new][..., None]; have = have | new
    return col, have


def rle(b):
    out = bytearray(); i = 0; n = len(b)
    while i < n:
        j = i
        while j < n and j - i < 255 and b[j] == b[i]: j += 1
        out += bytes((j - i, b[i])); i = j
    return out


def main():
    os.makedirs(OUT, exist_ok=True)
    hdr = ["// art.h : made by art/cut.py from the image AI's sheets. Do not edit by hand.",
           "// Each sheet: a palette (r,g,b a colour), then runs of (count, value); value = colour number, +128 where the dot is solid.", ""]
    report = []
    for name, fn, cols, rows, (SWd, SHt), cells in SHEETS:
        p = os.path.join(RAW, fn)
        if not os.path.exists(p): print("missing", fn); continue
        im = Image.open(p); rgb, solid, ground = key(im); H, W = solid.shape; cw, ch = W / cols, H / rows
        report.append("%s: %dx%d, ground %s, cell %.0fx%.0f" % (fn, W, H, tuple(int(v) for v in ground), cw, ch))
        # how well the grid was kept: solid dots lying on the cell edges
        for c in range(1, cols):
            x = int(round(c * cw)); n = int(solid[:, x - 1:x + 1].sum())
            if n: report.append("  column edge %d crossed by %d dots" % (c, n))
        for r in range(1, rows):
            y = int(round(r * ch)); n = int(solid[y - 1:y + 1].sum())
            if n: report.append("  row edge %d crossed by %d dots" % (r, n))
        # the AI rarely keeps the grid to the dot, so find the figures themselves: rows of them, then each one along its row
        bands = runs(solid.any(axis=1), rows, 24); where = {}
        if bands is None: report.append("  rows not found as %d bands; cutting on the grid" % rows)
        for r in range(rows):
            b0, b1 = (bands[r] if bands else (int(round(r * ch)), int(round((r + 1) * ch))))
            if name == "gun": b0, b1 = int(round(r * ch)), int(round((r + 1) * ch))
            segs = runs(solid[b0:b1].any(axis=0), cols)
            if segs is None: report.append("  row %d: figures not found as %d; cutting on the grid" % (r + 1, cols))
            for c in range(cols): where[(c, r)] = (segs[c][0] if segs else int(round(c * cw)), b0, segs[c][1] if segs else int(round((c + 1) * cw)), b1)
        sheet = np.zeros((SHt, SWd, 3), np.float32); alpha = np.zeros((SHt, SWd), np.float32); x = y = rowh = 0; rects = []
        for (c, r, tw, th, label, mode, sc) in cells:
            x0, y0, x1, y1 = where[(c, r)]
            cs = solid[y0:y1, x0:x1].copy(); cr = rgb[y0:y1, x0:x1]
            ys, xs = np.nonzero(cs)
            if len(ys) == 0: report.append("  %s EMPTY" % label); continue
            sw, sh_ = int(round((x1 - x0) * sc)), int(round((y1 - y0) * sc)); scol, sm = shrink(cr, cs, sw, sh_)
            ys2, xs2 = np.nonzero(sm > 0.5); stop, sbot = ys2.min(), ys2.max()
            feet = xs2[ys2 >= sbot - (sbot - stop) * 0.2] if mode == "foot" else xs2[ys2 <= stop + (sbot - stop) * 0.3] if mode == "flame" else xs2   # centred on its feet, so a swung arm does not shift the body
            ox = int(round(tw / 2 - (feet.min() + feet.max() + 1) / 2))
            oy = th - sh_ if mode == "bottom" else (th - 3) - sbot      # feet on the last row but two
            col = np.zeros((th, tw, 3), np.float32); m = np.zeros((th, tw), np.float32)
            dx0, dy0, dx1, dy1 = max(ox, 0), max(oy, 0), min(ox + sw, tw), min(oy + sh_, th)
            col[dy0:dy1, dx0:dx1] = scol[dy0 - oy:dy1 - oy, dx0 - ox:dx1 - ox]; m[dy0:dy1, dx0:dx1] = sm[dy0 - oy:dy1 - oy, dx0 - ox:dx1 - ox]
            lost = int((sm > 0.5).sum() - (m > 0.5).sum())
            if lost: report.append("  %s CUT OFF: %d dots fell outside the target cell" % (label, lost))
            ys2, xs2 = np.nonzero(m > 0.5); top, bot, lft, rgt = ys2.min(), ys2.max(), xs2.min(), xs2.max()
            report.append("  %-8s figure %3dx%3d of %dx%d, top %3d, left %3d, right %3d%s" % (label, rgt - lft + 1, bot - top + 1, tw, th, top, lft, tw - 1 - rgt,
                                                                                         "" if mode != "bottom" or bot >= th - 2 else "  DOES NOT REACH THE BOTTOM"))
            if x + tw > SWd: x = 0; y += rowh; rowh = 0
            assert y + th <= SHt, "sheet too small for " + name
            sheet[y:y + th, x:x + tw] = col; alpha[y:y + th, x:x + tw] = m; rects.append((label, x, y, tw, th)); x += tw; rowh = max(rowh, th)
        col, have = bleed(sheet, alpha)
        solidm = alpha > 0.5
        q = Image.fromarray(np.where(have[..., None], col, 0).astype(np.uint8)).quantize(NCOL, method=Image.MEDIANCUT, dither=Image.NONE)
        pal = q.getpalette()[:NCOL * 3]; idx = np.asarray(q).astype(np.uint8); idx[~have] = 0
        data = rle(bytes((idx | (solidm.astype(np.uint8) << 7)).reshape(-1)))
        U = name.upper()
        hdr.append("#define ART_%s_W %d\n#define ART_%s_H %d" % (U, SWd, U, SHt))
        for (label, rx, ry, rw, rh) in rects: hdr.append("#define A_%s %d, %d, %d, %d" % (label, rx, ry, rx + rw, ry + rh))
        hdr.append("static const unsigned char art_%s_pal[%d] = {%s};" % (name, len(pal), ",".join(str(v) for v in pal)))
        hdr.append("static const unsigned char art_%s_rle[%d] = {" % (name, len(data)))
        for i in range(0, len(data), 64): hdr.append(",".join(str(v) for v in data[i:i + 64]) + ",")
        hdr.append("};\n")
        report.append("  packed %dx%d, %d colours, %d bytes of runs" % (SWd, SHt, NCOL, len(data)))
        # a picture to look at: what the engine will show, on a dark ground
        palv = np.array(pal, np.uint8).reshape(-1, 3); look = palv[idx]; look[~solidm] = (26, 28, 34)
        Image.fromarray(look).save(os.path.join(OUT, name + ".png"))
    open(os.path.join(HERE, "..", "art.h"), "w").write("\n".join(hdr) + "\n")
    print("\n".join(report))


if __name__ == "__main__":
    sys.exit(main())
