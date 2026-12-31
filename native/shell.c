/* What only the Windows shell can do: moving files with undo, the clipboard, thumbnails, the
   system menu, pictures, and asking which program holds a file. Called from Blood's worker threads. */
#define UNICODE
#define _UNICODE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <restartmanager.h>
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "shared.h"

Image g_images[IMAGES];
CRITICAL_SECTION g_images_lock;
int g_own_drag, g_menu_window;

typedef struct { char *s; size_t n, cap; } Text;

static void add(Text *t, const char *s) {
    size_t n = strlen(s);
    if (t->n + n + 1 > t->cap) { t->cap = (t->n + n + 1) * 2; t->s = realloc(t->s, t->cap); }
    memcpy(t->s + t->n, s, n + 1);
    t->n += n;
}

static void add_wide(Text *t, const wchar_t *w) { char *s = narrow(w); add(t, s); free(s); }

/* Blood writes paths with '/', Windows wants '\'. */
static wchar_t *path_of(const char *s, int n) {
    wchar_t *w = wide(s, n);
    for (wchar_t *p = w; *p; p++) if (*p == '/') *p = '\\';
    return w;
}

static void slashes(char *s) { for (; *s; s++) if (*s == '\\') *s = '/'; }

/* The shell's own functions need plain paths; other calls may exceed 260 letters this way. */
static wchar_t *long_path(const char *s, int n) {
    wchar_t *w = path_of(s, n);
    if (wcslen(w) < 248 || w[0] == '\\') return w;
    wchar_t *l = malloc((wcslen(w) + 5) * sizeof *l);
    wcscpy(l, L"\\\\?\\"); wcscat(l, w);
    free(w);
    return l;
}

/* Calls `f` for each line of a list. */
#define EACH_LINE(list, len, s, n) \
    for (const char *s = (const char *)(list), *end_ = s + (len), *stop_; s < end_; s = stop_ + 1) \
        for (int n = (int)((stop_ = memchr(s, '\n', end_ - s)) ? stop_ - s : (stop_ = end_) - s); n > 0; n = 0)

/* --- moving files, with a record of what went where ------------------------------------------- */

typedef struct { IFileOperationProgressSinkVtbl *v; Text log; } Sink;

static HRESULT STDMETHODCALLTYPE sk_query(IFileOperationProgressSink *t, REFIID id, void **o) {
    if (IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IFileOperationProgressSink)) { *o = t; return S_OK; }
    *o = 0; return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE sk_ref(IFileOperationProgressSink *t) { (void)t; return 1; }
