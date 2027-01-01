/* SPDX-License-Identifier: GPL-3.0-or-later
 * player.c - live HLS on the unit: the playlist over HTTPS (http.c), its segments into the transport-stream reader (ts.c), H.264 to
 * the unit's decoder (video.c), AAC through aac.c into the car's sound (sound.c), and the sound as the clock the pictures follow.
 *
 *   playlist -> segments -> ts.c -+-> video.c (only while the page shows the picture) -> picture.c
 *                                 +-> aac.c -> sound.c -> waveOut
 *
 * One thread does all the fetching. It waits when the sound's ring is full, so the sound is read no faster than it is played.
 * While the decoder runs, every compressed picture is given to it. If the queue of 64 fills, the player skips to the next
 * key picture, starts the decoder again, and does not drop one picture from the middle of the chain. The sound keeps moving.
 * A live stream is begun three segments before its end. */
#include "unit.h"
#include "player.h"
#include "media.h"
#include "aac.h"
#include "mp3.h"
#include "http.h"
#include "mp4.h"

enum { URL_MOST = 1024, PLAYLIST_MOST = 512 * 1024, SEGMENTS = 128, READ = 16384, POLL_MS = 300 };

volatile int player_state;
volatile int player_busy;                              /* the player thread is still inside a session */
volatile int player_leaving_host;                      /* a channel change: the previous host is not left yet */
int player_leaving(void) { return player_leaving_host; }
static lock lk;
static char want_url[URL_MOST], trouble[160], step[80];
static volatile int want_seq, stop_now, picture_on, play_count, paused;
static HANDLE wake;

/* what a session has */
static ts demux;
static u8 *video_buf, *audio_buf, *read_buf;
static aac *dec;
static int video_on, any_video, sound_asked;
static u32 first_ms, first_tick, audio_ms, audio_part, audio_hz = 48000, aac_bad, segments_read, segments_begun, bytes_read;
static int last_http, playlist_ok;
static u32 video_pushed, audio_frames, video_drops;
static int seek_key;                                   /* the queue filled: wait for a key picture, then start the decoder again */
static u32 seek_gate;                                  /* drop pictures that still belong to the place before a seek */
static int frame_w = 748, frame_h = 421;
static int chosen_w, chosen_h, chosen_bw;
static u32 segment_ms, shown_window, shown_rate, shown_tick, shown_total;
static int decoder_w, decoder_h;
static int film_session;
static u32 film_mark;

static int stopped(int seq) { return stop_now || seq != want_seq; }
static void set_trouble(const char *t) { lock_in(&lk); str_copy(trouble, sizeof trouble, t); lock_out(&lk); }
static void set_step(const char *t) { lock_in(&lk); str_copy(step, sizeof step, t); lock_out(&lk); }
static void mark_playing(void)
{
  if (player_state == PLAYER_LOADING) { player_state = PLAYER_PLAYING; set_trouble(""); }
}

/* ---- addresses ---- */
typedef struct { server s; char path[URL_MOST]; } where;
static int split(const char *url, where *w)
{
  char origin[200];
  int n = 0;
  const char *p = url;
  if (!str_find(p, "https://")) p += 8; else if (!str_find(p, "http://")) p += 7; else return 0;
  const char *end = p;
  while (*end && *end != '/' && *end != '?') end++;
  if (end == p || end - url >= (int)sizeof origin) return 0;
  for (const char *c = url; c < end; c++) origin[n++] = *c;
  origin[n] = 0;
  if (!server_parse(&w->s, origin)) return 0;
  if (*end == '?') fmt(w->path, sizeof w->path, "/%s", end); else str_copy(w->path, sizeof w->path, *end ? end : "/");
  return 1;
}
/* The address that answered, after redirects. Relative playlist lines are resolved against this. */
static void where_url(const where *w, char *out, int cap)
{
  int n = fmt(out, cap, "%s://%s", w->s.tls ? "https" : "http", w->s.host);
  if (w->s.port != (w->s.tls ? 443 : 80) && n > 0 && n < cap)
    n += fmt(out + n, cap - n, ":%d", w->s.port);
  if (n < 0 || n >= cap) { if (cap) out[0] = 0; return; }
  if (!w->path[0]) str_copy(out + n, cap - n, "/");
  else if (w->path[0] != '/') { out[n++] = '/'; str_copy(out + n, cap - n, w->path); }
  else str_copy(out + n, cap - n, w->path);
}
static void resolve(const char *base, const char *ref, char *out, int cap)       /* a playlist's line against the playlist's address */
{
  if (!str_find(ref, "http://") || !str_find(ref, "https://")) { str_copy(out, cap, ref); return; }
  int scheme = str_find(base, "://"), n = 0;
  if (scheme < 0) { str_copy(out, cap, ref); return; }
  if (ref[0] == '/' && ref[1] == '/') { for (; n < scheme + 1 && n < cap - 1; n++) out[n] = base[n]; str_copy(out + n, cap - n, ref); return; }
  int host_end = scheme + 3;
  while (base[host_end] && base[host_end] != '/' && base[host_end] != '?') host_end++;
  int dir_end = host_end;
  if (ref[0] != '/') for (int i = host_end; base[i] && base[i] != '?'; i++) if (base[i] == '/') dir_end = i + 1;
  if (ref[0] != '/' && dir_end == host_end) { for (; n < host_end && n < cap - 2; n++) out[n] = base[n]; out[n++] = '/'; }
  else for (; n < (ref[0] == '/' ? host_end : dir_end) && n < cap - 1; n++) out[n] = base[n];
  str_copy(out + n, cap - n, ref);
}

