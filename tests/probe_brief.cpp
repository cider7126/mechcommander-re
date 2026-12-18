// MC1-238's probe: the briefing screen's mech blocks and briefing boxes (logistics/logbri.cpp, mrblock.cpp).
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

#include "HonorB.h"
#include "Lib/Heap.h"
#include "Object/objtype.h"
#include "Object/cmponent.h"
#include "Vfx/vfx.h"
#include "gui/asystem.h"
#include "gui/atimer.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "Lib/Inifile.h"
#include "logistics/logistics.h"
#include "logistics/logpur.h"
#include "logistics/logrep.h"
#include "logistics/mrblock.h"
#include "logistics/ticker.h"
#include "mission/mission.h"
#include "Sound/soundsys.h"
#include <map>
#include <string>
#include "mission/scenario.h"
#include "netsession.h"
#include "network/multplyr.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<int32_t> bsLog;
BriefingScreen* bsScreen = nullptr;
ScrollPane* bsPane = nullptr;
std::vector<BriefingBox*> bsBoxes;

LogMech* mechAt(int32_t i) {
  LogMech* m = logFields.mechsB != nullptr ? logFields.mechsB->head : nullptr;
  for (; i > 0 && m != nullptr; --i) m = m->next;
  return m;
}
LogVehicle* vehicleAt(int32_t i) {
  LogVehicle* v = logFields.vehiclesB != nullptr ? logFields.vehiclesB->head : nullptr;
  for (; i > 0 && v != nullptr; --i) v = v->next;
  return v;
}
int32_t mechNo(LogMech* m) {
  int32_t i = 0;
  for (LogMech* p = logFields.mechsB->head; p != nullptr; p = p->next, ++i)
    if (p == m) return i;
  return -1;
}
int32_t vehicleNo(LogVehicle* v) {
  int32_t i = 0;
  for (LogVehicle* p = logFields.vehiclesB->head; p != nullptr; p = p->next, ++i)
    if (p == v) return i;
  return -1;
}
int32_t parentKind(aObject* o) {
  if (o == nullptr) return 0;
  if (o == static_cast<aObject*>(bsScreen)) return 1;
  if (o == static_cast<aObject*>(bsPane)) return 2;
  return 3;
}
}  // namespace

// The screen (a 0x380 by 0x1e0 port; 0x5c8 bytes), its slot picture (0x34 by 0x2e, one color), the 12 slot rectangles
// (left, top, right, bottom), the mech pane; the hooks logged. The sounds are logged by the caller's hooks.
PROBE void probe_bs_setup(const int32_t* rects, int32_t slotColor) {
  bsLog.clear();
  bsBoxes.clear();
  void* mem = lObject::newBlock(sizeof(BriefingScreen), 0x5c8);
  bsScreen = ::new (mem) BriefingScreen();
  bsScreen->lObject::init(0, 0, 0x380, 0x1e0, nullptr, nullptr);
  auto* slot = new lPort;
  slot->init(0x34, 0x2e, -1);
  VFX_pane_wipe(slot->frame(), slotColor);
  bsScreen->slotPort = slot;
  for (int32_t i = 0; i < 12; ++i)
    bsScreen->slots[i] = GuiRect{rects[4 * i], rects[4 * i + 1], rects[4 * i + 2], rects[4 * i + 3]};
  bsPane = new ScrollPane;
  bsPane->init(0xd0, 0x100, 0x10, 0x20, static_cast<lPort*>(nullptr));
  bsScreen->addChild(bsPane);
  bsScreen->mechPane = bsPane;
  logFields.briefingScreen = bsScreen;
  briefingHooks.sendAddMech = [](LogMech* m, int32_t r, int32_t c) { bsLog.insert(bsLog.end(), {53, mechNo(m), r, c}); };
  briefingHooks.sendAddVehicle = [](LogVehicle* v, int32_t r, int32_t c) {
    bsLog.insert(bsLog.end(), {54, vehicleNo(v), r, c});
  };
  briefingHooks.sendRemoveForce = [](int32_t r, int32_t c) { bsLog.insert(bsLog.end(), {55, r, c}); };
  briefingBoxHooks.setInventory = [](void*, ScrollPane*) { bsLog.insert(bsLog.end(), {56}); };
  briefingBoxHooks.mechDrawBackground = [](void*, int32_t row, lPort*) { bsLog.insert(bsLog.end(), {57, row}); };
  briefingBoxHooks.vehicleDrawBackground = [](void*, int32_t row, lPort*) { bsLog.insert(bsLog.end(), {58, row}); };
  logGenHooks.playSample = [](uint32_t bite) {
    bsLog.insert(bsLog.end(), {7, int32_t(bite)});
    return int32_t(-1);
  };
  eventHooks.playBettySample = [](int32_t sample) { bsLog.insert(bsLog.end(), {59, sample}); };
}

// What is set before a call: 0 curDeployTonnage, 1 maxDeployTonnage, 2 noTonnageLimit, 3 a slot flag (i), 4 a slot's mech,
// 5 its vehicle, 6 field4c8, 7 the drag state (i: 0 dragging, 1 pressed, 2 fromSlot), 8 a key held (i: the vk).
PROBE void probe_bs_set(int32_t what, int32_t i, int32_t value) {
  switch (what) {
    case 0: curDeployTonnage = value; break;
    case 1: maxDeployTonnage = value; break;
    case 2: logFields.noTonnageLimit = value; break;
    case 3: logFields.deploySlot[i] = value; break;
    case 4: logFields.deployedMech[i][0] = value; break;
    case 5: logFields.deployedMech[i][1] = value; break;
    case 6: bsScreen->field4c8 = value; break;
    case 7:
      (&mechBriefDrag.dragging)[i] = value;
      break;
    case 8: winput::key(uint8_t(i), 0, false, value != 0); break;
    default: break;
  }
}

// A mech's (kind 0) or vehicle's (1) field by the original's offset (the port's structures are laid out for 64 bits).
PROBE void probe_bs_poke(int32_t kind, int32_t index, int32_t offset, int32_t value, int32_t) {
  float f;
  std::memcpy(&f, &value, 4);
  if (kind == 0) {
    LogMech* m = mechAt(index);
    switch (offset) {
      case 0x84: m->field84 = value; break;
      case 0xb4: m->pilot = value; break;
      case 0x24: m->curTonnage = f; break;
      case 0x240: m->condition = f; break;
      case 0xac: m->freeTonnage = f; break;
      case 0xb0: m->weaponTonnage = f; break;
      case 0x78: m->deployed = value; break;
      default: m->part[offset - 0xc8] = uint8_t(value); break;
    }
  } else {
    LogVehicle* v = vehicleAt(index);
    if (offset == 0x84) v->field84 = value;
    if (offset == 0x24) v->curTonnage = f;
    if (offset == 0x78) v->deployed = value;
  }
}

// A briefing box for a mech (index) or a vehicle (index), kept in the mech's or vehicle's +0x90.
PROBE void probe_bs_box(int32_t mech, int32_t vehicle) {
  auto* box = new BriefingBox;
  LogMech* m = mech >= 0 ? mechAt(mech) : nullptr;
  LogVehicle* v = vehicle >= 0 ? vehicleAt(vehicle) : nullptr;
  box->init(m, v);
  (m != nullptr ? m->briefingBox : v->briefingBox) = box;
  bsBoxes.push_back(box);
}

// A block for a mech or a vehicle in the screen (owner 0) or the mech pane (1) at (x, y).
PROBE void probe_bs_block(int32_t mech, int32_t vehicle, int32_t owner, int32_t x, int32_t y) {
  auto* block = new MechBriefBlock;
  lObject* parent = owner == 0 ? static_cast<lObject*>(bsScreen) : static_cast<lObject*>(bsPane);
  if (mech >= 0)
    block->init(mechAt(mech), parent, x, y);
  else
    block->init(vehicleAt(vehicle), parent, x, y);
}

// An event to the block of mech m (or vehicle v).
PROBE void probe_bs_event(int32_t mech, int32_t vehicle, int32_t type, int32_t x, int32_t y, int32_t key) {
  aEvent e;
  e.type = type, e.x = x, e.y = y, e.key = uint8_t(key);
  aObject* block = mech >= 0 ? static_cast<aObject*>(static_cast<MechBriefBlock*>(mechAt(mech)->field24c))
                             : static_cast<aObject*>(static_cast<MechBriefBlock*>(vehicleAt(vehicle)->field0c8));
  block->handleEvent(&e);
}

