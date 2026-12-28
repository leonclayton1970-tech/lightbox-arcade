#!/usr/bin/python3 -I
"""dacsheet.py DIR OUT.png : draw every sound dactest wrote in DIR as a picture of pitch against time (a spectrogram),
one panel a sound, so sounds can be checked by eye: is each one moving, are they different from each other, how long."""
import sys, glob, os, numpy as np
from PIL import Image, ImageDraw
d, out = sys.argv[1], sys.argv[2]; files = sorted(glob.glob(d + '/*.f32')); PW, PH = 300, 150; cols = 6; rows = (len(files) + cols - 1) // cols
sheet = Image.new('RGB', (cols * PW, rows * (PH + 16)), (0, 0, 0)); dr = ImageDraw.Draw(sheet)
for n, f in enumerate(files):
    x = np.fromfile(f, dtype=np.float32); N, hop = 1024, 128
    if len(x) < N: x = np.pad(x, (0, N - len(x)))
    fr = np.array([x[i:i + N] * np.hanning(N) for i in range(0, len(x) - N + 1, hop)]); S = np.abs(np.fft.rfft(fr, axis=1))[:, :372]   # to 16 kHz
    S = 20 * np.log10(S + 1e-6); S = np.clip((S + 30) / 70, 0, 1)                                 # 70 dB of range
    img = Image.fromarray((S.T[::-1] * 255).astype(np.uint8)).resize((min(PW, max(8, int(len(x) / 44100 * 150))), PH))       # 150 pixels a second
    ox, oy = (n % cols) * PW, (n // cols) * (PH + 16); sheet.paste(Image.merge('RGB', (img, img, img.point(lambda v: v // 2))), (ox, oy + 16))
    dr.text((ox + 3, oy + 2), f"{os.path.basename(f)[:-4]}  {len(x) * 1000 // 44100} ms  peak {np.abs(x).max():.2f} rms {np.sqrt((x * x).mean()):.2f}", fill=(200, 230, 200))
sheet.save(out); print(out, sheet.size)
