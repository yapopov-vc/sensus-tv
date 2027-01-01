/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Android Auto+ (aaayd), core/aac.c; GPL-3.0. Unchanged. */
/* aac.c - see aac.h. Written after ISO/IEC 14496-3, subpart 4, for the one profile a phone uses here. The tables are FFmpeg's.
 *
 * A frame: for each channel the spectrum of 2048 samples (or eight of 256), in bands with a scale each, coded with one of eleven
 * books. Out of that: the values, the two channels taken apart (M/S, intensity), noise where only its loudness was sent, the
 * filter over the spectrum (TNS), and back into samples, of which the second half is laid over the next frame's first. */
#include "aac.h"
#include "aac_tables.h"

enum { LONG = 1024, SHORT = 128, BANDS = 120, FRAME_MOST = 8191, NOISE = 13, SIDE_BACK = 14, SIDE = 15, FAST = 9 };
enum { ONLY_LONG, LONG_START, EIGHT_SHORT, LONG_STOP };
typedef struct { const u8 *p; u32 at, end; int over; } bits;
typedef struct { u32 *code; u16 *what; u8 *len; int n; u16 fast[1 << FAST]; } book;      /* in the order of the codes, counted from the top bit */

typedef struct {                                       /* how a channel's frame is cut up */
  int kind, shape, most, groups, group[8];             /* kind: ONLY_LONG ...; most: bands in use; group: windows in each */
} layout;
typedef struct {
  layout l;
  u8 cb[BANDS]; short scale[BANDS];
  struct { int filters; struct { int length, order, down; float k[13]; } f[3]; } tns[8];
  int has_tns;
  int q[LONG];
  float x[LONG], late[LONG];                           /* the spectrum; what is laid over the next frame */
  int shape_before;
} chan;

struct aac {
  book b[12];
  u32 code[1400]; u16 what[1400]; u8 len[1400];
  float third[8192], step[512];                        /* n to the power 4/3; 2 to the power (n - 256)/4 */
  float slope[2][LONG], slope_s[2][SHORT];             /* the rising half of a window: 0 a sine, 1 Kaiser-Bessel */
  float turn[LONG / 2][2], turn_s[SHORT / 2][2], root[LONG / 4][2];
  chan c[2];
  u8 same[BANDS];                                      /* M/S */
  u32 seed, seeds[BANDS];
  float work[LONG / 2][2], d[LONG], z[2 * LONG];
  short pairs[2 * LONG];
  u8 in[FRAME_MOST + 1];
  u32 have;
  u32 hz;                                              /* the rate of the last good frame; 48000 until one arrives */
  const u16 *long_bands, *short_bands;
  int long_n, short_n;
  const char *trouble;
};

/* ---- numbers, without a mathematics library ---- */
#define PI 3.14159265358979323846
static double sine(double x)                           /* -pi to pi */
{
  double t = x, s = x;
  for (int i = 1; i < 14; i++) { t *= -x * x / ((2 * i) * (2 * i + 1)); s += t; }
  return s;
}
static double cosine(double x) { return x > PI / 2 ? -sine(x - PI / 2) : sine(x + PI / 2); }      /* 0 to pi */
static double root_of(double x)
{
  if (x <= 0) return 0;
  double r = x > 1 ? x : 1;
  for (int i = 0; i < 80; i++) { double n = (r + x / r) / 2; if (n >= r) break; r = n; }
  return r;
}
static double cube_root(double x) { double r = x > 1 ? x : 1; for (int i = 0; i < 60; i++) { double n = (2 * r + x / (r * r)) / 3; if (n >= r) break; r = n; } return r; }

static void kaiser(float *w, int n, double alpha)
{
  double all = 0, sum = 0;
  for (int pass = 0; pass < 2; pass++) for (int i = 0; i <= n; i++) {
    double k = 2.0 * i / n - 1, q = PI * alpha * PI * alpha * (1 - k * k) / 4, t = 1, s = 1;      /* the Bessel function I0, as a series */
    for (int j = 1; j < 50; j++) { t *= q / ((double)j * j); s += t; }
    if (!pass) all += s; else if (i < n) { sum += s; w[i] = (float)root_of(sum / all); }
  }
}