/* ---- playlists ---- */
static const char *next_line(const char *p, char *line, int cap)               /* 0 at the end */
{
  int n = 0;
  if (!*p) return 0;
  while (*p && *p != '\n' && *p != '\r') { if (n < cap - 1) line[n++] = *p; p++; }
  while (*p == '\r' || *p == '\n') p++;
  while (n && (line[n - 1] == ' ' || line[n - 1] == '\t')) n--;
  line[n] = 0;
  return p;
}
static int attr_int(const char *l, const char *key)
{
  int at = str_find(l, key);
  return at < 0 ? 0 : str_int(l + at + (int)strlen(key), 0);
}

/* the variant for the picture frame: the largest H.264 that fits inside the frame.
 * If none fits, the smallest H.264 the decoder can open; the picture is scaled into the frame.
 * A 1920×1080 stream is not chosen when the playlist offers a smaller H.264 for this frame.
 * The page usually chooses first and passes the media playlist. */
static int choose(const char *text, const char *base, char *out, int cap)
{
  char line[URL_MOST];
  int best_h = -1, best_bw = 0, best_w = 0, have = 0;
  int small_h = 0, small_bw = 0, small_w = 0, small_have = 0;
  int h = 0, w = 0, bw = 0, h264 = 0, next = 0;
  int limit_h = frame_h > 0 ? frame_h : 421;
  int limit_w = frame_w > 0 ? frame_w : 748;
  int limit_bw = 12000000;
  char best[URL_MOST] = "", small[URL_MOST] = "";
  for (const char *p = text; (p = next_line(p, line, sizeof line)) != 0; ) {
    if (!str_find(line, "#EXT-X-STREAM-INF:")) {
      int r = str_find(line, "RESOLUTION="), c = str_find(line, "CODECS=");
      h = w = 0;
      if (r >= 0) {
        const char *x = line + r + 11;
        w = str_int(x, 0);
        while (*x >= '0' && *x <= '9') x++;
        if (*x == 'x') h = str_int(x + 1, 0);
      }
      bw = attr_int(line, "BANDWIDTH=");
      h264 = c < 0 || str_find(line + c, "avc1") >= 0;
      next = 1;
      continue;
    }
    if (!next || !line[0] || line[0] == '#') continue;
    next = 0;
    if (!h264) continue;
    have = 1;
    if (h > 1080 || w > 1920 || bw > limit_bw) continue;
    if (h <= limit_h && (!w || w <= limit_w) && (h > best_h || (h == best_h && bw > best_bw))) {
      best_h = h; best_bw = bw; best_w = w; str_copy(best, sizeof best, line);
    }
    if (!small_have || (h && (!small_h || h < small_h || (h == small_h && bw < small_bw))) || (!h && !small_h && bw < small_bw)) {
      small_have = 1; small_h = h; small_bw = bw; small_w = w; str_copy(small, sizeof small, line);
    }
  }
  if (!best[0] && small[0]) {
    str_copy(best, sizeof best, small);
    best_w = small_w; best_h = small_h; best_bw = small_bw;
  }
  if (!have || !best[0]) return 0;
  resolve(base, best, out, cap);
  chosen_w = best_w;
  chosen_h = best_h;
  chosen_bw = best_bw;
  LOG("[player] variant %dx%d, %d bit/s, frame %dx%d", chosen_w, chosen_h, chosen_bw, limit_w, limit_h);
  return 1;
}

