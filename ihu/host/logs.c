/* SPDX-License-Identifier: GPL-3.0-or-later
 * Send this run's view.log and the previous view.1.log to the project's receiver.
 * The bytes go as they are. The car shows the short code the receiver returns.
 * The receiver is the public HTTPS page. The car shows the code from that page. */
#include "unit.h"
#include "os.h"
#include "http.h"
#include "logs.h"
#include "tile.h"
#include "player.h"

#ifndef LOG_RECEIVER
#define LOG_RECEIVER "https://sensus-logs.apps.grok.bot"
#endif

enum { LOG_MOST = 512 * 1024 };

static struct {
  volatile int seq, state;
  char code[16], err[160];
  u32 now_n, before_n;
} logs;

const char *logs_page(void) { return LOG_RECEIVER; }

static int read_file(const wchar_t *path, u8 **out, u32 *n)
{
  *out = 0;
  *n = 0;
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (f == INVALID_HANDLE_VALUE) return 0;
  DWORD size = GetFileSize(f, 0), got = 0;
  if (size == 0xffffffff || size > LOG_MOST) { CloseHandle(f); return -1; }
  u8 *p = os_alloc(size ? size : 1);
  if (!p || (size && (!ReadFile(f, p, size, &got, 0) || got != size))) {
    CloseHandle(f);
    if (p) os_free(p);
    return -1;
  }
  CloseHandle(f);
  *out = p;
  *n = size;
  return 1;
}

static int read_named(const wchar_t *name, u8 **out, u32 *n)
{
  wchar_t path[360];
  wsprintfW(path, L"\\HDD3\\homebrew\\logs\\%s\\%s", LOG_NAME, name);
  int r = read_file(path, out, n);
  if (r) return r;
  wsprintfW(path, L"%s%s", g_data ? g_data : tile_base(), name);
  return read_file(path, out, n);
}

static void put_u32(u8 *p, u32 v)
{
  p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v;
}

static int code_of(const u8 *text, u32 n, char *out, int cap)
{
  const char *p = (const char *)text;
  u32 i;
  out[0] = 0;
  for (i = 0; i + 8 < n; i++) {
    if (p[i] == '"' && p[i + 1] == 'c' && p[i + 2] == 'o' && p[i + 3] == 'd' && p[i + 4] == 'e' && p[i + 5] == '"') {
      u32 k = i + 6;
      while (k < n && (p[k] == ' ' || p[k] == ':')) k++;
      if (k >= n || p[k] != '"') return 0;
      k++;
      int m = 0;
      while (k < n && p[k] != '"' && m < cap - 1) out[m++] = p[k++];
      out[m] = 0;
      return m >= 4;
    }
  }
  return 0;
}

static int split_url(const char *url, server *s, char *path, int cap)
{
  char origin[200];
  int n = 0;
  const char *p = url, *end;
  if (!str_find(p, "https://")) p += 8; else return 0;
  end = p;
  while (*end && *end != '/' && *end != '?') end++;
  if (end == p || end - url >= (int)sizeof origin) return 0;
  for (const char *c = url; c < end; c++) origin[n++] = *c;
  origin[n] = 0;
  if (!server_parse(s, origin)) return 0;
  if (*end == '?') fmt(path, cap, "/%s", end);
  else str_copy(path, cap, *end ? end : "/");
  return 1;
}

