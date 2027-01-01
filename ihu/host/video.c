/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), src/video.c, whose dealings with the decoder are from Android Auto+ (aaayd); GPL-3.0. Unchanged:
 * unit.h gives it the services it expects. */
/* video.c - the unit's own H.264 decoder (Renesas OpenMAX IL, libomxr_core.dll), and the pictures it makes.
 * The dealings with the decoder are from Android Auto+ (aaayd), where they run in cars. There the newest picture is shown at once;
 * here each has a time, and they wait in a short row until it comes:
 *
 *   player -> queue -> [decoder thread] -> OMX -> [picture thread]: copy -> row of pictures -> the drawing thread
 *
 * When the row is full the oldest waiting picture is dropped and the decoder buffer goes back. The parameter numbers and structures were read out of the unit's DLLs.
 * Structures are arrays of 32-bit words here. */
#include "unit.h"
#include "player.h"

/* ---- what is asked for ---- */
static struct { int w, h; } want, now;                 /* now: what the open decoder was opened for */
static volatile int asked, wanted;                     /* asked: counts video_start and video_stop; wanted: 1 after a start */
static lock lk;
static HANDLE work, room, state_event, filled_event;
volatile int video_state;

static volatile int picture_mode, taking;              /* taking: the picture thread has a buffer of the decoder in its hands */
static u32 copy_ms;                                    /* the last copy out of the decoder, for the diagnostics */
static u32 pictures_out, pictures_copied, pictures_plain;
u32 video_copy_ms(void) { return copy_ms; }
void video_copy_clear(void) { copy_ms = 0; pictures_out = pictures_copied = pictures_plain = 0; }
void video_picture_stats(u32 *out, u32 *copied, u32 *plain)
{
  *out = pictures_out; *copied = pictures_copied; *plain = pictures_plain;
}

/* the times of the pictures that are inside the decoder. They go in in the order of the stream and come out in the order they are shown, so
 * the next one out has the smallest */
#define INSIDE 64
static u32 inside[INSIDE];
static int insides;
static void time_in(u32 ms) { lock_in(&lk); if (insides < INSIDE) inside[insides++] = ms; lock_out(&lk); }
static u32 time_out(u32 told)                          /* told: what the decoder says, if it passes times on. Smaller ones were left out by it */
{
  int least = -1;
  u32 r = told;
  lock_in(&lk);
  for (int i = 0; i < insides; i++) if (inside[i] == told) least = i;
  if (least < 0) for (int i = 0; i < insides; i++) if (least < 0 || inside[i] < inside[least]) least = i;
  if (least >= 0) {
    /* Remove only this picture. A stream with B pictures leaves earlier times
     * in the decoder until those pictures come out. Dropping every earlier time
     * here gave the later pictures the wrong stamp, and the sound clock then
     * walked away from the picture. */
    r = inside[least];
    inside[least] = inside[--insides];
  }
  lock_out(&lk);
  return r;
}

enum { STATE_LOADED = 1, STATE_IDLE = 2, STATE_RUN = 3, CMD_STATE = 0 };
enum { P_VIDEO_INIT = 0x01000004, P_PORT = 0x02000001, P_FORMAT = 0x06000001, P_STORE_UNIT = 0x7F005000 };
enum { FLAG_EOS = 1, FLAG_END_OF_FRAME = 0x10, NV12 = 0x15, TRY_LATER = (int)0x80001011 };

typedef struct {                                       /* OMX_BUFFERHEADERTYPE */
  u32 size, version; u8 *data; u32 room, filled, offset; void *app, *platform, *in_private, *out_private, *mark, *mark_data;
  u32 ticks, pad, time_lo, time_hi, flags, out_port, in_port;
} omx_buffer;
typedef char buffer_check[__builtin_offsetof(omx_buffer, flags) == 0x40 && __builtin_offsetof(omx_buffer, ticks) == 0x30 ? 1 : -1];
typedef struct omx {                                   /* OMX_COMPONENTTYPE */
  u32 size, version; void *component, *app; void *get_version;
  int (*command)(struct omx *, u32, u32, void *);
  int (*get)(struct omx *, u32, void *); int (*set)(struct omx *, u32, void *);
  void *get_config, *set_config, *extension; int (*state)(struct omx *, u32 *); void *tunnel, *use;
  int (*allocate)(struct omx *, omx_buffer **, u32, void *, u32); int (*release)(struct omx *, u32, omx_buffer *);
  int (*empty)(struct omx *, omx_buffer *); int (*fill)(struct omx *, omx_buffer *);
} omx;
typedef char omx_check[__builtin_offsetof(omx, command) == 0x14 && __builtin_offsetof(omx, allocate) == 0x38 && __builtin_offsetof(omx, empty) == 0x40 ? 1 : -1];

