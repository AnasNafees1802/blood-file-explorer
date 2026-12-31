"""Works the real program through every tool and checks the result on disk.

Usage: run.py [GROUP...]     Groups: tools copy keys stress. Default: all, at the same time.
Everything happens in new temporary folders, removed at the end. "pip install pypdf" lets it also
check the PDFs with a second reader.
"""
import hashlib, os, shutil, subprocess, sys, tempfile, time, zipfile
from window import *

HERE = os.path.dirname(os.path.abspath(__file__))


def tree(top):
    """Every file under `top` with a fingerprint of its contents."""
    return {os.path.relpath(os.path.join(d, f), top).replace("\\", "/"): hashlib.md5(open(os.path.join(d, f), "rb").read()).hexdigest() for d, _, fs in os.walk(top) for f in fs}


class Test:
    def __init__(self, group):
        self.group, self.good, self.bad = group, 0, 0
        self.top = tempfile.mkdtemp(prefix="bfe-test-"); self.at = os.path.join(self.top, "files")
        subprocess.run([sys.executable, os.path.join(HERE, "sample.py"), self.at], check=True)

    def has(self, name): return os.path.exists(os.path.join(self.at, name))

    def check(self, name, test, wait=10):
        """Passes when `test` comes true in time."""
        end = time.time() + wait; ok = False
        while not ok and time.time() < end:
            try: ok = test()
            except (OSError, zipfile.BadZipFile): pass
            if not ok: time.sleep(.05)
        self.good += bool(ok); self.bad += not ok
        print("ok  " if ok else "FAIL", self.group + ":", name, flush=True); time.sleep(.6)


def tools(t, a):
    P, has, check = t.at, t.has, t.check; base = tree(P)
    a.only("IMG_1.png"); a.do("fit pictures"); a.key(ENTER); check("picture fits under 50 KB", lambda: 0 < os.path.getsize(f"{P}/IMG_1 - 50 KB.jpg") <= 50 * 1024)
    a.do("undo"); check("undo removes the copy", lambda: not has("IMG_1 - 50 KB.jpg"))
    a.all_with("IMG_"); a.do("make one pdf"); check("12 pictures into a PDF", lambda: has("IMG_1.pdf"))
    a.only("IMG_2.png"); a.do("make one pdf"); check("one picture into a PDF", lambda: has("IMG_2.pdf"))
    a.all_with(".pdf"); a.do("join pdfs"); check("two PDFs into one", lambda: has("IMG_1 joined.pdf"))
    try:
        import pypdf
        for f, n in (("IMG_1.pdf", 12), ("IMG_2.pdf", 1), ("IMG_1 joined.pdf", 13)): check(f"another reader finds {n} pages in {f}", lambda: len(pypdf.PdfReader(f"{P}/{f}", strict=True).pages) == n)
    except ImportError: print("     pypdf is not installed, so the PDFs were not read back")
    a.only("IMG_3.png"); a.do("convert pictures to jpg"); check("convert to JPG", lambda: open(f"{P}/IMG_3.jpg", "rb").read(2) == b"\xff\xd8")
    a.all_with(".png"); a.do("rename together"); a.type("Trip ##"); a.key(ENTER); check("rename 12 together", lambda: tree(P).get("Trip 01.png") == base["IMG_1.png"] and has("Trip 12.png") and not has("IMG_12.png"))
    a.do("undo"); check("undo the renames", lambda: has("IMG_12.png") and not has("Trip 01.png"))
    a.only("notes"); a.do("move to the recycle"); check("delete", lambda: not has("notes.txt"))
    a.do("undo"); check("undo the delete", lambda: tree(P).get("notes.txt") == base["notes.txt"])
    a.only("Holiday"); a.do("move to the recycle"); check("delete a folder", lambda: not has("Holiday"))
    a.do("undo"); check("undo it, contents and all", lambda: tree(P).get("Holiday/old/beach copy.png") == base["Holiday/old/beach copy.png"])
    a.only("Projects"); a.do("move to the recycle"); a.do("undo"); check("undo pressed too soon still takes back the latest change", lambda: has("Projects/readme.md") and has("Holiday")); t.check("and nothing else", lambda: tree(P).get("notes.txt") == base["notes.txt"])
    a.key(ESC, 3); a.do("new folder"); check("new folder", lambda: has("New folder"))
    a.key(F2); a.type("Bills"); a.key(ENTER); check("rename in place", lambda: has("Bills") and not has("New folder"))
    a.only("Invoices"); a.do("zip"); check("zip", lambda: sum(n.endswith(".txt") for n in zipfile.ZipFile(f"{P}/Invoices.zip").namelist()) == 40)
    a.only("Invoices.zip"); a.do("unzip"); check("unzip beside what is there", lambda: len(os.listdir(f"{P}/Invoices (2)/Invoices")) == 40)
    a.key(ESC, 3); now = tree(P); a.do("tidy up"); a.key(ENTER); check("tidy up", lambda: has("Pictures/IMG_1.png") and has("PDFs/IMG_1.pdf") and has("Documents/notes.txt"))
    a.do("undo"); check("undo the tidying, leaving no empty folders", lambda: tree(P) == now and not has("Pictures") and not has("PDFs"))
    for size in (60000, 65536, 65537, 3000000):  # the same but for their last byte
        for end in b"xy": open(f"{P}/twin {size} {chr(end)}.bin", "wb").write(b"." * (size - 1) + bytes([end]))
    now = tree(P); time.sleep(.6)
    a.key(ESC, 3); a.do("find duplicate"); time.sleep(1.5); a.do("move to the recycle")
    check("one of each duplicate is left", lambda: all(list(tree(P).values()).count(base[f]) == 1 for f in ("IMG_1.png", "IMG_2.png")) and has("IMG_1.png"))
    check("files that differ in one byte are left alone", lambda: sum(f.startswith("twin") for f in os.listdir(P)) == 8)
    a.do("undo"); check("undo that too", lambda: tree(P) == now)


