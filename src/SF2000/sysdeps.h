/*
 *  sysdeps.h - System dependent definitions for SF2000
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */

#ifndef SYSDEPS_H
#define SYSDEPS_H

#include "user_strings_sf2000.h"

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <assert.h>

/* SF2000 bare-metal - no full libc */
#ifdef SF2000
/* Minimal headers available */
#else
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/time.h>
#include <time.h>
#endif

/* Mac and host address space are distinct */
#define REAL_ADDRESSING 0

/* Set endian and addressing definitions */
/* SF2000 is little-endian MIPS */
#undef WORDS_BIGENDIAN
#define DIRECT_ADDRESSING 1

/* Using 68k emulator */
#define EMULATED_68K 1

/* The m68k emulator uses a prefetch buffer ? */
#define USE_PREFETCH_BUFFER 0

/* Mac ROM is write protected when banked memory is used */
#if REAL_ADDRESSING || DIRECT_ADDRESSING
# define ROM_IS_WRITE_PROTECTED 0
# define USE_SCRATCHMEM_SUBTERFUGE 1
#else
# define ROM_IS_WRITE_PROTECTED 1
#endif

/* ExtFS is supported */
#define SUPPORTS_EXTFS 0  /* Disabled for now on SF2000 */

/* BSD socket API - not supported on SF2000 */
#define SUPPORTS_UDP_TUNNEL 0

/* Data types */
typedef unsigned char uint8;
typedef signed char int8;
typedef unsigned short uint16;
typedef short int16;
typedef unsigned int uint32;
typedef int int32;
typedef unsigned long long uint64;
typedef long long int64;
#define VAL64(a) (a ## LL)
#define UVAL64(a) (a ## uLL)
typedef uint32 uintptr;
typedef int32 intptr;

/* off_t is already defined by newlib, just use it */
typedef off_t loff_t;
typedef char * caddr_t;

typedef uint64 tm_time_t;

/* Network byte order conversion (big-endian <-> host) */
/* SF2000 is little-endian, so we need to swap bytes */
static inline uint16 ntohs(uint16 x) {
    return ((x >> 8) & 0xff) | ((x & 0xff) << 8);
}

static inline uint16 htons(uint16 x) {
    return ((x >> 8) & 0xff) | ((x & 0xff) << 8);
}

static inline uint32 ntohl(uint32 x) {
    return ((x >> 24) & 0xff) | ((x >> 8) & 0xff00) |
           ((x & 0xff00) << 8) | ((x & 0xff) << 24);
}

static inline uint32 htonl(uint32 x) {
    return ((x >> 24) & 0xff) | ((x >> 8) & 0xff00) |
           ((x & 0xff00) << 8) | ((x & 0xff) << 24);
}

/* Define codes for all the float formats that we know of. */
#define UNKNOWN_FLOAT_FORMAT 0
#define IEEE_FLOAT_FORMAT 1
#define VAX_FLOAT_FORMAT 2
#define IBM_FLOAT_FORMAT 3
#define C4X_FLOAT_FORMAT 4
#define SOFT_FLOAT_FORMAT 5

/* UAE CPU data types */
#define uae_s8 int8
#define uae_u8 uint8
#define uae_s16 int16
#define uae_u16 uint16
#define uae_s32 int32
#define uae_u32 uint32
#define uae_s64 int64
#define uae_u64 uint64
typedef uae_u32 uaecptr;

/* Timing functions */
extern uint64 GetTicks_usec(void);
extern void Delay_usec(uint32 usec);

/* UAE CPU defines for little-endian MIPS without unaligned access */

/* Byte-by-byte access for safety on MIPS */
static inline uae_u32 do_get_mem_long(uae_u32 *a) {
    uint8 *b = (uint8 *)a;
    return ((uae_u32)b[0] << 24) | ((uae_u32)b[1] << 16) | ((uae_u32)b[2] << 8) | b[3];
}

static inline uae_u32 do_get_mem_word(uae_u16 *a) {
    uint8 *b = (uint8 *)a;
    return ((uae_u32)b[0] << 8) | b[1];
}

static inline void do_put_mem_long(uae_u32 *a, uae_u32 v) {
    uint8 *b = (uint8 *)a;
    b[0] = v >> 24;
    b[1] = v >> 16;
    b[2] = v >> 8;
    b[3] = v;
}

static inline void do_put_mem_word(uae_u16 *a, uae_u32 v) {
    uint8 *b = (uint8 *)a;
    b[0] = v >> 8;
    b[1] = v;
}

static inline uae_u32 do_byteswap_32(uae_u32 v) {
    return (((v >> 24) & 0xff) | ((v >> 8) & 0xff00) |
            ((v & 0xff) << 24) | ((v & 0xff00) << 8));
}

static inline uae_u32 do_byteswap_16(uae_u32 v) {
    return (((v >> 8) & 0xff) | ((v & 0xff) << 8));
}

#define do_get_mem_byte(a) ((uae_u32)*((uae_u8 *)(a)))
#define do_put_mem_byte(a, v) (*(uae_u8 *)(a) = (v))

#define call_mem_get_func(func, addr) ((*func)(addr))
#define call_mem_put_func(func, addr, v) ((*func)(addr, v))
#define __inline__ inline
#define CPU_EMU_SIZE 0
#undef NO_INLINE_MEMORY_ACCESS
#undef MD_HAVE_MEM_1_FUNCS
#define ENUMDECL typedef enum
#define ENUMNAME(name) name

/* Debug output - use sf2000 debug function */
#ifdef SF2000
extern void sf2000_debug_print(const char *fmt, ...);
#define write_log sf2000_debug_print
#else
#define write_log printf
#endif

#undef X86_ASSEMBLY
#undef UNALIGNED_PROFITABLE
#undef OPTIMIZED_FLAGS
#define ASM_SYM_FOR_FUNC(a) __asm__(a)

#ifndef REGPARAM
# define REGPARAM
#endif
#define REGPARAM2

/* Use SoftFloat FPU - no native FPU on SF2000! */
#define HOST_FLOAT_FORMAT SOFT_FLOAT_FORMAT
#define CONFIG_SOFTFLOAT
/* FPU_SOFT is defined in Makefile */

#endif /* SYSDEPS_H */