static void send_job(void *arg)
{
  int seq = (int)(size_t)arg;
  u8 *now = 0, *before = 0, *body = 0, *answer = 0;
  u32 now_n = 0, before_n = 0, body_n = 0, got = 0;
  int status = 0;
  http *h = 0;
  server s;
  char path[160], url[240];
  int have_now, have_before;

  have_now = read_named(L"view.log", &now, &now_n);
  have_before = read_named(L"view.1.log", &before, &before_n);
  if (seq != logs.seq) goto out;
  if (have_now < 0 || have_before < 0) {
    str_copy(logs.err, sizeof logs.err, "лог больше 512 КБ или не читается");
    logs.state = LOGS_ERROR;
    goto out;
  }
  if (have_now == 0 && have_before == 0) {
    str_copy(logs.err, sizeof logs.err, "файлов view.log и view.1.log нет");
    logs.state = LOGS_ERROR;
    goto out;
  }
  logs.now_n = now_n;
  logs.before_n = before_n;
  LOG("[logs] read view.log %u bytes, view.1.log %u bytes", now_n, before_n);

  if (!LOG_RECEIVER[0]) {
    str_copy(logs.err, sizeof logs.err, "адрес приёмника ещё не задан");
    logs.state = LOGS_ERROR;
    goto out;
  }

  body_n = 4 + 4 + now_n + 4 + before_n;
  body = os_alloc(body_n);
  if (!body) {
    str_copy(logs.err, sizeof logs.err, "нет памяти для отправки");
    logs.state = LOGS_ERROR;
    goto out;
  }
  body[0] = 'S'; body[1] = 'T'; body[2] = 'V'; body[3] = '1';
  put_u32(body + 4, now_n);
  if (now_n) memcpy(body + 8, now, now_n);
  put_u32(body + 8 + now_n, before_n);
  if (before_n) memcpy(body + 12 + now_n, before, before_n);

  fmt(url, sizeof url, "%s/api/logs", LOG_RECEIVER);
  if (!split_url(url, &s, path, sizeof path)) {
    str_copy(logs.err, sizeof logs.err, "адрес приёмника не читается");
    logs.state = LOGS_ERROR;
    goto out;
  }
  h = http_new(0);
  if (!h) {
    str_copy(logs.err, sizeof logs.err, "нет памяти для отправки");
    logs.state = LOGS_ERROR;
    goto out;
  }
  /* Opening the log page asks the player to stop. That stop is asynchronous: the player
   * thread can still be in a read on the previous host. The unit serves one registered
   * host at a time, so the log send waits until that thread has left the stream. */
  /* A stop does not end the session at once: a read can last 15 seconds, and the
   * unit serves one host at a time. Wait until that thread has left the stream. */
  for (int wait = 0; wait < 200; wait++) {
    int st = player_state;
    if (!player_busy && st != PLAYER_LOADING && st != PLAYER_PLAYING) break;
    Sleep(100);
  }
  LOG("[logs] player state %d busy %d before send", player_state, player_busy);
  /* -1 means the HTTP client got no status. Retry: the first name lookup can fail,
   * and the host change after playback can miss the first connect. */
  for (int attempt = 0; attempt < 3; attempt++) {
    if (seq != logs.seq) goto out;
    if (attempt) {
      http_close(h);
      Sleep(800);
    }
    status = http_send(h, &s, "POST", path, "", "application/octet-stream", body, body_n);
    if (status >= 0) break;
    LOG("[logs] send attempt %d: %s", attempt + 1, http_error(h));
  }
  if (status < 0) {
    fmt(logs.err, sizeof logs.err, "связь не прошла: %s", http_error(h));
    logs.state = LOGS_ERROR;
    goto out;
  }
  if (status < 200 || status > 299) {
    fmt(logs.err, sizeof logs.err, "приёмник ответил %d", status);
    logs.state = LOGS_ERROR;
    goto out;
  }
  answer = os_alloc(512);
  if (!answer) {
    str_copy(logs.err, sizeof logs.err, "нет памяти для ответа");
    logs.state = LOGS_ERROR;
    goto out;
  }
  for (int r; (r = http_read(h, answer + got, 511 - got, 15000)) != 0; ) {
    if (r == -2) continue;
    if (r < 0) break;
    got += (u32)r;
    if (got >= 511) break;
  }
  answer[got] = 0;
  if (seq != logs.seq) goto out;
  if (!code_of(answer, got, logs.code, sizeof logs.code)) {
    str_copy(logs.err, sizeof logs.err, "приёмник не вернул код");
    logs.state = LOGS_ERROR;
    goto out;
  }
  LOG("[logs] receiver gave a code");
  logs.state = LOGS_SENT;
out:
  if (h) { http_close(h); os_free(h); }
  if (now) os_free(now);
  if (before) os_free(before);
  if (body) os_free(body);
  if (answer) os_free(answer);
}

void logs_send(void)
{
  logs.seq++;
  logs.code[0] = 0;
  logs.err[0] = 0;
  logs.now_n = logs.before_n = 0;
  logs.state = LOGS_SENDING;
  LOG("[logs] sending view.log and view.1.log");
  os_thread("logs", send_job, (void *)(size_t)logs.seq);
}

void logs_cancel(void) { logs.seq++; logs.state = LOGS_IDLE; }

int logs_state(const char **code, const char **page, const char **err, u32 *now_n, u32 *before_n)
{
  *code = logs.code;
  *page = LOG_RECEIVER;
  *err = logs.err;
  *now_n = logs.now_n;
  *before_n = logs.before_n;
  return logs.state;
}
