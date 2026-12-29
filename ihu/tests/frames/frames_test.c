/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test: a full input queue refuses a picture at once, a full row drops the oldest waiting
 * picture, a picture is due only when its time has come, and a picture far behind the clock is
 * left out even when it is the only one waiting. */
#include "unit.h"
#include <stdio.h>

static int bad;

static void check(const char *name, int ok)
{
  printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  if (!ok) bad++;
}

static void put(unsigned ms, unsigned char mark)
{
  unsigned char *p = frames_place(2, 2);
  if (!p) { check("a place for a picture", 0); return; }
  p[0] = mark;
  frames_commit(ms, 2, 2);
}

int main(void)
{
  unsigned char body[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
  const unsigned char *uv = 0, *luma;
  int w = 0, h = 0, fresh = 0;
  unsigned shown = 0, skipped = 0, dropped = 0;
  int i;

  frames_reset();
  frames_want(1);
  frames_live(1);

  for (i = 0; i < 64; i++) if (!video_push(body, sizeof body, (unsigned)i, 1)) break;
  check("the input queue takes 64 pictures", i == 64 && frames_queued() == 64);
  check("a full input queue refuses the next picture at once", !video_push(body, sizeof body, 64, 1) && frames_queued() == 64);

  frames_reset();
  frames_want(1);
  frames_live(1);

  put(0, 1);
  put(40, 2);
  put(80, 3);
  put(120, 4);
  put(160, 5);
  check("five pictures fill the row", video_ready() == 5);

  luma = video_take(0, &uv, &w, &h, &fresh);
  check("the first picture is shown", luma && fresh && luma[0] == 1);

  put(200, 6);
  put(240, 7);
  video_counts(&shown, &skipped, &dropped);
  check("a full row drops the oldest waiting picture", dropped == 1 && video_ready() == 5);
  luma = video_take(80, &uv, &w, &h, &fresh);
  check("the dropped picture is the one that was waiting, not the one on the screen", luma && fresh && luma[0] == 3);

  frames_reset();
  frames_want(1);
  frames_live(1);
  put(1000, 9);
  luma = video_take(0, &uv, &w, &h, &fresh);
  check("the first picture is shown even before its time", luma && fresh && luma[0] == 9);
  put(1040, 10);
  check("a picture waiting for its time is not due", video_ready() && !video_due(1000));
  luma = video_take(1000, &uv, &w, &h, &fresh);
  check("taking before the time does not move on", !fresh && luma && luma[0] == 9);
  check("a picture is due when its time has come", video_due(1040));
  luma = video_take(1040, &uv, &w, &h, &fresh);
  check("the due picture is the one uploaded", luma && fresh && luma[0] == 10);

  frames_reset();
  frames_want(1);
  frames_live(1);
  put(1000, 1);
  luma = video_take(1000, &uv, &w, &h, &fresh);
  check("a picture on the clock is shown", luma && fresh && luma[0] == 1);
  put(1040, 2);
  put(1080, 3);
  put(1120, 4);
  luma = video_take(1120, &uv, &w, &h, &fresh);
  video_counts(&shown, &skipped, &dropped);
  check("several late pictures: the newest due picture is shown", luma && fresh && luma[0] == 4);
  check("several late pictures: the older ones are skipped", skipped == 2 && video_ready() == 0);

  frames_reset();
  frames_want(1);
  frames_live(1);
  put(1000, 1);
  video_take(1000, &uv, &w, &h, &fresh);
  put(1040, 2);
  luma = video_take(1100, &uv, &w, &h, &fresh);
  check("one picture a little behind the clock is shown", luma && fresh && luma[0] == 2);

  frames_reset();
  frames_want(1);
  frames_live(1);
  put(1000, 1);
  video_take(1000, &uv, &w, &h, &fresh);
  put(1040, 2);
  luma = video_take(1400, &uv, &w, &h, &fresh);
  video_counts(&shown, &skipped, &dropped);
  check("one picture far behind the clock is not shown", luma && !fresh && luma[0] == 1);
  check("that late picture is counted as skipped", skipped == 1 && dropped == 0 && video_ready() == 0);
  check("a late picture alone does not ask for another redraw", !video_due(1400));

  frames_reset();
  frames_want(1);
  check("the input queue takes a late picture and a later key picture",
        video_push(body, sizeof body, 1000, 1) && video_push(body, sizeof body, 1040, 0) &&
        video_push(body, sizeof body, 1080, 0) && video_push(body, sizeof body, 1120, 1) &&
        video_push(body, sizeof body, 1160, 0));
  check("late pictures leave the queue up to the later key picture", frames_catch_up(1400, VIDEO_LATE_MS) == 3 && frames_queued() == 2);
  {
    const unsigned char *p = 0;
    unsigned n = 0, ms = 0;
    int key = 0;
    check("the decoder's next picture is that key picture", frames_peek(&p, &n, &ms, &key) && ms == 1120 && key);
  }
  frames_reset();
  frames_want(1);
  video_push(body, sizeof body, 1000, 1);
  video_push(body, sizeof body, 1040, 0);
  check("without a later key picture the late pictures stay in the queue", frames_catch_up(1400, VIDEO_LATE_MS) == 0 && frames_queued() == 2);

  return bad ? 1 : 0;
}
