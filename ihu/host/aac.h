/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Android Auto+ (aaayd), core/aac.h; GPL-3.0. Unchanged. */
/* aac.h - AAC-LC at 48 kHz, with ADTS headers, into samples: what a phone sends its music as over Wi-Fi. No C library, no memory of its own. */
#pragma once
#include "util.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct aac aac;
size_t aac_size(void);
void aac_init(aac *a);                                 /* a: aac_size() bytes. Makes its tables: some milliseconds, once */
void aac_reset(aac *a);                                /* a new stream */
/* A piece of the stream, cut anywhere. Every frame in it gives 1024 pairs of samples, left and right, a broken one silence. Gives the number of broken ones. */
int aac_push(aac *a, const u8 *p, u32 n, void (*out)(void *ctx, const short *pairs, int frames), void *ctx);
const char *aac_trouble(const aac *a);                 /* what was wrong with the last broken one */
#ifdef __cplusplus
}
#endif