// The box of mech m (or vehicle v): 0 drawBackground, 1 draw, 2 handleEvent (type, x, y).
PROBE void probe_bs_boxcall(int32_t mech, int32_t vehicle, int32_t call, int32_t type, int32_t x, int32_t y) {
  auto* box = static_cast<BriefingBox*>(mech >= 0 ? mechAt(mech)->briefingBox : vehicleAt(vehicle)->briefingBox);
  if (call == 0) box->drawBackground();
  if (call == 1) box->draw();
  if (call == 2) {
    aEvent e;
    e.type = type, e.x = x, e.y = y;
    box->handleEvent(&e);
  }
}

PROBE int32_t probe_bs_log(int32_t* out, int32_t cap, int32_t clear) {
  const auto n = int32_t(bsLog.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = bsLog[size_t(i)];
  if (clear) bsLog.clear();
  return n;
}

// The state: the drag globals, the tonnages, the slots, the drag icon, the screen's and pane's children; per mech and
// vehicle the flags and where its blocks are; per pilot the deployed flag.
PROBE int32_t probe_bs_dump(int32_t* out, int32_t cap) {
  std::vector<int32_t> v;
  for (int32_t x : {mechBriefDrag.dragging, mechBriefDrag.pressed, mechBriefDrag.dragX, mechBriefDrag.dragY,
                    mechBriefDrag.fromSlot, curDeployTonnage, maxDeployTonnage})
    v.push_back(x);
  for (int32_t i = 0; i < 12; ++i) v.push_back(logFields.deployedMech[i][0]), v.push_back(logFields.deployedMech[i][1]);
  v.push_back(logFields.dragIcon != nullptr);
  if (logFields.dragIcon != nullptr) {
    v.push_back(logFields.dragIcon->x()), v.push_back(logFields.dragIcon->y());
    v.push_back(parentKind(logFields.dragIcon->parent));
  }
  v.push_back(bsScreen->shownBox != nullptr);
  v.push_back(bsScreen->numberOfChildren());
  v.push_back(bsPane->numberOfChildren());
  auto block = [&](aObject* b) {
    v.push_back(b != nullptr);
    if (b != nullptr) v.push_back(parentKind(b->parent)), v.push_back(b->x()), v.push_back(b->y());
  };
  for (LogMech* m = logFields.mechsB->head; m != nullptr; m = m->next) {
    v.push_back(m->deployed), v.push_back(m->briefingBox != nullptr);
    block(static_cast<MechBriefBlock*>(m->field24c));
  }
  for (LogVehicle* x = logFields.vehiclesB->head; x != nullptr; x = x->next) {
    v.push_back(x->deployed), v.push_back(x->briefingBox != nullptr);
    block(static_cast<MechBriefBlock*>(x->field0c8));
  }
  for (LogWarrior* w = logFields.warriorsB->head; w != nullptr; w = w->next) v.push_back(w->deployed);
  const auto n = int32_t(v.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = v[size_t(i)];
  return n;
}

// The screen's pixels (0), the drag icon's (1); how many bytes (-1: none).
PROBE int32_t probe_bs_pixels(int32_t which, uint8_t* out) {
  aPort* port = which == 0 ? static_cast<aPort*>(bsScreen->lport())
                           : logFields.dragIcon != nullptr ? static_cast<aPort*>(logFields.dragIcon->lport()) : nullptr;
  if (port == nullptr || port->bitmap() == nullptr || port->bitmap()->buffer == nullptr) return -1;
  const int32_t n = port->width() * port->height();
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}

// Whether a drag of mech i from the pane is refused (the dialog's cases) or runs past what the original can do: 0 no, 1 an
// item of form 4 is hit, 2 a part byte is 0, 3 no item of form 4 (the original reads address 0x38).
PROBE int32_t probe_bs_refusal(int32_t mech) {
  LogMech* m = mechAt(mech);
  LogInventoryItem* item = m->inventory->head;
  while (item != nullptr && MasterComponentList[item->masterId].form != 4) item = item->next;
  if (item == nullptr) return 3;
  if (item->stats->hit != 0) return 1;
  for (int32_t off : {0x101, 0x103, 0x105, 0x107, 0x109, 0x10b, 0x10d, 0x10f})
    if (m->part[off - 0xc8] == 0) return 2;
  return 0;
}

LogWarrior* warriorAtIndex(int32_t i) {
  LogWarrior* w = logFields.warriorsB != nullptr ? logFields.warriorsB->head : nullptr;
  for (; i > 0 && w != nullptr; --i) w = w->next;
  return w;
}

// Warrior i's health (what 0: the float's bits), picture (1: pane0.tga) and callsign (2: value picks the text); a mech's
// warrior (3: mech i, warrior value; -1 none) and name (4: vehicle i's name, value picks the text).
PROBE void probe_bs_warrior(int32_t what, int32_t i, int32_t value) {
  static const char* texts[] = {"Ace", "Bear", "Cat", "Zed", "Fox", "Z"};
  if (what == 0) std::memcpy(&warriorAtIndex(i)->health, &value, 4);
  if (what == 1) warriorAtIndex(i)->picture = const_cast<char*>("pane0.tga");
  if (what == 2) warriorAtIndex(i)->callsign = const_cast<char*>(texts[value % 6]);
  if (what == 3) mechAt(i)->warrior = value < 0 ? nullptr : warriorAtIndex(value);
  if (what == 4) vehicleAt(i)->name = const_cast<char*>(texts[value % 6]);
}

PROBE void probe_bs_call(int32_t which) {
  if (which == 0) bsScreen->setUpDeploy();
  if (which == 1) bsScreen->calcTonnages();
  if (which == 2) bsScreen->drawTonnageBar();
}

PROBE void probe_bs_free() {
  auto drop = [](aObject* o) {
    if (o == nullptr) return;
    if (o->parent != nullptr) o->parent->removeChild(o);
    delete o;
  };
  for (LogMech* m = logFields.mechsB->head; m != nullptr; m = m->next) {
    drop(static_cast<MechBriefBlock*>(m->field24c));
    m->field24c = nullptr;
    drop(static_cast<BriefingBox*>(m->briefingBox));
    m->briefingBox = nullptr;
  }
  for (LogVehicle* v = logFields.vehiclesB->head; v != nullptr; v = v->next) {
    drop(static_cast<MechBriefBlock*>(v->field0c8));
    v->field0c8 = nullptr;
    drop(static_cast<BriefingBox*>(v->briefingBox));
    v->briefingBox = nullptr;
  }
  bsScreen->shownBox = nullptr;
}

PROBE int32_t probe_bs_kids() { return bsScreen->numberOfChildren() * 100 + bsPane->numberOfChildren(); }

// A new content port for the scroll pane of mech i's briefing box (the repair block's setInventory makes it in the game).
PROBE void probe_bs_content(int32_t mech, int32_t w, int32_t h, const uint8_t* pixels) {
  auto* box = static_cast<BriefingBox*>(mechAt(mech)->briefingBox);
  auto* port = new lPort;
  port->init(w, h, -1);
  std::memcpy(port->bitmap()->buffer, pixels, size_t(w) * size_t(h));
  box->pane->setDisplayPort(port, 1, 0);
}

// Logistics::init's fade table (0x00794738): 256 bytes the shading maps the colors through.
PROBE void probe_bs_fade(const uint8_t* table) {
  static uint8_t kept[256];
  std::memcpy(kept, table, 256);
  logisticFadeTable = kept;
}

// The mech pane's full port (width, height) and its children.
PROBE void probe_bs_paneinfo(int32_t* out) {
  lPort* full = bsPane->fullPort;
  out[0] = full != nullptr ? full->width() : -1;
  out[1] = full != nullptr ? full->height() : -1;
  out[2] = bsPane->numberOfChildren();
  out[3] = int32_t(bsPane->scrollPos * 1000);
}

// ---- MC1-239: the whole briefing screen (test_logistics_briefscreen.py) ----

namespace {
BriefingScreen* fsScreen = nullptr;
lObject* fsWindow = nullptr;
std::vector<int32_t> fsLog;
MultiPlayer fsNet;
aObject* fsSaved = nullptr;
int32_t fsChannel = 0, fsTeam = 0, fsHome = 0, fsSlot = 0;
std::string fsMission, fsName;

void fsPush(std::initializer_list<int32_t> v) { fsLog.insert(fsLog.end(), v); }
}  // namespace

PROBE void probe_s12_world(const char* terrain, const char* mission, int32_t skip) {
  if (application == nullptr && (skip & 8) == 0) application = new aSystem;
  std::strncpy(terrainPath, terrain, sizeof terrainPath - 1);
  fsMission = mission;
  logFields.missionName = fsMission.c_str();
  logFields.movieName = nullptr;
  if (fsWindow == nullptr && (skip & 1) == 0) {
    fsWindow = new lObject;
  }
  events.screenWindow = fsWindow;
  if (logFields.ticker == nullptr && (skip & 2) == 0) {
    logFields.ticker = new Ticker;
    logFields.ticker->setFont(guiFonts.redFont);
  }
  static char* scenarioList[1] = {const_cast<char*>("scenario")};
  static Mission fsMissionObject;
  if (events.mission == nullptr) events.mission = &fsMissionObject;
  events.mission->scenarios = scenarioList;
  events.mission->scenarioId = 0;
  auto& h = briefingScreenHooks;
  h.drawScreenButtons = []() { fsPush({60}); };
  h.setUpPurchaseScreen = [](int32_t a) { fsPush({61, a}); };
  h.setUpRepairScreen = [](int32_t a) { fsPush({62, a}); };
  h.setUpMainScreen = [](int32_t a) { fsPush({63, a}); };
  h.processCheatCode = [](int16_t a) { fsPush({64, a}); };
  h.checkExit = []() { fsPush({65}); };
  h.startScenario = [](char*) { fsPush({66}); };
  h.isChannelPlaying = [](int32_t c) {
    fsPush({67, c});
    return fsChannel;
  };
  h.showSessionScreen = [](int32_t s) { fsPush({75, s}); };
  h.removeLobbyTimers = []() { fsPush({76, 7, 76, 8}); };
  h.sendReadyForBattle = []() { fsPush({69}); };
  h.sendChat = [](uint32_t to, const char* text) {
    fsPush({70, int32_t(to), int32_t(std::strlen(text))});
    for (const char* c = text; *c != 0; ++c) fsPush({uint8_t(*c)});
  };
  logGenHooks.updateDisplay = []() {
    fsPush({68});
    return int32_t(0);
  };
}
PROBE void probe_s12_hover(int32_t k, const char* pixels) {
  auto* port = new lPort;
  port->init(40, 12, -1);
  std::memcpy(port->bitmap()->buffer, pixels, 40 * 12);
  lPort** slot[4] = {&logFields.mainHover, &logFields.mainHoverMP, &logFields.purchaseHover, &logFields.repairHover};
  *slot[k] = port;
}
PROBE void probe_s12_mp(int32_t on, int32_t team, int32_t home, const char* name, int32_t channel) {
  events.MPlayer = on != 0 ? static_cast<void*>(&fsNet) : nullptr;
  fsTeam = team, fsHome = home, fsName = name, fsChannel = channel;
  fsNet.localTeam = team;
  fsNet.teamTarget = 0x77;  // (its home team's group)
  testSessionClear();
  testSessionAdd(1, 0, name, true);
  testSessionGroup(0x77, home);
  fsNet.sessionManager = &testSessionManager();
}
PROBE void probe_s12_pos(int32_t i, uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, sizeof f);
  if (i < 4)
    std::memcpy(&logFields.deploySlot[12 + i], &f, sizeof f);
  else
    logFields.mpPositionTail[i - 4] = f;
}
PROBE void probe_s12_make() {
  fsScreen = new BriefingScreen;
  fsScreen->init();
  fsSaved = logFields.currentScreen;
  logFields.currentScreen = fsScreen;
  fsLog.clear();
}
PROBE void probe_s12_call(int32_t which, int32_t arg) {
  switch (which) {
    case 0: fsScreen->drawBackground(); break;
    case 1: fsScreen->display(); break;
    case 2: fsScreen->destroy(); break;
    case 3: fsScreen->mpCalcTonnages(); break;
    case 4: fsScreen->setUpMission(); break;
    case 5: fsScreen->setUpOperation(); break;
    case 6: fsScreen->StopSmackerMovies(); break;
    case 7: fsScreen->ShowGUIWindow(arg); break;
    case 8: fsScreen->calcTonnages(); break;
    case 9: fsScreen->drawTonnageBar(); break;
    default: break;
  }
}
PROBE void probe_s12_event(int32_t type, int32_t x, int32_t y, int32_t key, int32_t wParam, int32_t scan) {
  aEvent e;
  e.type = type, e.x = x, e.y = y, e.key = uint8_t(key), e.wParam = uint32_t(wParam), e.scanCode = int16_t(scan);
  fsScreen->handleEvent(&e);
}
PROBE void probe_s12_misc(int32_t what, int32_t value) {
  switch (what) {
    case 0: events.cheatsOn = value; break;
    case 1: shell.movieOver = value; break;
    case 2: InDemo = value; break;
    case 3: fsScreen->field4c8 = value; break;
    case 4: ResourcePoints = value; break;
    case 5: logFields.movieRequested = value; break;
    case 6: fsScreen->field5c8 = value; break;
    case 7: fsScreen->movieSeen = value; break;
    case 8: fsScreen->chatTimer = value; break;
    case 9: (void)winput::asyncKeyState(value); break;
    default: break;
  }
}
PROBE int32_t probe_s12_dump(int32_t* out) {
  const BriefingScreen* s = fsScreen;
  int32_t n = 0;
  for (int32_t v : {s->state, s->mechCount, s->movieSeen, s->field4c8, s->chatTimer, s->chatBlinking, s->field4d4, s->field5c8,
                    s->showing, curDeployTonnage, ResourcePoints, shell.movieOver, logFields.movieRequested,
                    int32_t(s->missionPort != nullptr), int32_t(s->movieEndPort != nullptr), int32_t(s->slotPort != nullptr),
                    int32_t(s->chatBlinkPort != nullptr), int32_t(s->chatRegularPort != nullptr), int32_t(s->mechIndex != nullptr),
                    int32_t(s->smack != nullptr), int32_t(s->movieWindow != nullptr), int32_t(s->shownBox != nullptr)})
    out[n++] = v;
  return n;
}
PROBE int32_t probe_s12_pixels(uint8_t* out) {
  aPort* port = fsScreen->lport();
  if (port == nullptr || port->bitmap() == nullptr || port->bitmap()->buffer == nullptr) return -1;
  const int32_t n = port->width() * port->height();
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}
PROBE int32_t probe_s12_timers(int32_t* out) {
  int32_t n = 0;
  aTimerManager* m = application->timerManager;
  for (int32_t i = 0; i < m->count; ++i)
    if (m->timers[i] != nullptr && m->timers[i]->object == fsScreen) out[n++] = m->timers[i]->id;
  return n;
}
PROBE int32_t probe_s12_ticker(char* out) {
  std::strcpy(out, logFields.ticker->text);
  return int32_t(std::strlen(out));
}
PROBE int32_t probe_s12_log(int32_t* out, int32_t cap) {
  int32_t n = int32_t(std::min<size_t>(fsLog.size(), size_t(cap)));
  for (int32_t i = 0; i < n; ++i) out[i] = fsLog[size_t(i)];
  fsLog.clear();
  return n;
}
PROBE void probe_s12_free() {
  logFields.currentScreen = fsSaved;
  if (fsScreen != nullptr) {
    delete fsScreen;
    fsScreen = nullptr;
  }
}

// L25 (docs/logistics.md): PurchaseScreen, on the L12 world.
namespace {
PurchaseScreen* purScreen = nullptr;
aObject* purSaved = nullptr;
}  // namespace
PROBE void probe_pur_hooks() {
  auto& h = purchaseScreenHooks;
  h.blankInfo = [](LogInvScreen*, int32_t m) { fsPush({80, m}); };
  h.setUpInventory = [](LogInvScreen*, int32_t m) { fsPush({81 + m, -1, -1}); };
  h.setUpPurchase = [](LogInvScreen*, int32_t m) { fsPush({85 + m}); };
  briefingScreenHooks.setUpBriefingScreen = [](int32_t a) { fsPush({72, a}); };
}
PROBE void probe_pur_hover(int32_t k, const char* pixels) {
  auto* port = new lPort;
  port->init(40, 12, -1);
  std::memcpy(port->bitmap()->buffer, pixels, 40 * 12);
  (k == 0 ? logFields.briefingPicture : logFields.unnamedPorts[16]) = port;
}
PROBE void probe_pur_make() {
  purScreen = new PurchaseScreen;
  purScreen->init();
  purSaved = logFields.currentScreen;
  logFields.currentScreen = purScreen;
  purchaseScreenState = PurchaseScreenState();
  fsLog.clear();
}
PROBE void probe_pur_call(int32_t which, int32_t arg) {
  switch (which) {
    case 0: purScreen->drawBackground(); break;
    case 1: purScreen->ShowGUIWindow(arg); break;
    default: break;
  }
}
PROBE void probe_pur_event(int32_t type, int32_t x, int32_t y, int32_t key, int32_t wParam, int32_t scan) {
  aEvent e;
  e.type = type, e.x = x, e.y = y, e.key = uint8_t(key), e.wParam = uint32_t(wParam), e.scanCode = int16_t(scan);
  purScreen->handleEvent(&e);
}
PROBE void probe_pur_misc(int32_t what, int32_t value) {
  switch (what) {
    case 0: logFields.inventoryMode = value; break;
    case 1: purchaseScreenState.mouseDown = value; break;
    case 2: purchaseScreenState.blink = value; break;
    case 3: ResourcePoints = value; break;
    default: break;
  }
}
PROBE int32_t probe_pur_dump(int32_t* out) {
  const PurchaseScreen* s = purScreen;
  int32_t n = 0;
  for (int32_t v : {s->showing, s->field4bc, s->timerOn, s->numChildren, purchaseScreenState.mouseDown, purchaseScreenState.blink,
                    ResourcePoints, logFields.inventoryMode, int32_t(s->mechPort != nullptr), int32_t(s->pilotPort != nullptr),
                    int32_t(s->componentPort != nullptr), int32_t(s->vehiclePort != nullptr)})
    out[n++] = v;
  for (lPort* port : s->infoPort) out[n++] = int32_t(port != nullptr);
  for (ScrollPane* pane : {s->inventoryPane, s->pane}) {
    out[n++] = int32_t(pane != nullptr);
    if (pane == nullptr) continue;
    for (int32_t v : {pane->widthValue, pane->heightValue, pane->xValue, pane->yValue, pane->showing, int32_t(pane->parent == s)})
      out[n++] = v;
  }
  return n;
}
PROBE int32_t probe_pur_pixels(uint8_t* out) {
  aPort* port = purScreen->lport();
  if (port == nullptr || port->bitmap() == nullptr || port->bitmap()->buffer == nullptr) return -1;
  const int32_t n = port->width() * port->height();
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}
PROBE void probe_pur_free() {
  logFields.currentScreen = purSaved;
  if (purScreen != nullptr) {
    delete purScreen;
    purScreen = nullptr;
  }
}

// L22 (docs/logistics.md): RepairScreen, on the L12 world.
namespace {
RepairScreen* repScreen = nullptr;
aObject* repSaved = nullptr;
}  // namespace
PROBE void probe_rep_hooks() {
  auto& h = purchaseScreenHooks;
  h.blankInfo = [](LogInvScreen*, int32_t m) { fsPush({80, m}); };
  h.setUpInventory = [](LogInvScreen*, int32_t m) { fsPush({81 + m, -1, -1}); };
  h.setUpPurchase = [](LogInvScreen*, int32_t m) { fsPush({85 + m}); };
  briefingScreenHooks.setUpBriefingScreen = [](int32_t a) { fsPush({72, a}); };
  briefingScreenHooks.setUpPurchaseScreen = [](int32_t a) { fsPush({73, a}); };
  repairScreenHooks.strtime = [](char* out) { std::memcpy(out, "12:34:56", 9); };
}
PROBE void probe_rep_hover(int32_t k, const char* pixels) {
  auto* port = new lPort;
  port->init(40, 12, -1);
  std::memcpy(port->bitmap()->buffer, pixels, 40 * 12);
  lPort** slots[] = {&logFields.briefingPicture, &logFields.unnamedPorts[16], &logFields.purchaseHover, &logFields.unnamedPorts[2],
                     &logFields.unnamedPorts[3]};
  *slots[k] = port;
}
PROBE void probe_rep_make() {
  repScreen = new RepairScreen;
  repScreen->init();
  repSaved = logFields.currentScreen;
  logFields.currentScreen = repScreen;
  repairScreenState = RepairScreenState();
  fsLog.clear();
}
PROBE void probe_rep_call(int32_t which, int32_t arg) {
  switch (which) {
    case 0: repScreen->drawBackground(); break;
    case 1: repScreen->ShowGUIWindow(arg); break;
    default: break;
  }
}
PROBE void probe_rep_event(int32_t type, int32_t x, int32_t y, int32_t key, int32_t wParam, int32_t scan) {
  aEvent e;
  e.type = type, e.x = x, e.y = y, e.key = uint8_t(key), e.wParam = uint32_t(wParam), e.scanCode = int16_t(scan);
  repScreen->handleEvent(&e);
}
PROBE void probe_rep_misc(int32_t what, int32_t value) {
  switch (what) {
    case 0: logFields.inventoryMode = value; break;
    case 1: repairScreenState.mouseDown = value; break;
    case 2: repairScreenState.blink = value; break;
    case 3: ResourcePoints = value; break;
    case 4: resourceDisplayState = value; break;
    default: break;
  }
}
PROBE int32_t probe_rep_dump(int32_t* out) {
  const RepairScreen* s = repScreen;
  int32_t n = 0;
  for (int32_t v : {s->showing, s->field4bc, s->timerOn, s->numChildren, repairScreenState.mouseDown, repairScreenState.blink,
                    ResourcePoints, logFields.inventoryMode, int32_t(s->selectedMech != nullptr), int32_t(s->selectedVehicle != nullptr)})
    out[n++] = v;
  for (ScrollPane* pane : {s->inventoryPane, s->pane}) {
    out[n++] = int32_t(pane != nullptr);
    if (pane == nullptr) continue;
    for (int32_t v : {pane->widthValue, pane->heightValue, pane->xValue, pane->yValue, pane->showing, int32_t(pane->parent == s)})
      out[n++] = v;
  }
  return n;
}
PROBE int32_t probe_rep_pixels(uint8_t* out) {
  aPort* port = repScreen->lport();
  if (port == nullptr || port->bitmap() == nullptr || port->bitmap()->buffer == nullptr) return -1;
  const int32_t n = port->width() * port->height();
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}
PROBE void probe_rep_display(int32_t state, int32_t where) {
  resourceDisplayState = state;
  aObject** slots[] = {nullptr, reinterpret_cast<aObject**>(&logFields.labScreen), reinterpret_cast<aObject**>(&logFields.purchaseScreen),
                       reinterpret_cast<aObject**>(&logFields.briefingScreen), &logFields.sessionScreen};
  aObject** slot = slots[where];
  aObject* kept = slot != nullptr ? *slot : nullptr;
  if (slot != nullptr) *slot = repScreen;
  repScreen->display();
  if (slot != nullptr) *slot = kept;
  resourceDisplayState = 0;
}
PROBE void probe_rep_free() {
  logFields.currentScreen = repSaved;
  if (repScreen != nullptr) {
    delete repScreen;
    repScreen = nullptr;
  }
}

// L13 (docs/logistics.md): Logistics' screen switching, on the L12 world: the screens it switches between, the ports it slides
// and the calls its unported callees get, logged as the original's stand-ins log them.
namespace {
struct SessionStub : aObject {
  void ShowGUIWindow(int32_t show) override { fsPush({75, show}); }
};
lObject* s13Main = nullptr;
LogInvScreen* s13Purchase = nullptr;
LogInvScreen* s13Lab = nullptr;
lObject* s13Chat = nullptr;
lObject* s13NetWin = nullptr;
SessionStub* s13SessionPtr = nullptr;
#define s13Session (*s13SessionPtr)
lPort* s13From = nullptr;
lPort* s13To = nullptr;
uint32_t s13Clock = 0, s13Step = 100;
std::string s13NetName;
struct S13Saved {
  BriefingScreen* briefing;
  aObject* session;
  aObject* lobby;
  aObject* main;
  LogInvScreen* purchase;
  lObject* lab;
  LogChatWindow* chat;
  aObject* network;
  lPort* from;
  lPort* to;
} s13Saved;

uint32_t s13Hash(aObject* screen) {
  const int32_t n = screen->numberOfChildren();
  if (n == 0) return 0;
  auto* layer = static_cast<lObject*>(screen->child(n - 1));
  aPort* port = layer->lport();
  uint32_t h = 2166136261u;
  const int32_t count = port->width() * port->height();
  for (int32_t i = 0; i < count; ++i) h = (h ^ port->bitmap()->buffer[i]) * 16777619u;
  return h;
}
aObject* s13Screen(int32_t which) {
  aObject* all[] = {fsScreen, s13Purchase, s13Lab, s13Main, &s13Session};
  return all[which];
}
int32_t s13Kind(aObject* a) {
  if (a == nullptr) return 0;
  for (int32_t i = 0; i < 5; ++i)
    if (a == s13Screen(i)) return i + 1;
  return 6;
}
}  // namespace

PROBE void probe_s13_hooks() {
  auto& h = logScreenHooks;
  h.activateTgaPalette = [](const char* name) {
    fsPush({80, int32_t(std::strlen(name))});
    for (const char* c = name; *c != 0; ++c) fsPush({uint8_t(*c)});
  };
  h.counter = []() {
    const uint32_t c = s13Clock;
    s13Clock += s13Step;
    return c;
  };
  h.frequency = []() { return 1000u; };
  h.destroyMultiplayer = []() { fsPush({88}); };
  h.activateSession = [](aObject*, int32_t a) { fsPush({81, a}); };
  h.drawPurchaseBackground = [](LogInvScreen*) { fsPush({82}); };
  h.drawRepairBackground = [](LogInvScreen*) { fsPush({83}); };
  h.setUpInventory = [](LogInvScreen*, int32_t mode) { fsPush({84, mode}); };
  h.setUpPurchase = [](LogInvScreen*, int32_t mode) { fsPush({85, mode}); };
  h.selectMech = [](LogInvScreen*, LogMech* m) { fsPush({86, int32_t(m != nullptr)}); };
  h.selectVehicle = [](LogInvScreen*, LogVehicle* v) { fsPush({87, int32_t(v != nullptr)}); };
  multiPlayerHooks.deleteMultiPlayer = [](MultiPlayer*) { fsPush({89}); };
  briefingScreenHooks.showSessionScreen = [](int32_t show) { logFields.chatWindow->ShowGUIWindow(show); };
  briefingScreenHooks.removeLobbyTimers = []() {
    if (s13Purchase->timerOn != 0) {
      application->RemoveTimer(s13Purchase, 7);
      s13Purchase->timerOn = 0;
    }
    if (s13Lab->timerOn != 0) {
      application->RemoveTimer(s13Lab, 8);
      s13Lab->timerOn = 0;
    }
  };
  logGenHooks.updateDisplay = []() {
    fsPush({68, int32_t(s13Hash(logFields.currentScreen))});
    return int32_t(0);
  };
}

PROBE void probe_s13_ticker() {
  auto* port = new lPort;
  port->init(0x10, 0x10, -1);
  logFields.ticker->init(3, 3, 0xcd, 1, port);
}
PROBE void probe_s13_missionpath(const char* path) { std::strncpy(missionPath, path, sizeof missionPath - 1); }

// The screens (the briefing's is the L12 screen's), the two slide ports and the picture ports, as the original's.
PROBE void probe_s13_make() {
  if (s13SessionPtr == nullptr) s13SessionPtr = new SessionStub;
  s13Saved = {logFields.briefingScreen, logFields.sessionScreen, logFields.lobbyScreen, logFields.mainScreen,
              logFields.purchaseScreen, logFields.labScreen, logFields.chatWindow, logFields.networkWindow,
              logFields.transitionFrom, logFields.transitionTo};
  s13Main = new lObject;
  s13Main->lObject::init(0, 0, 0x100, 0x80, nullptr, nullptr);
  s13Purchase = new LogInvScreen;
  s13Purchase->lObject::init(0, 0, 0x100, 0x80, nullptr, nullptr);
  s13Lab = new LogInvScreen;
  s13Lab->lObject::init(0, 0, 0x100, 0x80, nullptr, nullptr);
  s13Chat = new lObject;
  s13Chat->lObject::init(0, 0, 0xe7, 0x40, nullptr, nullptr);
  s13NetWin = new lObject;
  s13NetWin->lObject::init(0, 0, 0x40, 0x20, nullptr, nullptr);
  s13Main->addChild(s13NetWin);
  s13From = new lPort;
  s13To = new lPort;
  s13From->init(0x1ab, 0x16c, -1);
  s13To->init(0x1ab, 0x16c, -1);
  s13Purchase->pane = s13Lab->pane = fsScreen->missionPane;
  logFields.briefingScreen = fsScreen;
  logFields.mainScreen = s13Main;
  logFields.purchaseScreen = s13Purchase;
  logFields.labScreen = s13Lab;
  logFields.sessionScreen = &s13Session;
  logFields.lobbyScreen = &s13Session;
  logFields.chatWindow = reinterpret_cast<LogChatWindow*>(s13Chat);
  logFields.networkWindow = s13NetWin;
  logFields.transitionFrom = s13From;
  logFields.transitionTo = s13To;
  fsLog.clear();
}

PROBE void probe_s13_pic(int32_t k, const char* pixels) {
  auto* port = new lPort;
  port->init(40, 12, -1);
  std::memcpy(port->bitmap()->buffer, pixels, 40 * 12);
  lPort** slot[] = {&logFields.mainPicture,     &logFields.mainPictureMP,  &logFields.briefingPicture, &logFields.briefingCurrent,
                    &logFields.purchasePicture, &logFields.purchaseCurrent, &logFields.repairPicture,  &logFields.repairCurrent};
  *slot[k] = port;
}
PROBE void probe_s13_ports(const char* from, const char* to) {
  std::memcpy(s13From->bitmap()->buffer, from, 0x1ab * 0x16c);
  std::memcpy(s13To->bitmap()->buffer, to, 0x1ab * 0x16c);
}
PROBE void probe_s13_missionname(const char* text) {
  if (text == nullptr || text[0] == 0) {
    logFields.missionName = nullptr;
    return;
  }
  const size_t n = std::strlen(text) + 1;
  char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(n)));
  std::memcpy(copy, text, n);
  logFields.missionName = copy;
}
PROBE void probe_s13_set(int32_t what, int32_t value) {
  switch (what) {
    case 0: logFields.currentScreen = value < 0 ? nullptr : s13Screen(value); break;
    case 1: logFields.screenState = value; break;
    case 2: logFields.previousScreenState = value; break;
    case 3: logFields.inventoryMode = value; break;
    case 4: s13Purchase->timerOn = value; break;
    case 5: s13Lab->timerOn = value; break;
    case 6: s13Lab->selectedMech = reinterpret_cast<LogMech*>(uintptr_t(value)); break;
    case 7: s13Lab->selectedVehicle = reinterpret_cast<LogVehicle*>(uintptr_t(value)); break;
    case 8: s13Step = uint32_t(value); s13Clock = 0; break;
    case 9: maxDeployTonnage = value; break;
    case 10: fsScreen->chatTimer = value; break;
    case 11: fsScreen->field4d4 = value; break;
    case 12: logFields.requiredAssigned = value; break;
    case 13: s13NetName = "scenario"; logFields.networkMission = value != 0 ? s13NetName.data() : nullptr; break;
    case 14: logFields.chatWindow = value != 0 ? reinterpret_cast<LogChatWindow*>(s13Chat) : nullptr; break;
    case 15:
      if (s13Chat->parent != nullptr) s13Chat->parent->removeChild(s13Chat);
      if (value != 0) fsScreen->addChild(s13Chat);
      break;
    case 16: logFields.lobbyScreen = value != 0 ? &s13Session : nullptr; break;  // +0x18a4
    default: break;
  }
}
PROBE void probe_s13_call(int32_t which, int32_t a, int32_t b) {
  Logistics log;
  switch (which) {
    case 0: log.showLogScreen(a, b); break;
    case 1: log.setUpMainScreen(a); break;
    case 2: log.setUpPurchaseScreen(a); break;
    case 3: log.drawScreenButtons(); break;
    case 4: log.setUpBriefingScreen(a); break;
    case 5: log.setUpSessionScreen(); break;
    case 6: log.setUpRepairScreen(a); break;
    case 7: log.getCurrentMission(); break;
    case 8: log.transition(s13From, s13To, a); break;
    default: break;
  }
}
PROBE int32_t probe_s13_dump(int32_t* out) {
  int32_t n = 0;
  const auto bits = [](float f) {
    int32_t v;
    std::memcpy(&v, &f, 4);
    return v;
  };
  for (int32_t v : {s13Kind(logFields.currentScreen), logFields.screenState, logFields.previousScreenState, s13Purchase->timerOn,
                    s13Lab->timerOn, fsScreen->chatTimer, fsScreen->field4d4, int32_t(fsScreen->shownBox != nullptr),
                    fsScreen->field5c8, maxDeployTonnage, fsScreen->showing, s13Purchase->showing, s13Lab->showing, s13Main->showing,
                    s13Chat->showing, s13Session.showing, int32_t(fsScreen->missionPort != nullptr),
                    fsScreen->missionPort != nullptr ? fsScreen->missionPort->width() : 0,
                    fsScreen->missionPort != nullptr ? fsScreen->missionPort->height() : 0})
    out[n++] = v;
  for (int32_t i = 0; i < 16; ++i) out[n++] = logFields.deploySlot[i];
  for (int32_t i = 0; i < 8; ++i) out[n++] = bits(logFields.mpPositionTail[i]);
  for (int32_t i = 0; i < 24; ++i)
    for (int32_t k = 0; k < 3; ++k) out[n++] = bits(logFields.dropOffset[i][k]);
  const char* name = logFields.missionName != nullptr ? logFields.missionName : "";
  for (int32_t i = 0; i < 40 && (i == 0 || name[i - 1] != 0); ++i) out[n++] = uint8_t(name[i]);
  out[n++] = int32_t(events.MPlayer != nullptr);
  out[n++] = s13Chat->parent == nullptr ? 0 : s13Kind(s13Chat->parent);
  out[n++] = s13NetWin->parent == nullptr ? 0 : s13Kind(s13NetWin->parent);
  out[n++] = logFields.ticker->parent == nullptr ? 0 : s13Kind(logFields.ticker->parent);
  return n;
}
PROBE int32_t probe_s13_pixels(int32_t which, uint8_t* out) {
  aPort* port = nullptr;
  if (which == 4) port = s13From;
  if (which == 5) port = s13To;
  if (which < 4) port = static_cast<lObject*>(s13Screen(which))->lport();
  if (port == nullptr || port->bitmap() == nullptr || port->bitmap()->buffer == nullptr) return -1;
  const int32_t n = port->width() * port->height();
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}
PROBE void probe_s13_wipe(int32_t which) {
  aPort* port = which == 4 ? static_cast<aPort*>(s13From) : which == 5 ? static_cast<aPort*>(s13To) : static_cast<lObject*>(s13Screen(which))->lport();
  if (port != nullptr && port->bitmap() != nullptr && port->bitmap()->buffer != nullptr)
    std::memset(port->bitmap()->buffer, 0, size_t(port->width() * port->height()));
}
PROBE int32_t probe_s13_timers(int32_t which, int32_t* out) {
  int32_t n = 0;
  aTimerManager* m = application->timerManager;
  for (int32_t i = 0; i < m->count; ++i)
    if (m->timers[i] != nullptr && m->timers[i]->object == s13Screen(which)) out[n++] = m->timers[i]->id;
  return n;
}
PROBE void probe_s13_detach() {
  for (aObject* a : {static_cast<aObject*>(logFields.ticker), static_cast<aObject*>(s13Chat), static_cast<aObject*>(s13NetWin)})
    if (a != nullptr && a->parent != nullptr) a->parent->removeChild(a);
}
PROBE void probe_s13_free(int32_t which) {
  switch (which) {
    case 0:
      application->RemoveTimer(s13Purchase, 7);
      application->RemoveTimer(s13Lab, 8);
      delete s13Main;
      s13Main = nullptr;
      logFields.mainScreen = s13Saved.main;
      break;
    case 1: delete s13Purchase; s13Purchase = nullptr; logFields.purchaseScreen = s13Saved.purchase; break;
    case 2: delete s13Lab; s13Lab = nullptr; logFields.labScreen = s13Saved.lab; break;
    case 3: delete s13Chat; s13Chat = nullptr; logFields.chatWindow = s13Saved.chat; break;
    case 4: delete s13NetWin; s13NetWin = nullptr; logFields.networkWindow = s13Saved.network; break;
    case 5: s13From->destroy(); delete s13From; s13From = nullptr; logFields.transitionFrom = s13Saved.from; break;
    default:
      s13To->destroy();
      delete s13To;
      s13To = nullptr;
      logFields.transitionTo = s13Saved.to;
      logFields.lobbyScreen = s13Saved.lobby;
      logFields.sessionScreen = s13Saved.session;
      logFields.briefingScreen = s13Saved.briefing;
      logFields.networkMission = nullptr;
      logFields.requiredAssigned = 0;
      break;
  }
}

