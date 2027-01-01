/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), core/http.c; GPL-3.0. Changed: the User-Agent, and a POST whose body is not a C string. */
/* http.c - see http.h */
#include "http.h"
#include "bearssl.h"

#define WAIT 15000u
#define POST_WAIT 20000u
typedef struct {
  br_ssl_client_context cc;
  br_x509_minimal_context full;
  const br_x509_class *any;                            /* the check that lets every certificate pass */
  br_x509_decoder_context first;
  int certs;
  u8 io[BR_SSL_BUFSIZE_BIDI];
} tls;
struct http {
  const volatile int *stop;
  server at;
  int sock, open, reused;
  tls *t;
  u8 in[8192];
  u32 in_at, in_n;
  enum { LENGTH, CHUNKS, TILL_CLOSED, ENDED } how;
  u32 left;
  int keep, first_chunk;
  int tls_io;                                            /* 1 send, 2 closed, 3 recv, 4 timeout; 0 if BearSSL set the error */
  int post_timed;                                        /* 1: the POST wait started after a finished handshake */
  u32 post_began;
  char err[200], location[1024];
};
static u32 wait_ms(http *h)
{
  u32 gone;
  if (!h->post_timed) return WAIT;
  gone = os_ticks() - h->post_began;
  if (gone >= POST_WAIT) return 200;
  return POST_WAIT - gone;
}

int server_parse(server *s, const char *t)
{
  int n = 0, i = 0;
  memset(s, 0, sizeof *s);
  s->tls = 1; s->check = 1;
  while (*t == ' ') t++;
  if (!str_find(t, "https://")) t += 8;
  else if (!str_find(t, "http://")) { t += 7; s->tls = 0; }
  else if (!str_find(t, "https:/")) t += 7;                /* a slash short, as a missed key gives; not for http, which must say it is not secure */
  for (; *t && *t != ':' && *t != '/' && *t != ' '; t++) { if (n > 126 || (u8)*t < 33 || *t == '@' || *t == '?') return 0; s->host[n++] = *t; }
  s->port = s->tls ? 443 : 80;
  if (*t == ':') { s->port = str_int(++t, 0); while (*t >= '0' && *t <= '9') t++; }
  for (; *t && *t != ' ' && i < 94; t++) s->base[i++] = *t;
  while (i && s->base[i - 1] == '/') i--;
  s->base[i] = 0;
  return n > 0 && s->port > 0 && s->port < 65536 && (!i || s->base[0] == '/');
}

/* ---- certificates ---- */
static br_x509_trust_anchor *roots;
static u32 root_count;
typedef struct { u8 *p; u32 n, cap; } bytes;
static void add(void *ctx, const void *p, size_t n) { bytes *b = ctx; if (b->n + n <= b->cap) { memcpy(b->p + b->n, p, n); b->n += (u32)n; } }
static u8 *kept(const void *p, size_t n) { u8 *r = os_alloc(n + 1); if (r) memcpy(r, p, n); return r; }

