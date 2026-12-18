// MC1-247's probe: the mech lab's inventory screen (logistics/logscrn.cpp), on a world the test builds on both sides.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "Lib/Heap.h"
#include "Vfx/canvas.h"
#include "Vfx/vfx.h"
#include "gui/asystem.h"
#include "gui/scrlpane.h"
#include "logistics/loggen.h"
#include "logistics/logbri.h"
#include "logistics/invblock.h"
#include "logistics/logistics.h"
#include "logistics/logrep.h"
#include "logistics/logdlg.h"
#include "logistics/mrblock.h"
#include "logistics/purchase.h"
#include "logistics/ticker.h"
#include "Object/cmponent.h"
#include "Object/objtype.h"
#include "mission/mission.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<int32_t> ivLog;
std::vector<aObject*> ivBlocks;
std::vector<bool> ivDead;  // blocks a test freed (MC1-248's sell callbacks)
std::vector<ScrollPane*> ivPanes;  // lab inventory, lab, purchase inventory, purchase
std::vector<uint8_t*> ivBytes;
LogInvScreen* ivLab = nullptr;
LogInvScreen* ivPurchase = nullptr;
LogMechList ivMechs[2];
LogVehicleList ivVehicles[2];
LogWarriorList ivWarriors;
LogWarriorList ivWarriorsB;
InventoryList ivInventory, ivComponents;
PurMechList ivPurMechs;
PurVehicleList ivPurVehicles;
PurPilotList ivPurPilots;
struct Saved {
  LogMechList* mechsA;
  LogMechList* mechsB;
  LogVehicleList* vehiclesA;
  LogVehicleList* vehiclesB;
  LogWarriorList* warriorsA;
  InventoryList* inventory;
  InventoryList* components;
  PurMechList* purMechs;
  PurVehicleList* purVehicles;
  PurPilotList* purPilots;
  lObject* lab;
  LogInvScreen* purchase;
  aObject* current;
} ivSaved;

int32_t blockId(const aObject* b) {
  for (size_t i = 0; i < ivBlocks.size(); ++i)
    if (ivBlocks[i] == b) return int32_t(i);
  return -1;
}
LogPaneBlock* paneBlock(int32_t id) { return id < 0 ? nullptr : static_cast<LogPaneBlock*>(ivBlocks[size_t(id)]); }
void clearLists() {
  ivMechs[0] = LogMechList();
  ivMechs[1] = LogMechList();
  ivVehicles[0] = LogVehicleList();
  ivVehicles[1] = LogVehicleList();
  ivWarriors = LogWarriorList();
  ivWarriorsB = LogWarriorList();
  ivInventory = InventoryList();
  ivComponents = InventoryList();
  ivPurMechs = {};
  ivPurVehicles = {};
  ivPurPilots = {};
}

LogMech* lastMech(LogMechList& l) {
  LogMech* m = l.head;
  while (m != nullptr && m->next != nullptr) m = m->next;
  return m;
}
}  // namespace

PROBE void probe_ivs_hooks() {
  auto& h = logInvScreenHooks;
  h.mechRepairDraw = [](LogPaneBlock* b, int32_t row, lPort* port) { ivLog.insert(ivLog.end(), {1, blockId(b), row, int32_t(port != nullptr)}); };
  h.vehicleRepairDraw = [](LogPaneBlock* b, int32_t row, lPort* port) { ivLog.insert(ivLog.end(), {2, blockId(b), row, int32_t(port != nullptr)}); };
  h.mechPurchaseDraw = [](LogPaneBlock* b, int32_t row) { ivLog.insert(ivLog.end(), {3, blockId(b), row}); };
  h.vehiclePurchaseDraw = [](LogPaneBlock* b, int32_t row) { ivLog.insert(ivLog.end(), {4, blockId(b), row}); };
  h.componentPurchaseDraw = [](CompPurchaseBlock* b, int32_t row, int32_t id) { ivLog.insert(ivLog.end(), {5, blockId(b), row, id}); };
  h.pilotPurchaseDraw = [](LogPaneBlock* b, int32_t row) { ivLog.insert(ivLog.end(), {6, blockId(b), row}); };
  h.mechInventoryDraw = [](LogPaneBlock* b) { ivLog.insert(ivLog.end(), {7, blockId(b)}); };
  h.vehicleInventoryDraw = [](LogPaneBlock* b) { ivLog.insert(ivLog.end(), {8, blockId(b)}); };
  h.pilotInventoryDraw = [](LogPaneBlock* b) { ivLog.insert(ivLog.end(), {9, blockId(b)}); };
  h.componentInventoryDraw = [](CompInventoryBlock* b) { ivLog.insert(ivLog.end(), {10, blockId(b)}); };
}

// The screens and their four panes (a pane is w by h at the origin, with no picture).
PROBE void probe_ivs_screens(int32_t sw, int32_t sh, int32_t invW, int32_t invH, int32_t paneW, int32_t paneH) {
  ivSaved = {logFields.mechsA,  logFields.mechsB,  logFields.vehiclesA,  logFields.vehiclesB,       logFields.warriorsA,
             logFields.inventory, logFields.purchaseComponents, logFields.purchaseMechs, logFields.purchaseVehicles,
             logFields.purchasePilots, logFields.labScreen, logFields.purchaseScreen, logFields.currentScreen};
  ivLab = new LogInvScreen;
  ivLab->lObject::init(0, 0, sw, sh, nullptr, nullptr);
  ivPurchase = new LogInvScreen;
  ivPurchase->lObject::init(0, 0, sw, sh, nullptr, nullptr);
  VFX_pane_wipe(ivLab->lport()->frame(), 0);
  VFX_pane_wipe(ivPurchase->lport()->frame(), 0);
  ivPanes.clear();
  const int32_t dims[4][2] = {{invW, invH}, {paneW, paneH}, {invW, invH}, {paneW, paneH}};
  for (int32_t k = 0; k < 4; ++k) {
    auto* pane = new ScrollPane;
    pane->init(dims[k][0], dims[k][1], 0, 0, static_cast<lPort*>(nullptr));
    ivPanes.push_back(pane);
  }
  ivLab->inventoryPane = ivPanes[0];
  ivLab->pane = ivPanes[1];
  ivPurchase->inventoryPane = ivPanes[2];
  ivPurchase->pane = ivPanes[3];
  clearLists();
  ivBlocks.clear();
  ivBytes.clear();
  logFields.mechsA = &ivMechs[0];
  logFields.mechsB = &ivMechs[1];
  logFields.vehiclesA = &ivVehicles[0];
  logFields.vehiclesB = &ivVehicles[1];
  logFields.warriorsA = &ivWarriors;
  logFields.warriorsB = &ivWarriorsB;
  logFields.inventory = &ivInventory;
  logFields.purchaseComponents = &ivComponents;
  logFields.purchaseMechs = &ivPurMechs;
  logFields.purchaseVehicles = &ivPurVehicles;
  logFields.purchasePilots = &ivPurPilots;
  logFields.labScreen = ivLab;
  logFields.purchaseScreen = ivPurchase;
  for (auto& p : logFields.blankInfo) p = nullptr;
  for (auto& p : logFields.inventoryPort) p = nullptr;
  logFields.inventoryMode = 0;
  logFields.currentScreen = ivPurchase;
  ivLog.clear();
}

// A block: kind 0 an lObject of the size, 1 a CompInventoryBlock, 2 a CompPurchaseBlock.
PROBE int32_t probe_ivs_block(int32_t kind, int32_t w, int32_t h, int32_t size) {
  lObject* b;
  if (kind == 1) {
    b = new CompInventoryBlock;
  } else if (kind == 2) {
    b = new CompPurchaseBlock;
  } else {
    void* mem = lObject::newBlock(sizeof(LogPaneBlock), uint32_t(size));
    b = ::new (mem) LogPaneBlock;
  }
  b->lObject::init(0, 0, w, h, nullptr, nullptr);
  ivBlocks.push_back(b);
  return int32_t(ivBlocks.size() - 1);
}
PROBE void probe_ivs_setblock(int32_t id, int32_t what, int32_t value) {
  aObject* b = ivBlocks[size_t(id)];
  switch (what) {
    case 0: static_cast<LogPaneBlock*>(b)->row = value; break;
    case 1: static_cast<LogPaneBlock*>(b)->index = value; break;
    case 2: static_cast<LogPaneBlock*>(b)->state = value; break;
    case 3: static_cast<CompInventoryBlock*>(b)->index = value; break;
    case 4: static_cast<CompInventoryBlock*>(b)->listIndex = value; break;
    case 5: static_cast<CompPurchaseBlock*>(b)->row = value; break;
    case 6: static_cast<CompPurchaseBlock*>(b)->index = value; break;
    case 7: {
      auto* byte = new uint8_t[sizeof(LogInventoryItem)]();
      byte[0] = uint8_t(value);
      ivBytes.push_back(byte);
      static_cast<CompPurchaseBlock*>(b)->item = reinterpret_cast<LogInventoryItem*>(byte);
      break;
    }
    default: break;
  }
}

PROBE void probe_ivs_mech(int32_t list, int32_t block, int32_t repair) {
  auto* m = new LogMech{};
  m->block = block < 0 ? nullptr : reinterpret_cast<LogInvBlock*>(ivBlocks[size_t(block)]);
  m->repairBlock = repair < 0 ? nullptr : ivBlocks[size_t(repair)];
  LogMechList& l = ivMechs[list];
  if (l.head == nullptr) l.head = m; else lastMech(l)->next = m;
  ++l.count;
}
PROBE void probe_ivs_vehicle(int32_t list, int32_t block, int32_t repair) {
  auto* v = new LogVehicle{};
  v->block = block < 0 ? nullptr : reinterpret_cast<LogInvBlock*>(ivBlocks[size_t(block)]);
  v->repairBlock = repair < 0 ? nullptr : ivBlocks[size_t(repair)];
  LogVehicleList& l = ivVehicles[list];
  if (l.head == nullptr) {
    l.head = v;
  } else {
    LogVehicle* t = l.head;
    while (t->next != nullptr) t = t->next;
    t->next = v;
  }
  ++l.count;
}
PROBE void probe_ivs_warrior(int32_t assigned, int32_t block) {
  auto* w = new LogWarrior{};
  w->assigned = assigned;
  w->block = block < 0 ? nullptr : reinterpret_cast<LogInvBlock*>(ivBlocks[size_t(block)]);
  if (ivWarriors.head == nullptr) {
    ivWarriors.head = w;
  } else {
    LogWarrior* t = ivWarriors.head;
    while (t->next != nullptr) t = t->next;
    t->next = w;
  }
  ++ivWarriors.count;
}
PROBE void probe_ivs_item(int32_t which, int32_t purchase, int32_t inventory, int32_t count) {
  auto* item = new LogInventoryItem{};
  item->purchase = purchase < 0 ? nullptr : static_cast<CompPurchaseBlock*>(ivBlocks[size_t(purchase)]);
  item->inventory = inventory < 0 ? nullptr : static_cast<CompInventoryBlock*>(ivBlocks[size_t(inventory)]);
  item->count = count;
  InventoryList& l = which == 0 ? ivInventory : ivComponents;
  if (l.head == nullptr) {
    l.head = item;
  } else {
    LogInventoryItem* t = l.head;
    while (t->next != nullptr) t = t->next;
    t->next = item;
  }
  ++l.count;
}
PROBE void probe_ivs_purmech(int32_t s0, int32_t s1, int32_t s2, int32_t block) {
  auto* n = new PurMechNode{};
  for (int32_t k = 0; k < 3; ++k) {
    n->variant[k] = new PurMechData{};
    n->variant[k]->stock = k == 0 ? s0 : k == 1 ? s1 : s2;
  }
  n->block = paneBlock(block);
  if (ivPurMechs.head == nullptr) {
    ivPurMechs.head = n;
  } else {
    PurMechNode* t = ivPurMechs.head;
    while (t->next != nullptr) t = t->next;
    t->next = n;
  }
  ++ivPurMechs.count;
}
PROBE void probe_ivs_purvehicle(int32_t block) {
  auto* n = new PurVehicleNode{};
  n->block = paneBlock(block);
  if (ivPurVehicles.head == nullptr) {
    ivPurVehicles.head = n;
  } else {
    PurVehicleNode* t = ivPurVehicles.head;
    while (t->next != nullptr) t = t->next;
    t->next = n;
  }
  ++ivPurVehicles.count;
}
PROBE void probe_ivs_purpilot(int32_t hired, int32_t block) {
  auto* n = new PurPilotNode{};
  n->status = hired;
  n->block = paneBlock(block);
  if (ivPurPilots.head == nullptr) {
    ivPurPilots.head = n;
  } else {
    PurPilotNode* t = ivPurPilots.head;
    while (t->next != nullptr) t = t->next;
    t->next = n;
  }
  ++ivPurPilots.count;
}
PROBE void probe_ivs_blank(int32_t k, int32_t w, int32_t h, const uint8_t* pixels) {
  auto* port = new lPort;
  port->init(w, h, -1);
  std::memcpy(port->bitmap()->buffer, pixels, size_t(w) * size_t(h));
  logFields.blankInfo[k] = port;
}
PROBE void probe_ivs_set(int32_t what, int32_t value) {
  switch (what) {
    case 0: logFields.currentScreen = value == 0 ? static_cast<aObject*>(ivPurchase) : value == 1 ? static_cast<aObject*>(ivLab) : nullptr; break;
    case 1: logFields.inventoryMode = value; break;
    default: break;
  }
}
PROBE void probe_ivs_call(int32_t op, int32_t which, int32_t a, int32_t b) {
  LogInvScreen* s = which == 0 ? ivPurchase : ivLab;
  switch (op) {
    case 0: s->createVehiclePane(); break;
    case 1: s->createPurVehiclePane(a); break;
    case 2: s->createMechInvBlock(); break;
    case 3: s->createVhclInvBlock(); break;
    case 4: s->createPilotInvBlock(); break;
    case 5: s->drawBlankInvInfoBlock(a); break;
    case 6: s->createCompInvBlock(); break;
    case 7: s->setUpMechInv(a, b); break;
    case 8: s->setUpMechPurchase(); break;
    case 9: s->setUpPilotInv(a, b); break;
    case 10: s->setUpCompInv(a, b); break;
    case 11: s->setUpVhclInv(a, b); break;
    case 12: s->setUpVehiclePurchase(); break;
    case 13: s->setUpPilotPurchase(); break;
    case 14: s->reIndexComponents(); break;
    case 15: s->setUpCompPurchase(); break;
    case 16: s->removePilot(a); break;
    default: break;
  }
}

