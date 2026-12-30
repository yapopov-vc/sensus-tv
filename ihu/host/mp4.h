/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "http.h"
int mp4_is_url(const char *url);
int mp4_play(http *h, const char *url, const server *s, const char *path, const volatile int *stop, const volatile int *pause,
             void (*video)(void *, const u8 *, u32, u32), void (*audio)(void *, const u8 *, u32, u32), void *ctx);
void mp4_seek(u32 ms);
u32 mp4_time(void);
u32 mp4_span(void);
int mp4_can_seek(void);
int mp4_seek_failed(void);
const char *mp4_why(void);
int mp4_opening(void);                                 /* the index is still being read */
u32 mp4_read_bytes(void);                              /* bytes that have arrived for this open */
