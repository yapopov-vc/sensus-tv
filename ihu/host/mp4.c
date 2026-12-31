/* SPDX-License-Identifier: GPL-3.0-or-later
 * mp4.c - a progressive MP4 with H.264 and AAC, read by byte ranges. Seek jumps to the key picture at or before the time.
 * Samples are handed out in time order. Video is turned into Annex B, sound into ADTS, which the live player already takes. */
#include "unit.h"
#include "http.h"
#include "mp4.h"

#define R(p, i) ((u32)(p)[i] << 24 | (u32)(p)[i + 1] << 16 | (u32)(p)[i + 2] << 8 | (u32)(p)[i + 3])

typedef struct { u32 at, n, ms; int key; } sample;
typedef struct {
  sample *s;
  u32 n, scale, nal;
  u8 *head;
  u32 head_n;
  int aac, hz, ch;
} track;

static int stopped_now(const volatile int *stop) { return stop && *stop; }
static volatile u32 seek_to;
static volatile int seek_ask;
static volatile u32 play_ms, play_span;
static volatile int play_seekable;
static volatile int seek_failed;
static volatile int opening;
static volatile u32 read_bytes;
static void note_bytes(u32 n) { __atomic_add_fetch(&read_bytes, n, __ATOMIC_RELAXED); }
static char play_why[96];

void mp4_seek(u32 ms) { seek_to = ms; seek_ask = 1; seek_failed = 0; }
u32 mp4_time(void) { return play_ms; }
u32 mp4_span(void) { return play_span; }
int mp4_can_seek(void) { return play_seekable; }
int mp4_seek_failed(void) { return seek_failed; }
const char *mp4_why(void) { return play_why; }
int mp4_opening(void) { return opening; }
u32 mp4_read_bytes(void) { return read_bytes; }
static void why(const char *t) { str_copy(play_why, sizeof play_why, t); }

/* The first range follows the redirect. Later ranges go straight to the address that answered. */
static int have_where;
static server where_s;
static char where_path[1024];
static u8 *ahead;
static u32 ahead_at, ahead_n;

static int range_once(http *h, const server *s, const char *path, u32 at, u8 *out, u32 n, const volatile int *stop)
{
  char hdr[80], here[1024];
  server now = *s;
  u32 got = 0;
  int code;
  if (have_where) { now = where_s; str_copy(here, sizeof here, where_path); }
  else str_copy(here, sizeof here, path);
  fmt(hdr, sizeof hdr, "Range: bytes=%u-%u\r\n", at, at + n - 1);
  code = http_follow(h, &now, here, sizeof here, hdr);
  if (code < 0) {
    /* the name can fail while the unit changes the host it lets through */
    http_close(h);
    have_where = 0;
    now = *s;
    str_copy(here, sizeof here, path);
    code = http_follow(h, &now, here, sizeof here, hdr);
  }
  if (code == 200 || code == 206) { where_s = now; str_copy(where_path, sizeof where_path, here); have_where = 1; }
  /* A 200 answer to a later range means the server ignored Range and sent the start of the file. */
  if (code != 206 && !(code == 200 && at == 0)) {
    LOG("[player] mp4 read at %u: HTTP %d", at, code);
    http_close(h);
    why(code < 0 ? "имя сервера не найдено" : "сервер не отдал кусок файла");
    return 0;
  }
  {
    int waits = 0;
    while (got < n && !stopped_now(stop)) {
      int r = http_read(h, out + got, n - got, 15000);
      if (r == -2) {
        if (++waits >= 4) { LOG("[player] mp4 read timed out at %u, %u of %u bytes", at, got, n); why("файл не дочитался"); http_close(h); return 0; }
        continue;
      }
      waits = 0;
      if (r <= 0) { LOG("[player] mp4 read stopped at %u, %u of %u bytes", at + got, got, n); why("файл оборвался"); http_close(h); return 0; }
      got += (u32)r;
      note_bytes((u32)r);
    }
  }
  http_done(h);
  return got == n && !stopped_now(stop);
}

