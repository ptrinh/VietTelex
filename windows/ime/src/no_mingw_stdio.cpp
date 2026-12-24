// no_mingw_stdio.cpp — size (llvm-mingw builds only; not compiled with MSVC).
//
// The static libc++ (string.cpp: to_string / to_wstring / stod… of FLOATING types), libc++abi
// (abort message) and libunwind (its log lines) were built against mingw-w64's own printf and
// strtod — __mingw_snprintf & co, a second copy of what the C runtime (UCRT) already has.
// Every binary that links std::string loads string.cpp, and the linker then resolves ALL of
// its references: ~50 KB of formatter and gdtoa code (narrow + wide printf, strtod, strtold)
// in the TIP, in VietTelex.exe and in the setup helper, plus a critical section set up at
// load in every process. No VietTelex code calls any of it: numbers are converted with
// std::to_string(integer) (to_chars inside) and snprintf / strtod, which already are UCRT's.
//
// Defining the entry points here keeps those archive members out (same idea as
// no_demangle.cpp). Each one hands over to the UCRT function of the same job, so the three
// callers above keep working: an abort still prints its message, to_string(double) still
// formats. The one thing UCRT cannot do is a real 80-bit `long double` (x86 / x64 mingw):
// VietTelex has none — ime/tests/no_long_double_test.sh fails the build if one appears.
#define __USE_MINGW_ANSI_STDIO 0
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

extern "C" {

int __cdecl __mingw_snprintf(char* buf, size_t n, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

int __cdecl __mingw_swprintf(wchar_t* buf, size_t n, const wchar_t* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = vswprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

int __cdecl __mingw_vfprintf(FILE* f, const char* fmt, va_list ap) { return vfprintf(f, fmt, ap); }

int __cdecl __mingw_fprintf(FILE* f, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = vfprintf(f, fmt, ap);
    va_end(ap);
    return r;
}

double __cdecl __mingw_strtod(const char* s, char** end) { return strtod(s, end); }
float __cdecl __mingw_strtof(const char* s, char** end) { return strtof(s, end); }
#if !defined(__aarch64__) && !defined(__arm__)
// x86 / x64 only: there mingw-w64 supplies these (80-bit); on ARM they are UCRT's already.
long double __cdecl strtold(const char* s, char** end) { return strtod(s, end); }
long double __cdecl wcstold(const wchar_t* s, wchar_t** end) { return wcstod(s, end); }
#endif

}  // extern "C"
