"""Draws the app's icon, a drop of blood, into native/app.ico. Needs only Python itself."""
import math, struct, zlib, pathlib

def pixel(x, y):
    """Colour and cover of one point; x and y run from 0 to 1."""
    u, v = x * 2 - 1, y
    if v >= .56:
        t = (v - .66) / .32
        half = .64 * math.sqrt(1 - t * t) if abs(t) < 1 else 0
    else:
        t = (v - .02) / .54
        half = .608 * t ** 1.35 if t > 0 else 0
    if abs(u) >= half: return None
    shine = max(0, 1 - math.hypot((x - .36) * 1.6, y - .62) / .2) ** 1.5
    r, g, b = 226 - 90 * v, 44 - 26 * v, 56 - 28 * v
    return tuple(c + (255 - c) * .55 * shine for c in (r, g, b))

def image(n, k=4):
    rows = b""
    for j in range(n):
        rows += b"\0"
        for i in range(n):
            got = [p for a in range(k) for b in range(k) if (p := pixel((i + (a + .5) / k) / n, (j + (b + .5) / k) / n))]
            c = [round(sum(p[z] for p in got) / len(got)) for z in range(3)] if got else [0, 0, 0]
            rows += bytes(c + [round(255 * len(got) / k / k)])
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")

sizes = [16, 20, 24, 32, 48, 64, 128, 256]
pics = [image(n) for n in sizes]
at, head = 6 + 16 * len(sizes), struct.pack("<HHH", 0, 1, len(sizes))
for n, p in zip(sizes, pics):
    head += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(p), at)
    at += len(p)
root = pathlib.Path(__file__).resolve().parent.parent
(root / "native/app.ico").write_bytes(head + b"".join(pics))
