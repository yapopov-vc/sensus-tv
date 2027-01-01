/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), core/os.h; GPL-3.0. Unchanged. */
/* os.h - what core/ needs of the system it runs on: src/os.c on the unit, tools/host_os.c on a Mac. */
#pragma once
#include "util.h"
#ifdef __cplusplus
extern "C" {
#endif
u32 os_ticks(void);                                    /* ms */
void os_sleep(u32 ms);
void *os_alloc(size_t n);                              /* zeroed */
void os_free(void *p);
void os_log(const char *f, ...);                       /* any app can read the log: no title, server, user or token */
void os_thread(const char *name, void (*fn)(void *), void *arg);
enum { LOCK_UI, LOCK_JOBS, LOCK_ART, LOCK_PLAY, LOCK_LOGIN, LOCKS };      /* LOCK_LOGIN: g_set's address, token and device */
void os_lock(int which);
void os_unlock(int which);
void os_random(u8 *p, u32 n);
void os_date(u32 *days, u32 *secs);                    /* since the year 0, as BearSSL counts */
u8 *os_load(const char *name, u32 *n);                 /* "content/x": from the package; else from the app's data. os_free it */
int os_save(const char *name, const void *p, u32 n);

/* TCP. url: "https://host:port/", for the unit's leave to go there */
int os_connect(const char *host, int port, const char *url, const volatile int *stop, char *why, int cap, int skip, int *used);      /* skip: start at that address; used: index that connected; below 0: why */
int os_send(int s, const u8 *p, u32 n);                /* all of it: 0, else -1 */
int os_recv(int s, u8 *p, u32 n, u32 ms);              /* bytes, 0 closed, -1 broken, -2 nothing within that time */
void os_close(int s);
#ifdef __cplusplus
}
#endif
