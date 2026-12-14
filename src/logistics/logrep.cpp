#include "upgrades/widescreen/widescreen.h"
#include "logistics/logrep.h"

#include <cstdio>
#include <cstring>
#include <ctime>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Vfx/vfx.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logpur.h"
#include "logistics/mrblock.h"
#include "logistics/ticker.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"

RepairScreenState repairScreenState;
RepairScreenHooks repairScreenHooks;
int32_t resourceDisplayState = 0;  // 0x007ab1e0

void logDrawRepairBackground(LogInvScreen* screen) { static_cast<RepairScreen*>(screen)->drawBackground(); }
void logSelectMech(LogInvScreen* screen, LogMech* mech) { static_cast<RepairScreen*>(screen)->selectMech(mech); }
void logSelectVehicle(LogInvScreen* screen, LogVehicle* vehicle) { static_cast<RepairScreen*>(screen)->selectVehicle(vehicle); }
void invAddMechToList(LogInvScreen* lab, LogMech* mech) { static_cast<RepairScreen*>(lab)->addMechToList(mech); }
void invAddVehicleToList(LogInvScreen* lab, LogVehicle* vehicle) { static_cast<RepairScreen*>(lab)->addVehicleToList(vehicle); }

namespace {
// Windows' PtInRect 0x77a2ac: right and bottom outside. FIX (A): docs/fixes.md (InterfaceObject::handleEvent).
bool ptInRect(int32_t left, int32_t top, int32_t right, int32_t bottom, int32_t x, int32_t y) {
  return x >= left && x < right && y >= top && y < bottom;
}

lPort*& briefingHover() { return logFields.unnamedPorts[16]; }  // Logistics +0x1154
LogInvScreen* lab() { return static_cast<LogInvScreen*>(logFields.labScreen); }
LogPaneBlock* paneBlock(void* block) { return static_cast<LogPaneBlock*>(block); }

// The lists' size, and the pane's port as the pane is left by the lab's list functions.
int32_t listHeight() {
  const int32_t count = (logFields.vehiclesB != nullptr ? logFields.vehiclesB->getVehicleCount() : 0) +
                        (logFields.mechsB != nullptr ? logFields.mechsB->getMechCount() : 0);
  int32_t height = count * 0x70;
  if (height < lab()->pane->height()) height = lab()->pane->height();
  return height;
}

// The loops that end every list function: the blocks' rows and places, mechs first (0x00707960, 0x00707c80, 0x00707f70, 0x00708270).
void placeBlocks(ScrollPane* scroll) {
  int32_t row = 0;
  int32_t y = 0;
  if (logFields.mechsB != nullptr) {
    for (LogMech* mech = logFields.mechsB->head; mech != nullptr; mech = mech->next) {
      LogPaneBlock* block = paneBlock(mech->repairBlock);
      block->row = row;
      block->moveTo(0, y - scroll->getScrollOffset(), 0);
      block->setDepth(100);
      ++row;
      y += 0x70;
    }
  }
  if (logFields.vehiclesB != nullptr) {
    y = row * 0x70;
    for (LogVehicle* vehicle = logFields.vehiclesB->head; vehicle != nullptr; vehicle = vehicle->next) {
      LogPaneBlock* block = paneBlock(vehicle->repairBlock);
      block->row = row;
      block->moveTo(0, y - scroll->getScrollOffset(), 0);
      block->setDepth(100);
      ++row;
      y += 0x70;
    }
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006ee5xx (inline in Logistics::init) lObject::operator new 0x4d4 and RepairScreen::init
aObject* newRepairScreen() {
  auto* screen = new RepairScreen;
  screen->init();
  return screen;
}

// MCX.EXE 2.99.7.2601 @ 0x00707410 ?init@RepairScreen@@QAEXXZ (RepairScreen::init)
void RepairScreen::init() {
  field4bc = -1;
  timerOn = 0;
  selectedMech = nullptr;
  selectedVehicle = nullptr;
  // UPGRADE (widescreen): docs/widescreen-screens.md
  uint32_t error = uint32_t(lObject::init(0, 0, 0x280 + upgrades::widescreen::panelExtra(), 0x1e0, nullptr, nullptr));
  Assert(error == 0, error, "Unable to init repair screen", nullptr);
  char path[0x100];
  std::snprintf(path, sizeof path, "%slogart\\lsrbk00.tga", artPath);
  error = uint32_t(lport()->init(path));
  Assert(error == 0, error, "Unable to init repair screen image", nullptr);
  ScrollPane* inventory = new ScrollPane;
  inventoryPane = inventory;
  Assert(inventory != nullptr, 0, " Not enough memory for inventory block ", nullptr);
  inventory->init(0xb8, 0x10d, 8, 0x6b, static_cast<const char*>(nullptr));
  inventory->setDisplayPort(nullptr, -1, -1);
  ScrollPane* vehicles = new ScrollPane;
  pane = vehicles;
  Assert(vehicles != nullptr, 0, " Not enough memory for vehicleScroll ", nullptr);
  std::snprintf(path, sizeof path, "%slogart\\lsrbk01.tga", artPath);
  vehicles->init(0x1aa + upgrades::widescreen::panelExtra(), 0x1cc, 0xd3, 0x11, path);  // UPGRADE (widescreen): docs/widescreen-screens.md
  ShowGUIWindow(0);
  addChild(inventoryPane);
  addChild(pane);
  events.screenWindow->addChild(this);
}

// MCX.EXE 2.99.7.2601 @ 0x007075e0 ?destroy@RepairScreen@@UAEXXZ (RepairScreen::destroy)
void RepairScreen::destroy() {
  if (inventoryPane != nullptr) {
    inventoryPane->setDisplayPort(nullptr, 0, -1);
    delete inventoryPane;
    inventoryPane = nullptr;
  }
  if (pane != nullptr) {
    pane->setDisplayPort(nullptr, -1, -1);
    delete pane;
    pane = nullptr;
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x00707650 ?selectMech@RepairScreen@@QAEXPAVLogMech@@@Z (RepairScreen::selectMech)
void RepairScreen::selectMech(LogMech* mech) {
  LogMech* old = lab()->selectedMech;
  lab()->selectedMech = mech;
  if (selectedVehicle != nullptr) {
    auto* block = static_cast<VehicleRepairBlock*>(selectedVehicle->repairBlock);
    selectedVehicle = nullptr;
    block->drawBackground(block->row, nullptr);
  }
  if (mech != nullptr) {
    auto* block = static_cast<MechRepairBlock*>(mech->repairBlock);
    block->drawBackground(block->row, nullptr);
  }
  if (old != nullptr) {
    auto* block = static_cast<MechRepairBlock*>(old->repairBlock);
    block->drawBackground(block->row, nullptr);
  }
  if (logFields.inventoryMode == 1) setUpPilotInv(0, -1);
  if (logFields.inventoryMode == 2) setUpCompInv(0, -1);
}

// MCX.EXE 2.99.7.2601 @ 0x00707710 ?selectVehicle@RepairScreen@@QAEXPAVLogVehicle@@@Z (RepairScreen::selectVehicle)
void RepairScreen::selectVehicle(LogVehicle* vehicle) {
  LogVehicle* old = lab()->selectedVehicle;
  lab()->selectedVehicle = vehicle;
  if (selectedMech != nullptr) {
    auto* block = static_cast<MechRepairBlock*>(selectedMech->repairBlock);
    selectedMech = nullptr;
    block->drawBackground(block->row, nullptr);
  }
  if (vehicle != nullptr) {
    auto* block = static_cast<VehicleRepairBlock*>(vehicle->repairBlock);
    block->drawBackground(block->row, nullptr);
  }
  if (old != nullptr) {
    auto* block = static_cast<VehicleRepairBlock*>(old->repairBlock);
    block->drawBackground(block->row, nullptr);
  }
  if (logFields.inventoryMode == 1) setUpPilotInv(0, -1);
  if (logFields.inventoryMode == 2) setUpCompInv(0, -1);
}

// MCX.EXE 2.99.7.2601 @ 0x007077d0 ?addMechToList@RepairScreen@@QAEXPAVLogMech@@@Z (RepairScreen::addMechToList)
void RepairScreen::addMechToList(LogMech*) {
  auto* port = new lPort;
  port->init(lab()->pane->width() - 0xd, listHeight(), -1);
  VFX_pane_wipe(port->frame(), 0x10);
  ScrollPane* scroll = pane;
  lPort* old = nullptr;
  scroll->getDisplayPort(old);
  VFX_pane_copy(old->frame(), 0, 0, port->frame(), 0, 0x70, -1);
  scroll->setDisplayPort(port, -1, 0);
  placeBlocks(scroll);
}

// MCX.EXE 2.99.7.2601 @ 0x007079d0 ?addVehicleToList@RepairScreen@@QAEXPAVLogVehicle@@@Z (RepairScreen::addVehicleToList)
void RepairScreen::addVehicleToList(LogVehicle* vehicle) {
  auto* port = new lPort;
  auto* spare = new lPort;
  port->init(lab()->pane->width() - 0xd, listHeight(), -1);
  spare->init(port->width(), port->height(), -1);
  VFX_pane_wipe(port->frame(), 0x10);
  VFX_pane_wipe(spare->frame(), 0x10);
  ScrollPane* scroll = pane;
  lPort* old = nullptr;
  scroll->getDisplayPort(old);
  VFX_pane_copy(old->frame(), 0, 0, port->frame(), 0, 0, -1);
  const int32_t mechs = logFields.mechsB->getMechCount();
  VFX_pane_copy(old->frame(), 0, mechs * 0x70, spare->frame(), 0, 0, -1);
  VFX_pane_copy(spare->frame(), 0, 0, port->frame(), 0, (logFields.mechsB->getMechCount() + 1) * 0x70, -1);
  scroll->setDisplayPort(port, -1, 0);
  static_cast<VehicleRepairBlock*>(vehicle->repairBlock)->drawBackground(logFields.mechsB->getMechCount(), nullptr);
  delete spare;
  placeBlocks(scroll);
}

// MCX.EXE 2.99.7.2601 @ 0x00707cf0 ?removeMechFromList@RepairScreen@@QAEXPAVLogMech@@@Z (RepairScreen::removeMechFromList)
void RepairScreen::removeMechFromList(LogMech* mech) {
  auto* port = new lPort;
  auto* spare = new lPort;
  port->init(lab()->pane->width() - 0xd, listHeight(), -1);
  spare->init(port->width(), port->height(), -1);
  VFX_pane_wipe(port->frame(), 0xff);
  VFX_pane_wipe(spare->frame(), 0xff);
  ScrollPane* scroll = pane;
  lPort* old = nullptr;
  scroll->getDisplayPort(old);
  VFX_pane_copy(old->frame(), 0, 0, port->frame(), 0, 0, -1);
  const int32_t row = paneBlock(mech->repairBlock)->row;
  VFX_pane_copy(old->frame(), 0, (row + 1) * 0x70, spare->frame(), 0, 0, -1);
  VFX_pane_copy(spare->frame(), 0, 0, port->frame(), 0, row * 0x70, -1);
  scroll->setDisplayPort(port, -1, 0);
  delete spare;
  placeBlocks(scroll);
}

// MCX.EXE 2.99.7.2601 @ 0x00707fe0 ?removeVehicleFromList@RepairScreen@@QAEXPAVLogVehicle@@@Z (RepairScreen::removeVehicleFromList)
void RepairScreen::removeVehicleFromList(LogVehicle* vehicle) {
  auto* port = new lPort;
  auto* spare = new lPort;
  port->init(lab()->pane->width() - 0xd, listHeight(), -1);
  spare->init(port->width(), port->height(), -1);
  VFX_pane_wipe(port->frame(), 0xff);
  VFX_pane_wipe(spare->frame(), 0xff);
  ScrollPane* scroll = pane;
  lPort* old = nullptr;
  scroll->getDisplayPort(old);
  VFX_pane_copy(old->frame(), 0, 0, port->frame(), 0, 0, -1);
  const int32_t row = paneBlock(vehicle->repairBlock)->row;
  VFX_pane_copy(old->frame(), 0, (row + 1) * 0x70, spare->frame(), 0, 0, -1);
  VFX_pane_copy(spare->frame(), 0, 0, port->frame(), 0, row * 0x70, -1);
  scroll->setDisplayPort(port, -1, 0);
  delete spare;
  placeBlocks(scroll);
}

// MCX.EXE 2.99.7.2601 @ 0x007082d0 ?drawBackground@RepairScreen@@QAEXXZ (RepairScreen::drawBackground)
void RepairScreen::drawBackground() {
  auto* art = new lPort;
  char path[0x100];
  std::snprintf(path, sizeof path, "%slogart\\lsrbk00.tga", artPath);
  art->init(path);
  VFX_pane_copy(art->frame(), 0, 0, lport()->frame(), 0, 0, -1);
  if (selectedMech != nullptr && selectedMech->repairBlock != nullptr)
    static_cast<MechRepairBlock*>(selectedMech->repairBlock)->drawButtons(nullptr);
  delete art;
}

// MCX.EXE 2.99.7.2601 @ 0x00708c60 ?ShowGUIWindow@RepairScreen@@UAEXH@Z (RepairScreen::ShowGUIWindow)
void RepairScreen::ShowGUIWindow(int32_t show) {
  showing = show;
  inventoryPane->ShowGUIWindow(show);
  pane->ShowGUIWindow(show);
}

// MCX.EXE 2.99.7.2601 @ 0x007083a0 ?handleEvent@RepairScreen@@UAEXPAVaEvent@@@Z (RepairScreen::handleEvent)
void RepairScreen::handleEvent(aEvent* event) {
  if (logFields.currentScreen != this) return;
  char text[0x100] = {};
  const int32_t x = event->x, y = event->y;
  const uint8_t key = event->key;
  const auto say = [&](uint32_t id) {
    cLoadString(thisInstance, id, text, 0xfe);
    logFields.ticker->setString(text);
  };
  const auto inside = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
    return ptInRect(left, top, right, bottom, x, y);
  };
  const auto stamp = [&](lPort* port, int32_t atX, int32_t atY) { port->copyTo(lport()->frame(), atX, atY, -1); };
  if (key == 0 && event->type != 0x13) {
    if (briefingScreenHooks.drawScreenButtons != nullptr) briefingScreenHooks.drawScreenButtons();
    purchaseScreenHooks.blankInfo(this, -1);
    if (inside(2, 2, 0xd1, 0xd)) {
      say(0x1d);
    } else if (inside(2, 0x10, 0xd1, 0x21)) {
      say(0x286);
      stamp(events.MPlayer == nullptr ? logFields.mainHover : logFields.mainHoverMP, 2, 0x10);
    } else if (inside(2, 0x22, 0xd1, 0x33)) {
      say(0x1e);
      stamp(briefingHover(), 2, 0x22);
    } else if (inside(2, 0x34, 0xd1, 0x45)) {
      say(0x41);
      stamp(logFields.purchaseHover, 2, 0x34);
    } else if (inside(2, 0x46, 0xd1, 0x57)) {
      say(0x42);
    } else if (inside(0x20c + upgrades::widescreen::panelExtra(), 2, 0x24d + upgrades::widescreen::panelExtra(), 0xd)) {
      say(0x1f);
    } else if (inside(0x19b, 4, 0x24a, 0xf)) {
      say(0x1f);
    } else if (inside(0xc6, 0x66, 0xd1, 0x95)) {
      say(0x29);
    } else if (inside(0xc6, 0x97, 0xd1, 0xef)) {
      say(0x2a);
    } else if (inside(0xc6, 0xf1, 0xd1, 0x140)) {
      say(0x2b);
    } else if (inside(0xc6, 0x141, 0xcf, 0x17c)) {
      say(0x2c);
    } else if (inside(7, 0x6a, 0xb3, 0x178)) {
      // 0x00708802: a mode outside 0 to 3 hands the ticker the buffer unread.
      switch (logFields.inventoryMode) {
        case 0: say(0x31); break;
        case 1: say(0x33); break;
        case 2: say(0x32); break;
        case 3: say(0x47); break;
        default: logFields.ticker->setString(text); break;
      }
    } else if (inside(0x270 + upgrades::widescreen::panelExtra(), 0x10, 0x27d + upgrades::widescreen::panelExtra(), 0x1dd)) {
      say(0x2f);
    } else if (inside(0xd3, 0x10, 0x270 + upgrades::widescreen::panelExtra(), 0x1dd)) {
      say(0x43);
    } else {
      logFields.ticker->setString(nullptr);
    }
  }
  switch (event->type) {
    case 1: {
      repairScreenState.mouseDown = -1;
      const int32_t localX = x - globalX();
      const int32_t localY = y - globalY();
      const auto at = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
        return ptInRect(left, top, right, bottom, localX, localY);
      };
      if (at(2, 0x34, 0xd1, 0x45)) {
        if (briefingScreenHooks.setUpPurchaseScreen != nullptr) briefingScreenHooks.setUpPurchaseScreen(-1);
        return;
      }
      if (at(2, 0x22, 0xd1, 0x32)) {
        if (briefingScreenHooks.setUpBriefingScreen != nullptr) briefingScreenHooks.setUpBriefingScreen(-1);
        return;
      }
      if (at(2, 0x10, 0xd1, 0x21)) {
        if (events.MPlayer != nullptr) {
          if (briefingScreenHooks.checkExit != nullptr) briefingScreenHooks.checkExit();
          return;
        }
        logGenHooks.playSample(0x36);
        if (briefingScreenHooks.setUpMainScreen != nullptr) briefingScreenHooks.setUpMainScreen(0);
        return;
      }
      if (at(0xc2, 0x67, 0xd1, 0x95)) {
        logGenHooks.playSample(0x36);
        purchaseScreenHooks.setUpInventory(this, 0);
        purchaseScreenHooks.setUpPurchase(this, 0);
      }
      if (at(0xc2, 0x96, 0xd1, 0xf1)) {
        logGenHooks.playSample(0x36);
        purchaseScreenHooks.setUpInventory(this, 1);
        purchaseScreenHooks.setUpPurchase(this, 1);
      }
      if (at(0xc2, 0xf2, 0xd1, 0x140)) {
        logGenHooks.playSample(0x36);
        purchaseScreenHooks.setUpInventory(this, 2);
        purchaseScreenHooks.setUpPurchase(this, 2);
      }
      if (at(0xc2, 0x141, 0xd1, 0x17c)) {
        logGenHooks.playSample(0x36);
        purchaseScreenHooks.setUpInventory(this, 3);
        purchaseScreenHooks.setUpPurchase(this, 3);
      }
      break;
    }
    case 4:
      repairScreenState.mouseDown = 0;
      globalX();
      globalY();
      break;
    case 9: {
      const bool both = winput::asyncKeyState(0x11) != 0 && winput::asyncKeyState(0x12) != 0;
      if (events.MPlayer == nullptr && int32_t(key) == -0x45 && both) ResourcePoints += 1000;  // 0x00708ba8 cmp ecx, -0x45
      break;
    }
    default: break;
  }
  if (event->type == 8) {
    if (briefingScreenHooks.processCheatCode != nullptr) briefingScreenHooks.processCheatCode(event->scanCode);
    return;
  }
  if (event->type == 0x13) stamp(repairScreenState.blink == 0 ? logFields.briefingPicture : briefingHover(), 2, 0x22);
  if (event->type == 0x13) repairScreenState.blink = repairScreenState.blink == 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00708ca0 ?display@RepairScreen@@UAEXXZ (RepairScreen::display)
void RepairScreen::display() {
  lObject::display();
  aObject* current = logFields.currentScreen;
  if (current != logFields.labScreen && current != logFields.purchaseScreen && current != logFields.briefingScreen &&
      current != logFields.sessionScreen)
    return;
  // FIX (A): docs/fixes.md (RepairScreenHooks): 0x00708d2f is reached with the buffer unwritten when resourceDisplayState is not 0 to 2.
  char text[0x2c] = {};
  uint32_t points = uint32_t(ResourcePoints);
  bool write = true;
  if (resourceDisplayState != 0) {
    if (resourceDisplayState == 1) points = logisticsHeap->totalCoreLeft();
    else if (resourceDisplayState == 2) points = logisticsHeap->coreLeft();
    else write = false;
  }
  if (write) std::snprintf(text, sizeof text, "%d", int32_t(points));
  lObject* screen = static_cast<lObject*>(current);
  if (current != logFields.sessionScreen) {
    VFX_pane_copy(logFields.unnamedPorts[2]->frame(), 0, 0, screen->lport()->frame(), 0x209 + upgrades::widescreen::panelExtra(), 2, -1);  // UPGRADE (widescreen): docs/widescreen-screens.md
    const int32_t width = guiFonts.medWhiteFont->width(reinterpret_cast<const uint8_t*>(text));
    aFont::writeString(guiFonts.medWhiteFont, screen->lport()->frame(), 0x244 + upgrades::widescreen::panelExtra() - width, 4, reinterpret_cast<uint8_t*>(text), -1);
  }
  VFX_pane_copy(logFields.unnamedPorts[3]->frame(), 0, 0, screen->lport()->frame(), 0x24c + upgrades::widescreen::panelExtra(), 2, -1);
  char* clock = logFields.clockText;
  if (repairScreenHooks.strtime != nullptr) {
    repairScreenHooks.strtime(clock);
  } else {
    const std::time_t now = std::time(nullptr);
    const std::tm* local = std::localtime(&now);
    std::snprintf(clock, sizeof logFields.clockText, "%02d:%02d:%02d", local->tm_hour, local->tm_min, local->tm_sec);
  }
  aFont::writeString(guiFonts.medWhiteFont, screen->lport()->frame(), 0x254 + upgrades::widescreen::panelExtra(), 4, reinterpret_cast<uint8_t*>(clock), -1);
}
