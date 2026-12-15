#include <chrono>
#include <cstdio>
#include <cstring>

#include "Lib/Cident.h"
#include "crt/x87cmp.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Vfx/vfx.h"
#include "crt/ftol.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/scrlpane.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/mrblock.h"
#include "logistics/ticker.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "Sound/soundsys.h"
#include "network/multplyr.h"

LogScreenHooks logScreenHooks;

void logActivateTgaPalette(const char* name) { application->activatePaletteFromTGA(name); }
uint32_t logCounter() {
  return uint32_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
uint32_t logFrequency() { return 1000000000u; }

namespace {
lObject* screenObject(aObject* screen) { return static_cast<lObject*>(screen); }

void freePort(lPort* port) {
  if (port != nullptr) {
    port->destroy();
    delete port;
  }
}

// A flag of the briefing's deploy slots: 0x240 + 4 * i, written up to the slot count the mission file gives.
void setDeployFlag(int32_t i) {
  if (i < 16) {
    logFields.deploySlot[i] = 1;
  } else if (i < 24) {  // FIX (A): docs/fixes.md (Logistics::getCurrentMission)
    const int32_t one = 1;
    std::memcpy(&logFields.mpPositionTail[i - 16], &one, sizeof one);
  }
}
int32_t deployFlagAt(int32_t i) {
  if (i < 16) return logFields.deploySlot[i];
  int32_t v;
  std::memcpy(&v, &logFields.mpPositionTail[i - 16], sizeof v);
  return v;
}

void copyPicture(lPort* from, lObject* screen, int32_t y) { from->copyTo(screen->lport()->frame(), 2, y, 0); }
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006f1a20 ?showLogScreen@Logistics@@QAEXHH@Z (Logistics::showLogScreen)
void Logistics::showLogScreen(int32_t show, int32_t palette) {
  char name[256];
  if (palette != 0) {
    std::snprintf(name, sizeof name, "%slogart\\lsrupm05.tga", artPath);
    logScreenHooks.activateTgaPalette(name);
  }
  logFields.currentScreen->ShowGUIWindow(show);
}

// MCX.EXE 2.99.7.2601 @ 0x006f1a80 ?setUpMainScreen@Logistics@@QAEJH@Z (Logistics::setUpMainScreen)
int32_t Logistics::setUpMainScreen(int32_t keepPrevious) {
  if (logFields.currentScreen != nullptr) showLogScreen(0, 0);
  logFields.currentScreen = logFields.mainScreen;
  if (keepPrevious == 0) logFields.previousScreenState = logFields.screenState;
  logFields.screenState = 1;
  showLogScreen(1, 1);
  if (events.MPlayer != nullptr) {
    if (logFields.requiredAssigned != 0 && logScreenHooks.destroyMultiplayer) logScreenHooks.destroyMultiplayer();
    if (events.MPlayer != nullptr) deleteMultiPlayer(static_cast<MultiPlayer*>(events.MPlayer));
    BriefingScreen* briefing = logFields.briefingScreen;
    events.MPlayer = nullptr;
    briefing->chatTimer = 0;
    if (briefing->field4d4 != 0) application->RemoveTimer(briefing, 5);
    if (logFields.purchaseScreen->timerOn != 0) application->RemoveTimer(logFields.purchaseScreen, 7);
    if (static_cast<LogInvScreen*>(logFields.labScreen)->timerOn != 0) application->RemoveTimer(logFields.labScreen, 8);
    briefing->shownBox = nullptr;
    if (logFields.lobbyScreen != nullptr) logFields.lobbyScreen->ShowGUIWindow(0);
  }
  if (logFields.chatWindow != nullptr) logFields.chatWindow->reset();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006f4390 ?setUpSessionScreen@Logistics@@QAEJXZ (Logistics::setUpSessionScreen)
int32_t Logistics::setUpSessionScreen() {
  if (logFields.requiredAssigned != 0 && logScreenHooks.destroyMultiplayer) logScreenHooks.destroyMultiplayer();
  logFields.currentScreen->ShowGUIWindow(0);
  logFields.currentScreen = logFields.sessionScreen;
  showLogScreen(1, 1);
  logFields.screenState = 8;
  if (logScreenHooks.activateSession) logScreenHooks.activateSession(logFields.sessionScreen, 0);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006f3c30 ?drawScreenButtons@Logistics@@QAEXXZ (Logistics::drawScreenButtons)
void Logistics::drawScreenButtons() {
  lObject* screen = static_cast<lObject*>(logFields.currentScreen);
  if (screen == logFields.briefingScreen || screen == logFields.purchaseScreen || screen == logFields.labScreen) {
    auto* spare = new lPort;
    (events.MPlayer == nullptr ? logFields.mainPicture : logFields.mainPictureMP)->copyTo(screen->lport()->frame(), 2, 0x10, 0);
    copyPicture(logFields.briefingPicture, screen, 0x22);
    copyPicture(logFields.purchasePicture, screen, 0x34);
    copyPicture(logFields.repairPicture, screen, 0x46);
    if (screen == logFields.briefingScreen) {
      copyPicture(logFields.briefingCurrent, screen, 0x22);
    } else if (screen == logFields.purchaseScreen) {
      copyPicture(logFields.purchaseCurrent, screen, 0x34);
    } else {
      copyPicture(logFields.repairCurrent, screen, 0x46);
    }
    freePort(spare);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006fce70 ?transition@Logistics@@QAEXPAVlPort@@0H@Z (Logistics::transition)
void Logistics::transition(lPort* from, lPort* to, int32_t direction) {
  auto* layer = new lObject;
  layer->lObject::init(0xd3, 0x10, from->width(), from->height(), nullptr, nullptr);
  logFields.currentScreen->addChild(layer);
  layer->ShowGUIWindow(1);
  layer->setDepth(100);
  lPort* port = layer->lport();
  logGenHooks.playSample(0x36);
  const uint32_t frequency = logScreenHooks.frequency();
  float elapsed = 0.0f;
  if (direction == 0) {
    double sum = 0.0;
    do {
      const uint32_t start = logScreenHooks.counter();
      from->copyTo(port->frame(), 0, 0, 1);
      const int32_t offset = crt_ftol(double(elapsed) * 4.0 * double(from->width()));  // UPGRADE (widescreen): docs/widescreen-screens.md
      VFX_pane_copy(to->frame(), from->width() - offset, 0, port->frame(), 0, 0, -1);  // UPGRADE (widescreen): docs/widescreen-screens.md
      logGenHooks.updateDisplay();
      const uint32_t end = logScreenHooks.counter();
      sum = double(end - start) / double(int32_t(frequency)) + double(elapsed);
      elapsed = float(sum);
    } while (x87Below(sum, 0.25));  // 0x6fcfb2 (C0)
  } else {
    double sum = 0.0;
    do {
      const uint32_t start = logScreenHooks.counter();
      to->copyTo(port->frame(), 0, 0, 1);
      const int32_t offset = crt_ftol(double(elapsed) * 4.0 * double(from->width()));  // UPGRADE (widescreen): docs/widescreen-screens.md
      VFX_pane_copy(from->frame(), offset, 0, port->frame(), 0, 0, -1);
      logGenHooks.updateDisplay();
      const uint32_t end = logScreenHooks.counter();
      sum = double(end - start) / double(int32_t(frequency)) + double(elapsed);
      elapsed = float(sum);
    } while (x87Below(sum, 0.25));  // 0x6fd062 (C0)
  }
  layer->destroy();
  delete layer;
}

namespace {
void showTicker(Ticker* ticker, lObject* screen) {
  if (ticker->parent != nullptr) ticker->parent->removeChild(ticker);
  screen->addChild(ticker);
  ticker->setPort(screen->lport());
  ticker->setPos(3, 3);
}

void moveNetworkWindow(lObject* screen) {
  aObject* window = logFields.networkWindow;
  window->parent->removeChild(window);
  screen->addChild(window);
  window->setDepth(100);
  window->draw();
}

void copyView(ScrollPane* pane, lPort* tmp, lPort* target) {
  VFX_pane_wipe(tmp->frame(), 0xff);
  VFX_pane_copy(pane->lport()->frame(), 0, pane->getScrollOffset(), tmp->frame(), 0, 0, -1);
  tmp->copyTo(target->frame(), 0, 1, 1);
  pane->barPort->copyTo(target->frame(), target->width() - 0xe, 1, 1);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006f3780 ?setUpPurchaseScreen@Logistics@@QAEJH@Z (Logistics::setUpPurchaseScreen)
int32_t Logistics::setUpPurchaseScreen(int32_t slide) {
  BriefingScreen* briefing = logFields.briefingScreen;
  briefing->StopSmackerMovies();
  application->SetCurrentCursor(0);
  LogInvScreen* purchase = logFields.purchaseScreen;
  if (events.MPlayer != nullptr) {
    if (briefing->chatTimer == 0) {
      if (purchase->timerOn != 0) {
        application->RemoveTimer(purchase, 7);
        static_cast<LogInvScreen*>(logFields.labScreen)->timerOn = 0;
      }
    } else if (purchase->timerOn == 0) {
      application->AddTimer(purchase, 7, 0xfa, 0, 0, 0);
      purchase->timerOn = 1;
    }
  }
  aObject* previous = logFields.currentScreen;
  if (previous != nullptr) showLogScreen(0, 0);
  showTicker(logFields.ticker, purchase);
  logFields.currentScreen = purchase;
  logFields.screenState = 2;
  if (logScreenHooks.drawPurchaseBackground) logScreenHooks.drawPurchaseBackground(purchase);
  drawScreenButtons();
  if (logFields.inventoryMode >= 0 && logFields.inventoryMode <= 3) {
    if (logScreenHooks.setUpInventory) logScreenHooks.setUpInventory(purchase, logFields.inventoryMode);
    if (logScreenHooks.setUpPurchase) logScreenHooks.setUpPurchase(purchase, logFields.inventoryMode);
  }
  if (events.MPlayer != nullptr) moveNetworkWindow(purchase);
  showLogScreen(1, previous == logFields.labScreen || previous == logFields.briefingScreen ? 0 : 1);
  if (slide != 0) {
    lPort* to = logFields.transitionTo;
    lPort* from = logFields.transitionFrom;
    VFX_pane_wipe(to->frame(), 0x10);
    VFX_pane_wipe(from->frame(), 0x10);
    ScrollPane* pane = purchase->pane;
    if (pane->backPort != nullptr) pane->backPort->copyTo(to->frame(), 0, 1, 1);
    auto* tmp = new lPort;
    tmp->init(pane->width(), pane->height(), 1);
    copyView(pane, tmp, to);
    int32_t direction;
    if (previous == logFields.labScreen) {
      ScrollPane* labPane = static_cast<LogInvScreen*>(logFields.labScreen)->pane;
      if (labPane->backPort != nullptr) labPane->backPort->copyTo(from->frame(), 0, 1, 1);
      copyView(labPane, tmp, from);
      direction = 1;
    } else {
      VFX_pane_copy(logFields.briefingScreen->lport()->frame(), 0xd3, 0x10, from->frame(), 0, 0, -1);
      direction = 0;
    }
    freePort(tmp);
    pane->ShowGUIWindow(0);
    transition(from, to, direction);
    pane->ShowGUIWindow(1);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006f43f0 ?setUpRepairScreen@Logistics@@QAEJH@Z (Logistics::setUpRepairScreen)
int32_t Logistics::setUpRepairScreen(int32_t slide) {
  BriefingScreen* briefing = logFields.briefingScreen;
  briefing->StopSmackerMovies();
  application->SetCurrentCursor(0);
  auto* lab = static_cast<LogInvScreen*>(logFields.labScreen);
  if (events.MPlayer != nullptr) {
    if (briefing->chatTimer == 0) {
      if (lab->timerOn != 0) {
        application->RemoveTimer(lab, 8);
        lab->timerOn = 0;
      }
    } else if (lab->timerOn == 0) {
      application->AddTimer(lab, 8, 0xfa, 0, 0, 0);
      lab->timerOn = 1;
    }
  }
  aObject* previous = logFields.currentScreen;
  if (previous != nullptr) showLogScreen(0, 0);
  showTicker(logFields.ticker, lab);
  logFields.currentScreen = lab;
  logFields.screenState = 4;
  if (logScreenHooks.drawRepairBackground) logScreenHooks.drawRepairBackground(lab);
  drawScreenButtons();
  if (logFields.inventoryMode >= 0 && logFields.inventoryMode <= 3 && logScreenHooks.setUpInventory)
    logScreenHooks.setUpInventory(lab, logFields.inventoryMode);
  if (lab->selectedMech == nullptr && lab->selectedVehicle == nullptr) {
    if (logFields.mechsB == nullptr) {
      if (logFields.vehiclesB != nullptr && logScreenHooks.selectVehicle)
        logScreenHooks.selectVehicle(lab, logFields.vehiclesB->head);
    } else if (logScreenHooks.selectMech) {
      logScreenHooks.selectMech(lab, logFields.mechsB->head);
    }
  }
  if (events.MPlayer != nullptr) moveNetworkWindow(lab);
  showLogScreen(1, previous == logFields.purchaseScreen || previous == logFields.briefingScreen ? 0 : 1);
  if (slide != 0) {
    lPort* to = logFields.transitionTo;
    lPort* from = logFields.transitionFrom;
    VFX_pane_wipe(to->frame(), 0x10);
    VFX_pane_wipe(from->frame(), 0x10);
    ScrollPane* pane = lab->pane;
    if (pane->backPort != nullptr) pane->backPort->copyTo(to->frame(), 1, 1, 1);
    auto* tmp = new lPort;
    ScrollPane* purchasePane = logFields.purchaseScreen->pane;
    tmp->init(purchasePane->width(), purchasePane->height(), 1);
    copyView(pane, tmp, to);
    if (previous == logFields.purchaseScreen) {
      if (purchasePane->backPort != nullptr) purchasePane->backPort->copyTo(from->frame(), 0, 1, 1);
      copyView(purchasePane, tmp, from);
    } else {
      VFX_pane_copy(logFields.briefingScreen->lport()->frame(), 0xd3, 0x10, from->frame(), 0, 0, -1);
    }
    pane->ShowGUIWindow(0);
    freePort(tmp);
    transition(from, to, 0);
    pane->ShowGUIWindow(1);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006f3dc0 ?setUpBriefingScreen@Logistics@@QAEJH@Z (Logistics::setUpBriefingScreen)
int32_t Logistics::setUpBriefingScreen(int32_t slide) {
  application->SetCurrentCursor(0);
  aObject* previous = logFields.currentScreen;
  if (previous != nullptr) showLogScreen(0, 0);
  BriefingScreen* briefing = logFields.briefingScreen;
  showTicker(logFields.ticker, briefing);
  briefing->setUpDeploy();
  auto* tmp = new lPort;
  tmp->init(0x32, 0x2c, 1);
  VFX_pane_wipe(tmp->frame(), 0x10);
  for (int32_t row = 0; row < 12; row += 4) {
    for (int32_t column = 0; column < 4; ++column) {
      const int32_t slot = row + column;
      if (deployFlagAt(slot) != 0 && logFields.deployedMech[slot][0] == logFields.deployedMech[slot][1])
        VFX_pane_copy(tmp->frame(), 0, 0, briefing->lport()->frame(), briefing->slots[slot].left, briefing->slots[slot].top, -1);
    }
  }
  tmp->destroy();
  tmp->init(0x1aa, 0x6e, 1);
  VFX_pane_wipe(tmp->frame(), 0x10);
  VFX_pane_copy(tmp->frame(), 0, 0, briefing->lport()->frame(), 0xd3, 0x16f, -1);
  freePort(tmp);
  logFields.currentScreen = briefing;
  logFields.screenState = 3;
  showLogScreen(1, previous == logFields.labScreen || previous == logFields.purchaseScreen ? 0 : 1);
  briefing = logFields.briefingScreen;
  briefing->field5c8 = 0;
  briefing->setUpMission();
  briefing->missionPane->setScrollPos(0.0f);
  briefing->mechPane->setScrollPos(0.0f);
  briefing->calcTonnages();
  drawScreenButtons();
  if (events.MPlayer == nullptr) {
    logFields.chatWindow->ShowGUIWindow(0);
  } else {
    LogChatWindow* chat = logFields.chatWindow;
    if (chat->parent != briefing) {
      chat->resize(0xe7);
      if (chat->parent != nullptr) chat->parent->removeChild(chat);
      briefing->addChild(chat);
      chat->moveTo(2, 0x65, 0);
    }
    moveNetworkWindow(briefing);
    if (briefing->chatTimer != 0 && briefing->field4d4 == 0) {
      application->AddTimer(briefing, 5, 500, 0, 0, 0);
      briefing->field4d4 = 1;
    }
    briefing->setUpOperation();
  }
  briefing = logFields.briefingScreen;
  if (briefing->shownBox != nullptr) {
    briefing->removeChild(briefing->shownBox);
    briefing->shownBox = nullptr;
  }
  ScrollPane* mechPane = briefing->mechPane;
  if (mechPane->numberOfChildren() != 0) {
    auto* block = static_cast<MechBriefBlock*>(mechPane->child(0));
    BriefingBox* box = block->mech == nullptr ? static_cast<BriefingBox*>(block->vehicle->briefingBox)
                                              : static_cast<BriefingBox*>(block->mech->briefingBox);
    briefing->addChild(box);
    briefing->shownBox = box;
    box->drawBackground();
  }
  if (slide != 0) {
    lPort* to = logFields.transitionTo;
    lPort* from = logFields.transitionFrom;
    VFX_pane_copy(briefing->lport()->frame(), 0xd3, 0x10, to->frame(), 0, 0, -1);
    VFX_pane_wipe(from->frame(), 0x10);
    auto* spare = new lPort;
    ScrollPane* purchasePane = logFields.purchaseScreen->pane;
    spare->init(purchasePane->width(), purchasePane->height(), 1);
    VFX_pane_wipe(spare->frame(), 0xff);
    ScrollPane* pane = previous == logFields.labScreen ? static_cast<LogInvScreen*>(logFields.labScreen)->pane : purchasePane;
    if (pane->backPort != nullptr) pane->backPort->copyTo(from->frame(), 1, 1, 1);
    copyView(pane, spare, from);
    freePort(spare);
    transition(from, to, 1);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006fc810 ?getCurrentMission@Logistics@@QAEXXZ (Logistics::getCurrentMission)
void Logistics::getCurrentMission() {
  auto* file = new FitIniFile;
  FullPathFileName path;
  path.fullName = nullptr;
  const char* name = events.MPlayer == nullptr ? events.mission->scenarios[events.mission->scenarioId] : logFields.networkMission;
  path.init(missionPath, name, ".fit");
  if (file->open(path.fullName, READ, 0x32) != 0) return;
  Assert(file->seekBlock("Campaign") == 0, 0, " Could not find Campaign block in mission file ", nullptr);
  Assert(file->readIdLong("MaxTonnage", maxDeployTonnage) == 0, 0, " Could not find MaxTonnage variable in mission file ", nullptr);
  char briefingFile[128];
  char text[256];
  char key[32];
  int32_t result;
  if (events.MPlayer == nullptr) {
    result = file->readIdString("BriefingFile", briefingFile, 0x7f);
  } else {
    // FIX (A): docs/fixes.md (Logistics::getCurrentMission): a home team of no players divides by zero in the original
    const int32_t homeTeam = networkHomeTeamCount();  // 0x006fc8f6
    if (homeTeam != 0) maxDeployTonnage = maxDeployTonnage / homeTeam;
    std::snprintf(key, sizeof key, "%s", networkTeam() == 0 ? "ISBriefingFile" : "ClanBriefingFile");
    result = file->readIdString(key, briefingFile, 0x7f);
  }
  Assert(result == 0, 0, " Could not find BriefingFile variable in mission file ", nullptr);
  BriefingScreen* briefing = logFields.briefingScreen;
  const int32_t paneWidth = briefing->missionPane->width();
  std::snprintf(text, sizeof text, "%s%s", missionPath, briefingFile);
  int32_t textHeight = application->smuti.init(text, nullptr, paneWidth - 0x11);
  auto* picture = new lPort;
  if (textHeight < 0xbf) textHeight = 0xbf;
  picture->init(paneWidth - 0x11, textHeight, 1);
  VFX_pane_wipe(picture->frame(), 0xff);
  application->smuti.init(text, picture, 0);
  lPort* old = briefing->missionPort;
  if (old != nullptr) freePort(old);
  auto* missionPort = new lPort;
  briefing->missionPort = missionPort;
  missionPort->init(0xb3, textHeight + 10, 1);
  VFX_pane_wipe(missionPort->frame(), 0x10);
  VFX_pane_copy(picture->frame(), 0, 0, missionPort->frame(), 2, 2, -1);
  freePort(picture);
  Assert(file->readIdString("MapFile", text, 0xff) == 0, 0, " Could not find MapFile variable in mission file ", nullptr);
  if (logFields.missionName != nullptr) logisticsHeap->free(const_cast<char*>(logFields.missionName));
  const size_t length = std::strlen(text) + 1;
  char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(length)));
  logFields.missionName = copy;
  std::memcpy(copy, text, length);
  int32_t zones;
  Assert(file->readIdLong("NumDropZones", zones) == 0, 0, " Could not read NumDropZones variable in mission file ", nullptr);
  if (events.MPlayer == nullptr) std::memset(logFields.deploySlot, 0, 12 * sizeof(int32_t));
  Assert(zones < 7, 0, "Too many drop zones", nullptr);
  for (int32_t zone = 0; zone < zones; ++zone) {
    if (zone >= 6) break;  // FIX (A): docs/fixes.md (Logistics::getCurrentMission): the original goes on past its zone arrays
    std::snprintf(text, sizeof text, "DropZone%d", zone);
    file->seekBlock(text);
    int32_t slots;
    Assert(file->readIdLong("NumSlots", slots) == 0, 0, " Could not read NumSlots variable in mission file ", nullptr);
    if (events.MPlayer == nullptr && slots > 0) {
      for (int32_t k = 0; k < slots; ++k) setDeployFlag(zone * 4 + k);
    }
    float x, y;
    Assert(file->readIdFloat("PositionX", x) == 0, 0, " Could not read PositionX variable in mission file ", nullptr);
    logFields.setMpPosition(zone * 2, x);
    Assert(file->readIdFloat("PositionY", y) == 0, 0, " Could not read PositionY variable in mission file ", nullptr);
    logFields.setMpPosition(zone * 2 + 1, y);
    for (int32_t k = 0; k < 4; ++k) {
      if (events.MPlayer == nullptr && deployFlagAt(zone * 4 + k) == 0) break;
      float* offset = logFields.dropOffset[zone * 4 + k];
      std::snprintf(text, sizeof text, "OffsetX%d", k);
      Assert(file->readIdFloat(text, offset[0]) == 0, 0, " Could not read OffsetX block in mission file ", nullptr);
      std::snprintf(text, sizeof text, "OffsetY%d", k);
      Assert(file->readIdFloat(text, offset[1]) == 0, 0, " Could not read OffsetY block in mission file ", nullptr);
      std::snprintf(text, sizeof text, "Rotation%d", k);
      Assert(file->readIdFloat(text, offset[2]) == 0, 0, " Could not read Rotation block in mission file ", nullptr);
    }
  }
  file->close();
  delete file;
  briefing->drawBackground();
}
