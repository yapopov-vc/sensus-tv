/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "util.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { PLAYER_IDLE, PLAYER_LOADING, PLAYER_PLAYING, PLAYER_PAUSED, PLAYER_ERROR };
extern volatile int player_state;
extern volatile int player_busy;                       /* 1 while the player thread still holds the stream */
int player_leaving(void);                              /* 1 while that thread is still leaving the previous host */
void player_start(void);                               /* once */
void player_play(const char *url);                     /* an HLS master or media playlist, http or https */
void player_stop(void);
void player_pause(int paused);
void player_seek(int ms);                               /* films: jump to this time, in ms */
u32 player_time(void);
u32 player_span(void);
int player_can_seek(void);
void player_watch(void);                               /* a film that stays silent is closed with a reason */
void player_picture(int on);                           /* the page shows the picture: the car allows it, or the test override, and nothing covers it */
void player_max_height(int height);                    /* the picture frame height, for a master playlist the host still has to open */
void player_frame(int w, int h);                       /* the picture frame the page draws */
void player_variant(int w, int h, int bw);             /* what the page chose, for the diagnostics */
void player_shown(void);                               /* one picture was drawn */
u32 player_clock(void);                                /* the time in the stream whose picture is due */
int player_frames(void);                               /* a picture is due: the screen should redraw */
const char *player_trouble(void);                      /* why it does not play, for the page */
void player_detail(char *out, int cap);                /* for the diagnostics */
void picture_draw(int x, int y, int w, int h);         /* picture.c, inside Qt's afterRendering */
u32 picture_upload_ms(void);                           /* the last upload of a picture into the textures */
void picture_upload_clear(void);
#ifdef __cplusplus
}
#endif
