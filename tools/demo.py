"""Records docs/demo.gif from the real program and draws docs/banner.png.

Usage: demo.py FOLDER     FOLDER is one made by tests/sample.py; every change is undone again.
Needs Pillow.
"""
import os, shutil, sys, tempfile, time
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "..", "tests")); sys.dont_write_bytecode = True
from window import App, CTRL, ENTER, ESC

DOCS = os.path.join(HERE, "..", "docs"); WIDE = 1000
font = lambda size, bold=False: ImageFont.truetype("segoeuib.ttf" if bold else "segoeui.ttf", size)
top = sys.argv[1]; temp = tempfile.mkdtemp(); shots = []


def shot(says, seconds, wait=.35):
    f = os.path.join(temp, f"{len(shots)}.png"); a.photo(f, wait)
    im = Image.open(f).convert("RGB"); im = im.resize((WIDE, im.height * WIDE // im.width), Image.LANCZOS)
    out = Image.new("RGB", (WIDE, im.height + 52), (122, 12, 24)); out.paste(im, (0, 52))
    ImageDraw.Draw(out).text((WIDE // 2, 26), says, font=font(24, True), fill="white", anchor="mm"); shots.append((out, int(seconds * 1000)))


def undone(ready):
    end = time.time() + 8
    while not ready() and time.time() < end: time.sleep(.1)
    time.sleep(.6)


has = lambda n: os.path.exists(os.path.join(top, n))
a = App(top, home=os.path.join(temp, "home")); time.sleep(.6)
shot("Every folder shows its size", 1.8)
a.only("IMG_1.png"); a.do("fit pictures"); shot("Photo too big for a form? Type the limit", 1.8); a.key(ENTER); undone(lambda: has("IMG_1 - 50 KB.jpg"))
a.key(ESC, 3); shot("A copy that fits, made on your own PC", 2.2); a.do("undo"); undone(lambda: not has("IMG_1 - 50 KB.jpg"))
a.all_with(".png"); a.do("rename together"); shot("Rename 12 files together", 1); a.type("Trip ##"); shot("See every new name first", 2); a.key(ENTER); undone(lambda: has("Trip 12.png"))
a.key(ESC, 3); shot("Done", 1.4); a.do("undo"); undone(lambda: has("IMG_12.png")); shot("Ctrl+Z takes it back", 1.6)
a.all_with(".png"); a.do("make one pdf"); undone(lambda: has("IMG_1.pdf")); a.key(ESC, 3); shot("12 pictures into one PDF, no website", 2.2); a.do("undo"); undone(lambda: not has("IMG_1.pdf"))
a.key(ESC, 3); a.do("tidy up"); shot("Messy folder? See the plan", 1.8); a.key(ENTER); undone(lambda: has("Pictures/IMG_1.png")); shot("Tidy", 1.8); a.do("undo"); undone(lambda: has("IMG_1.png")); shot("And back again", 1.6)
a.close()

# One palette for every frame keeps the file small and the colours steady.
strip = Image.new("RGB", (WIDE, sum(f.height for f, _ in shots))); y = 0
for f, _ in shots: strip.paste(f, (0, y)); y += f.height
palette = strip.quantize(256, method=Image.Quantize.MEDIANCUT)
frames = [f.quantize(palette=palette, dither=Image.Dither.NONE) for f, _ in shots]
frames[0].save(os.path.join(DOCS, "demo.gif"), save_all=True, append_images=frames[1:], duration=[t for _, t in shots], loop=0, optimize=True)

W, H = 1280, 420; b = Image.new("RGB", (W, H)); d = ImageDraw.Draw(b)
for x in range(W): d.line((x, 0, x, H), fill=(18 + 92 * x // W, 7 + 3 * x // W, 10 + 12 * x // W))
logo = Image.open(os.path.join(DOCS, "logo.png")).resize((84, 84), Image.LANCZOS); b.paste(logo, (56, 62), logo)
d.text((56, 160), "Blood File Explorer", font=font(52, True), fill="white")
d.text((58, 236), "Fast file manager for Windows.", font=font(26), fill=(240, 205, 208))
d.text((58, 272), "Photos, PDFs and undo built in.", font=font(26), fill=(240, 205, 208))
d.text((58, 330), "1.4 MB  ·  one file  ·  written in Blood", font=font(21, True), fill=(255, 96, 108))
s = Image.open(os.path.join(DOCS, "folder.png")).convert("RGB"); s = s.resize((800, s.height * 800 // s.width), Image.LANCZOS)
d.rectangle((638, 49, 1440, 600), outline=(200, 40, 56), width=2); b.paste(s, (640, 51)); b.save(os.path.join(DOCS, "banner.png"))
shutil.rmtree(temp, ignore_errors=True)
print({f: os.path.getsize(os.path.join(DOCS, f)) // 1024 for f in ("demo.gif", "banner.png")}, "KB,", len(shots), "frames")
