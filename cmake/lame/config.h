/* What LAME's configure would find out. The same for every platform we build for. */
#pragma once

#include <stdint.h>

#define PACKAGE "lame"
#define STDC_HEADERS 1
#define HAVE_ERRNO_H 1
#define HAVE_FCNTL_H 1
#define HAVE_LIMITS_H 1
#define HAVE_STDINT_H 1
#define HAVE_STRCHR 1
#define HAVE_MEMCPY 1
#define SIZEOF_DOUBLE 8
#define SIZEOF_FLOAT 4
#define SIZEOF_SHORT 2
#define SIZEOF_INT 4
#define USE_FAST_LOG 1
#define LAME_LIBRARY_BUILD 1

typedef float ieee754_float32_t;
typedef double ieee754_float64_t;
typedef long double ieee854_float80_t;
