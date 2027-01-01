/* SPDX-License-Identifier: GPL-3.0-or-later
 * The program's side of Sensus TV on the head unit, under the kit's host/tile.cpp. It answers what app/qml/main.qml asks for
 * (host/page.def), tells it what the car says, and runs the player (player.c) and the page's network (net.c).
 *
 * Everything here runs on Qt's thread; the car's callback (car.c), the player and the network work on threads of their own and
 * leave what they have for on_beat. */
#include "tile.h"
#include "unit.h"
#include "tv.h"
#include "player.h"
#include "net.h"
#include "logs.h"
#include "os.h"

enum { MAX_FILE = 4 * 1024 * 1024, PATH = 320 };

/* ---- a growing wide string ---- */

typedef struct { wchar_t *p; int n, cap; } Buf;

static int grow(Buf *b, int more)
{
  if (b->n + more + 1 <= b->cap) return 1;
  int cap = b->cap ? b->cap : 256;
  while (cap < b->n + more + 1) cap += cap;
  wchar_t *p = (wchar_t *)ihu_alloc((size_t)cap * sizeof(wchar_t));
  if (!p) return 0;
  if (b->p) { memcpy(p, b->p, (size_t)b->n * sizeof(wchar_t)); ihu_free(b->p); }
  b->p = p;
  b->cap = cap;
  return 1;
}
static void put(Buf *b, const wchar_t *s, int n) { if (n < 0) n = (int)ihu_wcslen(s); if (grow(b, n)) { memcpy(b->p + b->n, s, (size_t)n * sizeof(wchar_t)); b->n += n; b->p[b->n] = 0; } }
static void puts_(Buf *b, const wchar_t *s) { put(b, s, -1); }
static void put_int(Buf *b, int v) { wchar_t t[16]; wsprintfW(t, L"%d", v); puts_(b, t); }
static void put_json(Buf *b, const wchar_t *s, int n)          /* a JSON string with its quotes */
{
  static const wchar_t hex[] = L"0123456789abcdef";
  if (n < 0) n = (int)ihu_wcslen(s);
  if (!grow(b, n + 2)) return;
  put(b, L"\"", 1);
  for (int i = 0; i < n; i++) {
    wchar_t c = s[i];
    if (c == '"') put(b, L"\\\"", 2);
    else if (c == '\\') put(b, L"\\\\", 2);
    else if (c == '\n') put(b, L"\\n", 2);
    else if (c == '\r') put(b, L"\\r", 2);
    else if (c == '\t') put(b, L"\\t", 2);
    else if (c < 0x20) { wchar_t u[6] = { '\\', 'u', '0', '0', hex[(c >> 4) & 15], hex[c & 15] }; put(b, u, 6); }
    else put(b, &c, 1);
  }
  put(b, L"\"", 1);
}
static void done(Buf *b) { if (b->p) ihu_free(b->p); b->p = 0; b->n = b->cap = 0; }

/* ---- files ---- */

/* UTF-8 -> UTF-16 in w (room for n characters); -1 when the bytes are not UTF-8 */
static int utf8(const char *s, int n, wchar_t *w)
{
  const unsigned char *u = (const unsigned char *)s;
  int k = 0;
  for (int i = 0; i < n;) {
    unsigned c = u[i], more = 0;
    if (c < 0x80) more = 0;
    else if ((c & 0xE0) == 0xC0) { c &= 0x1F; more = 1; }
    else if ((c & 0xF0) == 0xE0) { c &= 0x0F; more = 2; }
    else if ((c & 0xF8) == 0xF0) { c &= 0x07; more = 3; }
    else return -1;
    if (more && i + (int)more >= n) return -1;
    for (unsigned j = 1; j <= more; j++) {
      if ((u[i + j] & 0xC0) != 0x80) return -1;
      c = (c << 6) | (u[i + j] & 0x3F);
    }
    i += 1 + (int)more;
    if (c >= 0x10000) { c -= 0x10000; w[k++] = (wchar_t)(0xD800 + (c >> 10)); w[k++] = (wchar_t)(0xDC00 + (c & 0x3FF)); }
    else w[k++] = (wchar_t)c;
  }
  return k;
}

