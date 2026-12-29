/* SPDX-License-Identifier: GPL-3.0-or-later
 * frames.c - the decoder's input queue, and the short row of pictures that wait for their time.
 * When the row is full the oldest picture that is not on the screen is dropped, so the decoder
 * gets its buffer back and the player thread is not held. A picture whose time has not come
 * stays in the row; the screen asks for a redraw only when video_due says one is due.
 * A picture that is already far behind the sound clock is not shown just because it is the only
 * one waiting: it is left out, and the picture on the screen stays until a nearer picture comes. */
#include "unit.h"

#define SLOTS 64                                       /* 2.5 s at 25 pictures a second */
static struct { u8 *p; u32 n, cap, ms; int key; } slot[SLOTS];
static u32 slot_in, slot_out;

#define PICTURES 6
static struct { u8 *p; u32 ms; } row_of[PICTURES];
static u32 row_room, made, seen, any_seen, decoded, skipped, row_drops;
static int pic_w, pic_h;
static volatile int live, wanted;
static lock lk;
static int ready;
static HANDLE wake;

#define waiting() (made - seen - 1)
static int row_full(void) { return made - seen >= PICTURES; }

static void ensure(void)
{
  if (ready) return;
  lock_init(&lk);
  made = 1;
  ready = 1;
}

void frames_wake(HANDLE event) { wake = event; }
void frames_want(int on) { ensure(); lock_in(&lk); wanted = on; if (!on) slot_out = slot_in; lock_out(&lk); }
void frames_live(int on) { ensure(); lock_in(&lk); live = on; if (!on) { seen = made - 1; any_seen = 0; } lock_out(&lk); }

void frames_reset(void)
{
  ensure();
  lock_in(&lk);
  slot_out = slot_in;
  seen = made - 1;
  any_seen = 0;
  decoded = skipped = row_drops = 0;
  lock_out(&lk);
}

int video_push(const u8 *p, u32 n, u32 ms, int key)
{
  int ok = 0;
  ensure();
  lock_in(&lk);
  if (!wanted) ok = 1;                                 /* nobody will see it */
  else if (slot_in - slot_out < SLOTS) {
    u32 i = slot_in % SLOTS;
    ok = 1;
    if (slot[i].cap < n) {
      u32 cap = (n + 16384) & ~16383u;
      if (slot[i].p) ihu_free(slot[i].p);
      slot[i].p = ihu_alloc(cap);
      slot[i].cap = slot[i].p ? cap : 0;
    }
    if (slot[i].cap >= n) { copy_fast(slot[i].p, p, n); slot[i].n = n; slot[i].ms = ms; slot[i].key = key; slot_in++; }
    else LOGE("[video] no memory for a picture of %u bytes", n);
  }
  lock_out(&lk);
  if (wake) SetEvent(wake);
  return ok;
}

int frames_queued(void)
{
  int n;
  ensure();
  lock_in(&lk); n = (int)(slot_in - slot_out); lock_out(&lk);
  return n;
}

int frames_peek(const u8 **p, u32 *n, u32 *ms, int *key)
{
  u32 i;
  ensure();
  lock_in(&lk);
  if (slot_in == slot_out) { lock_out(&lk); return 0; }
  i = slot_out % SLOTS;
  *p = slot[i].p; *n = slot[i].n; *ms = slot[i].ms; *key = slot[i].key;
  lock_out(&lk);
  return 1;
}

void frames_pop(void)
{
  ensure();
  lock_in(&lk); if (slot_out != slot_in) slot_out++; lock_out(&lk);
}

/* The input queue keeps the pictures that arrived first. When the decoder is behind, those are the
 * old ones, and a full queue drops the newest. Drop the late ones up to a later key picture, so the
 * decoder can start again near the sound clock. */
int frames_catch_up(u32 clock, u32 late_ms)
{
  int dropped = 0;
  ensure();
  if (!clock) return 0;
  lock_in(&lk);
  while (slot_in - slot_out > 1) {
    u32 i = slot_out % SLOTS, k;
    int later_key = 0;
    if ((int)(clock - slot[i].ms) <= (int)late_ms) break;
    for (k = slot_out + 1; k != slot_in; k++) if (slot[k % SLOTS].key) { later_key = 1; break; }
    if (!later_key) break;
    slot_out++;
    dropped++;
  }
  lock_out(&lk);
  return dropped;
}