namespace {
int32_t paneKind(const aObject* p) {
  if (p == nullptr) return 0;
  for (size_t i = 0; i < ivPanes.size(); ++i)
    if (p == ivPanes[i]) return int32_t(i) + 1;
  if (p == ivPurchase) return 5;
  if (p == ivLab) return 6;
  return 7;
}
lPort* knownPort(int32_t k) {
  switch (k) {
    case 0: case 1: case 2: case 3: return logFields.inventoryPort[k];
    case 4: return ivPurchase->mechPort;
    case 5: return ivPurchase->pilotPort;
    case 6: return ivPurchase->componentPort;
    case 7: return ivPurchase->vehiclePort;
    default: return nullptr;
  }
}
int32_t portKind(const lPort* p) {
  if (p == nullptr) return 0;
  for (int32_t k = 0; k < 8; ++k)
    if (knownPort(k) == p) return k + 1;
  return 99;
}
}  // namespace

// The state: the mode, each pane's display port (which of the known ones), each block's place, and the pane's children.
PROBE int32_t probe_ivs_dump(int32_t* out, int32_t stale) {
  int32_t n = 0;
  out[n++] = logFields.inventoryMode;
  int32_t index = 0;
  for (ScrollPane* pane : ivPanes) {
    out[n++] = (stale >> index++ & 1) != 0 ? 98 : portKind(pane->fullPort);
    out[n++] = pane->numberOfChildren();
    for (int32_t i = 0; i < pane->numberOfChildren(); ++i) out[n++] = blockId(pane->child(i));
  }
  for (size_t i = 0; i < ivBlocks.size(); ++i) {
    if (i < ivDead.size() && ivDead[i]) {
      out[n++] = -2;
      continue;
    }
    aObject* b = ivBlocks[i];
    out[n++] = paneKind(b->parent);
    out[n++] = b->xValue;
    out[n++] = b->yValue;
    out[n++] = b->showing;
    out[n++] = b->depthValue;
  }
  return n;
}
PROBE int32_t probe_ivs_blockfields(int32_t id, int32_t kind, int32_t* out) {
  aObject* b = ivBlocks[size_t(id)];
  if (kind == 1) {
    out[0] = static_cast<CompInventoryBlock*>(b)->index;
    out[1] = static_cast<CompInventoryBlock*>(b)->listIndex;
    return 2;
  }
  if (kind == 2) {
    out[0] = static_cast<CompPurchaseBlock*>(b)->row;
    out[1] = static_cast<CompPurchaseBlock*>(b)->index;
    return 2;
  }
  if (kind == 6) {
    out[0] = static_cast<MechRepairBlock*>(b)->row;
    return 1;
  }
  if (kind == 5) {
    out[0] = reinterpret_cast<VehicleInventoryBlock*>(b)->enabled;
    out[1] = reinterpret_cast<VehicleInventoryBlock*>(b)->index;
    return 2;
  }
  if (kind == 3) {
    out[0] = reinterpret_cast<MechInventoryBlock*>(b)->enabled;
    out[1] = reinterpret_cast<MechInventoryBlock*>(b)->index;
    return 2;
  }
  if (kind == 4) {
    auto* pilot = reinterpret_cast<PilotInventoryBlock*>(b);
    out[0] = pilot->enabled;
    out[1] = pilot->index;
    out[2] = pilot->assigned;
    return 3;
  }
  out[0] = static_cast<LogPaneBlock*>(b)->row;
  out[1] = static_cast<LogPaneBlock*>(b)->index;
  out[2] = static_cast<LogPaneBlock*>(b)->state;
  return 3;
}
PROBE void probe_ivs_addresses(uint32_t* out) {
  for (int32_t k = 0; k < 8; ++k) out[k] = uint32_t(reinterpret_cast<uintptr_t>(knownPort(k)));
  for (int32_t k = 0; k < 4; ++k) out[8 + k] = uint32_t(reinterpret_cast<uintptr_t>(ivPanes[size_t(k)]->fullPort));
}
PROBE int32_t probe_ivs_pixels(int32_t k, uint8_t* out, int32_t* dims) {
  lPort* port = knownPort(k);
  if (port == nullptr) return -1;
  dims[0] = port->width();
  dims[1] = port->height();
  const size_t n = size_t(port->width()) * size_t(port->height());
  if (port->bitmap() == nullptr || port->bitmap()->buffer == nullptr) return -1;
  std::memcpy(out, port->bitmap()->buffer, n);
  return int32_t(n);
}
PROBE int32_t probe_ivs_screen_pixels(int32_t which, uint8_t* out) {
  lObject* s = which == 0 ? static_cast<lObject*>(ivPurchase) : static_cast<lObject*>(ivLab);
  aPort* port = s->lport();
  const size_t n = size_t(port->width()) * size_t(port->height());
  std::memcpy(out, port->bitmap()->buffer, n);
  return int32_t(n);
}
PROBE int32_t probe_ivs_log(int32_t* out, int32_t max) {
  int32_t n = int32_t(ivLog.size());
  if (n > max) n = max;
  for (int32_t i = 0; i < n; ++i) out[i] = ivLog[size_t(i)];
  ivLog.clear();
  return n;
}

// ---- MC1-248: InventoryBlock, MechInventoryBlock, PilotInventoryBlock (logistics/invblock.cpp) ----
namespace {
const char* const kIvbText[12] = {"Atlas", "Madcat", "Heavy", "Light", "Medium", "Armor 9", "Ammo 12", "Dire Wolf",
                                  "Hawk", "Fox", "Wolf", "pilot"};
std::vector<LogMech*> ivbMechs;
std::vector<LogWarrior*> ivbWarriors;
std::vector<MasterComponent> ivbMasters;
int32_t ivbStr(const char* s) {
  if (s == nullptr) return -1;
  for (int32_t i = 0; i < 12; ++i)
    if (s == kIvbText[i]) return i;
  return 99;
}
int32_t ivbSum(const char* s) {
  if (s == nullptr) return -1;
  uint32_t h = 7;
  for (; *s != 0; ++s) h = h * 31 + uint8_t(*s);
  return int32_t(h & 0x7fffffff);
}
int32_t ivbMechId(const LogMech* m) {
  for (size_t i = 0; i < ivbMechs.size(); ++i)
    if (ivbMechs[i] == m) return int32_t(i);
  return m == nullptr ? -1 : 99;
}
int32_t ivbPortSum(lPort* p) {
  if (p == nullptr) return -1;
  uint32_t h = uint32_t(p->width()) * 65536u + uint32_t(p->height());
  const size_t n = size_t(p->width()) * size_t(p->height());
  for (size_t i = 0; i < n; ++i) h = h * 31 + p->bitmap()->buffer[i];
  return int32_t(h & 0x7fffffff);
}
void ivbLog(std::initializer_list<int32_t> v) { ivLog.insert(ivLog.end(), v); }
}  // namespace

PROBE void probe_ivb_setup(const char* artDir) {
  if (application == nullptr) application = new aSystem;
  (void)artDir;
  logGenHooks.playSample = [](uint32_t bite) {
    ivbLog({20, int32_t(bite)});
    return int32_t(0);
  };
  logMechHooks.destroyBlock = [](void* block) { delete static_cast<aObject*>(block); };
  auto& h = invBlockHooks;
  h.playPilotSpeech = [](const char* audio, int32_t packet) {
    ivbLog({21, ivbSum(audio), packet});
    return int32_t(0);
  };
  h.addMechToList = [](LogInvScreen*, LogMech* m) { ivbLog({40, ivbMechId(m)}); };
  h.drawBR = [](void* block, lPort* port) { ivbLog({42, blockId(static_cast<aObject*>(block)), int32_t(port != nullptr)}); };
  h.setPilotStatus = [](PurPilotList*, int32_t a, int32_t b) { ivbLog({43, a, b}); };
  h.dialog = [](int32_t what, int32_t a, int32_t b, int32_t c, const char* s1, const char* s2, lPort* port) {
    if (what == 7) return;
    if (what == 8) {
      ivbLog({38, 1});
      ivbLog({38, 2});
      ivbLog({38, 3});
      return;
    }
    ivbLog({30 + what, a, b, c, ivbSum(s1), ivbSum(s2), ivbPortSum(port)});
  };
  logScreenHooks.selectMech = [](LogInvScreen*, LogMech* m) { ivbLog({41, ivbMechId(m)}); };
  logisticsHooks.setPilotStats = [](void* block, lPort*) { ivbLog({44, blockId(static_cast<aObject*>(block))}); };
  logisticsHooks.setPilotHealth = [](void* block, lPort*) { ivbLog({45, blockId(static_cast<aObject*>(block))}); };
  logisticsHooks.clearPilot = [](void* block) { ivbLog({46, blockId(static_cast<aObject*>(block))}); };
  logMechHooks.newInventoryBlock = nullptr;
  logWarriorHooks.newPilotBlock = nullptr;
  logInvScreenHooks.mechInventoryDraw = nullptr;
  logInvScreenHooks.pilotInventoryDraw = nullptr;
}

PROBE void probe_ivb_world(int32_t pictureW, int32_t pictureH, const uint8_t* pixels, int32_t resourcePoints) {
  ivbMechs.clear();
  ivbWarriors.clear();
  ivDead.clear();
  invBlockDrag = InvBlockDrag();
  logFields.dragIcon = nullptr;
  auto* picture = new lPort;
  picture->init(pictureW, pictureH, -1);
  std::memcpy(picture->bitmap()->buffer, pixels, size_t(pictureW) * size_t(pictureH));
  logFields.inventoryPicture = picture;
  ResourcePoints = resourcePoints;
  logFields.pilotCost[0] = 100, logFields.pilotCost[1] = 250, logFields.pilotCost[2] = 400, logFields.pilotCost[3] = 777;
  logFields.ticker = new Ticker;
  logFields.ticker->setFont(guiFonts.blueDropFont);
  logFields.lobbyScreen = new PurchaseDlg;
  logFields.reusableDialog = new ReusableDialog;
  events.MPlayer = nullptr;
}
PROBE void probe_ivb_solo(int32_t solo) { Solo = solo; }

// A mech: spec = tonnage * 10, name, weight class, armor class, name index, cost, assigned, required, armor text, ammo text,
// speed, br, sort key, repair block (-1: none), list (0 A, 1 B).
char* ivbCopy(const char* text) {
  const size_t n = std::strlen(text) + 1;
  char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(n)));
  std::memcpy(copy, text, n);
  return copy;
}

PROBE int32_t probe_ivb_mech(const int32_t* s) {
  auto* m = static_cast<LogMech*>(heapObjectNew(logisticsHeap, sizeof(LogMech), 600));
  std::memset(static_cast<void*>(m), 0, sizeof(LogMech));
  m->curTonnage = float(s[0]) / 10.0f;
  m->name = ivbCopy(kIvbText[s[1]]);
  m->weightClass = ivbCopy(kIvbText[s[2]]);
  m->armorClass = ivbCopy(kIvbText[s[3]]);
  m->nameIndex = s[4];
  m->cost = s[5];
  m->assigned = s[6];
  m->required = s[7];
  m->armorText = ivbCopy(kIvbText[s[8]]);
  m->ammoText = ivbCopy(kIvbText[s[9]]);
  m->part[0] = uint8_t(s[10]);
  m->br = s[11];
  m->sortKey = s[12];
  m->repairBlock = s[13] < 0 ? nullptr : ivBlocks[size_t(s[13])];
  m->inventory = new InventoryList;
  ivbMechs.push_back(m);
  m->block = newMechInventoryBlock(m);
  ivBlocks.push_back(m->block);
  LogMechList& l = ivMechs[s[14]];
  if (l.head == nullptr) l.head = m; else lastMech(l)->next = m;
  ++l.count;
  return int32_t(ivBlocks.size() - 1);
}