/* UTF-8 (or Latin-1 when it is not UTF-8) -> a new wide string; *n its length */
static wchar_t *read_text(const wchar_t *path, int *n, DWORD *err)
{
  *n = 0;
  *err = 0;
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (f == INVALID_HANDLE_VALUE) { *err = GetLastError(); return 0; }
  DWORD size = GetFileSize(f, 0), got = 0;
  if (size > MAX_FILE) { CloseHandle(f); *err = 0xE0000001u; return 0; }
  char *raw = (char *)ihu_alloc(size + 1);
  wchar_t *w = (wchar_t *)ihu_alloc(((size_t)size + 1) * sizeof(wchar_t));
  if (!raw || !w || (size && (!ReadFile(f, raw, size, &got, 0) || got != size))) {
    *err = GetLastError();
    CloseHandle(f);
    if (raw) ihu_free(raw);
    if (w) ihu_free(w);
    return 0;
  }
  CloseHandle(f);
  int k = utf8(raw, (int)size, w);
  if (k < 0) {                                           /* not UTF-8: take the bytes as they are */
    for (DWORD i = 0; i < size; i++) w[i] = (unsigned char)raw[i];
    k = (int)size;
  }
  w[k] = 0;
  ihu_free(raw);
  *n = k;
  return w;
}

static int write_text(const wchar_t *path, const wchar_t *s, int n)   /* as UTF-8 */
{
  char *u = (char *)ihu_alloc((size_t)n * 3 + 1);
  if (!u) return 0;
  int k = 0;
  for (int i = 0; i < n; i++) {
    unsigned c = s[i];
    if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) {
      c = 0x10000 + ((c - 0xD800) << 10) + (s[i + 1] - 0xDC00);
      i++;
      u[k++] = (char)(0xF0 | (c >> 18)); u[k++] = (char)(0x80 | ((c >> 12) & 63)); u[k++] = (char)(0x80 | ((c >> 6) & 63)); u[k++] = (char)(0x80 | (c & 63));
    } else if (c < 0x80) u[k++] = (char)c;
    else if (c < 0x800) { u[k++] = (char)(0xC0 | (c >> 6)); u[k++] = (char)(0x80 | (c & 63)); }
    else { u[k++] = (char)(0xE0 | (c >> 12)); u[k++] = (char)(0x80 | ((c >> 6) & 63)); u[k++] = (char)(0x80 | (c & 63)); }
  }
  DWORD put_ = 0;
  HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  int ok = f != INVALID_HANDLE_VALUE && WriteFile(f, u, (DWORD)k, &put_, 0) && put_ == (DWORD)k;
  if (f != INVALID_HANDLE_VALUE) { FlushFileBuffers(f); CloseHandle(f); }
  ihu_free(u);
  return ok;
}

static wchar_t *zcopy(const wchar_t *s, int n)          /* a QString's text, with an end */
{
  wchar_t *z = (wchar_t *)ihu_alloc(((size_t)n + 1) * sizeof(wchar_t));
  if (z) { memcpy(z, s, (size_t)n * sizeof(wchar_t)); z[n] = 0; }
  return z;
}

static void state_path(wchar_t *p) { wsprintfW(p, L"%sdata\\state.json", tile_base()); }

/* ---- answers to the page ---- */

static void reply(int id, int status, const wchar_t *url, const wchar_t *text, int n, const wchar_t *error)
{
  Buf b = { 0, 0, 0 };
  puts_(&b, L"{\"id\":"); put_int(&b, id);
  puts_(&b, L",\"status\":"); put_int(&b, status);
  puts_(&b, L",\"url\":"); put_json(&b, url, -1);
  puts_(&b, L",\"text\":"); put_json(&b, text ? text : L"", text ? n : 0);
  puts_(&b, L",\"error\":"); put_json(&b, error ? error : L"", -1);
  puts_(&b, L"}");
  if (b.p) tile_set_text("fetched", b.p, b.n);
  else ihu_log(L"[tv] no memory for an answer of %d characters", n);
  done(&b);
}

/* "\UH1\SensusTV\a.m3u" <-> "file:///UH1/SensusTV/a.m3u": the page resolves relative addresses (an EPG next to a playlist) on URLs */
static void to_url(const wchar_t *path, wchar_t *url)
{
  int k = 0;
  const wchar_t *pre = L"file://";
  while (*pre) url[k++] = *pre++;
  for (; *path && k < PATH + 16; path++) url[k++] = *path == '\\' ? '/' : *path;
  url[k] = 0;
}
static int from_url(const wchar_t *url, int n, wchar_t *path)
{
  if (n < 8 || url[0] != 'f' || url[1] != 'i' || url[2] != 'l' || url[3] != 'e' || url[4] != ':' || url[5] != '/' || url[6] != '/') return 0;
  int k = 0;
  for (int i = 7; i < n && k < PATH - 1; i++) path[k++] = url[i] == '/' ? '\\' : url[i];
  path[k] = 0;
  return k > 0;
}