int frames_shown(void)
{
  int r;
  ensure();
  lock_in(&lk); r = any_seen; lock_out(&lk);
  return r;
}

void frames_left_out(void)
{
  ensure();
  lock_in(&lk); decoded++; skipped++; lock_out(&lk);
}

/* lk held. The picture on the screen stays. The oldest one waiting behind it leaves, and its buffer is reused. */
static void drop_waiting(int left_out)
{
  u8 *buf;
  u32 i;
  if (!waiting()) return;
  buf = row_of[(seen + 1) % PICTURES].p;
  for (i = seen + 1; i + 1 < made; i++) row_of[i % PICTURES] = row_of[(i + 1) % PICTURES];
  made--;
  row_of[made % PICTURES].p = buf;
  if (left_out) skipped++; else row_drops++;
}

u8 *frames_place(int w, int h)
{
  u32 need = (u32)w * (u32)h * 3 / 2;
  ensure();
  if (w <= 0 || h <= 0 || !need) return 0;
  lock_in(&lk);
  if (!live) { lock_out(&lk); return 0; }
  if (row_room < need) {
    any_seen = 0;
    seen = made - 1;
    row_room = need;
    for (int i = 0; i < PICTURES; i++) if (!(row_of[i].p = ihu_alloc(need))) row_room = 0;
    if (!row_room) { lock_out(&lk); LOGE("[video] no memory for pictures"); return 0; }
  }
  while (row_full()) drop_waiting(0);
  lock_out(&lk);
  return row_of[made % PICTURES].p;
}

void frames_commit(u32 ms, int w, int h)
{
  ensure();
  lock_in(&lk);
  if (live) { pic_w = w; pic_h = h; row_of[made % PICTURES].ms = ms; made++; decoded++; }
  lock_out(&lk);
}

u32 frames_decoded(void) { return decoded; }

int video_ready(void)
{
  int r;
  if (!ready) return 0;
  lock_in(&lk); r = (int)waiting(); lock_out(&lk);
  return r;
}

static int far_behind(u32 picture_ms, u32 clock)
{
  return clock && (int)(clock - picture_ms) > VIDEO_LATE_MS;
}

int video_due(u32 ms)
{
  int r = 0;
  if (!ready) return 0;
  lock_in(&lk);
  if (waiting() && !any_seen) r = 1;
  else if (waiting() && (int)(row_of[(seen + 1) % PICTURES].ms - ms) <= 0 && !far_behind(row_of[(seen + 1) % PICTURES].ms, ms)) r = 1;
  else if (waiting() && far_behind(row_of[(seen + 1) % PICTURES].ms, ms)) r = 1; /* take it off the row, do not show it */
  lock_out(&lk);
  return r;
}

const u8 *video_take(u32 ms, const u8 **uv, int *w, int *h, int *fresh)
{
  const u8 *r = 0;
  u32 newest = 0;
  int steps = 0;
  *fresh = 0;
  if (!ready) return 0;
  lock_in(&lk);
  /* A waiting picture far behind the clock is left out. Showing it, even when it is the only one
   * waiting, keeps the picture on the screen behind the sound. The picture already shown stays. */
  if (any_seen) while (waiting() && far_behind(row_of[(seen + 1) % PICTURES].ms, ms)) drop_waiting(1);
  if (!any_seen && waiting()) newest = seen + 1;
  else for (u32 i = seen + 1; i < made; i++) {
    if ((int)(row_of[i % PICTURES].ms - ms) > 0) break;
    newest = i;
  }
  if (newest) {
    for (; seen < newest; seen++, steps++) if (steps) skipped++;
    any_seen = 1;
    *fresh = 1;
  }
  if (any_seen) { r = row_of[seen % PICTURES].p; *w = pic_w; *h = pic_h; *uv = r + pic_w * pic_h; }
  lock_out(&lk);
  return r;
}

void video_counts(u32 *shown, u32 *left_out, u32 *dropped)
{
  *shown = decoded - skipped - row_drops;
  *left_out = skipped;
  *dropped = row_drops;
}