typedef struct { u32 seq; u32 ms; int at, discontinuity; } segment;
typedef struct { segment s[SEGMENTS]; int n, ended; u32 target_ms; } media_list;
static void read_media(char *text, media_list *m)      /* the segments' addresses stay in text, each ended with a 0 */
{
  u32 seq = 0, ms = 0;
  int disc = 0;
  m->n = 0; m->ended = 0; m->target_ms = 6000;
  for (char *p = text; *p; ) {
    char *start = p;
    while (*p && *p != '\n' && *p != '\r') p++;
    char *end = p;
    while (*p == '\r' || *p == '\n') *p++ = 0;
    *end = 0;
    while (*start == ' ') start++;
    if (!*start) continue;
    if (!str_find(start, "#EXT-X-MEDIA-SEQUENCE:")) seq = (u32)str_int(start + 22, 0);
    else if (!str_find(start, "#EXT-X-TARGETDURATION:")) m->target_ms = (u32)str_int(start + 22, 6) * 1000u;
    else if (!str_find(start, "#EXTINF:")) ms = (u32)str_int(start + 8, 0) * 1000u;
    else if (!str_find(start, "#EXT-X-DISCONTINUITY") && str_find(start, "#EXT-X-DISCONTINUITY-") < 0) disc = 1;
    else if (!str_find(start, "#EXT-X-ENDLIST")) m->ended = 1;
    else if (start[0] != '#') {
      if (m->n == SEGMENTS) { for (int i = 1; i < SEGMENTS; i++) m->s[i - 1] = m->s[i]; m->n--; }
      m->s[m->n].seq = seq++; m->s[m->n].ms = ms; m->s[m->n].at = (int)(start - text); m->s[m->n].discontinuity = disc;
      m->n++;
      disc = 0;
    }
  }
}

static char *fetch(http *h, char *url, int url_cap, u32 *n, int *status)
{
  where w;
  char *t = 0;
  set_step("плейлист");
  if (!split(url, &w)) { set_trouble("адрес потока не читается"); return 0; }
  for (int try = 0; try < 6 && !t; try++) {
    where got = w;
    if (try) Sleep(300 + try * 200);
    if (stop_now) break;
    t = (char *)http_all(h, &got.s, "GET", got.path, "", 0, PLAYLIST_MOST, n, status);
    last_http = status ? *status : 0;
    if (t) {
      w = got;
      where_url(&w, url, url_cap);
    }
    if (!t && status && *status == 200) LOG("[player] the playlist answered 200 and the body did not come");
    if (!t) { http_close(h); LOG("[player] the playlist did not come, try %d", try + 1); }
  }
  if (!t) set_trouble(http_error(h));
  else playlist_ok = 1;
  return t;
}

