/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), core/media.h; GPL-3.0. Changed: without mp3.c, and audio_aac. */
/* media.h - from the bytes of an MPEG transport stream to H.264 pictures and sound samples.
 * Plain C with nothing of the unit in it, so tests/core_test.py runs the same files on a Mac. */
#pragma once
#include "util.h"
#ifdef __cplusplus
extern "C" {
#endif

/* ---- ts.c ---- */
#define TS_VIDEO_MOST (1024u * 1024)                   /* the largest picture, in bytes */
#define TS_AUDIO_MOST 65536u
typedef void (*ts_got)(void *ctx, const u8 *p, u32 n, u32 ms);      /* ms: when it is to be seen or heard */
typedef struct { u8 *p; u32 n, room, ms; int pid, open, bad; } ts_part;
typedef struct {
  u8 packet[188];
  int have, pmt;
  ts_part video, audio;
  ts_got got_video, got_audio;
  int audio_aac;                                       /* the sound is AAC (stream type 0x0F), not MPEG audio */
  void *ctx;
  u32 lost;                                            /* bytes that were not part of a packet, and pictures too large */
} ts;
/* room for TS_VIDEO_MOST and TS_AUDIO_MOST bytes comes from the caller */
void ts_start(ts *t, u8 *video, u8 *audio, ts_got got_video, ts_got got_audio, void *ctx);
void ts_push(ts *t, const u8 *p, u32 n);
void ts_end(ts *t);                                    /* hands out what is left */

/* the size in the first sequence parameter set (SPS) of a picture; 0: there is none. A picture with one can be started at */
int h264_size(const u8 *p, u32 n, int *w, int *h);
int h264_sar(const u8 *p, u32 n, int *sar_w, int *sar_h);   /* sample aspect; 1:1 when the stream does not say */

#ifdef __cplusplus
}
#endif