// A pilot: spec = callsign, picture (file), audio, rank, health * 10, assigned, id, list (0 A, 1 B).
PROBE int32_t probe_ivb_pilot(const int32_t* s, const char* picture) {
  auto* w = static_cast<LogWarrior*>(heapObjectNew(logisticsHeap, sizeof(LogWarrior), 0x12c));
  std::memset(static_cast<void*>(w), 0, sizeof(LogWarrior));
  w->callsign = ivbCopy(kIvbText[s[0]]);
  w->picture = ivbCopy(picture);
  w->audio = ivbCopy(kIvbText[s[2]]);
  w->rank = s[3];
  w->health = float(s[4]) / 10.0f;
  w->assigned = s[5];
  w->id = s[6];
  w->descIndex = s[6];
  ivbWarriors.push_back(w);
  w->block = newPilotInventoryBlock(w);
  ivBlocks.push_back(w->block);
  LogWarriorList& l = s[7] == 0 ? ivWarriors : ivWarriorsB;
  if (l.head == nullptr) {
    l.head = w;
  } else {
    LogWarrior* t = l.head;
    while (t->next != nullptr) t = t->next;
    t->next = w;
  }
  ++l.count;
  return int32_t(ivBlocks.size() - 1);
}

// The block's handleEvent (kind 0 mech, 1 pilot) for an event.
PROBE void probe_ivb_event(int32_t id, int32_t kind, int32_t type, int32_t x, int32_t y, int32_t key) {
  aEvent e;
  e.type = type;
  e.x = x;
  e.y = y;
  e.key = uint8_t(key);
  if (kind == 0)
    reinterpret_cast<MechInventoryBlock*>(ivBlocks[size_t(id)])->handleEvent(&e);
  else
    reinterpret_cast<PilotInventoryBlock*>(ivBlocks[size_t(id)])->handleEvent(&e);
}

PROBE void probe_ivb_sell(int32_t which, int32_t sold, int32_t block, int32_t price) {
  static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price = price;
  if (which == 0) {
    invBlockDrag.globalMech = ivbMechs[size_t(block)];
    MechSellCallback(sold, 0);
  } else {
    invBlockDrag.globalPilot = ivbWarriors[size_t(block)];
    PilotSellCallback(sold, 0);
  }
}

// The globals: the nine, the drag icon's place (-1 none), the grabbed object, the ticker's text, the resource points.
PROBE int32_t probe_ivb_dump(int32_t* out) {
  const InvBlockDrag& d = invBlockDrag;
  int32_t n = 0;
  for (int32_t v : {d.mechDragging, d.mechX, d.mechY, d.mechSelling, d.pilotCounter, d.pilotDragging, d.pilotX, d.pilotY, d.pilotSelling})
    out[n++] = v;
  out[n++] = logFields.dragIcon == nullptr ? -1 : 1;
  out[n++] = logFields.dragIcon == nullptr ? 0 : logFields.dragIcon->xValue;
  out[n++] = logFields.dragIcon == nullptr ? 0 : logFields.dragIcon->yValue;
  out[n++] = application->grabbedObject() == nullptr ? 0 : 1;
  out[n++] = ResourcePoints;
  out[n++] = ivbMechId(d.globalMech);
  auto aliveMech = [](const LogMech* m) {
    for (const LogMechList& l : ivMechs)
      for (const LogMech* x = l.head; x != nullptr; x = x->next)
        if (x == m) return true;
    return false;
  };
  auto aliveWarrior = [](const LogWarrior* w) {
    for (const LogWarriorList* l : {&ivWarriors, &ivWarriorsB})
      for (const LogWarrior* x = l->head; x != nullptr; x = x->next)
        if (x == w) return true;
    return false;
  };
  for (size_t i = 0; i < ivbMechs.size(); ++i) {
    if (!aliveMech(ivbMechs[i])) {
      out[n++] = -2;
      continue;
    }
    out[n++] = ivbMechs[i]->assigned;
    out[n++] = ivbMechs[i]->pilot;
  }
  for (size_t i = 0; i < ivbWarriors.size(); ++i) {
    if (!aliveWarrior(ivbWarriors[i])) {
      out[n++] = -2;
      continue;
    }
    out[n++] = ivbWarriors[i]->assigned;
    out[n++] = ivbWarriors[i]->sold;
    out[n++] = ivbMechId(static_cast<LogMech*>(reinterpret_cast<PilotInventoryBlock*>(ivbWarriors[i]->block)->mech));
  }
  return n;
}

PROBE void probe_ivb_select(int32_t mech) {
  static_cast<LogInvScreen*>(logFields.labScreen)->selectedMech = mech < 0 ? nullptr : ivbMechs[size_t(mech)];
}
PROBE void probe_ivb_addchild(int32_t block) { ivPanes[1]->addChild(ivBlocks[size_t(block)]); }

PROBE void probe_ivb_dead(int32_t id) {
  if (ivDead.size() <= size_t(id)) ivDead.resize(size_t(id) + 1);
  ivDead[size_t(id)] = true;
}

// ---- MC1-249: VehicleInventoryBlock, CompInventoryBlock and their callbacks (logistics/invblock.cpp) ----
namespace {
std::vector<LogVehicle*> l17Vehicles;
std::vector<LogInventoryItem*> l17Items;
std::vector<MasterComponent> l17Masters;
int32_t l17VehicleId(const LogVehicle* v) {
  for (size_t i = 0; i < l17Vehicles.size(); ++i)
    if (l17Vehicles[i] == v) return int32_t(i);
  return v == nullptr ? -1 : 99;
}
int32_t l17Bits(float f) {
  int32_t v;
  std::memcpy(&v, &f, sizeof v);
  return v;
}
}  // namespace

PROBE void probe_l17_setup() {
  logInvScreenHooks.vehicleInventoryDraw = nullptr;
  logInvScreenHooks.componentInventoryDraw = nullptr;
  logVehicleHooks.newInventoryBlock = nullptr;
  logVehicleHooks.destroyBlock = [](void* block) { delete static_cast<aObject*>(block); };
  inventoryHooks.initInventoryBlock = nullptr;
  auto& h = invBlockHooks;
  h.addVehicleToList = [](LogInvScreen*, LogVehicle* v) { ivbLog({47, l17VehicleId(v)}); };
  h.selectVehicle = [](LogInvScreen*, LogVehicle* v) { ivbLog({48, l17VehicleId(v)}); };
  h.undeployMech = [](void* block) { ivbLog({49, blockId(static_cast<aObject*>(block))}); };
  h.setInventory = [](void* block, ScrollPane* pane) { ivbLog({50, blockId(static_cast<aObject*>(block)), int32_t(pane != nullptr)}); };
}

PROBE void probe_l17_panes(int32_t ix, int32_t iy, int32_t px, int32_t py) {
  for (int32_t k = 0; k < 4; ++k) {
    ivPanes[size_t(k)]->xValue = k % 2 == 0 ? ix : px;
    ivPanes[size_t(k)]->yValue = k % 2 == 0 ? iy : py;
  }
}

PROBE void probe_l17_cur(int32_t mech, float tonnage) { ivbMechs[size_t(mech)]->curTonnage = tonnage; }

PROBE void probe_l17_counts(int32_t mechs, int32_t vehicles) {
  ivMechs[1].count = mechs;
  ivVehicles[1].count = vehicles;
}

PROBE void probe_l17_world() {
  l17Vehicles.clear();
  l17Items.clear();
  ivInventory = InventoryList();
}

// n entries of 0x84 bytes.
PROBE void probe_l17_masters(int32_t n, const uint8_t* bytes) {
  l17Masters.assign(size_t(n), MasterComponent());
  std::memcpy(static_cast<void*>(l17Masters.data()), bytes, size_t(n) * sizeof(MasterComponent));
  MasterComponentList = l17Masters.data();
  NumMasterComponents = n;
}
PROBE void probe_l17_tables(int32_t idCount, const uint32_t* idTable, const int32_t* values, const char* desc) {
  static std::vector<uint32_t> ids;
  ids.assign(idTable, idTable + idCount);
  logFields.idCount = idCount;
  logFields.idTable = ids.data();
  for (int32_t i = 0; i < 0x100; ++i) logFields.itemValue[i] = values[i];
  std::strcpy(objectPath, "");
  std::strcpy(objectDesc, desc);
}
PROBE void probe_l17_mechfields(int32_t mech, float weight, float weaponTonnage, int32_t deployed, int32_t chassisBR, int32_t nameIndex) {
  LogMech* m = ivbMechs[size_t(mech)];
  m->nameIndex = nameIndex;
  m->weight = weight;
  m->weaponTonnage = weaponTonnage;
  m->deployed = deployed;
  m->chassisBR = chassisBR;
}

// A vehicle: s = tonnage * 10, name, name index, speed * 10 (armorTonnage), cost, assigned, required, max speed, repair block (-1 none),
// list (0 A, 1 B).
PROBE int32_t probe_l17_vehicle(const int32_t* s) {
  auto* v = static_cast<LogVehicle*>(heapObjectNew(logisticsHeap, sizeof(LogVehicle), 0xd0));
  std::memset(static_cast<void*>(v), 0, sizeof(LogVehicle));
  v->curTonnage = float(s[0]) / 10.0f;
  v->name = ivbCopy(kIvbText[s[1]]);
  v->nameIndex = s[2];
  v->armorTonnage = s[3] == INT32_MIN ? std::nanf("") : float(s[3]) / 10.0f;
  v->cost = s[4];
  v->assigned = s[5];
  v->required = s[6];
  v->maxMoveSpeed = uint8_t(s[7]);
  v->repairBlock = s[8] < 0 ? nullptr : ivBlocks[size_t(s[8])];
  for (int32_t i = 0; i < 5; ++i) {
    v->internalStructure[i] = uint8_t(s[10 + i]);
    v->maxArmor[i] = uint8_t(s[15 + i]);
    v->curArmor[i] = uint8_t(s[20 + i]);
  }
  l17Vehicles.push_back(v);
  v->block = newVehicleInventoryBlock(v);
  ivBlocks.push_back(v->block);
  LogVehicleList& l = ivVehicles[s[9]];
  if (l.head == nullptr) {
    l.head = v;
  } else {
    LogVehicle* t = l.head;
    while (t->next != nullptr) t = t->next;
    t->next = v;
  }
  ++l.count;
  return int32_t(ivBlocks.size() - 1);
}

// An item of the player's inventory: s = master id, count, icon, position, list index.
PROBE int32_t probe_l17_item(const int32_t* s) {
  auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
  std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
  item->masterId = uint8_t(s[0]);
  item->count = s[1];
  item->field30 = s[2];
  item->field04 = MasterComponentList[s[0]].masterID;
  item->field08 = s[4];
  auto* block = new CompInventoryBlock;
  item->inventory = block;
  block->init(item);
  block->index = s[3];
  block->listIndex = s[4];
  l17Items.push_back(item);
  ivBlocks.push_back(block);
  if (ivInventory.head == nullptr) {
    ivInventory.head = item;
  } else {
    LogInventoryItem* t = ivInventory.head;
    while (t->next != nullptr) t = t->next;
    t->next = item;
  }
  ++ivInventory.count;
  return int32_t(ivBlocks.size() - 1);
}

// kind 2 vehicle block, 3 comp block.
PROBE void probe_l17_event(int32_t id, int32_t kind, int32_t type, int32_t x, int32_t y, int32_t key) {
  aEvent e;
  e.type = type;
  e.x = x;
  e.y = y;
  e.key = uint8_t(key);
  if (kind == 2)
    static_cast<VehicleInventoryBlock*>(ivBlocks[size_t(id)])->handleEvent(&e);
  else
    static_cast<CompInventoryBlock*>(ivBlocks[size_t(id)])->handleEvent(&e);
}

PROBE void probe_l17_sell(int32_t which, int32_t sold, int32_t index, int32_t price, int32_t count) {
  static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price = price;
  if (which == 0) {
    invBlockDrag.globalVehicle = l17Vehicles[size_t(index)];
    VehicleSellCallback(sold, 0);
  } else {
    invBlockDrag.globalComp = l17Items[size_t(index)];
    CompSellCallback(sold, count);
  }
}

PROBE void probe_l17_fill(int32_t vehicleCount) { (void)vehicleCount; }