/* ---- the stream's parts ---- */
static int has_key(const u8 *p, u32 n)
{
  for (u32 i = 0; i + 3 < n; i++) if (!p[i] && !p[i + 1] && p[i + 2] == 1) { int k = p[i + 3] & 31; if (k == 5 || k == 7) return 1; }
  return 0;
}
static int session_seq;
static void got_video(void *ctx, const u8 *p, u32 n, u32 ms)
{
  (void)ctx;
  if (seek_gate) {
    int off = (int)(ms - seek_gate);
    if (off < -20000 || off > 20000) return;            /* still the picture from before the seek */
    seek_gate = 0;
  }
  if (!any_video) { any_video = 1; first_ms = ms; first_tick = GetTickCount(); }
  /* A film keeps its decoder. Restarting it on a clock jump held one picture for seconds on the car. */
  if (!film_session && video_on && audio_ms && (ms + 800 < audio_ms || ms > audio_ms + 2500)) {
    video_restart();
    sound_flush();
    audio_ms = ms;
    audio_part = 0;
    seek_key = 0;
  }
  if (!picture_on) { if (video_on) { video_stop(); video_on = 0; LOG("[player] the picture is not shown: the decoder is let go"); } return; }
  if (!video_on) {
    int w = 0, h = 0;
    if (!h264_size(p, n, &w, &h)) return;              /* until a picture with its sizes, which can be begun at */
    if (h > 1080 || w > 1920) {
      set_trouble("поток больше, чем декодер открывает");
      player_state = PLAYER_ERROR;
      stop_now = 1;
      return;
    }
    {
      int sar_w = 1, sar_h = 1;
      h264_sar(p, n, &sar_w, &sar_h);
      video_sar(sar_w, sar_h);
    }
    video_start(w, h);
    decoder_w = w; decoder_h = h;
    video_on = 1;
    seek_key = 0;
    set_step("декодер");
  } else {
    int w = 0, h = 0;
    if (h264_size(p, n, &w, &h) && (w != decoder_w || h != decoder_h)) {
      LOG("[player] the stream is %dx%d, the decoder was %dx%d", w, h, decoder_w, decoder_h);
      video_stop();
      {
        int sar_w = 1, sar_h = 1;
        h264_sar(p, n, &sar_w, &sar_h);
        video_sar(sar_w, sar_h);
      }
      video_start(w, h);
      decoder_w = w; decoder_h = h;
      seek_key = 0;
    }
  }
  /* the sound is not waited on. A full queue does not drop one picture from the chain: skip to the next key and start again */
  {
    int key = has_key(p, n);
    /* 1024×576 filled the queue of 64 while the sound ring still held pictures. Wait for the
     * decoder to take some, as long as the sound already has a buffer. The sound is not slowed. */
    if (!film_session && sound_waiting() > 250) {
      u32 room_from = GetTickCount();
      while (frames_queued() >= 48 && GetTickCount() - room_from < 400 && !stopped(session_seq)) Sleep(5);
    }
    if (seek_key) {
      if (!key) {
        video_drops++;
        if (video_drops == 1 || video_drops % 50 == 0) LOG("[player] skipping to the next key picture, %u so far; очередь %d", video_drops, frames_queued());
        return;
      }
      video_restart();
      seek_key = 0;
      LOG("[player] the decoder starts again at a key picture");
    }
    if (!video_push(p, n, ms, key)) {
      /* The decoder is still taking pictures. Give it a moment before treating the queue as stuck.
       * The sound thread keeps playing; this thread only waits while the queue stays full. */
      int queued = 0;
      u32 wait_from = GetTickCount();
      while (!queued && GetTickCount() - wait_from < 200 && !stopped(session_seq)) {
        Sleep(5);
        queued = video_push(p, n, ms, key);
      }
      if (!queued) {
        video_drops++;
        if (key) {
          video_restart();
          if (video_push(p, n, ms, key)) { video_pushed++; mark_playing(); return; }
        }
        seek_key = 1;
        LOG("[player] the decoder queue is full: skip to the next key picture, %u so far; очередь %d", video_drops, frames_queued());
        return;
      }
    }
  }
  video_pushed++;
  mark_playing();
}
static void put_pairs(const short *pairs, int frames, u32 hz)
{
  if (hz < 8000) hz = 48000;
  audio_hz = hz;
  /* the ring is emptied only while the car's sound is ours; else the sound is let go and the pictures go by the clock */
  while (!sound_put(pairs, frames, 2, (int)hz, audio_ms)) {
    if (stopped(session_seq) || sound_state == SOUND_REFUSED || sound_state == SOUND_TAKEN || (sound_asked && sound_state == SOUND_IDLE)) { sound_flush(); break; }
    Sleep(10);
  }
  audio_part += (u32)frames * 1000u;
  audio_ms += audio_part / hz;                         /* the clock follows the stream rate, so 44.1 kHz is not played slow */
  audio_part %= hz;
  audio_frames += (u32)frames;
  if (!sound_asked && sound_waiting() > 500) { sound_asked = 1; sound_play(1); set_step("звук"); }
  mark_playing();
}
static void got_pairs(void *ctx, const short *pairs, int frames)
{
  (void)ctx;
  put_pairs(pairs, frames, aac_hz(dec));
}
static void got_mpeg(void *ctx, const short *pairs, int frames, int hz, u32 ms)
{
  (void)ctx;
  audio_ms = ms;
  audio_part = 0;
  put_pairs(pairs, frames, (u32)hz);
}
static void got_audio(void *ctx, const u8 *p, u32 n, u32 ms)
{
  (void)ctx;
  if (seek_gate) {
    int seek_off = (int)(ms - seek_gate);
    if (seek_off < -20000 || seek_off > 20000) return;
  }
  int off = (int)(ms - audio_ms);
  /* Keep the sound stamps on the stream time. A 200 ms window let the sample
   * count walk away from the picture stamps, and the two drifted apart. One
   * picture is 40 ms. The sound itself is not slowed. */
  if (off > 40 || off < -40) { audio_ms = ms; audio_part = 0; }
  if (!demux.audio_aac) { mp3_push(p, n, ms, got_mpeg, 0); return; }
  aac_bad += (u32)aac_push(dec, p, n, got_pairs, 0);
}

