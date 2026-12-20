// Portable replacement for ooz's Windows stdafx.h (built here for arm64 macOS): SSE through sse2neon, MSVC builtins as
// clang ones. No DLL loading.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>
#include "sse2neon.h"
typedef uint8_t byte;
typedef uint8_t uint8; typedef int8_t int8; typedef uint16_t uint16; typedef int16_t int16;
typedef uint32_t uint32; typedef int32_t int32; typedef uint64_t uint64; typedef int64_t int64;
typedef size_t uintptr; 
#define __forceinline inline __attribute__((always_inline))
static inline unsigned char _BitScanReverse(unsigned long* index, unsigned long mask) { if (!mask) return 0; *index = 31 - __builtin_clz((unsigned)mask); return 1; }
static inline unsigned char _BitScanForward(unsigned long* index, unsigned long mask) { if (!mask) return 0; *index = __builtin_ctz((unsigned)mask); return 1; }
#define _byteswap_ushort(x) __builtin_bswap16(x)
#define _byteswap_ulong(x) __builtin_bswap32(x)
#define _byteswap_uint64(x) __builtin_bswap64(x)
static inline uint32_t _rotl(uint32_t v, int s) { s &= 31; return s ? (v << s) | (v >> (32 - s)) : v; }
typedef unsigned int uint;