static int range(http *h, const server *s, const char *path, u32 at, u8 *out, u32 n, const volatile int *stop)
{
  int tries;
  for (tries = 0; tries < 5 && !stopped_now(stop); tries++) {
    if (tries) Sleep(250);
    if (range_once(h, s, path, at, out, n, stop)) return 1;
    http_close(h);
    have_where = 0;
  }
  return 0;
}

static u32 be32(const u8 *p) { return R(p, 0); }

static int box(http *h, const server *s, const char *path, u32 at, u32 end, char type[5], u32 *size, u32 *body, const volatile int *stop)
{
  u8 b[16];
  if (at + 8 > end || !range(h, s, path, at, b, 8, stop)) return 0;
  *size = be32(b);
  memcpy(type, b + 4, 4); type[4] = 0;
  *body = at + 8;
  if (*size == 1) {
    if (!range(h, s, path, at + 8, b, 8, stop)) return 0;
    if (R(b, 0)) return 0;                             /* larger than 4 GB */
    *size = R(b, 4);
    *body = at + 16;
  }
  return *size >= 8 && at + *size <= end;
}

/* Archive.org answers one connection slowly. His Girl Friday keeps a 4.8 MB moov at the start,
 * and the picture cannot start until that index is in. Eight ranges of that index
 * finished in about 9 s here, where one range took about 55 s. */
#define INDEX_PARTS 8
typedef struct {
  server s;
  char path[1024];
  u32 at, n;
  u8 *out;
  const volatile int *stop;
  volatile int done, ok;
} index_part;

static int range_direct(http *h, server *s, char *path, u32 at, u8 *out, u32 n, const volatile int *stop)
{
  char hdr[80];
  u32 got = 0;
  int code = -1, tries;
  fmt(hdr, sizeof hdr, "Range: bytes=%u-%u\r\n", at, at + n - 1);
  for (tries = 0; tries < 5 && !stopped_now(stop); tries++) {
    if (tries) { http_close(h); Sleep(250); }
    code = http_follow(h, s, path, 1024, hdr);
    if (code != 206 && !(code == 200 && at == 0)) {
      LOG("[player] mp4 read at %u: HTTP %d", at, code);
      http_close(h);
      continue;
    }
    got = 0;
    {
      int waits = 0, bad = 0;
      while (got < n && !stopped_now(stop)) {
        int r = http_read(h, out + got, n - got, 15000);
        if (r == -2) {
          if (++waits >= 4) { bad = 1; break; }
          continue;
        }
        waits = 0;
        if (r <= 0) { bad = 1; break; }
        got += (u32)r;
        note_bytes((u32)r);
      }
      if (!bad && got == n) { http_done(h); return 1; }
    }
    http_close(h);
  }
  why(code < 0 ? "имя сервера не найдено" : "сервер не отдал кусок файла");
  return 0;
}

static DWORD index_part_thread(void *arg)
{
  index_part *job = arg;
  http *h = http_new(job->stop);
  char path[1024];
  server s = job->s;
  str_copy(path, sizeof path, job->path);
  job->ok = h && range_direct(h, &s, path, job->at, job->out, job->n, job->stop);
  if (h) { http_close(h); os_free(h); }
  job->done = 1;
  return 0;
}

static int slurp_parts(u32 at, u32 n, u8 *p, const volatile int *stop)
{
  index_part part[INDEX_PARTS];
  u32 span = (n + INDEX_PARTS - 1) / INDEX_PARTS;
  int i, ok = 1;
  if (!have_where || span < 32u * 1024) return 0;
  memset(part, 0, sizeof part);
  for (i = 0; i < INDEX_PARTS; i++) part[i].done = 1;
  for (i = 0; i < INDEX_PARTS; i++) {
    u32 begin = (u32)i * span;
    if (begin >= n) { part[i].ok = 1; continue; }
    part[i].s = where_s;
    str_copy(part[i].path, sizeof part[i].path, where_path);
    part[i].at = at + begin;
    part[i].n = n - begin < span ? n - begin : span;
    part[i].out = p + begin;
    part[i].stop = stop;
    part[i].done = 0;
    if (!thread_start("mp4", index_part_thread, &part[i], 256 * 1024, 248)) {
      part[i].done = 1;
      ok = 0;
      break;
    }
  }
  /* Workers write into the index buffer. Wait until every started worker has finished. */
  for (i = 0; i < INDEX_PARTS; i++) {
    while (!part[i].done) Sleep(20);
    if (!part[i].ok) ok = 0;
  }
  return ok && !stopped_now(stop);
}

