"""Draws the release picture as a black/white mask: release/art.png.

The video alternates between the mask and its exact inverse, so anything drawn
here fuses to one flat colour. What keeps it *looking* flat is that every area is
locally half black, half white, at a fine scale. So nothing is a solid fill:
  background, eye sockets, mouth  pixel grid (random cells)
  face, teeth                     contour lines, evenly spaced from the features
  text                            thin letters with a dark and a light outline
"""
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import distance_transform_edt, gaussian_filter

N = 960         # output size
SS = 3          # supersampling
CELL = 8        # background cell
NOFACE_CELL = int(sys.argv[1]) if len(sys.argv) > 1 else 8  # 8 or 16 survive video compression best
PERIOD = 18     # contour spacing: one black + one white line
TEXT = "LIZ-LOVELACE.COM"
FONT = "/usr/share/fonts/truetype/lato/Lato-Heavy.ttf"
W = N * SS


def spline(pts, n=24):
    """Closed Catmull-Rom curve through pts."""
    p = np.array(pts, float)
    out = []
    for i in range(len(p)):
        a, b, c, d = p[i - 1], p[i], p[(i + 1) % len(p)], p[(i + 2) % len(p)]
        for t in np.linspace(0, 1, n, endpoint=False):
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t**2
                              + (3 * b - a - 3 * c + d) * t**3))
    return np.array(out)


def fill(*polys):
    im = Image.new("1", (W, W))
    dr = ImageDraw.Draw(im)
    for q in polys:
        dr.polygon([(x * SS, y * SS) for x, y in q], fill=1)
    return np.array(im)


def mirror(pts):
    return [(N - x, y) for x, y in pts]


def sdf(m):
    """Signed distance in output pixels, positive outside the shape."""
    return (distance_transform_edt(~m) - distance_transform_edt(m)) / SS


def lines(d):
    """Evenly spaced lines along the level sets of d."""
    return np.mod(d / PERIOD, 1.0) < 0.5


# ---- shapes (pixel coordinates in the 960 square, y down) ----------------

head_half = [(480, 18), (600, 28), (708, 84), (778, 180), (796, 290), (776, 385), (790, 470),
             (776, 560), (742, 650), (676, 732), (584, 786)]
head = fill(spline(head_half + [(480, 800)] + mirror(head_half[1:])[::-1]))

# Angry sockets: low at the nose, sweeping up and out.
eye_pts = [(432, 418), (395, 340), (320, 282), (226, 246), (222, 330), (262, 408), (336, 448), (400, 446)]
eye_l, eye_r = spline(eye_pts), spline(mirror(eye_pts))
eyes = fill(eye_l, eye_r)
pupil_l, pupil_r = (334, 366), (N - 334, 366)

nose_pts = [(472, 448), (452, 486), (428, 530), (446, 546), (472, 526)]
nose = fill(nose_pts, mirror(nose_pts))

# Wide grin, with interlocking fangs.
MX, MW = 480, 218
arch = lambda x: np.clip(1 - ((x - MX) / MW) ** 2, 0, 1)
top = lambda x: 560 + 62 * arch(x)
bot = lambda x: 560 + 186 * arch(x) ** 0.75
xs = np.linspace(MX - MW, MX + MW, 200)
mouth = fill([(x, top(x)) for x in xs] + [(x, bot(x)) for x in xs[::-1]])
edges = np.linspace(MX - MW + 22, MX + MW - 22, 8)
half = (edges[1] - edges[0]) / 2
teeth_polys = []
for m in edges[:-1] + half:  # upper
    teeth_polys.append([(m - half + 3, top(m - half) - 2), (m + half - 3, top(m + half) - 2),
                        (m, top(m) + 0.74 * (bot(m) - top(m)))])
for m in edges[1:-1]:        # lower
    teeth_polys.append([(m - half + 3, bot(m - half) + 2), (m + half - 3, bot(m + half) + 2),
                        (m, bot(m) - 0.66 * (bot(m) - top(m)))])
teeth = fill(*teeth_polys) & mouth

yy, xx = (np.mgrid[0:W, 0:W] + 0.5) / SS

# ---- compose --------------------------------------------------------------

QUADS = np.array([[1, 1, 0, 0], [0, 0, 1, 1], [1, 0, 1, 0], [0, 1, 0, 1], [1, 0, 0, 1], [0, 1, 1, 0]], bool)


def noise(size):
    """Random cells, `size` supersampled pixels wide, covering the picture.

    Exactly two of every 2x2 cells are lit, so the noise has no clumps.
    """
    n = -(-W // size // 2)
    q = QUADS[np.random.default_rng(13).integers(0, 6, (n, n))]
    cells = q.reshape(n, n, 2, 2).transpose(0, 2, 1, 3).reshape(2 * n, 2 * n)
    return np.kron(cells, np.ones((size, size), bool))[:W, :W]


art = noise(CELL * SS)
# The version without the face. Its cell size is in pixels of the 720 px video.
plain = noise(NOFACE_CELL * W // 720)

holes = eyes | nose | mouth
skin = np.minimum(sdf(holes), -sdf(head))
art = np.where(head & ~holes, lines(skin), art)
d = sdf(teeth)
art = np.where(mouth & (d < 7), d < 0, art)          # white teeth with a dark outline
art = np.where(d < -9, False, art)                   # and a dark core where they are wide
for px, py in (pupil_l, pupil_r):
    r = np.hypot(xx - px, yy - py)
    art = np.where(r < 2 * PERIOD, lines(r), art)

# Text: solid letters, then a dark ring and a light ring to lift them off the noise.
size = 10
while ImageFont.truetype(FONT, size + 1).getlength(TEXT) < 850:
    size += 1
im = Image.new("L", (W, W))
ImageDraw.Draw(im).text((W / 2, 916 * SS), TEXT, 255, ImageFont.truetype(FONT, size * SS), anchor="ms")
letters = np.array(im) > 127
d = sdf(letters)
art, plain = (np.where(d < 15, letters | (d >= 8), a) for a in (art, plain))

def at_size(n, art=art):
    """Coverage at n x n; the supersampled width must be a multiple of n."""
    k = W // n
    return (art.reshape(n, k, n, k).mean((1, 3)) * 255).round().astype(np.uint8)


Image.fromarray(at_size(960)).save("art.png")
Image.fromarray(at_size(720)).save("art-720.png")  # for the video; cells are 6 px
Image.fromarray(at_size(720, plain)).save("art-noface-720.png")
at_size(960).tofile("art.raw")                     # for embedding in the preview app
cover = at_size(960) / 255
b = gaussian_filter(cover, 16, mode="reflect")
# The same mask as bare bytes, for embedding in the preview app.
(cover * 255).round().astype(np.uint8).tofile("art.raw")
print(f"mean {cover.mean():.3f}; local mean (sigma 16px) {b.min():.2f}..{b.max():.2f}, font {size}px")
