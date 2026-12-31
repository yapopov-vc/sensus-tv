/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), src/sound.c, from Android Auto+ (aaayd); GPL-3.0. Changed: the mute call is used when the unit has it,
 * not required. */
/* sound.c - plays the film's sound, and is the clock that the pictures follow.
 * The dealings with the car and with waveOut are from Android Auto+ (aaayd), where they run in cars.
 *
 * The car gives its sound to one app at a time. We ask for it when the user presses play, and stop at once when the car takes it back. */
#include "unit.h"

typedef struct { WORD tag, channels; DWORD rate, bytes_per_second; WORD block, bits, extra; } wave_format;
typedef struct wave_header { char *data; DWORD length, recorded, user, flags, loops; struct wave_header *next; DWORD reserved; } wave_header;
#define DONE 1
#define FRAMES 480
#define BUFFERS 6                                      /* 60 ms in all */
static short samples[BUFFERS][FRAMES * 2];
static wave_header header[BUFFERS];
volatile int sound_state;

/* ---- what is to be played: pairs of samples, and at which of them which time begins ---- */
#define RING 131072u                                   /* 2.7 s; a power of two */
#define MARKS 16
static short ring[RING][2];
static u32 in, out, rate = 48000;                      /* counted in pairs, and never set back within a stream */
static struct { u32 at, ms; } mark[MARKS];
static u32 marks;
static lock lk;
static HANDLE wake;
static volatile int wanted, ours;

static u32 span(u32 pairs) { return pairs / rate * 1000 + pairs % rate * 1000 / rate; }
static u32 time_of(u32 at)                             /* with the lock */
{
  if (!marks) return 0;
  for (u32 i = marks; i > 0 && i + MARKS > marks; i--) if ((int)(at - mark[(i - 1) % MARKS].at) >= 0) return mark[(i - 1) % MARKS].ms + span(at - mark[(i - 1) % MARKS].at);
  return mark[marks > MARKS ? marks % MARKS : 0].ms;
}

/* ---- the clock: the time that began to be heard at a certain tick, moved on by the ticks since, but not past what was handed over ---- */
static volatile u32 clock_ms, clock_tick, clock_most;
u32 sound_ms(void)
{
  lock_in(&lk);
  u32 gone = clock_most ? GetTickCount() - clock_tick : 0, r = clock_ms + (gone < clock_most ? gone : clock_most);
  lock_out(&lk);
  return r;
}
static void set_clock(u32 ms, u32 most) { lock_in(&lk); clock_ms = ms; clock_tick = GetTickCount(); clock_most = most; lock_out(&lk); }

void sound_flush(void) { lock_in(&lk); in = out = marks = 0; clock_ms = clock_most = 0; lock_out(&lk); }
void sound_seek(u32 ms)
{
  lock_in(&lk);
  in = out = marks = 0;
  clock_ms = ms;
  clock_tick = GetTickCount();
  clock_most = 0;
  lock_out(&lk);
}

int sound_put(const short *s, int frames, int channels, int hz, u32 ms)
{
  int fits;
  lock_in(&lk);
  fits = in - out + (u32)frames <= RING - 2 * BUFFERS * FRAMES;      /* what was handed over last stays, see play */
  if (fits) {
    if (!marks) { rate = (u32)hz; clock_ms = ms; }
    int off = marks ? (int)(ms - time_of(in)) : 0;
    if (!marks || off > 20 || off < -20) { mark[marks % MARKS].at = in; mark[marks % MARKS].ms = ms; marks++; }
    for (int i = 0; i < frames; i++, in++) { ring[in % RING][0] = s[i * channels]; ring[in % RING][1] = s[i * channels + channels - 1]; }
  }
  lock_out(&lk);
  return fits;
}
u32 sound_waiting(void) { lock_in(&lk); u32 r = span(in - out); lock_out(&lk); return r; }

/* fills one buffer; gives the time at its first sample, and in *real how much of it is not silence, in ms */
static u32 fill(short *to, u32 hz, u32 *real, u32 *from)
{
  static u32 part;                                     /* of a sample, in 1/65536 */
  u32 step = (rate << 16) / hz, ms;
  int i = 0;
  lock_in(&lk);
  ms = time_of(out);
  *from = out;
  for (; i < FRAMES && in - out > 1; i++) {
    const short *a = ring[out % RING], *b = ring[(out + 1) % RING];
    int f = (int)(part >> 8);
    to[2 * i] = (short)(a[0] + ((b[0] - a[0]) * f >> 8));
    to[2 * i + 1] = (short)(a[1] + ((b[1] - a[1]) * f >> 8));
    part += step;
    u32 whole = part >> 16;
    part &= 0xFFFF;
    out += whole < in - out ? whole : in - out;
  }
  if (in - out == 1) out = in;                         /* the very last one */
  lock_out(&lk);
  *real = (u32)i * 1000u / hz;
  for (; i < FRAMES; i++) to[2 * i] = to[2 * i + 1] = 0;
  return ms;
}