static u8 *slurp(http *h, const server *s, const char *path, u32 at, u32 n, const volatile int *stop)
{
  u8 *p;
  u32 got = 0, began;
  if (!n || n > 8u * 1024 * 1024) { LOG("[player] mp4: index of %u bytes is too large", n); why("индекс файла слишком большой"); return 0; }
  p = os_alloc(n);
  if (!p) { LOG("[player] mp4: no memory for %u bytes", n); why("не хватило памяти"); return 0; }
  began = GetTickCount();
  if (n > 512u * 1024 && slurp_parts(at, n, p, stop)) got = n;
  else {
    http_close(h);
    while (got < n && !stopped_now(stop)) {
      u32 chunk = n - got;
      if (chunk > 1024u * 1024) chunk = 1024u * 1024;
      if (!range(h, s, path, at + got, p + got, chunk, stop)) { os_free(p); return 0; }
      got += chunk;
    }
  }
  LOG("[player] mp4 index read, %u bytes in %u ms", got, GetTickCount() - began);
  if (got != n) { os_free(p); return 0; }
  return p;
}

/* One request for the next stretch of the file. Samples of this film are small, and one request each cannot keep up. */
static u8 *sample_bytes(http *h, const server *s, const char *path, u32 at, u32 n, const volatile int *stop)
{
  u8 *p;
  u32 want;
  if (!n || n > 1024u * 1024) return 0;
  if (ahead && at >= ahead_at && at - ahead_at <= ahead_n && n <= ahead_n - (at - ahead_at)) {
    p = os_alloc(n);
    if (p) memcpy(p, ahead + (at - ahead_at), n);
    return p;
  }
  want = n < 512u * 1024 ? 512u * 1024 : n;
  os_free(ahead);
  ahead = 0;
  ahead_n = 0;
  ahead = os_alloc(want);
  if (ahead && range(h, s, path, at, ahead, want, stop)) {
    ahead_at = at;
    ahead_n = want;
    p = os_alloc(n);
    if (p) memcpy(p, ahead, n);
    return p;
  }
  os_free(ahead);
  ahead = 0;
  return slurp(h, s, path, at, n, stop);
}

static const u8 *child(const u8 *p, u32 n, const char *type, u32 *size)
{
  u32 at = 0;
  while (at + 8 <= n) {
    u32 sz = be32(p + at);
    if (sz < 8 || at + sz > n) return 0;
    if (!memcmp(p + at + 4, type, 4)) { *size = sz - 8; return p + at + 8; }
    at += sz;
  }
  return 0;
}

