/* SPDX-License-Identifier: GPL-3.0-or-later
 * os.c - unit.h and os.h on the unit. The network part is Senstream's src/os.c (mackattack3k), which has it from Android Auto+ and
 * Homebrew (aaayd): the unit lets no app online by itself; a connection needs a firewall rule for its port (firewall.c) and the host
 * registered with the unit's network framework (permit.cpp), one host at a time, and a socket that is bound to nothing. */
#include "unit.h"
#include "os.h"
#include "tile.h"

const wchar_t *g_data;
static wchar_t data_dir[300];
/* crt0's memcpy copies one byte at a time. A 1024x576 NV12 picture is 884736 bytes, and that copy
 * took 272 ms on the car. A 1280x720 picture is 1382400 bytes and took about 65 ms on test.9.
 * Aligned loads are the same copy with fewer loads. A wider load is used only when both addresses
 * are aligned to that width. The head and the tail are copied narrowly. No NEON, no unaligned access. */
static void *copy_words(void *d, const void *s, size_t n)
{
  u8 *dst = d;
  const u8 *src = s;
  if ((((uintptr_t)dst ^ (uintptr_t)src) & 7) == 0) {
    while (n && ((uintptr_t)dst & 7)) { *dst++ = *src++; n--; }
    if (!((uintptr_t)dst & 7)) {
      u64 *dw = (u64 *)dst;
      const u64 *sw = (const u64 *)src;
      while (n >= 64) {
        __builtin_prefetch(sw + 16, 0, 3);
        dw[0] = sw[0]; dw[1] = sw[1]; dw[2] = sw[2]; dw[3] = sw[3];
        dw[4] = sw[4]; dw[5] = sw[5]; dw[6] = sw[6]; dw[7] = sw[7];
        dw += 8; sw += 8; n -= 64;
      }
      while (n >= 8) { *dw++ = *sw++; n -= 8; }
      dst = (u8 *)dw;
      src = (const u8 *)sw;
    }
  }
  if ((((uintptr_t)dst ^ (uintptr_t)src) & 3) == 0) {
    while (n && ((uintptr_t)dst & 3)) { *dst++ = *src++; n--; }
    if (!((uintptr_t)dst & 3)) {
      u32 *dw = (u32 *)dst;
      const u32 *sw = (const u32 *)src;
      while (n >= 64) {
        __builtin_prefetch(sw + 32, 0, 3);
        dw[0] = sw[0]; dw[1] = sw[1]; dw[2] = sw[2]; dw[3] = sw[3];
        dw[4] = sw[4]; dw[5] = sw[5]; dw[6] = sw[6]; dw[7] = sw[7];
        dw[8] = sw[8]; dw[9] = sw[9]; dw[10] = sw[10]; dw[11] = sw[11];
        dw[12] = sw[12]; dw[13] = sw[13]; dw[14] = sw[14]; dw[15] = sw[15];
        dw += 16; sw += 16; n -= 64;
      }
      while (n >= 4) { *dw++ = *sw++; n -= 4; }
      dst = (u8 *)dw;
      src = (const u8 *)sw;
    }
  }
  while (n--) *dst++ = *src++;
  return d;
}
void *(*copy_fast)(void *, const void *, size_t) = copy_words;

/* ---- the log ---- */
void log_line(int level, const char *f, ...)
{
  char t[400];
  wchar_t w[400];
  va_list ap;
  (void)level;
  va_start(ap, f);
  int n = fmt_v(t, sizeof t, f, ap);
  va_end(ap);
  for (int i = 0; i <= n; i++) w[i] = (wchar_t)(unsigned char)t[i];
  app_log(L"%s", w);
}
void log_flush(void) {}
void os_log(const char *f, ...)
{
  char t[400];
  va_list ap;
  va_start(ap, f);
  fmt_v(t, sizeof t, f, ap);
  va_end(ap);
  LOG("%s", t);
}