static void note(IFileOperationProgressSink *t, IShellItem *from, IShellItem *to) {
    Text *l = &((Sink *)t)->log;
    PWSTR a = 0, b = 0;
    if (from && to && SUCCEEDED(IShellItem_GetDisplayName(from, SIGDN_FILESYSPATH, &a)) && SUCCEEDED(IShellItem_GetDisplayName(to, SIGDN_FILESYSPATH, &b))) {
        add_wide(l, a); add(l, "\t"); add_wide(l, b); add(l, "\n");
    }
    CoTaskMemFree(a); CoTaskMemFree(b);
}
static HRESULT STDMETHODCALLTYPE sk_none(IFileOperationProgressSink *t) { (void)t; return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_finish(IFileOperationProgressSink *t, HRESULT h) { (void)t; (void)h; return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_pre_rename(IFileOperationProgressSink *t, DWORD f, IShellItem *i, LPCWSTR n) { (void)t; (void)f; (void)i; (void)n; return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_post_rename(IFileOperationProgressSink *t, DWORD f, IShellItem *i, LPCWSTR n, HRESULT h, IShellItem *made) { (void)f; (void)n; if (SUCCEEDED(h)) note(t, i, made); return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_pre_to(IFileOperationProgressSink *t, DWORD f, IShellItem *i, IShellItem *d, LPCWSTR n) { (void)t; (void)f; (void)i; (void)d; (void)n; return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_post_to(IFileOperationProgressSink *t, DWORD f, IShellItem *i, IShellItem *d, LPCWSTR n, HRESULT h, IShellItem *made) { (void)f; (void)d; (void)n; if (SUCCEEDED(h)) note(t, i, made); return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_pre_delete(IFileOperationProgressSink *t, DWORD f, IShellItem *i) { (void)t; (void)f; (void)i; return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_post_delete(IFileOperationProgressSink *t, DWORD f, IShellItem *i, HRESULT h, IShellItem *made) { (void)f; if (SUCCEEDED(h)) note(t, i, made); return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_pre_new(IFileOperationProgressSink *t, DWORD f, IShellItem *d, LPCWSTR n) { (void)t; (void)f; (void)d; (void)n; return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_post_new(IFileOperationProgressSink *t, DWORD f, IShellItem *d, LPCWSTR n, LPCWSTR p, DWORD a, HRESULT h, IShellItem *made) { (void)t; (void)f; (void)d; (void)n; (void)p; (void)a; (void)h; (void)made; return S_OK; }
static HRESULT STDMETHODCALLTYPE sk_progress(IFileOperationProgressSink *t, UINT a, UINT b) { (void)t; (void)a; (void)b; return S_OK; }
static IFileOperationProgressSinkVtbl g_sink = {sk_query, sk_ref, sk_ref, sk_none, sk_finish, sk_pre_rename, sk_post_rename, sk_pre_to, sk_post_to, sk_pre_to, sk_post_to, sk_pre_delete, sk_post_delete, sk_pre_new, sk_post_new, sk_progress, sk_none, sk_none, sk_none};

static __declspec(thread) Text t_log; /* what the last transfer on this thread did, as "old\tnew" lines */

static IShellItem *item(const char *s, int n) {
    wchar_t *w = path_of(s, n);
    IShellItem *i = 0;
    SHCreateItemFromParsingName(w, 0, &IID_IShellItem, (void **)&i);
    free(w);
    return i;
}

/* kind: 1 copy, 2 move, 3 Recycle Bin, 4 put each path where the matching line of `dest` says.
   Windows shows its own progress and its own questions about files that already exist.
   Returns 0 when all was done, 1 when something was cancelled or skipped, else a Windows error. */
int32_t host_transfer(int32_t kind, const uint8_t *list, size_t len, const uint8_t *dest, size_t dest_len) {
    CoInitializeEx(0, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOperation *op = 0;
    Sink sink = {&g_sink};
    BOOL aborted = FALSE;
    DWORD cookie;
    free(t_log.s); memset(&t_log, 0, sizeof t_log);
    HRESULT h = CoCreateInstance(&CLSID_FileOperation, 0, CLSCTX_ALL, &IID_IFileOperation, (void **)&op);
    if (SUCCEEDED(h)) {
        DWORD flags = FOF_NOCONFIRMMKDIR | (kind == 3 ? FOFX_RECYCLEONDELETE | FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING : kind == 4 ? FOF_RENAMEONCOLLISION : 0);
        IFileOperation_SetOperationFlags(op, flags);
        IFileOperation_SetOwnerWindow(op, g_window);
        IFileOperation_Advise(op, (IFileOperationProgressSink *)&sink, &cookie);
        IShellItem *to = kind < 3 ? item((const char *)dest, (int)dest_len) : 0;
        if (kind < 3 && !to) h = HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND);
        const char *d = (const char *)dest, *d_end = d + dest_len;
        int count = 0;
        if (SUCCEEDED(h)) EACH_LINE(list, len, s, n) {
            const char *stop = 0;
            int dn = 0;
            if (kind == 4) { stop = d < d_end ? memchr(d, '\n', d_end - d) : 0; dn = (int)((stop ? stop : d_end) - d); }
            IShellItem *from = item(s, n);
            if (from) {
                if (kind == 1) { /* a copy into its own folder becomes "name - Copy" */
                    IShellItem *parent = 0; int same = 1;
                    if (SUCCEEDED(IShellItem_GetParent(from, &parent))) { if (IShellItem_Compare(parent, to, SICHINT_CANONICAL, &same) != S_OK) same = 1; IShellItem_Release(parent); }
                    if (!same) IFileOperation_SetOperationFlags(op, flags | FOF_RENAMEONCOLLISION);
                    h = IFileOperation_CopyItem(op, from, to, 0, 0);
                } else if (kind == 2) h = IFileOperation_MoveItem(op, from, to, 0, 0);
                else if (kind == 3) h = IFileOperation_DeleteItem(op, from, 0);
                else { /* split "folder/name" */
                    int cut = dn; while (cut > 0 && d[cut - 1] != '/') cut--;
                    IShellItem *folder = item(d, cut);
                    wchar_t *name = wide(d + cut, dn - cut);
                    if (folder) { h = IFileOperation_MoveItem(op, from, folder, name, 0); IShellItem_Release(folder); }
                    free(name);
                }
                if (SUCCEEDED(h)) count++;
                IShellItem_Release(from);
            }
            if (kind == 4) d = stop ? stop + 1 : d_end;
        }
        if (count) { h = IFileOperation_PerformOperations(op); IFileOperation_GetAnyOperationsAborted(op, &aborted); }
        else if (SUCCEEDED(h)) h = HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
        if (to) IShellItem_Release(to);
        IFileOperation_Unadvise(op, cookie);
        IFileOperation_Release(op);
    }
    t_log = sink.log;
    if (t_log.s) slashes(t_log.s);
    CoUninitialize();
    if (h == HRESULT_FROM_WIN32(ERROR_CANCELLED) || h == 0x80270000) return 1; /* COPYENGINE_E_USER_CANCELLED */
    return FAILED(h) ? (int32_t)h : aborted ? 1 : 0;
}

size_t host_transfer_log(uint8_t *out, size_t cap) { return give(t_log.s, out, cap); }

/* Renames without any window, for speed and for exact errors. Returns 0 or a Windows error code. */
int32_t host_rename(const uint8_t *a, size_t an, const uint8_t *b, size_t bn) {
    wchar_t *x = long_path((const char *)a, (int)an), *y = long_path((const char *)b, (int)bn);
    int32_t r = MoveFileExW(x, y, 0) ? 0 : (int32_t)GetLastError();
    free(x); free(y);
    return r;
}

/* Copies one file, never over another. Returns 0 or a Windows error code. */
int32_t host_copy(const uint8_t *a, size_t an, const uint8_t *b, size_t bn) {
    wchar_t *x = long_path((const char *)a, (int)an), *y = long_path((const char *)b, (int)bn);
    int32_t r = CopyFileExW(x, y, 0, 0, 0, COPY_FILE_FAIL_IF_EXISTS) ? 0 : (int32_t)GetLastError();
    free(x); free(y);
    return r;
}

int32_t host_make_folder(const uint8_t *a, size_t n) {
    wchar_t *x = long_path((const char *)a, (int)n);
    int32_t r = CreateDirectoryW(x, 0) ? 0 : (int32_t)GetLastError();
    free(x);
    return r;
}

/* Removes a folder only if there is nothing in it. */
int32_t host_drop_folder(const uint8_t *a, size_t n) {
    wchar_t *x = long_path((const char *)a, (int)n);
    int32_t r = RemoveDirectoryW(x) ? 0 : (int32_t)GetLastError();
    free(x);
    return r;
}

/* --- opening, and commands without a console window ------------------------------------------- */

/* verb: 0 open, 2 open as administrator, 3 choose a program */
int32_t host_run(int32_t verb, const uint8_t *path, size_t n) {
    static const wchar_t *VERBS[] = {0, 0, L"runas", L"openas"};
    CoInitializeEx(0, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    wchar_t *w = path_of((const char *)path, (int)n), *dir = _wcsdup(w), *cut = wcsrchr(dir, '\\');
    if (cut) cut[1] = 0;
    SHELLEXECUTEINFOW x = {sizeof x, SEE_MASK_INVOKEIDLIST | SEE_MASK_FLAG_NO_UI, g_window, VERBS[verb & 3], w, 0, dir, SW_SHOWNORMAL};
    int32_t r = ShellExecuteExW(&x) ? 0 : (int32_t)GetLastError();
    free(w); free(dir);
    CoUninitialize();
    return r;
}

/* Runs a command line in a folder. With `show` it opens a console and returns at once; without, it
   runs hidden and returns the exit code when it is finished. */
int32_t host_command(int32_t show, const uint8_t *line, size_t n, const uint8_t *dir, size_t dn) {
    wchar_t *w = wide((const char *)line, (int)n), *d = path_of((const char *)dir, (int)dn);
    STARTUPINFOW s = {sizeof s};
    PROCESS_INFORMATION p;
    DWORD code = (DWORD)-1;
    if (CreateProcessW(0, w, 0, 0, FALSE, show ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW, 0, dn ? d : 0, &s, &p)) {
        code = 0;
        if (!show) { WaitForSingleObject(p.hProcess, INFINITE); GetExitCodeProcess(p.hProcess, &code); }
        CloseHandle(p.hThread); CloseHandle(p.hProcess);
    }
    free(w); free(d);
    return (int32_t)code;
}

/* --- clipboard, shared with every other program ----------------------------------------------- */

char *dropped(HGLOBAL h) {
    HDROP d = (HDROP)h;
    Text t = {0};
    UINT n = DragQueryFileW(d, 0xFFFFFFFF, 0, 0);
    for (UINT i = 0; i < n; i++) {
        UINT k = DragQueryFileW(d, i, 0, 0);
        wchar_t *w = malloc((k + 1) * sizeof *w);
        DragQueryFileW(d, i, w, k + 1);
        add_wide(&t, w); add(&t, "\n");
        free(w);
    }
    if (t.s) slashes(t.s);
    return t.s;
}

static int open_clipboard(void) { for (int i = 0; i < 20; i++) { if (OpenClipboard(g_window)) return 1; Sleep(10); } return 0; }

/* effect: 0 plain text, 1 files to copy, 2 files to move */
int32_t host_clip_set(int32_t effect, const uint8_t *s, size_t n) {
    if (!open_clipboard()) return 1;
    EmptyClipboard();
    wchar_t *w = wide((const char *)s, (int)n);
    size_t k = wcslen(w);
    if (effect) {
        HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DROPFILES) + (k + 2) * sizeof(wchar_t));
        DROPFILES *d = GlobalLock(h);
        d->pFiles = sizeof *d; d->fWide = TRUE;
        wchar_t *o = (wchar_t *)(d + 1);
        for (size_t i = 0; i < k; i++) o[i] = w[i] == '\n' ? 0 : w[i] == '/' ? '\\' : w[i];
        GlobalUnlock(h);
        SetClipboardData(CF_HDROP, h);
        HGLOBAL e = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
        *(DWORD *)GlobalLock(e) = effect == 2 ? DROPEFFECT_MOVE : DROPEFFECT_COPY;
        GlobalUnlock(e);
        SetClipboardData(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT), e);
    } else {
        HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (k + 1) * sizeof(wchar_t));
        memcpy(GlobalLock(h), w, (k + 1) * sizeof(wchar_t));
        GlobalUnlock(h);
        SetClipboardData(CF_UNICODETEXT, h);
    }
    CloseClipboard();
    free(w);
    return 0;
}

/* The first line is "copy", "move" or "text"; the rest is the content. */
size_t host_clip_get(uint8_t *out, size_t cap) {
    Text t = {0};
    if (!open_clipboard()) return 0;
    HGLOBAL h = GetClipboardData(CF_HDROP);
    if (h) {
        HGLOBAL e = GetClipboardData(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT));
        DWORD *p = e ? GlobalLock(e) : 0;
        add(&t, p && (*p & DROPEFFECT_MOVE) ? "move\n" : "copy\n");
        if (e) GlobalUnlock(e);
        char *s = dropped(h);
        if (s) add(&t, s);
        free(s);
    } else if ((h = GetClipboardData(CF_UNICODETEXT))) {
        add(&t, "text\n");
        wchar_t *w = GlobalLock(h);
        if (w) add_wide(&t, w);
        GlobalUnlock(h);
    }
    CloseClipboard();
    size_t n = give(t.s, out, cap);
    free(t.s);
    return n;
}

/* --- things that must run on the window's own thread: dragging out, and the system menu -------- */

static IContextMenu2 *g_menu2;
static IContextMenu3 *g_menu3;

int menu_message(UINT m, WPARAM a, LPARAM l, LRESULT *r) {
    if (m != WM_INITMENUPOPUP && m != WM_DRAWITEM && m != WM_MEASUREITEM && m != WM_MENUCHAR) return 0;
    *r = 0;
    if (g_menu3) return SUCCEEDED(IContextMenu3_HandleMenuMsg2(g_menu3, m, a, l, r));
    if (g_menu2) return SUCCEEDED(IContextMenu2_HandleMenuMsg(g_menu2, m, a, l));
    return 0;
}

static IShellItemArray *items(const char *list) {
    PIDLIST_ABSOLUTE ids[256];
    int n = 0;
    EACH_LINE(list, strlen(list), s, k) if (n < 256) {
        wchar_t *w = path_of(s, k);
        if ((ids[n] = ILCreateFromPathW(w))) n++;
        free(w);
    }
    IShellItemArray *a = 0;
    if (n) SHCreateShellItemArrayFromIDLists(n, (LPCITEMIDLIST *)ids, &a);
    while (n) ILFree(ids[--n]);
    return a;
}

void shell_job(Job *j) {
    IShellItemArray *a = items(j->paths);
    if (a && j->kind == 1) {
        IDataObject *d = 0;
        DWORD effect = 0;
        if (SUCCEEDED(IShellItemArray_BindToHandler(a, 0, &BHID_DataObject, &IID_IDataObject, (void **)&d))) {
            g_own_drag = 1;
            ReleaseCapture();
            SHDoDragDrop(g_window, d, 0, DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &effect);
            g_own_drag = 0;
            IDataObject_Release(d);
        }
        j->result = (int)effect;
    }
    if (a && j->kind == 3) {
        IDataObject *d = 0;
        if (SUCCEEDED(IShellItemArray_BindToHandler(a, 0, &BHID_DataObject, &IID_IDataObject, (void **)&d))) { SHMultiFileProperties(d, 0); IDataObject_Release(d); }
    }
    if (a && j->kind == 2) {
        IContextMenu *m = 0;
        if (SUCCEEDED(IShellItemArray_BindToHandler(a, 0, &BHID_SFUIObject, &IID_IContextMenu, (void **)&m))) {
            HMENU h = CreatePopupMenu();
            POINT p = {j->x, j->y};
            ClientToScreen(g_window, &p);
            if (SUCCEEDED(IContextMenu_QueryContextMenu(m, h, 0, 1, 0x7FFF, CMF_NORMAL | CMF_EXPLORE))) {
                IContextMenu_QueryInterface(m, &IID_IContextMenu2, (void **)&g_menu2);
                IContextMenu_QueryInterface(m, &IID_IContextMenu3, (void **)&g_menu3);
                g_menu_window = 1;
                int c = TrackPopupMenuEx(h, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, g_window, 0);
                g_menu_window = 0;
                if (c > 0) {
                    CMINVOKECOMMANDINFOEX x = {sizeof x, CMIC_MASK_UNICODE | CMIC_MASK_PTINVOKE, g_window, MAKEINTRESOURCEA(c - 1), 0, 0, SW_SHOWNORMAL};
                    x.lpVerbW = MAKEINTRESOURCEW(c - 1);
                    x.ptInvoke = p;
                    j->result = SUCCEEDED(IContextMenu_InvokeCommand(m, (CMINVOKECOMMANDINFO *)&x));
                }
                if (g_menu2) IContextMenu2_Release(g_menu2);
                if (g_menu3) IContextMenu3_Release(g_menu3);
                g_menu2 = 0; g_menu3 = 0;
            }
            DestroyMenu(h);
            IContextMenu_Release(m);
        }
    }
    if (a) IShellItemArray_Release(a);
    free(j->paths);
    free(j);
}

/* kind: 1 drag these files out, 2 show the system menu for them at x, y,
   3 show their properties */
void host_window_job(int32_t kind, int32_t x, int32_t y, const uint8_t *list, size_t n) {
    Job *j = calloc(1, sizeof *j);
    j->kind = kind; j->x = x; j->y = y;
    j->paths = malloc(n + 1);
    memcpy(j->paths, list, n); j->paths[n] = 0;
    PostMessageW(g_window, WM_SHELL_JOB, 0, (LPARAM)j);
}

/* --- pictures --------------------------------------------------------------------------------- */

static void premade(uint32_t *px, int n) { /* undo the alpha that Windows multiplied in; the painter blends itself */
    int any = 0;
    for (int i = 0; i < n; i++) any |= px[i] >> 24;
    for (int i = 0; i < n; i++) {
        unsigned a = px[i] >> 24;
        if (!any) px[i] |= 0xFF000000;
        else if (a && a < 255) {
            unsigned r = min(255, (px[i] >> 16 & 255) * 255 / a), g = min(255, (px[i] >> 8 & 255) * 255 / a), b = min(255, (px[i] & 255) * 255 / a);
            px[i] = a << 24 | r << 16 | g << 8 | b;
        }
    }
}

/* A picture of the file, the one Explorer would show. Puts it in slot `id`; returns width << 16 | height,
   or 0. With `icon`, any file gets one; without, only files that have a real preview. */
int32_t host_thumbnail(int32_t id, const uint8_t *path, size_t n, int32_t size, int32_t icon) {
    if (id <= 0 || id >= IMAGES) return 0;
    CoInitializeEx(0, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    wchar_t *w = path_of((const char *)path, (int)n);
    IShellItemImageFactory *f = 0;
    HBITMAP b = 0;
    int32_t result = 0;
    if (SUCCEEDED(SHCreateItemFromParsingName(w, 0, &IID_IShellItemImageFactory, (void **)&f))) {
        SIZE z = {size, size};
        if (SUCCEEDED(IShellItemImageFactory_GetImage(f, z, icon ? SIIGBF_BIGGERSIZEOK | SIIGBF_ICONONLY : SIIGBF_THUMBNAILONLY, &b))) {
            BITMAP m;
            GetObjectW(b, sizeof m, &m);
            BITMAPINFO i = {{sizeof(BITMAPINFOHEADER), m.bmWidth, -m.bmHeight, 1, 32, BI_RGB}};
            uint32_t *px = malloc((size_t)m.bmWidth * m.bmHeight * 4);
            HDC dc = GetDC(0);
            if (px && GetDIBits(dc, b, 0, m.bmHeight, px, &i, DIB_RGB_COLORS)) {
                premade(px, m.bmWidth * m.bmHeight);
                EnterCriticalSection(&g_images_lock);
                free(g_images[id].px);
                g_images[id] = (Image){px, m.bmWidth, m.bmHeight};
                LeaveCriticalSection(&g_images_lock);
                result = m.bmWidth << 16 | m.bmHeight;
            } else free(px);
            ReleaseDC(0, dc);
            DeleteObject(b);
        }
        IShellItemImageFactory_Release(f);
    }
    free(w);
    CoUninitialize();
    return result;
}

static __declspec(thread) uint8_t *t_picture;
static __declspec(thread) size_t t_picture_len;

/* Re-encodes a picture, turned the right way up. No side longer than `most` (0: as it is), format
   0 JPEG or 1 PNG, quality 1 to 100. The result waits in host_picture. Returns width << 16 | height, or 0. */
int32_t host_encode(const uint8_t *path, size_t n, int32_t most, int32_t format, int32_t quality) {
    CoInitializeEx(0, COINIT_MULTITHREADED);
    wchar_t *w = long_path((const char *)path, (int)n);
    IWICImagingFactory *f = 0; IWICBitmapDecoder *dec = 0; IWICBitmapFrameDecode *frame = 0; IWICMetadataQueryReader *meta = 0;
    IWICBitmapFlipRotator *turn = 0; IWICBitmapScaler *scale = 0; IWICFormatConverter *conv = 0; IWICBitmap *flat = 0;
    IWICBitmapEncoder *enc = 0; IWICBitmapFrameEncode *out = 0; IPropertyBag2 *bag = 0; IStream *stream = 0;
    IWICBitmapSource *src = 0;
    UINT width = 0, height = 0;
    int32_t result = 0;
    free(t_picture); t_picture = 0; t_picture_len = 0;
#define TRY(x) if (FAILED(x)) goto done
    TRY(CoCreateInstance(&CLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&f));
    TRY(IWICImagingFactory_CreateDecoderFromFilename(f, w, 0, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec));
    TRY(IWICBitmapDecoder_GetFrame(dec, 0, &frame));
    TRY(IWICBitmapFrameDecode_GetSize(frame, &width, &height));
    if (!width || !height) goto done;
    WICBitmapTransformOptions how = WICBitmapTransformRotate0;
    if (SUCCEEDED(IWICBitmapFrameDecode_GetMetadataQueryReader(frame, &meta))) {
        PROPVARIANT v; PropVariantInit(&v);
        if (SUCCEEDED(IWICMetadataQueryReader_GetMetadataByName(meta, L"/app1/ifd/{ushort=274}", &v)) && v.vt == VT_UI2) {
            static const int HOW[] = {0, 0, 8, 2, 16, 9, 1, 11, 3}; /* EXIF orientation 1 to 8 */
            if (v.uiVal <= 8) how = HOW[v.uiVal];
        }
        PropVariantClear(&v);
    }
    src = (IWICBitmapSource *)frame;
    if (most > 0 && max(width, height) > (UINT)most) {
        UINT big = max(width, height);
        width = max(1, (UINT)((uint64_t)width * most / big)); height = max(1, (UINT)((uint64_t)height * most / big));
        TRY(IWICImagingFactory_CreateBitmapScaler(f, &scale));
        TRY(IWICBitmapScaler_Initialize(scale, src, width, height, WICBitmapInterpolationModeFant));
        src = (IWICBitmapSource *)scale;
    }
    TRY(IWICImagingFactory_CreateFormatConverter(f, &conv));
    TRY(IWICFormatConverter_Initialize(conv, src, format ? &GUID_WICPixelFormat32bppBGRA : &GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, 0, 0, WICBitmapPaletteTypeCustom));
    TRY(IWICImagingFactory_CreateBitmapFromSource(f, (IWICBitmapSource *)conv, WICBitmapCacheOnLoad, &flat));
    if (!format) { /* JPEG has no transparency: put the picture on white */
        IWICBitmapLock *lock = 0; UINT stride, size; BYTE *px;
        TRY(IWICBitmap_Lock(flat, 0, WICBitmapLockRead | WICBitmapLockWrite, &lock));
        IWICBitmapLock_GetStride(lock, &stride); IWICBitmapLock_GetDataPointer(lock, &size, &px);
        for (UINT y = 0; y < height; y++) for (UINT x = 0; x < width; x++) { BYTE *p = px + (size_t)y * stride + x * 4; int i = 255 - p[3]; p[0] += i; p[1] += i; p[2] += i; p[3] = 255; }
        IWICBitmapLock_Release(lock);
    }
    src = (IWICBitmapSource *)flat;
    if (how) {
        TRY(IWICImagingFactory_CreateBitmapFlipRotator(f, &turn));
        TRY(IWICBitmapFlipRotator_Initialize(turn, src, how));
        src = (IWICBitmapSource *)turn;
        IWICBitmapSource_GetSize(src, &width, &height);
    }
    TRY(CreateStreamOnHGlobal(0, TRUE, &stream));
    TRY(IWICImagingFactory_CreateEncoder(f, format ? &GUID_ContainerFormatPng : &GUID_ContainerFormatJpeg, 0, &enc));
    TRY(IWICBitmapEncoder_Initialize(enc, stream, WICBitmapEncoderNoCache));
    TRY(IWICBitmapEncoder_CreateNewFrame(enc, &out, &bag));
    if (!format) {
        PROPBAG2 o = {0}; VARIANT v; o.pstrName = L"ImageQuality"; VariantInit(&v); v.vt = VT_R4; v.fltVal = quality / 100.f;
        IPropertyBag2_Write(bag, 1, &o, &v);
    }
    TRY(IWICBitmapFrameEncode_Initialize(out, bag));
    TRY(IWICBitmapFrameEncode_SetSize(out, width, height));
    WICPixelFormatGUID pf = format ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR;
    TRY(IWICBitmapFrameEncode_SetPixelFormat(out, &pf));
    TRY(IWICBitmapFrameEncode_WriteSource(out, src, 0));
    TRY(IWICBitmapFrameEncode_Commit(out));
    TRY(IWICBitmapEncoder_Commit(enc));
    { STATSTG s; HGLOBAL h; TRY(IStream_Stat(stream, &s, STATFLAG_NONAME)); TRY(GetHGlobalFromStream(stream, &h));
      t_picture_len = (size_t)s.cbSize.QuadPart; t_picture = malloc(t_picture_len); memcpy(t_picture, GlobalLock(h), t_picture_len); GlobalUnlock(h); }
    result = width << 16 | height;
done:
#undef TRY
#define DROP(x) if (x) IUnknown_Release((IUnknown *)x)
    DROP(bag); DROP(out); DROP(enc); DROP(stream); DROP(turn); DROP(flat); DROP(conv); DROP(scale); DROP(meta); DROP(frame); DROP(dec); DROP(f);
#undef DROP
    free(w);
    CoUninitialize();
    return result;
}

size_t host_picture(uint8_t *out, size_t cap) { if (t_picture && t_picture_len <= cap) memcpy(out, t_picture, t_picture_len); return t_picture_len; }

/* --- facts about the computer ----------------------------------------------------------------- */

/* The programs that have these files open, as "id\tname" lines. */
size_t host_lockers(const uint8_t *list, size_t len, uint8_t *out, size_t cap) {
    DWORD session, reason = 0;
    WCHAR key[CCH_RM_SESSION_KEY + 1] = {0};
    Text t = {0};
    LPCWSTR files[512];
    UINT n = 0;
    if (RmStartSession(&session, 0, key)) return 0;
    EACH_LINE(list, len, s, k) if (n < 512) files[n++] = path_of(s, k);
    if (!RmRegisterResources(session, n, files, 0, 0, 0, 0)) {
        UINT need = 0, got = 64;
        RM_PROCESS_INFO *p = calloc(got, sizeof *p);
        if (!RmGetList(session, &need, &got, p, &reason)) for (UINT i = 0; i < got; i++) {
            char id[24];
            wsprintfA(id, "%lu\t", p[i].Process.dwProcessId);
            add(&t, id); add_wide(&t, p[i].strAppName); add(&t, "\n");
        }
        free(p);
    }
    RmEndSession(session);
    while (n) free((void *)files[--n]);
    size_t r = give(t.s, out, cap);
    free(t.s);
    return r;
}

static BOOL CALLBACK ask_close(HWND w, LPARAM pid) {
    DWORD p;
    GetWindowThreadProcessId(w, &p);
    if (p == (DWORD)pid && IsWindowVisible(w)) PostMessageW(w, WM_CLOSE, 0, 0);
    return TRUE;
}

/* Asks a program to close, as its own X button would, so it can offer to save. Never kills it. */
void host_ask_close(uint32_t pid) { EnumWindows(ask_close, pid); }

/* "letter\tlabel\ttotal\tfree\tkind" lines. */
size_t host_drives(uint8_t *out, size_t cap) {
    Text t = {0};
    DWORD all = GetLogicalDrives(), old = SetErrorMode(SEM_FAILCRITICALERRORS);
    for (int i = 0; i < 26; i++) if (all >> i & 1) {
        wchar_t root[] = {(wchar_t)('A' + i), ':', '\\', 0}, label[64] = {0}, line[160];
        ULARGE_INTEGER total = {0}, avail = {0};
        UINT kind = GetDriveTypeW(root);
        if (kind != DRIVE_REMOTE) GetVolumeInformationW(root, label, 64, 0, 0, 0, 0, 0);
        GetDiskFreeSpaceExW(root, &avail, &total, 0);
        swprintf_s(line, 160, L"%c\t%s\t%llu\t%llu\t%u\n", 'A' + i, label, total.QuadPart, avail.QuadPart, kind);
        add_wide(&t, line);
    }
    SetErrorMode(old);
    size_t r = give(t.s, out, cap);
    free(t.s);
    return r;
}

int32_t host_utc_minutes(void) {
    TIME_ZONE_INFORMATION z;
    DWORD k = GetTimeZoneInformation(&z);
    return -(int32_t)(z.Bias + (k == TIME_ZONE_ID_DAYLIGHT ? z.DaylightBias : 0));
}

/* "name\tpath" lines for the folders everyone uses. */
size_t host_places(uint8_t *out, size_t cap) {
    static const struct { const char *name; const KNOWNFOLDERID *id; } P[] = {
        {"Home", &FOLDERID_Profile}, {"Desktop", &FOLDERID_Desktop}, {"Downloads", &FOLDERID_Downloads}, {"Documents", &FOLDERID_Documents}, {"Pictures", &FOLDERID_Pictures}, {"Videos", &FOLDERID_Videos}, {"Music", &FOLDERID_Music}, {"Settings", &FOLDERID_RoamingAppData}};
    Text t = {0};
    for (int i = 0; i < (int)(sizeof P / sizeof *P); i++) {
        PWSTR p = 0;
        if (SUCCEEDED(SHGetKnownFolderPath(P[i].id, 0, 0, &p))) { add(&t, P[i].name); add(&t, "\t"); add_wide(&t, p); add(&t, "\n"); }
        CoTaskMemFree(p);
    }
    if (t.s) slashes(t.s);
    size_t r = give(t.s, out, cap);
    free(t.s);
    return r;
}

/* --- noticing changes made by other programs --------------------------------------------------- */

typedef struct { int slot; wchar_t *path; HANDLE stop; } Watch;
static HANDLE g_stops[4];

static DWORD WINAPI watcher(void *arg) {
    Watch *w = arg;
    HANDLE h[2] = {w->stop, FindFirstChangeNotificationW(w->path, FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_ATTRIBUTES)};
    if (h[1] != INVALID_HANDLE_VALUE) {
        while (WaitForMultipleObjects(2, h, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
            if (WaitForSingleObject(w->stop, 120) == WAIT_OBJECT_0) break; /* gather a burst into one */
            while (WaitForSingleObject(h[1], 0) == WAIT_OBJECT_0) if (!FindNextChangeNotification(h[1])) break;
            push_changed(w->slot);
        }
        FindCloseChangeNotification(h[1]);
    }
    CloseHandle(w->stop); free(w->path); free(w);
    return 0;
}

/* Watches one folder per slot; a new path replaces the old one, and an empty path stops. */
void host_watch(int32_t slot, const uint8_t *path, size_t n) {
    if (slot < 0 || slot >= 4) return;
    if (g_stops[slot]) { SetEvent(g_stops[slot]); CloseHandle(g_stops[slot]); g_stops[slot] = 0; }
    if (!n) return;
    Watch *w = calloc(1, sizeof *w);
    w->slot = slot; w->path = long_path((const char *)path, (int)n);
    g_stops[slot] = CreateEventW(0, TRUE, 0, 0);
    DuplicateHandle(GetCurrentProcess(), g_stops[slot], GetCurrentProcess(), &w->stop, 0, FALSE, DUPLICATE_SAME_ACCESS);
    CloseHandle(CreateThread(0, 65536, watcher, w, STACK_SIZE_PARAM_IS_A_RESERVATION, 0));
}
