"""Draw the CydiaTLS icon (needs Pillow). Usage: python assets/make-icon.py"""
import os
from PIL import Image, ImageDraw, ImageFilter
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
N = 1024
def mask(f):
    m = Image.new("L", (N, N), 0); f(ImageDraw.Draw(m)); return m
def grad(top, bottom):
    g = Image.new("RGB", (1, N))
    for y in range(N): g.putpixel((0, y), tuple(round(a + (b - a) * y / (N - 1)) for a, b in zip(top, bottom)))
    return g.resize((N, N))
tile = mask(lambda d: d.rounded_rectangle((0, 0, N - 1, N - 1), 184, fill=255))
img = grad((38, 178, 160), (10, 72, 110))
# glossy top, in the style of early iOS icons
img = Image.composite(Image.blend(img, Image.new("RGB", (N, N), "white"), .20), img, mask(lambda d: d.ellipse((-330, -760, N + 330, 440), fill=255)))
def lock(d, dy=0):
    d.arc((322, 170 + dy, 702, 550 + dy), 180, 360, fill=255, width=84)
    d.rectangle((322, 358 + dy, 405, 500 + dy), fill=255); d.rectangle((619, 358 + dy, 702, 500 + dy), fill=255)
    d.rounded_rectangle((232, 462 + dy, 792, 846 + dy), 76, fill=255)
shadow = mask(lambda d: lock(d, 22)).filter(ImageFilter.GaussianBlur(22)).point(lambda v: v * 45 // 100)
img = Image.composite(Image.new("RGB", (N, N), (0, 25, 45)), img, shadow)
img = Image.composite(grad((255, 255, 255), (214, 232, 236)), img, mask(lock))
# down arrow in place of a keyhole: packages arriving over a secure link
arrow = mask(lambda d: (d.rounded_rectangle((474, 530, 550, 690), 12, fill=255), d.polygon([(392, 654), (632, 654), (512, 784)], fill=255)))
img = Image.composite(Image.new("RGB", (N, N), (12, 92, 122)), img, arrow)
img.putalpha(tile)
save = lambda size, path: img.resize((size, size), Image.LANCZOS).save(path, optimize=True)
save(512, "assets/icon.png"); save(60, "layout/Library/CydiaTLS/icon.png"); save(60, "assets/CydiaIcon.png")