/* ---- locks and events ---- */
void lock_init(lock *l) { l->held = 0; }
void lock_in(lock *l) { while (__atomic_exchange_n(&l->held, 1, __ATOMIC_ACQUIRE)) Sleep(1); }
void lock_out(lock *l) { __atomic_store_n(&l->held, 0, __ATOMIC_RELEASE); }
typedef struct { volatile int set; } event;
HANDLE ev_new(void) { return (HANDLE)ihu_alloc(sizeof(event)); }
void ev_set(HANDLE e) { if (e) __atomic_store_n(&((event *)e)->set, 1, __ATOMIC_RELEASE); }
void ev_reset(HANDLE e) { if (e) __atomic_store_n(&((event *)e)->set, 0, __ATOMIC_RELEASE); }
DWORD ev_wait(HANDLE e, DWORD ms)
{
  event *v = (event *)e;
  for (DWORD t = GetTickCount(); ; Sleep(2)) {
    if (v && __atomic_exchange_n(&v->set, 0, __ATOMIC_ACQ_REL)) return 0;
    if (GetTickCount() - t >= ms) return 258;
  }
}

/* ---- the unit's DLLs ---- */
HANDLE dll_load(const char *name)
{
  wchar_t w[64];
  int i = 0;
  for (; name[i] && i < 63; i++) w[i] = (wchar_t)name[i];
  w[i] = 0;
  HANDLE h = LoadLibraryW(w);
  if (!h) LOGE("[unit] %s: error %u", name, GetLastError());
  return h;
}
void *dll_function(HANDLE dll, const char *name)
{
  wchar_t w[200];
  int i = 0;
  if (!dll) return 0;
  for (; name[i] && i < 199; i++) w[i] = (wchar_t)name[i];
  w[i] = 0;
  void *f = (void *)GetProcAddressW(dll, w);
  if (!f) LOGE("[unit] not there: %s", name);
  return f;
}
void *qvi(const char *name)
{
  static HANDLE dll;
  static int tried;
  if (!tried) { tried = 1; dll = dll_load("QtVictoriaIF.dll"); }
  return dll_function(dll, name);
}
static HANDLE core(void) { static HANDLE c; if (!c) c = LoadLibraryW(L"coredll.dll"); return c; }
BOOL CeGenRandom(DWORD n, BYTE *p)
{
  static BOOL (*gen)(DWORD, BYTE *);
  if (!gen && core()) gen = (BOOL (*)(DWORD, BYTE *))GetProcAddressW(core(), L"CeGenRandom");
  return gen ? gen(n, p) : 0;
}
void GetSystemTime(WORD *t)
{
  static void (*get)(WORD *);
  if (!get && core()) get = (void (*)(WORD *))GetProcAddressW(core(), L"GetSystemTime");
  if (get) get(t);
}

__attribute__((noinline)) void touch_stack(int pages)
{
  char page[3800];
  page[0] = page[3799] = (char)pages;
  __asm__ volatile("" : : "r"(page) : "memory");
  if (pages > 1) touch_stack(pages - 1);
  __asm__ volatile("" : : "r"(page) : "memory");
}

HANDLE thread_start(const char *name, DWORD (*fn)(void *), void *arg, DWORD stack, int priority)
{
  HANDLE t = CreateThread(0, stack ? stack : 0x40000, fn, arg, 0x10000 /* STACK_SIZE_PARAM_IS_A_RESERVATION */, 0);
  if (!t) { LOGE("[unit] no thread for %s: error %u", name, GetLastError()); return 0; }
  /* SetThreadPriority's levels on CE: 1 highest, 2 above normal, 3 normal (CeSetThreadPriority's 251) */
  BOOL (*set)(HANDLE, int) = core() ? (BOOL (*)(HANDLE, int))GetProcAddressW(core(), L"SetThreadPriority") : 0;
  if (set && priority) set(t, priority < 240 ? 1 : priority < 251 ? 2 : 3);
  LOGD("[unit] thread %s", name);
  return t;
}

void unit_start(void)
{
  wsprintfW(data_dir, L"%sdata\\", tile_base());
  g_data = data_dir;
}

/* ---- os.h ---- */
u32 os_ticks(void) { return GetTickCount(); }
void os_sleep(u32 ms) { Sleep(ms); }
void *os_alloc(size_t n) { return ihu_alloc(n); }
void os_free(void *p) { ihu_free(p); }
static lock locks[LOCKS];
void os_lock(int l) { lock_in(&locks[l]); }
void os_unlock(int l) { lock_out(&locks[l]); }

