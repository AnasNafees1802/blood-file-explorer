"""Starts Blood File Explorer, works it like a person would and photographs only its own window.

Input is posted to the window itself, so the mouse and keyboard stay free and nothing else on the
screen is touched. Settings go to a temporary folder, never to the real ones.
"""
import ctypes as C, ctypes.wintypes as W, os, struct, subprocess, time, zlib

user, gdi, kernel = C.windll.user32, C.windll.gdi32, C.windll.kernel32
user.SetProcessDpiAwarenessContext(C.c_void_p(-4))
user.FindWindowExW.restype = W.HWND; user.GetDC.restype = W.HDC
gdi.CreateCompatibleDC.restype = W.HDC; gdi.CreateCompatibleDC.argtypes = [W.HDC]
gdi.CreateCompatibleBitmap.restype = W.HBITMAP; gdi.CreateCompatibleBitmap.argtypes = [W.HDC, C.c_int, C.c_int]
gdi.SelectObject.argtypes = [W.HDC, W.HANDLE]; gdi.DeleteObject.argtypes = [W.HANDLE]; gdi.DeleteDC.argtypes = [W.HDC]
gdi.GetDIBits.argtypes = [W.HDC, W.HBITMAP, W.UINT, W.UINT, C.c_void_p, C.c_void_p, W.UINT]
user.PrintWindow.argtypes = [W.HWND, W.HDC, W.UINT]; user.ReleaseDC.argtypes = [W.HWND, W.HDC]
user.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
EXE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Blood File Explorer.exe")
ENTER, ESC, TAB, BACK, F2, LEFT = 13, 27, 9, 8, 113, 0x25
CTRL, SHIFT, ALT = 0x11, 0x10, 0x12


class App:
    def __init__(self, *folders, home):
        self.p = subprocess.Popen([EXE, *folders], env=dict(os.environ, BFE_HOME=home))
        self.w = None; end = time.time() + 15
        while not self.w and time.time() < end and self.p.poll() is None:
            for w in self._windows(b"BloodFileExplorer"): self.w = w
            time.sleep(.005)
        assert self.w, f"no window; exit code {self.p.poll()}"
        self.dpi = user.GetDpiForWindow(self.w); time.sleep(.8)

    def _windows(self, kind=None):
        w = None
        while w := user.FindWindowExW(None, w, kind and kind.decode(), None):
            pid = W.DWORD(); user.GetWindowThreadProcessId(w, C.byref(pid))
            if pid.value == self.p.pid and user.IsWindowVisible(w): yield w

    def dialogs(self): return [w for w in self._windows() if w != self.w]

    def dismiss(self):
        for w in self.dialogs(): user.PostMessageW(w, 0x10, 0, 0)
        time.sleep(1)

    def size(self): r = W.RECT(); user.GetClientRect(self.w, C.byref(r)); return r.right, r.bottom

    def click(self, x, y):
        """Clicks at a place given in unscaled pixels; negative ones count from the right or bottom."""
        x, y = x * self.dpi // 96, y * self.dpi // 96; w, h = self.size()
        at = (y + (h if y < 0 else 0)) << 16 | (x + (w if x < 0 else 0))
        for m, k in ((0x200, 0), (0x201, 1), (0x202, 0)): user.PostMessageW(self.w, m, k, at)
        time.sleep(.15)

    def key(self, code, times=1):
        for _ in range(times): user.PostMessageW(self.w, 0x100, code, 0)
        time.sleep(.1)

    def chord(self, code, *held):
        """A shortcut. The held keys are seen by this window's thread only."""
        code = ord(code) if isinstance(code, str) else code
        me, it = kernel.GetCurrentThreadId(), user.GetWindowThreadProcessId(self.w, None)
        user.AttachThreadInput(me, it, True); state = (C.c_ubyte * 256)()
        for k in held: state[k] = 0x80
        user.SetKeyboardState(state); user.PostMessageW(self.w, 0x100, code, 0); time.sleep(.12)
        user.SetKeyboardState((C.c_ubyte * 256)()); user.AttachThreadInput(me, it, False); time.sleep(.1)

    def type(self, text):
        for c in text: user.PostMessageW(self.w, 0x102, ord(c), 0)
        time.sleep(.15)

    def do(self, command):
        """Runs a command from the list behind the "..." button."""
        self.click(-26, 63); self.type(command); self.key(ENTER); time.sleep(.2)

    def go(self, path): self.do("type a path"); self.type(path); self.key(ENTER); time.sleep(.6)

    def only(self, text): self.key(ESC, 3); self.type(text); time.sleep(.15)

    def all_with(self, text): self.only(text); self.do("select everything")

    def photo(self, path, wait=.3):
        time.sleep(wait); w, h = self.size(); d = user.GetDC(self.w); m = gdi.CreateCompatibleDC(d)
        b = gdi.CreateCompatibleBitmap(d, w, h); gdi.SelectObject(m, b); user.PrintWindow(self.w, m, 3)
        head = C.create_string_buffer(struct.pack("<IiiHHIIiiII", 40, w, -h, 1, 32, 0, 0, 0, 0, 0, 0), 44)
        px = C.create_string_buffer(w * h * 4); gdi.GetDIBits(m, b, 0, h, px, head, 0)
        gdi.DeleteDC(m); gdi.DeleteObject(b); user.ReleaseDC(self.w, d)
        rgb = bytearray(w * h * 3); rgb[0::3], rgb[1::3], rgb[2::3] = px.raw[2::4], px.raw[1::4], px.raw[0::4]
        rows = b"".join(b"\0" + bytes(rgb[y * w * 3:(y + 1) * w * 3]) for y in range(h))
        part = lambda t, x: struct.pack(">I", len(x)) + t + x + struct.pack(">I", zlib.crc32(t + x))
        with open(path, "wb") as f:
            f.write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(rows, 9)) + part(b"IEND", b""))

    def close(self):
        user.PostMessageW(self.w, 0x10, 0, 0)
        try: return self.p.wait(10)
        except subprocess.TimeoutExpired: self.p.kill(); return "had to be stopped"