// The globals and the lists' fields.
PROBE int32_t probe_l17_dump(int32_t* out) {
  const InvBlockDrag& d = invBlockDrag;
  int32_t n = 0;
  for (int32_t v : {d.vehicleDragging, d.vehicleX, d.vehicleY, d.vehicleSelling, d.compDragging, d.compSelling, d.compX, d.compY})
    out[n++] = v;
  out[n++] = l17VehicleId(d.globalVehicle);
  for (int32_t i = 0; i < 12; ++i) {
    out[n++] = logFields.deployedMech[i][0];
    out[n++] = logFields.deployedMech[i][1];
  }
  auto aliveVehicle = [](const LogVehicle* v) {
    for (const LogVehicleList& l : ivVehicles)
      for (const LogVehicle* x = l.head; x != nullptr; x = x->next)
        if (x == v) return true;
    return false;
  };
  for (LogVehicle* v : l17Vehicles) {
    if (!aliveVehicle(v)) {
      out[n++] = -2;
      continue;
    }
    out[n++] = v->assigned;
    out[n++] = v->deployed;
  }
  for (LogVehicleList& l : ivVehicles) out[n++] = l.count;
  for (LogMech* m : ivbMechs) {
    bool alive = false;
    for (const LogMechList& l : ivMechs)
      for (const LogMech* x = l.head; x != nullptr; x = x->next)
        if (x == m) alive = true;
    if (!alive) {
      out[n++] = -2;
      continue;
    }
    out[n++] = l17Bits(m->weight);
    out[n++] = l17Bits(m->weaponTonnage);
    out[n++] = m->br;
    out[n++] = m->deployed;
    out[n++] = m->inventory->count;
    for (LogInventoryItem* item = m->inventory->head; item != nullptr; item = item->next) {
      out[n++] = item->masterId;
      out[n++] = item->count;
      for (LogInventoryStat* s = item->stats; s != nullptr; s = s->next) {
        out[n++] = s->id;
        out[n++] = s->hit;
        out[n++] = s->field10;
        out[n++] = s->field0c;
        out[n++] = s->field0e;
      }
      out[n++] = -1;
    }
  }
  out[n++] = ivInventory.count;
  for (LogInventoryItem* item = ivInventory.head; item != nullptr; item = item->next) {
    out[n++] = item->count;
    CompInventoryBlock* b = item->inventory;
    out[n++] = b->index;
    out[n++] = b->listIndex;
    out[n++] = b->disabled;
    out[n++] = l17Bits(b->tonnage);
    for (int32_t i = 0; i < 0x30; ++i) out[n++] = uint8_t(b->label[i]);
  }
  for (LogVehicle* v : l17Vehicles) {
    if (!aliveVehicle(v)) continue;
    auto* b = static_cast<VehicleInventoryBlock*>(v->block);
    for (const char* s : {b->weightText, b->speedText}) {
      if (s == nullptr) {
        out[n++] = -1;
        continue;
      }
      for (int32_t i = 0; i < 16; ++i) {
        out[n++] = uint8_t(s[i]);
        if (s[i] == 0) break;
      }
    }
  }
  return n;
}

// ---- MC1-250: MechRepairBlock (logistics/mrblock.cpp) ----
namespace {
std::vector<MechRepairBlock*> l19Blocks;
std::vector<lPort*> l19Dests;
int32_t l19Slider[3];
uint32_t l19Bits(float f) {
  uint32_t v;
  std::memcpy(&v, &f, sizeof v);
  return v;
}
}  // namespace

PROBE void probe_l19_setup() {
  logInvScreenHooks.mechRepairDraw = nullptr;
  briefingBoxHooks.mechDrawBackground = nullptr;
  invBlockHooks.drawBR = nullptr;
  logMechHooks.newRepairBlock = nullptr;
  mechRepairHooks.setEngineSlider = [](MechRepairBlock* b, int32_t v) {
    ivbLog({61, v});
    b->field578 = l19Slider[0];
  };
  mechRepairHooks.setArmorSlider = [](MechRepairBlock* b, int32_t v) {
    ivbLog({62, v});
    b->field508 = l19Slider[1];
  };
  mechRepairHooks.setInternalSlider = [](MechRepairBlock* b, int32_t v) {
    ivbLog({63, v});
    b->field540 = l19Slider[2];
  };
  invBlockHooks.setInventory = [](void* block, ScrollPane* pane) {
    ivbLog({50, blockId(static_cast<aObject*>(block)), int32_t(pane != nullptr)});
  };
}

PROBE void probe_l19_world() {
  l19Blocks.clear();
  l19Dests.clear();
}

// slot: the logistics' port at P10e8 .. P1154 (loggen.h)
PROBE void probe_l19_port(int32_t slot, int32_t w, int32_t h, const uint8_t* pixels) {
  auto* port = new lPort;
  port->init(w, h, -1);
  std::memcpy(port->bitmap()->buffer, pixels, size_t(w) * size_t(h));
  logFields.unnamedPorts[slot] = port;
}

// 5 tables of 256 for the internal structure, then 5 for the armor.
PROBE void probe_l19_lookaside(const uint8_t* bytes) {
  std::memcpy(logFields.lookasideInternal, bytes, sizeof logFields.lookasideInternal);
  std::memcpy(logFields.lookasideArmor, bytes + sizeof logFields.lookasideInternal, sizeof logFields.lookasideArmor);
}

PROBE void probe_l19_mech(int32_t i, const uint8_t* part, int32_t nameVariant, int32_t pilot, int32_t warrior, int32_t br,
                          int32_t modifier, int32_t nameIndex, int32_t assigned) {
  LogMech* m = ivbMechs[size_t(i)];
  std::memcpy(m->part, part, sizeof m->part);
  m->nameVariant = nameVariant;
  m->pilot = pilot;
  m->warrior = warrior != 0 ? reinterpret_cast<LogWarrior*>(ivbWarriors.empty() ? nullptr : ivbWarriors[0]) : nullptr;
  m->br = br;
  m->pilotModifier = modifier;
  m->nameIndex = nameIndex;
  m->assigned = assigned;
}

PROBE void probe_l19_part(int32_t i, int32_t offset, int32_t value) { ivbMechs[size_t(i)]->part[offset - 0xc8] = uint8_t(value); }

// An item of a mech's inventory (the list is kept by the caller from the highest id down).
PROBE void probe_l19_item(int32_t mech, int32_t masterId, int32_t count, int32_t stats, const uint8_t* hits, const uint8_t* ids) {
  LogMech* m = ivbMechs[size_t(mech)];
  auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
  std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
  item->masterId = uint8_t(masterId);
  item->count = count;
  LogInventoryStat** at = &item->stats;
  for (int32_t k = 0; k < stats; ++k) {
    auto* stat = static_cast<LogInventoryStat*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryStat), 0x1c));
    std::memset(static_cast<void*>(stat), 0, sizeof(LogInventoryStat));
    stat->id = ids[k];
    stat->hit = hits[k];
    *at = stat;
    at = &stat->next;
  }
  LogInventoryItem** tail = &m->inventory->head;
  while (*tail != nullptr) tail = &(*tail)->next;
  *tail = item;
  ++m->inventory->count;
}

PROBE void probe_l19_slider(int32_t engine, int32_t armor, int32_t internal) {
  l19Slider[0] = engine;
  l19Slider[1] = armor;
  l19Slider[2] = internal;
}

PROBE int32_t probe_l19_block(int32_t mech, int32_t row) {
  auto* block = new MechRepairBlock;
  block->init(ivbMechs[size_t(mech)]);
  block->row = row;
  ivbMechs[size_t(mech)]->repairBlock = block;
  ivBlocks.push_back(block);
  l19Blocks.push_back(block);
  return int32_t(ivBlocks.size() - 1);
}

// The sliders' own numbers (+0x508, +0x53c, +0x540, +0x574, +0x578, +0x57c).
PROBE void probe_l19_numbers(int32_t block, int32_t a, int32_t b, int32_t c, int32_t d, int32_t e, int32_t f) {
  auto* x = static_cast<MechRepairBlock*>(ivBlocks[size_t(block)]);
  x->field508 = a;
  x->field53c = b;
  x->field540 = c;
  x->field574 = d;
  x->field578 = e;
  x->field57c = f;
}

PROBE void probe_l19_hit(int32_t mech, int32_t item, int32_t stat, int32_t hit) {
  LogInventoryItem* it = ivbMechs[size_t(mech)]->inventory->head;
  for (; item > 0; --item) it = it->next;
  LogInventoryStat* st = it->stats;
  for (; stat > 0; --stat) st = st->next;
  st->hit = uint8_t(hit);
}

PROBE int32_t probe_l19_dest(int32_t w, int32_t h, const uint8_t* pixels) {
  auto* port = new lPort;
  port->init(w, h, -1);
  std::memcpy(port->bitmap()->buffer, pixels, size_t(w) * size_t(h));
  l19Dests.push_back(port);
  return int32_t(l19Dests.size() - 1);
}

PROBE int32_t probe_l19_dest_read(int32_t i, uint8_t* out, int32_t room) {
  lPort* port = l19Dests[size_t(i)];
  const int32_t n = port->width() * port->height();
  if (n > room) return -n;
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}

PROBE int32_t probe_l19_pane_read(uint8_t* out, int32_t room) {
  lPort* port = ivPanes[1]->fullPort;
  const int32_t n = port->width() * port->height();
  if (n > room) return -n;
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}

// op: 0 drawBackground(row), 1 drawButtons, 2 drawDamageDiagram, 3 drawBR, 4 drawArmorSlider, 5 drawInternalSlider,
// 6 drawEngineSlider, 7 drawInventory, 8 drawSlider(row = which); dest -1: no port.
PROBE void probe_l19_call(int32_t op, int32_t block, int32_t row, int32_t dest) {
  auto* b = static_cast<MechRepairBlock*>(ivBlocks[size_t(block)]);
  lPort* port = dest < 0 ? nullptr : l19Dests[size_t(dest)];
  switch (op) {
    case 0: b->drawBackground(row, port); break;
    case 1: b->drawButtons(port); break;
    case 2: b->drawDamageDiagram(port); break;
    case 3: b->drawBR(port); break;
    case 4: b->drawArmorSlider(port); break;
    case 5: b->drawInternalSlider(port); break;
    case 6: b->drawEngineSlider(port); break;
    case 7: b->drawInventory(port); break;
    default: b->drawSlider(port, row); break;
  }
}

PROBE void probe_l19_refit(int32_t block) {
  globalMechPurchaseBlock = static_cast<MechRepairBlock*>(ivBlocks[size_t(block)]);
  RefitItemCallback();
}

// Each block's numbers, then each mech's weights, battle value and inventory.
PROBE int32_t probe_l19_dump(int32_t* out) {
  int32_t n = 0;
  for (MechRepairBlock* b : l19Blocks) {
    out[n++] = b->row;
    out[n++] = ivbMechId(b->mech);
    out[n++] = b->nameIndex;
    for (int32_t v : {0, b->smallCount, 0, b->mediumCount, 0, b->longCount, 0, b->otherCount, 0, b->hitCount, int32_t(b->bodyPort != nullptr)}) out[n++] = v;
    out[n++] = b->field4f8;
    out[n++] = b->spare != nullptr;
    out[n++] = b->pane != nullptr;
    out[n++] = b->lportValue != nullptr;
    out[n++] = b->refit;
    out[n++] = b->hurt;
    out[n++] = b->field508;
    out[n++] = int32_t(l19Bits(b->armorScale));
    for (int32_t v : b->armorCur) out[n++] = v;
    out[n++] = b->field53c;
    out[n++] = b->field540;
    out[n++] = int32_t(l19Bits(b->internalScale));
    for (int32_t v : b->internalCur) out[n++] = v;
    out[n++] = b->field574;
    out[n++] = b->field578;
    out[n++] = b->field57c;
    int32_t engineId = -1, engineHit = -1;
    for (const LogInventoryItem* item = b->mech->inventory->head; item != nullptr && b->engineStats != nullptr; item = item->next)
      for (const LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next)
        if (stat == b->engineStats) engineId = stat->id, engineHit = stat->hit;
    out[n++] = b->engineStats != nullptr ? 1 : 0;
    out[n++] = engineId;
    out[n++] = engineHit;
  }
  for (LogMech* m : ivbMechs) {
    out[n++] = int32_t(l19Bits(m->weight));
    out[n++] = int32_t(l19Bits(m->weaponTonnage));
    out[n++] = m->br;
    out[n++] = m->inventory->count;
    for (const LogInventoryItem* item = m->inventory->head; item != nullptr; item = item->next) {
      out[n++] = item->masterId;
      out[n++] = item->count;
      for (const LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
        out[n++] = stat->id;
        out[n++] = stat->hit;
      }
      out[n++] = -1;
    }
    out[n++] = -3;
  }
  return n;
}