typedef struct { void (*fn)(void *); void *arg; } job;
static DWORD run(void *p)
{
  job j = *(job *)p;
  ihu_free(p);
  touch_stack(20);                                     /* BearSSL's arithmetic has large frames */
  j.fn(j.arg);
  return 0;
}
void os_thread(const char *name, void (*fn)(void *), void *arg)
{
  job *j = ihu_alloc(sizeof *j);
  if (!j) return;
  j->fn = fn; j->arg = arg;
  thread_start(name, run, j, 256 * 1024, 251);
}

void os_random(u8 *p, u32 n)
{
  static u32 more;
  if (CeGenRandom(n, p)) return;
  LOGE("[os] the unit has no random numbers to give");
  for (u32 i = 0; i < n; i++) { more = more * 1103515245u + GetTickCount() + 12345; p[i] = (u8)(more >> 16); }
}
void os_date(u32 *days, u32 *secs)
{
  WORD t[8] = { 0 };
  GetSystemTime(t);                                    /* year, month, day of the week, day, hour, minute, second */
  u32 y = t[0], m = t[1], d = t[3];
  if (m <= 2) { y--; m += 12; }
  *days = 365 * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + d - 1 + 60;
  *secs = t[4] * 3600u + t[5] * 60u + t[6];
}
u8 *os_load(const char *name, u32 *n)                  /* "content/x": the package's qml\certs\x */
{
  wchar_t w[360], file[80];
  DWORD size = 0;
  const char *base = name;
  int i = 0;
  for (const char *c = name; *c; c++) if (*c == '/') base = c + 1;
  for (; base[i] && i < 79; i++) file[i] = (wchar_t)base[i];
  file[i] = 0;
  wsprintfW(w, L"%sqml\\certs\\%s", tile_dir(), file);
  u8 *p = ihu_read_file(w, &size);
  *n = p ? size : 0;
  return p;
}
int os_save(const char *name, const void *p, u32 n) { (void)name; (void)p; (void)n; return 0; }