static void answer_file(int id, const wchar_t *path)
{
  wchar_t url[PATH + 24];
  int n = 0;
  DWORD err = 0;
  to_url(path, url);
  wchar_t *text = read_text(path, &n, &err);
  if (!text) {
    wchar_t why[64];
    if (err == 0xE0000001u) wsprintfW(why, L"больше 4 МБ");
    else wsprintfW(why, L"ошибка %u", err);
    ihu_log(L"[usb] cannot read a file: %s", why);
    reply(id, 404, url, 0, 0, why);
    return;
  }
  ihu_log(L"[usb] read %d characters", n);
  reply(id, 200, url, text, n, 0);
  ihu_free(text);
}

void tv_file(int id, const wchar_t *path, int n)
{
  wchar_t *p = zcopy(path, n);
  if (p) { answer_file(id, p); ihu_free(p); }
}

/* a QString's text as UTF-8, ended with a 0; 0 if it does not fit */
static int to_utf8(const wchar_t *s, int n, char *out, int cap)
{
  int k = 0;
  for (int i = 0; i < n; i++) {
    unsigned c = s[i];
    if (k + 4 >= cap) return 0;
    if (c < 0x80) out[k++] = (char)c;
    else if (c < 0x800) { out[k++] = (char)(0xC0 | (c >> 6)); out[k++] = (char)(0x80 | (c & 63)); }
    else { out[k++] = (char)(0xE0 | (c >> 12)); out[k++] = (char)(0x80 | ((c >> 6) & 63)); out[k++] = (char)(0x80 | (c & 63)); }
  }
  out[k] = 0;
  return 1;
}

void tv_fetch(int id, const wchar_t *url, int n)
{
  wchar_t path[PATH];
  char u[1024];
  if (from_url(url, n, path)) { answer_file(id, path); return; }
  if (!to_utf8(url, n, u, sizeof u) || !net_fetch(id, u)) {
    wchar_t *w = zcopy(url, n);
    reply(id, 0, w ? w : L"", 0, 0, L"слишком длинный адрес или слишком много запросов");
    if (w) ihu_free(w);
  }
}

/* finished requests of the page, from Qt's thread */
static void fetch_replies(void)
{
  int id, status;
  char url[1024], err[160];
  u8 *text;
  u32 n;
  while (net_done(&id, &status, url, sizeof url, &text, &n, err, sizeof err)) {
    wchar_t wu[1024], we[160], *wt = 0;
    int k = utf8(url, (int)strlen(url), wu), e = utf8(err, (int)strlen(err), we), m = 0;
    if (k < 0) k = 0;
    if (e < 0) e = 0;
    wu[k] = 0; we[e] = 0;
    if (text) {
      /* Widening a large body to UTF-16, then to JSON, has restarted the unit after a finished check. */
      if (n > 4 * 1024 * 1024) {
        os_free(text);
        text = 0;
        n = 0;
        status = 0;
        str_copy(err, sizeof err, "ответ слишком большой");
        e = utf8(err, (int)strlen(err), we); if (e < 0) e = 0; we[e] = 0;
      } else {
        wt = (wchar_t *)ihu_alloc(((size_t)n + 1) * sizeof(wchar_t));
        if (wt) {
          m = utf8((const char *)text, (int)n, wt);
          /* Binary is not a playlist or a guide. Widening it has restarted the unit. */
          if (m < 0) { ihu_free(wt); wt = 0; m = 0; status = 0; str_copy(err, sizeof err, "ответ не текст"); e = utf8(err, (int)strlen(err), we); if (e < 0) e = 0; we[e] = 0; }
        }
        os_free(text);
      }
    }
    reply(id, !wt && status >= 200 && status <= 299 ? 0 : (wt && status >= 200 && status <= 299 ? 200 : status), wu, wt, m, e ? we : 0);
    if (wt) ihu_free(wt);
  }
}

/* ---- USB sticks: the unit shows each as a folder \UH<number> ---- */