// ---- MC1-251: MechRepairBlock, part 2 (the bars, the pilot and weapon lists, repairs, the item drag icon) ----
namespace {
struct SpyObject : aObject {
  void removeChild(aObject*) override { ivbLog({71}); }
  void ShowGUIWindow(int32_t show) override { ivbLog({72, show}); }
};
BriefingScreen* l20Brief = nullptr;
int32_t l20MPlayer = 0;

int32_t l20Ordinal(const LogMech* m, const LogInventoryItem* item) {
  int32_t k = 0;
  for (const LogInventoryItem* at = m->inventory->head; at != nullptr; at = at->next, ++k)
    if (at == item) return k;
  return item == nullptr ? -1 : 99;
}

int32_t** l20List(MechRepairBlock* b, int32_t which, int32_t*& count) {
  static int32_t* none = nullptr;
  switch (which) {
    case 0: count = &b->smallCount; return &b->smallWeapons;
    case 1: count = &b->mediumCount; return &b->mediumWeapons;
    case 2: count = &b->longCount; return &b->longWeapons;
    default: count = &b->otherCount; return &b->otherItems;
  }
  (void)none;
}
}  // namespace

PROBE void probe_l20_setup() {
  mechRepairHooks = MechRepairHooks();
  invBlockHooks.undeployMech = nullptr;
  invBlockHooks.setInventory = nullptr;
  briefingBoxHooks.setInventory = nullptr;
  logisticsHooks = LogisticsHooks();
  briefingHooks.sendRemoveForce = [](int32_t row, int32_t column) { ivbLog({70, row, column}); };
  events.MPlayer = nullptr;
  logGenHooks.playSample = [](uint32_t bite) {
    ivbLog({20, int32_t(bite)});
    return int32_t(0);
  };
}

// The briefing screen of the original's +0x4e0: only its port and the box it shows matter.
PROBE void probe_l20_brief(int32_t w, int32_t h) {
  l20Brief = new BriefingScreen;
  l20Brief->lObject::init(0, 0, w, h, nullptr, nullptr);
  VFX_pane_wipe(l20Brief->lport()->frame(), 0);
  l20Brief->shownBox = reinterpret_cast<BriefingBox*>(uintptr_t(0x5000));
  logFields.briefingScreen = l20Brief;
}

PROBE int32_t probe_l20_brief_read(uint8_t* out, int32_t room) {
  lPort* port = l20Brief->lport();
  const int32_t n = port->width() * port->height();
  if (n > room) return -n;
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}

// which: 0 the purchase screen, 1 the lab, 2 the briefing screen
PROBE void probe_l20_current(int32_t which) {
  logFields.currentScreen = which == 0 ? static_cast<aObject*>(ivPurchase) : which == 1 ? static_cast<aObject*>(ivLab) : l20Brief;
}

// The network game on or off; a mech's briefing box: 0 none, 1 the shown one, 2 another.
PROBE void probe_l20_mplayer(int32_t on) {
  l20MPlayer = on;
  events.MPlayer = on != 0 ? &l20MPlayer : nullptr;
}

PROBE void probe_l20_mechbox(int32_t mech, int32_t mark) {
  ivbMechs[size_t(mech)]->briefingBox = mark == 0 ? nullptr : reinterpret_cast<void*>(uintptr_t(mark == 1 ? 0x5000 : 0x1234));
}

// A mech's pilot: its index in the second warriors' list, which warrior it carries itself (-1 none), the +0x84 switch, the +0x78 deployed flag.
PROBE void probe_l20_pilot(int32_t mech, int32_t pilot, int32_t warrior, int32_t field84, int32_t deployed) {
  LogMech* m = ivbMechs[size_t(mech)];
  m->pilot = pilot;
  m->warrior = warrior < 0 ? nullptr : ivbWarriors[size_t(warrior)];
  m->field84 = field84;
  m->deployed = deployed;
}

PROBE void probe_l20_skills(int32_t warrior, const uint8_t* skills) { std::memcpy(ivbWarriors[size_t(warrior)]->skills, skills, 4); }

PROBE void probe_l20_deployed(int32_t slot, int32_t value) { logFields.deployedMech[slot][0] = value; }

PROBE void probe_l20_warrior(int32_t warrior, int32_t rank, float health) {
  ivbWarriors[size_t(warrior)]->rank = rank;
  ivbWarriors[size_t(warrior)]->health = health;
}

PROBE void probe_l20_free(int32_t mech, float tons) { ivbMechs[size_t(mech)]->freeTonnage = tons; }

// The mech's object in the briefing: a spy under a spy.
PROBE void probe_l20_spy(int32_t mech) {
  auto* parent = new SpyObject;
  auto* child = new SpyObject;
  child->parent = parent;
  ivbMechs[size_t(mech)]->field24c = child;
}

PROBE void probe_l20_list(int32_t block, int32_t which, const int32_t* values, int32_t n, const int32_t* flags) {
  auto* b = static_cast<MechRepairBlock*>(ivBlocks[size_t(block)]);
  int32_t* count;
  int32_t* list = *l20List(b, which, count);
  int32_t base = which == 1 ? b->smallCount : which == 2 ? b->smallCount + b->mediumCount : which == 3 ? b->smallCount + b->mediumCount + b->longCount : 0;
  for (int32_t k = 0; k < n; ++k) {
    list[k] = values[k];
    b->hitFlags[base + k] = flags[k];
  }
}

// op: 0 setBar, 1 setEngineSlider(a), 2 setArmorSlider(a), 3 setInternalSlider(a), 4 clearPilot, 5 setPilotStats, 6 setPilotHealth,
// 7 setMechStats, 8 setWeaponLists, 9 sortWeaponList(list a), 10 getInvItem(list a, index b), 11 getItemFromScrollPane(line a),
// 12 repairArmor(a), 13 repairInternal(a), 14 setInventory (a: 1 the block's own pane), 15 undeployMech, 16 draw, 17 DebugFunction1.
// dest -1: no port. Returns the words written to out.
PROBE int32_t probe_l20_call(int32_t op, int32_t block, int32_t a, int32_t b, int32_t dest, int32_t* out) {
  auto* r = static_cast<MechRepairBlock*>(ivBlocks[size_t(block)]);
  lPort* port = dest < 0 ? nullptr : l19Dests[size_t(dest)];
  int32_t n = 0;
  uint8_t order = 0;
  int32_t* count;
  switch (op) {
    case 0: r->setBar(port); break;
    case 1: r->setEngineSlider(a); break;
    case 2: r->setArmorSlider(a); break;
    case 3: r->setInternalSlider(a); break;
    case 4: r->clearPilot(); break;
    case 5: r->setPilotStats(port); break;
    case 6: r->setPilotHealth(port); break;
    case 7: r->setMechStats(port); break;
    case 8: r->setWeaponLists(); break;
    case 9: {
      int32_t* list = *l20List(r, a, count);
      r->sortWeaponList(list, *count);
      break;
    }
    case 10: {
      int32_t* list = *l20List(r, a, count);
      LogInventoryItem* item = r->getInvItem(list, b, &order);
      out[n++] = l20Ordinal(r->mech, item);
      out[n++] = order;
      break;
    }
    case 11: {
      LogInventoryItem* item = r->getItemFromScrollPane(r->pane, a, &order);
      out[n++] = l20Ordinal(r->mech, item);
      out[n++] = order;
      break;
    }
    case 12: r->repairArmor(a); break;
    case 13: r->repairInternal(a); break;
    case 14: r->setInventory(a != 0 ? r->pane : nullptr); break;
    case 15: r->undeployMech(); break;
    case 16: r->draw(); break;
    default: out[n++] = r->DebugFunction1(); break;
  }
  return n;
}

// Each block's weapon lists and hit marks, then each mech's parts, condition, flags and the slots of the deployed mechs.
PROBE int32_t probe_l20_dump(int32_t* out) {
  int32_t n = 0;
  for (MechRepairBlock* b : l19Blocks) {
    out[n++] = b->smallCount;
    out[n++] = b->mediumCount;
    out[n++] = b->longCount;
    out[n++] = b->otherCount;
    out[n++] = b->hitCount;
    out[n++] = int32_t(b->bodyPort != nullptr);
    out[n++] = b->smallWeapons != nullptr;
    out[n++] = b->mediumWeapons != nullptr;
    out[n++] = b->longWeapons != nullptr;
    out[n++] = b->otherItems != nullptr;
    out[n++] = b->hitFlags != nullptr;
    for (int32_t k = 0; k < b->smallCount; ++k) out[n++] = b->smallWeapons[k];
    for (int32_t k = 0; k < b->mediumCount; ++k) out[n++] = b->mediumWeapons[k];
    for (int32_t k = 0; k < b->longCount; ++k) out[n++] = b->longWeapons[k];
    for (int32_t k = 0; k < b->otherCount; ++k) out[n++] = b->otherItems[k];
    for (int32_t k = 0; k < b->hitCount; ++k) out[n++] = b->hitFlags[k];
  }
  for (LogMech* m : ivbMechs) {
    for (uint8_t v : m->part) out[n++] = v;
    out[n++] = int32_t(l19Bits(m->condition));
    out[n++] = m->deployed;
  }
  for (int32_t k = 0; k < 12; ++k) out[n++] = logFields.deployedMech[k][0];
  return n;
}

// SMUTI picks its fonts from the table of colors and sizes: all of them the green font here.
PROBE void probe_l20_fonts() {
  aFont* base = guiFonts.yellowDropFont;
  aFont** slots = &guiFonts.systemFont;
  for (int32_t k = 0; k < 27; ++k)
    if (slots[k] == nullptr) slots[k] = base;
  for (auto& row : guiFonts.fonts)
    for (aFont*& font : row) font = base;
}

// A stat's order number (the item's copies are kept in it).
PROBE void probe_l20_order(int32_t mech, int32_t item, int32_t stat, int32_t order) {
  LogInventoryItem* it = ivbMechs[size_t(mech)]->inventory->head;
  for (; item > 0; --item) it = it->next;
  LogInventoryStat* st = it->stats;
  for (; stat > 0; --stat) st = st->next;
  st->field14 = uint32_t(order);
}

// setUpItemDragIcon for the mech's item (by its place in the list) and order, an event at (x, y); out: the index and the count it gives back.
PROBE int32_t probe_l20_drag(int32_t block, int32_t item, int32_t order, int32_t x, int32_t y, int32_t* out) {
  auto* r = static_cast<MechRepairBlock*>(ivBlocks[size_t(block)]);
  LogInventoryItem* it = r->mech->inventory->head;
  for (; item > 0; --item) it = it->next;
  aEvent e;
  e.x = x;
  e.y = y;
  int32_t index = 0, count = 0;
  r->setUpItemDragIcon(it, uint8_t(order), &e, &index, &count);
  out[0] = index;
  out[1] = count;
  return 2;
}

PROBE int32_t probe_l20_icon_read(uint8_t* out, int32_t room) {
  if (logFields.dragIcon == nullptr) return 0;
  lPort* port = logFields.dragIcon->lport();
  const int32_t n = port->width() * port->height();
  if (n > room) return -n;
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}

// A stat added to the end of an item's copies.
PROBE void probe_l20_addstat(int32_t mech, int32_t item, int32_t id, int32_t hit) {
  LogInventoryItem* it = ivbMechs[size_t(mech)]->inventory->head;
  for (; item > 0; --item) it = it->next;
  auto* stat = static_cast<LogInventoryStat*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryStat), 0x1c));
  std::memset(static_cast<void*>(stat), 0, sizeof(LogInventoryStat));
  stat->id = uint8_t(id);
  stat->hit = uint8_t(hit);
  LogInventoryStat** at = &it->stats;
  while (*at != nullptr) at = &(*at)->next;
  *at = stat;
}

// The pixels of the block's own pane (what setInventory draws the lists on).
PROBE int32_t probe_l20_pane_read(int32_t block, uint8_t* out, int32_t room) {
  lPort* port = static_cast<MechRepairBlock*>(ivBlocks[size_t(block)])->pane->fullPort;
  const int32_t n = port->width() * port->height();
  if (n > room) return -n;
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}

// L22 (docs/logistics.md): VehicleRepairBlock and RepairScreen's lists and selection, on the L19 world: its vehicles get a real
// repair block and an inventory of their own.
namespace {
std::vector<VehicleRepairBlock*> rvBlocks;
RepairScreen* rvLab() { return static_cast<RepairScreen*>(logFields.labScreen); }
int32_t rvMechId(const LogMech* m) {
  for (size_t i = 0; i < ivbMechs.size(); ++i)
    if (ivbMechs[i] == m) return int32_t(i);
  return m == nullptr ? -1 : 99;
}
int32_t rvVehicleId(const LogVehicle* v) {
  for (size_t i = 0; i < l17Vehicles.size(); ++i)
    if (l17Vehicles[i] == v) return int32_t(i);
  return v == nullptr ? -1 : 99;
}
int32_t rvPilotId(const LogWarrior* w) {
  for (size_t i = 0; i < ivbWarriors.size(); ++i)
    if (ivbWarriors[i] == w) return int32_t(i);
  return w == nullptr ? -1 : 99;
}
}  // namespace