/* ---- the decoder ---- */
static struct {
  HANDLE dll; int (*init)(void), (*deinit)(void), (*get)(omx **, const char *, void *, void *), (*release)(omx *), (*log_mode)(u32);
} lib;
static omx *dec;
static volatile u32 at_state;
static volatile int broken;                            /* errors since the last picture */
#define PORT_WORDS 24
static u32 port[2][PORT_WORDS];
static u32 first_port;
#define MOST 32
static omx_buffer *in_all[MOST], *out_all[MOST];
static omx_buffer *in_free[MOST], *out_full[64];
static volatile u32 in_put, in_got, out_put, out_got;
static u32 fed, fed_bytes, ready_told;

static int on_omx_event(omx *h, void *app, u32 event, u32 a, u32 b, void *p)
{
  (void)h; (void)app; (void)p;
  if (event == 0) { LOGD("[video] done: command %u, %u", a, b); if (a == CMD_STATE) { at_state = b; SetEvent(state_event); } }
  else if (event == 1) { LOGE("[video] the decoder reports error %x (%u)", a, b); if (a != 0x80001005u) broken++; }
  else if (event == 3) LOG("[video] the decoder has new settings for port %u (%x)", a, b);
  else LOGD("[video] decoder event %u: %x %x", event, a, b);
  return 0;
}
static int on_emptied(omx *h, void *app, omx_buffer *b) { (void)h; (void)app; lock_in(&lk); in_free[in_put++ % MOST] = b; lock_out(&lk); SetEvent(room); return 0; }
static int on_filled(omx *h, void *app, omx_buffer *b) { (void)h; (void)app; lock_in(&lk); out_full[out_put++ % 64] = b; lock_out(&lk); SetEvent(filled_event); return 0; }
static void *const callbacks[3] = { (void *)on_omx_event, (void *)on_emptied, (void *)on_filled };

static int go_to(u32 state, const char *name)
{
  ResetEvent(state_event);
  int e = dec->command(dec, CMD_STATE, state, 0);
  LOGD("[video] to state %s: %x", name, e);
  return e;
}
static int reached(u32 state, const char *name)
{
  for (u32 t = GetTickCount(); GetTickCount() - t < 2000; ) { if (at_state == state) return 1; WaitForSingleObject(state_event, 50); }
  LOGE("[video] the decoder does not reach the state %s", name);
  return 0;
}

static void show_port(const char *when, const u32 *p)
{
  LOG("[video] port %u, %s: %u buffers (at least %u) of %u bytes, %ux%u, row %d, rows %u, coding %x, colour %x", p[2], when, p[4], p[5], p[6], p[12], p[13], (int)p[14], p[15], p[19], p[20]);
}

static int shut(void)
{
  if (!dec) return 0;
  LOG("[video] closing the decoder, %u pictures were given to it, %u kB", fed, fed_bytes >> 10);
  if (at_state == STATE_RUN && !go_to(STATE_IDLE, "idle")) reached(STATE_IDLE, "idle");
  if (at_state == STATE_IDLE) go_to(STATE_LOADED, "loaded");
  lock_in(&lk); picture_mode = 0; lock_out(&lk);
  frames_live(0);
  for (u32 t = GetTickCount(); taking; Sleep(1)) if (GetTickCount() - t > 1000) { LOGE("[video] the picture thread does not let go of a buffer"); break; }
  for (int i = 0; i < MOST; i++) {
    if (in_all[i]) dec->release(dec, first_port, in_all[i]);
    if (out_all[i]) dec->release(dec, first_port + 1, out_all[i]);
    in_all[i] = out_all[i] = 0;
  }
  reached(STATE_LOADED, "loaded");
  int e = lib.release(dec), f = lib.deinit ? lib.deinit() : 0;
  LOGD("[video] released: %x %x", e, f);
  dec = 0;
  return 0;
}

