/* SPDX-License-Identifier: GPL-3.0-or-later
 * net.c - the page's own use of the network: a playlist or a guide by its address (wantsFetch), and a playlist from a phone
 * (wantsRelay): the car waits on a Piping Server channel whose name and AES-256 key are in the QR code; the phone's page
 * (web/add) sends iv(12) | ciphertext | tag(16) there. Work runs on threads of its own; the answers go to the page from Qt's thread
 * (net_beat). */
#include "unit.h"
#include "os.h"
#include "http.h"
#include "net.h"
#include "bearssl.h"

enum { JOBS = 8, URL_MOST = 1024, FETCH_MOST = 4 * 1024 * 1024 };

typedef struct {
  volatile int state;                                  /* 0 free, 1 at work, 2 done */
  int id, status;
  char url[URL_MOST], err[160];
  u8 *text;
  u32 n;
} job;
static job jobs[JOBS];
static volatile int nothing;                           /* a stop flag that is never set */

static int split(const char *url, server *s, char *path, int cap)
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
  if (!server_parse(s, origin)) return 0;
  if (*end == '?') fmt(path, cap, "/%s", end); else str_copy(path, cap, *end ? end : "/");
  return 1;
}

static void fetch_job(void *arg)
{
  job *j = arg;
  server s;
  char path[URL_MOST];
  http *h = http_new(&nothing);
  if (!h) { str_copy(j->err, sizeof j->err, "нет памяти"); __atomic_store_n(&j->state, 2, __ATOMIC_RELEASE); return; }
  if (!split(j->url, &s, path, sizeof path)) str_copy(j->err, sizeof j->err, "адрес не читается");
  else {
    j->text = http_all(h, &s, "GET", path, "", 0, FETCH_MOST, &j->n, &j->status);
    if (!j->text) str_copy(j->err, sizeof j->err, http_error(h));
  }
  http_close(h);
  os_free(h);
  LOG("[net] the page's request: %d, %u bytes", j->status, j->n);
  __atomic_store_n(&j->state, 2, __ATOMIC_RELEASE);
}

int net_fetch(int id, const char *url)
{
  for (int i = 0; i < JOBS; i++) {
    job *j = &jobs[i];
    if (j->state) continue;
    memset(j, 0, sizeof *j);
    j->id = id;
    str_copy(j->url, sizeof j->url, url);
    j->state = 1;
    os_thread("fetch", fetch_job, j);
    return 1;
  }
  return 0;
}

int net_done(int *id, int *status, char *url, int cap, u8 **text, u32 *n, char *err, int err_cap)
{
  for (int i = 0; i < JOBS; i++) {
    job *j = &jobs[i];
    if (__atomic_load_n(&j->state, __ATOMIC_ACQUIRE) != 2) continue;
    *id = j->id; *status = j->status; *text = j->text; *n = j->n;
    str_copy(url, cap, j->url); str_copy(err, err_cap, j->err);
    j->text = 0;
    __atomic_store_n(&j->state, 0, __ATOMIC_RELEASE);
    return 1;
  }
  return 0;
}

/* ---- from a phone ---- */
static struct {
  volatile int seq, state;                             /* state: RELAY_* */
  char base[200], name[64], link[700], err[160];
  u8 key[32];
  u8 *plain;
  u32 n;
} relay;