PROBE void probe_rv_setup() {
  probe_l19_setup();
  logVehicleHooks.newRepairBlock = nullptr;
  briefingBoxHooks.vehicleDrawBackground = nullptr;
  logInvScreenHooks.vehicleRepairDraw = nullptr;
  logScreenHooks.drawRepairBackground = logDrawRepairBackground;
  logScreenHooks.selectMech = logSelectMech;
  logScreenHooks.selectVehicle = logSelectVehicle;
  rvBlocks.clear();
}

// A vehicle gets its repair block, its inventory list and its figures.
PROBE int32_t probe_rv_vehicle(int32_t v, int32_t row, int32_t nameIndex, int32_t speed, const uint8_t* armor) {
  LogVehicle* vehicle = l17Vehicles[size_t(v)];
  vehicle->nameIndex = nameIndex;
  vehicle->maxMoveSpeed = uint8_t(speed);
  for (int32_t i = 0; i < 5; ++i) {
    vehicle->maxArmor[i] = armor[i];
    vehicle->curArmor[i] = armor[5 + i];
  }
  if (vehicle->inventory == nullptr) vehicle->inventory = new InventoryList;
  auto* block = new VehicleRepairBlock;
  block->init(vehicle);
  block->row = row;
  vehicle->repairBlock = block;
  rvBlocks.push_back(block);
  return int32_t(rvBlocks.size() - 1);
}

PROBE void probe_rv_shapes() {
  for (int32_t i = 0; i < 24; ++i) logFields.shapes570[i] = logFields.shapes510[i];
}

PROBE void probe_rv_item(int32_t v, int32_t masterId, int32_t count, int32_t stats, const uint8_t* hits, const uint8_t* ids) {
  LogVehicle* vehicle = l17Vehicles[size_t(v)];
  if (vehicle->inventory == nullptr) vehicle->inventory = new InventoryList;
  auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
  std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
  item->masterId = uint8_t(masterId);
  item->count = count;
  LogInventoryStat** at = &item->stats;
  for (int32_t k = 0; k < stats; ++k) {
    auto* stat = static_cast<LogInventoryStat*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryStat), 0x1c));
    std::memset(static_cast<void*>(stat), 0, sizeof(LogInventoryStat));
    stat->id = ids[k];
    stat->hit = hits[k];
    *at = stat;
    at = &stat->next;
  }
  LogInventoryItem** tail = &vehicle->inventory->head;
  while (*tail != nullptr) tail = &(*tail)->next;
  *tail = item;
  ++vehicle->inventory->count;
}

PROBE void probe_rv_armor(int32_t v, int32_t side, int32_t value, int32_t maximum) {
  l17Vehicles[size_t(v)]->curArmor[side] = uint8_t(value);
  l17Vehicles[size_t(v)]->maxArmor[side] = uint8_t(maximum);
}

PROBE void probe_rv_hit(int32_t v, int32_t item, int32_t stat, int32_t hit) {
  LogInventoryItem* it = l17Vehicles[size_t(v)]->inventory->head;
  for (int32_t i = 0; i < item; ++i) it = it->next;
  LogInventoryStat* st = it->stats;
  for (int32_t i = 0; i < stat; ++i) st = st->next;
  st->hit = uint8_t(hit);
}

// op: 0 drawBackground(a = row, dest), 1 drawDamageDiagram(dest), 2 setBar(dest, x = a), 3 selectVehicle(a, -1 none), 4 selectMech(a),
// 5 addVehicleToList(v), 6 removeVehicleFromList(v), 7 addMechToList(a), 8 removeMechFromList(a)
PROBE void probe_rv_call(int32_t op, int32_t v, int32_t a, int32_t dest) {
  lPort* port = dest < 0 ? nullptr : l19Dests[size_t(dest)];
  VehicleRepairBlock* block = v >= 0 ? static_cast<VehicleRepairBlock*>(l17Vehicles[size_t(v)]->repairBlock) : nullptr;
  switch (op) {
    case 0: block->drawBackground(a, port); break;
    case 1: block->drawDamageDiagram(port); break;
    case 2: block->setBar(port, a); break;
    case 3: rvLab()->selectVehicle(a < 0 ? nullptr : l17Vehicles[size_t(a)]); break;
    case 4: rvLab()->selectMech(a < 0 ? nullptr : ivbMechs[size_t(a)]); break;
    case 5: rvLab()->addVehicleToList(l17Vehicles[size_t(v)]); break;
    case 6: rvLab()->removeVehicleFromList(l17Vehicles[size_t(v)]); break;
    case 7: rvLab()->addMechToList(ivbMechs[size_t(a)]); break;
    default: rvLab()->removeMechFromList(ivbMechs[size_t(a)]); break;
  }
}

// Row, place and depth of every block, the selection, the pane's port, and every vehicle's inventory.
PROBE int32_t probe_rv_dump(int32_t* out) {
  int32_t n = 0;
  for (LogMech* m : ivbMechs) {
    auto* b = static_cast<MechRepairBlock*>(m->repairBlock);
    for (int32_t v : {b->row, b->xValue, b->yValue, b->depth(), b->showing}) out[n++] = v;
  }
  for (LogVehicle* vehicle : l17Vehicles) {
    auto* b = static_cast<VehicleRepairBlock*>(vehicle->repairBlock);
    for (int32_t v : {b->row, b->xValue, b->yValue, b->depth(), b->showing, rvVehicleId(b->vehicle)}) out[n++] = v;
    out[n++] = b->lportValue != nullptr;
    out[n++] = vehicle->inventory->count;
    for (const LogInventoryItem* item = vehicle->inventory->head; item != nullptr; item = item->next) {
      out[n++] = item->masterId;
      out[n++] = item->count;
      for (const LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) out[n++] = stat->hit;
      out[n++] = -1;
    }
  }
  for (int32_t v : {repairBlockDrag.dragging, repairBlockDrag.x, repairBlockDrag.y, repairBlockDrag.selling, repairBlockDrag.grabbed})
    out[n++] = v;
  out[n++] = rvPilotId(repairBlockDrag.pilot);
  for (int32_t k = 0; k < 12; ++k) out[n++] = logFields.deployedMech[k][1];
  out[n++] = logFields.vehiclesB != nullptr ? logFields.vehiclesB->count : -1;
  for (LogVehicle* vehicle : l17Vehicles) {
    out[n++] = vehicle->assigned;
    out[n++] = vehicle->deployed;
  }
  for (LogWarrior* w : ivbWarriors) out[n++] = w->assigned;
  const RepairScreen* lab = rvLab();
  out[n++] = rvMechId(lab->selectedMech);
  out[n++] = rvVehicleId(lab->selectedVehicle);
  lPort* shown = nullptr;
  rvLab()->pane->getDisplayPort(shown);
  out[n++] = shown != nullptr ? shown->width() : -1;
  out[n++] = shown != nullptr ? shown->height() : -1;
  out[n++] = rvLab()->pane->getScrollOffset();
  return n;
}

// Events for a vehicle's block, the drag's globals, the pilot being dragged, the brief slots, and the block's place on the screen.
PROBE void probe_rv_event(int32_t v, int32_t type, int32_t x, int32_t y, int32_t key) {
  aEvent e;
  e.type = type;
  e.x = x;
  e.y = y;
  e.key = uint8_t(key);
  static_cast<VehicleRepairBlock*>(l17Vehicles[size_t(v)]->repairBlock)->handleEvent(&e);
}
PROBE void probe_rv_drag(int32_t what, int32_t value) {
  switch (what) {
    case 0: repairBlockDrag.pilot = value < 0 ? nullptr : ivbWarriors[size_t(value)]; break;
    case 1: logFields.deployedMech[value >> 8][1] = int8_t(value & 0xff); break;
    default: break;
  }
}
PROBE void probe_rv_rect(int32_t v, int32_t* out) {
  auto* block = static_cast<VehicleRepairBlock*>(l17Vehicles[size_t(v)]->repairBlock);
  out[0] = block->globalX();
  out[1] = block->globalY();
  out[2] = block->width();
  out[3] = block->height();
}

// L21: MechRepairBlock::handleEvent. The calls into the dialogs, RepairScreen and UpdateDisplay are logged as the original's stand-ins log them.
PROBE void probe_l21_setup() {
  mechRepairHooks.dialog = [](int32_t what, int32_t a, const char* text) {
    switch (what) {
      case 1: ivbLog({81, ivbSum(text)}); break;
      case 2:
      case 8: ivbLog({36, a, 0, 0, -1, -1, -1}); break;
      case 4:
        ivbLog({38, 1});
        ivbLog({38, 2});
        ivbLog({82});
        break;
      case 5:
        ivbLog({38, 1});
        ivbLog({38, 2});
        break;
      case 6:
      case 11: ivbLog({39, 0, 0, 0, -1, -1, -1}); break;
      case 7: ivbLog({35, 0, 0, 0, ivbSum(text), -1, -1}); break;
      case 10:
        ivbLog({38, 1});
        ivbLog({38, 2});
        ivbLog({38, 3});
        break;
      default: break;
    }
  };
  mechRepairHooks.removeMechFromList = [](LogInvScreen*, LogMech* m) { ivbLog({47, ivbMechId(m)}); };
  logGenHooks.updateDisplay = []() {
    ivbLog({48});
    return int32_t(0);
  };
}

PROBE void probe_l21_reset(int32_t points) {
  mechRepairDrag = MechRepairDrag();
  objectDrag = ObjectDrag();
  ResourcePoints = points;
  globalMechPurchaseBlock = nullptr;
}

PROBE void probe_l21_desc(const char* path, const char* desc) {
  std::strcpy(objectPath, path);
  std::strcpy(objectDesc, desc);
}

PROBE void probe_l21_costs(int32_t armor, int32_t internal, int32_t engine) {
  logFields.armorCost = armor;
  logFields.internalCost = internal;
  logFields.engineCost = engine;
}

PROBE void probe_l21_points(int32_t points) { ResourcePoints = points; }

// the blocks' parent: an object at 0,0 with no children (on 0: none)
PROBE void probe_l21_parent(int32_t block, int32_t on) {
  static aObject* parent = new aObject;
  ivBlocks[size_t(block)]->parent = on != 0 ? parent : nullptr;
}

// the mech's box: 0 none, 1 no parent
PROBE void probe_l21_box(int32_t mech, int32_t mode) {
  LogMech* m = ivbMechs[size_t(mech)];
  if (mode == 0) m->field24c = nullptr;
  else static_cast<aObject*>(m->field24c)->parent = nullptr;
}

PROBE void probe_l21_mechdesc(int32_t mech, int32_t index) {
  ivbMechs[size_t(mech)]->descIndex = index;
  ivbMechs[size_t(mech)]->loadDescription(0);
}

PROBE void probe_l21_lasty(int32_t value) { objectDrag.lastY = value; }

PROBE void probe_l21_engine_min(int32_t block, int32_t value) { static_cast<MechRepairBlock*>(ivBlocks[size_t(block)])->field57c = value; }

PROBE void probe_l21_event(int32_t block, int32_t type, int32_t x, int32_t y, int32_t key) {
  aEvent event;
  event.type = type;
  event.key = uint8_t(key);
  event.x = x;
  event.y = y;
  static_cast<MechRepairBlock*>(ivBlocks[size_t(block)])->handleEvent(&event);
}

PROBE int32_t probe_l21_dump(int32_t* out) {
  const MechRepairDrag& d = mechRepairDrag;
  int32_t n = 0;
  for (int32_t v : {d.dragging, d.iconX, d.iconY, d.pressed, d.mechDrag, d.itemDrag, d.sliderDrag, d.selected, d.refitDown, d.itemHit,
                    d.itemIndex, int32_t(d.order), int32_t(d.masterId), objectDrag.lastX, objectDrag.lastY, ResourcePoints})
    out[n++] = v;
  out[n++] = application->grabbedObject() == nullptr ? 0 : 1;
  out[n++] = logFields.dragIcon == nullptr ? 0 : 1;
  out[n++] = logFields.dragIcon == nullptr ? 0 : logFields.dragIcon->xValue;
  out[n++] = logFields.dragIcon == nullptr ? 0 : logFields.dragIcon->yValue;
  out[n++] = globalMechPurchaseBlock == nullptr ? -1 : blockId(globalMechPurchaseBlock);
  for (const LogMech* m : ivbMechs) {
    std::memcpy(&out[n++], &m->weight, 4);
    std::memcpy(&out[n++], &m->weaponTonnage, 4);
    out[n++] = m->br;
    out[n++] = m->assigned;
    out[n++] = m->pilot;
    out[n++] = m->warrior == nullptr ? 0 : m->warrior->assigned;
    out[n++] = m->status;
  }
  return n;
}

