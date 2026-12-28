#!/usr/bin/env python3
"""sheet.py GAME OUT.png FRAME [FRAME ...] : pictures of a game playing itself at those frames, side by side.
K_MODE and K_ARG in the environment pick the mode; without them, the title. Needs the core built (make GAME) and Pillow.
Each picture is its own run of the bench host with K_SHOT set; the frames are kept in build/shots and written over."""
import os, subprocess, sys
from PIL import Image
here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
game, out, frames = sys.argv[1], sys.argv[2], sys.argv[3:]
shots = os.path.join(here, 'build', 'shots'); os.makedirs(shots, exist_ok=True)
cols = 2 if len(frames) > 1 else 1; rows = (len(frames) + cols - 1) // cols
im = Image.new('RGB', (960 * cols, 720 * rows))
for i, f in enumerate(frames):
    ppm = os.path.join(shots, '%s_%s.ppm' % (game, f))
    env = dict(os.environ, K_DEMO='1', K_LOG='/dev/null', K_SHOT='%s:%s' % (f, ppm))
    subprocess.run([os.path.join(here, 'build', 'lrbench'), os.path.join(here, 'build', game + '_libretro.so'), os.path.join(here, 'build', game + '.game'), '0', f],
                   env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
    im.paste(Image.open(ppm), ((i % cols) * 960, (i // cols) * 720))
im.save(out)
