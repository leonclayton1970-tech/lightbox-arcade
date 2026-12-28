#!/usr/bin/env python3
"""cut.py : turn the image AI's sheets (art/raw/*.png) into the engine's sheets for Hulldown.

Four sheets come from the AI, each 1536 x 1024:
  hd_tank.png    eight cells of flat views of one tank on magenta (2 x 4)
  hd_ground.png  six ground tiles that repeat, edge to edge (3 x 2)
  hd_build.png   six flat walls and roofs on magenta (3 x 2)
  hd_things.png  eight things that stand on the land, on magenta (4 x 2)
  hd_fx.png      smoke, dust, fire and a blast, four moments each, on magenta (4 x 4)
Each becomes one sheet of 4 bytes a dot (red, green, blue, how solid), written one after another to ../art.bin, which
the game takes in whole when it is compiled (no megabytes of C for the cabinet's compiler to read). ../art.h says where
each sheet starts and where each picture sits on its sheet.

Views on magenta: the AI keeps the columns but lets a view run over its row's edge, so the views are found by the gaps
between them, not on the grid. A "filled" view has its colours carried outwards and its whole rectangle made solid, so
a face of the model that reaches past the drawn outline shows dark and never a hole. A "cut" view keeps its outline.
Ground tiles: each is made to join itself (the AI's tiles nearly do, never quite), then stepped down four times, each
copy half the size, because the cabinet's chip cannot be trusted with such copies of its own making (mipmaps smear
under Lima, docs/CHIP.md). Each copy carries a rim of its own far edge so that it joins exactly.

Run:  python3 -I games/hulldown/art/cut.py      (from gpu/; needs Pillow and numpy)
"""
import os, sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
RAW, OUT = os.path.join(HERE, "raw"), os.path.join(HERE, "cut")
PAD = 4          # dots of carried colour round each view on a sheet
report = []


def key(im, leafy=False):
    """Solid where a dot is not the ground. The ground is whatever the corners are (the AI's magenta is rarely exact)."""
    a = np.asarray(im.convert("RGB")).astype(np.int32)
    g = np.median(np.concatenate([a[:8, :8].reshape(-1, 3), a[:8, -8:].reshape(-1, 3), a[-8:, :8].reshape(-1, 3), a[-8:, -8:].reshape(-1, 3)]), axis=0)
    d = np.abs(a - g).sum(axis=2)
    pink = (a[..., 0] - a[..., 1] > 70) & (a[..., 2] - a[..., 1] > 70) & (np.abs(a[..., 0] - a[..., 2]) < 90)
    if leafy:                # the ground shows between leaves and twigs, mixed with them: any dot with more red and blue than green is ground, and what red and blue is left over is taken out
        pink = pink | ((a[..., 0] - a[..., 1] > 28) & (a[..., 2] - a[..., 1] > 28))
        spill = np.clip(np.minimum(a[..., 0], a[..., 2]) - a[..., 1], 0, 255); a = a.copy(); a[..., 0] -= spill; a[..., 2] -= spill
    return a.astype(np.float32), (d > 110) & ~pink, g


def runs(on, join=14, least=10):
    out = []; start = None
    for i, v in enumerate(list(on) + [False]):
        if v and start is None: start = i
        elif not v and start is not None: out.append([start, i]); start = None
    merged = []
    for r in out:
        if merged and r[0] - merged[-1][1] < join: merged[-1][1] = r[1]
        else: merged.append(r)
    return [r for r in merged if r[1] - r[0] >= least]


def bleed(col, have, rounds):
    """Carry edge colours outwards into the empty dots."""
    col = col.copy(); have = have.copy()
    for _ in range(rounds):
        if have.all(): break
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


