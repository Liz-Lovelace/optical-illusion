"""Renders the video to post: release/optical-illusion-720.mp4.

Usage: python3 export.py [contrast %] [output.mp4] [mask.png]

MP4 only: a GIF can't run faster than 50 fps, so on a 60 Hz screen the two frames
get uneven time and don't cancel.
"""
import subprocess
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

CONTRAST = float(sys.argv[1]) / 100 if len(sys.argv) > 1 else 0.30  # 0.30 stays under the flash limit
OUT = sys.argv[2] if len(sys.argv) > 2 else "optical-illusion-720.mp4"
MASK = sys.argv[3] if len(sys.argv) > 3 else "art-720.png"
N, FPS = 720, 60
CARD, FADE_IN, HOLD, FADE_OUT = 3.5, 1.0, 15.0, 0.5  # seconds
LIT = np.array([0.60, 0.52, 1.00])  # violet, sRGB

mask = np.array(Image.open(MASK)).astype(float) / 255
fused = (1 + (1 - CONTRAST)) / 2  # linear brightness both frames average to


def frame(m, contrast):
    """m is 0..1 per pixel; every contrast averages to the same fused colour."""
    linear = fused + (m - 0.5) * contrast
    return (255 * LIT * linear[..., None] ** (1 / 2.2)).round().astype(np.uint8).tobytes()


def card():
    im = Image.frombytes("RGB", (N, N), frame(np.full((N, N), 0.5), 0))
    d = ImageDraw.Draw(im)
    font = lambda w, s: ImageFont.truetype(f"/usr/share/fonts/truetype/lato/Lato-{w}.ttf", s)
    ink = (20, 13, 46)
    d.text((N / 2, 270), "FLASHING PATTERN", ink, font("Black", 62), anchor="mm")
    d.multiline_text((N / 2, 405), "Don't watch if you have\nphotosensitive epilepsy\nor flicker makes you unwell.",
                     ink, font("Bold", 38), anchor="mm", align="center", spacing=12)
    return im.tobytes()


n_card, n_in, n_hold, n_out = (round(t * FPS) // 2 * 2 for t in (CARD, FADE_IN, HOLD, FADE_OUT))


def pattern():
    a, b = frame(mask, CONTRAST), frame(1 - mask, CONTRAST)
    for i in range(n_in + n_hold + n_out):
        # Change contrast only every second frame, so each pair still cancels.
        k = i // 2 * 2
        level = min(1, k / n_in, (n_in + n_hold + n_out - k) / n_out)
        if level == 1:
            yield b if i % 2 else a
        else:
            yield frame(1 - mask if i % 2 else mask, CONTRAST * level)


def write_mp4():
    ff = subprocess.Popen(
        ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{N}x{N}", "-r", str(FPS), "-i", "-",
         "-vf", "scale=out_color_matrix=bt709:out_range=tv:flags=accurate_rnd+full_chroma_int,format=yuv420p",
         "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv",
         # No B-frames: they get lower quality, which would unbalance the two frames.
         "-c:v", "libx264", "-profile:v", "high", "-preset", "slow", "-crf", "10", "-bf", "0", "-refs", "4", "-g", "120",
         "-movflags", "+faststart", "-an", OUT], stdin=subprocess.PIPE)
    still = card()
    for _ in range(n_card):
        ff.stdin.write(still)
    for f in pattern():
        ff.stdin.write(f)
    ff.stdin.close()
    sys.exit(ff.wait())


write_mp4()