static int tables(const u8 *stbl, u32 n, track *t)
{
  u32 sz, i, k;
  const u8 *stts = child(stbl, n, "stts", &sz), *stsz = child(stbl, n, "stsz", &sz), *stsc = child(stbl, n, "stsc", &sz);
  const u8 *stco = child(stbl, n, "stco", &sz), *co64 = child(stbl, n, "co64", &sz);
  u32 samples, chunks, maps;
  if (!stts || !stsz || !stsc || (!stco && !co64)) return 0;
  stsz = child(stbl, n, "stsz", &sz);
  samples = be32(stsz + 8);
  if (!samples || samples > 400000) return 0;
  t->s = os_alloc(samples * sizeof *t->s);
  if (!t->s) return 0;
  t->n = samples;
  {
    u32 fixed = be32(stsz + 4);
    for (i = 0; i < samples; i++) t->s[i].n = fixed ? fixed : be32(stsz + 12 + i * 4);
  }
  stts = child(stbl, n, "stts", &sz);
  {
    u32 entries = be32(stts + 4), at = 0, when = 0;
    for (i = 0; i < entries && at < samples; i++) {
      u32 count = be32(stts + 8 + i * 8), delta = be32(stts + 12 + i * 8);
      for (k = 0; k < count && at < samples; k++, at++) {
        t->s[at].ms = t->scale ? (u32)((u64)when * 1000u / t->scale) : 0;
        when += delta;
      }
    }
  }
  stsc = child(stbl, n, "stsc", &sz);
  maps = be32(stsc + 4);
  stco = child(stbl, n, "stco", &sz);
  co64 = stco ? 0 : child(stbl, n, "co64", &sz);
  chunks = be32((stco ? stco : co64) + 4);
  {
    u32 sample_at = 0, map = 0;
    for (i = 0; i < chunks && sample_at < samples; i++) {
      u32 off, per;
      while (map + 1 < maps && be32(stsc + 8 + (map + 1) * 12) <= i + 1) map++;
      per = be32(stsc + 12 + map * 12);
      if (stco) off = be32(stco + 8 + i * 4);
      else {
        const u8 *e = co64 + 8 + i * 8;
        if (R(e, 0)) return 0;
        off = R(e, 4);
      }
      for (k = 0; k < per && sample_at < samples; k++, sample_at++) {
        t->s[sample_at].at = off;
        off += t->s[sample_at].n;
      }
    }
    if (sample_at != samples) return 0;
  }
  {
    u32 sz = 0;
    const u8 *stss = child(stbl, n, "stss", &sz);
    for (i = 0; i < samples; i++) t->s[i].key = stss ? 0 : 1;
    if (stss && sz >= 8) {
      u32 keys = be32(stss + 4);
      for (i = 0; i < keys && 8 + i * 4 + 4 <= sz; i++) {
        u32 num = be32(stss + 8 + i * 4);
        if (num >= 1 && num <= samples) t->s[num - 1].key = 1;
      }
    }
  }
  return 1;
}

static int video_head(const u8 *stsd, u32 n, track *t)
{
  u32 sz;
  const u8 *avc1 = child(stsd + 8, n > 8 ? n - 8 : 0, "avc1", &sz);
  const u8 *avcC;
  u32 csz, at, count;
  if (!avc1 || sz < 78) return 0;
  avcC = child(avc1 + 78, sz - 78, "avcC", &csz);
  if (!avcC || csz < 7) return 0;
  t->nal = (avcC[4] & 3) + 1;
  t->head = os_alloc(1024);
  if (!t->head) return 0;
  at = 6;
  count = avcC[5] & 31;
  for (u32 i = 0; i < count && at + 2 <= csz; i++) {
    u32 len = (u32)avcC[at] << 8 | avcC[at + 1];
    at += 2;
    if (at + len > csz || t->head_n + 4 + len > 1024) return 0;
    t->head[t->head_n++] = 0; t->head[t->head_n++] = 0; t->head[t->head_n++] = 0; t->head[t->head_n++] = 1;
    memcpy(t->head + t->head_n, avcC + at, len);
    t->head_n += len;
    at += len;
  }
  if (at < csz) {
    count = avcC[at++];
    for (u32 i = 0; i < count && at + 2 <= csz; i++) {
      u32 len = (u32)avcC[at] << 8 | avcC[at + 1];
      at += 2;
      if (at + len > csz || t->head_n + 4 + len > 1024) return 0;
      t->head[t->head_n++] = 0; t->head[t->head_n++] = 0; t->head[t->head_n++] = 0; t->head[t->head_n++] = 1;
      memcpy(t->head + t->head_n, avcC + at, len);
      t->head_n += len;
      at += len;
    }
  }
  return t->head_n > 0;
}

static int audio_head(const u8 *stsd, u32 n, track *t)
{
  u32 sz;
  const u8 *mp4a = child(stsd + 8, n > 8 ? n - 8 : 0, "mp4a", &sz);
  if (!mp4a || sz < 28) return 0;
  t->ch = (mp4a[16] << 8) | mp4a[17];
  t->hz = (int)(be32(mp4a + 24) >> 16);
  t->aac = 1;
  return t->hz > 0;
}