def find_views(fn, cols, rows, views, leafy=False):
    """views: (label, column, row, which across its cell, how many across its cell). Returns the picture, its mask, and each view's box."""
    im = Image.open(os.path.join(RAW, fn)); rgb, solid, ground = key(im, leafy); H, W = solid.shape; cw = W / cols
    report.append("%s: %dx%d, ground %s" % (fn, W, H, tuple(int(v) for v in ground)))
    found = {}; bands = {}
    for c in range(cols):
        x0, x1 = int(round(c * cw)), int(round((c + 1) * cw)); bands[c] = runs(solid[:, x0:x1].any(axis=1), join=10, least=30)
        if len(bands[c]) != rows: print("\n".join(report)); print("%s column %d: %d views found down it, wanted %d: %s" % (fn, c + 1, len(bands[c]), rows, bands[c])); sys.exit(1)
    for label, c, r, k, want in views:
        x0, x1 = int(round(c * cw)), int(round((c + 1) * cw)); y0, y1 = bands[c][r]
        cell = solid[y0:y1, x0:x1]; segs = runs(cell.any(axis=0), join=14 if want > 1 else 400)
        if len(segs) != want: print("\n".join(report)); print("%s %s: %d views found across its cell, wanted %d" % (fn, label, len(segs), want)); sys.exit(1)
        a, b = segs[k]; ys = np.nonzero(cell[:, a:b].any(axis=1))[0]
        found[label] = (x0 + a, y0 + int(ys.min()), x0 + b, y0 + int(ys.max()) + 1)
        report.append("  %-10s %4d x %3d at (%d, %d)" % (label, b - a, ys.max() + 1 - ys.min(), x0 + a, y0 + ys.min()))
    return rgb, solid, found


def pack(rgb, solid, found, items, size, scale):
    """items: (label, cut). Shrinks each view, packs them on shelves (tallest first, first shelf with room), returns the sheet and each view's place."""
    SWd, SHt = size; sheet = np.zeros((SHt, SWd, 4), np.float32); shelves = []; place = {}
    items = sorted(items, key=lambda it: -(found[it[0]][3] - found[it[0]][1]))
    for lab, cut in items:
        x0, y0, x1, y1 = found[lab]; w, h = int(round((x1 - x0) * scale)), int(round((y1 - y0) * scale))
        m = solid[y0:y1, x0:x1].astype(np.float32); sm = np.asarray(Image.fromarray(m * 255.0).resize((w, h), Image.BOX)) / 255.0
        sc = np.stack([np.asarray(Image.fromarray(rgb[y0:y1, x0:x1, k] * m).resize((w, h), Image.BOX)) for k in range(3)], axis=2) / np.maximum(sm[..., None], 1e-3)
        sh = next((q for q in shelves if q[0] + w + 2 * PAD <= SWd and h + 2 * PAD <= q[2]), None)
        if sh is None:
            sh = [0, shelves[-1][1] + shelves[-1][2] if shelves else 0, h + 2 * PAD]; shelves.append(sh)
            if sh[1] + sh[2] > SHt: print("\n".join(report)); print("NO ROOM for", lab, "size", w, h); sys.exit(1)
        x, y = sh[0], sh[1]; sh[0] += w + 2 * PAD
        col = np.zeros((h + 2 * PAD, w + 2 * PAD, 3), np.float32); have = np.zeros((h + 2 * PAD, w + 2 * PAD), bool)
        col[PAD:PAD + h, PAD:PAD + w] = sc; have[PAD:PAD + h, PAD:PAD + w] = sm > 0.5
        for _ in range(1 if cut else 2):                           # the outline's last dots are part ground (a pink rim): drop them, the carried colour replaces them
            e = have.copy(); e[1:] &= have[:-1]; e[:-1] &= have[1:]; e[:, 1:] &= have[:, :-1]; e[:, :-1] &= have[:, 1:]; have = e
        was = have.copy(); col, _ = bleed(col, have, 6 if cut else max(w, h))
        if not cut:                                                # carried colour is made darker the further it was carried, so it reads as shadow
            far = np.zeros(was.shape, np.float32); cur = was.copy()
            for d in range(1, 40):
                nxt = cur.copy(); nxt[1:] |= cur[:-1]; nxt[:-1] |= cur[1:]; nxt[:, 1:] |= cur[:, :-1]; nxt[:, :-1] |= cur[:, 1:]
                far[nxt & ~cur] = d; cur = nxt
            far[~cur] = 40; col *= (1.0 - 0.55 * np.clip(far / 12.0, 0, 1))[..., None]
        sheet[y:y + h + 2 * PAD, x:x + w + 2 * PAD, :3] = col; sheet[y:y + h + 2 * PAD, x:x + w + 2 * PAD, 3] = (was if cut else np.ones(was.shape, bool)) * 255.0
        place[lab + ("_CUT" if cut else "")] = (x + PAD, y + PAD, x + PAD + w, y + PAD + h)
    report.append("  sheet %dx%d used down to row %d" % (SWd, SHt, shelves[-1][1] + shelves[-1][2]))
    return np.clip(sheet, 0, 255).astype(np.uint8), place


