/* SPDX-License-Identifier: GPL-3.0-or-later
 * unit.h - what the player's files share on the unit, under the sensus-kit host. It gives the files that come from Senstream
 * (mackattack3k) and Android Auto+ (aaayd) the few services they were written against: the log, locks, events, threads and
 * the unit's DLLs. Locks and events are made of atomics and short sleeps instead of the kernel's, so that the kit's simulator,
 * which has no kernel events, runs the same code. */
#pragma once
#include <ihu/ihu.h>
#include "util.h"
#include "log.h"
#ifdef __cplusplus
extern "C" {
#endif

/* ---- the log: one line, from any thread ---- */
enum { LOG_ERROR, LOG_INFO, LOG_DETAIL };
void log_line(int level, const char *f, ...);
#define LOGE(...) log_line(LOG_ERROR, __VA_ARGS__)
#define LOG(...) log_line(LOG_INFO, __VA_ARGS__)
#define LOGD(...) log_line(LOG_DETAIL, __VA_ARGS__)
void log_flush(void);                                  /* the kit's log is written as it comes: nothing to wait for */
extern const wchar_t *g_data;                          /* "\HDD3\Qt\0x0000009E\data\" */
void unit_start(void);                                 /* once, on Qt's thread, before anything below */

/* ---- locks and events ---- */
typedef struct { volatile int held; } lock;
void lock_init(lock *l);
void lock_in(lock *l);
void lock_out(lock *l);
HANDLE ev_new(void);                                   /* an event that resets itself when a wait has seen it */
void ev_set(HANDLE e);
void ev_reset(HANDLE e);
DWORD ev_wait(HANDLE e, DWORD ms);                     /* 0 set, 258 time is up */
#undef CreateEventW
#undef WaitForSingleObject
#define CreateEventW(a, manual, initial, name) ev_new()
#define SetEvent(e) ev_set(e)
#define ResetEvent(e) ev_reset(e)
#define WaitForSingleObject(e, ms) ev_wait(e, ms)

HANDLE thread_start(const char *name, DWORD (*fn)(void *), void *arg, DWORD stack, int priority);     /* 251: normal; smaller is more urgent */
void *dll_function(HANDLE dll, const char *name);      /* with a line in the log if it is not there */
HANDLE dll_load(const char *name);
void *qvi(const char *name);                           /* a function of QtVictoriaIF.dll */
extern void *(*copy_fast)(void *, const void *, size_t);
void touch_stack(int pages);                           /* before a function with large frames runs on a thread: the unit hands out a stack page by page */
BOOL CeGenRandom(DWORD n, BYTE *p);                     /* from coredll.dll, looked up while running */
void GetSystemTime(WORD *t);

/* ---- video.c: H.264 in, pictures out (Senstream) ---- */
void video_check(void);
void video_dare(void);
void video_start(int w, int h);
void video_sar(int sar_w, int sar_h);                  /* sample aspect of the stream, for the drawn picture */
void video_sar_of(int *sar_w, int *sar_h);
int video_push(const u8 *p, u32 n, u32 ms, int key);
void video_stop(void);
int video_ready(void);
int video_due(u32 ms);
enum { VIDEO_FINE, VIDEO_BROKEN, VIDEO_HELD };
extern volatile int video_state;
const u8 *video_take(u32 ms, const u8 **uv, int *w, int *h, int *fresh);
void video_counts(u32 *shown, u32 *skipped, u32 *dropped);
u32 video_copy_ms(void);                               /* the last copy of a picture out of the decoder */
void video_copy_clear(void);                           /* a session begins: the last copy time is not this session's */
void video_restart(void);                              /* the decoder starts again at the next key picture */
void video_picture_stats(u32 *out, u32 *copied, u32 *plain);
void frames_wake(HANDLE event);
void frames_want(int on);
void frames_live(int on);
void frames_reset(void);
int frames_queued(void);
int frames_peek(const u8 **p, u32 *n, u32 *ms, int *key);
void frames_pop(void);
u8 *frames_place(int w, int h);
int frames_full(void);                                 /* the row has no place: the picture thread waits for the screen */
void frames_commit(u32 ms, int w, int h);
u32 frames_decoded(void);

/* ---- sound.c: samples in, and the clock everything goes by (Senstream) ---- */
void sound_start(void);
void sound_flush(void);
void sound_seek(u32 ms);                               /* empty the ring and stand the clock at the seek time */
int sound_put(const short *s, int frames, int channels, int rate, u32 ms);
void sound_play(int on);
u32 sound_waiting(void);
u32 sound_ms(void);
enum { SOUND_IDLE, SOUND_ASKING, SOUND_ON, SOUND_REFUSED, SOUND_TAKEN };
extern volatile int sound_state;

/* ---- os.c, firewall.c, permit.cpp: the way to the internet (Senstream) ---- */
void net_start(void);
int firewall_permit(int protocol, int port);
int permit_ask(const char *url);
void permit_start(void);                               /* on Qt's thread */
void permit_beat(void);                                /* on Qt's thread, often */
void permit_stop(void);
#ifdef __cplusplus
}
#endif
