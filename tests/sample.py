"""Fills a new folder with made-up files to try things on. Usage: sample.py FOLDER"""
import os, random, struct, zlib, math, shutil, sys, time
r = sys.argv[1]; os.makedirs(r); random.seed(1)
def png(path, w, h, f):
    rows = b"".join(b"\0" + b"".join(bytes(f(x / w, y / h)) for x in range(w)) for y in range(h))
    ch = lambda t, x: struct.pack(">I", len(x)) + t + x + struct.pack(">I", zlib.crc32(t + x))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(rows, 1)) + ch(b"IEND", b""))
for i in range(1, 13):
    a, b, c = random.random() * 6, random.random() * 6, random.random() * 6
    png(f"{r}/IMG_{i}.png", 640, 420, lambda x, y: [int(127 + 110 * math.sin(a + 5 * x * y + k * 2 + b * y) * math.cos(c + 3 * x)) ^ random.getrandbits(3) for k in range(3)])
for n in ("Invoices", "Taxes 2026", "Holiday", "Projects"): os.makedirs(f"{r}/{n}")
for i in range(40): open(f"{r}/Invoices/invoice {i + 1}.txt", "w").write(f"Invoice {i + 1}\nTotal: {i * 137} rupees\n" * 50)
open(f"{r}/Projects/readme.md", "w").write("# Plan\nWrite the thing.\n"); open(f"{r}/notes.txt", "w").write("Buy milk\nCall the bank about the loan\nRenew passport before March\n")
open(f"{r}/budget.csv", "w").write("month,rent,food\nJan,12000,8000\nFeb,12000,7500\n"); open(f"{r}/café receipts.txt", "w", encoding="utf-8").write("Two coffees, 4.50 €\n")
os.makedirs(f"{r}/Holiday/old"); shutil.copy(f"{r}/IMG_1.png", f"{r}/Holiday/beach.png"); shutil.copy(f"{r}/IMG_1.png", f"{r}/Holiday/old/beach copy.png"); shutil.copy(f"{r}/IMG_2.png", f"{r}/Holiday/hill.png")
