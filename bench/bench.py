"""Times Blood File Explorer against Windows File Explorer on the same folders, taking turns.

Usage: bench.py FOLDER JOB [ROUNDS]     FOLDER is one made by fixtures.py
Jobs:  open    a folder with 40 folders in it, until every item is in the window
       big     a folder with 100,000 files, likewise
       find    one file by name among 125,000, from an open window until it is found
               (in a folder that Windows has not indexed)
       copy    5,000 small files, until the last one has arrived
       memory  what a window on the 100,000 files adds

Blood File Explorer is started from nothing each time. Windows File Explorer is always running, so
it only has to open a window: that favours Explorer. Needs pywin32 and psutil. Only windows this
script opened are closed. Results are added to results.jsonl in FOLDER.
"""
import ctypes, json, os, shutil, statistics, subprocess, sys, time
import psutil, pythoncom, win32com.client, win32gui, win32process
from win32com.shell import shell

HERE = os.path.dirname(os.path.abspath(__file__))
EXE = os.path.join(HERE, "..", "Blood File Explorer.exe")
ROOT = os.path.abspath(sys.argv[1]); JOB = sys.argv[2]; ROUNDS = int(sys.argv[3]) if len(sys.argv) > 3 else 5
BIG, TREE, FEW = (os.path.join(ROOT, d) for d in ("big", "tree", "few"))
LIMIT = 200  # seconds before giving up on one run
windows = win32com.client.Dispatch("Shell.Application")


def count(top):
    n, left = 0, [top]
    while left:
        try:
            for e in os.scandir(left.pop()):
                if e.is_dir(): left.append(e.path)
                else: n += 1
        except OSError: pass
    return n


