/* The window: a thread that owns it, a queue of events for Blood, and a painter that replays the
   list of drawing commands Blood sends. Blood never waits for Windows, and Windows never calls Blood. */
#define UNICODE
#define _UNICODE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <ole2.h>
#include <shellapi.h>
#include <dbt.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "shared.h"

#define WM_FRAME (WM_APP + 1)
#define WM_QUIT_NOW (WM_APP + 3)
#define QUEUE 1024

typedef struct { int32_t v[8]; char *text; } Event;

HWND g_window;
static CRITICAL_SECTION g_lock, g_measure;
static HANDLE g_ready, g_opened, g_framed;
static Event g_queue[QUEUE];
static unsigned g_head, g_tail;
static char *g_payload;
static uint8_t *g_next, *g_list; /* the newest frame, and the one on screen */
static size_t g_next_len, g_list_len, g_next_cap, g_list_cap;
static int g_dpi = 96, g_w, g_h, g_tracking, g_hidden;
static RECT g_caption[8], g_max;
static int g_captions;
static volatile LONG g_paint_us;

/* --- text ------------------------------------------------------------------------------------ */

wchar_t *wide(const char *s, int n) {
    int k = MultiByteToWideChar(CP_UTF8, 0, s, n, 0, 0);
    wchar_t *w = malloc((k + 1) * sizeof *w);
    MultiByteToWideChar(CP_UTF8, 0, s, n, w, k);
    w[k] = 0;
    return w;
}

char *narrow(const wchar_t *w) {
    int k = WideCharToMultiByte(CP_UTF8, 0, w, -1, 0, 0, 0, 0);
    char *s = malloc(k ? k : 1);
    if (k) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, k, 0, 0); else s[0] = 0;
    return s;
}

/* --- events ---------------------------------------------------------------------------------- */

static int mods(void) {
    return (GetKeyState(VK_CONTROL) < 0 ? MOD_CTRL_ : 0) | (GetKeyState(VK_SHIFT) < 0 ? MOD_SHIFT_ : 0) | (GetKeyState(VK_MENU) < 0 ? MOD_ALT_ : 0);
}

static void push(int kind, int x, int y, int a, int b, char *text) {
    EnterCriticalSection(&g_lock);
    unsigned last = (g_tail + QUEUE - 1) % QUEUE;
    /* Only the newest mouse position and size matter, so a slow frame cannot build a backlog. */
    int merge = g_tail != g_head && g_queue[last].v[0] == kind && (kind == EV_MOVE || kind == EV_SIZE || kind == EV_OVER || kind == EV_WAKE);
    unsigned at = merge ? last : g_tail;
    if (merge || (g_tail + 1) % QUEUE != g_head) {
        Event *e = &g_queue[at];
        int32_t v[8] = {kind, x, y, a, b, mods(), g_w, g_h};
        memcpy(e->v, v, sizeof v);
        if (merge) free(e->text);
        e->text = text;
        if (!merge) g_tail = (g_tail + 1) % QUEUE;
    } else free(text);
    LeaveCriticalSection(&g_lock);
    SetEvent(g_ready);
}

void host_wake(void) { push(EV_WAKE, 0, 0, 0, 0, 0); }
void push_changed(int slot) { push(EV_CHANGED, 0, 0, slot, 0, 0); }

/* Waits up to `ms` for one event. Returns 0 when none came. */
int32_t host_wait(int32_t *out, uint32_t ms) {
    for (int turn = 0; turn < 2; turn++) {
        EnterCriticalSection(&g_lock);
        if (g_head != g_tail) {
            Event e = g_queue[g_head];
            g_queue[g_head].text = 0;
            g_head = (g_head + 1) % QUEUE;
            memcpy(out, e.v, sizeof e.v);
            free(g_payload);
            g_payload = e.text;
            LeaveCriticalSection(&g_lock);
            return 1;
        }
        LeaveCriticalSection(&g_lock);
        if (turn || WaitForSingleObject(g_ready, ms) != WAIT_OBJECT_0) break;
    }
    return 0;
}