static void book_make(aac *a, book *b, int *from, const void *codes, int wide, const u8 *len, int n)
{
  b->code = a->code + *from; b->what = a->what + *from; b->len = a->len + *from; b->n = n;
  *from += n;
  for (int i = 0; i < n; i++) {
    u32 c = (wide ? ((const u32 *)codes)[i] : ((const u16 *)codes)[i]) << (32 - len[i]);
    int k = i;
    for (; k > 0 && b->code[k - 1] > c; k--) { b->code[k] = b->code[k - 1]; b->what[k] = b->what[k - 1]; b->len[k] = b->len[k - 1]; }
    b->code[k] = c; b->what[k] = (u16)i; b->len[k] = len[i];
  }
  for (int i = 0, k = 0; i < 1 << FAST; i++) {         /* where the code that begins with these bits is, or the first of several */
    u32 top = (u32)i << (32 - FAST);
    while (k + 1 < n && b->code[k + 1] <= top) k++;
    b->fast[i] = (u16)k;
  }
}

size_t aac_size(void) { return sizeof(aac); }
void aac_reset(aac *a)
{
  for (int i = 0; i < 2; i++) { memset(a->c[i].late, 0, sizeof a->c[i].late); a->c[i].shape_before = 0; }
  a->have = 0; a->seed = 1; a->trouble = "";
  a->hz = 48000;
  a->long_bands = long_bands; a->long_n = (int)(sizeof long_bands / 2) - 1;
  a->short_bands = short_bands; a->short_n = (int)(sizeof short_bands / 2) - 1;
}
void aac_init(aac *a)
{
  int at = 0;
  memset(a, 0, sizeof *a);
  book_make(a, &a->b[0], &at, code0, 1, bits0, 121);
#define BOOK(i) book_make(a, &a->b[i], &at, code##i, 0, bits##i, (int)sizeof bits##i)
  BOOK(1); BOOK(2); BOOK(3); BOOK(4); BOOK(5); BOOK(6); BOOK(7); BOOK(8); BOOK(9); BOOK(10); BOOK(11);
  for (int i = 1; i < 8192; i++) a->third[i] = (float)(i * cube_root(i));
  static const double quarter[4] = { 1, 1.18920711500272106672, 1.41421356237309504880, 1.68179283050742908606 };
  for (int i = 0; i < 512; i++) {
    double v = quarter[i & 3];
    int e = (i >> 2) - 64;
    for (; e > 0; e--) v *= 2;
    for (; e < 0; e++) v /= 2;
    a->step[i] = (float)v;
  }
  for (int i = 0; i < LONG; i++) a->slope[0][i] = (float)sine(PI * (2 * i + 1) / (4 * LONG));
  for (int i = 0; i < SHORT; i++) a->slope_s[0][i] = (float)sine(PI * (2 * i + 1) / (4 * SHORT));
  kaiser(a->slope[1], LONG, 4); kaiser(a->slope_s[1], SHORT, 6);
  for (int i = 0; i < LONG / 2; i++) { double x = PI * (8 * i + 1) / (8 * LONG); a->turn[i][0] = (float)cosine(x); a->turn[i][1] = (float)-sine(x); }
  for (int i = 0; i < SHORT / 2; i++) { double x = PI * (8 * i + 1) / (8 * SHORT); a->turn_s[i][0] = (float)cosine(x); a->turn_s[i][1] = (float)-sine(x); }
  for (int i = 0; i < LONG / 4; i++) { double x = 2 * PI * i / (LONG / 2); a->root[i][0] = (float)cosine(x); a->root[i][1] = (float)-sine(x); }
  aac_reset(a);
}