class Blood:
    name = "Blood File Explorer"

    def __init__(self, path):
        env = dict(os.environ, BFE_HOME=os.path.join(ROOT, "home"))
        shutil.rmtree(env["BFE_HOME"], ignore_errors=True)
        self.start = time.perf_counter()
        self.p = subprocess.Popen([EXE, path], env=env)
        self.w = 0
        while not self.w and time.perf_counter() - self.start < 20:
            def each(w, _):
                if win32gui.GetClassName(w) == "BloodFileExplorer" and win32process.GetWindowThreadProcessId(w)[1] == self.p.pid and win32gui.IsWindowVisible(w): self.w = w
            win32gui.EnumWindows(each, None)

    def full(self, items, title):
        # The window is renamed once everything has been drawn.
        while time.perf_counter() - self.start < LIMIT:
            if title.lower() in win32gui.GetWindowText(self.w).lower(): return time.perf_counter() - self.start
            time.sleep(.002)

    def type(self, text):
        for c in text: win32gui.PostMessage(self.w, 0x102, ord(c), 0)

    def do(self, command):
        """Picks a command from the list behind the "..." button."""
        dpi = ctypes.windll.user32.GetDpiForWindow(self.w)
        at = (63 * dpi // 96) << 16 | (win32gui.GetClientRect(self.w)[2] - 26 * dpi // 96)
        win32gui.PostMessage(self.w, 0x201, 1, at); win32gui.PostMessage(self.w, 0x202, 0, at)
        time.sleep(.2); self.type(command); time.sleep(.2); self.enter()

    def enter(self): win32gui.PostMessage(self.w, 0x100, 13, 0)

    def go(self, path): self.do("type a path"); time.sleep(.3); self.type(path); self.enter(); time.sleep(1)

    def memory(self): return psutil.Process(self.p.pid).memory_info()

    def close(self):
        win32gui.PostMessage(self.w, 0x10, 0, 0)
        self.p.wait(20)


class Explorer:
    name = "Windows File Explorer"

    def __init__(self, path):
        before = {w.HWND for w in windows.Windows()}
        self.start = time.perf_counter()
        subprocess.Popen(["explorer.exe", path])
        self.w = None
        while not self.w and time.perf_counter() - self.start < 30:
            for w in windows.Windows():
                if w.HWND not in before: self.w = w

    def full(self, items, title):
        while time.perf_counter() - self.start < LIMIT:
            try:
                s = self.w._oleobj_.QueryInterface(pythoncom.IID_IServiceProvider)
                v = s.QueryService(shell.SID_STopLevelBrowser, shell.IID_IShellBrowser).QueryActiveShellView()
                if v.QueryInterface(shell.IID_IFolderView).ItemCount(2) >= items: return time.perf_counter() - self.start
            except pythoncom.com_error: pass
            time.sleep(.002)

    def close(self): self.w.Quit(); time.sleep(.5)


def opening(app, path, items, title):
    a = app(path); t = a.full(items, title); a.close()
    return t


def find(app):
    """From giving the search, in a window already open on the folder, until the file is in the window."""
    global finds
    finds += 1
    name = f"{99999 - 1111 * finds:06}"  # a new name every time, so nothing is remembered
    a = app(ROOT); a.full(3, os.path.basename(ROOT) + " - "); time.sleep(2)
    if app is Blood:
        a.do("search this folder"); time.sleep(.3)
        a.start = time.perf_counter(); a.type(name); t = a.full(1, f"Search: {name}")
    else:
        a.start = time.perf_counter(); a.w.Document.FilterView(name)
        while (t := time.perf_counter() - a.start) < LIMIT:
            time.sleep(.1)  # asking more often could slow Explorer down
            try:
                f = a.w.Document.Folder
                if f.Title == name and any(name in i.Name for i in f.Items()): break
            except (pythoncom.com_error, AttributeError): pass
    a.close()
    return t


finds = 0


def copy(app):
    to = os.path.join(ROOT, "copy"); shutil.rmtree(to, ignore_errors=True); os.makedirs(to)
    a = app(to); a.full(0, "copy"); time.sleep(1)
    if app is Blood:
        a.go(ROOT); a.type("few"); time.sleep(.3); a.do("put on the shelf"); time.sleep(.5); a.go(to); a.do("copy the shelf")
        start = time.perf_counter()
    else:
        start = time.perf_counter(); a.w.Document.Folder.CopyHere(FEW)
    t = None
    while time.perf_counter() - start < LIMIT:
        if count(to) >= 5000: t = time.perf_counter() - start; break
        time.sleep(1)  # counting too often would slow the copy down
    time.sleep(1); a.close(); shutil.rmtree(to, ignore_errors=True)
    return t


def memory(app):
    if app is Blood:
        a = Blood(BIG); a.full(100000, "big - "); time.sleep(3); m = a.memory(); a.close()
        return m.private / 1048576
    total = lambda: sum(p.memory_info().private for p in psutil.process_iter(["name"]) if p.info["name"].lower() == "explorer.exe")
    before = total(); a = Explorer(BIG); a.full(100000, ""); time.sleep(3); got = total() - before; a.close(); time.sleep(4)
    return got / 1048576


JOBS = {"open": lambda a: opening(a, TREE, 40, "tree - "), "big": lambda a: opening(a, BIG, 100000, "big - "), "find": find, "copy": copy, "memory": memory}
if __name__ == "__main__":
    ctypes.windll.user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    count(FEW); count(TREE); os.listdir(BIG)  # both start with the disk's cache warm
    got = {Blood: [], Explorer: []}; load = {Blood: [], Explorer: []}
    for i in range(ROUNDS):
        for app in ((Blood, Explorer) if i % 2 == 0 else (Explorer, Blood)):
            busy = psutil.cpu_percent(3)  # what other programs were using just before
            t = JOBS[JOB](app); got[app].append(t); load[app].append(busy); print(JOB, app.name, t and round(t, 3), f"(processor {busy:.0f}% busy before)", flush=True)
    for app, ts in got.items():
        ts = [t for t in ts if t is not None]
        r = {"job": JOB, "app": app.name, "median": ts and round(statistics.median(ts), 3), "all": [round(t, 3) for t in ts], "gave_up": ROUNDS - len(ts), "busy_before": load[app]}
        print(json.dumps(r)); open(os.path.join(ROOT, "results.jsonl"), "a").write(json.dumps(r) + "\n")
