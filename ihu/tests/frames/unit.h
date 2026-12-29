/* SPDX-License-Identifier: GPL-3.0-or-later
 * The few services frames.c asks of the unit, for the host test on the PC. */
#pragma once
#include "util.h"

typedef unsigned long DWORD;
typedef void *HANDLE;

typedef struct { volatile int held; } lock;
void lock_init(lock *l);
void lock_in(lock *l);
void lock_out(lock *l);
void SetEvent(HANDLE e);

void *ihu_alloc(size_t n);
void ihu_free(void *p);
extern void *(*copy_fast)(void *, const void *, size_t);

void log_line(int level, const char *f, ...);
#define LOGE(...) log_line(0, __VA_ARGS__)
#define LOG(...) log_line(1, __VA_ARGS__)
#define LOGD(...) log_line(2, __VA_ARGS__)

int video_push(const unsigned char *p, unsigned n, unsigned ms, int key);
void frames_wake(HANDLE event);
void frames_want(int on);
void frames_live(int on);
void frames_reset(void);
int frames_queued(void);
int video_ready(void);
int video_due(unsigned ms);
#define VIDEO_LATE_MS 160
const unsigned char *video_take(unsigned ms, const unsigned char **uv, int *w, int *h, int *fresh);
void video_counts(unsigned *shown, unsigned *skipped, unsigned *dropped);
int frames_peek(const unsigned char **p, unsigned *n, unsigned *ms, int *key);
void frames_pop(void);
int frames_catch_up(unsigned clock, unsigned late_ms);
unsigned char *frames_place(int w, int h);
void frames_commit(unsigned ms, int w, int h);
