/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), src/permit.cpp, after Android Auto+ and RemoteLogger (aaayd); GPL-3.0. Only the includes are changed. */
/* permit.cpp - the other half of the leave to go online: the address is registered with the unit's network framework
 * (QVICIFStreamCore in QtVictoriaIF.dll), which knows an app by the run ID its view was started with. The calls have to come from
 * the thread of the window, so the threads that connect (os.c) ask here and permit_beat, called from the window's timer, answers.
 * From Android Auto+ and RemoteLogger (aaayd). */
#include "unit.h"
#include "permit_view.h"

static stream_calls calls;
static PermitView pump;
static permit_block block;
static volatile int ready;

static void told(const char *text, const char *, int value) { LOG("[net] %s: %d", text, value); }     /* without the address */

void permit_start()
{
  *(void **)&calls.instance = qvi("?GetInstance@QVICIFStreamCore@@SAPAV1@XZ");
  *(void **)&calls.set_on = qvi("?SetOnEventCallback@QVICIFStreamCore@@QAA_NPAVAbstractQVICIFStreamCoreCallback@@G@Z");
  *(void **)&calls.set_off = qvi("?SetOffEventCallback@QVICIFStreamCore@@QAA_NXZ");
  *(void **)&calls.connect = qvi("?RequestStreamConnection@QVICIFStreamCore@@QBA?AW4QVICIF_RES_TYPE@1@UQVICIF_Common_String@@GW4QVICIF_STREAM_TYPE@1@0@Z");
  *(void **)&calls.control = qvi("?RequestStreamControl@QVICIFStreamCore@@QBA?AW4QVICIF_RES_TYPE@1@W4QVICIF_CONTROL_TYPE@1@@Z");
  bool all = calls.instance && calls.set_on && calls.set_off && calls.connect && calls.control;
  pump.init(&block, all ? &calls : 0, "the unit has no StreamCore", told);
  __atomic_store_n(&ready, 1, __ATOMIC_RELEASE);
}

void permit_beat() { if (ready) pump.tick(GetTickCount()); }
void permit_stop() { if (ready) pump.close(); }

/* see unit.h */
extern "C" int permit_ask(const char *host)
{
  unsigned i = 0, seq = block.want + 1;
  if (!__atomic_load_n(&ready, __ATOMIC_ACQUIRE)) return 0;
  for (; host[i] && i < sizeof block.host - 1; i++) block.host[i] = host[i];
  block.host[i] = 0;
  PERMIT_STORE(block.want, seq);
  for (u32 t = GetTickCount(); PERMIT_LOAD(block.done) != seq; Sleep(20)) if (GetTickCount() - t > 4000) { LOGE("[net] no answer about the registration"); return 0; }
  if (host[0]) LOG("[net] registration: %s", block.text);
  return block.state == PERMIT_READY;
}