/* ---- the network ---- */
#define NONE 0xFFFFFFFFu
#define FIONBIO 0x8004667Eu
typedef struct { u32 count, s[64]; } set;
typedef struct { WORD family, port; u32 ip; u32 zero[2]; } address;
typedef struct { char *name, **aliases; short type, length; char **list; } host_entry;
static struct {
  int ok;
  int (*startup)(WORD, void *), (*error)(void);
  u32 (*socket)(int, int, int);
  int (*connect)(u32, const void *, int), (*send)(u32, const void *, int, int), (*recv)(u32, void *, int, int), (*close)(u32);
  int (*select)(int, set *, set *, set *, const long *), (*ioctl)(u32, long, u32 *), (*get_option)(u32, int, int, void *, int *);
  host_entry *(*lookup)(const char *);
} n;
static int load(void)
{
  static u8 data[1024];
  static volatile int state;
  int none = 0;
  if (!__atomic_compare_exchange_n(&state, &none, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) { while (state != 2) Sleep(20); return n.ok; }
  HANDLE w = dll_load("ws2.dll");
  n.startup = dll_function(w, "WSAStartup"); n.error = dll_function(w, "WSAGetLastError"); n.socket = dll_function(w, "socket"); n.connect = dll_function(w, "connect");
  n.send = dll_function(w, "send"); n.recv = dll_function(w, "recv"); n.close = dll_function(w, "closesocket"); n.select = dll_function(w, "select");
  n.ioctl = dll_function(w, "ioctlsocket"); n.get_option = dll_function(w, "getsockopt"); n.lookup = dll_function(w, "gethostbyname");
  if (n.startup && n.error && n.socket && n.connect && n.send && n.recv && n.close && n.select && n.ioctl && n.get_option && n.lookup) {
    int e = n.startup(0x0202, data);
    LOG("[net] the network is ready: %d (0 is good)", e);
    n.ok = !e;
  }
  __atomic_store_n(&state, 2, __ATOMIC_RELEASE);
  return n.ok;
}
static const char *words(int e)
{
  return e == 10013 ? "машина не пропускает соединение" : e == 10060 || e == -2 ? "сервер не отвечает" : e == 10061 ? "сервер отказал в соединении"
       : e == 10050 || e == 10051 || e == 10065 ? "у машины нет интернета" : e == 11001 || e == 11004 || e == 11002 ? "адрес сервера не найден"
       : "соединение не удалось";
}

static int number_address(const char *t, u32 *ip)
{
  u32 out = 0;
  for (int i = 0; i < 4; i++) {
    u32 v = 0; int d = 0;
    for (; *t >= '0' && *t <= '9' && d < 4; t++, d++) v = v * 10 + (u32)(*t - '0');
    if (!d || d > 3 || v > 255 || *t != (i < 3 ? '.' : 0)) return 0;
    if (i < 3) t++;
    out |= v << 8 * i;
  }
  *ip = out;
  return 1;
}
/* a name is looked up on a thread of its own: without a connection the unit may take minutes over it. Whoever is last frees the memory */
typedef struct { char host[128]; u32 ip[6]; int count, e; volatile int left; } lookup;
static void look(void *p)
{
  lookup *l = p;
  host_entry *h = n.lookup(l->host);
  if (!h || h->length != 4 || !h->list) { l->e = n.error(); if (!l->e) l->e = 11001; }
  else while (l->count < 6 && h->list[l->count]) { memcpy(&l->ip[l->count], h->list[l->count], 4); l->count++; }
  if (__atomic_add_fetch(&l->left, 1, __ATOMIC_ACQ_REL) == 2) ihu_free(l);
}
static lock name_lock;
static int name_lock_ready;
static int find(const char *host, u32 *ip, const volatile int *stop, int *e)
{
  int count = 0;
  *e = -2;
  if (number_address(host, ip)) return 1;
  /* The unit name lookup is not safe from several threads at once. A film opens several ranges,
   * and those lookups then failed with the name not found while a single channel lookup worked. */
  if (!name_lock_ready) { lock_init(&name_lock); name_lock_ready = 1; }
  lock_in(&name_lock);
  lookup *l = ihu_alloc(sizeof *l);
  if (!l) { lock_out(&name_lock); return 0; }
  str_copy(l->host, sizeof l->host, host);
  os_thread("name", look, l);
  for (u32 t = GetTickCount(); GetTickCount() - t < 15000 && !(stop && *stop); Sleep(20))
    if (__atomic_load_n(&l->left, __ATOMIC_ACQUIRE)) { count = l->count; *e = l->e; memcpy(ip, l->ip, sizeof l->ip); break; }
  if (__atomic_add_fetch(&l->left, 1, __ATOMIC_ACQ_REL) == 2) ihu_free(l);
  lock_out(&name_lock);
  return count;
}

/* ---- leave to go there ---- */
static volatile int users;
static volatile u32 quiet;
static char leave_for[180];
static lock leave_lock;
static void ask_leave(const char *url, int port)
{
  lock_in(&leave_lock);
  firewall_permit(17, 53);                             /* names */
  firewall_permit(6, port);
  if (!str_eq(leave_for, url)) { if (permit_ask(url)) str_copy(leave_for, sizeof leave_for, url); }      /* refused: tried all the same, the firewall's rule may be enough */
  lock_out(&leave_lock);
}
void net_start(void) { lock_init(&leave_lock); lock_init(&name_lock); name_lock_ready = 1; }
static void leave_later(void *unused)                  /* the framework serves one at a time: it is not kept while nothing uses it */
{
  (void)unused;
  for (;;) {
    Sleep(1000);
    if (users || !leave_for[0] || GetTickCount() - quiet < 8000) continue;
    lock_in(&leave_lock);
    if (!users && leave_for[0]) { permit_ask(""); leave_for[0] = 0; }
    lock_out(&leave_lock);
  }
}

static int wait_for(u32 s, int write, u32 ms)          /* 1 ready, 0 nothing yet, -1 broken */
{
  set a = { 1, { s } }, bad = { 1, { s } };
  long t[2] = { (long)(ms / 1000), (long)(ms % 1000 * 1000) };
  int r = n.select(0, write ? 0 : &a, write ? &a : 0, &bad, t);
  if (r <= 0) return r;
  return a.count ? 1 : -1;
}
int os_connect(const char *host, int port, const char *url, const volatile int *stop, char *why, int cap, int skip, int *used)
{
  static volatile int once;
  u32 ip[6];
  int e = 0;
  if (!load()) { str_copy(why, cap, "сеть машины недоступна"); return -1; }
  if (!__atomic_exchange_n(&once, 1, __ATOMIC_ACQ_REL)) os_thread("leave", leave_later, 0);
  __atomic_add_fetch(&users, 1, __ATOMIC_ACQ_REL);
  ask_leave(url, port);
  int count = find(host, ip, stop, &e);
  /* After the unit starts, the first name lookup can fail at once with error -2. Ask again. */
  for (int again = 0; !count && again < 3 && !(stop && *stop); again++) {
    Sleep(400);
    count = find(host, ip, stop, &e);
  }
  if (skip < 0) skip = 0;
  for (int i = skip; i < count && !(stop && *stop); i++) {
    address a = { 2, (WORD)((port & 255) << 8 | port >> 8), ip[i], { 0, 0 } };
    u32 s = n.socket(2, 1, 6), on = 1;
    if (s == NONE) { e = n.error(); continue; }
    n.ioctl(s, (long)FIONBIO, &on);
    e = n.connect(s, &a, sizeof a) ? n.error() : 0;
    if (e == 10035) {
      int r = 0;
      for (u32 t = GetTickCount(); !r && GetTickCount() - t < 12000 && !(stop && *stop); ) r = wait_for(s, 1, 200);
      e = r > 0 ? 0 : -2;
      if (r < 0) { int size = sizeof e; if (n.get_option(s, 0xFFFF, 0x1007, &e, &size) || !e) e = 10061; }
    }
    /* Writable after a non-blocking connect is not success: a refused address is writable too. */
    if (!e) {
      int size = sizeof e, err = 0;
      if (n.get_option(s, 0xFFFF, 0x1007, &err, &size)) err = n.error();
      if (err) e = err;
    }
    /* Leave the socket non-blocking. This unit can return WSAEWOULDBLOCK from a
     * socket that was put back to blocking, and a TLS send then fails. Recv and
     * send already wait with select. */
    if (!e) { LOG("[net] connected, port %d", port); if (used) *used = i; return (int)s; }
    n.close(s);
    LOG("[net] address %d of %d: error %d", i + 1, count, e);
  }
  if (!count) LOG("[net] the name is not found: error %d", e);
  quiet = GetTickCount();
  __atomic_sub_fetch(&users, 1, __ATOMIC_ACQ_REL);
  str_copy(why, cap, words(e));
  return -1;
}
int os_send(int s, const u8 *p, u32 left)
{
  /* After connect the socket is put back to blocking. On this unit a send can still
   * return WSAEWOULDBLOCK (10035) while the socket is not writable. Recv already waits
   * that out. Treating it as a hard failure ends the TLS handshake with BearSSL error 0,
   * because BearSSL never saw a protocol error. */
  while (left) {
    int ready = wait_for((u32)s, 1, 200);
    int r;
    if (ready < 0) return -1;
    if (!ready) continue;
    r = n.send((u32)s, p, (int)(left > 16384 ? 16384 : left), 0);
    if (r > 0) { p += r; left -= (u32)r; continue; }
    if (r < 0 && n.error() == 10035) continue;
    return -1;
  }
  return 0;
}
int os_recv(int s, u8 *p, u32 most, u32 ms)
{
  int r = wait_for((u32)s, 0, ms);
  if (!r) return -2;
  if (r < 0) return -1;
  r = n.recv((u32)s, p, (int)most, 0);
  if (r < 0) return n.error() == 10035 ? -2 : -1;
  return r;
}
void os_close(int s) { n.close((u32)s); quiet = GetTickCount(); __atomic_sub_fetch(&users, 1, __ATOMIC_ACQ_REL); }
