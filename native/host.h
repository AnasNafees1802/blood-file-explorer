/* The only bridge between Blood and Windows. Blood decides everything; this file's job is to
   carry out small, plain requests. Text is UTF-8, lists of paths are separated by '\n', and every
   function that fills a buffer returns the length needed, so a caller can see it was too small. */
#ifndef BFE_HOST_H
#define BFE_HOST_H
#include <stddef.h>
#include <stdint.h>

/* What happened in the window. Eight numbers: kind, x, y, a, b, mods, w, h. */
enum { EV_NONE, EV_SIZE, EV_MOVE, EV_DOWN, EV_UP, EV_WHEEL, EV_KEY, EV_CHAR, EV_CLOSE, EV_WAKE, EV_DROP, EV_OVER, EV_LEAVE, EV_FOCUS, EV_CHANGED, EV_DRIVES };
enum { MOD_CTRL_ = 1, MOD_SHIFT_ = 2, MOD_ALT_ = 4 };

/* Drawing commands. Each is an op followed by its numbers; TEXT ends with its bytes, padded to 4. */
enum { OP_CLIP = 1, OP_RECT, OP_ROUND, OP_BORDER, OP_TEXT, OP_IMAGE, OP_GRADIENT, OP_CAPTION, OP_MAXIMIZE, OP_DROP, OP_SHADOW };
#endif