static int wanted(const wchar_t *name)
{
  int n = (int)ihu_wcslen(name);
  wchar_t low[64];
  if (n >= 63) return 0;
  for (int i = 0; i <= n; i++) low[i] = name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i];
  const wchar_t *ends[] = { L".m3u", L".m3u8", L".xml" };
  for (unsigned e = 0; e < sizeof ends / sizeof *ends; e++) {
    int k = (int)ihu_wcslen(ends[e]);
    if (n > k) {
      int same = 1;
      for (int i = 0; i < k; i++) if (low[n - k + i] != ends[e][i]) same = 0;
      if (same) return 1;
    }
  }
  const wchar_t *s = L"sources.json";
  for (int i = 0; ; i++) { if (low[i] != s[i]) return 0; if (!s[i]) return 1; }
}

static void scan_folder(Buf *b, int *count, const wchar_t *folder, const wchar_t *shown)
{
  wchar_t pattern[PATH], path[PATH];
  WIN32_FIND_DATAW fd;
  wsprintfW(pattern, L"%s\\*", folder);
  HANDLE h = FindFirstFileW(pattern, &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !wanted(fd.cFileName) || *count >= 50) continue;
    wsprintfW(path, L"%s\\%s", folder, fd.cFileName);
    puts_(b, *count ? L",{\"path\":" : L"{\"path\":"); put_json(b, path, -1);
    puts_(b, L",\"name\":"); put_json(b, fd.cFileName, -1);
    puts_(b, L",\"folder\":"); put_json(b, shown, -1);
    puts_(b, L",\"size\":"); put_int(b, (int)fd.nFileSizeLow);
    puts_(b, L"}");
    (*count)++;
  } while (FindNextFileW(h, &fd));
  FindClose(h);
}

static unsigned usb_said;                                /* what the page was told last, as a sum */

