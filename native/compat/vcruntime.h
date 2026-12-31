/* The few names the Windows SDK expects from Visual C++'s vcruntime.h. */
#pragma once
#define _VCRUNTIME_H
#include <sal.h>
#include <vadefs.h>
#define _CRTIMP
#define _VCRTIMP
#define _CRT_BEGIN_C_HEADER
#define _CRT_END_C_HEADER
#define _VCRT_ALIGN(x) __declspec(align(x))
#define _CRT_STRINGIZE_(x) #x
#define _CRT_STRINGIZE(x) _CRT_STRINGIZE_(x)
#define _CRT_WIDE_(s) L##s
#define _CRT_WIDE(s) _CRT_WIDE_(s)
#define _CRT_CONCATENATE_(a, b) a##b
#define _CRT_CONCATENATE(a, b) _CRT_CONCATENATE_(a, b)
#define _CRT_UNPARENTHESIZE_(...) __VA_ARGS__
#define _CRT_UNPARENTHESIZE(...) _CRT_UNPARENTHESIZE_ __VA_ARGS__
#define _CRT_DEPRECATE_TEXT(x)
#define _CRT_INSECURE_DEPRECATE(x)
#define _CRT_INSECURE_DEPRECATE_MEMORY(x)
#define _CRT_SECURE_NO_WARNINGS
#define __CRTDECL __cdecl
#define _CRTRESTRICT
#define _CRTNOALIAS
#define _VCRTRESTRICT
#define _VCRTNOALIAS
#define _CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES 0
#define _HAS_NODISCARD 0
#define _NODISCARD
#define _STATIC_ASSERT(x) _Static_assert(x, #x)
#define _ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#define _countof(a) _ARRAYSIZE(a)
#define _UNALIGNED __unaligned
#ifndef _WCHAR_T_DEFINED
#define _WCHAR_T_DEFINED
typedef unsigned short wchar_t;
#endif
#include <stddef.h>
#include <stdint.h>
typedef _Bool __vcrt_bool;