static void begin(void)
{
  ts_start(&demux, video_buf, audio_buf, got_video, got_audio, 0);
  aac_reset(dec);
  mp3_reset();
  audio_hz = 48000;
  video_on = any_video = sound_asked = 0;
  audio_ms = audio_part = aac_bad = segments_read = segments_begun = bytes_read = 0;
  last_http = playlist_ok = 0;
  video_pushed = audio_frames = video_drops = 0;
  seek_key = 0;
  seek_gate = 0;
  video_copy_clear();
  picture_upload_clear();
  frames_reset();
  segment_ms = shown_window = shown_rate = shown_total = 0;
  shown_tick = GetTickCount();
  decoder_w = decoder_h = 0;
  chosen_w = chosen_h = chosen_bw = 0;
  set_step("старт");
}
static void end(void)
{
  if (video_on) video_stop();
  video_on = 0;
  sound_play(0);
  sound_flush();
  sound_asked = 0;
}

static int read_segment(http *h, const char *url, int seq)
{
  where w;
  u32 net_ms = 0, mark;
  if (!split(url, &w)) return 0;
  mark = GetTickCount();
  int status = http_follow(h, &w.s, w.path, sizeof w.path, "");
  net_ms += GetTickCount() - mark;
  last_http = status;
  if (status != 200) { http_close(h); if (status > 0) { char t[64]; fmt(t, sizeof t, "сервер ответил %d", status); set_trouble(t); } else set_trouble(http_error(h)); return 0; }
  segments_begun++;
  set_step("сегмент");
  {
    int waits = 0;
    u32 began = GetTickCount();
    for (;;) {
      int r;
      /* A channel change on the car got 200 for the first segment and then stayed silent.
       * Россия 1 did the same on a later car log: the segment answered 200 and the body
       * did not finish. Eight seconds without a byte is enough to give that segment up. */
      if (GetTickCount() - began > 8000) { http_close(h); LOG("[player] the segment stopped arriving, %u bytes so far", bytes_read); return 0; }
      mark = GetTickCount();
      r = http_read(h, read_buf, READ, 15000);
      net_ms += GetTickCount() - mark;
      if (r == 0) break;
      if (r == -2 && !stopped(seq) && ++waits < 4) continue;
      if (r < 0 || stopped(seq)) { http_close(h); return 0; }
      waits = 0;
      began = GetTickCount();
      bytes_read += (u32)r;
      ts_push(&demux, read_buf, (u32)r);
    }
  }
  ts_end(&demux);
  http_done(h);
  segments_read++;
  segment_ms = net_ms;
  LOG("[player] segment download %u ms, %u bytes so far", segment_ms, bytes_read);
  return 1;
}

