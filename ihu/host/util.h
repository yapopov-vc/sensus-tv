/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), core/util.h; GPL-3.0. Unchanged. */
/* util.h - small helpers that need neither Windows nor a C library */
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
#ifdef __cplusplus
extern "C" {
#endif
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);

/* %d %u %x %s %c %% with an optional zero-padded width (%02x), %S: a 16-bit string. Always terminated. Returns the length. */
int fmt_v(char *out, int cap, const char *f, va_list ap);
int fmt(char *out, int cap, const char *f, ...);
int str_eq(const char *a, const char *b);
int str_int(const char *s, int otherwise);
/* "aa bb cc ..." of at most `most` bytes */
const char *hex_text(char *out, int cap, const u8 *p, u32 n, u32 most);

void str_copy(char *to, int cap, const char *from);
int str_find(const char *s, const char *what);         /* where, or -1; capitals do not matter */

/* reading JSON: a value is a stretch of the text, and nothing is built from it */
typedef struct { const char *p, *end; } jv;            /* p 0: there is none */
jv json(const char *p, u32 n);
jv json_key(jv object, const char *key);
int json_next(jv array, jv *it);                       /* it->p 0 at first; 0: that was the last */
const char *json_str(jv v, char *out, int cap);        /* UTF-8; "" if it is no text */
int json_int(jv v, int otherwise);
int json_true(jv v);
u32 json_ticks(jv v);                                  /* Jellyfin's times, 10000 to a ms, in ms */
int json_quote(char *out, int cap, const char *s);     /* "s" with its quotes, for sending */
#ifdef __cplusplus
}
#endif