// L14 (docs/logistics.md): Logistics::loadCampaign and the purchase set-ups on the L13 world. The purchase lists, the
// unported screens' blocks, setUpMPPurchasing, saveCampaign and Mission::initAgain are logged as the original's stand-ins log
// them; the pilot list is a table of records whose descIndex comes from the test.
namespace {
std::vector<PurPilotData*> c14Pilots;
std::map<std::string, int32_t> c14Desc;
std::vector<int32_t> c14Out;
std::string c14Name, c14Ext;
char c14Save[0x100];

void c14Text(const char* text) {
  const int32_t n = text != nullptr ? int32_t(std::strlen(text)) : 0;
  fsPush({n});
  for (int32_t i = 0; i < n; ++i) fsPush({uint8_t(text[i])});
}
int32_t c14Kind(LogInvScreen* s) { return s == nullptr ? 0 : s == s13Purchase ? 1 : s == s13Lab ? 2 : 3; }
}  // namespace

PROBE void probe_c14_desc(const char* name, int32_t value) { c14Desc[name] = value; }

PROBE void probe_c14_hooks() {
  logisticsHooks.setPilotStats = [](void*, lPort*) {};
  logisticsHooks.setPilotHealth = [](void*, lPort*) {};
  auto& h = campaignHooks;
  h.newMechList = []() { fsPush({100}); return reinterpret_cast<PurMechList*>(new char[8]()); };
  h.destroyMechList = [](PurMechList*) { fsPush({101}); };
  h.deleteMechList = [](PurMechList*) { fsPush({101}); };
  h.initMechList = [](PurMechList*) { fsPush({103}); };
  h.addPurMech = [](PurMechList*, const char* a, int32_t ca, const char* j, int32_t cj, const char* w, int32_t cw) {
    fsPush({104});
    c14Text(a);
    fsPush({ca});
    c14Text(j);
    fsPush({cj});
    c14Text(w);
    fsPush({cw});
  };
  h.modPurMech = [](PurMechList*, const char* a, int32_t ca, int32_t cj, int32_t cw) {
    fsPush({105});
    c14Text(a);
    fsPush({ca, cj, cw});
  };
  h.newVehicleList = []() { fsPush({106}); return reinterpret_cast<PurVehicleList*>(new char[8]()); };
  h.destroyVehicleList = [](PurVehicleList*) { fsPush({107}); };
  h.deleteVehicleList = [](PurVehicleList*) { fsPush({107}); };
  h.initVehicleList = [](PurVehicleList*) { fsPush({109}); };
  h.addPurVehicle = [](PurVehicleList*, const char* name, int32_t count) {
    fsPush({110});
    c14Text(name);
    fsPush({count});
  };
  h.modPurVehicle = [](PurVehicleList*, const char* name, int32_t count) {
    fsPush({111});
    c14Text(name);
    fsPush({count});
  };
  h.destroyPilotList = [](PurPilotList* list) {
    fsPush({112});
    c14Pilots.clear();
    list->count = 0;
  };
  h.addPilot = [](PurPilotList* list, const char* profile, int32_t status) {
    fsPush({113});
    c14Text(profile);
    fsPush({status});
    auto* rec = new PurPilotData{};
    auto it = c14Desc.find(profile);
    rec->descIndex = uint32_t(it != c14Desc.end() ? it->second : -1);
    rec->status = status;
    c14Pilots.push_back(rec);
    list->count = int32_t(c14Pilots.size());
  };
  h.setPilotStatus = [](PurPilotList*, int32_t descIndex, int32_t status) {
    fsPush({114, descIndex, status});
    for (PurPilotData* rec : c14Pilots)
      if (int32_t(rec->descIndex) == descIndex) rec->status = status;
  };
  h.getPilotInfo = [](PurPilotList*, int32_t index, PurPilotData** out) {
    fsPush({115, index});
    *out = c14Pilots[size_t(index)];
  };
  h.createPurVehiclePane = [](LogInvScreen* s, int32_t a) { fsPush({116, c14Kind(s), a}); };
  h.createVehiclePane = [](LogInvScreen* s) { fsPush({117, c14Kind(s)}); };
  h.createMechInvBlock = [](LogInvScreen* s) { fsPush({118, c14Kind(s)}); };
  h.createPilotInvBlock = [](LogInvScreen* s) { fsPush({119, c14Kind(s)}); };
  h.createCompInvBlock = [](LogInvScreen* s) { fsPush({120, c14Kind(s)}); };
  h.createVhclInvBlock = [](LogInvScreen* s) { fsPush({121, c14Kind(s)}); };
  h.setUpMPPurchasing = [](const char* file) {
    fsPush({122});
    c14Text(file);
  };
  h.saveCampaign = [](const char* text) {
    fsPush({123});
    c14Text(text);
  };
  h.initAgain = [](char* name) {
    fsPush({124});
    c14Text(name);
  };
}