/* ---- reading ---- */
static u32 peek(bits *b)                               /* the next 32 bits; past the end: zeros */
{
  u32 i = b->at >> 3, s = b->at & 7, n = b->end >> 3, v = 0;
  if (i + 5 <= n) { const u8 *p = b->p + i; v = (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; return s ? v << s | p[4] >> (8 - s) : v; }
  for (u32 k = 0; k < 4; k++) v = v << 8 | (i + k < n ? b->p[i + k] : 0);
  return s ? v << s | (i + 4 < n ? b->p[i + 4] : 0) >> (8 - s) : v;
}
static void skip(bits *b, u32 n) { b->at += n; if (b->at > b->end) { b->at = b->end; b->over = 1; } }
static int get(bits *b, int n) { u32 v = n ? peek(b) >> (32 - n) : 0; skip(b, (u32)n); return (int)v; }
static int symbol(bits *b, const book *k)              /* -1: there is no such code */
{
  u32 v = peek(b);
  int lo = k->fast[v >> (32 - FAST)], hi;
  if (k->len[lo] > FAST || (v ^ k->code[lo]) >> (32 - k->len[lo])) {      /* a long one: the last that is not greater */
    u32 next = v >> (32 - FAST);
    hi = next + 1 < 1u << FAST ? k->fast[next + 1] : k->n - 1;
    while (lo < hi) { int m = (lo + hi + 1) / 2; if (k->code[m] <= v) lo = m; else hi = m - 1; }
    if ((v ^ k->code[lo]) >> (32 - k->len[lo])) return -1;
  }
  skip(b, k->len[lo]);
  return k->what[lo];
}

#define WRONG(a, t) do { (a)->trouble = t; return 0; } while (0)
static const u16 *bands_of(aac *a, const layout *l, int *n)
{
  if (l->kind == EIGHT_SHORT) { *n = a->short_n; return a->short_bands; }
  *n = a->long_n; return a->long_bands;
}
static void set_rate(aac *a, int freq)
{
  static const u32 hz[13] = { 96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350 };
  a->hz = freq >= 0 && freq < 13 ? hz[freq] : 48000;
  a->long_bands = long_bands; a->long_n = (int)(sizeof long_bands / 2) - 1;
  a->short_bands = short_bands; a->short_n = (int)(sizeof short_bands / 2) - 1;
  if (freq == 0 || freq == 1) {
    a->long_bands = long_bands_96; a->long_n = (int)(sizeof long_bands_96 / 2) - 1;
    a->short_bands = short_bands_96; a->short_n = (int)(sizeof short_bands_96 / 2) - 1;
  } else if (freq == 2) { a->long_bands = long_bands_64; a->long_n = (int)(sizeof long_bands_64 / 2) - 1; a->short_bands = short_bands_96; a->short_n = (int)(sizeof short_bands_96 / 2) - 1; }
  else if (freq == 5) { a->long_bands = long_bands_32; a->long_n = (int)(sizeof long_bands_32 / 2) - 1; }
  else if (freq == 6 || freq == 7) {
    a->long_bands = long_bands_24; a->long_n = (int)(sizeof long_bands_24 / 2) - 1;
    a->short_bands = short_bands_24; a->short_n = (int)(sizeof short_bands_24 / 2) - 1;
  } else if (freq >= 8 && freq <= 10) {
    a->long_bands = long_bands_16; a->long_n = (int)(sizeof long_bands_16 / 2) - 1;
    a->short_bands = short_bands_16; a->short_n = (int)(sizeof short_bands_16 / 2) - 1;
  }
}

static int read_layout(aac *a, bits *b, layout *l)
{
  int n;
  get(b, 1);
  l->kind = get(b, 2); l->shape = get(b, 1);
  l->groups = 1; l->group[0] = 1;
  if (l->kind == EIGHT_SHORT) {
    l->most = get(b, 4);
    for (int i = 0, g = get(b, 7); i < 7; i++) if (g >> (6 - i) & 1) l->group[l->groups - 1]++; else l->group[l->groups++] = 1;
  } else {
    l->most = get(b, 6);
    if (get(b, 1)) WRONG(a, "prediction, which this profile has not");
  }
  bands_of(a, l, &n);
  if (l->most > n) WRONG(a, "more bands than there are");
  return 1;
}

static int read_channel(aac *a, bits *b, chan *c, int shared)
{
  int volume = get(b, 8), n, pulses = 0, pulse_band = 0, pulse_at[4], pulse_by[4];
  if (!shared && !read_layout(a, b, &c->l)) return 0;
  const layout *l = &c->l;
  int is_short = l->kind == EIGHT_SHORT, all = l->groups * l->most, count = is_short ? 8 : 1;
  const u16 *band = bands_of(a, l, &n);
  /* which book each band has */
  for (int g = 0; g < l->groups; g++) for (int k = 0; k < l->most; ) {
    int cb = get(b, 4), run = 0, more, full = is_short ? 7 : 31;
    do run += more = get(b, is_short ? 3 : 5); while (more == full && !b->over);
    if (cb == 12) WRONG(a, "a book that does not exist");
    if (b->over || !run || k + run > l->most) WRONG(a, "the sections do not add up");
    while (run--) c->cb[g * l->most + k++] = (u8)cb;
  }
  /* the scales */
  int noise = volume - 90, side = 0, first = 1;
  for (int i = 0; i < all; i++) {
    int cb = c->cb[i], d = 0;
    c->scale[i] = 0;
    if (!cb) continue;
    if (cb == NOISE && first) { first = 0; noise += get(b, 9) - 256; }
    else { if ((d = symbol(b, &a->b[0])) < 0) WRONG(a, "a scale that does not exist"); d -= 60; if (cb == NOISE) noise += d; else if (cb >= SIDE_BACK) side += d; else volume += d; }
    if (cb < NOISE && (volume < 0 || volume > 255)) WRONG(a, "a scale out of range");
    int v = cb == NOISE ? noise : cb >= SIDE_BACK ? -side : volume - 100;
    c->scale[i] = (short)(v < -255 ? -255 : v > 255 ? 255 : v);
  }
  if (get(b, 1)) {
    if (is_short) WRONG(a, "pulses among short windows");
    pulses = get(b, 2) + 1; pulse_band = get(b, 6);
    if (pulse_band > n) WRONG(a, "a pulse out of range");
    for (int i = 0; i < pulses; i++) { pulse_at[i] = get(b, 5); pulse_by[i] = get(b, 4); }
  }
  /* the filter over the spectrum */
  if ((c->has_tns = get(b, 1)) != 0) for (int w = 0; w < count; w++) {
    int res = 0, f = c->tns[w].filters = get(b, is_short ? 1 : 2);
    if (f) res = get(b, 1) + 3;
    for (int i = 0; i < f; i++) {
      int length = get(b, is_short ? 4 : 6), order = get(b, is_short ? 3 : 5);
      c->tns[w].f[i].length = length; c->tns[w].f[i].order = order; c->tns[w].f[i].down = 0;
      if (order > (is_short ? 7 : 12)) WRONG(a, "a filter that is too long");
      if (!order) continue;
      c->tns[w].f[i].down = get(b, 1);
      int size = res - get(b, 1);
      float *k = c->tns[w].f[i].k;
      for (int m = 1; m <= order; m++) {
        int v = get(b, size);
        if (v >> (size - 1)) v -= 1 << size;
        float r = (float)sine(v * (PI / 2) / ((1 << (res - 1)) + (v < 0 ? 0.5 : -0.5))), t[13];
        for (int j = 1; j < m; j++) t[j] = k[j] + r * k[m - j];
        for (int j = 1; j < m; j++) k[j] = t[j];
        k[m] = r;
      }
    }
  }
  if (get(b, 1)) WRONG(a, "gain control, which this profile has not");
  /* the spectrum */
  memset(c->q, 0, sizeof c->q);
  for (int g = 0, w = 0, i = 0; g < l->groups; w += l->group[g++]) for (int k = 0; k < l->most; k++, i++) {
    int cb = c->cb[i];
    if (!cb || cb >= NOISE) continue;
    const book *o = &a->b[cb];
    for (int v = w; v < w + l->group[g]; v++) {
      int *q = c->q + v * SHORT, *end = q + band[k + 1];
      for (q += band[k]; q < end; ) {
        int s = symbol(b, o);
        if (s < 0) WRONG(a, "a value that does not exist");
        if (cb <= 4) {
          q[0] = s / 27; q[1] = s / 9 % 3; q[2] = s / 3 % 3; q[3] = s % 3;
          for (int j = 0; j < 4; j++) if (cb <= 2) q[j]--; else if (q[j] && get(b, 1)) q[j] = -q[j];
          q += 4;
        } else if (cb <= 6) { q[0] = s / 9 - 4; q[1] = s % 9 - 4; q += 2; }
        else {
          int by = cb <= 8 ? 8 : cb <= 10 ? 13 : 17, back[2];
          q[0] = s / by; q[1] = s % by;
          for (int j = 0; j < 2; j++) back[j] = q[j] && get(b, 1);
          for (int j = 0; j < 2; j++) {
            if (q[j] == 16) {                          /* larger ones are written out */
              int m = 4;
              while (get(b, 1)) if (++m > 12) WRONG(a, "a value that is too large");
              q[j] = (1 << m) + get(b, m);
            }
            if (back[j]) q[j] = -q[j];
          }
          q += 2;
        }
      }
      if (b->over) WRONG(a, "the frame is too short");
    }
  }
  for (int i = 0, k = pulses ? band[pulse_band] : 0; i < pulses; i++) {
    k += pulse_at[i];
    if (k >= LONG) WRONG(a, "a pulse out of range");
    c->q[k] += c->q[k] > 0 ? pulse_by[i] : -pulse_by[i];
  }
  return !b->over ? 1 : (a->trouble = "the frame is too short", 0);
}

/* ---- the values ---- */
#define EACH_BAND(l) for (int g = 0, w = 0, i = 0; g < (l)->groups; w += (l)->group[g++]) for (int k = 0; k < (l)->most; k++, i++) for (int v = w; v < w + (l)->group[g]; v++)

static void values(aac *a, chan *c, const u8 *twin)    /* twin: the bands whose noise is that of the other channel */
{
  int n, again = 0;
  u32 seed = 0;
  const u16 *band = bands_of(a, &c->l, &n);
  memset(c->x, 0, sizeof c->x);
  EACH_BAND(&c->l) {
    int cb = c->cb[i], from = v * SHORT + band[k], to = v * SHORT + band[k + 1];
    float by = a->step[c->scale[i] + 256];
    if (cb == NOISE) {
      if (v == w) { again = twin && twin[i]; seed = a->seeds[i]; if (!again) seed = a->seeds[i] = a->seed; }
      float sum = 0;
      for (int j = from; j < to; j++) { seed = seed * 1664525 + 1013904223; c->x[j] = (float)((int)seed >> 16); sum += c->x[j] * c->x[j]; }
      if (!again) a->seed = seed;
      by = sum > 0 ? by / (float)root_of(sum) : 0;
      for (int j = from; j < to; j++) c->x[j] *= by;
    } else if (cb && cb < NOISE) for (int j = from; j < to; j++) {
      int q = c->q[j], m = q < 0 ? -q : q;
      float r = a->third[m < 8192 ? m : 8191] * by;
      c->x[j] = q < 0 ? -r : r;
    }
  }
}

static void apart(aac *a, chan *l, chan *r, int mode)  /* of M/S: 0 none, 1 in the bands of `same`, 2 in all */
{
  int n;
  const u16 *band = bands_of(a, &r->l, &n);
  EACH_BAND(&r->l) {
    int cb = r->cb[i], from = v * SHORT + band[k], to = v * SHORT + band[k + 1], on = mode && a->same[i];
    if (cb >= SIDE_BACK) {
      float by = a->step[r->scale[i] + 256];
      if ((cb == SIDE_BACK) != (on && mode == 1)) by = -by;
      for (int j = from; j < to; j++) r->x[j] = l->x[j] * by;
    } else if (on && cb < NOISE && l->cb[i] < NOISE) for (int j = from; j < to; j++) { float m = l->x[j], s = r->x[j]; l->x[j] = m + s; r->x[j] = m - s; }
  }
}

static void tns(aac *a, chan *c)
{
  int n, is_short = c->l.kind == EIGHT_SHORT;
  const u16 *band = bands_of(a, &c->l, &n);
  int most = n;
  if (most > c->l.most) most = c->l.most;
  for (int w = 0; w < (is_short ? 8 : 1); w++) for (int i = 0, top = n, low; i < c->tns[w].filters; i++, top = low) {
    int order = c->tns[w].f[i].order, down = c->tns[w].f[i].down;
    low = top - c->tns[w].f[i].length;
    if (low < 0) low = 0;
    int from = band[low < most ? low : most], to = band[top < most ? top : most], step = down ? -1 : 1;
    const float *k = c->tns[w].f[i].k;
    if (from >= to || !order) continue;
    float *x = c->x + w * SHORT + (down ? to - 1 : from);
    for (int j = 0; j < to - from; j++, x += step) {
      float s = *x;
      for (int m = 1; m <= order && m <= j; m++) s -= k[m] * x[-m * step];
      *x = s;
    }
  }
}

/* ---- back into samples ---- */
/* the DCT-IV of n values, times 1/n, by a complex Fourier transform of half as many */
static void transform(aac *a, const float *x, int n)
{
  float (*w)[2] = a->work, (*t)[2] = n == LONG ? a->turn : a->turn_s;
  int h = n / 2, jump = LONG / 2 / h;
  float by = 1.0f / (float)n;
  for (int i = 0, r = 0; i < h; i++) {                 /* r: i with its bits the other way round */
    float re = x[2 * i] * by, im = x[n - 1 - 2 * i] * by;
    w[r][0] = re * t[i][0] - im * t[i][1]; w[r][1] = re * t[i][1] + im * t[i][0];
    int bit = h >> 1;
    for (; r & bit; bit >>= 1) r ^= bit;
    r |= bit;
  }
  for (int half = 1; half < h; half *= 2) for (int k = 0, by_root = h / (2 * half) * jump; k < half; k++) {
    float c = a->root[k * by_root][0], s = a->root[k * by_root][1];
    for (int i = k; i < h; i += 2 * half) {
      float *p = w[i], *q = w[i + half], re = q[0] * c - q[1] * s, im = q[0] * s + q[1] * c;
      q[0] = p[0] - re; q[1] = p[1] - im; p[0] += re; p[1] += im;
    }
  }
  for (int i = 0; i < h; i++) {
    a->d[2 * i] = w[i][0] * t[i][0] - w[i][1] * t[i][1];
    a->d[n - 1 - 2 * i] = -(w[i][0] * t[i][1] + w[i][1] * t[i][0]);
  }
}
static float unfolded(const float *d, int n, int i)    /* the sample i of 2n that belong to them */
{
  int h = n / 2;
  return i < h ? d[i + h] : i < 3 * h ? -d[3 * h - 1 - i] : -d[i - 3 * h];
}

static void samples(aac *a, chan *c, short *to)        /* every second of `to` */
{
  float *z = a->z;
  const float *up = a->slope[c->shape_before], *down = a->slope[c->l.shape], *up_s = a->slope_s[c->shape_before], *down_s = a->slope_s[c->l.shape];
  enum { FLAT = (LONG - SHORT) / 2 };
  if (c->l.kind == EIGHT_SHORT) {
    memset(z, 0, sizeof a->z);
    for (int w = 0; w < 8; w++) {
      transform(a, c->x + w * SHORT, SHORT);
      float *o = z + FLAT + w * SHORT;
      for (int i = 0; i < SHORT; i++) { o[i] += unfolded(a->d, SHORT, i) * (w ? down_s : up_s)[i]; o[SHORT + i] += unfolded(a->d, SHORT, SHORT + i) * down_s[SHORT - 1 - i]; }
    }
  } else {
    transform(a, c->x, LONG);
    for (int i = 0; i < LONG; i++) {
      float u = c->l.kind != LONG_STOP ? up[i] : i < FLAT ? 0 : i < FLAT + SHORT ? up_s[i - FLAT] : 1;
      float v = c->l.kind != LONG_START ? down[LONG - 1 - i] : i < FLAT ? 1 : i < FLAT + SHORT ? down_s[SHORT - 1 - (i - FLAT)] : 0;
      z[i] = unfolded(a->d, LONG, i) * u;
      z[LONG + i] = unfolded(a->d, LONG, LONG + i) * v;
    }
  }
  for (int i = 0; i < LONG; i++) {
    float s = z[i] + c->late[i];
    to[2 * i] = (short)(s >= 32767 ? 32767 : s <= -32768 ? -32768 : (int)(s < 0 ? s - 0.5f : s + 0.5f));
  }
  memcpy(c->late, z + LONG, sizeof c->late);
  c->shape_before = c->l.shape;
}

/* ---- a frame ---- */
static int block(aac *a, bits *b)                      /* gives the channels in it, 0: broken */
{
  int found = 0;
  for (;;) {
    int what = get(b, 3);
    if (b->over) WRONG(a, "the frame has no end");
    if (what == 7) { skip(b, (8 - (b->at & 7)) & 7); return found ? found : (a->trouble = "a frame without sound", 0); }
    if (what == 6) { int n = get(b, 4); if (n == 15) n += get(b, 8) - 1; skip(b, (u32)n * 8); continue; }      /* padding, and what other profiles add */
    if (what == 4) { get(b, 4); int align = get(b, 1), n = get(b, 8); if (n == 255) n += get(b, 8); if (align) skip(b, (8 - (b->at & 7)) & 7); skip(b, (u32)n * 8); continue; }
    if ((what != 0 && what != 1) || found) WRONG(a, "more than two channels, or a part that is not known");
    get(b, 4);
    chan *l = &a->c[0], *r = &a->c[1];
    if (!what) {
      if (!read_channel(a, b, l, 0)) return 0;
      values(a, l, 0);
      if (l->has_tns) tns(a, l);
      found = 1;
      continue;
    }
    int shared = get(b, 1), mode = 0;
    if (shared) {
      if (!read_layout(a, b, &l->l)) return 0;
      r->l = l->l;
      mode = get(b, 2);
      if (mode == 3) WRONG(a, "a way of M/S that does not exist");
      for (int i = 0; i < l->l.groups * l->l.most; i++) a->same[i] = (u8)(mode == 2 || (mode == 1 && get(b, 1)));
    }
    if (!read_channel(a, b, l, shared) || !read_channel(a, b, r, shared)) return 0;
    if (!shared) for (int i = 0; i < BANDS; i++) if (r->cb[i] >= SIDE_BACK && i < r->l.groups * r->l.most && (l->l.kind == EIGHT_SHORT) != (r->l.kind == EIGHT_SHORT)) WRONG(a, "intensity between unlike channels");
    values(a, l, 0); values(a, r, mode ? a->same : 0);
    apart(a, l, r, mode);
    if (l->has_tns) tns(a, l);
    if (r->has_tns) tns(a, r);
    found = 2;
  }
}

static int frame(aac *a, const u8 *p, u32 n, void (*out)(void *, const short *, int), void *ctx)
{
  int bare = p[1] & 1, blocks = (p[6] & 3) + 1, bad = 0;
  bits b = { p, 0, n * 8, 0 };
  skip(&b, bare ? 56 : 72);
  if (!bare && blocks > 1) { a->trouble = "several blocks with check sums"; bad = 1; }
  for (int i = 0; i < blocks; i++) {
    int k = bad ? 0 : block(a, &b);
    if (k) for (int c = 0; c < k; c++) samples(a, &a->c[c], a->pairs + c);
    else {                                             /* what the last frame left, and silence from there */
      bad = 1; k = 2;
      for (int c = 0; c < 2; c++) for (int j = 0; j < LONG; j++) {
        float s = a->c[c].late[j];
        a->pairs[2 * j + c] = (short)(s >= 32767 ? 32767 : s <= -32768 ? -32768 : (int)s);
        a->c[c].late[j] = 0;
      }
    }
    if (k == 1) for (int j = 0; j < LONG; j++) a->pairs[2 * j + 1] = a->pairs[2 * j];
    out(ctx, a->pairs, LONG);
  }
  return bad;
}

int aac_push(aac *a, const u8 *p, u32 n, void (*out)(void *, const short *, int), void *ctx)
{
  int bad = 0;
  while (n || a->have >= 7) {
    u32 need = 7;
    if (a->have >= 7) {
      const u8 *h = a->in;
      need = (h[3] & 3u) << 11 | h[4] << 3 | h[5] >> 5;
      /* ADTS, the low-complexity profile, 48 kHz */
      int freq = h[2] >> 2 & 15;
      const char *no = h[0] != 0xFF || (h[1] & 0xF6) != 0xF0 ? "no frame begins where one should" : h[2] >> 6 != 1 ? "another profile" : freq > 10 ? "a sample rate that is not known" : need < 9 ? "a frame without content" : 0;
      if (!no) set_rate(a, freq);
      if (no) {                                        /* on to where one may begin; counted once for all that is passed over */
        u32 k = 1;
        while (k < a->have && h[k] != 0xFF) k++;
        if (a->trouble != no) bad++;
        a->trouble = no;
        memmove(a->in, a->in + k, a->have - k); a->have -= k;
        if (!n && a->have < 7) break;
        continue;
      }
      if (a->have >= need) {
        a->trouble = "";
        bad += frame(a, a->in, need, out, ctx);
        memmove(a->in, a->in + need, a->have - need); a->have -= need;
        continue;
      }
    }
    if (!n) break;
    u32 k = need - a->have < n ? need - a->have : n;
    memcpy(a->in + a->have, p, k);
    a->have += k; p += k; n -= k;
  }
  return bad;
}
const char *aac_trouble(const aac *a) { return a->trouble; }
u32 aac_hz(const aac *a) { return a->hz ? a->hz : 48000; }