static void session(int seq, const char *url)
{
  static http *h;
  static char media_url[URL_MOST], seg_url[URL_MOST], open_url[URL_MOST];
  static media_list m;
  u32 n = 0, next = 0, quiet = GetTickCount();
  int status = 0, started = 0, failures = 0;
  if (!h && !(h = http_new(&stop_now))) return;
  /* A new channel, including Prev/Next, starts on a fresh connection and must reach the player. */
  http_close(h);
  player_leaving_host = 0;
  LOG("[player] the previous host is left");
  session_seq = seq;
  player_state = PLAYER_LOADING;
  set_trouble("");
  begin();
  str_copy(open_url, sizeof open_url, url);
  url = open_url;
  if (mp4_is_url(url)) {
    where w;
    set_step("фильм");
    film_session = 1;
    film_mark = GetTickCount();
    if (!split(url, &w)) { set_trouble("адрес фильма не читается"); player_state = PLAYER_ERROR; film_session = 0; return; }
    demux.audio_aac = 1;                               /* the MP4 reader hands AAC, not a transport stream */
    if (!mp4_play(h, url, &w.s, w.path, &stop_now, &paused, got_video, got_audio, 0)) {
      if (seq == want_seq && player_state != PLAYER_ERROR) {
        const char *why = mp4_why();
        set_trouble(why && why[0] ? why : "этот файл сейчас не играет");
        LOG("[player] mp4 open failed: %s", trouble);
        player_state = PLAYER_ERROR;
      }
    } else if (!stopped(seq)) {
      if (player_state == PLAYER_ERROR) LOG("[player] the film was closed: %s", trouble);
      else { LOG("[player] the film has ended"); player_state = PLAYER_IDLE; }
    }
    film_session = 0;
    end();
    return;
  }
  char *text = fetch(h, open_url, sizeof open_url, &n, &status);
  if (!text) { player_state = PLAYER_ERROR; LOG("[player] the playlist does not come: %d", status); return; }
  if (str_find(text, "#EXT-X-STREAM-INF") >= 0) {
    if (!choose(text, open_url, media_url, sizeof media_url)) { os_free(text); set_trouble("нет потока H.264, который декодер открывает"); player_state = PLAYER_ERROR; return; }
    os_free(text);
    text = 0;
  } else str_copy(media_url, sizeof media_url, open_url);
  while (!stopped(seq)) {
    while (paused && !stopped(seq)) { player_state = PLAYER_PAUSED; Sleep(40); }
    if (player_state == PLAYER_PAUSED && !paused) player_state = PLAYER_PLAYING;
    if (!text) text = fetch(h, media_url, sizeof media_url, &n, &status);
    if (!text) {
      /* A live playlist that stops answering ends the picture. Close the connection and ask again. */
      http_close(h);
      if (++failures >= 3) player_state = PLAYER_ERROR;
      for (int i = 0; i < 20 && !stopped(seq); i++) Sleep(100);
      continue;
    }
    read_media(text, &m);
    if (!m.n) { os_free(text); text = 0; set_trouble("в плейлисте нет сегментов"); player_state = PLAYER_ERROR; Sleep(2000); continue; }
    if (!started) { started = 1; next = m.n > 3 && !m.ended ? m.s[m.n - 3].seq : m.s[0].seq; LOG("[player] %d segments of %u ms, from number %u", m.n, m.target_ms, next); }
    int got = 0;
    for (int i = 0; i < m.n && !stopped(seq); i++) {
      if ((int)(m.s[i].seq - next) < 0) continue;
      if (m.s[i].discontinuity && segments_read) { LOG("[player] a break in the stream"); end(); begin(); }
      resolve(media_url, text + m.s[i].at, seg_url, sizeof seg_url);
      if (!read_segment(h, seg_url, seq)) {
        if (stopped(seq)) break;
        http_close(h);
        LOG("[player] the segment did not come, asking again");
        if (!read_segment(h, seg_url, seq)) {
          /* The same segment answered and then gave no body. Stay on it and the
           * channel never starts. Ask the playlist again from the next segment,
           * without waiting for another channel change. */
          failures++;
          next = m.s[i].seq + 1;
          LOG("[player] the segment is left, the next one is asked");
          break;
        }
      }
      next = m.s[i].seq + 1; got = 1; failures = 0; quiet = GetTickCount();
      mark_playing();
      if (segments_read == 1 || segments_read % 50 == 0) LOG("[player] %u segments, %u kB; AAC frames broken %u", segments_read, bytes_read >> 10, aac_bad);
    }
    os_free(text);
    text = 0;
    if (m.ended && !got) { LOG("[player] the stream has ended"); player_state = PLAYER_IDLE; break; }
    /* A live playlist that answers with no new segment can be a kept connection that stopped refreshing.
     * Close it so the next ask is a new request. The picture queue holds only about two seconds. */
    if (!got && !m.ended) {
      LOG("[player] the live playlist brought no new segment");
      http_close(h);
    }
    if (failures >= 3 || GetTickCount() - quiet > 4 * m.target_ms + 10000) { player_state = PLAYER_ERROR; if (!trouble[0]) set_trouble("поток прервался"); }
    /* A live playlist is asked again soon. Waiting half the target duration used to be 4 s on Россия К,
     * while the decoder queue and the sound ring hold only about 2.5 s, so the picture ran dry and then jumped. */
    u32 wait = got ? POLL_MS : 1000;
    for (u32 t = GetTickCount(); GetTickCount() - t < wait && !stopped(seq); ) Sleep(50);
  }
  if (text) os_free(text);
  end();
}

static DWORD player_thread(void *unused)
{
  static char url[URL_MOST];
  int seen = -1;
  (void)unused;
  touch_stack(20);                                     /* BearSSL's arithmetic has large frames */
  for (;;) {
    WaitForSingleObject(wake, 200);
    if (want_seq == seen) continue;
    lock_in(&lk); seen = want_seq; str_copy(url, sizeof url, want_url); stop_now = 0; lock_out(&lk);
    if (!url[0]) { player_leaving_host = 0; player_busy = 0; player_state = paused ? PLAYER_PAUSED : PLAYER_IDLE; continue; }
    player_busy = 1;
    if (mp4_is_url(url)) LOG("[player] a film, %u characters of address", (u32)strlen(url));
    else LOG("[player] a channel, %u characters of address", (u32)strlen(url));
    session(seen, url);
    player_leaving_host = 0;
    player_busy = 0;
    if (want_seq == seen && player_state == PLAYER_LOADING) player_state = PLAYER_ERROR;
  }
  return 0;
}