// The record the stand-ins log for a pilot list before a call: forget the pilots.
PROBE void probe_c14_reset() { c14Pilots.clear(); }

// The world's paths and numbers: 0 savePath, 1 warriorPath, 2 objectPath, 3 missionName, 4 campaign name, 5 extension.
PROBE void probe_c14_str(int32_t what, const char* text) {
  switch (what) {
    case 0: std::strncpy(savePath, text, sizeof savePath - 1); break;
    case 1: std::strncpy(warriorPath, text, sizeof warriorPath - 1); break;
    case 2: std::strncpy(objectPath, text, sizeof objectPath - 1); break;
    case 3: std::strncpy(missionName, text, sizeof missionName - 1); break;
    case 4: c14Name = text; break;
    default: c14Ext = text; break;
  }
}
// 0 CurPlanet, 1 Solo, 2 LastLogisticsMissionState, 3 missionNumber, 4 scenarioId, 5 movieId, 6 operation, 7 purMechs,
// 8 purVehicles, 9 purPilots, 10 ResourcePoints, 11 planningTime.
PROBE void probe_c14_set(int32_t what, int32_t value) {
  switch (what) {
    case 0: events.CurPlanet = value; break;
    case 1: Solo = value; break;
    case 2: LastLogisticsMissionState = value; break;
    case 3: logFields.missionNumber = value; break;
    case 4: events.mission->scenarioId = value; break;
    case 5: events.mission->movieId = value; break;
    case 6: logFields.operation = value; break;
    case 7: logFields.purchaseMechs = value != 0 ? reinterpret_cast<PurMechList*>(new char[8]()) : nullptr; break;
    case 8: logFields.purchaseVehicles = value != 0 ? reinterpret_cast<PurVehicleList*>(new char[8]()) : nullptr; break;
    case 9: logFields.purchasePilots = value != 0 ? new PurPilotList{} : nullptr; break;
    case 10: ResourcePoints = value; break;
    case 12: logFields.noTonnageLimit = value; break;
    default: logFields.planningTime = uint32_t(value); break;
  }
}
// The scenario names loadCampaign reads (the world's one name for every number).
PROBE void probe_c14_scenarios(const char* name, int32_t count) {
  static std::vector<char*> list;
  list.clear();
  for (int32_t i = 0; i < count; ++i) list.push_back(const_cast<char*>(name));
  events.mission->scenarios = list.data();
}
PROBE int32_t probe_c14_call(int32_t fromStart, int32_t keepPilots) {
  return Logistics().loadCampaign(c14Name.c_str(), c14Ext.c_str(), fromStart, keepPilots);
}
// The globals the functions set, as numbers (text as its length and bytes).
PROBE int32_t probe_c14_dump(int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  auto text = [&](const char* t) {
    if (t == nullptr) {
      v.push_back(-1);
      return;
    }
    v.push_back(int32_t(std::strlen(t)));
    for (; *t != 0; ++t) v.push_back(uint8_t(*t));
  };
  v.insert(v.end(), {logFields.missionNumber, logFields.armorCost, logFields.internalCost, logFields.engineCost,
                     logFields.pilotCost[0], logFields.pilotCost[1], logFields.pilotCost[2], logFields.pilotCost[3],
                     logFields.operation, logFields.movieRequested, ResourcePoints, events.CurPlanet,
                     events.mission->scenarioId, events.mission->movieId, int32_t(logFields.planningTime),
                     int32_t(logFields.purchaseMechs != nullptr), int32_t(logFields.purchaseVehicles != nullptr),
                     int32_t(logFields.purchasePilots != nullptr ? logFields.purchasePilots->count : -1),
                     logFields.noTonnageLimit, int32_t(curDeployTonnage)});
  int32_t clan;
  std::memcpy(&clan, &logFields.clanCost, 4);
  v.push_back(clan);
  for (const auto& slot : logFields.deployedMech) v.insert(v.end(), {slot[0], slot[1]});
  text(logFields.purchaseFile);
  text(logFields.campaignBriefing);
  text(logFields.movieName);
  text(missionName);
  for (PurPilotData* rec : c14Pilots) v.insert(v.end(), {int32_t(rec->descIndex), rec->status});
  auto repairIndex = [&](void* block) {
    int32_t index = -1;
    if (block != nullptr) std::memcpy(&index, static_cast<uint8_t*>(block) + 0x4bc, 4);
    v.push_back(index);
  };
  for (LogMechList* list : {logFields.mechsA, logFields.mechsB})
    for (LogMech* m = list->head; m != nullptr; m = m->next) repairIndex(m->repairBlock);
  for (LogVehicleList* list : {logFields.vehiclesA, logFields.vehiclesB})
    for (LogVehicle* x = list->head; x != nullptr; x = x->next) repairIndex(x->repairBlock);
  if (int32_t(v.size()) > room) return -int32_t(v.size());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}