#define TRY(what, call) do { int e_ = (call); LOGD("[video] " what ": %x", e_); if (e_) { LOGE("[video] " what " failed: %x", e_); return 0; } } while (0)

static int open_decoder(int w, int h)
{
  u32 init[4] = { 16, 0 }, unit[4] = { 16, 0 };
  if (!lib.dll) {
    if (!(lib.dll = dll_load("libomxr_core.dll"))) return 0;      /* an IHU 3.0 has another decoder, see README.md */
    lib.init = dll_function(lib.dll, "OMX_Init"); lib.deinit = dll_function(lib.dll, "OMX_Deinit");
    lib.get = dll_function(lib.dll, "OMX_GetHandle"); lib.release = dll_function(lib.dll, "OMX_FreeHandle"); lib.log_mode = dll_function(lib.dll, "OMXR_SetLogMode");
    if (!lib.init || !lib.get || !lib.release) { lib.dll = 0; return 0; }
  }
  if (lib.log_mode) lib.log_mode(0);
  broken = 0; at_state = STATE_LOADED;
  in_put = in_got = out_put = out_got = 0; fed = fed_bytes = ready_told = 0;
  TRY("OMX_Init", lib.init());
  TRY("OMX_GetHandle", lib.get(&dec, "OMX.RENESAS.VIDEO.DECODER.H264", 0, (void *)callbacks));
  if (!dec) return 0;
  TRY("video ports", dec->get(dec, P_VIDEO_INIT, init));
  first_port = init[3];
  LOGD("[video] %u ports from %u", init[2], init[3]);
  for (u32 i = 0; i < 2; i++) {
    u32 *p = port[i];
    memset(p, 0, sizeof port[i]);
    p[0] = 0x60; p[2] = first_port + i;
    TRY("port settings", dec->get(dec, P_PORT, p));
    show_port("as it was", p);
    p[12] = (u32)w; p[13] = (u32)h;
    if (i) { p[14] = (u32)((w + 31) & ~31); p[15] = (u32)((h + 31) & ~31); p[20] = NV12; }
    TRY("port settings wanted", dec->set(dec, P_PORT, p));
  }
  u32 f[7] = { 0x1C, 0, first_port + 1, 0, 0, NV12, 0 };
  int e = dec->set(dec, P_FORMAT, f);
  LOGD("[video] output colour NV12: %x", e);
  unit[2] = first_port;
  e = dec->get(dec, P_STORE_UNIT, unit);
  if (!e) { unit[3] = 0; e = dec->set(dec, P_STORE_UNIT, unit); }
  LOGD("[video] whole pictures at a time: %x", e);
  for (u32 i = 0; i < 2; i++) { port[i][0] = 0x60; port[i][2] = first_port + i; TRY("port settings read back", dec->get(dec, P_PORT, port[i])); show_port("now", port[i]); }
  if (port[0][4] > MOST || port[1][4] > MOST || !port[0][4] || !port[1][4]) { LOGE("[video] a number of buffers that cannot be"); return 0; }

  if (go_to(STATE_IDLE, "idle")) return 0;
  for (u32 k = 0; k < 2; k++) for (u32 i = 0; i < port[k][4]; i++) {
    omx_buffer *b = 0;
    int r = dec->allocate(dec, &b, first_port + k, 0, port[k][6]);
    if (r || !b) { LOGE("[video] buffer %u of port %u: %x", i, first_port + k, r); return 0; }
    if (!i) LOGD("[video] buffers of port %u: header size %x version %x, %u bytes at %x", first_port + k, b->size, b->version, b->room, (u32)b->data);
    (k ? out_all : in_all)[i] = b;
    if (!k) { lock_in(&lk); in_free[in_put++ % MOST] = b; lock_out(&lk); }
  }
  if (!reached(STATE_IDLE, "idle")) return 0;
  if (go_to(STATE_RUN, "running") || !reached(STATE_RUN, "running")) return 0;
  lock_in(&lk); picture_mode = 1; lock_out(&lk);
  frames_live(1);
  for (u32 i = 0; i < port[1][4]; i++) {
    int r = dec->fill(dec, out_all[i]);
    if (r) { LOGE("[video] giving output buffer %u: %x", i, r); return 0; }
  }
  LOG("[video] the decoder runs");
  return 1;
}

