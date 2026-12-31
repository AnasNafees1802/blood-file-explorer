#pragma once
#include <stdarg.h>
#include <stdint.h>
#define _ADDRESSOF(v) (&(v))
#define __crt_va_start(a, v) __builtin_va_start(a, v)
#define __crt_va_arg(a, t) __builtin_va_arg(a, t)
#define __crt_va_end(a) __builtin_va_end(a)