static void b64url(const u8 *p, int n, char *out)
{
  static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  int k = 0;
  for (int i = 0; i < n; i += 3) {
    u32 v = (u32)p[i] << 16 | (i + 1 < n ? (u32)p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    out[k++] = abc[v >> 18 & 63]; out[k++] = abc[v >> 12 & 63];
    if (i + 1 < n) out[k++] = abc[v >> 6 & 63];
    if (i + 2 < n) out[k++] = abc[v & 63];
  }
  out[k] = 0;
}

static int open_box(const u8 *key, u8 *data, u32 n)    /* AES-256-GCM in place; 0: it is not ours */
{
  br_aes_ct_ctr_keys aes;
  br_gcm_context gc;
  if (n < 12 + 16) return 0;
  br_aes_ct_ctr_init(&aes, key, 32);
  br_gcm_init(&gc, &aes.vtable, br_ghash_ctmul32);
  br_gcm_reset(&gc, data, 12);
  br_gcm_flip(&gc);
  br_gcm_run(&gc, 0, data + 12, n - 12 - 16);
  return (int)br_gcm_check_tag(&gc, data + n - 16);
}

static void relay_job(void *arg)
{
  int seq = (int)(size_t)arg;
  server s;
  char path[120], url[300];
  static volatile int stop;
  http *h = http_new(&stop);
  fmt(url, sizeof url, "%s/%s", relay.base, relay.name);
  if (!h || !split(url, &s, path, sizeof path)) { str_copy(relay.err, sizeof relay.err, "адрес ретранслятора не читается"); relay.state = RELAY_ERROR; return; }
  for (u32 began = GetTickCount(); relay.seq == seq && GetTickCount() - began < 15 * 60 * 1000u; ) {
    int status = http_ask(h, &s, "GET", path, "", 0);
    if (relay.seq != seq) break;
    if (status != 200) {                               /* the relay drops a receiver that waits long; ask again on the same channel */
      http_close(h);
      if (status > 0) LOG("[relay] the relay answers %d", status);
      for (int i = 0; i < 20 && relay.seq == seq; i++) Sleep(100);
      continue;
    }
    u32 cap = 6 * 1024 * 1024, n = 0;
    u8 *p = os_alloc(cap);
    for (int r; p && relay.seq == seq && (r = http_read(h, p + n, cap - n, 15000)) != 0; ) {
      if (r == -2) continue;
      if (r < 0) break;
      n += (u32)r;
      if (n == cap) break;
    }
    http_close(h);
    if (relay.seq != seq) { os_free(p); break; }
    if (!p || !open_box(relay.key, p, n)) {
      os_free(p);
      LOG("[relay] %u bytes that do not open", n);
      str_copy(relay.err, sizeof relay.err, "данные не расшифровываются");
      relay.state = RELAY_ERROR;
      break;
    }
    memmove(p, p + 12, n - 28);
    p[n - 28] = 0;
    relay.plain = p; relay.n = n - 28;
    LOG("[relay] received %u bytes", relay.n);
    relay.state = RELAY_RECEIVED;
    break;
  }
  if (relay.seq == seq && relay.state == RELAY_WAITING) { str_copy(relay.err, sizeof relay.err, "телефон не прислал данные за 15 минут"); relay.state = RELAY_ERROR; }
  http_close(h);
  os_free(h);
}

void net_relay(const char *base, const char *page)
{
  u8 r[20];
  char key[48], b[300];
  static const char abc[] = "abcdefghijkmnpqrstuvwxyz23456789";
  relay.seq++;
  if (relay.plain) { os_free(relay.plain); relay.plain = 0; }
  str_copy(relay.base, sizeof relay.base, base[0] ? base : "https://ppng.io");
  int k = (int)strlen(relay.base);
  while (k && relay.base[k - 1] == '/') relay.base[--k] = 0;
  os_random(r, sizeof r);
  str_copy(relay.name, sizeof relay.name, "sensus-tv-");
  for (int i = 0; i < 20; i++) relay.name[10 + i] = abc[r[i] & 31];
  relay.name[30] = 0;
  os_random(relay.key, sizeof relay.key);
  b64url(relay.key, 32, key);
  fmt(relay.link, sizeof relay.link, "%s#%s.%s", page, relay.name, key);
  if (!str_eq(relay.base, "https://ppng.io")) { b64url((const u8 *)relay.base, (int)strlen(relay.base), b); k = (int)strlen(relay.link); fmt(relay.link + k, (int)sizeof relay.link - k, ".%s", b); }
  relay.err[0] = 0;
  relay.state = RELAY_WAITING;
  LOG("[relay] waiting on a new channel");
  os_thread("relay", relay_job, (void *)(size_t)relay.seq);
}
void net_relay_cancel(void) { relay.seq++; relay.state = RELAY_IDLE; }

int net_relay_state(const char **link, const char **base, const char **err, const u8 **plain, u32 *n)
{
  *link = relay.link; *base = relay.base; *err = relay.err; *plain = relay.plain; *n = relay.n;
  return relay.state;
}