size_t give(const char *s, uint8_t *out, size_t cap) {
    size_t n = s ? strlen(s) : 0;
    if (n && n <= cap) memcpy(out, s, n);
    return n;
}

size_t host_payload(uint8_t *out, size_t cap) { return give(g_payload, out, cap); }

/* --- painting -------------------------------------------------------------------------------- */

static HDC g_dc;
static HBITMAP g_dib;
static uint32_t *g_px;
static int g_pw, g_ph;
static RECT g_clip;

/* Fonts by number: size in tenths of a point, weight, family (0 text, 1 icons, 2 fixed width). */
static const struct { int size, weight, family; } FONTS[] = {
    {90, 400, 0}, {90, 600, 0}, {80, 400, 0}, {120, 600, 0}, {180, 600, 0}, {100, 400, 1}, {75, 400, 1}, {150, 400, 1}, {90, 400, 2}, {60, 700, 0}, {300, 400, 1},
};
#define FONT_COUNT (int)(sizeof FONTS / sizeof *FONTS)
static HFONT g_fonts[FONT_COUNT];
static int g_ascent[FONT_COUNT];

static int CALLBACK found(const LOGFONTW *f, const TEXTMETRICW *m, DWORD t, LPARAM p) { (void)f; (void)m; (void)t; *(int *)p = 1; return 0; }

static int have(const wchar_t *name) {
    int yes = 0;
    HDC dc = GetDC(0);
    EnumFontFamiliesW(dc, name, found, (LPARAM)&yes);
    ReleaseDC(0, dc);
    return yes;
}

