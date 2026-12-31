"""Makes the benchmark folders in the folder given: `big` holds 100,000 empty files, `tree` holds
20,000 files of 0.2 to 12 KB in 1,000 folders, and `few` is a quarter of those. The same every time.
Usage: fixtures.py FOLDER"""
import os, random, shutil, sys, time
from concurrent.futures import ThreadPoolExecutor
R = os.path.abspath(sys.argv[1]); os.makedirs(R, exist_ok=True); random.seed(7); t = time.time()
words = "report invoice photo scan budget letter notes plan draft final summary list".split()
def flat(k):
    for i in range(k, 100000, 8): open(f"{R}/big/{words[i % 12]} {i:06}.txt", "wb").close()
def tree(k):
    r = random.Random(k)
    for i in range(k, 20000, 8):
        d = f"{R}/tree/d{i % 40}/s{i // 40 % 25}"; os.makedirs(d, exist_ok=True)
        open(f"{d}/{words[i % 12]} {i}.dat", "wb").write(r.randbytes(r.randint(200, 12000)))
if not os.path.exists(f"{R}/ok"):
    os.makedirs(f"{R}/big", exist_ok=True)
    with ThreadPoolExecutor(8) as p: list(p.map(flat, range(8))); list(p.map(tree, range(8)))
    for i in range(10): shutil.copytree(f"{R}/tree/d{i}", f"{R}/few/d{i}")
    open(f"{R}/ok", "w").close()
print(round(time.time() - t), "s", len(os.listdir(f"{R}/big")))
