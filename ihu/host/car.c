/* SPDX-License-Identifier: GPL-3.0-or-later
 * car.c - whether the car lets the driver use the screen. After src/car.c of Senstream (mackattack3k), which has it from
 * Android Auto+ (aaayd), both GPL-3.0; changed for the sensus-kit host.
 *
 * QVICIFHUInfo in QtVictoriaIF.dll calls the third entry of a listener with the speed level and the "driver restricted" flag.
 * Nothing gives the present value, and the car speaks only when it changes: started in a car that stands, an app may hear
 * nothing until the car has moved. Other HUInfo messages are counted too, so a later test can tell silence from a missed callback. */
#include "tile.h"
#include "log.h"
#include "tv.h"

volatile int car_level = -1, car_restricted = -1, car_reports, car_heard;
volatile int car_state = CAR_NOT_ASKED;

static void heard(void) { car_heard = car_heard + 1; }
static void hu_other(void *self, int a, int b)
{
  (void)self;
  heard();
  ihu_log(L"[car] another HUInfo message: %d %d", a, b);
}
static void hu_gone(void *self) { (void)self; heard(); ihu_log(L"[car] HUInfo listener gone"); }
static void hu_speed(void *self, int level, int r)
{
  (void)self;
  r = (r & 0xFF) != 0;
  heard();
  ihu_log(L"[car] speed level %d, restricted %d", level, r);
  car_level = level;
  car_restricted = r;
  car_reports = car_reports + 1;
}
static void *const hu_calls[20] = { (void *)hu_gone, (void *)hu_other, (void *)hu_speed, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other,
                                    (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other, (void *)hu_other };
static const void *const hu_listener[1] = { hu_calls };

static DWORD car_thread(void *unused)
{
  (void)unused;
  Sleep(1000);
  HANDLE dll = LoadLibraryW(L"QtVictoriaIF.dll");
  void *(*info)(void) = dll ? (void *(*)(void))GetProcAddressW(dll, L"?GetInstance@QVICIFHUInfo@@SAPAV1@XZ") : 0;
  unsigned char (*listen)(void *, const void *) =
    dll ? (unsigned char (*)(void *, const void *))GetProcAddressW(dll, L"?AddEventCallback@QVICIFHUInfo@@QAA_NPBVAbstractQVICIFHUInfoCallBack@@@Z") : 0;
  void *hu = info ? info() : 0;
  int ok = hu && listen ? listen(hu, hu_listener) & 0xFF : 0;
  ihu_log(L"[car] QVICIFHUInfo: dll %d, instance %d, listening %d", dll != 0, hu != 0, ok);
  car_state = ok ? CAR_LISTENING : CAR_REFUSED;
  return 0;
}

void car_start(void)
{
  if (!unit_car_calls()) {
    car_state = CAR_NOT_32;
    ihu_log(L"[car] not an IHU 3.2: the car's signal is not asked for");
    return;
  }
  car_state = CAR_ASKING;
  if (!host_thread(car_thread, 0)) car_state = CAR_REFUSED;
}