static omx_buffer *free_input(int turn)
{
  for (u32 t = GetTickCount(); GetTickCount() - t < 1000 && turn == asked; ) {
    omx_buffer *b = 0;
    lock_in(&lk); if (in_got != in_put) b = in_free[in_got++ % MOST]; lock_out(&lk);
    if (b) return b;
    WaitForSingleObject(room, 50);
  }
  if (turn == asked) LOGE("[video] the decoder has not taken a picture for a second");
  return 0;
}

/* one picture, in pieces if it is larger than a buffer */
static int give(const u8 *p, u32 all, u32 ms, int turn)
{
  u32 at = 0;
  u64 us = (u64)ms * 1000u;
  time_in(ms);
  while (at < all) {
    omx_buffer *q = free_input(turn);
    if (!q) return 0;
    u32 n = all - at < q->room ? all - at : q->room;
    copy_fast(q->data, p + at, n);
    at += n;
    q->filled = n; q->offset = 0; q->ticks = 0;
    q->time_lo = (u32)us; q->time_hi = (u32)(us >> 32);
    q->flags = at == all ? FLAG_END_OF_FRAME : 0;
    int e;
    for (int i = 0; (e = dec->empty(dec, q)) == TRY_LATER && i < 100; i++) Sleep(5);
    if (e) {
      LOGE("[video] the decoder does not take %u bytes: %x", n, e);
      lock_in(&lk); in_free[in_put++ % MOST] = q; lock_out(&lk);
      return 0;
    }
  }
  fed++; fed_bytes += all;
  return 1;
}

/* ---- care: this decoder is shared with the car's own programs, and a unit has restarted before while an app was at it ----
 * A small file is written before it is opened, straight to the disk, and taken away when it has run for a while. Is it still there at
 * the next start, then the decoder is left alone until the user wants it all the same: no unit restarts again and again. */
static volatile int hold;
static int marked;
static void marker(wchar_t *w) { wsprintfW(w, L"%sdecoder.try", g_data); }
static void mark(int on)
{
  wchar_t w[320];
  DWORD put;
  if (on == marked) return;
  marked = on;
  marker(w);
  if (!on) { DeleteFileW(w); return; }
  log_flush();
  HANDLE h = CreateFileW(w, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | 0x80000000u, 0);     /* FILE_FLAG_WRITE_THROUGH */
  if (h == INVALID_HANDLE_VALUE) return;
  WriteFile(h, "1", 1, &put, 0);
  FlushFileBuffers(h);
  CloseHandle(h);
}
void video_check(void)
{
  wchar_t w[320];
  marker(w);
  if (!ihu_file_exists(w)) return;
  hold = marked = 1;
  video_state = VIDEO_HELD;
  LOGE("[video] the last run ended while the decoder was starting: it is left alone until play is pressed once more");
}
void video_dare(void) { LOG("[video] the user wants the decoder all the same"); hold = 0; video_state = VIDEO_FINE; }

