#include "Lib/Heap.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/lport.h"
#include "logistics/ticker.h"
#include "mission/mission.h"
#include "Sound/soundsys.h"

namespace {
void freeText(const char*& slot) {
  logisticsHeap->free(const_cast<char*>(slot));
  slot = nullptr;
}

void deletePort(lPort*& port) {
  if (port != nullptr) delete port;
  port = nullptr;
}

void deleteScreen(aObject*& screen) {
  if (screen != nullptr) {
    delete screen;
    screen = nullptr;
  }
}

void destroyThenDelete(aObject*& screen) {
  if (screen != nullptr) {
    screen->destroy();
    delete screen;
    screen = nullptr;
  }
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006f0d90 ?destroy@Logistics@@QAEXXZ (Logistics::destroy)
// FIX (A): docs/fixes.md (Logistics::destroy).
void Logistics::destroy() {
  lPort** u = logFields.unnamedPorts;
  if (logFields.networkWindow != nullptr) {
    delete logFields.networkWindow;
    logFields.networkWindow = nullptr;
  }
  if (logFields.ticker != nullptr) {
    delete logFields.ticker;
    logFields.ticker = nullptr;
  }
  if (logFields.chatWindow != nullptr) {
    logFields.chatWindow->destroy();
    delete logFields.chatWindow;
    logFields.chatWindow = nullptr;
  }
  if (logFields.requiredAssigned != 0 && logScreenHooks.destroyMultiplayer) logScreenHooks.destroyMultiplayer();
  if (logFields.campaignBriefing != nullptr) {
    logisticsHeap->free(logFields.campaignBriefing);
    logFields.campaignBriefing = nullptr;
  }
  if (logFields.movieName != nullptr) freeText(logFields.movieName);
  for (lPort** port : {&u[P10e8], &u[P1108], &u[P110c], &u[P1118], &u[P1110], &u[P1114], &u[P111c], &u[P1120], &u[P1124], &u[P1128],
                       &u[P112c], &logFields.transitionTo, &logFields.transitionFrom, &logFields.mainPicture, &logFields.mainHover,
                       &u[P1140], &logFields.mainPictureMP, &logFields.mainHoverMP, &u[P114c], &logFields.briefingPicture,
                       &u[P1154], &logFields.briefingCurrent, &logFields.purchasePicture, &logFields.purchaseHover,
                       &logFields.purchaseCurrent, &logFields.repairPicture, &logFields.repairHover, &logFields.repairCurrent,
                       &logFields.blankInfo[0], &logFields.blankInfo[1], &logFields.blankInfo[2], &logFields.blankInfo[3]})
    deletePort(*port);
  for (int32_t i = 0; i < 24; ++i) {
    logisticsHeap->free(logFields.shapes510[i]);
    logFields.shapes510[i] = nullptr;
    logisticsHeap->free(logFields.mechShapes[i]);
    logFields.mechShapes[i] = nullptr;
  }
  for (int32_t i = 0; i < 35; ++i) {
    logisticsHeap->free(logFields.shapes570[i]);
    logFields.shapes570[i] = nullptr;
    logisticsHeap->free(logFields.vehicleShapes[i]);
    logFields.vehicleShapes[i] = nullptr;
  }
  deletePort(u[P1100]);
  deletePort(u[P1104]);
  if (logFields.lobbyScreen != nullptr) {
    events.screenWindow->removeChild(logFields.lobbyScreen);
    delete logFields.lobbyScreen;
    logFields.lobbyScreen = nullptr;
  }
  if (logFields.reusableDialog != nullptr) {
    logFields.reusableDialog->destroy();
    delete logFields.reusableDialog;
    logFields.reusableDialog = nullptr;
  }
  destroyThenDelete(logFields.dialog18ac);
  destroyThenDelete(logFields.dialog18b0);
  if (logFields.missionName != nullptr) freeText(logFields.missionName);
  deletePort(u[P10ec]);
  logFields.currentScreen = nullptr;
  if (logFields.vehiclesA != nullptr) {
    logFields.vehiclesA->destroy();
    delete logFields.vehiclesA;
    logFields.vehiclesA = nullptr;
  }
  if (logFields.vehiclesB != nullptr && events.MPlayer == nullptr) {
    logFields.vehiclesB->destroy();
    delete logFields.vehiclesB;
    logFields.vehiclesB = nullptr;
  }
  if (logFields.purchaseMechs != nullptr) {
    if (campaignHooks.deleteMechList) campaignHooks.deleteMechList(logFields.purchaseMechs);
    logFields.purchaseMechs = nullptr;
  }
  if (logFields.purchaseVehicles != nullptr) {
    if (campaignHooks.deleteVehicleList) campaignHooks.deleteVehicleList(logFields.purchaseVehicles);
    logFields.purchaseVehicles = nullptr;
  }
  if (logFields.purchaseComponents != nullptr) {
    logFields.purchaseComponents->destroy();
    delete logFields.purchaseComponents;
    logFields.purchaseComponents = nullptr;
  }
  if (logFields.purchasePilots != nullptr) {
    if (campaignHooks.destroyPilotList) campaignHooks.destroyPilotList(logFields.purchasePilots);
    else logFields.purchasePilots->destroy();
    delete logFields.purchasePilots;
    logFields.purchasePilots = nullptr;
  }
  if (logFields.inventory != nullptr) {
    logFields.inventory->destroy();
    delete logFields.inventory;
    logFields.inventory = nullptr;
  }
  if (logFields.idTable != nullptr) {
    ::operator delete(const_cast<uint32_t*>(logFields.idTable));
    logFields.idTable = nullptr;
  }
  if (logFields.warriorsA != nullptr) {
    logFields.warriorsA->destroy();
    delete logFields.warriorsA;
    logFields.warriorsA = nullptr;
  }
  if (logFields.mechsA != nullptr) {
    logFields.mechsA->destroy();
    delete logFields.mechsA;
    logFields.mechsA = nullptr;
  }
  if (logFields.warriorsB != nullptr) {
    logFields.warriorsB->destroy();
    delete logFields.warriorsB;
    logFields.warriorsB = nullptr;
  }
  if (logFields.mechsB != nullptr && events.MPlayer == nullptr) {
    logFields.mechsB->destroy();
    delete logFields.mechsB;
    logFields.mechsB = nullptr;
  }
  deletePort(logFields.inventoryPort[2]);
  deletePort(logFields.inventoryPort[0]);
  deletePort(logFields.inventoryPort[1]);
  deletePort(logFields.inventoryPort[3]);
  deleteScreen(reinterpret_cast<aObject*&>(logFields.briefingScreen));
  deleteScreen(reinterpret_cast<aObject*&>(logFields.purchaseScreen));
  deleteScreen(reinterpret_cast<aObject*&>(logFields.labScreen));
  deleteScreen(logFields.mainScreen);
  if (InDemo == 0) {
    logHoverTip = LogHoverTip();  // FIX (B): docs/fixes.md (ConnectScreen): the screen deletes the help's lines
    deleteScreen(logFields.screen4d0);
    deleteScreen(logFields.splashB);
    deleteScreen(logFields.screen4c4);
    deleteScreen(logFields.screen4bc);
    deleteScreen(logFields.splashA);
    deleteScreen(logFields.sessionScreen);
    deleteScreen(logFields.fileScreenC);
  }
  deleteScreen(logFields.fileScreenA);
  deleteScreen(logFields.fileScreenB);
  application->setCurrentObject(nullptr);
  if (logisticsHeap != nullptr) {
    if (logScreenHooks.deleteHeap) {
      logScreenHooks.deleteHeap(logisticsHeap);
    } else {
      delete logisticsHeap;
    }
  }
  logisticsHeap = nullptr;
  EmptyFile = nullptr;  // FIX (A): docs/fixes.md (Logistics::destroy)
}
