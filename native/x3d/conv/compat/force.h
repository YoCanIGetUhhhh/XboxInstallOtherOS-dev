/* before everything else: words of Microsoft's compiler */
#pragma once
#include <windows.h>
#include <sal.h>
#include <stdint.h>
#ifndef __assume
#define __assume(c) do { if (!(c)) __builtin_unreachable(); } while (0)
#endif
#ifndef _Field_range_
#define _Field_range_(a, b)
#endif
#ifndef _Check_return_
#define _Check_return_
#endif
#ifndef __analysis_assume
#define __analysis_assume(x)
#endif
#ifndef __in_range
#define __in_range(a, b)
#endif
#ifndef __nullterminated
#define __nullterminated
#endif
#undef __field_ecount_part
#define __field_ecount_part(a, b)
#undef _Field_size_part_
#define _Field_size_part_(a, b)
#undef __success
#define __success(x)
#undef __field_xcount_part
#define __field_xcount_part(a, b)
#ifndef D3DSI_GETINSTLENGTH
#define D3DSI_GETINSTLENGTH(t) (((t) & 0x0f000000) >> 24)
#endif
/* The numbers inside the words of a Direct3D 9 shader program, as documented by Microsoft */
#include <float.h>
#define X9_TYPE(t)                  ((((t) & 0x70000000) >> 28) | (((t) & 0x00001800) >> 8))
#define D3DSI_GETREGTYPE(t)         X9_TYPE(t)
#define D3DSI_GETREGNUM(t)          ((t) & 0x7ff)
#define D3DSI_GETREGTYPE_RESOLVING_CONSTANTS(t) (X9_TYPE(t) >= 11 && X9_TYPE(t) <= 13 ? 2 : X9_TYPE(t))
#define D3DSI_GETREGNUM_RESOLVING_CONSTANTS(t)  (((t) & 0x7ff) + (X9_TYPE(t) >= 11 && X9_TYPE(t) <= 13 ? (X9_TYPE(t) - 10) * 2048 : 0))
#define D3DSI_GETCOMPARISON(t)      (((t) & 0x00070000) >> 16)
#define D3DSI_GETUSAGE(t)           ((t) & 0x0000000f)
#define D3DSI_GETUSAGEINDEX(t)      (((t) & 0x000f0000) >> 16)
#define D3DSI_GETWRITEMASK(t)       ((t) & 0x000f0000)
#define D3DSI_GETADDRESSMODE(t)     ((t) & 0x00002000)
#define D3DSI_GETTEXTURETYPE(t)     ((t) & 0x78000000)
template<class A, class B> static inline auto x9_max(A a, B b) -> decltype(a + b) { return a > b ? a : b; }
template<class A, class B> static inline auto x9_min(A a, B b) -> decltype(a + b) { return a < b ? a : b; }
void x9_bad(const char *file, int line);
