#include "upgrades/widescreen/widescreen.h"
#include "logistics/logpur.h"

#include <cstdio>

#include "Lib/aError.h"
#include "Vfx/vfx.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/ticker.h"
#include "HonorB.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"

PurchaseScreenState purchaseScreenState;
PurchaseScreenHooks purchaseScreenHooks;

void purBlankInfo(LogInvScreen* screen, int32_t mode) { screen->drawBlankInvInfoBlock(mode); }
void purSetUpInventory(LogInvScreen* screen, int32_t mode) {
  switch (mode) {
    case 0: screen->setUpMechInv(-1, -1); break;
    case 1: screen->setUpPilotInv(-1, -1); break;
    case 2: screen->setUpCompInv(-1, -1); break;
    default: screen->setUpVhclInv(-1, -1); break;
  }
}
void purSetUpPurchase(LogInvScreen* screen, int32_t mode) {
  switch (mode) {
    case 0: screen->setUpMechPurchase(); break;
    case 1: screen->setUpPilotPurchase(); break;
    case 2: screen->setUpCompPurchase(); break;
    default: screen->setUpVehiclePurchase(); break;
  }
}

namespace {
// Windows' PtInRect 0x77a2ac: right and bottom outside. FIX (A): docs/fixes.md (InterfaceObject::handleEvent).
bool ptInRect(int32_t left, int32_t top, int32_t right, int32_t bottom, int32_t x, int32_t y) {
  return x >= left && x < right && y >= top && y < bottom;
}

lPort*& briefingHover() { return logFields.unnamedPorts[16]; }  // Logistics +0x1154
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006ee564 (inline in Logistics::init) lObject::operator new 0x4ec, the constructor and PurchaseScreen::init
aObject* newPurchaseScreen() {
  auto* screen = new PurchaseScreen;
  screen->init();
  return screen;
}

// MCX.EXE 2.99.7.2601 @ 0x007064c0 ?init@PurchaseScreen@@QAEXXZ (PurchaseScreen::init)
void PurchaseScreen::init() {
  field4bc = 0;
  timerOn = 0;
  mechPort = nullptr;
  pilotPort = nullptr;
  componentPort = nullptr;
  vehiclePort = nullptr;
  // UPGRADE (widescreen): docs/widescreen-screens.md
  uint32_t error = uint32_t(lObject::init(0, 0, 0x280 + upgrades::widescreen::panelExtra(), 0x1e0, nullptr, nullptr));
  Assert(error == 0, error, "Unable to init purchase screen", nullptr);
  char path[0x200];
  std::snprintf(path, sizeof path, "%slogart\\lspbk00.tga", artPath);
  error = uint32_t(lport()->init(path));
  Assert(error == 0, error, "Unable to init purchase screen image", nullptr);
  lPort* chat = new lPort;
  std::snprintf(path, sizeof path, "%slogart\\lscdwm.tga", artPath);
  chat->init(path);
  VFX_pane_copy(chat->frame(), 0, 0, lport()->frame(), 0xc4, 0x65, -1);
  delete chat;
  ScrollPane* inventory = new ScrollPane;
  inventoryPane = inventory;
  Assert(inventory != nullptr, 0, " Not enough memory for inventoryScroll ", nullptr);
  inventory->init(0xb8, 0x10d, 8, 0x6b, static_cast<const char*>(nullptr));
  inventory->setDisplayPort(nullptr, -1, -1);
  ScrollPane* vehicles = new ScrollPane;
  pane = vehicles;
  Assert(vehicles != nullptr, 0, " Not enough memory for vehicleScroll ", nullptr);
  std::snprintf(path, sizeof path, "%slogart\\lsrbk01.tga", artPath);
  vehicles->init(0x1aa + upgrades::widescreen::panelExtra(), 0x1cc, 0xd3, 0x11, path);  // UPGRADE (widescreen): docs/widescreen-screens.md
  vehicles->setDisplayPort(nullptr, -1, -1);
  addChild(inventory);
  addChild(pane);
  ShowGUIWindow(0);
  events.screenWindow->addChild(this);
  for (lPort*& info : infoPort) info = new lPort;
  const char* const pictures[] = {"lspbim00", "lspbip00", "lspbic00", "lspbiv00"};
  for (int32_t i = 0; i < 4; ++i) {
    std::snprintf(path, sizeof path, "%slogart\\%s.tga", artPath, pictures[i]);
    infoPort[i]->init(path);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007068b0 ?destroy@PurchaseScreen@@UAEXXZ (PurchaseScreen::destroy)
void PurchaseScreen::destroy() {
  events.screenWindow->removeChild(this);
  for (lPort*& info : infoPort) {
    delete info;
    info = nullptr;
  }
  for (lPort** port : {&mechPort, &pilotPort, &componentPort, &vehiclePort}) {
    if (*port != nullptr) {
      delete *port;
      *port = nullptr;
    }
  }
  for (ScrollPane** scroll : {&inventoryPane, &pane}) {
    if (*scroll != nullptr) {
      (*scroll)->setDisplayPort(nullptr, 0, -1);
      delete *scroll;
      *scroll = nullptr;
    }
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x00706a90 ?drawBackground@PurchaseScreen@@QAEXXZ (PurchaseScreen::drawBackground)
void PurchaseScreen::drawBackground() {
  auto* art = new lPort;
  char path[0x100];
  std::snprintf(path, sizeof path, "%slogart\\lspbk00.tga", artPath);
  art->init(path);
  VFX_pane_copy(art->frame(), 0, 0, lport()->frame(), 0, 0, -1);
  delete art;
}

void logDrawPurchaseBackground(LogInvScreen* screen) { static_cast<PurchaseScreen*>(screen)->drawBackground(); }

// MCX.EXE 2.99.7.2601 @ 0x007073d0 ?ShowGUIWindow@PurchaseScreen@@UAEXH@Z (PurchaseScreen::ShowGUIWindow)
void PurchaseScreen::ShowGUIWindow(int32_t show) {
  showing = show;
  inventoryPane->ShowGUIWindow(show);
  pane->ShowGUIWindow(show);
}

// MCX.EXE 2.99.7.2601 @ 0x00706b50 ?handleEvent@PurchaseScreen@@UAEXPAVaEvent@@@Z (PurchaseScreen::handleEvent)
void PurchaseScreen::handleEvent(aEvent* event) {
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
    if (inside(2, 2, 0xd0, 0xd)) {
      say(0x1d);
    } else if (inside(2, 0x10, 0xd0, 0x21)) {
      say(0x286);
      stamp(events.MPlayer == nullptr ? logFields.mainHover : logFields.mainHoverMP, 2, 0x10);
    } else if (inside(2, 0x22, 0xd0, 0x33)) {
      say(0x1e);
      stamp(briefingHover(), 2, 0x22);
    } else if (inside(2, 0x34, 0xd0, 0x45)) {
      say(0x41);
    } else if (inside(2, 0x46, 0xd0, 0x57)) {
      say(0x42);
      stamp(logFields.repairHover, 2, 0x46);
    } else if (inside(0x20c + upgrades::widescreen::panelExtra(), 2, 0x24d + upgrades::widescreen::panelExtra(), 0xd)) {
      say(0x1f);
    } else if (inside(0xc6, 0x66, 0xcf, 0x95)) {
      say(0x29);
    } else if (inside(0xc6, 0x97, 0xcf, 0xef)) {
      say(0x2a);
    } else if (inside(0xc6, 0xf1, 0xcf, 0x140)) {
      say(0x2b);
    } else if (inside(0xc6, 0x141, 0xcf, 0x17c)) {
      say(0x2c);
    } else if (inside(7, 0x6a, 0xb3, 0x178)) {
      // 0x00706f75: a mode outside 0 to 3 hands the ticker the buffer unread.
      if (logFields.inventoryMode == 1) {
        say(0x2e);
      } else if (logFields.inventoryMode >= 0 && logFields.inventoryMode <= 3) {
        say(0x2d);
      } else {
        logFields.ticker->setString(text);
      }
    } else if (inside(0x270 + upgrades::widescreen::panelExtra(), 0x10, 0x27d + upgrades::widescreen::panelExtra(), 0x1dd)) {
      say(0x2f);
    } else if (inside(0xd3, 0x10, 0x270 + upgrades::widescreen::panelExtra(), 0x1dd)) {
      say(0x30);
    } else {
      logFields.ticker->setString(nullptr);
    }
  }
  switch (event->type) {
    case 1: {
      purchaseScreenState.mouseDown = -1;
      const int32_t localX = x - globalX();
      const int32_t localY = y - globalY();
      const auto at = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
        return ptInRect(left, top, right, bottom, localX, localY);
      };
      if (at(2, 0x46, 0xd1, 0x57)) {
        if (briefingScreenHooks.setUpRepairScreen != nullptr) briefingScreenHooks.setUpRepairScreen(-1);
        return;
      }
      if (at(2, 0x22, 0xd1, 0x33)) {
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
      return;
    }
    case 4:
      purchaseScreenState.mouseDown = 0;
      globalX();
      globalY();
      return;
    case 9: {
      const bool both = winput::asyncKeyState(0x11) != 0 && winput::asyncKeyState(0x12) != 0;
      if (events.MPlayer == nullptr && int32_t(key) == -0x45 && both) ResourcePoints += 1000;  // 0x00707308 cmp ecx, -0x45
      return;
    }
    case 8:
      if (briefingScreenHooks.processCheatCode != nullptr) briefingScreenHooks.processCheatCode(event->scanCode);
      return;
    case 0x13:
      stamp(purchaseScreenState.blink != 0 ? briefingHover() : logFields.briefingPicture, 2, 0x22);
      purchaseScreenState.blink = purchaseScreenState.blink == 0;
      return;
    default: return;
  }
}