static void usb_tell(int always)
{
  Buf b = { 0, 0, 0 };
  int count = 0, sticks = 0;
  WIN32_FIND_DATAW fd;
  puts_(&b, L"{\"files\":[");
  HANDLE h = FindFirstFileW(L"\\UH*", &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
      wchar_t root[PATH], sub[PATH], shown[80];
      sticks++;
      wsprintfW(root, L"\\%s", fd.cFileName);
      wsprintfW(shown, L"USB:\\");
      scan_folder(&b, &count, root, shown);
      wsprintfW(sub, L"\\%s\\SensusTV", fd.cFileName);
      wsprintfW(shown, L"USB:\\SensusTV");
      scan_folder(&b, &count, sub, shown);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  puts_(&b, L"],\"present\":");
  puts_(&b, sticks ? L"true}" : L"false}");
  unsigned sum = 0;
  for (int i = 0; i < b.n; i++) sum = sum * 31 + b.p[i];
  if (b.p && (always || sum != usb_said)) {
    if (sum != usb_said) ihu_log(L"[usb] %d stick(s), %d file(s) for the app", sticks, count);
    usb_said = sum;
    tile_set_text("usb", b.p, b.n);
  }
  done(&b);
}

void tv_usb_scan(void) { usb_tell(1); }

/* ---- the phone ---- */

void tv_relay(const wchar_t *base, int n, const wchar_t *page, int m)
{
  char b[200], p[300];
  if (!to_utf8(base, n, b, sizeof b) || !to_utf8(page, m, p, sizeof p)) return;
  net_relay(b, p);
}
void tv_relay_cancel(void) { net_relay_cancel(); }

static int relay_told = -1;
static void relay_tell(void)
{
  const char *link, *base, *err;
  const u8 *plain;
  u32 n;
  int state = net_relay_state(&link, &base, &err, &plain, &n);
  if (state == relay_told) return;
  relay_told = state;
  if (state == RELAY_IDLE) return;
  Buf b = { 0, 0, 0 };
  wchar_t w[800];
  int k;
  puts_(&b, state == RELAY_WAITING ? L"{\"state\":\"waiting\"" : state == RELAY_RECEIVED ? L"{\"state\":\"received\"" : L"{\"state\":\"error\"");
  k = utf8(link, (int)strlen(link), w); if (k < 0) k = 0; puts_(&b, L",\"link\":"); put_json(&b, w, k);
  k = utf8(base, (int)strlen(base), w); if (k < 0) k = 0; puts_(&b, L",\"base\":"); put_json(&b, w, k);
  k = utf8(err, (int)strlen(err), w); if (k < 0) k = 0; puts_(&b, L",\"error\":"); put_json(&b, w, k);
  if (state == RELAY_RECEIVED && plain) {
    wchar_t *t = (wchar_t *)ihu_alloc(((size_t)n + 1) * sizeof(wchar_t));
    int m = t ? utf8((const char *)plain, (int)n, t) : -1;
    puts_(&b, L",\"payload\":");
    put_json(&b, t ? t : L"", m > 0 ? m : 0);
    if (t) ihu_free(t);
  }
  puts_(&b, L"}");
  if (b.p) tile_set_text("relay", b.p, b.n);
  done(&b);
}

/* ---- the player ---- */

static struct { int x, y, w, h, picture; } area;
static int shown = 1;

void tv_play(const wchar_t *url, int n)
{
  char u[1024];
  if (!to_utf8(url, n, u, sizeof u)) { tile_set_text("playerState", L"error", 5); return; }
  tile_fast(1);
  player_play(u);
}
void tv_max_height(int height) { player_max_height(height); }
void tv_variant(int w, int h, int bw) { player_variant(w, h, bw); }
void tv_stop(void) { tile_fast(0); player_stop(); }
void tv_pause(int paused) { tile_fast(!paused); player_pause(paused); }
void tv_seek(int ms) { player_seek(ms); }

void tv_video_place(int x, int y, int w, int h, int picture)
{
  ihu_log(L"[video] place %d,%d %dx%d, picture %d", x, y, w, h, picture);
  area.x = x; area.y = y; area.w = w; area.h = h; area.picture = picture;
  if (w > 0 && h > 0) player_frame(w, h);
  player_picture(picture && shown);
  tile_redraw();
}

void on_shown(int on)                                  /* the app's window is on the screen or not: no decoder while nobody looks */
{
  shown = on;
  player_picture(area.picture && on);
}

void on_draw(void)
{
  /* pictures have to leave the decoder while the first segment is still loading; waiting for "playing" filled the
   * decoder's row, blocked the player, and left the screen on «Подключаюсь…» with a few seconds of sound */
  if (shown && area.picture && (player_state == PLAYER_PLAYING || player_state == PLAYER_LOADING))
    picture_draw(area.x, area.y, area.w, area.h);
}

static int player_told = -1;
static unsigned detail_beats;
static void player_tell(void)
{
  int s = player_state;
  if (s != player_told) {
    static const wchar_t *const names[] = { L"idle", L"loading", L"playing", L"paused", L"error" };
    player_told = s;
    tile_set_text("playerState", names[s], (int)ihu_wcslen(names[s]));
    const char *t = player_trouble();
    if (s == PLAYER_ERROR && t[0]) LOG("[player] trouble: %s", t);
  }
  if (++detail_beats >= 50) {                          /* once a second, for the diagnostics */
    char d[1024];
    wchar_t w[1024];
    detail_beats = 0;
    player_detail(d, sizeof d);
    int k = utf8(d, (int)strlen(d), w);
    if (k > 0) tile_set_text("playerDetail", w, k);
    {
      char t[48];
      wchar_t tw[48];
      fmt(t, sizeof t, "%u %u %d", player_time(), player_span(), player_can_seek());
      k = utf8(t, (int)strlen(t), tw);
      if (k > 0) tile_set_text("playerClock", tw, k);
    }
  }
  if (player_frames()) tile_redraw();
}

void tv_saved(const wchar_t *text, int n)
{
  wchar_t path[PATH];
  state_path(path);
  if (!write_text(path, text, n)) ihu_log(L"[tv] the state could not be saved: error %u", GetLastError());
}

void tv_log(const wchar_t *text, int n)
{
  wchar_t line[200];
  int k = n < 199 ? n : 199;
  memcpy(line, text, (size_t)k * sizeof(wchar_t));
  line[k] = 0;
  ihu_log(L"%s", line);
}

void tv_send_logs(void) { logs_send(); }
void tv_send_logs_cancel(void) { logs_cancel(); }

static int logs_told = -1;
static char logs_code_told[16];
static void logs_tell(void)
{
  const char *code, *page, *err;
  u32 now_n, before_n;
  int state = logs_state(&code, &page, &err, &now_n, &before_n);
  if (state == logs_told && str_eq(code, logs_code_told)) return;
  logs_told = state;
  str_copy(logs_code_told, sizeof logs_code_told, code);
  if (state == LOGS_IDLE) return;
  Buf b = { 0, 0, 0 };
  wchar_t w[200];
  int k;
  puts_(&b, state == LOGS_SENDING ? L"{\"state\":\"sending\"" : state == LOGS_SENT ? L"{\"state\":\"sent\"" : L"{\"state\":\"error\"");
  k = utf8(code, (int)strlen(code), w); if (k < 0) k = 0; puts_(&b, L",\"code\":"); put_json(&b, w, k);
  k = utf8(page, (int)strlen(page), w); if (k < 0) k = 0; puts_(&b, L",\"page\":"); put_json(&b, w, k);
  k = utf8(err, (int)strlen(err), w); if (k < 0) k = 0; puts_(&b, L",\"error\":"); put_json(&b, w, k);
  puts_(&b, L",\"now\":"); put_int(&b, (int)now_n);
  puts_(&b, L",\"before\":"); put_int(&b, (int)before_n);
  puts_(&b, L"}");
  if (b.p) tile_set_text("logSend", b.p, b.n);
  done(&b);
}

/* ---- moments ---- */

static int told_state = -1, told_level = -2, told_restricted = -2, told_reports = -1, told_heard = -1;
static unsigned beats;

static void tell_car_source(void)
{
  wchar_t s[120];
  if (car_state == CAR_LISTENING)
    wsprintfW(s, L"QVICIFHUInfo: подписка есть, сообщений %d (машина шлёт только изменения)", car_heard);
  else if (car_state == CAR_ASKING) wsprintfW(s, L"QVICIFHUInfo: подписываюсь\u2026");
  else if (car_state == CAR_REFUSED) wsprintfW(s, L"QVICIFHUInfo: блок отказал");
  else if (car_state == CAR_NOT_32) wsprintfW(s, L"не IHU 3.2: сигнал не запрашивается");
  else wsprintfW(s, L"не запрошен");
  tile_set_text("carSource", s, (int)ihu_wcslen(s));
}

void on_start(void)
{
  wchar_t path[PATH], unit[64];
  int n = 0;
  DWORD err = 0;
  const wchar_t *v = tile_version();
  tile_set_text("version", v, (int)ihu_wcslen(v));
  wsprintfW(unit, L"%s", unit_kind() == UNIT_32 ? L"IHU 3.2 (по драйверу дисплея)" : unit_kind() == UNIT_30 ? L"IHU 3.0" : L"не определён");
  tile_set_text("unitInfo", unit, (int)ihu_wcslen(unit));

  wsprintfW(path, L"%sdata", tile_base());
  CreateDirectoryW(path, 0);
  unit_start();
  net_start();
  permit_start();
  video_check();
  player_start();
  state_path(path);
  wchar_t *stored = read_text(path, &n, &err);           /* first the saved state, then the catalog: the catalog starts the page */
  if (stored) { ihu_log(L"[tv] state given back: %d characters", n); tile_set_text("stored", stored, n); ihu_free(stored); }
  wsprintfW(path, L"%sqml\\sources.json", tile_dir());
  wchar_t *catalog = read_text(path, &n, &err);
  if (catalog) { tile_set_text("catalogText", catalog, n); ihu_free(catalog); }
  else ihu_log(L"[tv] no catalog: error %u", err);

  usb_tell(1);
  car_start();
  tell_car_source();
  told_state = car_state;
}

void on_fast(void)
{
  /* The car log kept copying pictures after the screen had stopped taking them. Ask for the draw while a picture is on. */
  if (shown && area.picture && (player_state == PLAYER_PLAYING || player_state == PLAYER_LOADING)) tile_redraw();
  else if (player_frames()) tile_redraw();
}

void on_beat(void)
{
  if (car_state != told_state || car_heard != told_heard) { told_state = car_state; told_heard = car_heard; tell_car_source(); }
  if (car_reports != told_reports) {
    told_reports = car_reports;
    int level = car_level, r = car_restricted;
    if (level != told_level) { told_level = level; tile_set("carSpeedLevel", level); }
    if (r != told_restricted) { told_restricted = r; tile_set("carRestricted", r); }
    ihu_log(L"[tv] the page has speed level %d, restricted %d", level, r);
  }
  if (++beats >= 150) { beats = 0; usb_tell(0); }      /* every 3 s: a stick that came or went */
  permit_beat();
  fetch_replies();
  relay_tell();
  logs_tell();
  player_watch();
  player_tell();
}

void on_end(void) { tile_fast(0); player_stop(); permit_stop(); }
