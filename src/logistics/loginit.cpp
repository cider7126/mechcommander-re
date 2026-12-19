#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "upgrades/widescreen/widescreen.h"
#include "crt/atol.h"
#include "HonorB.h"
#include "main.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Routines.h"
#include "Lib/aError.h"
#include "Object/mover.h"
#include "Object/warrior.h"
#include "Vfx/canvas.h"
#include "Vfx/vfx.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/display.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/loginit.h"
#include "logistics/logistics.h"
#include "logistics/ticker.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "Object/objtype.h"
#include "Sound/soundsys.h"

LogInitHooks logInitHooks;
int32_t multiPlayerColors[6];    // 0x00808618
int32_t numReadyRoomTimerTicks;  // 0x00808644

namespace {

void* newList(void* p, const char* message) {
  Assert(p != nullptr, 0, message, nullptr);
  return p;
}

lPort* newPortFromFile(const char* format, lPort*& slot, char* buf) {
  std::sprintf(buf, format, artPath);
  lPort* port = new lPort;
  slot = port;
  port->init(buf);
  return port;
}

void setUserName(lTextObject* text, const char* name) { text->setStringBuffer(name); }

lTextObject* textOf(aObject* element) { return static_cast<lTextObject*>(element); }
lScrollTextObject* scrollOf(aObject* element) { return static_cast<lScrollTextObject*>(element); }
lButton* buttonOf(aObject* element) { return static_cast<lButton*>(element); }

void openScreen(InitPrep& p, const char* name, const char* noFile, const char* noInit, MCSplashScreen* screen) {
  p.fitName.init(artPath, name, ".fit");
  uint32_t r = uint32_t(p.fit.open(p.fitName.fullName, READ, 0x32));
  Assert(r == 0, r, noFile, nullptr);
  r = uint32_t(screen->init(&p.fit));
  Assert(r == 0, r, noInit, nullptr);
  p.fit.close();
}
}

