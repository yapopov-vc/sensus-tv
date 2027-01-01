/* SPDX-License-Identifier: GPL-3.0-or-later */
/* mp3.h - MPEG audio Layer II and Layer III from a transport stream, into stereo samples. */
#pragma once
#include "util.h"
#ifdef __cplusplus
extern "C" {
#endif

void mp3_reset(void);
/* A piece of the stream. Each decoded frame calls out with samples, the sample count, the rate, and the time. */
void mp3_push(const u8 *p, u32 n, u32 ms, void (*out)(void *ctx, const short *pairs, int frames, int hz, u32 ms), void *ctx);

#ifdef __cplusplus
}
#endif