/* ---- the thread that feeds the decoder ---- */
static DWORD decoder(void *unused)
{
  int turn = 0, open = 0, bad = 0, again = 0;          /* open: 1 it runs, -1 it does not work */
  u32 opened = 0, before = 0;
  (void)unused;
  touch_stack(16);
  for (;;) {
    WaitForSingleObject(work, 250);
    if (turn != asked) {
      turn = asked;
      shut();
      if (!hold) mark(0);
      open = bad = again = 0;
    }
    if (open > 0 && marked && frames_decoded() - before >= 30 && GetTickCount() - opened > 5000) mark(0);
    if (open > 0 && fed >= 3 && frames_decoded() == before && GetTickCount() - opened > 6000) {
      LOGE("[video] %u pictures went in and none has come out", fed);
      open = -1; video_state = VIDEO_BROKEN; shut(); mark(0);
    }
    while (wanted && turn == asked) {
      const u8 *p;
      u32 n, ms;
      int key;
      if (!frames_peek(&p, &n, &ms, &key)) break;
      /* the slot is ours until frames_pop */
      if (!open && key && !hold) {
        lock_in(&lk); now = want; insides = 0; lock_out(&lk);
        marked = 0; mark(1);
        opened = GetTickCount(); before = frames_decoded();
        open = open_decoder(now.w, now.h) ? 1 : -1;
        if (open < 0) { LOGE("[video] there will be no picture"); video_state = VIDEO_BROKEN; shut(); mark(0); }
      }
      if (open > 0) {
        if (fed < 3) { char h[80]; LOGD("[video] picture %u, %u bytes, time %u: %s", fed, n, ms, hex_text(h, sizeof h, p, n, 16)); }
        if (give(p, n, ms, turn)) bad = 0; else if (turn == asked) bad++;
        if (bad > 3 || broken > 20) {
          shut(); bad = 0;
          if (++again > 5) { LOGE("[video] the decoder fails again and again"); open = -1; video_state = VIDEO_BROKEN; mark(0); }
          else { LOGE("[video] the decoder is started anew, at the next picture that allows it"); open = 0; }
        }
      }
      if (turn == asked) frames_pop();
      if (open > 0 && marked && frames_decoded() - before >= 30 && GetTickCount() - opened > 5000) mark(0);
    }
  }
  return 0;
}

/* ---- the thread that takes the pictures ---- */
static u32 picture_ms(const omx_buffer *b)
{
  return time_out((u32)(((u64)b->time_hi << 32 | b->time_lo) >> 3) / 125u);
}

/* A picture whose time has not come is copied so the screen can show it then.
 * A late picture is copied when it is newer than the picture already copied.
 * The old rule copied a late picture only when the next waiting picture was still
 * in the future. The decoder has a few output buffers. Once the sound clock was
 * ahead, every late picture saw another late picture behind it, so none was copied.
 * The decoder kept handing pictures out and the sound kept moving. The screen stayed
 * on the last copied frame. */
static u32 copied_ms;
static int copied_any;
static int picture_shown(u32 ms)
{
  u32 clock = player_clock();
  if ((int)(ms - clock) > 0) return 1;
  if (!copied_any || (int)(ms - copied_ms) > 0) return 1;
  /* A time that jumped backward is a new sequence. Holding the old copied time left the screen on one frame. */
  return (int)(copied_ms - ms) > 1000;
}

static int keep(const omx_buffer *b, u32 ms)
{
  const u32 *p = port[1];
  u32 line = p[14], lines = p[15] ? p[15] : p[13], w = (u32)now.w, h = (u32)now.h, t;
  static u32 most, sum, count, told;
  if (!line) line = (w + 31) & ~31u;
  if (b->room && line * lines + line * h / 2 > b->room) { LOGE("[video] a picture smaller than it should be: %u bytes, row %u, rows %u", b->room, line, lines); return 0; }
  u8 *placed = frames_place((int)w, (int)h);
  if (!placed) return 0;
  const u8 *y = b->data + b->offset, *uv = y + line * lines;
  u8 *o = placed;
  t = GetTickCount();
  if (line == w) {                                     /* 720p asks for 736 rows: the colour plane starts after those, not after 720 */
    copy_fast(o, y, w * h);
    copy_fast(o + w * h, uv, w * h / 2);
  } else {
    for (u32 i = 0; i < h; i++, y += line, o += w) copy_fast(o, y, w);
    for (u32 i = 0; i < h / 2; i++, uv += line, o += w) copy_fast(o, uv, w);
  }
  t = GetTickCount() - t;
  copy_ms = t;
  if (picture_mode) {
    frames_commit(ms, (int)w, (int)h);
    copied_ms = ms;
    copied_any = 1;
  }
  if (t > most) most = t;
  sum += t;
  if (!told) { told = 1; LOG("[video] taking a picture over: %u ms", t); }
  if (++count == 300) { LOG("[video] taking a picture over: %u ms on average, %u at most", sum / 300, most); count = sum = most = 0; }
  return 1;
}

/* The decoder's own stamp, in ms. 0 means the decoder did not pass the time on. */
static u32 told_ms(const omx_buffer *b)
{
  return (u32)(((u64)b->time_hi << 32 | b->time_lo) >> 3) / 125u;
}