def copy(t, a):
    P, check = t.at, t.check; to = os.path.join(t.top, "to"); os.makedirs(to + "/in")
    os.makedirs(f"{P}/Taxes 2026/empty/deep"); open(f"{P}/big.bin", "wb").write(os.urandom(30 << 20)); os.utime(f"{P}/big.bin", (1.6e9, 1.6e9)); time.sleep(.8)
    base = tree(P); a.key(ESC, 3); a.do("select everything"); a.do("put on the shelf"); a.go(to)
    a.do("copy the shelf"); check("copy everything, contents equal", lambda: tree(to) == base, 15)
    check("empty folders and dates are kept", lambda: os.path.isdir(f"{to}/Taxes 2026/empty/deep") and abs(os.path.getmtime(f"{to}/big.bin") - 1.6e9) < 3)
    a.do("undo"); check("undo the copy", lambda: os.listdir(to) == ["in"], 15); check("the originals are untouched", lambda: tree(P) == base)
    open(f"{to}/notes.txt", "w").write("mine"); time.sleep(.6); a.go(P); a.do("empty the shelf"); a.only("notes"); a.do("put on the shelf"); a.go(to); a.do("copy the shelf")
    check("Windows asks before replacing a file", lambda: a.dialogs() and open(f"{to}/notes.txt").read() == "mine"); a.dismiss()
    a.do("empty the shelf"); a.go(P); a.only("Invoices"); a.do("put on the shelf"); a.go(to); a.do("move the shelf")
    check("move a folder", lambda: len(os.listdir(f"{to}/Invoices")) == 40 and not t.has("Invoices"))
    a.do("undo"); check("undo the move", lambda: t.has("Invoices") and not os.path.exists(f"{to}/Invoices"))
    a.go(P); a.do("empty the shelf"); a.only("Holiday"); a.do("put on the shelf"); a.go(P + "\\Holiday"); a.do("copy the shelf"); time.sleep(1.5)
    check("a folder is not copied into itself", lambda: not t.has("Holiday/Holiday/Holiday")); a.dismiss()