/* ---- whose the sound is ---- */
typedef unsigned char (*member)(void *);               /* a bool member function: only the low byte counts */
static void *resources, *media;
static member ask, stopped;
static unsigned char (*device_id)(void *, int, DWORD *), (*mute)(void *, int);

/* AbstractQVICIFResourceStatCallBack: a destructor and 13 calls, each with one answer. They may come on any thread; the answer
 * to a question comes on ours, before the question returns. */
static void call_other(void *self, int a) { (void)self; (void)a; }
static void call_answer(void *self, int a) { (void)self; ours = a & 0xFF; }
static void call_back(void *self, int a) { (void)self; (void)a; ours = 0; }
static void call_changed(void *self, int a) { (void)self; ours = a & 0xFF; LOG("[sound] the car: its sound is %s", ours ? "ours" : "another's"); SetEvent(wake); }
static void *const calls[14] = { (void *)call_other, (void *)call_other, (void *)call_other, (void *)call_other, (void *)call_answer, (void *)call_back, (void *)call_changed,
                                 (void *)call_other, (void *)call_other, (void *)call_other, (void *)call_other, (void *)call_other, (void *)call_other, (void *)call_other };
static const void *const listener[1] = { calls };

static int find_owner(void)
{
  void *(*stat)(void) = qvi("?GetInstance@QVICIFResourceStat@@SAPAV1@XZ");
  void *(*med)(void) = qvi("?GetInstance@QVICIFMedia@@SAPAV1@XZ");
  unsigned char (*listen)(void *, const void *) = qvi("?SetOnEventCallback@QVICIFResourceStat@@QAA_NPAVAbstractQVICIFResourceStatCallBack@@@Z");
  int (*priority)(void *) = qvi("?GetAudioPriority@QVICIFResourceStat@@QBA?AW4QVICIF_AUDIO_PRIORITY@QtVictoriaIF_Common@@XZ");
  ask = qvi("?RequestAudioOutputEntertainment@QVICIFResourceStat@@QBA_NXZ");
  stopped = qvi("?ReportStoppedOutEntertainment@QVICIFResourceStat@@QBA_NXZ");
  device_id = qvi("?GetWaveDeviceId@QVICIFMedia@@QBA_NW4QVICIF_SOUND_WAVE_DEVICE_TYPE@1@PAK@Z");
  mute = qvi("?RequestSetMuteStatus@QVICIFMedia@@QAA_N_N@Z");
  if (!stat || !med || !listen || !ask || !stopped || !device_id) return 0;
  if (!(resources = stat()) || !(media = med())) return 0;
  int heard = listen(resources, listener) & 0xFF;
  LOG("[sound] audio priority %d (0 is media), the car's answers are heard: %d", priority ? priority(resources) : -1, heard);
  return heard;
}

/* ---- playing ---- */
static int (*w_open)(HANDLE *, UINT, const wave_format *, DWORD, DWORD, DWORD);
static int (*w_prepare)(HANDLE, wave_header *, UINT), (*w_unprepare)(HANDLE, wave_header *, UINT), (*w_write)(HANDLE, wave_header *, UINT);
static int (*w_reset)(HANDLE), (*w_close)(HANDLE);

