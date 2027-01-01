/* SPDX-License-Identifier: GPL-3.0-or-later
 * mp3.c - MPEG audio from the transport stream. Layer III is minimp3 (CC0). Layer II is kjmp2 (zlib).
 * The car player used to drop this audio. The sound clock stays the stream time of the samples. */
#include "mp3.h"
#include "kjmp2.h"
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#include "minimp3.h"

static mp3dec_t layer3;
static kjmp2_context_t layer2;
static int ready;
static u8 buf[8192];
static u32 have, base_ms, since, hz;

void mp3_reset(void)
{
  mp3dec_init(&layer3);
  kjmp2_init(&layer2);
  ready = 1;
  have = since = 0;
  base_ms = 0;
  hz = 48000;
}

static int layer_of(const u8 *h)
{
  if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) return 0;
  return (h[1] >> 1) & 3;                              /* 3 Layer I, 2 Layer II, 1 Layer III */
}

static void give_pcm(void (*out)(void *, const short *, int, int, u32), void *ctx, const short *pcm, int frames, int rate, u32 ms)
{
  if (frames > 0 && rate > 0) out(ctx, pcm, frames, rate, ms);
}

void mp3_push(const u8 *p, u32 n, u32 ms, void (*out)(void *ctx, const short *pairs, int frames, int hz, u32 ms), void *ctx)
{
  static short pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
  if (!ready) mp3_reset();
  if (have + n > sizeof buf) have = 0;
  if (ms && (!have || ms + 200 < base_ms || ms > base_ms + since * 1000u / (hz ? hz : 48000) + 200)) {
    base_ms = ms;
    since = 0;
  }
  memcpy(buf + have, p, n);
  have += n;
  while (have >= 4) {
    u32 at = 0;
    while (at + 1 < have && (buf[at] != 0xFF || (buf[at + 1] & 0xE0) != 0xE0)) at++;
    if (at) { memmove(buf, buf + at, have - at); have -= at; }
    if (have < 4) break;
    int layer = layer_of(buf);
    if (layer == 2) {
      int rate = kjmp2_get_sample_rate(buf);
      unsigned long bytes = kjmp2_decode_frame(&layer2, buf, 0);
      if (!bytes || bytes > have) break;
      if (rate > 0) {
        kjmp2_decode_frame(&layer2, buf, pcm);
        hz = (u32)rate;
        give_pcm(out, ctx, pcm, 1152, rate, base_ms + since * 1000u / hz);
        since += 1152;
      }
      memmove(buf, buf + bytes, have - bytes);
      have -= (u32)bytes;
    } else if (layer == 1) {
      mp3dec_frame_info_t info;
      int frames = mp3dec_decode_frame(&layer3, buf, (int)have, pcm, &info);
      if (!info.frame_bytes) break;
      if (frames > 0 && info.hz > 0) {
        hz = (u32)info.hz;
        if (info.channels == 1) for (int i = frames - 1; i >= 0; i--) { pcm[2 * i] = pcm[2 * i + 1] = pcm[i]; }
        give_pcm(out, ctx, pcm, frames, info.hz, base_ms + since * 1000u / hz);
        since += (u32)frames;
      }
      memmove(buf, buf + info.frame_bytes, have - (u32)info.frame_bytes);
      have -= (u32)info.frame_bytes;
    } else {
      memmove(buf, buf + 1, have - 1);
      have--;
    }
  }
}
