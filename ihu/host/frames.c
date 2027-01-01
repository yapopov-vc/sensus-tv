/* SPDX-License-Identifier: GPL-3.0-or-later
 * frames.c - the decoder's input queue, and the short row of pictures that wait for their time.
 * When the row is full the oldest picture that is not on the screen is dropped, so the decoder
 * gets its buffer back and the player thread is not held. A picture whose time has not come
 * stays in the row; the screen asks for a redraw only when video_due says one is due. */
#include "unit.h"

#define SLOTS 64                                       /* 2.5 s at 25 pictures a second */
static struct { u8 *p; u32 n, cap, ms; int key; } slot[SLOTS];
static u32 slot_in, slot_out;

#define PICTURES 8                                       /* the unit gives this app 32 MB; 8 pictures of 1024x576 fit */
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

/* lk held. The picture on the screen stays, and so do the waiting pictures nearest their time.
 * The newest waiting picture leaves, and its buffer is reused. */
static void drop_waiting(void)
{
  if (!waiting()) return;
  made--;
  row_drops++;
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
  /* Keep the pictures nearest their time. Dropping the oldest waiting picture
   * threw away the one about to be shown, and the screen stayed on one frame
   * while copies continued. */
  while (row_full()) drop_waiting();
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

int frames_full(void)
{
  int r;
  if (!ready) return 0;
  lock_in(&lk); r = row_full(); lock_out(&lk);
  return r;
}

int video_due(u32 ms)
{
  int r = 0;
  if (!ready) return 0;
  lock_in(&lk); r = waiting() && (!any_seen || (int)(row_of[(seen + 1) % PICTURES].ms - ms) <= 0); lock_out(&lk);
  return r;
}

const u8 *video_take(u32 ms, const u8 **uv, int *w, int *h, int *fresh)
{
  const u8 *r = 0;
  *fresh = 0;
  if (!ready) return 0;
  lock_in(&lk);
  /* A due picture is shown, including a late one. Older waiting pictures that are also due are skipped.
   * A picture whose time has not come stays, including one more than two seconds ahead: the sound
   * ring holds about that long, and dropping those pictures left the screen on one frame. */
  for (int steps = 0; waiting() && (!any_seen || (int)(row_of[(seen + 1) % PICTURES].ms - ms) <= 0); steps++) {
    seen++; any_seen = 1; *fresh = 1; if (steps) skipped++;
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
