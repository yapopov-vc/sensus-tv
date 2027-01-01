/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), core/ts.c; GPL-3.0. Changed: AAC in ADTS (stream type 0x0F), as broadcasters send it, is taken too. */
/* ts.c - see media.h. Takes one H.264 and one MP3 stream out of an MPEG transport stream, as ffmpeg and so Jellyfin write it:
 * tables that fit into one packet, one picture per PES packet. */
#include "media.h"

void ts_start(ts *t, u8 *video, u8 *audio, ts_got got_video, ts_got got_audio, void *ctx)
{
  memset(t, 0, sizeof *t);
  t->pmt = t->video.pid = t->audio.pid = -1;
  t->video.p = video; t->video.room = TS_VIDEO_MOST; t->got_video = got_video;
  t->audio.p = audio; t->audio.room = TS_AUDIO_MOST; t->got_audio = got_audio;
  t->ctx = ctx;
}

static void hand_out(ts *t, ts_part *s, ts_got got)
{
  if (s->open && s->n && !s->bad) got(t->ctx, s->p, s->n, s->ms);
  if (s->bad) t->lost += s->n;
  s->open = s->bad = 0; s->n = 0;
}

static void pes(ts *t, ts_part *s, ts_got got, const u8 *p, u32 n, int first)
{
  if (first) {
    hand_out(t, s, got);
    if (n < 14 || p[0] || p[1] || p[2] != 1 || !(p[7] & 0x80) || 9u + p[8] > n) return;       /* no time in it: of no use */
    /* 33 bits at 90 kHz; without the lowest one they fit into 32, at 45 kHz */
    u32 half = (u32)(p[9] >> 1 & 7) << 29 | (u32)p[10] << 21 | (u32)(p[11] >> 1) << 14 | (u32)p[12] << 6 | (u32)p[13] >> 2;
    s->ms = half / 45;
    s->open = 1;
    n -= 9u + p[8]; p += 9 + p[8];
  }
  if (!s->open) return;
  if (s->n + n > s->room) { s->bad = 1; return; }
  memcpy(s->p + s->n, p, n);
  s->n += n;
}

static void table(ts *t, const u8 *p, u32 n, int pmt)
{
  if (!n || 1u + p[0] + 8 > n) return;
  n -= 1u + p[0]; p += 1 + p[0];
  u32 end = 3 + ((p[1] & 15u) << 8 | p[2]);
  if (p[0] != (pmt ? 2 : 0) || end > n || end < 12) return;
  end -= 4;                                            /* the checksum, which is not looked at */
  if (!pmt) {
    for (u32 i = 8; i + 4 <= end; i += 4) if (p[i] || p[i + 1]) { t->pmt = (p[i + 2] & 31) << 8 | p[i + 3]; return; }
    return;
  }
  for (u32 i = 12 + ((p[10] & 15u) << 8 | p[11]); i + 5 <= end; i += 5 + ((p[i + 3] & 15u) << 8 | p[i + 4])) {
    int pid = (p[i + 1] & 31) << 8 | p[i + 2];
    if (p[i] == 0x1B && t->video.pid < 0) t->video.pid = pid;
    if ((p[i] == 3 || p[i] == 4 || p[i] == 0x0F) && t->audio.pid < 0) { t->audio.pid = pid; t->audio_aac = p[i] == 0x0F; }
  }
}

static void packet(ts *t, const u8 *p)
{
  int pid = (p[1] & 31) << 8 | p[2], first = p[1] >> 6 & 1;
  u32 at = 4;
  if (p[1] & 0x80 || !(p[3] & 0x10)) return;           /* damaged, or nothing in it */
  if (p[3] & 0x20) at += 1u + p[4];
  if (at >= 188) return;
  if (pid == 0) { if (first) table(t, p + at, 188 - at, 0); }
  else if (pid == t->pmt) { if (first) table(t, p + at, 188 - at, 1); }
  else if (pid == t->video.pid) pes(t, &t->video, t->got_video, p + at, 188 - at, first);
  else if (pid == t->audio.pid) pes(t, &t->audio, t->got_audio, p + at, 188 - at, first);
}

void ts_push(ts *t, const u8 *p, u32 n)
{
  while (n) {
    if (!t->have && *p != 0x47) { p++; n--; t->lost++; continue; }
    u32 k = 188u - (u32)t->have;
    if (k > n) k = n;
    memcpy(t->packet + t->have, p, k);
    t->have += (int)k; p += k; n -= k;
    if (t->have == 188) { t->have = 0; packet(t, t->packet); }
  }
}

void ts_end(ts *t) { hand_out(t, &t->video, t->got_video); hand_out(t, &t->audio, t->got_audio); }

/* ---- the size of the picture ---- */
typedef struct { const u8 *p; u32 bits, at; } reader;
static u32 bit(reader *r) { u32 a = r->at++; return a < r->bits ? r->p[a >> 3] >> (7 - (a & 7)) & 1u : 0; }
static u32 bits(reader *r, int n) { u32 v = 0; while (n--) v = v << 1 | bit(r); return v; }
static u32 ue(reader *r) { int z = 0; while (z < 31 && r->at < r->bits && !bit(r)) z++; return (1u << z) - 1 + bits(r, z); }
static int se(reader *r) { u32 v = ue(r); return v & 1 ? (int)(v + 1) / 2 : -(int)(v / 2); }