void player_start(void)
{
  lock_init(&lk);
  wake = CreateEventW(0, 0, 0, 0);
  video_buf = os_alloc(TS_VIDEO_MOST);
  audio_buf = os_alloc(TS_AUDIO_MOST);
  read_buf = os_alloc(READ);
  dec = os_alloc(aac_size());
  if (!video_buf || !audio_buf || !read_buf || !dec) { LOGE("[player] no memory for the player"); return; }
  aac_init(dec);
  thread_start("player", player_thread, 0, 256 * 1024, 248);
}

static void want(const char *url)
{
  lock_in(&lk);
  paused = 0;
  str_copy(want_url, sizeof want_url, url);
  stop_now = 1;
  player_leaving_host = 1;
  want_seq++;
  lock_out(&lk);
  SetEvent(wake);
}
void player_play(const char *url)
{
  static int sound_ready;
  if (!sound_ready) { sound_ready = 1; sound_start(); }     /* the car's sound is asked about only once something plays */
  if (video_state == VIDEO_HELD && play_count++ > 0) video_dare();     /* the first, at the app's start, leaves a held decoder alone */
  if (!play_count) play_count = 1;
  video_stop();                                          /* the old decoder is closed before the next stream starts */
  want(url);
}
void player_stop(void) { want(""); }
void player_pause(int paused_now)
{
  paused = paused_now;
  if (paused_now) { player_state = PLAYER_PAUSED; sound_play(0); }
  else if (want_url[0]) { player_state = PLAYER_PLAYING; sound_play(1); }
}
void player_seek(int ms)
{
  if (ms < 0) ms = 0;
  if (!mp4_can_seek()) return;
  /* The sound clock has to jump with the picture. A flushed clock stands at 0, and pictures
   * at the new place then stay in the future and are not shown. Stand the clock at the seek. */
  sound_seek((u32)ms);
  if (video_on) video_restart();
  audio_ms = (u32)ms;
  audio_part = 0;
  first_ms = (u32)ms;
  first_tick = GetTickCount();
  seek_gate = (u32)ms ? (u32)ms : 1;
  mp4_seek((u32)ms);
}
u32 player_time(void) { return mp4_can_seek() ? mp4_time() : player_clock(); }
u32 player_span(void) { return mp4_can_seek() ? mp4_span() : 0; }
int player_can_seek(void) { return mp4_can_seek(); }
void player_watch(void)
{
  u32 out = 0, copied = 0, plain = 0;
  static u32 live_shown, live_mark, live_clock, live_restart;
  if (paused) return;
  /* Sound kept playing while the picture stood still. Watch the pictures that were copied
   * for the screen, and the pictures the screen actually showed. The decoder can keep
   * handing pictures out after those copies have stopped. A restart is given time to open
   * again: starting it again at once left the screen on the last frame. */
  if (!film_session) {
    if (!picture_on || !video_on || player_state != PLAYER_PLAYING) { live_mark = 0; live_restart = 0; return; }
    video_picture_stats(&out, &copied, &plain);
    (void)copied;
    (void)plain;
    /* Россия К gave the decoder one picture and none came out. A restart then closed that
     * decoder before later pictures of the same segment could arrive. Wait until a picture
     * has come out, or until the decoder has been given several. */
    if (!out && video_pushed < 8) return;
    /* Copies can keep rising after the screen has stopped showing new pictures. Watch the pictures shown. */
    if (!live_mark || shown_total != live_shown) {
      live_shown = shown_total;
      live_mark = GetTickCount();
      live_clock = player_clock();
      return;
    }
    if (GetTickCount() - live_mark < 4000) return;
    if (live_restart && GetTickCount() - live_restart < 8000) return;
    if (player_clock() >= live_clock + 1500) LOG("[player] the picture stopped while the sound went on");
    else LOG("[player] the picture stopped and the sound clock did not move");
    video_restart();
    live_restart = GetTickCount();
    live_mark = live_restart;
    return;
  }
  if (player_state != PLAYER_LOADING && player_state != PLAYER_PLAYING) return;
  if (mp4_seek_failed())
    set_trouble("переход не удался");
  else if (str_eq(player_trouble(), "переход не удался"))
    set_trouble("");
  if (mp4_opening()) {
    static u32 seen_bytes;
    u32 got = mp4_read_bytes();
    if (got != seen_bytes) { seen_bytes = got; film_mark = GetTickCount(); }
    if (GetTickCount() - film_mark < 45000) return;
    LOG("[player] the film index stopped arriving");
    set_trouble("этот файл сейчас не играет");
    player_state = PLAYER_ERROR;
    stop_now = 1;
    return;
  }
  video_picture_stats(&out, &copied, &plain);
  if (out || audio_frames) {
    film_mark = GetTickCount();
    if (player_state == PLAYER_LOADING && out) mark_playing();
    return;
  }
  if (GetTickCount() - film_mark < 40000) return;
  LOG("[player] the film gave no picture and no sound");
  set_trouble("этот файл сейчас не играет");
  player_state = PLAYER_ERROR;
  stop_now = 1;
}
void player_picture(int on) { picture_on = on; }
void player_max_height(int height) { if (height > 0) frame_h = height; }
void player_frame(int w, int h) { if (w > 0 && h > 0) { frame_w = w; frame_h = h; } }
void player_variant(int w, int h, int bw) { chosen_w = w; chosen_h = h; chosen_bw = bw; }
void player_shown(void)
{
  u32 now = GetTickCount();
  shown_total++;
  shown_window++;
  if (now - shown_tick >= 1000) {
    shown_rate = shown_window;
    shown_window = 0;
    shown_tick = now;
  }
}