static int read_trak(const u8 *trak, u32 n, track *video, track *audio)
{
  u32 sz, msz, ssz;
  const u8 *mdia = child(trak, n, "mdia", &sz), *hdlr, *mdhd, *minf, *stbl, *stsd;
  track *t;
  if (!mdia) return 0;
  hdlr = child(mdia, sz, "hdlr", &msz);
  mdhd = child(mdia, sz, "mdhd", &msz);
  minf = child(mdia, sz, "minf", &msz);
  if (!hdlr || !mdhd || !minf || msz < 12) return 0;
  stbl = child(minf, msz, "stbl", &ssz);
  if (!stbl) return 0;
  stsd = child(stbl, ssz, "stsd", &msz);
  if (!stsd) return 0;
  if (!memcmp(hdlr + 8, "vide", 4)) t = video;
  else if (!memcmp(hdlr + 8, "soun", 4)) t = audio;
  else return 1;
  t->scale = mdhd[0] == 1 ? 0 : be32(mdhd + 12);
  if (mdhd[0] == 1) return 0;
  if (!tables(stbl, ssz, t)) return 0;
  if (t == video) return video_head(stsd, msz, t);
  return audio_head(stsd, msz, t);
}

static void drop(track *t)
{
  os_free(t->s); os_free(t->head);
  memset(t, 0, sizeof *t);
}

int mp4_is_url(const char *url)
{
  const char *q = url, *dot = 0;
  while (*q && *q != '?' && *q != '#') { if (*q == '.') dot = q; q++; }
  if (!dot) return 0;
  return !str_find(dot, ".mp4") || !str_find(dot, ".m4v") || !str_find(dot, ".mov");
}