static void make_fonts(void) {
    const wchar_t *text = have(L"Segoe UI Variable Text") ? L"Segoe UI Variable Text" : L"Segoe UI";
    const wchar_t *icon = have(L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets";
    EnterCriticalSection(&g_measure);
    for (int i = 0; i < FONT_COUNT; i++) {
        if (g_fonts[i]) DeleteObject(g_fonts[i]);
        g_fonts[i] = CreateFontW(-MulDiv(FONTS[i].size, g_dpi, 720), 0, 0, 0, FONTS[i].weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                 FONTS[i].family == 1 ? ANTIALIASED_QUALITY : CLEARTYPE_QUALITY, 0, FONTS[i].family == 1 ? icon : FONTS[i].family == 2 ? L"Consolas" : text);
        TEXTMETRICW m;
        HGDIOBJ old = SelectObject(g_dc, g_fonts[i]);
        GetTextMetricsW(g_dc, &m);
        SelectObject(g_dc, old);
        g_ascent[i] = m.tmHeight;
    }
    LeaveCriticalSection(&g_measure);
}

static void resize_canvas(int w, int h) {
    if (w <= g_pw && h <= g_ph) return;
    w = max(w, g_pw); h = max(h, g_ph);
    BITMAPINFO b = {{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
    void *px;
    HBITMAP n = CreateDIBSection(g_dc, &b, DIB_RGB_COLORS, &px, 0, 0);
    if (!n) return;
    SelectObject(g_dc, n);
    if (g_dib) DeleteObject(g_dib);
    g_dib = n; g_px = px; g_pw = w; g_ph = h;
}

static inline void blend(uint32_t *p, uint32_t c, unsigned a) { /* a: 0 to 255 */
    uint32_t d = *p, i = 255 - a;
    uint32_t rb = ((c & 0xFF00FF) * a + (d & 0xFF00FF) * i + 0x800080);
    uint32_t g = ((c >> 8 & 0xFF) * a + (d >> 8 & 0xFF) * i + 0x80);
    rb = (rb + (rb >> 8 & 0xFF00FF)) >> 8 & 0xFF00FF;
    g = (g + (g >> 8)) >> 8 & 0xFF;
    *p = rb | g << 8;
}

static void fill(int x, int y, int w, int h, uint32_t c) {
    int x0 = max(x, g_clip.left), y0 = max(y, g_clip.top), x1 = min(x + w, g_clip.right), y1 = min(y + h, g_clip.bottom);
    unsigned a = c >> 24;
    if (!a) return;
    for (int j = y0; j < y1; j++) {
        uint32_t *p = g_px + (size_t)j * g_pw;
        if (a == 255) for (int i = x0; i < x1; i++) p[i] = c & 0xFFFFFF;
        else for (int i = x0; i < x1; i++) blend(p + i, c, a);
    }
}

/* Distance from a pixel's centre to a rounded box: negative inside. */
static float round_box(float px, float py, float x, float y, float w, float h, float r) {
    float qx = fabsf(px - (x + w / 2)) - w / 2 + r, qy = fabsf(py - (y + h / 2)) - h / 2 + r;
    float ox = max(qx, 0), oy = max(qy, 0);
    return sqrtf(ox * ox + oy * oy) + min(max(qx, qy), 0) - r;
}

static void rounded(int x, int y, int w, int h, int r, uint32_t c, int ring) {
    r = min(r, min(w, h) / 2);
    int x0 = max(x, g_clip.left), y0 = max(y, g_clip.top), x1 = min(x + w, g_clip.right), y1 = min(y + h, g_clip.bottom);
    unsigned a = c >> 24;
    for (int j = y0; j < y1; j++) {
        uint32_t *p = g_px + (size_t)j * g_pw;
        int middle = j >= y + r + 1 && j < y + h - r - 1;
        for (int i = x0; i < x1; i++) {
            if (middle && i > x + 1 && i < x + w - 2) {
                if (ring) { i = x + w - 3; continue; }
                if (a == 255) p[i] = c & 0xFFFFFF; else blend(p + i, c, a);
                continue;
            }
            float d = round_box(i + .5f, j + .5f, (float)x, (float)y, (float)w, (float)h, (float)r);
            float k = ring ? 1 - fabsf(d + .5f) : .5f - d;
            if (k > 0) blend(p + i, c, (unsigned)(a * min(k, 1)));
        }
    }
}

static void shadow(int x, int y, int w, int h, int r, int size) {
    int x0 = max(x - size, g_clip.left), y0 = max(y - size, g_clip.top), x1 = min(x + w + size, g_clip.right), y1 = min(y + h + size, g_clip.bottom);
    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
        float d = round_box(i + .5f, j + .5f, (float)x, (float)y + size / 4.f, (float)w, (float)h, (float)r);
        if (d < size) { float k = d < 0 ? 1 : 1 - d / size; blend(g_px + (size_t)j * g_pw + i, 0, (unsigned)(110 * k * k)); }
    }
}

/* A drop of blood: a circle below, narrowing to a point above. */
static void drop(int x, int y, int s, uint32_t c) {
    for (int j = max(y, g_clip.top); j < min(y + s, g_clip.bottom); j++) for (int i = max(x, g_clip.left); i < min(x + s, g_clip.right); i++) {
        int in = 0;
        for (int k = 0; k < 16; k++) {
            float u = (i - x + (k % 4 + .5f) / 4) / s * 2 - 1, v = (j - y + (k / 4 + .5f) / 4) / s;
            float cy = .66f, rad = .32f, half;
            if (v >= cy - .1f) { float t = (v - cy) / rad; half = t * t < 1 ? rad * sqrtf(1 - t * t) : 0; }
            else { float t = (v - .02f) / (cy - .12f); half = t > 0 ? .304f * powf(t, 1.35f) : 0; }
            in += fabsf(u) < half * 2;
        }
        if (in) blend(g_px + (size_t)j * g_pw + i, c, (c >> 24) * in / 16);
    }
}

static void image(int id, int x, int y, int w, int h) {
    EnterCriticalSection(&g_images_lock);
    Image *m = id > 0 && id < IMAGES ? &g_images[id] : 0;
    if (m && m->px) {
        int x0 = max(x, g_clip.left), y0 = max(y, g_clip.top), x1 = min(x + w, g_clip.right), y1 = min(y + h, g_clip.bottom);
        for (int j = y0; j < y1; j++) {
            uint32_t *src = m->px + (size_t)((j - y) * m->h / h) * m->w, *p = g_px + (size_t)j * g_pw;
            for (int i = x0; i < x1; i++) { uint32_t c = src[(i - x) * m->w / w]; unsigned a = c >> 24; if (a == 255) p[i] = c & 0xFFFFFF; else if (a) blend(p + i, c, a); }
        }
    }
    LeaveCriticalSection(&g_images_lock);
}

static void text(int x, int y, int w, int h, int font, uint32_t color, int flags, const char *s, int n) {
    wchar_t brief[512], *t = n < 500 ? brief : malloc((n + 2) * sizeof *t);
    int k = MultiByteToWideChar(CP_UTF8, 0, s, n, t, n);
    if (font < 0 || font >= FONT_COUNT) font = 0;
    SelectObject(g_dc, g_fonts[font]);
    SetTextColor(g_dc, RGB(color >> 16 & 255, color >> 8 & 255, color & 255));
    int fits = k;
    SIZE z = {0};
    if (k) GetTextExtentExPointW(g_dc, t, k, w, &fits, 0, &z);
    if (z.cx > w && !(flags & 4)) {
        SIZE dots;
        wchar_t e = 0x2026;
        GetTextExtentPoint32W(g_dc, &e, 1, &dots);
        GetTextExtentExPointW(g_dc, t, k, max(0, w - dots.cx), &fits, 0, &z);
        if (fits > 0 && IS_HIGH_SURROGATE(t[fits - 1])) fits--;
        k = fits;
        t[k++] = e;
        GetTextExtentPoint32W(g_dc, t, k, &z);
    }
    RECT r = {max(x, g_clip.left), max(y, g_clip.top), min(x + w, g_clip.right), min(y + h, g_clip.bottom)};
    int at = (flags & 3) == 1 ? x + (w - z.cx) / 2 : (flags & 3) == 2 ? x + w - z.cx : x;
    if (r.left < r.right && r.top < r.bottom) ExtTextOutW(g_dc, at, y + (h - g_ascent[font]) / 2, ETO_CLIPPED, &r, t, k, 0);
    if (t != brief) free(t);
}

static void replay(const uint8_t *p, size_t len) {
    const uint8_t *end = p + len;
    g_captions = 0;
    SetRectEmpty(&g_max);
    SetRect(&g_clip, 0, 0, min(g_w, g_pw), min(g_h, g_ph));
#define A(i) ((const int32_t *)p)[i]
    while (p + 4 <= end) {
        int op = A(0), size = 0;
        switch (op) {
        case OP_CLIP: if (p + 20 > end) return;
            if (A(3) <= 0) SetRect(&g_clip, 0, 0, min(g_w, g_pw), min(g_h, g_ph));
            else SetRect(&g_clip, max(0, A(1)), max(0, A(2)), min(min(g_w, g_pw), A(1) + A(3)), min(min(g_h, g_ph), A(2) + A(4)));
            size = 5; break;
        case OP_RECT: if (p + 24 > end) return; fill(A(1), A(2), A(3), A(4), A(5)); size = 6; break;
        case OP_ROUND: case OP_BORDER: if (p + 28 > end) return; GdiFlush(); rounded(A(1), A(2), A(3), A(4), A(5), A(6), op == OP_BORDER); size = 7; break;
        case OP_TEXT: {
            if (p + 36 > end || A(8) < 0 || p + 36 + A(8) > end) return;
            GdiFlush();
            text(A(1), A(2), A(3), A(4), A(5), A(6), A(7), (const char *)p + 36, A(8));
            size = 9 + (A(8) + 3) / 4; break;
        }
        case OP_IMAGE: if (p + 24 > end) return; GdiFlush(); image(A(1), A(2), A(3), A(4), A(5)); size = 6; break;
        case OP_GRADIENT: {
            if (p + 28 > end) return;
            GdiFlush();
            uint32_t a = A(5), b = A(6);
            for (int j = 0, h = A(4); j < h; j++) {
                uint32_t c = 0xFF;
                for (int s = 16; s >= 0; s -= 8) c = c << 8 | ((a >> s & 255) * (h - j) + (b >> s & 255) * j) / h;
                fill(A(1), A(2) + j, A(3), 1, c);
            }
            size = 7; break;
        }
        case OP_CAPTION: if (p + 20 > end) return; if (g_captions < 8) { RECT r = {A(1), A(2), A(1) + A(3), A(2) + A(4)}; g_caption[g_captions++] = r; } size = 5; break;
        case OP_MAXIMIZE: if (p + 20 > end) return; SetRect(&g_max, A(1), A(2), A(1) + A(3), A(2) + A(4)); size = 5; break;
        case OP_DROP: if (p + 20 > end) return; GdiFlush(); drop(A(1), A(2), A(3), A(4)); size = 5; break;
        case OP_SHADOW: if (p + 28 > end) return; GdiFlush(); shadow(A(1), A(2), A(3), A(4), A(5), A(6)); size = 7; break;
        default: return;
        }
        p += size * 4;
    }
#undef A
}

static void paint(HDC to) {
    LARGE_INTEGER a, b, f;
    QueryPerformanceCounter(&a);
    EnterCriticalSection(&g_lock);
    if (g_next_len) { /* swap, so the frame can be replayed without holding the lock */
        uint8_t *t = g_list; size_t c = g_list_cap;
        g_list = g_next; g_list_len = g_next_len; g_list_cap = g_next_cap;
        g_next = t; g_next_cap = c; g_next_len = 0;
    }
    LeaveCriticalSection(&g_lock);
    resize_canvas(g_w, g_h);
    replay(g_list, g_list_len);
    GdiFlush();
    BitBlt(to, 0, 0, g_w, g_h, g_dc, 0, 0, SRCCOPY);
    QueryPerformanceCounter(&b);
    QueryPerformanceFrequency(&f);
    g_paint_us = (LONG)((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart);
}

void host_present(const uint8_t *list, size_t len) {
    EnterCriticalSection(&g_lock);
    if (len > g_next_cap) { free(g_next); g_next_cap = len * 2; g_next = malloc(g_next_cap); }
    memcpy(g_next, list, len);
    g_next_len = len;
    LeaveCriticalSection(&g_lock);
    SetEvent(g_framed);
    PostMessageW(g_window, WM_FRAME, 0, 0);
}

int32_t host_paint_us(void) { return g_paint_us; }

int32_t host_measure(int32_t font, const uint8_t *s, size_t n) {
    static HDC dc;
    SIZE z = {0};
    wchar_t t[512];
    int k = MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)min(n, 500), t, 512);
    EnterCriticalSection(&g_measure);
    if (!dc) dc = CreateCompatibleDC(0);
    SelectObject(dc, g_fonts[font < 0 || font >= FONT_COUNT ? 0 : font]);
    GetTextExtentPoint32W(dc, t, k, &z);
    LeaveCriticalSection(&g_measure);
    return z.cx;
}

/* --- dropping files onto the window ---------------------------------------------------------- */

static DWORD g_effects;
static int g_can_drop;

static DWORD choose(DWORD keys, DWORD allowed) {
    if ((keys & MK_CONTROL) && (allowed & DROPEFFECT_COPY)) return DROPEFFECT_COPY;
    if ((keys & MK_SHIFT) && (allowed & DROPEFFECT_MOVE)) return DROPEFFECT_MOVE;
    return g_own_drag && (allowed & DROPEFFECT_MOVE) ? DROPEFFECT_MOVE : allowed & DROPEFFECT_COPY ? DROPEFFECT_COPY : allowed & DROPEFFECT_MOVE;
}

static HRESULT STDMETHODCALLTYPE dt_query(IDropTarget *t, REFIID id, void **out) {
    if (IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDropTarget)) { *out = t; return S_OK; }
    *out = 0; return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE dt_ref(IDropTarget *t) { (void)t; return 1; }
static void over(POINTL p, int kind, char *paths, DWORD effect) { POINT q = {p.x, p.y}; ScreenToClient(g_window, &q); push(kind, q.x, q.y, effect, 0, paths); }
static HRESULT STDMETHODCALLTYPE dt_enter(IDropTarget *t, IDataObject *d, DWORD keys, POINTL p, DWORD *e) {
    (void)t; FORMATETC f = {CF_HDROP, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    g_can_drop = IDataObject_QueryGetData(d, &f) == S_OK; g_effects = *e;
    *e = g_can_drop ? choose(keys, g_effects) : 0;
    if (g_can_drop) over(p, EV_OVER, 0, *e);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE dt_over(IDropTarget *t, DWORD keys, POINTL p, DWORD *e) { (void)t; *e = g_can_drop ? choose(keys, g_effects) : 0; if (g_can_drop) over(p, EV_OVER, 0, *e); return S_OK; }
static HRESULT STDMETHODCALLTYPE dt_leave(IDropTarget *t) { (void)t; push(EV_OVER, -1, -1, 0, 0, 0); return S_OK; }
static HRESULT STDMETHODCALLTYPE dt_drop(IDropTarget *t, IDataObject *d, DWORD keys, POINTL p, DWORD *e) {
    (void)t; FORMATETC f = {CF_HDROP, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL}; STGMEDIUM m;
    *e = choose(keys, g_effects);
    if (g_can_drop && IDataObject_GetData(d, &f, &m) == S_OK) { over(p, EV_DROP, dropped(m.hGlobal), *e); ReleaseStgMedium(&m); }
    /* Blood does the move itself, so the source must not delete anything on its own. */
    if (*e == DROPEFFECT_MOVE) *e = DROPEFFECT_NONE;
    return S_OK;
}
static IDropTargetVtbl g_dt_vtbl = {dt_query, dt_ref, dt_ref, dt_enter, dt_over, dt_leave, dt_drop};
static IDropTarget g_dt = {&g_dt_vtbl};

/* --- the window ------------------------------------------------------------------------------ */

static LRESULT hit(LPARAM l) {
    POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    ScreenToClient(g_window, &p);
    int edge = IsZoomed(g_window) ? 0 : MulDiv(6, g_dpi, 96);
    int left = p.x < edge, right = p.x >= g_w - edge, top = p.y < edge, bottom = p.y >= g_h - edge;
    if (top) return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
    if (bottom) return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
    if (left) return HTLEFT;
    if (right) return HTRIGHT;
    if (PtInRect(&g_max, p)) return HTMAXBUTTON; /* gives Windows 11's snap layouts */
    for (int i = 0; i < g_captions; i++) if (PtInRect(&g_caption[i], p)) return HTCAPTION;
    return HTCLIENT;
}

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM l) {
    LRESULT r;
    if (g_menu_window && menu_message(m, a, l, &r)) return r;
    switch (m) {
    case WM_NCCALCSIZE:
        if (a) { /* the whole window is ours to draw, title bar included */
            if (IsZoomed(w)) {
                RECT *c = &((NCCALCSIZE_PARAMS *)l)->rgrc[0];
                int f = GetSystemMetricsForDpi(SM_CXSIZEFRAME, g_dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, g_dpi);
                InflateRect(c, -f, -f);
            }
            return 0;
        }
        break;
    case WM_NCHITTEST: return hit(l);
    case WM_NCLBUTTONDOWN: if (a == HTMAXBUTTON) return 0; break;
    case WM_NCLBUTTONUP: if (a == HTMAXBUTTON) { ShowWindow(w, IsZoomed(w) ? SW_RESTORE : SW_MAXIMIZE); return 0; } break;
    case WM_NCMOUSEMOVE: { POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(w, &p); push(EV_MOVE, p.x, p.y, 0, 0, 0);
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE | TME_NONCLIENT, w}; TrackMouseEvent(&t); break; }
    case WM_NCMOUSELEAVE: case WM_MOUSELEAVE: g_tracking = 0; push(EV_LEAVE, -1, -1, 0, 0, 0); return 0;
    case WM_SIZE:
        g_hidden = a == SIZE_MINIMIZED;
        if (g_hidden) return 0;
        g_w = LOWORD(l); g_h = HIWORD(l);
        ResetEvent(g_framed);
        push(EV_SIZE, 0, 0, g_dpi, IsZoomed(w), 0);
        /* Draw the new size within the resize itself: no smear, no flicker. */
        if (WaitForSingleObject(g_framed, 50) == WAIT_OBJECT_0) { HDC dc = GetDC(w); paint(dc); ReleaseDC(w, dc); }
        return 0;
    case WM_DPICHANGED: {
        RECT *n = (RECT *)l;
        g_dpi = HIWORD(a); make_fonts();
        SetWindowPos(w, 0, n->left, n->top, n->right - n->left, n->bottom - n->top, SWP_NOZORDER | SWP_NOACTIVATE);
        push(EV_SIZE, 0, 0, g_dpi, IsZoomed(w), 0);
        return 0;
    }
    case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize.x = MulDiv(640, g_dpi, 96); ((MINMAXINFO *)l)->ptMinTrackSize.y = MulDiv(400, g_dpi, 96); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT s; HDC dc = BeginPaint(w, &s); paint(dc); EndPaint(w, &s); return 0; }
    case WM_FRAME: { MSG skip; while (PeekMessageW(&skip, w, WM_FRAME, WM_FRAME, PM_REMOVE)) {} if (!g_hidden) { HDC dc = GetDC(w); paint(dc); ReleaseDC(w, dc); } return 0; }
    case WM_MOUSEMOVE:
        if (!g_tracking) { TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, w}; TrackMouseEvent(&t); g_tracking = 1; }
        push(EV_MOVE, GET_X_LPARAM(l), GET_Y_LPARAM(l), (a & MK_LBUTTON) != 0, 0, 0); return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: SetCapture(w); push(EV_DOWN, GET_X_LPARAM(l), GET_Y_LPARAM(l), 0, m == WM_LBUTTONDBLCLK ? 2 : 1, 0); return 0;
    case WM_LBUTTONUP: ReleaseCapture(); push(EV_UP, GET_X_LPARAM(l), GET_Y_LPARAM(l), 0, 0, 0); return 0;
    case WM_RBUTTONDOWN: push(EV_DOWN, GET_X_LPARAM(l), GET_Y_LPARAM(l), 1, 1, 0); return 0;
    case WM_RBUTTONUP: push(EV_UP, GET_X_LPARAM(l), GET_Y_LPARAM(l), 1, 0, 0); return 0;
    case WM_MBUTTONDOWN: push(EV_DOWN, GET_X_LPARAM(l), GET_Y_LPARAM(l), 2, 1, 0); return 0;
    case WM_XBUTTONDOWN: push(EV_KEY, 0, 0, GET_XBUTTON_WPARAM(a) == 1 ? VK_BROWSER_BACK : VK_BROWSER_FORWARD, 0, 0); return TRUE;
    case WM_MOUSEWHEEL: { POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(w, &p); push(EV_WHEEL, p.x, p.y, GET_WHEEL_DELTA_WPARAM(a), 0, 0); return 0; }
    case WM_SYSKEYDOWN: if (a == VK_F4 || a == VK_SPACE) break; push(EV_KEY, 0, 0, (int)a, 0, 0); return 0;
    case WM_KEYDOWN: push(EV_KEY, 0, 0, (int)a, 0, 0); return 0;
    case WM_CHAR: if (a >= 32 && a != 127) push(EV_CHAR, 0, 0, (int)a, 0, 0); return 0;
    case WM_SETFOCUS: push(EV_FOCUS, 0, 0, 1, 0, 0); return 0;
    case WM_KILLFOCUS: push(EV_FOCUS, 0, 0, 0, 0, 0); return 0;
    case WM_DEVICECHANGE: if (a == DBT_DEVICEARRIVAL || a == DBT_DEVICEREMOVECOMPLETE) push(EV_DRIVES, 0, 0, 0, 0, 0); return TRUE;
    case WM_CLOSE: push(EV_CLOSE, 0, 0, 0, 0, 0); return 0;
    case WM_SHELL_JOB: shell_job((Job *)l); return 0;
    case WM_QUIT_NOW: RevokeDragDrop(w); DestroyWindow(w); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, a, l);
}