def joined(a):
    """Make a tile join itself: where it nears its own edge it gives way to a copy of itself moved half across, whose edges are the tile's middle."""
    n = a.shape[0]; b = np.roll(a, (n // 2, n // 2), (0, 1)); i = np.arange(n, dtype=np.float32) + 0.5
    d = np.minimum(i, n - i) / (n * 0.22); d = np.clip(d, 0, 1); d = d * d * (3 - 2 * d); w = np.minimum(d[:, None], d[None, :])[..., None]
    return a * w + b * (1 - w)


def look(sheet, name):
    a = sheet.astype(np.float32); back = np.array([40, 20, 44], np.float32); m = a[..., 3:4] / 255.0
    Image.fromarray((a[..., :3] * m + back * (1 - m)).astype(np.uint8)).save(os.path.join(OUT, name + ".png"))


TANK = [("SIDE", 0, 0, 0, 1), ("TOP", 1, 0, 0, 1), ("FRONT", 0, 1, 0, 1), ("REAR", 1, 1, 0, 1),
        ("TSIDE", 0, 2, 0, 1), ("TTOP", 1, 2, 0, 1), ("TFRONT", 0, 3, 0, 2), ("TREAR", 0, 3, 1, 2), ("GUN", 1, 3, 0, 1)]
BUILD = [("HOUSE_LONG", 0, 0, 0, 1), ("HOUSE_END", 1, 0, 0, 1), ("ROOF", 2, 0, 0, 1), ("BARN_LONG", 0, 1, 0, 1), ("BARN_END", 1, 1, 0, 1), ("WALL", 2, 1, 0, 1)]
BUILD_CUT = ("HOUSE_END", "BARN_END")
THINGS = [("OAK", 0, 0, 0, 1), ("PINE", 1, 0, 0, 1), ("DEAD", 2, 0, 0, 1), ("HEDGE", 3, 0, 0, 1), ("BOULDER", 0, 1, 0, 1), ("ROCKS", 1, 1, 0, 1), ("HAY", 2, 1, 0, 1), ("TRAP", 3, 1, 0, 1)]
FX = [("%s%d" % (n, c), c, r, 0, 1) for r, n in enumerate(("SMOKE", "DUST", "FIRE", "BLAST")) for c in range(4)]      # four moments each of smoke, dust, fire and a blast
TILES = ["MEADOW", "DRY", "EARTH", "MUD", "COBBLES", "SCREE"]
TILE, STEPS, RIM = 256, 5, 4     # the largest copy of a tile, how many copies, and the rim round each
# the grounds that meet often on the land (the game prints them with HD_PAIRS=1); a pair not listed is mixed by the chip
PAIRS = [("MEADOW", "DRY"), ("MEADOW", "EARTH"), ("MEADOW", "MUD"), ("DRY", "COBBLES"), ("DRY", "SCREE")]


def main():
    os.makedirs(OUT, exist_ok=True)
    blob = bytearray(); out = ["// art.h : made by art/cut.py from the image AI's sheets. Do not edit by hand.",
                               "// The sheets themselves are in art.bin, 4 bytes a dot, one after another; ART_x_AT is where each starts.", ""]

    def put(name, sheet):
        h, w = sheet.shape[:2]; out.append("#define ART_%s_W %d\n#define ART_%s_H %d\n#define ART_%s_AT %d" % (name, w, name, h, name, len(blob)))
        blob.extend(sheet.tobytes()); look(sheet, name.lower())

    rgb, solid, found = find_views("hd_tank.png", 2, 4, TANK)
    sheet, place = pack(rgb, solid, found, [(lab, False) for lab, *_ in TANK] + [("SIDE", True)], (1024, 1024), 0.8); put("TANK", sheet)
    names = [lab for lab, *_ in TANK] + ["SIDE_CUT"]
    out.append("enum { %s, V_COUNT };" % ", ".join("V_" + n for n in names))
    out.append("// where each view sits on its sheet, in dots: left, top, right, bottom")
    out.append("static const float art_view[V_COUNT][4] = {%s};" % ", ".join("{%d,%d,%d,%d}" % place[n] for n in names))
    out.append("// where each view was on the AI's sheet, for reading landmarks off it")
    out.append("static const float art_raw[V_COUNT][4] = {%s};\n" % ", ".join("{%d,%d,%d,%d}" % found[n.replace("_CUT", "")] for n in names))

    if os.path.exists(os.path.join(RAW, "hd_ground.png")):
        im = np.asarray(Image.open(os.path.join(RAW, "hd_ground.png")).convert("RGB")).astype(np.float32); H, W = im.shape[:2]; cw, ch = W // 3, H // 2
        report.append("hd_ground.png: %dx%d" % (W, H))
        sheet = np.zeros((1024, 1024, 4), np.uint8); sheet[..., 3] = 255; rects = [[None] * STEPS for _ in TILES]; means = []
        x = y = rowh = 0
        for s in range(STEPS):
            n = TILE >> s
            for t in range(len(TILES)):
                c, r = t % 3, t // 3; inset = 10; a = im[r * ch + inset:(r + 1) * ch - inset, c * cw + inset:(c + 1) * cw - inset]     # the cell's inside: its last dots may belong to its neighbour
                side = min(a.shape[0], a.shape[1]); a = joined(a[:side, :side])
                small = np.stack([np.asarray(Image.fromarray(a[..., k]).resize((n, n), Image.BOX)) for k in range(3)], axis=2)
                if s == 0: means.append(tuple(int(v) for v in small.reshape(-1, 3).mean(axis=0))); report.append("  %-8s mean colour %s" % (TILES[t], means[-1]))
                big = np.pad(small, ((RIM, RIM), (RIM, RIM), (0, 0)), mode="wrap")                                                  # the rim is the tile's own far edge, so it joins itself exactly
                if x + n + 2 * RIM > 1024: x = 0; y += rowh; rowh = 0
                sheet[y:y + n + 2 * RIM, x:x + n + 2 * RIM, :3] = np.clip(big, 0, 255).astype(np.uint8)
                rects[t][s] = (x + RIM, y + RIM, x + RIM + n, y + RIM + n); x += n + 2 * RIM; rowh = max(rowh, n + 2 * RIM)
        far = []; x = 0; y += rowh; rowh = 0                                 # for far land drawn four cells as one: the 32-dot copy laid 2 x 2, with its rim
        for t in range(len(TILES)):
            l, tp, r, b = rects[t][3]; small = sheet[tp:b, l:r, :3]; big = np.pad(np.tile(small, (2, 2, 1)), ((RIM, RIM), (RIM, RIM), (0, 0)), mode="wrap"); n = big.shape[0]
            sheet[y:y + n, x:x + n, :3] = big; far.append((x + RIM, y + RIM, x + n - RIM, y + n - RIM)); x += n; rowh = n
        report.append("  sheet 1024x1024 used down to row %d" % (y + rowh)); put("GROUND", sheet)
        out.append("// for far land, four cells drawn as one: the 32-dot copy laid 2 x 2")
        out.append("static const float art_far[%d][4] = {%s};" % (len(TILES), ", ".join("{%d,%d,%d,%d}" % q for q in far)))
        out.append("enum { %s, G_COUNT };\n#define G_STEPS %d" % (", ".join("G_" + n for n in TILES), STEPS))
        out.append("// each tile at each size, largest first: left, top, right, bottom on the sheet; then each tile's mean colour")
        out.append("static const float art_tile[G_COUNT][G_STEPS][4] = {%s};" % ", ".join("{" + ",".join("{%d,%d,%d,%d}" % q for q in rects[t]) + "}" for t in range(len(TILES))))
        out.append("static const unsigned art_tile_rgb[G_COUNT] = {%s};\n" % ", ".join("0x%02x%02x%02x" % m for m in means))
        # Where two grounds meet in a cell the melting is baked here, so the chip reads one picture a dot (reading two
        # cost it 3 to 4 ms a frame on the cabinet, docs/CHIP.md). For each pair in PAIRS and each
        # of the 14 ways the second ground can hold some but not all of a cell's four corners, one tile at 128 dots and
        # one at 64. The share of the second ground runs smoothly from corner to corner, pushed about by a pattern that
        # repeats with the tile and dies away where the cell is all one ground, so every edge joins its neighbour.
        yy, xx = np.mgrid[-RIM:128 + RIM, -RIM:128 + RIM].astype(np.float32); u = np.clip((xx + 0.5) / 128.0, 0, 1); v = np.clip((yy + 0.5) / 128.0, 0, 1)
        pu, pv = (xx + 0.5) / 128.0 * 2 * np.pi, (yy + 0.5) / 128.0 * 2 * np.pi
        rough = (np.sin(2 * pu + 3 * pv + 0.7) + np.sin(5 * pu - 2 * pv + 2.1) + 0.7 * np.sin(7 * pu + 4 * pv + 4.0) + 0.7 * np.sin(-3 * pu + 6 * pv + 1.3) + 0.5 * np.sin(9 * pu - 8 * pv + 5.2)) / 3.9
        def tile128(t): l, tp, r, b = rects[t][1]; return np.pad(sheet[tp:b, l:r, :3].astype(np.float32), ((RIM, RIM), (RIM, RIM), (0, 0)), mode="wrap")
        msheets = [np.zeros((1024, 1024, 4), np.uint8)]; msheets[0][..., 3] = 255; cur = [0, 0, 0]; mrect = {}
        def place(img):
            n = img.shape[0]
            if cur[0] + n > 1024: cur[0] = 0; cur[1] += cur[2]; cur[2] = 0
            if cur[1] + n > 1024: msheets.append(np.zeros((1024, 1024, 4), np.uint8)); msheets[-1][..., 3] = 255; cur[0] = cur[1] = cur[2] = 0
            x, y = cur[0], cur[1]; msheets[-1][y:y + n, x:x + n, :3] = img; cur[0] += n; cur[2] = max(cur[2], n); return (len(msheets) - 1, x + RIM, y + RIM, x + n - RIM, y + n - RIM)
        for size in (128, 64):
            for pi, (ka, kb) in enumerate(PAIRS):
                A, B = tile128(TILES.index(ka)), tile128(TILES.index(kb)); lumd = (B.mean(axis=2) - B.mean()) / 60.0
                for m in range(1, 15):
                    c = [(m >> q) & 1 for q in range(4)]; w = c[0] * (1 - u) * (1 - v) + c[1] * u * (1 - v) + c[2] * (1 - u) * v + c[3] * u * v
                    w2 = np.clip((w + (0.55 * rough + 0.25 * lumd) * 4 * w * (1 - w) - 0.5) / 0.44 + 0.5, 0, 1); w2 = (w2 * w2 * (3 - 2 * w2))[..., None]
                    img = A * (1 - w2) + B * w2
                    if size == 64: core = img[RIM:-RIM, RIM:-RIM]; small = core.reshape(64, 2, 64, 2, 3).mean(axis=(1, 3)); img = np.pad(small, ((RIM, RIM), (RIM, RIM), (0, 0)), mode="edge")
                    mrect[(pi, m, 0 if size == 128 else 1)] = place(np.clip(img, 0, 255).astype(np.uint8))
        for k, ms in enumerate(msheets): put("MELT%d" % k, ms)
        report.append("  in-between tiles: %d pairs, %d sheets" % (len(PAIRS), len(msheets)))
        pair = [[-1] * len(TILES) for _ in TILES]
        for pi, (ka, kb) in enumerate(PAIRS): pair[TILES.index(ka)][TILES.index(kb)] = pi
        out.append("#define ART_MELTS %d\n#define ART_PAIRS %d" % (len(msheets), len(PAIRS)))
        out.append("// art_pair[a][b]: which set of in-between tiles serves ground a meeting ground b (a the lower number), or -1")
        out.append("static const signed char art_pair[G_COUNT][G_COUNT] = {%s};" % ", ".join("{" + ",".join(str(x) for x in row) + "}" for row in pair))
        out.append("// art_melt[pair][which corners hold the second ground: 1 this corner, 2 the next across, 4 the one below, 8 the one across and below][0 the 128-dot tile, 1 the 64][sheet, left, top, right, bottom]")
        out.append("static const short art_melt[ART_PAIRS][16][2][5] = {%s};\n" % ", ".join("{" + ",".join("{" + ",".join("{%d,%d,%d,%d,%d}" % (mrect[(pi, m, z)] if 0 < m < 15 else (0, 0, 0, 0, 0)) for z in range(2)) + "}" for m in range(16)) + "}" for pi in range(len(PAIRS))))

    if os.path.exists(os.path.join(RAW, "hd_build.png")):
        rgb, solid, found = find_views("hd_build.png", 3, 2, BUILD)
        sheet, place = pack(rgb, solid, found, [(lab, False) for lab, *_ in BUILD], (1024, 1024), 1.0); put("BUILD", sheet)
        names = [lab for lab, *_ in BUILD]; gable = []
        for lab, *_ in BUILD:                                          # an end wall: how far down its view the pointed top gives way to the full-width wall
            x0, y0, x1, y1 = found[lab]; wide = solid[y0:y1, x0:x1].sum(axis=1); full = np.nonzero(wide >= 0.97 * wide.max())[0]
            gable.append((full.min() / float(y1 - y0)) if lab in BUILD_CUT else 0.0)
        out.append("static const float art_gable[B_COUNT] = {%s};" % ", ".join("%.4ff" % g for g in gable)); report.append("  gables: %s" % ", ".join("%.3f" % g for g in gable))
        out.insert(len(out) - 1, "enum { %s, B_COUNT };" % ", ".join("B_" + lab for lab, *_ in BUILD))
        out.append("static const float art_build[B_COUNT][4] = {%s};\n" % ", ".join("{%d,%d,%d,%d}" % place[n] for n in names))

    if os.path.exists(os.path.join(RAW, "hd_things.png")):
        rgb, solid, found = find_views("hd_things.png", 4, 2, THINGS, leafy=True)
        sheet, place = pack(rgb, solid, found, [(lab, True) for lab, *_ in THINGS], (1024, 1024), 0.88); put("THING", sheet)
        out.append("enum { %s, T_COUNT };" % ", ".join("T_" + lab for lab, *_ in THINGS))
        out.append("static const float art_thing[T_COUNT][4] = {%s};\n" % ", ".join("{%d,%d,%d,%d}" % place[lab + "_CUT"] for lab, *_ in THINGS))

    if os.path.exists(os.path.join(RAW, "hd_fx.png")):
        rgb, solid, found = find_views("hd_fx.png", 4, 4, FX)
        sheet, place = pack(rgb, solid, found, [(lab, True) for lab, *_ in FX], (1024, 1024), 0.8); put("FX", sheet)
        out.append("enum { %s, X_COUNT };" % ", ".join("X_" + lab for lab, *_ in FX))
        out.append("static const float art_fx[X_COUNT][4] = {%s};\n" % ", ".join("{%d,%d,%d,%d}" % place[lab + "_CUT"] for lab, *_ in FX))

    out.append("#define ART_BYTES %d" % len(blob))
    open(os.path.join(HERE, "..", "art.h"), "w").write("\n".join(out) + "\n"); open(os.path.join(HERE, "..", "art.bin"), "wb").write(blob)
    report.append("art.bin: %d bytes" % len(blob))
    print("\n".join(report)); open(os.path.join(OUT, "report.txt"), "w").write("\n".join(report) + "\n")


if __name__ == "__main__":
    main()