// MCX.EXE 2.99.7.2601 @ 0x006edbf0 ?MyGetUserName@@YAHPADPAK@Z (MyGetUserName)
// FIX (A): docs/fixes.md (Logistics::init).
int32_t MyGetUserName(char* name, uint32_t* size) {
  if (logInitHooks.registryPlayerName != nullptr && logInitHooks.registryPlayerName(name, size) == 0) return 1;
  if (logInitHooks.systemUserName != nullptr) return logInitHooks.systemUserName(name, size);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006edcc0 ?init@Logistics@@QAEXXZ (Logistics::init)
void Logistics::init() {
  InitPrep p;
  initBegin(p);
  initLists(p);
  initArt(p);
  initScreens(p);
  initMainScreen(p);
  if (InDemo == 0) {
    initLan(p);
    initModem(p);
    initSerial(p);
  }
  initFileScreens(p);
  initFiles(p);
  initInventory(p);
  initShapes(p);
  initTables(p);
  initPictures(p);
  initGameSys(p);
}

// MCX.EXE 2.99.7.2601 @ 0x006edcc0 (Logistics::init, section A)
// FIX (A): docs/fixes.md (Logistics::init): globalLogPtr is set by the caller (the facade has no address of its own).
void Logistics::initBegin(InitPrep& p) {
  (void)p;
  if (EmptyFile == nullptr) {
    char* text = static_cast<char*>(std::malloc(0xff));
    EmptyFile = text;
    cLoadString(thisInstance, 0x381, text, 0xfe);
  }
  logFields.movieRequested = 0;
  logFields.field18f8 = nullptr;
  logFields.currentScreen = nullptr;
  logFields.dragIcon = nullptr;
  logFields.purchaseMechs = nullptr;
  logFields.purchaseVehicles = nullptr;
  logFields.purchasePilots = nullptr;
  logFields.missionName = nullptr;
  logFields.inventoryMode = 0;
  logFields.missionNumber = -1;
  logFields.field008 = 1;
  logFields.warriorIdCounter = 1;
  ResourcePoints = -9999;
  logFields.campaignBriefing = nullptr;
  logFields.movieName = nullptr;
  logFields.mpWarriors = nullptr;
  logFields.networkWindow = nullptr;
  logFields.noTonnageLimit = 0;
  std::snprintf(missionAppName, sizeof missionAppName, "%s -- %s", appName, "Logistics");
  if (::display.setTitle != nullptr) ::display.setTitle(missionAppName);  // FIX (A): SetWindowTextA, docs/fixes.md (Display).
  std::strcpy(WindowTitle, missionAppName);
  UserHeap* heap = logInitHooks.makeHeap != nullptr ? logInitHooks.makeHeap() : new UserHeap;
  logisticsHeap = heap;
  if (logInitHooks.makeHeap == nullptr) {
    int32_t r = heap->init(LogisticsHeapSize, "logistics");
    Assert(r == 0, 0, " Could not allocate logistics heap ", nullptr);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006ede2a (Logistics::init, section B)
void Logistics::initLists(InitPrep& p) {
  (void)p;
  logisticsHeap->mallocFatals = 1;
  logFields.field238 = 0;
  logFields.screenState = 0;
  logFields.field008 = 0;
  logFields.transitionTo = new lPort;
  logFields.transitionTo->init(0x1ab + upgrades::widescreen::panelExtra(), 0x1ce, 1);  // UPGRADE (widescreen): docs/widescreen-screens.md
  logFields.transitionFrom = new lPort;
  logFields.transitionFrom->init(0x1ab + upgrades::widescreen::panelExtra(), 0x1ce, 1);
  for (int32_t slot = 0; slot < 12; ++slot) {
    logFields.deployedMech[slot][0] = -1;
    logFields.deployedMech[slot][1] = -1;
    logFields.dropOffset[slot][0] = 0;
    logFields.dropOffset[slot][1] = 0;
    logFields.dropOffset[slot][2] = 0;
  }
  for (int32_t i = 0; i < 12; ++i) logFields.deploySlot[i] = 0;
  logFields.chatColor[0] = 1;
  logFields.chatColor[1] = 3;
  logFields.chatColor[2] = 4;
  logFields.chatColor[3] = 2;
  logFields.chatColor[4] = 6;
  logFields.chatColor[5] = 5;
  logFields.mechsA = static_cast<LogMechList*>(newList(new LogMechList, "Could not initialize mech list"));
  logFields.warriorsA = static_cast<LogWarriorList*>(newList(new LogWarriorList, "Could not initialize warrior list"));
  logFields.warriorsB = static_cast<LogWarriorList*>(newList(new LogWarriorList, "Could not initialize assigndWarrior list"));
  logFields.vehiclesA = static_cast<LogVehicleList*>(newList(new LogVehicleList, "Could not initialize vehicles list"));
  for (void*& f : logFields.mpLists) f = nullptr;
  logFields.requiredAssigned = 0;
  logFields.defaultPlanningTime = 0xf0;
  logFields.planningTime = 0xf0;
  logFields.networkMission = nullptr;
  logFields.mechsB = static_cast<LogMechList*>(newList(new LogMechList, "Could not initialize assignedMech list"));
  logFields.vehiclesB = static_cast<LogVehicleList*>(newList(new LogVehicleList, "Could not initialize assignedVehicles list"));
  logFields.inventory = static_cast<InventoryList*>(newList(new InventoryList, "Could not initialize inventory list"));
  logFields.purchaseComponents =
      static_cast<InventoryList*>(newList(new InventoryList, "Could not initialize purchaseInventory list"));
}

// MCX.EXE 2.99.7.2601 @ 0x006ee125 (Logistics::init, section C)
void Logistics::initArt(InitPrep& p) {
  newPortFromFile("%slogart\\lsciim.tga", logFields.blankInfo[0], p.buf);
  newPortFromFile("%slogart\\lsciip.tga", logFields.blankInfo[1], p.buf);
  newPortFromFile("%slogart\\lsciic.tga", logFields.blankInfo[2], p.buf);
  newPortFromFile("%slogart\\lsciiv.tga", logFields.blankInfo[3], p.buf);
}

// MCX.EXE 2.99.7.2601 @ 0x006ee281 (Logistics::init, section D)
// FIX (A): docs/fixes.md (Logistics::init): the three screens of other stories come from logInitHooks.
void Logistics::initScreens(InitPrep& p) {
  (void)p;
  logFields.fileScreenA = new MCSplashScreen;
  logFields.fileScreenB = new MCSplashScreen;
  if (InDemo == 0) {
    LogChatWindow* chat = new LogChatWindow;
    logFields.chatWindow = chat;
    chat->init(7, 0x44, 0xbf, 0x101, 100000);
    chat->ShowGUIWindow(0);
    logFields.screen4d0 = new MCSplashScreen;
    logFields.screen4bc = new MCSplashScreen;
    logFields.splashB = new MCSplashScreen;
    logFields.screen4c4 = new MCSplashScreen;
    logFields.sessionScreen = logInitHooks.newSessionScreen != nullptr ? logInitHooks.newSessionScreen() : nullptr;
    logFields.splashA = new MCSplashScreen;
    logFields.fileScreenC = new MCSplashScreen;
  } else {
    logFields.chatWindow = nullptr;
    logFields.fileScreenC = nullptr;
    logFields.splashA = nullptr;
    logFields.screen4c4 = nullptr;
    logFields.splashB = nullptr;
    logFields.screen4bc = nullptr;
    logFields.screen4d0 = nullptr;
    logFields.sessionScreen = nullptr;
  }
  logFields.mainScreen = new MCSplashScreen;
  logFields.labScreen = logInitHooks.newRepairScreen != nullptr ? static_cast<lObject*>(logInitHooks.newRepairScreen()) : nullptr;
  BriefingScreen* briefing = new BriefingScreen;
  briefing->init();
  logFields.briefingScreen = briefing;
  p.purchase = logInitHooks.newPurchaseScreen != nullptr ? static_cast<LogInvScreen*>(logInitHooks.newPurchaseScreen()) : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006ee58a (Logistics::init, section E)
void Logistics::initMainScreen(InitPrep& p) {
  logFields.purchaseScreen = p.purchase;
  logFields.currentScreen = logFields.mainScreen;
  logFields.screenState = 1;
  openScreen(p, "mainScreen", " No Splash Screen FIT File ", " Unable to start splash screen ",
             static_cast<MCSplashScreen*>(logFields.mainScreen));
}

// MCX.EXE 2.99.7.2601 @ 0x006ee611 (Logistics::init, section F: the connect and LAN screens)
void Logistics::initLan(InitPrep& p) {
  char name[64];
  char format[256];
  char text[512];
  uint32_t size;
  openScreen(p, "mpscreen", " No Connection Screen FIT File ", " Unable to start connect screen ",
             static_cast<MCSplashScreen*>(logFields.screen4d0));
  auto* lan = static_cast<MCSplashScreen*>(logFields.splashB);
  openScreen(p, "lanscreen", " No LAN Screen FIT File ", " Unable to start lanScreen screen ", lan);
  lan->setEventRoutine(logInitHooks.lanScreen);
  aObject** e = lan->elements;
  size = 0x3f;
  e[3]->setEventRoutine(logInitHooks.playerList);
  scrollOf(e[3])->fontSize = 1;
  scrollOf(e[2])->fontSize = 1;
  aFont* font = guiFonts.medWhiteFont;
  textOf(e[10])->font = font;
  textOf(e[4])->font = font;
  textOf(e[11])->font = font;
  e[4]->setBackColor(0x10);
  e[10]->setBackColor(0x10);
  e[11]->setBackColor(0x10);
  textOf(e[4])->initBuffer(0x10, 0);
  textOf(e[10])->initBuffer(0x18, 0);
  const char* line;
  if (MyGetUserName(name, &size) == 0) {
    setUserName(textOf(e[4]), "Player");
    line = "Game";
  } else {
    setUserName(textOf(e[4]), name);
    cLoadString(thisInstance, 0x377, format, 0xfe);
    std::sprintf(text, format, name);
    textOf(e[10])->initBuffer(0x18, 0);
    line = text;
  }
  textOf(e[10])->setStringBuffer(line);
  textOf(e[11])->initBuffer(2, 3);
  textOf(e[11])->setStringBuffer("6");
  buttonOf(e[6])->disabled = 1;
  e[6]->draw();
  static_cast<MCSplashScreen*>(logFields.splashB)->showBlock(0);
}

// MCX.EXE 2.99.7.2601 @ 0x006ee86d (Logistics::init, section G: the modem screen)
void Logistics::initModem(InitPrep& p) {
  char name[64];
  uint32_t size;
  auto* modem = static_cast<MCSplashScreen*>(logFields.screen4c4);
  openScreen(p, "modem", " No modem Screen FIT File ", " Unable to start modemScreen screen ", modem);
  modem->setEventRoutine(logInitHooks.modemScreen);
  aFont* font = guiFonts.medWhiteFont;
  aObject** e = modem->elements;
  size = 0x3f;
  textOf(e[4])->font = font;
  textOf(e[5])->font = font;
  e[4]->setBackColor(0x10);
  e[5]->setBackColor(0x10);
  textOf(e[4])->initBuffer(0x10, 0);
  textOf(e[5])->initBuffer(0x18, 0);
  const char* line = MyGetUserName(name, &size) == 0 ? "Player" : name;
  textOf(e[4])->setStringBuffer(line);
  lScrollTextObject* list = scrollOf(modem->elements[10]);
  list->fontSize = 1;
  list->highlightColor[0] = 0x14;
  list->highlightLine[0] = 0;
  list->setEventRoutine(logInitHooks.modemList);
  modem->showBlock(0);
}

// MCX.EXE 2.99.7.2601 @ 0x006ee9bf (Logistics::init, section H: the serial and ready room screens)
void Logistics::initSerial(InitPrep& p) {
  char name[64];
  uint32_t size;
  auto* serial = static_cast<MCSplashScreen*>(logFields.screen4bc);
  openScreen(p, "serial", " No modem Screen FIT File ", " Unable to start modemScreen screen ", serial);
  aObject** e = serial->elements;
  size = 0x3f;
  textOf(e[4])->font = guiFonts.medWhiteFont;
  e[4]->setBackColor(0x10);
  textOf(e[4])->initBuffer(0x10, 0);
  textOf(e[4])->setStringBuffer(MyGetUserName(name, &size) == 0 ? "Player" : name);
  textOf(e[5])->font = guiFonts.medWhiteFont;
  e[5]->setBackColor(0x10);
  textOf(e[5])->initBuffer(2, 1);
  e[5]->setEventRoutine(logInitHooks.comPortText);
  textOf(e[5])->setStringBuffer("1");
  static_cast<MCSplashScreen*>(logFields.screen4bc)->setEventRoutine(logInitHooks.serialScreen);
  auto* ready = static_cast<MCSplashScreen*>(logFields.splashA);
  openScreen(p, "readyroom", " No Ready Room Screen FIT File ", " Unable to start readyRoomScreen ", ready);
  aObject** r = ready->elements;
  r[3]->setEventRoutine(logInitHooks.readyRoomPlayerList);
  scrollOf(r[3])->fontSize = 1;
  buttonOf(r[2])->disabled = 1;
  r[2]->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006eeb94 (Logistics::init, section I: the load, save and preferences screens)
void Logistics::initFileScreens(InitPrep& p) {
  p.loadName.init(artPath, "loadScreen", ".fit");
  uint32_t r = uint32_t(p.loadFit.open(p.loadName.fullName, READ, 0x32));
  Assert(r == 0, r, " No Load Screen FIT File ", nullptr);
  auto* load = static_cast<MCSplashScreen*>(logFields.fileScreenA);
  r = uint32_t(load->init(&p.loadFit));
  Assert(r == 0, r, " Unable to start load screen ", nullptr);
  load->setEventRoutine(logInitHooks.loadSaveScreen);
  p.saveName.init(artPath, "saveScreen", ".fit");
  r = uint32_t(p.saveFit.open(p.saveName.fullName, READ, 0x32));
  Assert(r == 0, r, " No Save Screen FIT File ", nullptr);
  auto* save = static_cast<MCSplashScreen*>(logFields.fileScreenB);
  r = uint32_t(save->init(&p.saveFit));
  Assert(r == 0, r, " Unable to start save screen ", nullptr);
  save->setEventRoutine(logInitHooks.loadSaveScreen);
  if (InDemo == 0) {
    FullPathFileName prefName;
    prefName.init(artPath, "prefScreen", ".fit");
    FitIniFile prefFit;
    r = uint32_t(prefFit.open(prefName.fullName, READ, 0x32));
    Assert(r == 0, r, " No Save Screen FIT File ", nullptr);
    auto* pref = static_cast<MCSplashScreen*>(logFields.fileScreenC);
    r = uint32_t(pref->init(&prefFit));
    Assert(r == 0, r, " Unable to start save screen ", nullptr);
    pref->setEventRoutine(logInitHooks.prefScreen);
    // FIX (A): docs/fixes.md (Logistics::init): no session screen reads as nothing to place.
    // UPGRADE (widescreen): docs/widescreen-screens.md
    if (logFields.sessionScreen != nullptr) logFields.sessionScreen->init(0, 0, 0x280 + upgrades::widescreen::panelExtra(), 0x1e0, nullptr);
  }
  showLogScreen(0, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006eed69 (Logistics::init, section J: the temp folder and the two name lists)
void Logistics::initFiles(InitPrep& p) {
  std::sprintf(saveTempPath, "%stemp\\", savePath);
  std::sprintf(p.buf, "%slogart\\comp.rsp", artPath);
  File* file = new File;
  int32_t r = file->open(p.buf, READ, 0x32);
  Assert(r == 0, 0, " could not open componant name file ", nullptr);
  logFields.idCount = 1;
  for (;;) {
    file->readLine(reinterpret_cast<uint8_t*>(p.buf), 0x28);
    if (file->eof() != 0) break;
    ++logFields.idCount;
  }
  auto* table = static_cast<uint32_t*>(::operator new(size_t(logFields.idCount) << 2));
  logFields.idTable = table;
  memclear(table, logFields.idCount);
  file->seek(0, 0);
  for (int32_t i = 0; i < logFields.idCount; ++i) {
    file->readLine(reinterpret_cast<uint8_t*>(p.buf), 0x28);
    table[i] = uint32_t(crtAtol(p.buf));
  }
  file->close();
  std::sprintf(p.buf, "%sobjsort.rsp", objectPath);
  r = file->open(p.buf, READ, 0x32);
  Assert(r == 0, 0, " could not open object sort file ", nullptr);
  for (int32_t i = 0; i < 0x100; ++i) {
    file->readLine(reinterpret_cast<uint8_t*>(p.buf), 0xfe);
    logFields.itemValue[i] = crtAtol(p.buf);
  }
  file->close();
  delete file;
}

// MCX.EXE 2.99.7.2601 @ 0x006eef3b (Logistics::init, section K: the inventory's picture, the ticker and the dialogs)
void Logistics::initInventory(InitPrep& p) {
  lPort* picture = new lPort;
  logFields.inventoryPicture = picture;
  logFields.unnamedPorts[P10ec] = picture;
  std::sprintf(p.buf, "%slogart\\invblock.tga", artPath);
  picture->init(p.buf);
  for (lPort*& port : logFields.inventoryPort) port = nullptr;
  Ticker* ticker = new Ticker;
  logFields.ticker = ticker;
  ticker->init(3, 3, 0xcd, 1, static_cast<lObject*>(logFields.currentScreen)->lport());
  logFields.currentScreen->addChild(ticker);
  ticker->setFont(guiFonts.medWhiteFont);
  ticker->bringToFront(0);
  ticker->ShowGUIWindow(1);
  lPort* back = new lPort;
  back->init(0xcd, guiFonts.medWhiteFont->height(), 1);
  VFX_pane_wipe(back->frame(), 0xed);
  ticker->setBackPane(back);
  delete back;
  auto* purchase = new PurchaseDlg;
  purchase->LogDialogBox::init(0xe5, 0xa2, 0xb5, 0x9c);
  logFields.lobbyScreen = purchase;
  events.screenWindow->addChild(purchase);
  auto* first = new ReusableDialog;
  logFields.reusableDialog = first;
  first->init(0, 0, 4, 4, nullptr);
  events.screenWindow->addChild(first);
  auto* second = new ReusableDialog;
  logFields.dialog18ac = second;
  second->init(0, 0, 4, 4, nullptr);
  events.screenWindow->addChild(second);
  auto* refit = new RefitDialog;
  logFields.dialog18b0 = refit;
  refit->init(0, 0, 4, 4, nullptr);
  events.screenWindow->addChild(refit);
  lPort* tall = new lPort;
  logFields.unnamedPorts[P1100] = tall;
  tall->init(0x3d, 0xc, 1);
  VFX_pane_wipe(tall->frame(), 0x10);
  lPort* wide = new lPort;
  logFields.unnamedPorts[P1104] = wide;
  wide->init(0x32, 0xc, 1);
  VFX_pane_wipe(wide->frame(), 0x10);
  newPortFromFile("%slogart\\lsrupm00.tga", logFields.unnamedPorts[P10e8], p.buf);
}

// MCX.EXE 2.99.7.2601 @ 0x006ef3b8 (Logistics::init, section L: the mech and vehicle shapes)
void Logistics::initShapes(InitPrep& p) {
  // FIX (A): VFX reads only registered shape tables (docs/sprites.md). Logistics::destroy releases them.
  File* file = new File;
  for (int32_t i = 0; i < 0x18; ++i) {
    std::sprintf(p.buf, "%smechrep%02d.shp", artPath, i);
    uint32_t r = uint32_t(file->open(p.buf, READ, 0x32));
    Assert(r == 0, r, "could not open mechrep shape file", nullptr);
    uint32_t length = file->getLength();
    void* block = logisticsHeap->malloc(length);
    logFields.shapes510[i] = block;
    Assert(block != nullptr, 0, "Not enough memory for mechrep buffer", nullptr);
    uint32_t got = uint32_t(file->read(static_cast<uint8_t*>(block), int32_t(length)));
    Assert(got == length, 0, "unexpected mechrep size", nullptr);
    if (got == length) sprites::registerTable(block, length);
    file->close();
    std::sprintf(p.buf, "%smi%02d.shp", artPath, i);
    r = uint32_t(file->open(p.buf, READ, 0x32));
    Assert(r == 0, r, "could not open mechicon shape file", nullptr);
    length = file->getLength();
    block = logisticsHeap->malloc(length);
    logFields.mechShapes[i] = block;
    Assert(block != nullptr, 0, "Not enough memory for mechrep buffer", nullptr);
    got = uint32_t(file->read(static_cast<uint8_t*>(block), int32_t(length)));
    Assert(got == length, 0, "unexpected mechicon size", nullptr);
    if (got == length) sprites::registerTable(block, length);
    file->close();
  }
  for (int32_t i = 0; i < 0x23; ++i) {
    std::sprintf(p.buf, "%svr1%02d.shp", artPath, i);
    if (file->open(p.buf, READ, 0x32) == 0) {
      uint32_t length = file->getLength();
      void* block = logisticsHeap->malloc(length);
      logFields.shapes570[i] = block;
      Assert(block != nullptr, 0, "Not enough memory for mechrep buffer", nullptr);
      uint32_t got = uint32_t(file->read(static_cast<uint8_t*>(block), int32_t(length)));
      Assert(got == length, 0, "unexpected vhclrep size", nullptr);
      if (got == length) sprites::registerTable(block, length);
      file->close();
      std::sprintf(p.buf, "%svi1%02d.shp", artPath, i);
      if (file->open(p.buf, READ, 0x32) == 0) {
        length = file->getLength();
        block = logisticsHeap->malloc(length);
        logFields.vehicleShapes[i] = block;
        Assert(block != nullptr, 0, "Not enough memory for mechrep buffer", nullptr);
        got = uint32_t(file->read(static_cast<uint8_t*>(block), int32_t(length)));
        Assert(got == length, 0, "unexpected vhclrep size", nullptr);
        if (got == length) sprites::registerTable(block, length);
        file->close();
      } else {
        logFields.vehicleShapes[i] = nullptr;
      }
    } else {
      logFields.shapes570[i] = nullptr;
      logFields.vehicleShapes[i] = nullptr;
    }
  }
  delete file;
}

// MCX.EXE 2.99.7.2601 @ 0x006ef6ed (Logistics::init, section M: the ten color tables)
void Logistics::initTables(InitPrep& p) {
  (void)p;
  static const struct {
    int32_t index;
    uint8_t value;
  } marks[10] = {{0xe8, 0xe8}, {0xe8, 0xf2}, {0xe8, 0xeb}, {0xe8, 0xef}, {0xe8, 0x13},
                 {0xe6, 0xe6}, {0xe6, 0xf1}, {0xe6, 0xf4}, {0xe6, 0xed}, {0xe6, 0x13}};
  for (int32_t t = 0; t < 10; ++t) {
    uint8_t* table = logFields.colorTable(t);
    std::memset(table, 0xff, 0x100);
    table[marks[t].index] = marks[t].value;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006ef7d5 (Logistics::init, section N: the pictures of the screens' buttons)
void Logistics::initPictures(InitPrep& p) {
  lPort** u = logFields.unnamedPorts;
  u[P1108] = new lPort;
  u[P110c] = new lPort;
  u[P1110] = new lPort;
  u[P1114] = new lPort;
  u[P1118] = new lPort;
  u[P111c] = new lPort;
  std::sprintf(p.buf, "%slogart\\lsrupm03.tga", artPath);
  u[P1108]->init(p.buf);
  std::sprintf(p.buf, "%slogart\\lsrupm01.tga", artPath);
  u[P110c]->init(p.buf);
  std::sprintf(p.buf, "%slogart\\lsrupm04.tga", artPath);
  u[P1110]->init(p.buf);
  std::sprintf(p.buf, "%slogart\\lsrupm02.tga", artPath);
  u[P1114]->init(p.buf);
  std::sprintf(p.buf, "%slogart\\lsrupm06.tga", artPath);
  u[P1118]->init(p.buf);
  std::sprintf(p.buf, "%slogart\\lsrupm07.tga", artPath);
  u[P111c]->init(p.buf);
  u[P1120] = new lPort;
  u[P1124] = new lPort;
  u[P1128] = new lPort;
  u[P112c] = new lPort;
  std::sprintf(p.buf, "%slogart\\lspcb05.tga", artPath);
  u[P1120]->init(p.buf);
  std::sprintf(p.buf, "%slogart\\lspcb07.tga", artPath);
  u[P1124]->init(p.buf);
  std::sprintf(p.buf, "%slogart\\lspcb06.tga", artPath);
  u[P1128]->init(p.buf);
  std::sprintf(p.buf, "%slogart\\lspcb09.tga", artPath);
  u[P112c]->init(p.buf);
  newPortFromFile("%slogart\\lscbn00.tga", logFields.mainPicture, p.buf);
  newPortFromFile("%slogart\\lscbh00.tga", logFields.mainHover, p.buf);
  newPortFromFile("%slogart\\lscbg00.tga", u[P1140], p.buf);
  newPortFromFile("%sbn_exit.tga", logFields.mainPictureMP, p.buf);
  newPortFromFile("%sbh_exit.tga", logFields.mainHoverMP, p.buf);
  newPortFromFile("%sbg_exit.tga", u[P114c], p.buf);
  newPortFromFile("%slogart\\lscbn01.tga", logFields.briefingPicture, p.buf);
  newPortFromFile("%slogart\\lscbh01.tga", u[P1154], p.buf);
  newPortFromFile("%slogart\\lscbg01.tga", logFields.briefingCurrent, p.buf);
  newPortFromFile("%slogart\\lscbn02.tga", logFields.purchasePicture, p.buf);
  newPortFromFile("%slogart\\lscbh02.tga", logFields.purchaseHover, p.buf);
  newPortFromFile("%slogart\\lscbg02.tga", logFields.purchaseCurrent, p.buf);
  newPortFromFile("%slogart\\lscbn03.tga", logFields.repairPicture, p.buf);
  newPortFromFile("%slogart\\lscbh03.tga", logFields.repairHover, p.buf);
  newPortFromFile("%slogart\\lscbg03.tga", logFields.repairCurrent, p.buf);
}

// MCX.EXE 2.99.7.2601 @ 0x006f00cf (Logistics::init, section O: gamesys.fit's warriors and colors, then the screen to show)
void Logistics::initGameSys(InitPrep& p) {
  FitIniFile sys;
  std::sprintf(p.buf, "%sgamesys.fit", missionPath);
  uint32_t r = uint32_t(sys.open(p.buf, READ, 0x32));
  Assert(r == 0, r, " Couldn't open gamesys.fit", nullptr);
  r = uint32_t(sys.seekBlock("Warrior"));
  Assert(r == 0, r, " Couldn't find Warrior block ", nullptr);
  r = uint32_t(sys.readIdFloat("SkillMax", MaxPilotSkill));
  Assert(r == 0, r, " Couldn't find SkillMax variable in Warrior block of gamesys.fit ", nullptr);
  r = uint32_t(sys.readIdFloat("SkillMin", MinPilotSkill));
  Assert(r == 0, r, " Couldn't find SkillMin variable in Warrior block of gamesys.fit ", nullptr);
  sys.readIdFloatArray("SkillWeightings", SkillWeightings, 4);
  r = uint32_t(sys.readIdFloatArray("WarriorRankScale", WarriorRankScale, 4));
  Assert(r == 0, r, " Couldn't find WarriorRankScale variable in Warrior block of gamesys.fit ", nullptr);
  r = uint32_t(sys.seekBlock("MultiPlayerColors"));
  Assert(r == 0, r, " Could not find Multiplayer Colors block ", nullptr);
  r = uint32_t(sys.readIdLongArray("mPlayerColors", multiPlayerColors, 6));
  Assert(r == 0, r, " Could not find multiplayer colors data ", nullptr);
  sys.close();
  numReadyRoomTimerTicks = 0;
  if (launchedFromLobby == 0 || events.MPlayer == nullptr || events.turn != 0) {
    logFields.screenState = 1;
    logFields.currentScreen = logFields.mainScreen;
  } else {
    logFields.currentScreen = logFields.splashA;
    logFields.screenState = 0xe;
    aObject* button = static_cast<MCSplashScreen*>(logFields.splashA)->elements[1];
    static_cast<lButton*>(button)->callback()->setExec(killTheGame);
  }
  showLogScreen(0, 0);
}
