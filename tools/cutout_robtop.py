"""Cuts the white background out of the RobTop drawing (flood fill from the
edges, so whites inside the face stay) and saves resources/robtop.png."""
import sys
from collections import deque
from PIL import Image, ImageFilter

src, dst = sys.argv[1], sys.argv[2]
im = Image.open(src).convert("RGBA")
w, h = im.size
px = im.load()

def whiteish(p):
    # white paper, or already transparent
    return p[3] < 40 or (p[0] > 225 and p[1] > 225 and p[2] > 225)

bg = bytearray(w * h)
q = deque()
for x in range(w):
    q.append((x, 0)); q.append((x, h - 1))
for y in range(h):
    q.append((0, y)); q.append((w - 1, y))
while q:
    x, y = q.popleft()
    if x < 0 or y < 0 or x >= w or y >= h or bg[y * w + x] or not whiteish(px[x, y]):
        continue
    bg[y * w + x] = 1
    q.extend(((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)))

mask = im.getchannel("A")  # keep any transparency the image already had
mp = mask.load()
for y in range(h):
    for x in range(w):
        if bg[y * w + x]:
            mp[x, y] = 0
# soften the cut edge a little
mask = mask.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.GaussianBlur(0.8))
im.putalpha(mask)
im = im.crop(im.getbbox())
im.thumbnail((300, 300), Image.LANCZOS)
im.save(dst)
print(im.size)