// loadCampaign deletes the network window itself: the L13 world must not free it again.
PROBE void probe_c14_netgone() { s13NetWin = nullptr; }

// Logistics::loadQuickStart on the FIT file at path.
PROBE void probe_c14_quick(const char* path) {
  FitIniFile file;
  if (file.open(const_cast<char*>(path), READ, 0x32) != 0) return;
  Logistics().loadQuickStart(&file);
  file.close();
}

// MC1-284: Logistics::setUpMPPurchasing on the purchase file `name` (missionPath's), from no purchase lists (the round's
// own kept for its other calls); with no name, those put back.
PROBE void probe_c14_mp(const char* name) {
  static PurMechList* mechs;
  static PurVehicleList* vehicles;
  static PurPilotList* pilots;
  static InventoryList* components;
  if (name == nullptr) {
    logFields.purchaseMechs = mechs, logFields.purchaseVehicles = vehicles;
    logFields.purchasePilots = pilots, logFields.purchaseComponents = components;
    return;
  }
  mechs = logFields.purchaseMechs, vehicles = logFields.purchaseVehicles;
  pilots = logFields.purchasePilots, components = logFields.purchaseComponents;
  logFields.purchaseMechs = nullptr, logFields.purchaseVehicles = nullptr;
  logFields.purchasePilots = nullptr, logFields.purchaseComponents = nullptr;
  Logistics().setUpMPPurchasing(name);
}

