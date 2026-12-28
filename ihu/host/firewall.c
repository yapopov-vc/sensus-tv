/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), src/firewall.c, which has it from Homebrew/Android Auto+ (aaayd); GPL-3.0. Changed: the rule's name, a
 * sublayer of our own (its last byte is our PackageID, as the kit and SPAppstore-Repo want it unique), and the rule is for this
 * program only where the unit takes that, as the kit's apps do; else for all programs, as Senstream has it. */
/* firewall.c - leave for our connections to the user's own server (Windows Filtering Platform of Windows CE 7).
 *
 * From Homebrew (SPAppstore), where it runs on a car. The rule is a *hard* permit (flag 8, FWPM_FILTER_FLAG_CLEAR_ACTION_RIGHT):
 * without that flag a block of the unit's own still wins and connect says 10013. The session is a dynamic one: the rule is there
 * as long as the program runs, and nothing of it stays behind. fwpuclnt.dll is a part of the system and looked up while running. */
#include "unit.h"

typedef struct { u32 a; u16 b, c; u8 d[8]; } fw_guid;
typedef struct { u32 type; union { u32 u; const void *p; } v; } fw_value;               /* 1 uint8, 2 uint16, 4 pointer to uint64 */
typedef struct { fw_guid field; u32 match; fw_value value; } fw_cond;                   /* match 0: equal */
typedef struct {
  fw_guid key; const wchar_t *name, *text; u32 flags; const void *provider; u32 blob[2];
  fw_guid layer, sublayer; fw_value weight; u32 nconds; fw_cond *conds; u32 action; fw_guid callout;
  u32 pad; u32 context[4]; void *reserved; u32 pad2; u32 id[2]; fw_value effective;
} fw_filter;
typedef struct { fw_guid key; const wchar_t *name, *text; u32 flags; const void *provider; u32 blob[2]; u16 weight, pad; } fw_sublayer;
typedef struct { fw_guid key; const wchar_t *name, *text; u32 flags, wait, pid; const void *sid; const wchar_t *user; BOOL kernel; } fw_session;
typedef char fw_check[sizeof(fw_cond) == 28 && sizeof(fw_filter) == 152 && sizeof(fw_sublayer) == 44 && sizeof(fw_session) == 48 &&
                      offsetof(fw_filter, weight) == 72 && offsetof(fw_filter, action) == 88 && offsetof(fw_filter, id) == 136 ? 1 : -1];

static const fw_guid LAYER_CONNECT_V4 = { 0xc38d57d1, 0x05a7, 0x4c33, { 0x90, 0x4f, 0x7f, 0xbc, 0xee, 0xe6, 0x0e, 0x82 } };
static const fw_guid COND_PROTOCOL = { 0x3971ef2b, 0x623e, 0x4f9a, { 0x8c, 0xb1, 0x6e, 0x79, 0xb8, 0x06, 0xb9, 0xa7 } };
static const fw_guid COND_REMOTE_PORT = { 0xc35a604d, 0xd22b, 0x4e1a, { 0x91, 0xb4, 0x68, 0xf6, 0x74, 0xee, 0x67, 0x4b } };
static const fw_guid OUR_SUBLAYER = { 0x5d0b7c46, 0x93e1, 0x4a58, { 0xb7, 0x21, 0x53, 0x54, 0x56, 0x54, 0x56, 0x9e } };
static const fw_guid COND_APP = { 0xd78e1e87, 0x8644, 0x4ea5, { 0x94, 0x37, 0xd8, 0x09, 0xec, 0xef, 0xc9, 0x71 } };

int firewall_permit(int protocol, int port)
{
  typedef DWORD (*open_fn)(const wchar_t *, u32, void *, const void *, HANDLE *);
  typedef DWORD (*close_fn)(HANDLE);
  typedef DWORD (*layer_fn)(HANDLE, const fw_sublayer *, void *);
  typedef DWORD (*filter_fn)(HANDLE, const fw_filter *, void *, void *);
  typedef DWORD (*app_fn)(const wchar_t *, void **);
  typedef void (*free_fn)(void **);
  static const u32 high[2] = { 0xffffffffu, 0xffffffffu };
  static const wchar_t name[] = L"SensusTV";
  static HANDLE engine;
  static int done[8], dones;
  for (int i = 0; i < dones; i++) if (done[i] == (protocol << 16 | port)) return 0;
  if (dones == 8) return -1;
  HANDLE d = dll_load("fwpuclnt.dll");
  open_fn open_it = dll_function(d, "FwpmEngineOpen0");
  close_fn close_it = dll_function(d, "FwpmEngineClose0");
  layer_fn add_layer = dll_function(d, "FwpmSubLayerAdd0");
  filter_fn add_rule = dll_function(d, "FwpmFilterAdd0");
  app_fn app_id = dll_function(d, "FwpmGetAppIdFromFileName0");
  free_fn free_it = dll_function(d, "FwpmFreeMemory0");
  if (!open_it || !close_it || !add_layer || !add_rule) return -1;
  static fw_session session;
  static fw_sublayer layer;
  static fw_filter rule;
  static fw_cond when[3];
  void *app = 0;
  u32 id[2] = { 0, 0 };
  memset(&session, 0, sizeof session); memset(&layer, 0, sizeof layer); memset(&rule, 0, sizeof rule); memset(when, 0, sizeof when);
  session.name = session.text = name; session.flags = 1;     /* dynamic */
  DWORD e = engine ? 0 : open_it(0, 10, 0, &session, &engine);
  if (e) { engine = 0; LOGE("[net] the firewall cannot be spoken to: %x", e); return (int)e; }
  layer.key = OUR_SUBLAYER; layer.name = layer.text = name; layer.weight = 0xffff;
  e = add_layer(engine, &layer, 0);
  if (e == 0x80320009u) e = 0;                         /* there already */
  if (!e) {
    when[0].field = COND_PROTOCOL; when[0].value.type = 1; when[0].value.v.u = (u32)protocol;
    when[1].field = COND_REMOTE_PORT; when[1].value.type = 2; when[1].value.v.u = (u32)port;
    rule.name = rule.text = name;
    rule.flags = 8;
    rule.layer = LAYER_CONNECT_V4; rule.sublayer = OUR_SUBLAYER;
    rule.weight.type = 4; rule.weight.v.p = high;
    rule.nconds = 2; rule.conds = when;
    rule.action = 0x1002;
    wchar_t me[260];
    if (app_id && GetModuleFileNameW(0, me, 260) && !app_id(me, &app) && app) {
      when[2].field = COND_APP; when[2].value.type = 12; when[2].value.v.p = app;      /* FWP_BYTE_BLOB_TYPE */
      rule.nconds = 3;
      e = add_rule(engine, &rule, 0, id);
      if (e) LOG("[net] a rule for this program only is refused: %x, one for all programs instead", e);
    } else e = 1;
    if (app && free_it) free_it(&app);
    if (e) { rule.nconds = 2; e = add_rule(engine, &rule, 0, id); }
  }
  LOG("[net] leave for %s to port %d: %x (0 is good), rule %u", protocol == 6 ? "TCP" : "UDP", port, e, id[0]);
  if (!e) done[dones++] = protocol << 16 | port;
  else if (!dones) { close_it(engine); engine = 0; }
  return (int)e;
}