u32 player_clock(void)
{
  if (sound_state == SOUND_ON) return sound_ms();
  return any_video ? first_ms + (GetTickCount() - first_tick) - 800 : 0;      /* no sound: the pictures go by the clock, a little behind */
}
int player_frames(void) { return picture_on && video_on && video_due(player_clock()); }
const char *player_trouble(void) { return trouble; }
void player_detail(char *out, int cap)
{
  u32 shown = 0, skipped = 0, row_drops = 0, out_n = 0, copied = 0, plain = 0;
  static u32 told_tick;
  if (picture_on && GetTickCount() - shown_tick >= 1000) { shown_rate = shown_window; shown_window = 0; shown_tick = GetTickCount(); }
  video_counts(&shown, &skipped, &row_drops);
  video_picture_stats(&out_n, &copied, &plain);
  const char *v = !picture_on ? "не показывается" : video_state == VIDEO_HELD ? "декодер не тронут после сбоя" : video_state == VIDEO_BROKEN ? "декодер не работает" : video_on ? "декодер работает" : "ждёт";
  const char *s = sound_state == SOUND_ON ? "играет" : sound_state == SOUND_REFUSED ? "машина не дала звук" : sound_state == SOUND_TAKEN ? "звук забран" : sound_state == SOUND_ASKING ? "запрошен" : "нет";
  const char *where = step[0] ? step : "нет";
  fmt(out, cap, "шаг: %s; HTTP %d; плейлист %s; сегментов %u (начато %u); байт %u; сегмент %u мс; вариант %dx%d %d бит/с; декодер %dx%d; кадров/с %u; видео: %s, кадров %u (пропущено %u, ряд сброшено %u, в декодер %u, сброшено %u); очередь %d; декодер отдал %u; скопировано %u; без копии %u; копия %u мс; текстура %u мс; звук: %s, кадров AAC %u (ошибок %u)%s%s",
      where, last_http, playlist_ok ? "есть" : "нет", segments_read, segments_begun, bytes_read, segment_ms,
      chosen_w, chosen_h, chosen_bw, decoder_w, decoder_h, shown_rate,
      v, shown, skipped, row_drops, video_pushed, video_drops, frames_queued(), out_n, copied, plain, video_copy_ms(), picture_upload_ms(), s, audio_frames, aac_bad,
      (trouble[0] || mp4_seek_failed()) ? "; " : "", mp4_seek_failed() ? "переход не удался" : (trouble[0] ? trouble : ""));
  if (video_on && GetTickCount() - told_tick >= 1000) {
    told_tick = GetTickCount();
    LOG("[player] очередь %d; декодер отдал %u; скопировано %u; без копии %u; сброшено %u; кадров/с %u; копия %u мс; текстура %u мс",
        frames_queued(), out_n, copied, plain, video_drops, shown_rate, video_copy_ms(), picture_upload_ms());
  }
}