PROBE int32_t probe_l21_ticker(char* out) {
  std::strcpy(out, logFields.ticker->text);
  return int32_t(std::strlen(out));
}

// L23: the mech purchase blocks (tests/differential/test_logistics_purblock.py, MC1-254).
#include "logistics/purchase.h"
namespace {
std::vector<PurMechNode*> pbNodes;
LogInvScreen* pbScreen() { return static_cast<LogInvScreen*>(logFields.purchaseScreen); }
MechPurchaseBlock* pbBlock(int32_t n) { return static_cast<MechPurchaseBlock*>(pbNodes[size_t(n)]->block); }
}  // namespace

PROBE void probe_pb_info(int32_t w, int32_t h, const uint8_t* pixels) {
  auto* port = new lPort;
  port->init(w, h, -1);
  std::memcpy(port->bitmap()->buffer, pixels, size_t(w) * size_t(h));
  pbScreen()->infoPort[0] = port;
  pbNodes.clear();
  mechPurchaseDrag = MechPurchaseDrag();
  purchaseBlockHooks.checkMaxUnits = nullptr;
  purchaseBlockHooks.mechPurchaseCallback = nullptr;
}

PROBE void probe_pb_variant(int32_t n, int32_t k, int32_t tonnageBits, int32_t nameIndex, int32_t cost, int32_t speed,
                            int32_t armorBits, const uint8_t* internal, int32_t stock, int32_t br, int32_t descIndex,
                            const char* desc, const char* name) {
  while (int32_t(pbNodes.size()) <= n) pbNodes.push_back(new PurMechNode{});
  auto* d = static_cast<PurMechData*>(heapObjectNew(logisticsHeap, sizeof(PurMechData), 0x148));
  std::memset(static_cast<void*>(d), 0, sizeof(PurMechData));
  std::memcpy(&d->tonnage, &tonnageBits, 4);
  std::memcpy(&d->armorTonnage, &armorBits, 4);
  d->nameIndex = nameIndex, d->cost = cost, d->maxRunSpeed = uint8_t(speed), d->stock = stock, d->battleValue = br;
  d->descIndex = descIndex;
  std::memcpy(d->internal, internal, 8);
  std::strncpy(d->name, name, 0x28);
  d->inventory = static_cast<InventoryList*>(heapObjectNew(logisticsHeap, sizeof(InventoryList), 0xc));
  std::memset(static_cast<void*>(d->inventory), 0, sizeof(InventoryList));
  if (desc[0] != 0) {
    d->description = static_cast<char*>(logisticsHeap->malloc(uint32_t(std::strlen(desc) + 1)));
    std::strcpy(d->description, desc);
  }
  pbNodes[size_t(n)]->variant[k] = d;
}

PROBE void probe_pb_item(int32_t n, int32_t k, int32_t masterId, int32_t count, const char* name) {
  PurMechData* d = pbNodes[size_t(n)]->variant[k];
  auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
  std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
  item->masterId = uint8_t(masterId);
  item->count = count;
  std::strncpy(item->name, name, 0x1c);
  LogInventoryItem** tail = &d->inventory->head;
  while (*tail != nullptr) tail = &(*tail)->next;
  *tail = item;
  ++d->inventory->count;
}

PROBE void probe_pb_block(int32_t n, int32_t state, int32_t row) {
  auto* block = new MechPurchaseBlock;
  pbNodes[size_t(n)]->block = block;
  block->state = state;
  block->row = row;
  block->init(pbNodes[size_t(n)]);
}

PROBE void probe_pb_draw(int32_t n, int32_t row) { pbBlock(n)->drawBackground(row); }

PROBE void probe_pb_event(int32_t n, int32_t type, int32_t x, int32_t y, int32_t key) {
  aEvent e;
  e.type = type;
  e.x = x;
  e.y = y;
  e.key = uint8_t(key);
  pbBlock(n)->handleEvent(&e);
}

// what: 0 the stock of variant k, 1 the block's state, 2 the drag's pressed flag
PROBE void probe_pb_set(int32_t n, int32_t k, int32_t what, int32_t value) {
  if (what == 0) pbNodes[size_t(n)]->variant[k]->stock = value;
  if (what == 1) pbBlock(n)->state = value;
}

PROBE void probe_pb_globals(int32_t dragging, int32_t pressed, int32_t resourcePoints) {
  mechPurchaseDrag.dragging = dragging;
  mechPurchaseDrag.pressed = pressed;
  ResourcePoints = resourcePoints;
}

PROBE int32_t probe_pb_dump(int32_t* out) {
  int32_t n = 0;
  for (PurMechNode* node : pbNodes) {
    auto* b = static_cast<MechPurchaseBlock*>(node->block);
    for (int32_t v : {b->row, b->state, b->nameIndex, b->xValue, b->yValue, int32_t(b->picture != nullptr), int32_t(b->mask != nullptr),
                      int32_t(b->weightClass != nullptr), int32_t(b->armorClass != nullptr), int32_t(b->speedClass != nullptr),
                      node->variant[0]->stock, node->variant[1]->stock, node->variant[2]->stock})
      out[n++] = v;
    for (const PurMechData* d : node->variant) out[n++] = d->description != nullptr;
  }
  for (int32_t v : {mechPurchaseDrag.dragging, mechPurchaseDrag.pressed, mechPurchaseDrag.x, mechPurchaseDrag.y, int32_t(ResourcePoints)})
    out[n++] = v;
  out[n++] = logFields.dragIcon != nullptr;
  if (logFields.dragIcon != nullptr) out[n++] = logFields.dragIcon->xValue, out[n++] = logFields.dragIcon->yValue;
  return n;
}

PROBE void probe_pb_rect(int32_t n, int32_t* out) {
  MechPurchaseBlock* b = pbBlock(n);
  out[0] = b->globalX(), out[1] = b->globalY(), out[2] = b->width(), out[3] = b->height();
}

// SMUTI's font table (10 colors by 3 sizes), all the green font
PROBE void probe_pb_fonts() {
  for (auto& row : guiFonts.fonts)
    for (aFont*& font : row) font = guiFonts.greenFont;
}

PROBE int32_t probe_pb_pane_read(uint8_t* out, int32_t room) {
  lPort* port = pbScreen()->pane->fullPort;
  const int32_t n = port->width() * port->height();
  if (n > room) return -n;
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}

// L24: the vehicle purchase blocks (tests/differential/test_logistics_purvblock.py, MC1-255).
namespace {
std::vector<PurVehicleNode*> pvbNodes;
std::vector<std::vector<uint8_t>> pvbTables;
sprites::TableHold pvbHolds[70];
VehiclePurchaseBlock* pvbBlock(int32_t n) { return static_cast<VehiclePurchaseBlock*>(pvbNodes[size_t(n)]->block); }
}  // namespace

PROBE void probe_pvb_info(int32_t w, int32_t h, const uint8_t* info, int32_t paneH, const uint8_t* pane) {
  auto* port = new lPort;
  port->init(w, h, -1);
  std::memcpy(port->bitmap()->buffer, info, size_t(w) * size_t(h));
  pbScreen()->infoPort[3] = port;
  auto* target = new lPort;
  target->init(w, paneH, -1);
  std::memcpy(target->bitmap()->buffer, pane, size_t(w) * size_t(paneH));
  pbScreen()->vehiclePort = target;
  pvbNodes.clear();
  vehiclePurchaseDrag = VehiclePurchaseDrag();
  purchaseBlockHooks.checkMaxUnits = nullptr;
  purchaseBlockHooks.vehiclePurchaseCallback = nullptr;
  pvbTables.assign(2 * 35, {});
  for (auto& hold : pvbHolds) hold.release();
}

// kind 0 the table at Logistics +0x570, 1 the one at +0x65c
PROBE void probe_pvb_shapes(int32_t kind, int32_t index, const uint8_t* data, int32_t size) {
  const size_t slot = size_t(kind * 35 + index);
  pvbHolds[slot].release();
  pvbTables[slot].assign(data, data + size);
  pvbHolds[slot].hold(pvbTables[slot].data(), pvbTables[slot].size());
  (kind == 0 ? logFields.shapes570 : logFields.vehicleShapes)[index] = pvbTables[slot].data();
}

PROBE void probe_pvb_lookaside(const uint8_t* table) { std::memcpy(logFields.lookasideInternal[0], table, 256); }

PROBE void probe_pvb_vehicle(int32_t n, int32_t tonnageBits, int32_t nameIndex, int32_t cost, int32_t speed, int32_t armorBits,
                             int32_t stock, const char* desc, const char* name) {
  while (int32_t(pvbNodes.size()) <= n) pvbNodes.push_back(new PurVehicleNode{});
  auto* d = new PurVehicleData;
  std::memset(static_cast<void*>(d), 0, sizeof(PurVehicleData));
  std::memcpy(&d->tonnage, &tonnageBits, 4);
  std::memcpy(&d->armorTonnage, &armorBits, 4);
  d->nameIndex = nameIndex, d->cost = cost, d->maxMoveSpeed = uint8_t(speed), d->stock = stock;
  d->name = static_cast<char*>(logisticsHeap->malloc(uint32_t(std::strlen(name) + 1)));
  std::strcpy(d->name, name);
  d->inventory = static_cast<InventoryList*>(heapObjectNew(logisticsHeap, sizeof(InventoryList), 0xc));
  std::memset(static_cast<void*>(d->inventory), 0, sizeof(InventoryList));
  if (desc[0] != 0) {
    d->description = static_cast<char*>(logisticsHeap->malloc(uint32_t(std::strlen(desc) + 1)));
    std::strcpy(d->description, desc);
  }
  pvbNodes[size_t(n)]->data = d;
}

PROBE void probe_pvb_item(int32_t n, int32_t masterId, int32_t count, const char* name) {
  PurVehicleData* d = pvbNodes[size_t(n)]->data;
  auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
  std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
  item->masterId = uint8_t(masterId);
  item->count = count;
  std::strncpy(item->name, name, 0x1c);
  LogInventoryItem** tail = &d->inventory->head;
  while (*tail != nullptr) tail = &(*tail)->next;
  *tail = item;
  ++d->inventory->count;
}

PROBE void probe_pvb_block(int32_t n, int32_t row) {
  auto* block = new VehiclePurchaseBlock;
  pvbNodes[size_t(n)]->block = block;
  block->row = row;
  block->init(pvbNodes[size_t(n)]);
}

PROBE void probe_pvb_draw(int32_t n, int32_t row) { pvbBlock(n)->drawBackground(row); }

PROBE void probe_pvb_event(int32_t n, int32_t type, int32_t x, int32_t y, int32_t key) {
  aEvent e;
  e.type = type;
  e.x = x;
  e.y = y;
  e.key = uint8_t(key);
  pvbBlock(n)->handleEvent(&e);
}

// what: 0 the stock of vehicle n, 1 the drag's flags
PROBE void probe_pvb_set(int32_t n, int32_t what, int32_t value) {
  if (what == 0) pvbNodes[size_t(n)]->data->stock = value;
}

PROBE void probe_pvb_globals(int32_t dragging, int32_t pressed, int32_t resourcePoints) {
  vehiclePurchaseDrag.dragging = dragging;
  vehiclePurchaseDrag.pressed = pressed;
  ResourcePoints = resourcePoints;
}

PROBE int32_t probe_pvb_dump(int32_t* out) {
  int32_t n = 0;
  for (PurVehicleNode* node : pvbNodes) {
    auto* b = static_cast<VehiclePurchaseBlock*>(node->block);
    for (int32_t v : {b->row, b->nameIndex, b->xValue, b->yValue, int32_t(b->picture != nullptr), int32_t(b->weightClass != nullptr),
                      int32_t(b->armorClass != nullptr), node->data->stock, int32_t(node->data->description != nullptr)})
      out[n++] = v;
  }
  for (int32_t v : {vehiclePurchaseDrag.dragging, vehiclePurchaseDrag.pressed, vehiclePurchaseDrag.x, vehiclePurchaseDrag.y,
                    int32_t(ResourcePoints)})
    out[n++] = v;
  int32_t held = -1;
  for (size_t i = 0; i < pvbNodes.size(); ++i)
    if (pvbNodes[i]->block == globalVehiclePurchaseBlock) held = int32_t(i);
  out[n++] = globalVehiclePurchaseBlock == nullptr ? -1 : held;
  out[n++] = logFields.dragIcon != nullptr;
  if (logFields.dragIcon != nullptr) out[n++] = logFields.dragIcon->xValue, out[n++] = logFields.dragIcon->yValue;
  return n;
}

PROBE void probe_pvb_rect(int32_t n, int32_t* out) {
  VehiclePurchaseBlock* b = pvbBlock(n);
  out[0] = b->globalX(), out[1] = b->globalY(), out[2] = b->width(), out[3] = b->height();
}