int h264_size(const u8 *p, u32 n, int *w, int *h)
{
  u8 s[256];
  u32 i = 0, k = 0;
  for (; i + 4 < n; i++) if (!p[i] && !p[i + 1] && p[i + 2] == 1) {
    int kind = p[i + 3] & 31;
    if (kind == 7) break;
    if (kind == 1 || kind == 5) return 0;              /* the picture itself: nothing comes after it */
  }
  if (i + 4 >= n) return 0;
  for (i += 4; i < n && k < sizeof s; i++) {           /* without the 3 that keeps two zeros from looking like a start */
    if (i + 2 < n && !p[i] && !p[i + 1] && p[i + 2] <= 1) break;
    if (p[i] == 3 && i >= 2 && !p[i - 1] && !p[i - 2]) continue;
    s[k++] = p[i];
  }
  reader r = { s, k * 8, 0 };
  u32 profile = bits(&r, 8), chroma = 1, separate = 0;
  bits(&r, 16);
  ue(&r);
  if (profile == 100 || profile == 110 || profile == 122 || profile == 244 || profile == 44 || profile == 83 || profile == 86 || profile == 118 || profile == 128) {
    chroma = ue(&r);
    if (chroma == 3) separate = bit(&r);
    ue(&r); ue(&r); bit(&r);
    if (bit(&r)) for (u32 l = 0; l < (chroma == 3 ? 12u : 8u); l++) if (bit(&r)) {
      int last = 8, next = 8;
      for (int j = 0; j < (l < 6 ? 16 : 64); j++) { if (next) next = (last + se(&r) + 256) & 255; if (next) last = next; }
    }
  }
  ue(&r);
  u32 order = ue(&r);
  if (order == 0) ue(&r);
  else if (order == 1) { bit(&r); se(&r); se(&r); u32 c = ue(&r); for (u32 j = 0; j < c && j < 256; j++) se(&r); }
  ue(&r); bit(&r);
  u32 wide = ue(&r) + 1, high = ue(&r) + 1, whole = bit(&r), l = 0, rr = 0, t = 0, b = 0;
  if (!whole) bit(&r);
  bit(&r);
  if (bit(&r)) { l = ue(&r); rr = ue(&r); t = ue(&r); b = ue(&r); }
  if (r.at > r.bits || wide > 256 || high > 256 || chroma != 1 || separate) return 0;       /* only 4:2:0, up to 4096 points */
  *w = (int)(wide * 16 - 2 * (l + rr));
  *h = (int)((2 - whole) * high * 16 - 2 * (2 - whole) * (t + b));
  return *w > 0 && *h > 0;
}

/* Sample aspect from the same SPS. 1:1 when the stream does not say. The drawn picture uses this, not the coded 5:4 of 720x576. */
int h264_sar(const u8 *p, u32 n, int *sar_w, int *sar_h)
{
  static const u8 table[17][2] = {
    {1, 1}, {1, 1}, {12, 11}, {10, 11}, {16, 11}, {40, 33}, {24, 11}, {20, 11},
    {32, 11}, {80, 33}, {18, 11}, {15, 11}, {64, 33}, {160, 99}, {4, 3}, {3, 2}, {2, 1}
  };
  u8 s[512];
  u32 i = 0, k = 0;
  int w = 0, h = 0;
  *sar_w = 1; *sar_h = 1;
  if (!h264_size(p, n, &w, &h)) return 0;
  for (; i + 4 < n; i++) if (!p[i] && !p[i + 1] && p[i + 2] == 1) {
    int kind = p[i + 3] & 31;
    if (kind == 7) break;
    if (kind == 1 || kind == 5) return 1;
  }
  if (i + 4 >= n) return 1;
  for (i += 4; i < n && k < sizeof s; i++) {
    if (i + 2 < n && !p[i] && !p[i + 1] && p[i + 2] <= 1) break;
    if (p[i] == 3 && i >= 2 && !p[i - 1] && !p[i - 2]) continue;
    s[k++] = p[i];
  }
  reader r = { s, k * 8, 0 };
  u32 profile = bits(&r, 8), chroma = 1;
  bits(&r, 16);
  ue(&r);
  if (profile == 100 || profile == 110 || profile == 122 || profile == 244 || profile == 44 || profile == 83 || profile == 86 || profile == 118 || profile == 128) {
    chroma = ue(&r);
    if (chroma == 3) bit(&r);
    ue(&r); ue(&r); bit(&r);
    if (bit(&r)) for (u32 l = 0; l < (chroma == 3 ? 12u : 8u); l++) if (bit(&r)) {
      int last = 8, next = 8;
      for (int j = 0; j < (l < 6 ? 16 : 64); j++) { if (next) next = (last + se(&r) + 256) & 255; if (next) last = next; }
    }
  }
  ue(&r);
  u32 order = ue(&r);
  if (order == 0) ue(&r);
  else if (order == 1) { bit(&r); se(&r); se(&r); u32 c = ue(&r); for (u32 j = 0; j < c && j < 256; j++) se(&r); }
  ue(&r); bit(&r);
  ue(&r); ue(&r);
  if (!bit(&r)) bit(&r);
  bit(&r);
  if (bit(&r)) { ue(&r); ue(&r); ue(&r); ue(&r); }
  if (r.at >= r.bits || !bit(&r)) return 1;            /* no VUI */
  if (!bit(&r)) return 1;                              /* no aspect */
  u32 idc = bits(&r, 8);
  if (idc == 255) {
    u32 sw = bits(&r, 16), sh = bits(&r, 16);
    if (sw && sh) { *sar_w = (int)sw; *sar_h = (int)sh; }
  } else if (idc > 0 && idc < 17) {
    *sar_w = table[idc][0];
    *sar_h = table[idc][1];
  }
  return 1;
}