static DWORD WINAPI window_thread(void *size) {
    int *z = size;
    OleInitialize(0);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_dpi = GetDpiForSystem();
    g_dc = CreateCompatibleDC(0);
    SetBkMode(g_dc, TRANSPARENT);
    make_fonts();
    HINSTANCE me = GetModuleHandleW(0);
    WNDCLASSEXW c = {sizeof c, CS_DBLCLKS, proc, 0, 0, me, LoadIconW(me, MAKEINTRESOURCEW(1)), LoadCursorW(0, IDC_ARROW), 0, 0, L"BloodFileExplorer", LoadIconW(me, MAKEINTRESOURCEW(1))};
    RegisterClassExW(&c);
    int w = MulDiv(z[0], g_dpi, 96), h = MulDiv(z[1], g_dpi, 96);
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    w = min(w, area.right - area.left); h = min(h, area.bottom - area.top);
    g_window = CreateWindowExW(0, c.lpszClassName, L"Blood File Explorer", WS_OVERLAPPEDWINDOW, area.left + (area.right - area.left - w) / 2, area.top + (area.bottom - area.top - h) / 2, w, h, 0, 0, me, 0);
    BOOL dark = TRUE;
    DwmSetWindowAttribute(g_window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    MARGINS edge = {0, 0, 1, 0};
    DwmExtendFrameIntoClientArea(g_window, &edge);
    SetWindowPos(g_window, 0, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    RegisterDragDrop(g_window, &g_dt);
    RECT r; GetClientRect(g_window, &r); g_w = r.right; g_h = r.bottom;
    SetEvent(g_opened);
    MSG m;
    while (GetMessageW(&m, 0, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}

void host_open(int32_t w, int32_t h, int32_t *out) {
    static int size[2];
    size[0] = w; size[1] = h;
    InitializeCriticalSection(&g_lock); InitializeCriticalSection(&g_measure); InitializeCriticalSection(&g_images_lock);
    g_ready = CreateEventW(0, 0, 0, 0); g_opened = CreateEventW(0, 0, 0, 0); g_framed = CreateEventW(0, 0, 0, 0);
    CloseHandle(CreateThread(0, 0, window_thread, size, 0, 0));
    WaitForSingleObject(g_opened, INFINITE);
    out[0] = g_w; out[1] = g_h; out[2] = g_dpi;
}

/* 0 show, 1 minimise, 2 maximise or restore, 3 close, 4 hand cursor, 5 arrow, 6 resize cursor */
void host_window(int32_t what) {
    if (what == 0) ShowWindowAsync(g_window, SW_SHOW);
    if (what == 1) ShowWindowAsync(g_window, SW_MINIMIZE);
    if (what == 2) ShowWindowAsync(g_window, IsZoomed(g_window) ? SW_RESTORE : SW_MAXIMIZE);
    if (what == 3) PostMessageW(g_window, WM_QUIT_NOW, 0, 0);
}

void host_title(const uint8_t *s, size_t n) { wchar_t *w = wide((const char *)s, (int)n); SetWindowTextW(g_window, w); free(w); }
