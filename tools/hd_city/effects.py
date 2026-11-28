"""HD bullet impacts (a ricochet), drawn: sprites 729-733 (16 x 4 .. 16 x 11, the game's sequence) made at 4x in the
same size and place (the game's anchors keep them where the bullet hits):
    effects.py HDDIR SPRITEDIR -> HDDIR/sprites/NNNN.png
Sparks only (no flash, no core): bright streaks flying up and out from the hit, falling a little and cooling from
white-yellow to orange as they go.  The game draws them shining themselves (no light round them: render.c)."""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
HD, SRC = sys.argv[1], sys.argv[2]
S, Z = 4, 4                       # 4x; drawn Z times larger again, then made smaller (smooth)
FRAMES = {729: 0.05, 730: 0.28, 731: 0.5, 732: 0.74, 733: 1.0}   # how far through the impact
rng = np.random.default_rng(7)
# the sparks: fanning up and out from the hit (screen angles, up is -pi/2), fast
SPARKS = [(-np.pi / 2 + rng.uniform(-1.35, 1.35), rng.uniform(0.55, 1.0), rng.uniform(0.6, 1.0)) for _ in range(8)]  # angle, speed, size


def hot(t):
    """a spark's colour as it cools: white, yellow, orange"""
    stops = [(0.0, (255, 255, 235)), (0.35, (255, 232, 130)), (0.7, (255, 170, 60)), (1.0, (255, 120, 30))]
    for (a, ca), (b, cb) in zip(stops, stops[1:]):
        if t <= b:
            f = (t - a) / (b - a)
            return tuple(int(ca[k] + (cb[k] - ca[k]) * f) for k in range(3))
    return stops[-1][1]


os.makedirs(os.path.join(HD, 'sprites'), exist_ok=True)
for sid, t in FRAMES.items():
    w, h = Image.open(os.path.join(SRC, '%04d.png' % sid)).size
    W, H = w * S * Z, h * S * Z
    cx, cy = W / 2, H * 0.55                       # where the bullet hits (the game's sprite's middle, a little low)
    lines = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(lines)
    unit = W * 0.36                                # how far the sparks fly
    for ang, speed, size in SPARKS:
        if t >= 0.95 and size < 0.8:
            continue                               # the last: a few
        dist = unit * speed * min(1, (t + 0.15) / 0.75)          # straight out, fast
        x = cx + np.cos(ang) * dist
        y = cy + np.sin(ang) * dist * 0.75 + unit * 0.5 * t * t  # falling as they go
        trail = dist * 0.75 * (1 - 0.45 * t) + 1.5 * Z           # a streak behind each, shortening
        tx, ty = x - np.cos(ang) * trail, y - np.sin(ang) * trail * 0.75
        heat = min(1, t * 0.9 + (1 - speed) * 0.25)
        d.line((tx, ty, x, y), fill=hot(min(1, heat + 0.15)) + (255,), width=max(2, int(Z * 0.8 * size)))
        rr = Z * 0.6 * size                        # its hot head
        d.ellipse((x - rr, y - rr, x + rr, y + rr), fill=hot(heat * 0.5) + (255,))
    out = lines.filter(ImageFilter.GaussianBlur(Z * 0.3))
    out = out.resize((w * S, h * S), Image.LANCZOS)
    a = np.asarray(out).astype(np.float32)
    a[..., 3] = np.where(a[..., 3] < 110, 0, 255)    # the game's images: opaque or not
    Image.fromarray(a.astype(np.uint8), 'RGBA').save(os.path.join(HD, 'sprites', '%04d.png' % sid))
    print('impact', sid, w, h)