static DWORD taker(void *unused)
{
  (void)unused;
  touch_stack(8);
  for (;;) {
    WaitForSingleObject(filled_event, 250);
    for (;;) {
      omx_buffer *b = 0, *next = 0;
      int run;
      lock_in(&lk);
      run = picture_mode;
      if (out_got != out_put) b = out_full[out_got++ % 64];
      if (b && out_got != out_put) next = out_full[out_got % 64];
      taking = b && run;
      lock_out(&lk);
      if (!b) break;
      if (!run) continue;
      if (b->filled) {
        u32 ms, clock, next_ms;
        int late, newer_due;
        if (!ready_told) { ready_told = 1; LOG("[video] the first picture has come out: %u bytes, flags %x, time %u %u us", b->filled, b->flags, b->time_hi, b->time_lo); }
        broken = 0;                                    /* it copes */
        ms = picture_ms(b);
        pictures_out++;
        clock = player_clock();
        late = (int)(ms - clock) <= 0;
        next_ms = next && next->filled ? told_ms(next) : 0;
        /* A late picture is copied when it is the newest one the sound has reached.
         * If a newer picture is already out and is also due, this one will not be shown.
         * Copying it holds a decoder buffer. On 720p that copy is the long one, and the
         * picture then stutters. A late picture with nothing newer due is still copied.
         * The old 160 ms drop is not used. */
        newer_due = late && next_ms && (int)(next_ms - clock) <= 0 && (int)(next_ms - ms) > 0;
        if (!newer_due && picture_shown(ms)) {
          /* The row is short. Dropping a picture that is still waiting for the sound
           * clock made the car drop more than a thousand pictures and the picture stutter.
           * Wait until the screen has taken one. The sound is not slowed. */
          u32 wait_from = GetTickCount();
          /* Holding this output buffer while the row is full stalls the decoder, and the
           * input queue of 64 then fills on 1024×576. Wait one picture time, then give the
           * buffer back. The old 160 ms drop of a late picture is not used. */
          while (frames_full() && picture_mode && GetTickCount() - wait_from < 40) Sleep(2);
          if (keep(b, ms)) pictures_copied++;
          else pictures_plain++;
        } else pictures_plain++;                       /* the buffer goes back at once, without a copy */
      } else LOGD("[video] an empty buffer has come out, flags %x", b->flags);
      b->filled = 0; b->offset = 0; b->flags = 0;
      int e = picture_mode ? dec->fill(dec, b) : 0;
      if (e && picture_mode) LOGE("[video] giving an output buffer back: %x", e);
      taking = 0;
    }
  }
  return 0;
}

static int sar_w = 1, sar_h = 1;
void video_sar(int w, int h) { sar_w = w > 0 ? w : 1; sar_h = h > 0 ? h : 1; }
void video_sar_of(int *w, int *h) { *w = sar_w; *h = sar_h; }

void video_start(int w, int h)
{
  if (!work) {
    lock_init(&lk);
    room = CreateEventW(0, 0, 0, 0); state_event = CreateEventW(0, 0, 0, 0); filled_event = CreateEventW(0, 0, 0, 0); work = CreateEventW(0, 0, 0, 0);
    frames_wake(work);
    thread_start("decoder", decoder, 0, 256 * 1024, 246);
    thread_start("pictures", taker, 0, 128 * 1024, 246);
  }
  LOG("[video] a stream of %dx%d", w, h);
  lock_in(&lk);
  want.w = w; want.h = h;
  wanted = 1; asked++;
  lock_out(&lk);
  frames_reset();
  frames_want(1);
  frames_live(picture_mode);
  copied_any = 0;
  video_copy_clear();
  if (!hold) video_state = VIDEO_FINE;
  SetEvent(work);
}

void video_restart(void)
{
  if (!work || !wanted) return;
  LOG("[video] the decoder starts again at the next key picture");
  lock_in(&lk); asked++; lock_out(&lk);
  frames_reset();
  frames_want(1);
  frames_live(0);
  copied_any = 0;
  video_copy_clear();
  SetEvent(work);
}

void video_stop(void)
{
  if (!work || !wanted) return;
  lock_in(&lk); wanted = 0; asked++; lock_out(&lk);
  frames_want(0);
  frames_live(0);
  SetEvent(work);
}