def keys(t, a):
    P, has, check = t.at, t.has, t.check
    def named(x): b = C.create_unicode_buffer(300); user.GetWindowTextW(a.w, b, 300); return b.value.startswith(x)
    a.chord("F", CTRL); a.type("beach"); check("Ctrl+F searches", lambda: named("Search: beach")); a.key(ESC); a.key(BACK)
    a.only("budget"); a.chord("B", CTRL); a.only("Taxes"); a.key(ENTER, 2); time.sleep(.6); a.do("move the shelf")
    check("the shelf moves a file here", lambda: has("Taxes 2026/budget.csv") and not has("budget.csv"))
    a.chord("Z", CTRL); check("Ctrl+Z puts it back", lambda: has("budget.csv")); a.chord(LEFT, ALT); check("Alt+Left goes back", lambda: named("files"))
    a.chord("T", CTRL); check("Ctrl+T opens a tab", lambda: named("Home")); a.chord("W", CTRL); check("Ctrl+W closes it", lambda: named("files"))
    a.chord("D", CTRL); a.chord("G", CTRL); a.key(TAB); a.chord("D", CTRL); a.chord("G", CTRL)
    a.chord("L", CTRL); a.type(P + r"\Invoices\invoice 7.txt"); a.key(ENTER); check("a typed path opens its folder", lambda: named("Invoices"))
    a.key(F2); a.type("seventh"); a.key(ENTER); check("with the file chosen", lambda: any(f.startswith("seventh") for f in os.listdir(f"{P}/Invoices")))


def stress(t, a):
    """Hundreds of quick actions, none of which change files, while files come and go underneath."""
    import random, threading
    P = t.at; r = random.Random(5); stop = threading.Event(); os.makedirs(f"{P}/busy")
    for i in range(3000): open(f"{P}/busy/{i}.txt", "w").close()
    def churn():
        n = 0
        while not stop.wait(.004):
            n += 1; f = f"{P}/busy/new {n % 50}.txt"
            try: os.remove(f) if os.path.exists(f) else open(f, "w").close()
            except OSError: pass
    def handles(): h = kernel.OpenProcess(0x400, False, a.p.pid); n = user.GetGuiResources(W.HANDLE(h), 0); kernel.CloseHandle(W.HANDLE(h)); return n
    def post(m, w=0): user.PostMessageW(a.w, m, w, 0)
    def fold(): a.chord("L", CTRL); a.type(P + r.choice(["", r"\busy", r"\Invoices", r"\Holiday\old"])); a.key(ENTER)
    def resize(): user.SetWindowPos(W.HWND(a.w), None, 0, 0, r.randint(300, 1500), r.randint(200, 900), 0x16)
    def scroll(): [user.PostMessageW(a.w, 0x20A, (r.choice([-120, 120, -1200]) & 0xFFFF) << 16, 0) for _ in range(20)]
    def move(): [post(0x100, r.choice([33, 34, 35, 36, 38, 40])) for _ in range(30)]
    def words(): a.type(r.choice(["1", "new", "zz", "2 3"])); a.key(ESC, 2)
    def tabs(): a.chord("T", CTRL); fold(); a.chord("T", CTRL); a.chord("W", CTRL); a.chord("W", CTRL)  # closing the last one would close the app
    acts = [fold, fold, resize, scroll, move, words, tabs, lambda: a.chord("D", CTRL), lambda: a.chord("G", CTRL), lambda: a.key(TAB), lambda: a.chord("A", CTRL)]
    churner = threading.Thread(target=churn); churner.start(); fold(); time.sleep(1); before = handles(); done = 0; end = time.time() + 45
    try:
        while time.time() < end and a.p.poll() is None: r.choice(acts)(); done += 1
    finally: stop.set(); churner.join()
    t.check(f"alive after {done} actions", lambda: a.p.poll() is None); after = handles()
    t.check(f"no leaked drawing handles ({before} before, {after} after)", lambda: 0 < after < before + 100)
    a.key(ESC, 3); a.chord("L", CTRL); a.type(P); a.key(ENTER); b = C.create_unicode_buffer(300)
    t.check("still answers", lambda: user.GetWindowTextW(a.w, b, 300) and b.value.startswith("files"))


GROUPS = {"tools": tools, "copy": copy, "keys": keys, "stress": stress}
if __name__ == "__main__":
    names = sys.argv[1:] or list(GROUPS)
    if len(names) > 1: sys.exit(max(p.wait() for p in [subprocess.Popen([sys.executable, __file__, n]) for n in names]))
    t = Test(names[0]); a = App(t.at, home=os.path.join(t.top, "home"))
    try: GROUPS[names[0]](t, a)
    finally: end = a.close(); shutil.rmtree(t.top, ignore_errors=True)
    t.check("closes cleanly", lambda: end == 0, 0.1)
    print(f"{t.group}: {t.good} passed, {t.bad} failed"); sys.exit(t.bad > 0)