PROBE void probe_c14_wipe() {
  aPort* port = fsScreen->lport();
  if (port != nullptr && port->bitmap() != nullptr && port->bitmap()->buffer != nullptr)
    std::memset(port->bitmap()->buffer, 0, size_t(port->width() * port->height()));
}

// L15 (docs/logistics.md): Logistics::destroy on the L14 world, with the rest of its fields filled in.
namespace {
lPort** c15Port(int32_t slot) {
  if (slot < 17) return &logFields.unnamedPorts[slot];
  if (slot < 21) return &logFields.inventoryPort[slot - 17];
  return &logFields.blankInfo[slot - 21];
}
aObject** c15Screen(int32_t which) {
  switch (which) {
    case 0: return &logFields.screen4bc;
    case 1: return &logFields.screen4c4;
    case 2: return &logFields.screen4d0;
    case 3: return &logFields.dialog18ac;
    case 4: return &logFields.dialog18b0;
    case 5: return &logFields.fileScreenA;
    case 6: return &logFields.fileScreenB;
    case 7: return &logFields.fileScreenC;
    case 8: return &logFields.splashA;
    case 9: return &logFields.splashB;
    case 11: return reinterpret_cast<aObject**>(&logFields.networkWindow);
    case 12: return &logFields.sessionScreen;
    default: return &logFields.lobbyScreen;
  }
}
void** c15Array(int32_t which) {
  switch (which) {
    case 0: return logFields.shapes510;
    case 1: return logFields.shapes570;
    case 2: return logFields.mechShapes;
    default: return logFields.vehicleShapes;
  }
}
}  // namespace
PROBE void probe_c15_port(int32_t slot, int32_t w, int32_t h) {
  auto* port = new lPort;
  port->init(w, h, -1);
  *c15Port(slot) = port;
}
PROBE void probe_c15_block(int32_t array, int32_t index, int32_t size) {
  c15Array(array)[index] = logisticsHeap->malloc(uint32_t(size));
}
PROBE void probe_c15_screen(int32_t which, int32_t w, int32_t h) {
  auto* screen = new lObject;
  screen->lObject::init(0, 0, w, h, nullptr, nullptr);
  *c15Screen(which) = screen;
}
PROBE void probe_c15_set(int32_t what, int32_t value) {
  switch (what) {
    case 0: logFields.idTable = value != 0 ? static_cast<const uint32_t*>(::operator new(16)) : nullptr; break;
    case 1: events.screenWindow = value != 0 ? s13Main : nullptr; break;
    case 2: logFields.sessionScreen = nullptr; break;
    case 10: logFields.ticker = nullptr; break;
    case 11: logFields.chatWindow = nullptr; break;
    case 12: logFields.transitionFrom = nullptr; break;
    case 13: logFields.transitionTo = nullptr; break;
    case 14: logFields.mainPicture = nullptr; break;
    case 15: logFields.mainHover = nullptr; break;
    case 16: logFields.mainPictureMP = nullptr; break;
    case 17: logFields.mainHoverMP = nullptr; break;
    case 18: logFields.briefingPicture = nullptr; break;
    case 19: logFields.briefingCurrent = nullptr; break;
    case 20: logFields.purchasePicture = nullptr; break;
    case 21: logFields.purchaseHover = nullptr; break;
    case 22: logFields.purchaseCurrent = nullptr; break;
    case 23: logFields.repairPicture = nullptr; break;
    case 24: logFields.repairHover = nullptr; break;
    case 25: logFields.repairCurrent = nullptr; break;
    default: break;
  }
}
bool c15HeapKept = false;
PROBE void probe_c15_call() {
  UserHeap* heap = logisticsHeap;
  logScreenHooks.deleteHeap = [](UserHeap*) { fsPush({130}); };
  Logistics().destroy();
  logScreenHooks.deleteHeap = nullptr;
  c15HeapKept = logisticsHeap != nullptr;
  logisticsHeap = heap;
  // What the world held of the objects destroy deleted.
  fsScreen = nullptr;
  s13Main = nullptr;
  s13Purchase = nullptr;
  s13Lab = nullptr;
  s13Chat = nullptr;
  s13NetWin = nullptr;
  s13From = nullptr;
  s13To = nullptr;
}
// The offset of each field Logistics::destroy zeroes (or leaves) and whether it holds something.
PROBE int32_t probe_c15_dump(int32_t* out) {
  int32_t n = 0;
  auto add = [&](int32_t offset, const void* value) {
    out[n++] = offset;
    out[n++] = int32_t(value != nullptr);
  };
  add(0x0, logFields.ticker);
  add(0x4, logFields.networkWindow);
  add(0x50c, logFields.chatWindow);
  add(0x18b4, logFields.campaignBriefing);
  add(0x18b8, logFields.movieName);
  static const int32_t unnamed[17] = {0x10e8, 0x10ec, 0x1100, 0x1104, 0x1108, 0x110c, 0x1110, 0x1114, 0x1118,
                                      0x111c, 0x1120, 0x1124, 0x1128, 0x112c, 0x1140, 0x114c, 0x1154};
  for (int32_t i = 0; i < 17; ++i) add(unnamed[i], logFields.unnamedPorts[i]);
  add(0x1130, logFields.transitionFrom);
  add(0x1134, logFields.transitionTo);
  add(0x1138, logFields.mainPicture);
  add(0x113c, logFields.mainHover);
  add(0x1144, logFields.mainPictureMP);
  add(0x1148, logFields.mainHoverMP);
  add(0x1150, logFields.briefingPicture);
  add(0x1158, logFields.briefingCurrent);
  add(0x115c, logFields.purchasePicture);
  add(0x1160, logFields.purchaseHover);
  add(0x1164, logFields.purchaseCurrent);
  add(0x1168, logFields.repairPicture);
  add(0x116c, logFields.repairHover);
  add(0x1170, logFields.repairCurrent);
  for (int32_t i = 0; i < 4; ++i) add(0x1174 + 4 * i, logFields.blankInfo[i]);
  for (int32_t i = 0; i < 4; ++i) add(0x10f0 + 4 * i, logFields.inventoryPort[i]);
  for (int32_t i = 0; i < 24; ++i) add(0x510 + 4 * i, logFields.shapes510[i]);
  for (int32_t i = 0; i < 35; ++i) add(0x570 + 4 * i, logFields.shapes570[i]);
  for (int32_t i = 0; i < 24; ++i) add(0x5fc + 4 * i, logFields.mechShapes[i]);
  for (int32_t i = 0; i < 35; ++i) add(0x65c + 4 * i, logFields.vehicleShapes[i]);
  add(0x18a4, logFields.lobbyScreen);
  add(0x18a8, logFields.reusableDialog);
  add(0x18ac, logFields.dialog18ac);
  add(0x18b0, logFields.dialog18b0);
  add(0x480, logFields.missionName);
  add(0x4b4, logFields.currentScreen);
  add(0x1c8, logFields.vehiclesA);
  add(0x1d0, logFields.vehiclesB);
  add(0x208, logFields.purchaseMechs);
  add(0x20c, logFields.purchaseVehicles);
  add(0x218, logFields.purchaseComponents);
  add(0x210, logFields.purchasePilots);
  add(0x214, logFields.inventory);
  add(0x220, logFields.idTable);
  add(0x1bc, logFields.warriorsA);
  add(0x1c4, logFields.mechsA);
  add(0x1c0, logFields.warriorsB);
  add(0x1cc, logFields.mechsB);
  add(0x4e0, logFields.briefingScreen);
  add(0x4e4, logFields.purchaseScreen);
  add(0x4e8, logFields.labScreen);
  add(0x4cc, logFields.mainScreen);
  add(0x4d0, logFields.screen4d0);
  add(0x4c8, logFields.splashB);
  add(0x4c4, logFields.screen4c4);
  add(0x4bc, logFields.screen4bc);
  add(0x4c0, logFields.splashA);
  add(0x4b8, logFields.sessionScreen);
  add(0x4dc, logFields.fileScreenC);
  add(0x4d4, logFields.fileScreenA);
  add(0x4d8, logFields.fileScreenB);
  add(0x23c, c15HeapKept ? &c15HeapKept : nullptr);
  return n;
}