static void load_roots(void)
{
  static volatile int state;                           /* 1: being read, 2: done */
  int none = 0;
  if (!__atomic_compare_exchange_n(&state, &none, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) { while (state != 2) os_sleep(20); return; }
  u32 n = 0, at = 0;
  u8 *text = os_load("content/cacert.pem", &n);
  br_pem_decoder_context *pem = os_alloc(sizeof *pem);
  br_x509_decoder_context *x = os_alloc(sizeof *x);
  bytes der = { os_alloc(8192), 0, 8192 }, dn = { os_alloc(1024), 0, 1024 };
  roots = os_alloc(200 * sizeof *roots);
  if (text && pem && x && der.p && dn.p && roots) {
    br_pem_decoder_init(pem);
    while (at < n && root_count < 200) {
      at += (u32)br_pem_decoder_push(pem, text + at, n - at);
      int e = br_pem_decoder_event(pem);
      if (e == BR_PEM_BEGIN_OBJ) { der.n = 0; br_pem_decoder_setdest(pem, add, &der); }
      if (e != BR_PEM_END_OBJ) continue;
      dn.n = 0;
      br_x509_decoder_init(x, add, &dn);
      br_x509_decoder_push(x, der.p, der.n);
      const br_x509_pkey *k = br_x509_decoder_get_pkey(x);
      if (!k) continue;
      br_x509_trust_anchor *r = &roots[root_count++];
      r->dn.data = kept(dn.p, dn.n); r->dn.len = dn.n; r->flags = BR_X509_TA_CA; r->pkey = *k;
      if (k->key_type == BR_KEYTYPE_RSA) { r->pkey.key.rsa.n = kept(k->key.rsa.n, k->key.rsa.nlen); r->pkey.key.rsa.e = kept(k->key.rsa.e, k->key.rsa.elen); }
      else r->pkey.key.ec.q = kept(k->key.ec.q, k->key.ec.qlen);
    }
  }
  os_free(text); os_free(pem); os_free(x); os_free(der.p); os_free(dn.p);
  os_log("[net] %u certificate authorities are known", root_count);
  __atomic_store_n(&state, 2, __ATOMIC_RELEASE);
}

/* takes any certificate: the user has switched the check off, for a server with a certificate of its own */
#define T(c) ((tls *)((char *)(c) - offsetof(tls, any)))
static void a_chain(const br_x509_class **c, const char *name) { (void)name; T(c)->certs = 0; }
static void a_cert(const br_x509_class **c, uint32_t n) { (void)n; if (!T(c)->certs++) br_x509_decoder_init(&T(c)->first, 0, 0); }
static void a_push(const br_x509_class **c, const unsigned char *p, size_t n) { if (T(c)->certs == 1) br_x509_decoder_push(&T(c)->first, p, n); }
static void a_end(const br_x509_class **c) { (void)c; }
static unsigned a_result(const br_x509_class **c) { return T(c)->certs && br_x509_decoder_get_pkey(&T(c)->first) ? 0 : BR_ERR_X509_UNSUPPORTED; }
static const br_x509_pkey *a_key(const br_x509_class *const *c, unsigned *use) { if (use) *use = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN; return br_x509_decoder_get_pkey(&T(c)->first); }
static const br_x509_class any_class = { sizeof(tls), a_chain, a_cert, a_push, a_end, a_result, a_key };

/* ---- the connection ---- */
static const char *tls_words(int e)
{
  if (e == BR_ERR_X509_EXPIRED) return "The server's certificate has expired. If it is still valid, check the car's date.";
  if (e == BR_ERR_X509_NOT_TRUSTED) return "The server's certificate is not trusted. If this is your own server, turn off Validate certificate.";
  if (e == BR_ERR_X509_BAD_SERVER_NAME) return "The server's certificate is for a different address.";
  if (e == BR_ERR_BAD_VERSION || e == BR_ERR_RECV_FATAL_ALERT + 70) return "The server does not support TLS 1.2.";
  return "A secure connection could not be made. Please check that the server uses https.";
}

/* moves records until one of these states is there: 1, 0 closed, -1 broken, -2 time is up */
static int tls_until(http *h, unsigned state, u32 ms)
{
  br_ssl_engine_context *e = &h->t->cc.eng;
  h->tls_io = 0;
  for (u32 t = os_ticks(); ; ) {
    unsigned s = br_ssl_engine_current_state(e);
    size_t n;
    if (s == BR_SSL_CLOSED) { if (!br_ssl_engine_last_error(e)) h->tls_io = 2; return br_ssl_engine_last_error(e) ? -1 : 0; }
    if (s & BR_SSL_SENDREC) { u8 *p = br_ssl_engine_sendrec_buf(e, &n); if (os_send(h->sock, p, (u32)n)) { h->tls_io = 1; return -1; } br_ssl_engine_sendrec_ack(e, n); continue; }
    if (s & state) return 1;
    if (!(s & BR_SSL_RECVREC)) { h->tls_io = 3; return -1; }
    u8 *p = br_ssl_engine_recvrec_buf(e, &n);
    int r = os_recv(h->sock, p, (u32)n, ms < 200 ? ms : 200);
    if (r > 0) { br_ssl_engine_recvrec_ack(e, (size_t)r); continue; }
    if (r == 0) { h->tls_io = 2; return 0; }
    if (r == -1 || (h->stop && *h->stop)) { h->tls_io = 3; return -1; }
    if (os_ticks() - t >= ms) { h->tls_io = 4; return -2; }
  }
}
static int raw_read(http *h, u8 *p, u32 n, u32 ms)
{
  if (h->at.tls) {
    size_t k;
    int r = tls_until(h, BR_SSL_RECVAPP, ms);
    if (r <= 0) return r;
    u8 *b = br_ssl_engine_recvapp_buf(&h->t->cc.eng, &k);
    if (k > n) k = n;
    memcpy(p, b, k);
    br_ssl_engine_recvapp_ack(&h->t->cc.eng, k);
    return (int)k;
  }
  for (u32 t = os_ticks(); ; ) {
    int r = os_recv(h->sock, p, n, ms < 200 ? ms : 200);
    if (r != -2) return r;
    if (h->stop && *h->stop) return -1;
    if (os_ticks() - t >= ms) return -2;
  }
}
static int raw_write(http *h, const char *p, u32 n)
{
  if (!h->at.tls) return os_send(h->sock, (const u8 *)p, n);
  while (n) {
    size_t k;
    if (tls_until(h, BR_SSL_SENDAPP, wait_ms(h)) <= 0) return -1;
    u8 *b = br_ssl_engine_sendapp_buf(&h->t->cc.eng, &k);
    if (k > n) k = n;
    memcpy(b, p, k);
    br_ssl_engine_sendapp_ack(&h->t->cc.eng, k);
    p += k; n -= (u32)k;
  }
  br_ssl_engine_flush(&h->t->cc.eng, 0);
  return tls_until(h, BR_SSL_SENDAPP | BR_SSL_RECVAPP, wait_ms(h)) == 1 ? 0 : -1;
}

void http_close(http *h) { if (h->open) os_close(h->sock); h->open = 0; h->how = ENDED; }

static int connect_to(http *h, const server *s)
{
  char url[180];
  http_close(h);
  h->at = *s; h->in_at = h->in_n = 0; h->reused = 0;
  if (s->tls && s->check) { load_roots(); if (!root_count) { str_copy(h->err, sizeof h->err, "The app's certificate list is missing. Please reinstall the app."); return 0; } }
  fmt(url, sizeof url, "%s://%s:%d/", s->tls ? "https" : "http", s->host, s->port);
  int skip = 0, used = 0, again = 0;
  char tls_err[200];
  tls_err[0] = 0;
  for (;;) {
    http_close(h);
    if ((h->sock = os_connect(s->host, s->port, url, h->stop, h->err, sizeof h->err, skip, &used)) < 0) {
      if (tls_err[0]) str_copy(h->err, sizeof h->err, tls_err);
      return 0;
    }
    h->open = 1;
    if (!s->tls) return 1;
    if (!h->t && !(h->t = os_alloc(sizeof *h->t))) { http_close(h); return 0; }
    tls *t = h->t;
    u8 seed[32];
    u32 days, secs;
    br_ssl_client_init_full(&t->cc, &t->full, roots, root_count);
    os_date(&days, &secs);
    br_x509_minimal_set_time(&t->full, days, secs);
    if (!s->check) { t->any = &any_class; br_ssl_engine_set_x509(&t->cc.eng, &t->any); }
    /* the table-based AES: several times as fast as the constant-time one, and nobody can time it here */
    br_ssl_engine_set_aes_ctr(&t->cc.eng, &br_aes_big_ctr_vtable);
    br_ssl_engine_set_aes_cbc(&t->cc.eng, &br_aes_big_cbcenc_vtable, &br_aes_big_cbcdec_vtable);
    br_ssl_engine_set_buffer(&t->cc.eng, t->io, sizeof t->io, 1);
    os_random(seed, sizeof seed);
    br_ssl_engine_inject_entropy(&t->cc.eng, seed, sizeof seed);
    u32 began = os_ticks();
    h->tls_io = 0;
    if (!br_ssl_client_reset(&t->cc, s->host, 0) || tls_until(h, BR_SSL_SENDAPP, WAIT) != 1) {
      int e = br_ssl_engine_last_error(&t->cc.eng);
      const char *io = h->tls_io == 1 ? "send" : h->tls_io == 2 ? "closed" : h->tls_io == 3 ? "recv" : h->tls_io == 4 ? "timeout" : "";
      os_log("[net] TLS failed, error %d, address %d%s%s", e, used + 1, io[0] ? ", " : "", io);
      if (e || !io[0]) fmt(tls_err, sizeof tls_err, "%s (%d)", tls_words(e), e);
      else fmt(tls_err, sizeof tls_err, "%s (%d, %s)", tls_words(e), e, io);
      str_copy(h->err, sizeof h->err, tls_err);
      http_close(h);
      if (h->stop && *h->stop) return 0;
      /* Error 0 is an I/O stop, not a certificate refusal. Try the same address once more
       * before the next address: the player may still have been leaving the previous host. */
      if (!e && !again) { again = 1; os_sleep(400); continue; }
      again = 0;
      skip = used + 1;
      continue;
    }
    os_log("[net] secure connection after %u ms, certificate %s", os_ticks() - began, s->check ? "checked" : "not checked");
    /* A finished handshake keeps its own POST wait. Handshake retries stay in this function
     * and do not start that wait. */
    if (h->post_timed) h->post_began = os_ticks();
    return 1;
  }
}

/* ---- the answer ---- */
static int next_byte(http *h)
{
  if (h->in_at == h->in_n) {
    int r = raw_read(h, h->in, sizeof h->in, wait_ms(h));
    if (r <= 0) return -1;
    h->in_at = 0; h->in_n = (u32)r;
  }
  return h->in[h->in_at++];
}
static int line(http *h, char *to, int cap)            /* its length, of which what fits is kept; -1: broken off */
{
  int n = 0, c;
  while ((c = next_byte(h)) != '\n') { if (c < 0 || n > 65536) return -1; if (c == '\r') continue; if (n < cap - 1) to[n] = (char)c; n++; }
  to[n < cap ? n : cap - 1] = 0;
  return n;
}

static int try_once(http *h, const char *method, const char *path, const char *headers, const char *type, const u8 *body, u32 body_n)
{
  char l[300];
  int status, n;
  u32 size = (u32)(strlen(path) + strlen(headers) + body_n) + 700;
  char *q = os_alloc(size);
  if (!q) return -1;
  n = fmt(q, (int)size, "%s %s%s HTTP/1.1\r\nHost: %s", method, h->at.base, path, h->at.host);
  if (h->at.port != (h->at.tls ? 443 : 80)) n += fmt(q + n, (int)size - n, ":%d", h->at.port);
  n += fmt(q + n, (int)size - n, "\r\nUser-Agent: SensusTV\r\nAccept: */*\r\n%s", headers);
  if (body) n += fmt(q + n, (int)size - n, "Content-Type: %s\r\n", type && type[0] ? type : "application/octet-stream");
  if (body || method[0] == 'P') n += fmt(q + n, (int)size - n, "Content-Length: %u\r\n", body ? body_n : 0u);
  n += fmt(q + n, (int)size - n, "\r\n");
  if (n < 0 || (u32)n + body_n + 1 > size) { os_free(q); return -1; }
  if (body && body_n) { memcpy(q + n, body, body_n); n += (int)body_n; }
  q[n] = 0;
  int e = raw_write(h, q, (u32)n);
  os_free(q);
  if (e || line(h, l, sizeof l) < 12 || str_find(l, "HTTP/1.")) return -1;
  status = str_int(l + 9, -1);
  h->how = TILL_CLOSED; h->left = 0; h->keep = 1; h->first_chunk = 1; h->location[0] = 0;
  for (;;) {
    if ((n = line(h, l, sizeof l)) < 0) return -1;
    if (!n) break;
    if (!str_find(l, "content-length:") && h->how != CHUNKS) { h->how = LENGTH; h->left = (u32)str_int(l + 15, 0); }
    else if (!str_find(l, "transfer-encoding:") && str_find(l, "chunked") > 0) { h->how = CHUNKS; h->left = 0; }
    else if (!str_find(l, "connection:") && str_find(l, "close") > 0) h->keep = 0;
    else if (!str_find(l, "location:")) {
      const char *v = l + 9;
      while (*v == ' ') v++;
      str_copy(h->location, sizeof h->location, v);
    }
  }
  if (status == 204 || status == 304 || (h->how == LENGTH && !h->left)) h->how = ENDED;
  return status;
}

/* a line in the log for each request: "/Items/<ID>/Images?tag=..." becomes "/Items/#/Images". Posters only if they do not come: there are many */
static void tell(const char *method, const char *path, int status, u32 ms, int fresh)
{
  char t[120];
  int n = 0;
  if (status == 200 && str_find(path, "/Images/") > 0) return;
  while (*path && *path != '?' && n < (int)sizeof t - 2) {
    int k = 0;
    while ((path[k] >= '0' && path[k] <= '9') || ((path[k] | 32) >= 'a' && (path[k] | 32) <= 'f') || path[k] == '-') k++;
    if (k >= 16) { t[n++] = '#'; path += k; continue; }
    if (!k) k = 1;
    while (k-- && n < (int)sizeof t - 2) t[n++] = *path++;
  }
  t[n] = 0;
  if (status < 0) os_log("[http] %s %s: no answer after %u ms", method, t, ms);
  else os_log("[http] %s %s: %d after %u ms%s", method, t, status, ms, fresh ? ", new connection" : "");
}

static int ask_it(http *h, const server *s, const char *method, const char *path, const char *headers, const char *type, const u8 *body, u32 body_n, int *fresh)
{
  h->err[0] = 0;
  if (h->open && h->how != ENDED) http_close(h);
  int same = h->open && h->at.port == s->port && h->at.tls == s->tls && h->at.check == s->check && str_eq(h->at.host, s->host) && str_eq(h->at.base, s->base);
  for (int round = same ? 0 : 1; round < 2; round++) { /* a connection that was kept may have been closed by the server meanwhile */
    if (round) { *fresh = 1; if (!connect_to(h, s)) return -1; }
    int status = try_once(h, method, path, headers, type, body, body_n);
    if (status >= 0) return status;
    http_close(h);
    if (h->stop && *h->stop) break;
  }
  str_copy(h->err, sizeof h->err, "The server did not respond. Please try again.");
  return -1;
}
int http_ask(http *h, const server *s, const char *method, const char *path, const char *headers, const char *body)
{
  u32 t = os_ticks();
  int fresh = 0, status = ask_it(h, s, method, path, headers, "application/json", (const u8 *)body, body ? (u32)strlen(body) : 0, &fresh);
  tell(method, path, status, os_ticks() - t, fresh);
  return status;
}
int http_send(http *h, const server *s, const char *method, const char *path, const char *headers, const char *type, const u8 *body, u32 body_n)
{
  u32 t = os_ticks();
  int fresh = 0, status;
  h->post_timed = 1;
  h->post_began = os_ticks();
  status = ask_it(h, s, method, path, headers, type, body, body_n, &fresh);
  h->post_timed = 0;
  tell(method, path, status, os_ticks() - t, fresh);
  return status;
}

int http_read(http *h, u8 *p, u32 n, u32 ms)
{
  if (h->how == ENDED || !h->open) return h->how == ENDED && h->open ? 0 : -1;
  if (h->how == CHUNKS && !h->left) {
    char l[64];
    if (h->in_at == h->in_n) {                         /* only here may it take as long as it wants */
      int r = raw_read(h, h->in, sizeof h->in, ms);
      if (r == -2) return -2;
      if (r <= 0) { http_close(h); return -1; }
      h->in_at = 0; h->in_n = (u32)r;
    }
    if (!h->first_chunk && line(h, l, sizeof l)) { http_close(h); return -1; }
    h->first_chunk = 0;
    if (line(h, l, sizeof l) < 1) { http_close(h); return -1; }
    for (int i = 0; l[i] && i < 8; i++) { int c = l[i] | 32, d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; if (d < 0) break; h->left = h->left * 16 + (u32)d; }
    if (!h->left) { while (line(h, l, sizeof l) > 0) {} h->how = ENDED; return 0; }
  }
  if (h->how != TILL_CLOSED && n > h->left) n = h->left;
  int r;
  if (h->in_at < h->in_n) { r = (int)(h->in_n - h->in_at < n ? h->in_n - h->in_at : n); memcpy(p, h->in + h->in_at, (u32)r); h->in_at += (u32)r; }
  else r = raw_read(h, p, n, ms);
  if (r == -2) return -2;
  if (r <= 0) { int fine = h->how == TILL_CLOSED && !r; http_close(h); return fine ? 0 : -1; }
  if (h->how != TILL_CLOSED && !(h->left -= (u32)r) && h->how == LENGTH) h->how = ENDED;
  return r;
}
void http_done(http *h) { if (h->how != ENDED || !h->keep) http_close(h); }
const char *http_error(http *h) { return h->err[0] ? h->err : "The connection to the server was lost."; }
const char *http_location(http *h) { return h && h->location[0] ? h->location : ""; }
http *http_new(const volatile int *stop) { http *h = os_alloc(sizeof *h); if (h) { memset(h, 0, sizeof *h); h->stop = stop; h->how = ENDED; } return h; }

static int place_of(const server *from, const char *path, const char *to, server *s, char *out, int cap)
{
  char url[1024];
  const char *p, *end;
  int n = 0;
  if (!str_find(to, "https://") || !str_find(to, "http://")) str_copy(url, sizeof url, to);
  else if (to[0] == '/' && to[1] == '/') fmt(url, sizeof url, "%s:%s", from->tls ? "https" : "http", to);
  else if (to[0] == '/') fmt(url, sizeof url, "%s://%s:%d%s", from->tls ? "https" : "http", from->host, from->port, to);
  else {
    int dir = 0, i;
    for (i = 0; path[i] && path[i] != '?'; i++) if (path[i] == '/') dir = i + 1;
    fmt(url, sizeof url, "%s://%s:%d%.*s%s", from->tls ? "https" : "http", from->host, from->port, dir, path, to);
  }
  p = url;
  if (!str_find(p, "https://")) p += 8; else if (!str_find(p, "http://")) p += 7; else return 0;
  end = p;
  while (*end && *end != '/' && *end != '?') end++;
  if (end == p) return 0;
  {
    char origin[200];
    if (end - url >= (int)sizeof origin) return 0;
    for (const char *c = url; c < end; c++) origin[n++] = *c;
    origin[n] = 0;
    if (!server_parse(s, origin)) return 0;
  }
  if (*end == '?') fmt(out, cap, "/%s", end); else str_copy(out, cap, *end ? end : "/");
  return out[0] != 0;
}

int http_follow(http *h, server *s, char *path, int cap, const char *headers)
{
  for (int hop = 0; hop < 6; hop++) {
    int code = http_ask(h, s, "GET", path, headers ? headers : "", 0);
    if (code != 301 && code != 302 && code != 303 && code != 307 && code != 308) return code;
    {
      char next[1024];
      server ns;
      const char *to = http_location(h);
      http_close(h);
      if (!to[0] || !place_of(s, path, to, &ns, next, sizeof next)) {
        str_copy(h->err, sizeof h->err, "The server sent the request on, and the new address does not read.");
        return -1;
      }
      *s = ns;
      str_copy(path, cap, next);
    }
  }
  str_copy(h->err, sizeof h->err, "The server sent the request on too many times.");
  return -1;
}

u8 *http_all(http *h, const server *s, const char *method, const char *path, const char *headers, const char *body, u32 most, u32 *n, int *status)
{
  u32 cap = 32768;
  server at = *s;
  char here[1024];
  int r, code;
  str_copy(here, sizeof here, path);
  code = method[0] == 'G' && !body ? http_follow(h, &at, here, sizeof here, headers) : http_ask(h, s, method, path, headers, body);
  /* Leave the caller the address that answered, so a later relative line is not resolved against the redirect. */
  if (code >= 0 && method[0] == 'G' && !body) {
    server *out_s = (server *)s;
    char *out_path = (char *)path;
    *out_s = at;
    str_copy(out_path, (int)sizeof here, here);
  }
  *n = 0;
  if (status) *status = code;
  if (code < 0) return 0;
  u8 *p = os_alloc(cap);
  while (p && (r = http_read(h, p + *n, cap - *n - 1, WAIT)) != 0) {
    if (r == -2) continue;
    if (r < 0) { http_close(h); os_free(p); return 0; }
    *n += (u32)r;
    if (cap - *n > 1) continue;
    u8 *q = cap < most ? os_alloc(cap * 2) : 0;
    if (q) memcpy(q, p, *n); else http_close(h);
    os_free(p); p = q; cap *= 2;
  }
  http_done(h);
  if (p && (code < 200 || code > 299)) { fmt(h->err, sizeof h->err, "The server returned an error (%d).", code); os_free(p); return 0; }
  if (p && !*n) { fmt(h->err, sizeof h->err, "The server answered, and the body did not come."); os_free(p); return 0; }
  return p;
}