int mp4_play(http *h, const char *url, const server *s, const char *path, const volatile int *stop, const volatile int *pause,
             void (*video)(void *, const u8 *, u32, u32), void (*audio)(void *, const u8 *, u32, u32), void *ctx)
{
  u32 at = 0, end = 0, size, body;
  char type[5];
  u8 probe[16];
  u8 *moov = 0;
  u32 moov_n = 0;
  track vt, atk;
  u32 vi = 0, ai = 0;
  memset(&vt, 0, sizeof vt);
  memset(&atk, 0, sizeof atk);
  (void)url;
  play_why[0] = 0;
  seek_failed = 0;
  opening = 1;
  read_bytes = 0;
  have_where = 0;
  os_free(ahead);
  ahead = 0;
  ahead_n = 0;
  if (!range(h, s, path, 0, probe, 16, stop)) { opening = 0; LOG("[player] mp4 stopped: the start of the file did not come"); if (!play_why[0]) why("файл не открылся"); return 0; }
  /* the file size is not known yet: walk boxes until moov, using a large end until a short read fails */
  end = 0xffffffffu;
  while (at + 8 < end && !stopped_now(stop)) {
    if (!box(h, s, path, at, end, type, &size, &body, stop)) break;
    if (!memcmp(type, "moov", 4)) {
      moov_n = at + size - body;
      LOG("[player] mp4 index at %u, %u bytes", at, moov_n);
      moov = slurp(h, s, path, body, moov_n, stop);
      break;
    }
    if (size < 8) break;
    at += size;
  }
  if (!moov) { opening = 0; LOG("[player] mp4 stopped: the index was not read"); if (!play_why[0]) why("индекс файла не найден"); return 0; }
  {
    u32 n = moov_n, p = 0;
    while (p + 8 <= n) {
      u32 sz = be32(moov + p);
      if (sz < 8 || p + sz > n) break;
      if (!memcmp(moov + p + 4, "trak", 4) && !read_trak(moov + p + 8, sz - 8, &vt, &atk)) { opening = 0; LOG("[player] mp4 stopped: a track did not parse"); why("дорожка файла не читается"); os_free(moov); drop(&vt); drop(&atk); return 0; }
      p += sz;
    }
  }
  os_free(moov);
  if (!vt.n) { opening = 0; LOG("[player] mp4 stopped: no pictures in the index"); why("в файле нет картинки"); drop(&vt); drop(&atk); return 0; }
  LOG("[player] mp4: %u pictures, %u sound frames, %d Hz", vt.n, atk.n, atk.hz);
  opening = 0;
  play_span = vt.s[vt.n - 1].ms;
  play_seekable = 1;
  play_ms = 0;
  seek_ask = 0;
  while ((vi < vt.n || ai < atk.n) && !stopped_now(stop)) {
    while (pause && *pause && !stopped_now(stop) && !seek_ask) Sleep(40);
    u32 saved_vi = vi, saved_ai = ai, saved_ms = play_ms;
    int jumped = 0;
    if (seek_ask) {
      u32 want = seek_to, i, key = 0;
      seek_ask = 0;
      for (i = 0; i < vt.n; i++) if (vt.s[i].ms <= want && vt.s[i].key) key = i;
      vi = key;
      ai = 0;
      while (ai < atk.n && atk.s[ai].ms < vt.s[vi].ms) ai++;
      play_ms = vt.s[vi].ms;
      jumped = 1;
      LOG("[player] mp4 seek to %u ms", play_ms);
    }
    int take_video = vi < vt.n && (ai >= atk.n || vt.s[vi].ms <= atk.s[ai].ms);
    sample *sm = take_video ? &vt.s[vi] : &atk.s[ai];
    u8 *raw;
    if (!sm->n || sm->n > 1024u * 1024) { LOG("[player] mp4 stopped: a sample of %u bytes", sm->n); why("кусок файла не читается"); break; }
    raw = sample_bytes(h, s, path, sm->at, sm->n, stop);
    if (!raw && !stopped_now(stop)) {
      have_where = 0;
      http_close(h);
      raw = sample_bytes(h, s, path, sm->at, sm->n, stop);
    }
    if (!raw && jumped) {
      vi = saved_vi; ai = saved_ai; play_ms = saved_ms;
      seek_failed = 1;
      LOG("[player] mp4 seek failed, the place stays %u ms", play_ms);
      why("переход не удался");
      continue;
    }
    if (!raw) {
      LOG("[player] mp4 stopped: sample at %u did not come, picture %u", sm->at, vi);
      if (!play_why[0]) why("файл прервался");
      drop(&vt);
      drop(&atk);
      os_free(ahead);
      ahead = 0;
      ahead_n = 0;
      play_seekable = 0;
      opening = 0;
      return 0;
    }
    seek_failed = 0;
    if (take_video) {
      u32 need = vt.head_n + sm->n * 2 + 16, used = 0, in = 0;
      u8 *out = os_alloc(need + 8);
      if (!out) { os_free(raw); break; }
      if (vt.head_n) { memcpy(out, vt.head, vt.head_n); used = vt.head_n; }
      while (in + vt.nal <= sm->n) {
        u32 len = 0;
        for (u32 b = 0; b < vt.nal; b++) len = len << 8 | raw[in + b];
        in += vt.nal;
        if (!len || in + len > sm->n || used + 4 + len > need + 8) break;
        out[used++] = 0; out[used++] = 0; out[used++] = 0; out[used++] = 1;
        memcpy(out + used, raw + in, len);
        used += len;
        in += len;
      }
      video(ctx, out, used, sm->ms);
      play_ms = sm->ms;
      os_free(out);
      vi++;
    } else {
      u8 adts[7 + 2048];
      int freq = 4, hz = atk.hz;
      if (hz >= 48000) freq = 3; else if (hz >= 44100) freq = 4; else if (hz >= 32000) freq = 5;
      else if (hz >= 24000) freq = 6; else if (hz >= 22050) freq = 7; else freq = 8;
      if (sm->n + 7 <= sizeof adts) {
        u32 frame = sm->n + 7;
        adts[0] = 0xff; adts[1] = 0xf1;
        adts[2] = (u8)(0x40 | (freq << 2) | ((atk.ch >> 2) & 1));
        adts[3] = (u8)(((atk.ch & 3) << 6) | ((frame >> 11) & 3));
        adts[4] = (u8)(frame >> 3);
        adts[5] = (u8)(((frame & 7) << 5) | 0x1f);
        adts[6] = 0xfc;
        memcpy(adts + 7, raw, sm->n);
        audio(ctx, adts, frame, sm->ms);
      }
      ai++;
    }
    os_free(raw);
  }
  drop(&vt);
  drop(&atk);
  os_free(ahead);
  ahead = 0;
  ahead_n = 0;
  play_seekable = 0;
  opening = 0;
  if (!stopped_now(stop) && vi < vt.n) LOG("[player] mp4 stopped at picture %u of %u, %u ms", vi, vt.n, play_ms);
  return vi > 0 && (stopped_now(stop) || vi >= vt.n);
}