/* until nobody wants it any more or the output is not ours; 0: it does not work */
static int play(void)
{
  const DWORD tries[3] = { rate, 48000, 44100 };
  static u32 starts[BUFFERS], real[BUFFERS], from[BUFFERS];      /* the time at the start of each buffer, how many ms of it are sound, and its place in the ring */
  HANDLE to = 0;
  DWORD device = 0xFFFFFFFFu;
  int e = 0, result = 1, k, heard = 0;
  u32 written = 0, dry = 0, asked = GetTickCount();
  if (!(device_id(media, 4, &device) & 0xFF)) device = 0xFFFFFFFFu;
  for (k = 0; k < 3; k++) {
    wave_format f = { 1, 2, tries[k], tries[k] * 4, 4, 16, 0 };
    e = w_open(&to, device, &f, 0, 0, 0);
    LOG("[sound] waveOutOpen, device %d, %u Hz: %d (0 is good)", (int)device, tries[k], e);
    if (!e) break;
  }
  if (e) return 0;
  for (int i = 0; i < BUFFERS; i++) {
    memset(&header[i], 0, sizeof header[i]);
    header[i].data = (char *)samples[i];
    header[i].length = FRAMES * 4;
    if ((e = w_prepare(to, &header[i], sizeof header[i]))) { LOGE("[sound] waveOutPrepareHeader: %d", e); w_close(to); return 0; }
    header[i].flags |= DONE;
  }
  if (mute) LOG("[sound] mute off: %d", mute(media, 0) & 0xFF);
  for (int i = 0; ; i = (i + 1) % BUFFERS) {
    volatile DWORD *flags = &header[i].flags;
    for (u32 t = GetTickCount(); !(*flags & DONE) && wanted && ours; Sleep(3))
      if (GetTickCount() - t > 3000) { LOGE("[sound] the output has stopped taking anything"); result = 0; goto done; }
    if (!wanted || !ours) break;
    sound_state = SOUND_ON;                            /* again: pause and play may have followed too quickly to be seen here */
    if (GetTickCount() - asked > 1000) { ask(resources); asked = GetTickCount(); if (!ours) break; }
    /* this buffer has just been played to its end, so the next one begins to be heard now */
    if (written >= BUFFERS) {
      int next = (i + 1) % BUFFERS;
      if (header[next].flags & DONE) dry++;
      set_clock(starts[next], real[next]);
      heard = next;
    }
    starts[i] = fill(samples[i], tries[k], &real[i], &from[i]);
    if (!written) set_clock(starts[i], real[i]);
    header[i].flags &= ~(DWORD)DONE;
    if ((e = w_write(to, &header[i], sizeof header[i]))) { LOGE("[sound] waveOutWrite: %d", e); result = 0; break; }
    if (++written % 3000 == 0) LOGD("[sound] 30 s played; the output ran dry %u times; %u ms waiting", dry, sound_waiting());
  }
done:
  set_clock(sound_ms(), 0);                            /* it stands */
  if (written) { lock_in(&lk); out = from[heard]; lock_out(&lk); }      /* what was handed over and not heard comes again after a pause */
  if (w_reset) w_reset(to);
  if (w_unprepare) for (int i = 0; i < BUFFERS; i++) w_unprepare(to, &header[i], sizeof header[i]);
  LOG("[sound] waveOutClose: %d, %u ms were played, the output ran dry %u times", w_close(to), written * 10, dry);
  return result;
}

static DWORD sound_thread(void *unused)
{
  (void)unused;
  Sleep(1200);
  HANDLE dll = dll_load("coredll.dll");
  w_open = dll_function(dll, "waveOutOpen"); w_close = dll_function(dll, "waveOutClose");
  w_prepare = dll_function(dll, "waveOutPrepareHeader"); w_unprepare = dll_function(dll, "waveOutUnprepareHeader");
  w_write = dll_function(dll, "waveOutWrite"); w_reset = dll_function(dll, "waveOutReset");
  int ready = find_owner() && w_open && w_close && w_prepare && w_write;
  if (!ready) LOGE("[sound] the car's sound cannot be used: there will be none");
  for (;;) {
    WaitForSingleObject(wake, 100);
    if (!wanted) { sound_state = SOUND_IDLE; continue; }
    if (sound_state == SOUND_REFUSED || sound_state == SOUND_TAKEN) continue;       /* until the player has noticed */
    if (ready && !ours) {
      int r = ask(resources) & 0xFF;
      for (int i = 0; i < 20 && !ours; i++) Sleep(25);
      LOG("[sound] asked the car for its sound: %d, it is %s", r, ours ? "ours" : "another's");
    }
    if (!ready || !ours) { sound_state = SOUND_REFUSED; continue; }
    int fine = play();
    if (!ours) { LOG("[sound] stopped, the car is told: %d", stopped(resources) & 0xFF); sound_state = SOUND_TAKEN; }
    else if (!fine) sound_state = SOUND_REFUSED;
  }
  return 0;
}

void sound_play(int on) { if (on) sound_state = SOUND_ASKING; wanted = on; SetEvent(wake); }
void sound_start(void)
{
  lock_init(&lk);
  wake = CreateEventW(0, 0, 0, 0);
  thread_start("sound", sound_thread, 0, 0, 235);
}
