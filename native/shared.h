/* What the two halves of the Windows layer know about each other. */
#ifndef BFE_SHARED_H
#define BFE_SHARED_H
#include <windows.h>
#include <stdint.h>

#define WM_SHELL_JOB (WM_APP + 2)
#define IMAGES 768

typedef struct { uint32_t *px; int w, h; } Image;            /* pixels with their alpha already multiplied out */
typedef struct { int kind, x, y; char *paths; int result; HANDLE done; } Job; /* work that must happen on the window's thread */

extern HWND g_window;
extern Image g_images[IMAGES];
extern CRITICAL_SECTION g_images_lock;
extern int g_own_drag, g_menu_window;

wchar_t *wide(const char *s, int n);
char *narrow(const wchar_t *w);
size_t give(const char *s, uint8_t *out, size_t cap);
char *dropped(HGLOBAL h);                                     /* paths in a CF_HDROP block */
void shell_job(Job *j);
int menu_message(UINT m, WPARAM a, LPARAM l, LRESULT *r);
void push_changed(int slot);
#endif
