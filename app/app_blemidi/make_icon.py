"""Generate main/assets/images/icon_blemidi.pam (200x200 RGB): dark navy disc, cyan ring + bluetooth rune,
pink MIDI note — same family as icon_bpm."""
import math
from pathlib import Path

S = 4                      # supersample
W = 200 * S
H = 200 * S
BG = (7, 11, 20)
CYAN = (56, 189, 248)
PINK = (244, 114, 182)
WHITE = (241, 245, 255)

px = bytearray(W * H * 3)


def setpx(x, y, c):
    if 0 <= x < W and 0 <= y < H:
        i = (y * W + x) * 3
        px[i] = c[0]; px[i + 1] = c[1]; px[i + 2] = c[2]


def disc(cx, cy, r, c):
    for y in range(int(cy - r), int(cy + r) + 1):
        for x in range(int(cx - r), int(cx + r) + 1):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                setpx(x, y, c)


def ring(cx, cy, r, w, c):
    ro = r + w / 2
    ri = r - w / 2
    for y in range(int(cy - ro), int(cy + ro) + 1):
        for x in range(int(cx - ro), int(cx + ro) + 1):
            d = (x - cx) ** 2 + (y - cy) ** 2
            if ri * ri <= d <= ro * ro:
                setpx(x, y, c)


def thick_line(x0, y0, x1, y1, w, c, cap=True):
    dx, dy = x1 - x0, y1 - y0
    L2 = dx * dx + dy * dy
    r = w / 2
    for y in range(int(min(y0, y1) - r - 2), int(max(y0, y1) + r + 2) + 1):
        for x in range(int(min(x0, x1) - r - 2), int(max(x0, x1) + r + 2) + 1):
            t = 0.0 if L2 == 0 else max(0.0, min(1.0, ((x - x0) * dx + (y - y0) * dy) / L2))
            px_, py_ = x0 + t * dx, y0 + t * dy
            if (x - px_) ** 2 + (y - py_) ** 2 <= r * r:
                setpx(x, y, c)
    if cap:
        disc(x0, y0, r, c)
        disc(x1, y1, r, c)


# background (full dark navy, rounded-square look comes from the disc)
disc(100 * S, 100 * S, 104 * S, BG)
ring(100 * S, 100 * S, 92 * S, 5 * S, CYAN)

# bluetooth rune: vertical stroke + two right-pointing triangles, centred left of the ring centre
cx = 92 * S
top, bot = 44 * S, 156 * S            # vertical extent
hw = 40 * S                            # half width of the rune
mid = (top + bot) // 2
r1y = top + (bot - top) // 4
r2y = top + 3 * (bot - top) // 4
LW = 9 * S
thick_line(cx, top, cx, bot, LW, WHITE)
thick_line(cx, top, cx + hw, r1y, LW, WHITE)
thick_line(cx + hw, r1y, cx - hw, r2y, LW, WHITE)
thick_line(cx - hw, r2y, cx, bot, LW, WHITE)

# pink quaver note, upper right, overlapping the ring
hx, hy = 150 * S, 140 * S
rx, ry = 11 * S, 8 * S
for y in range(int(hy - ry), int(hy + ry) + 1):
    for x in range(int(hx - rx), int(hx + rx) + 1):
        if ((x - hx) / rx) ** 2 + ((y - hy) / ry) ** 2 <= 1.0:
            setpx(x, y, PINK)
sx = hx + 8 * S
thick_line(sx, hy - 4 * S, sx, 62 * S, 5 * S, PINK)
thick_line(sx, 62 * S, sx + 20 * S, 74 * S, 5 * S, PINK)

# downsample (box filter) to 200x200 RGB
out = bytearray(200 * 200 * 3)
for oy in range(200):
    for ox in range(200):
        r = g = b = 0
        for dy in range(S):
            for dx in range(S):
                i = ((oy * S + dy) * W + (ox * S + dx)) * 3
                r += px[i]; g += px[i + 1]; b += px[i + 2]
        n = S * S
        j = (oy * 200 + ox) * 3
        out[j] = r // n; out[j + 1] = g // n; out[j + 2] = b // n

pam = b"P7\nWIDTH 200\nHEIGHT 200\nDEPTH 3\nMAXVAL 255\nTUPLTYPE RGB\nENDHDR\n" + bytes(out)
dst = Path(__file__).resolve().parents[2] / "assets" / "images" / "icon_blemidi.pam"
dst.write_bytes(pam)
print("wrote", dst, len(pam))