PROBE int32_t probe_pvb_port_read(uint8_t* out, int32_t room) {
  lPort* port = pbScreen()->vehiclePort;
  const int32_t n = port->width() * port->height();
  if (n > room) return -n;
  std::memcpy(out, port->bitmap()->buffer, size_t(n));
  return n;
}

// The pilots for hire (tests/differential/test_logistics_purblocks.py, MC1-256): the list made by the port's addPilot, their blocks on the
// purchase screen's pilot pane, and the calls on them.
PROBE void probe_pk_setup() {
  logInvScreenHooks.pilotPurchaseDraw = nullptr;
  purchaseBlockHooks.dialog = invBlockHooks.dialog;
  purchaseBlockHooks.calls = [](int32_t what, int32_t a, float f, const char* text) {
    int32_t bits = 0;
    std::memcpy(&bits, &f, 4);
    switch (what) {
      case 1: ivbLog({90, ivbSum(text), a}); break;
      case 2: ivbLog({91}); break;
      case 3: ivbLog({92}); break;
      case 4: ivbLog({93}); break;
      case 5: ivbLog({94, a}); break;
      case 6: ivbLog({95}); break;
      case 7: ivbLog({96, bits}); break;
      default: break;
    }
  };
}

PROBE void probe_pk_paths() {
  std::strcpy(warriorPath, "");
  std::strcpy(profilePath, "");
  std::strcpy(saveTempPath, "");
}

PROBE void probe_pk_ports(int32_t infoW, int32_t infoH, const uint8_t* infoPixels, int32_t listW, int32_t listH, const uint8_t* listPixels) {
  auto* info = new lPort;
  info->init(infoW, infoH, -1);
  std::memcpy(info->bitmap()->buffer, infoPixels, size_t(infoW) * size_t(infoH));
  ivPurchase->infoPort[1] = info;
  auto* list = new lPort;
  list->init(listW, listH, -1);
  std::memcpy(list->bitmap()->buffer, listPixels, size_t(listW) * size_t(listH));
  ivPurchase->pilotPort = list;
}

PROBE void probe_pk_reset(int32_t points) {
  pilotPurchaseDrag = PilotPurchaseDrag();
  globalPilotPurchaseBlock = nullptr;
  ResourcePoints = points;
  ivPurPilots = {};
}

PROBE int32_t probe_pk_add(const char* profile, const char* audio, int32_t nameIndex, const int32_t* v) {
  auto* data = new PurPilotData();
  std::strncpy(data->profile, profile, 12);
  std::strncpy(data->audio, audio, 0xfe);
  data->nameIndex = nameIndex;
  data->piloting = char(v[0]);
  data->gunnery = char(v[1]);
  data->jumping = char(v[2]);
  data->sensors = char(v[3]);
  data->wounds = char(v[4]);
  data->rank = v[5];
  data->cost = v[6];
  data->descIndex = v[7];
  data->status = v[8];
  data->next = nullptr;
  auto* block = new PilotPurchaseBlock;
  block->init(data);
  data->block = block;
  PurPilotData** at = &ivPurPilots.head;
  int32_t k = 0;
  while (*at != nullptr) at = &(*at)->next, ++k;
  *at = data;
  ++ivPurPilots.count;
  block->row = k;
  ivPanes[3]->addChild(block);
  block->moveTo(0, k * 0x70, 0);
  return k;
}

PROBE void probe_pk_event(int32_t k, int32_t type, int32_t x, int32_t y, int32_t key) {
  aEvent event;
  event.type = type;
  event.key = uint8_t(key);
  event.x = x;
  event.y = y;
  PurPilotData* n = ivPurPilots.head;
  for (int32_t i = 0; i < k; ++i) n = n->next;
  static_cast<PilotPurchaseBlock*>(n->block)->handleEvent(&event);
}

PROBE void probe_pk_draw(int32_t k, int32_t row) {
  PurPilotData* n = ivPurPilots.head;
  for (int32_t i = 0; i < k; ++i) n = n->next;
  static_cast<PilotPurchaseBlock*>(n->block)->drawBackground(row);
}

PROBE void probe_pk_callback(int32_t k, int32_t bought, int32_t price) {
  PurPilotData* n = ivPurPilots.head;
  for (int32_t i = 0; i < k; ++i) n = n->next;
  globalPilotPurchaseBlock = static_cast<PilotPurchaseBlock*>(n->block);
  static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price = price;
  PilotPurchaseCallback(bought, 0);
}

PROBE void probe_pk_state(int32_t k, int32_t what, int32_t value) {
  PurPilotData* n = ivPurPilots.head;
  for (int32_t i = 0; i < k; ++i) n = n->next;
  switch (what) {
    case 0: n->wounds = char(value); break;
    case 1: n->cost = value; break;
    case 2: n->status = value; break;
    default: break;
  }
}

PROBE int32_t probe_pk_dump(int32_t* out) {
  int32_t n = 0;
  const PilotPurchaseDrag& d = pilotPurchaseDrag;
  for (int32_t v : {d.leftDown, d.iconX, d.iconY, d.rightDown, ResourcePoints}) out[n++] = v;
  int32_t at = 0;
  int32_t held = -1;
  for (PurPilotData* p = ivPurPilots.head; p != nullptr; p = p->next, ++at)
    if (p->block == globalPilotPurchaseBlock && globalPilotPurchaseBlock != nullptr) held = at;
  out[n++] = held;
  out[n++] = ivPurPilots.count;
  for (PurPilotData* p = ivPurPilots.head; p != nullptr; p = p->next) {
    out[n++] = p->status;
    out[n++] = p->wounds;
    out[n++] = p->cost;
    auto* block = static_cast<PilotPurchaseBlock*>(p->block);
    out[n++] = block->row;
    out[n++] = block->lportValue != nullptr;
  }
  return n;
}

// The components for sale (tests/differential/test_logistics_compblock.py, MC1-256): the items in the purchase list, each with its
// block made by CompPurchaseBlock::init, and the calls on them.
PROBE void probe_cb_setup() {
  purchaseBlockHooks.dialog = invBlockHooks.dialog;
  purchaseBlockHooks.calls = nullptr;
  logInvScreenHooks.componentPurchaseDraw = nullptr;
  inventoryHooks.initPurchaseBlock = nullptr;
}

PROBE void probe_cb_ports(int32_t w, int32_t h, const uint8_t* pixels) {
  auto* info = new lPort;
  info->init(w, h, -1);
  std::memcpy(info->bitmap()->buffer, pixels, size_t(w) * size_t(h));
  ivPurchase->infoPort[2] = info;
}

PROBE void probe_cb_reset(int32_t points) {
  compPurchaseDrag = CompPurchaseDrag();
  globalCompPurchaseItem = nullptr;
  ResourcePoints = points;
}

namespace {
LogInventoryItem* cbItem(int32_t k) {
  LogInventoryItem* item = ivComponents.head;
  for (int32_t i = 0; i < k; ++i) item = item->next;
  return item;
}
}  // namespace

PROBE int32_t probe_cb_item(int32_t masterId, int32_t count, int32_t field30, int32_t field08) {
  auto* item = static_cast<LogInventoryItem*>(heapObjectNew(logisticsHeap, sizeof(LogInventoryItem), 0x48));
  std::memset(static_cast<void*>(item), 0, sizeof(LogInventoryItem));
  item->masterId = uint8_t(masterId);
  item->count = count;
  item->field30 = field30;
  item->field04 = MasterComponentList[masterId].masterID;
  item->field08 = field08;
  auto* block = new CompPurchaseBlock;
  item->purchase = block;
  block->init(item);
  block->index = field08;
  LogInventoryItem** at = &ivComponents.head;
  int32_t k = 0;
  while (*at != nullptr) at = &(*at)->next, ++k;
  *at = item;
  ++ivComponents.count;
  return k;
}

PROBE void probe_cb_event(int32_t k, int32_t type, int32_t x, int32_t y, int32_t key) {
  aEvent event;
  event.type = type;
  event.key = uint8_t(key);
  event.x = x;
  event.y = y;
  cbItem(k)->purchase->handleEvent(&event);
}

PROBE void probe_cb_draw(int32_t k, int32_t row) {
  LogInventoryItem* item = cbItem(k);
  item->purchase->drawBackground(row, item->masterId);
}

PROBE void probe_cb_callback(int32_t k, int32_t bought, int32_t price, int32_t count) {
  globalCompPurchaseItem = cbItem(k);
  static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price = price;
  CompPurchaseCallback(bought, count);
}

PROBE void probe_cb_count(int32_t k, int32_t value) { cbItem(k)->count = value; }

PROBE int32_t probe_cb_dump(int32_t* out) {
  int32_t n = 0;
  const CompPurchaseDrag& d = compPurchaseDrag;
  for (int32_t v : {d.leftDown, d.iconX, d.iconY, d.rightDown, ResourcePoints}) out[n++] = v;
  int32_t held = -1, at = 0;
  for (LogInventoryItem* i = ivComponents.head; i != nullptr; i = i->next, ++at)
    if (i == globalCompPurchaseItem) held = at;
  out[n++] = held;
  for (LogInventoryItem* i = ivComponents.head; i != nullptr; i = i->next) {
    CompPurchaseBlock* b = i->purchase;
    out[n++] = i->count;
    out[n++] = b->row;
    out[n++] = b->index;
    const uint8_t* text = reinterpret_cast<const uint8_t*>(b->texts);
    for (int32_t j = 0; j < 0xcc; ++j) out[n++] = text[j];
    out[n++] = b->lportValue != nullptr;
  }
  return n;
}

// The unit-count checks and the mech and vehicle purchase callbacks (tests/differential/test_logistics_unitcb.py, MC1-256).
namespace {
PurMechData ucMechData[3];
PurMechNode ucMechNode;
alignas(16) unsigned char ucMechBytes[sizeof(MechPurchaseBlock)];
PurVehicleData ucVehicleData;
PurVehicleNode ucVehicleNode;
alignas(16) unsigned char ucVehicleBytes[sizeof(VehiclePurchaseBlock)];
}  // namespace

PROBE void probe_uc_setup() {
  purchaseBlockHooks.dialog = invBlockHooks.dialog;
  purchaseBlockHooks.checkMaxUnits = nullptr;
  purchaseBlockHooks.mechPurchaseCallback = nullptr;
  purchaseBlockHooks.calls = [](int32_t what, int32_t a, float, const char* text) {
    switch (what) {
      case 11: case 16: ivbLog({100 + what, ivbSum(text)}); break;
      case 15: case 20: ivbLog({100 + what, a}); break;
      case 12: case 13: case 14: case 17: case 18: case 19: ivbLog({100 + what}); break;
      default: break;
    }
  };
  logInvScreenHooks.vehiclePurchaseDraw = nullptr;
}

PROBE void probe_uc_counts(int32_t m0, int32_t m1, int32_t v0, int32_t v1) {
  ivMechs[0].count = m0;
  ivMechs[1].count = m1;
  ivVehicles[0].count = v0;
  ivVehicles[1].count = v1;
}

PROBE void probe_uc_mech(int32_t row, int32_t state, const char* f0, const char* f1, const char* f2, int32_t s0, int32_t s1, int32_t s2) {
  const char* files[3] = {f0, f1, f2};
  const int32_t stocks[3] = {s0, s1, s2};
  for (int32_t i = 0; i < 3; ++i) {
    ucMechData[i] = PurMechData();
    std::strncpy(ucMechData[i].file, files[i], 0xb);
    ucMechData[i].stock = stocks[i];
    ucMechNode.variant[i] = &ucMechData[i];
  }
  auto* block = ::new (ucMechBytes) MechPurchaseBlock;
  block->row = row;
  block->state = state;
  block->mech = &ucMechNode;
  globalPurchaseMechBlock = block;
}

PROBE void probe_uc_vehicle(int32_t row, const char* name, int32_t stock) {
  ucVehicleData = PurVehicleData();
  std::strncpy(ucVehicleData.file, name, 0xb);
  ucVehicleData.stock = stock;
  ucVehicleNode.data = &ucVehicleData;
  auto* block = ::new (ucVehicleBytes) VehiclePurchaseBlock;
  block->row = row;
  block->vehicle = &ucVehicleNode;
  globalVehiclePurchaseBlock = block;
}

PROBE int32_t probe_uc_call(int32_t which, int32_t bought, int32_t count, int32_t price, int32_t points) {
  ResourcePoints = points;
  static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price = price;
  switch (which) {
    case 0: return checkMaxUnits();
    case 1: checkNumUnits(); break;
    case 2: MechPurchaseCallback(bought, count); break;
    case 3: VehiclePurchaseCallback(bought, count); break;
    case 4: globalPurchaseMechBlock = nullptr; MechPurchaseCallback(bought, count); break;
    default: break;
  }
  return 0;
}

PROBE int32_t probe_uc_dump(int32_t* out) {
  int32_t n = 0;
  out[n++] = ResourcePoints;
  for (const PurMechData& d : ucMechData) out[n++] = d.stock;
  out[n++] = ucVehicleData.stock;
  return n;
}
