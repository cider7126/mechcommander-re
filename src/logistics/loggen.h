#pragma once
#include <cstring>
#include <cstddef>
#include <cstdint>

#include "LinkUp/linkedlist.h"
#include "gui/events.h"
#include "gui/scrlpane.h"
#include "logistics/lport.h"

class FitIniFile;
class GenericScreen;
class UserHeap;
class InventoryList;
class DropSlot;
class LogMechList;
class LogVehicleList;
class LogWarriorList;
class BriefingScreen;
class DragIcon;
class ReusableDialog;
class Ticker;
class LogInvScreen;
class LogChatWindow;
struct PurMechList;
struct PurVehicleList;
struct PurPilotList;

// Stand-ins for functions of other stories; docs/logistics.md, L2.
// The real calls the hooks below default to. FIX (A): docs/fixes.md (LogGenHooks).
int32_t logPlaySample(uint32_t bite);  // SoundSystem::playDigitalSample 0x0073a6f0 (bite, 1, 0, 0, 0)
int32_t logUpdateDisplay();            // UpdateDisplay 0x0061e2e0 (0, 0, 0, 0, 0)
void logActivatePalette(const uint8_t* rgb, int32_t first, int32_t count);  // aSystem::activatePalette 0x006151c0
void logActivateGamePalette(int32_t a, int32_t b);                          // Palette::activate 0x006b2ac0 on gamePalette

enum LogPortSlot { P10e8, P10ec, P1100, P1104, P1108, P110c, P1110, P1114, P1118, P111c, P1120, P1124, P1128, P112c, P1140, P114c, P1154 };

// The fields of *globalLogPtr (Logistics, L13) the generic screens read. FIX (A): docs/fixes.md (LogisticsFields).
struct LogisticsFields {
  Ticker* ticker = nullptr;          // +0x00
  int32_t missionNumber = -1;        // +0x0c
  int32_t deploySlot[16] = {};       // +0x240 (the briefing's 3 rows of 4 slots; nonzero: the slot is there. The last 4: MechBriefBlock::handleEvent's scan of row 3)
  float mpPositionTail[8] = {};      // +0x280 (the multiplayer drop positions run from +0x270: the first four are deploySlot[12..15]'s bytes)
  float mpPosition(int32_t i) const {  // +0x270 + 4 * i
    if (i >= 4) return mpPositionTail[i - 4];
    float f;
    std::memcpy(&f, &deploySlot[12 + i], sizeof f);
    return f;
  }
  int32_t deployFlag(int32_t i) const { return deploySlot[i]; }  // 0x240 + 4 * i, read for i up to 15
  int32_t deployedMech[12][2] = {};  // +0x2a0, +0x2a4: a slot's mech index and vehicle index (-1: none)
  aObject* currentScreen = nullptr;  // +0x4b4
  aObject* mainScreen = nullptr;     // +0x4cc
  aObject* fileScreenA = nullptr;    // +0x4d4
  aObject* fileScreenB = nullptr;    // +0x4d8
  aObject* fileScreenC = nullptr;    // +0x4dc
  aObject* splashA = nullptr;        // +0x4c0
  aObject* splashB = nullptr;        // +0x4c8
  int32_t chatColor[8] = {};         // +0x1484
  LogWarriorList* warriorsA = nullptr;   // +0x1bc
  LogWarriorList* warriorsB = nullptr;   // +0x1c0
  LogMechList* mechsA = nullptr;         // +0x1c4
  LogVehicleList* vehiclesA = nullptr;   // +0x1c8
  LogMechList* mechsB = nullptr;         // +0x1cc
  LogVehicleList* vehiclesB = nullptr;   // +0x1d0
  char purchaseFile[0x100] = {};         // +0x10
  InventoryList* inventory = nullptr;    // +0x214
  InventoryList* purchaseComponents = nullptr;  // +0x218
  int32_t idCount = 0;                   // +0x21c
  const uint32_t* idTable = nullptr;     // +0x220
  BriefingScreen* briefingScreen = nullptr;  // +0x4e0
  lObject* labScreen = nullptr;          // +0x4e8
  void* shapes510[24] = {};              // +0x510 (freed by Logistics::destroy)
  void* shapes570[35] = {};              // +0x570 (freed by Logistics::destroy)
  void* mechShapes[24] = {};             // +0x5fc
  void* vehicleShapes[35] = {};          // +0x65c
  // Logistics::destroy's ports no other function here reads: +0x10e8, +0x10ec, +0x1100, +0x1104, +0x1108, +0x110c, +0x1110,
  // +0x1114, +0x1118, +0x111c, +0x1120, +0x1124, +0x1128, +0x112c, +0x1140, +0x114c, +0x1154
  lPort* unnamedPorts[17] = {};
  uint8_t lookasideInternal[5][256] = {};  // +0x6e8 (MechRepairBlock::drawDamageDiagram's shape tables)
  uint8_t lookasideArmor[5][256] = {};     // +0xbe8
  // Logistics::initTables (0x006ef6ed) fills ten consecutive tables starting at +0x6e8.
  uint8_t* colorTable(int32_t i) { return i < 5 ? lookasideInternal[i] : lookasideArmor[i - 5]; }
  aObject* screen4bc = nullptr;          // +0x4bc
  aObject* screen4c4 = nullptr;          // +0x4c4
  aObject* screen4d0 = nullptr;          // +0x4d0
  aObject* dialog18ac = nullptr;         // +0x18ac
  aObject* dialog18b0 = nullptr;         // +0x18b0
  int32_t itemValue[0x100] = {};         // +0x149c
  DragIcon* dragIcon = nullptr;          // +0x189c
  int32_t warriorIdCounter = 0;          // +0x18a0
  ReusableDialog* reusableDialog = nullptr;  // +0x18a8
  int32_t noTonnageLimit = 0;            // +0x18bc
  int32_t requiredAssigned = 0;          // +0x18f4
  const char* missionName = nullptr;     // +0x480 (the terrain's name: briefing map, <name>.log.tga and <name>.fit)
  const char* movieName = nullptr;       // +0x18b8 (the briefing movie, <moviePath><name>.smk)
  int32_t movieRequested = 0;            // +0x18c0
  lPort* mainHover = nullptr;            // +0x113c (the buttons' lit pictures: drawScreenButtons)
  lPort* mainHoverMP = nullptr;          // +0x1148
  lPort* purchaseHover = nullptr;        // +0x1160
  lPort* repairHover = nullptr;          // +0x116c
  aObject* networkWindow = nullptr;      // +0x04
  int32_t screenState = 0;               // +0x224 (1 main, 2 purchase, 3 briefing, 4 repair, 8 session)
  int32_t previousScreenState = 0;       // +0x228
  char clockText[16] = {};               // +0x22c (RepairScreen::display: the clock, __strtime)
  int32_t pilotCost[4] = {};             // +0x4a0 (what a pilot of each rank sells for)
  int32_t inventoryMode = 0;             // +0x490 (0 mechs, 1 pilots, 2 components, 3 vehicles)
  aObject* sessionScreen = nullptr;      // +0x4b8
  LogInvScreen* purchaseScreen = nullptr;  // +0x4e4
  LogChatWindow* chatWindow = nullptr;   // +0x50c
  aObject* lobbyScreen = nullptr;        // +0x18a4
  char* networkMission = nullptr;        // +0x1904
  lPort* transitionFrom = nullptr;       // +0x1130
  lPort* transitionTo = nullptr;         // +0x1134
  lPort* mainPicture = nullptr;          // +0x1138
  lPort* mainPictureMP = nullptr;        // +0x1144
  lPort* briefingPicture = nullptr;      // +0x1150
  lPort* briefingCurrent = nullptr;      // +0x1158
  lPort* purchasePicture = nullptr;      // +0x115c
  lPort* purchaseCurrent = nullptr;      // +0x1164
  lPort* repairPicture = nullptr;        // +0x1168
  lPort* repairCurrent = nullptr;        // +0x1170
  lPort* blankInfo[4] = {};              // +0x1174 (LogInvScreen::drawBlankInvInfoBlock: the mechs', pilots', components' and vehicles' empty info block)
  lPort* inventoryPicture = nullptr;     // +0x10ec (the inventory's backdrop: InventoryBlock::drawBackground copies its row)
  lPort* inventoryPort[4] = {};          // +0x10f0 (the mech lab's inventory panes' ports: mechs, +0x10f4 pilots, +0x10f8 components, +0x10fc vehicles)
  PurMechList* purchaseMechs = nullptr;        // +0x208
  PurVehicleList* purchaseVehicles = nullptr;  // +0x20c
  PurPilotList* purchasePilots = nullptr;      // +0x210
  float dropOffset[24][3] = {};          // +0x300 (a drop zone's four slots: OffsetX, OffsetY, Rotation)
  int32_t armorCost = 0;                  // +0x494
  int32_t internalCost = 0;               // +0x498
  int32_t engineCost = 0;                 // +0x49c
  float clanCost = 0.0f;                  // +0x4b0
  int32_t field008 = 0;                   // +0x08 (1 until the heap is made, then 0)
  // +0x1d4: the network game's players' mech lists (0 to 2 this team's, 3 to 5 the other's), +0x1ec their vehicle lists
  void* mpLists[12] = {};                 // +0x1d4 (0..5 LogMechList, 6..11 LogVehicleList)
  LogWarriorList* mpWarriors = nullptr;   // +0x204
  int32_t field238 = 0;                   // +0x238
  void* field18f8 = nullptr;              // +0x18f8 (500 bytes of the logistics heap)
  FLinkedList<char> netMechs;             // +0x18c4 (netmechs.rsp's lines)
  FLinkedList<char> netWarriors;          // +0x18d4 (netwars.rsp's)
  FLinkedList<char> netVehicles;          // +0x18e4 (netvhcls.rsp's)
  DropSlot* dropSlots[2][12] = {};        // +0x420 this team's, +0x450 the other's
  int32_t prefPalette = 0;                // +0x4ec (ShowPreferences keeps the options it opens with, CancelPrefs puts them back)
  int32_t prefOnly45 = 0;                 // +0x4f0
  int32_t prefGamma = 0;                  // +0x4f4
  int32_t prefMusic = 0;                  // +0x4f8
  int32_t prefRadio = 0;                  // +0x4fc
  int32_t prefSfx = 0;                    // +0x500
  int32_t prefDifficulty = 0;             // +0x504
  int32_t operation = 0;                  // +0x508
  char* campaignBriefing = nullptr;       // +0x18b4
  uint32_t defaultPlanningTime = 0;       // +0x18fc
  uint32_t planningTime = 0;              // +0x1900
  // +0x270 + 4 * i: a drop zone's PositionX at 2 * zone, PositionY at 2 * zone + 1
  void setMpPosition(int32_t i, float f) {
    if (i >= 4) {
      mpPositionTail[i - 4] = f;
    } else {
      std::memcpy(&deploySlot[12 + i], &f, sizeof f);
    }
  }
};
extern LogisticsFields logFields;

// FIX (A): docs/fixes.md (SplashHooks): the routines MCSplashScreen::init (0x006e4d90) installs, by "Callback" number.
struct SplashHooks {
  void (*menu[0x2a])() = {};  // ShowModemScreen 0xc 0x00703950, ShowSerialScreen 0xd 0x00703a80, ShowLANScreen 0xe 0x00703c90,
                              // ShowInternet 0xf 0x00704920, CancelToConnect 0x10 0x00703690, CancelToLAN 0x11 0x00703810,
                              // HostGame 0x12 0x00704a90, JoinGame 0x13 0x00704bd0, CreateSession 0x14 0x00704dd0,
                              // GO 0x15 0x007054f0, Leave 0x16 0x00705590, WaitForCall 0x17 0x007055a0,
                              // GetNumber 0x18 0x00705720, Dial 0x19 0x00705780, CancelPrefs 0x23 0x00702670,
                              // WritePrefs 0x24 0x007026f0, CreateSerialSession 0x25 0x00704eb0,
                              // SerialJoinButtonPressed 0x26 0x00704fb0, NewCampaign 0x28 0x00700aa0, SoloLoadScreen 0x29 0x00701e80
  void (*easyToggle)() = nullptr;     // 0x00706170 (tool button callback 0x29)
  void (*regularToggle)() = nullptr;  // 0x007061d0 (0x2a)
  void (*hardToggle)() = nullptr;     // 0x00706230 (0x2b)
  void (*imageEvent)(aObject*, aEvent*) = nullptr;   // ImageHandleEvent 0x00705a50
  void (*slideEvent[4])(aObject*, aEvent*) = {};     // SlideScreenBrightness 0x00706090, SlideMusicVolume 0x007060b0,
                                                     // SlideRadioVolume 0x007060f0, SlideFXVolume 0x00706130
};
extern SplashHooks splashHooks;

// The routines GenericScreen::init takes for its buttons' "Callback" 0 to 11 (the cases of 0x006e3a10).
// FIX (A): docs/fixes.md (GenericScreenCallbacks).
struct GenericScreenCallbacks {
  void (*newCampaign)() = nullptr;     // 0 NewMCXCampaign
  void (*saveScreen)() = nullptr;      // 1 SaveScreen
  void (*loadScreen)() = nullptr;      // 2 LoadScreen
  void (*showPreferences)() = nullptr; // 3 ShowPreferences
  void (*connectScreen)() = nullptr;   // 4 ConnectScreen
  void (*replayCinema)() = nullptr;    // 5 ReplayCinema
  void (*returnToGame)() = nullptr;    // 6 ReturnToGame
  void (*gameOverMan)() = nullptr;     // 7 GameOverMan
  void (*loadGame)() = nullptr;        // 8 LoadGame
  void (*saveGame)() = nullptr;        // 9 SaveGame
  void (*deleteGame)() = nullptr;      // 10 DeleteGame
};
extern GenericScreenCallbacks genericScreenCallbacks;

// logstart.cpp: the main screen's Callback 0 (0x00700e50) and 0x28 (0x00700aa0).
void NewCampaign();             // 0x00700aa0
void NewMCXCampaign();          // 0x00700e50
void NewCampaignCDTester(int32_t result);  // 0x007007c0
void MCXCampaignCDTester(int32_t result);  // 0x007007d0
// The registry the version check and write read and set: null is the original's "not found" (the key doesn't open).
// FIX (A): docs/fixes.md (CheckRegistryVersionNumber).
struct LogRegistryHooks {
  int32_t (*openKey)(const char* key, uint32_t* handle) = nullptr;  // RegOpenKeyExA @ 0x0070088a (check), 0x0070099a (write): HKEY_LOCAL_MACHINE, KEY_READ: 0 opened
  int32_t (*queryValue)(uint32_t handle, const char* name, char* data, uint32_t* size) = nullptr;  // RegQueryValueExA @ 0x007008f5 (check): 0 found
  void (*setValue)(uint32_t handle, const char* name, const char* data, uint32_t size) = nullptr;  // RegSetValueExA @ 0x00700a20 (Version), 0x00700a84 (Language), both through EBX (write): REG_SZ
  void (*closeKey)(uint32_t handle) = nullptr;  // RegCloseKey @ 0x00700940 (check, no match), 0x00700a8b (write)
};
extern LogRegistryHooks logRegistryHooks;
// MCX.EXE 2.99.7.2601 @ 0x00700840 ?CheckRegistryVersionNumber@@YA_NXZ (CheckRegistryVersionNumber)
bool CheckRegistryVersionNumber();
// MCX.EXE 2.99.7.2601 @ 0x00700950 ?WriteRegistryVersionNumber@@YAXXZ (WriteRegistryVersionNumber)
void WriteRegistryVersionNumber();
// FIX (A): docs/fixes.md (NewCampaign): the version check and write are hooks, defaulting to the ported ones.
struct LogStartHooks {
  bool (*checkRegistryVersion)() = CheckRegistryVersionNumber;   // 0x00700840 CheckRegistryVersionNumber
  void (*writeRegistryVersion)() = WriteRegistryVersionNumber;   // 0x00700950 WriteRegistryVersionNumber
};
extern LogStartHooks logStartHooks;

// Logistics::processCheatCode 0x006ffa50 (logcheat.cpp). FIX (A): docs/fixes.md (LogCheatHooks).
class MechRepairBlock;
class BriefingScreen;
void logCheatRepairArmor(MechRepairBlock* block, int32_t points);
void logCheatRepairInternal(MechRepairBlock* block, int32_t points);
void logCheatSetUpCompInv(LogInvScreen* screen, int32_t scroll, int32_t background);
void logCheatCalcTonnages(BriefingScreen* screen);
void logCheatBetty(uint32_t sample);
void logCheatWindowText(const char* text);
uint32_t logCheatFreeMemory();
struct LogCheatHooks {
  void (*repairArmor)(MechRepairBlock*, int32_t) = logCheatRepairArmor;     // MechRepairBlock::repairArmor 0x0071c0f0; a test seam
  void (*repairInternal)(MechRepairBlock*, int32_t) = logCheatRepairInternal;  // MechRepairBlock::repairInternal 0x0071c510; a test seam
  void (*setUpCompInv)(LogInvScreen*, int32_t, int32_t) = logCheatSetUpCompInv;  // LogInvScreen::setUpCompInv 0x0070a230; a test seam
  void (*calcTonnages)(BriefingScreen*) = logCheatCalcTonnages;             // BriefingScreen::calcTonnages 0x006dbb10; a test seam
  void (*playBettySample)(uint32_t) = logCheatBetty;                        // SoundSystem::playBettySample 0x0073a5d0; a test seam
  void (*setWindowText)(const char*) = logCheatWindowText;                  // SetWindowTextA (0x00700037) on aSystem::window; a test seam
  uint32_t (*freeMemory)() = logCheatFreeMemory;                            // UserHeap::totalCoreLeft 0x00647f70 on Logistics' heap; a test seam
};
extern LogCheatHooks logCheatHooks;
extern int32_t LogCurCheatChar;   // 0x00808648
extern int32_t LogCheatActive[7];  // 0x008085fc
extern int32_t LogCheatMission;   // 0x00808654
extern int8_t LogCheatNumber;     // 0x00797858
void logProcessCheatCode(int16_t key);  // Logistics::processCheatCode 0x006ffa50 on globalLogPtr

extern int32_t LoadingSolo;  // 0x00808660 (logmain.obj)
extern int32_t whackTimer;   // 0x00808664 (logmain.obj)

// logmain.cpp: the front end's solo menus. FIX (A): docs/fixes.md (LogMainHooks).
bool discFound();                             // 0x00700aa0 to 0x00700d04: the drive scan (logstart.cpp)
void askForDisc(void (*tester)(int32_t));     // 0x00700d05 to 0x00700e4c: no CD, the dialog with the retry button (logstart.cpp)
void Cancel();                                // 0x00703650
void ShowPreferences();                       // 0x007021f0
void PrefCampaignCDTester(int32_t result);    // 0x00700820
void CancelPrefs();                           // 0x00702670
void WritePrefs();                            // 0x007026f0
void ReplayCinema();                          // 0x00702890
void CineCampaignCDTester(int32_t result);    // 0x00700830
void ReplayCDTester(int32_t result);          // 0x00702880
void ReturnToGame();                          // 0x00702bd0
void GameOverMan();                           // 0x00702c20
void SlideScreenBrightness(aObject* slider, aEvent* event);  // 0x00706090
void SlideMusicVolume(aObject* slider, aEvent* event);       // 0x007060b0
void SlideRadioVolume(aObject* slider, aEvent* event);       // 0x007060f0
void SlideFXVolume(aObject* slider, aEvent* event);          // 0x00706130
void PrefScreenHandleEvent(aObject* screen, aEvent* event);  // 0x00706080
void EasyToggle();                            // 0x00706170
void RegularToggle();                         // 0x007061d0
void HardToggle();                            // 0x00706230
void DoExit();                                // 0x00706290
void SaveCampaignCDTester(int32_t result);     // 0x007007f0
void LoadCampaignCDTester(int32_t result);     // 0x00700800
void SoloCampaignCDTester(int32_t result);     // 0x00700810
void SaveScreen();                             // 0x00701200
void LoadScreen();                             // 0x00701b10
void SoloLoadScreen();                         // 0x00701e80
void LoadGame();                               // 0x00702c50
void LoadMPGame();                             // 0x00702d20
void SaveWorkedCallback(int32_t result);       // 0x00702d60
void SaveGameCallback();                       // 0x00702dd0
void ClearForSaveGameCallback();               // 0x00702f50
void SaveGame();                               // 0x00702fc0
void DeleteCallbackTrue();                     // 0x00703310
void DeleteCallbackFalse();                    // 0x00703470
void DeleteGame();                             // 0x007034c0
void LoadSaveScreenHandleEvent(aObject* screen, aEvent* event);  // 0x00705dd0
void CheckExit();                             // 0x007062d0
// logmain.cpp: the front end's network menus (M1b). FIX (A): docs/fixes.md (LogNetHooks).
void MPXCampaignCDTester(int32_t result);      // 0x007007e0
void ConnectScreen();                          // 0x00701570
void ShowMultiPlayer();                        // 0x00702830
void CancelToConnect();                        // 0x00703690
void CancelToLAN();                            // 0x00703810
void ShowModemScreen();                        // 0x00703950
void ShowSerialScreen();                       // 0x00703a80
void DoTheIPXThang();                          // 0x00703b30
void DoTheTCPThang();                          // 0x00703bc0
void TCPIPXDialogCallback(int32_t result);     // 0x00703c50
void CallDoTheIPXThang(int32_t result);        // 0x00703c70
void CallDoTheTCPThang(int32_t result);        // 0x00703c80
void ShowLANScreen();                          // 0x00703c90
void DoExitToZone1();                          // 0x00704070
void DoExitToZone();                           // 0x007046a0
void DoExitToMplayer();                        // 0x00704810
void ShowInternet();                           // 0x00704920
void HostGame();                               // 0x00704a90
void ResetReadyRoom();                         // 0x00704b50
void JoinGame();                               // 0x00704bd0
void CreateSession();                          // 0x00704dd0
void CreateSerialSession();                    // 0x00704eb0
void SerialJoinButtonPressed();                // 0x00704fb0
void JoinSerialSession();                      // 0x00705040
void JoinModemSession();                       // 0x00705210
int32_t DialModemSession();                    // 0x00705310
void AllGoneCallback(int32_t result);          // 0x007053a0
void GOCallback();                             // 0x00705470
void GO();                                     // 0x007054f0
void Leave();                                  // 0x00705590
void WaitForCall();                            // 0x007055a0
void GetNumber();                              // 0x00705720
void CancelDial();                             // 0x00705760
void Dial();                                   // 0x00705780
void ImageHandleEvent(aObject* object, aEvent* event);                    // 0x00705a50
void ModemListHandleEvent(aObject* object, aEvent* event);                // 0x00705a70
void PlayerListHandleEvent(aObject* object, aEvent* event);               // 0x00705ae0
void ReadyRoomPlayerListHandleEvent(aObject* object, aEvent* event);      // 0x00705be0
void LanScreenHandleEvent(aObject* screen, aEvent* event);                // 0x00705d30
void ComPortTextHandleEvent(aObject* object, aEvent* event);              // 0x00705f00
void SerialScreenHandleEvent(aObject* screen, aEvent* event);             // 0x00705fb0
void ModemScreenHandleEvent(aObject* screen, aEvent* event);              // 0x00706020
void SaveUserName(const char* name);           // 0x00706410
void CancelToMPlayer();                        // 0x00703800
void CancelToSession();                        // 0x007038b0
// FIX (A): docs/fixes.md (LogNetHooks).
struct LogNetHooks {
  void (*savePlayerName)(const char* name) = nullptr;  // SaveUserName 0x00706410: RegSetValueExA @ 0x00706496
  uint32_t (*totalPhysical)() = nullptr;               // ConnectScreen 0x00701570: GlobalMemoryStatus @ 0x00701a3e
  int32_t (*launchMPlayNow)() = nullptr;               // DoExitToMplayer 0x00704810: CreateProcessA @ 0x0070484b
  // DoExitToZone1 0x00704070
  int32_t (*registryKeyExists)(const char* key) = nullptr;  // RegOpenKeyExA @ 0x00704083 (import 0x0077a01c)
  // RegEnumValueA @ 0x0070413a, 0x0070436a (import 0x0077a014)
  int32_t (*registryEnumValue)(const char* key, uint32_t index, char* name, uint32_t* nameSize, uint32_t* type, uint8_t* data,
                               uint32_t* dataSize) = nullptr;
  int32_t (*createProcess)(const char* application, const char* commandLine, uint32_t* error) = nullptr;  // CreateProcessA @ 0x007042ff, 0x007043f9, 0x00704616 (import 0x0077a0f4)
  void (*messageBox)(const char* text, const char* title) = nullptr;  // MessageBoxA @ 0x00704349, 0x0070465b (import 0x0077a29c)
  void (*initWindowMode)() = nullptr;                                 // InitWindowMode 0x006125d0 @ 0x00704315, 0x00704628
};
extern LogNetHooks logNetHooks;
// FIX (A): docs/fixes.md (LogNetCalls): test seams, each defaulting to the real call.
class SessionManager;
class FIDPSession;
class FIDPPlayer;
class MultiPlayer;
struct LinkUpGuid;
template <typename T>
class FLinkedList;
struct LogNetCalls {
  int32_t (*isModemAvailable)(SessionManager*);                               // SessionManager::isModemAvailable 0x00755660
  int32_t (*isIPXAvailable)(SessionManager*);                                 // 0x00755560
  int32_t (*isTCPAvailable)(SessionManager*);                                 // 0x00755460
  int32_t (*findModems)(SessionManager*);                                     // 0x007509d0
  char* (*getModemName)(SessionManager*, int32_t index);                      // 0x00750ad0
  void (*connectIPX)(SessionManager*);                                        // 0x00750370
  void (*connectTCP)(SessionManager*, const char* address);                   // 0x00750490
  int32_t (*connectModem)(SessionManager*, const char* phone, const char* modem);  // 0x00750560
  int32_t (*connectComPort)(SessionManager*, uint32_t port, uint32_t baud, uint32_t stopBits, uint32_t parity, uint32_t flow);  // 0x007506d0
  int32_t (*dial)(SessionManager*);                                           // SessionManager::Dial 0x00751a90
  void (*cancelDialing)(SessionManager*);                                     // 0x00751b50
  int32_t (*lockSession)(SessionManager*);                                    // SessionManager::LockSession 0x0074fac0
  FLinkedList<FIDPPlayer>* (*getPlayers)(SessionManager*, FIDPSession* session);  // SessionManager::GetPlayers 0x00751850
  FIDPSession* (*findMatchingSession)(SessionManager*, const LinkUpGuid* guid);   // SessionManager::FindMatchingSession 0x0074f800
  int32_t (*sessionJoin)(SessionManager*, const LinkUpGuid* guid, const char* name);  // SessionManager::JoinSession 0x0074f8a0
  int32_t (*createSession)(MultiPlayer*, const char* name, const char* player, int32_t maxPlayers);  // MultiPlayer::createSession 0x00606230
  int32_t (*joinSession)(MultiPlayer*, const char* name, const char* player);  // MultiPlayer::joinSession 0x006064a0
};
extern LogNetCalls logNetCalls;
void logLeaveSession();
void logStopMusic();
void logPlayMusic(int32_t tune, bool loop);
void logPlaySpeech(const char* pak, int32_t packet);
void logGamma(int32_t level);
int32_t logLoadCampaign(const char* name, const char* ext, int32_t fromStart, int32_t keepPilots);
int32_t logSaveCampaign(const char* name);
void killTheGame();
struct LogMainHooks {
  void (*leaveSession)() = logLeaveSession;  // MultiPlayer::leaveSession 0x00608fc0 on MPlayer; a test seam
  void (*killTheGame)() = ::killTheGame;     // killTheGame 0x00758d50; a test seam
  void (*stopDigitalMusic)() = logStopMusic;                              // SoundSystem::stopDigitalMusic 0x0073ac10; a test seam
  void (*playDigitalMusic)(int32_t tune, bool loop) = logPlayMusic;       // SoundSystem::playDigitalMusic 0x0073a2e0; a test seam
  void (*playPilotSpeech)(const char* pak, int32_t packet) = logPlaySpeech;  // SoundSystem::playPilotSpeech 0x0073adc0; a test seam
  void (*gammaCorrect)(int32_t level) = logGamma;                         // aSystem::gammaCorrectCurrentPalette 0x00614da0; a test seam
  int32_t (*loadCampaign)(const char*, const char*, int32_t, int32_t) = logLoadCampaign;  // Logistics::loadCampaign 0x006f4de0; a test seam
  int32_t (*saveCampaign)(const char*) = logSaveCampaign;  // Logistics::saveCampaign 0x006f4dc0; a test seam
  // FIX (B): docs/fixes.md (ConnectScreen): the Internet button is always grayed out, its services being gone; a test
  // comparing the screen with the original's turns this off.
  int32_t internetDisabled = 1;
};
extern LogMainHooks logMainHooks;

struct LogGenHooks {
  void (*cancel)() = Cancel;  // Cancel 0x00703650
  uint32_t (*caretBlinkTime)() = nullptr;  // stands for GetCaretBlinkTime (the caret's 530 ms when unset)
  int32_t (*playSample)(uint32_t bite) = logPlaySample;  // stands for SoundSystem::playDigitalSample 0x0073a6f0
  int32_t (*updateDisplay)() = logUpdateDisplay;         // stands for UpdateDisplay 0x0061e2e0
  void (*activatePalette)(const uint8_t* rgb, int32_t first, int32_t count) = logActivatePalette;  // stands for aSystem::activatePalette 0x006151c0
  void (*activateGamePalette)(int32_t a, int32_t b) = logActivateGamePalette;  // stands for Palette::activate 0x006b2ac0
  void (*chatLineShown)(const char* line) = nullptr;  // test observer (MC1-350, docs/testing.md): each line the chat window draws
};
extern LogGenHooks logGenHooks;


extern const char* EmptyFile;  // 0x0080864c
extern uint32_t deletedSessions[64][4];  // 0x008080d0
extern int32_t nextDeletedSession;       // 0x008080d0's count

// FIX (B): docs/fixes.md (ConnectScreen): the help shown while the mouse is over the grayed-out Internet button.
class lButton;
class lTextObject;
struct LogHoverTip {
  lButton* button = nullptr;
  lTextObject* lines[5] = {};
};
extern LogHoverTip logHoverTip;
void logHoverTipShow(lButton* button, int32_t show);

// vtable 0x00781aa4
class aFont;
class lCallback : public aCallback {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x006e4b30 ?operator new@lCallback@@SAPAXI@Z (lCallback::operator new): from the logistics heap
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006e4b50 ?operator delete@lCallback@@SAXPAX@Z (lCallback::operator delete)
  static void operator delete(void* block);
};

// vtable 0x007816f0
class lButton : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4e4); }
  // MCX.EXE 2.99.7.2601 @ 0x006e0750 ??_GlButton@@UAEPAXI@Z (lButton::`vector deleting destructor')
  ~lButton() override { lButton::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x006e4420 ?init@lButton@@UAEJJJJJPAD@Z (lButton::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e44e0 ?destroy@lButton@@UAEXXZ (lButton::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e49d0 ?draw@lButton@@UAEXXZ (lButton::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e4930 ?handleEvent@lButton@@UAEXPAVaEvent@@@Z (lButton::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e4af0 ?enter@lButton@@UAEXXZ (lButton::enter)
  void enter() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e0690 ?leave@lButton@@UAEXXZ (lButton::leave)
  void leave() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e06b0 ?getUpPicture@lButton@@UAEPAVlPort@@XZ (lButton::getUpPicture)
  virtual lPort* getUpPicture() { return upPicture; }
  // MCX.EXE 2.99.7.2601 @ 0x006e06c0 ?getOverPicture@lButton@@UAEPAVlPort@@XZ (lButton::getOverPicture)
  virtual lPort* getOverPicture() { return overPicture; }
  // MCX.EXE 2.99.7.2601 @ 0x006e06d0 ?getDownPicture@lButton@@UAEPAVlPort@@XZ (lButton::getDownPicture)
  virtual lPort* getDownPicture() { return downPicture; }
  // MCX.EXE 2.99.7.2601 @ 0x006e06e0 ?getGrayPicture@lButton@@UAEPAVlPort@@XZ (lButton::getGrayPicture)
  virtual lPort* getGrayPicture() { return grayPicture; }
  // MCX.EXE 2.99.7.2601 @ 0x006e06f0 ?callback@lButton@@UAEPAVlCallback@@XZ (lButton::callback)
  virtual lCallback* callback() { return callbackValue; }

  // MCX.EXE 2.99.7.2601 @ 0x006e4600 ?setUpPicture@lButton@@QAEJPAD@Z (lButton::setUpPicture)
  int32_t setUpPicture(const char* fileName);
  // MCX.EXE 2.99.7.2601 @ 0x006e46f0 ?setOverPicture@lButton@@QAEJPAD@Z (lButton::setOverPicture)
  int32_t setOverPicture(const char* fileName);
  // MCX.EXE 2.99.7.2601 @ 0x006e47b0 ?setGrayPicture@lButton@@QAEJPAD@Z (lButton::setGrayPicture)
  int32_t setGrayPicture(const char* fileName);
  // MCX.EXE 2.99.7.2601 @ 0x006e4870 ?setDownPicture@lButton@@QAEJPAD@Z (lButton::setDownPicture)
  int32_t setDownPicture(const char* fileName);

  int32_t pressed = 0;            // +0x4bc
  lPort* upPicture = nullptr;     // +0x4c0
  lPort* downPicture = nullptr;   // +0x4c4
  lPort* grayPicture = nullptr;   // +0x4c8
  lPort* overPicture = nullptr;   // +0x4cc
  lCallback* callbackValue = nullptr;  // +0x4d0
  int32_t disabled = 0;           // +0x4d4
  int32_t over = 0;               // +0x4d8
  uint32_t clickSound = 0xf;      // +0x4dc
  uint32_t enterSound = 0xffffffff;  // +0x4e0
};

// vtable 0x00781838
class lTextObject : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4ec); }
  // MCX.EXE 2.99.7.2601 @ 0x006e56cc (inline in MCSplashScreen::init; also 0x006e24f5 and 0x006e4088) lTextObject::lTextObject
  lTextObject() {
    cursor = -1;
    unused4d4 = -1;
    type = -1;
    blink = -1;
  }
  // MCX.EXE 2.99.7.2601 @ 0x006e2640 ??_GlTextObject@@UAEPAXI@Z (lTextObject::`vector deleting destructor')
  ~lTextObject() override { lTextObject::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x006e1400 ?destroy@lTextObject@@UAEXXZ (lTextObject::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e1460 ?draw@lTextObject@@UAEXXZ (lTextObject::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e14b0 ?display@lTextObject@@UAEXXZ (lTextObject::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e15e0 ?handleEvent@lTextObject@@UAEXPAVaEvent@@@Z (lTextObject::handleEvent)
  void handleEvent(aEvent* event) override;

  // MCX.EXE 2.99.7.2601 @ 0x006e1520 ?setCursorPos@lTextObject@@QAEXJ@Z (lTextObject::setCursorPos)
  void setCursorPos(int32_t position);
  // MCX.EXE 2.99.7.2601 @ 0x006e1570 ?isValid@lTextObject@@QAEHD@Z (lTextObject::isValid)
  int32_t isValid(char c);
  // MCX.EXE 2.99.7.2601 @ 0x006e1930 ?initBuffer@lTextObject@@QAEXJJ@Z (lTextObject::initBuffer)
  void initBuffer(int32_t size, int32_t type);
  // MCX.EXE 2.99.7.2601 @ 0x006e1a20 ?setStringBuffer@lTextObject@@QAEJPAD@Z (lTextObject::setStringBuffer)
  int32_t setStringBuffer(const char* text);

  int32_t bufferSize = 0;       // +0x4bc
  char* buffer = nullptr;       // +0x4c0
  char* original = nullptr;     // +0x4c4
  int32_t length = 0;           // +0x4c8
  int32_t cursor = 0;           // +0x4cc
  int32_t cursorX = 0;          // +0x4d0
  int32_t unused4d4 = 0;        // +0x4d4
  int32_t unused4d8 = 0;        // +0x4d8
  int32_t type = 0;             // +0x4dc
  int32_t blink = 0;            // +0x4e0
  aFont* font = nullptr;        // +0x4e4
  int32_t clearOnFocus = 0;     // +0x4e8
};

// MCX.EXE 2.99.7.2601 @ 0x006e6260 ?LogPaintScrollTab@@YAXPAVaObject@@@Z (LogPaintScrollTab)
void LogPaintScrollTab(aObject* tab);
// MCX.EXE 2.99.7.2601 @ 0x006e62f0 ?LogScrollTabEventHandler@@YAXPAVaObject@@PAVaEvent@@@Z (LogScrollTabEventHandler)
void LogScrollTabEventHandler(aObject* tab, aEvent* event);

// vtable 0x00781f9c
class lScrollTextObject : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4f8); }
  // MCX.EXE 2.99.7.2601 @ 0x006e5fe0 ??_GlScrollTextObject@@UAEPAXI@Z (lScrollTextObject::`vector deleting destructor')
  ~lScrollTextObject() override { lScrollTextObject::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x006e6440 ?init@lScrollTextObject@@UAEJJJJJPAD@Z (lScrollTextObject::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* text = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e65f0 ?destroy@lScrollTextObject@@UAEXXZ (lScrollTextObject::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e6650 ?draw@lScrollTextObject@@UAEXXZ (lScrollTextObject::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e6990 ?display@lScrollTextObject@@UAEXXZ (lScrollTextObject::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e6a20 ?resize@lScrollTextObject@@UAEXJJ@Z (lScrollTextObject::resize)
  void resize(int32_t w, int32_t h) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e6b60 ?Print@lScrollTextObject@@UAEXPADE@Z (lScrollTextObject::Print)
  virtual void Print(const char* line, uint8_t color);
  // MCX.EXE 2.99.7.2601 @ 0x006e6cb0 ?PrintWrapped@lScrollTextObject@@UAEXPADEJ@Z (lScrollTextObject::PrintWrapped)
  virtual void PrintWrapped(char* text, uint8_t color, int32_t maxWidth);
  // MCX.EXE 2.99.7.2601 @ 0x006e6d80 ?Clear@lScrollTextObject@@UAEXXZ (lScrollTextObject::Clear)
  virtual void Clear();

  // MCX.EXE 2.99.7.2601 @ 0x006e6ad0 ?ResetPortSize@lScrollTextObject@@QAEXXZ (lScrollTextObject::ResetPortSize)
  void ResetPortSize();
  // MCX.EXE 2.99.7.2601 @ 0x006e6dd0 ?CalcFirstPixel@lScrollTextObject@@QAEXJ@Z (lScrollTextObject::CalcFirstPixel)
  void CalcFirstPixel(int32_t tabY);
  // MCX.EXE 2.99.7.2601 @ 0x006e6e50 ?PositionScrollTab@lScrollTextObject@@QAEXXZ (lScrollTextObject::PositionScrollTab)
  void PositionScrollTab();
  // MCX.EXE 2.99.7.2601 @ 0x006e6f70 ?ReceiveClick@lScrollTextObject@@QAEXJJ@Z (lScrollTextObject::ReceiveClick)
  void ReceiveClick(int32_t which, int32_t y);
  // MCX.EXE 2.99.7.2601 @ 0x006e7090 ?getTextLine@lScrollTextObject@@QAEHJPADJ@Z (lScrollTextObject::getTextLine)
  int32_t getTextLine(int32_t line, char* out, int32_t size);

  int32_t firstPixel = 0;               // +0x4bc
  uint8_t highlightColor[4] = {};       // +0x4c0
  int32_t highlightLine[4] = {};        // +0x4c4
  char* textBuffer = nullptr;           // +0x4d4
  lObject* tab = nullptr;               // +0x4d8
  int16_t lines = 0;                    // +0x4dc
  int32_t textLength = 0;               // +0x4e0
  int32_t unused4e4 = 0;                // +0x4e4
  int32_t unused4e8 = 0;                // +0x4e8
  int32_t scrolling = 0;                // +0x4ec
  int32_t tabColumn = 0;                // +0x4f0
  int32_t fontSize = 0;                 // +0x4f4
};

// vtable 0x00781e5c
class GameList : public lScrollTextObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x910); }
  // MCX.EXE 2.99.7.2601 @ 0x006e6020 ??_GGameList@@UAEPAXI@Z (GameList::`vector deleting destructor')
  ~GameList() override = default;
  // MCX.EXE 2.99.7.2601 @ 0x006e7110 ?init@GameList@@UAEJJJJJPAD@Z (GameList::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* text = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e7160 ?draw@GameList@@UAEXXZ (GameList::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e72c0 ?handleEvent@GameList@@UAEXPAVaEvent@@@Z (GameList::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e7570 ?getSelectedGame@GameList@@QAEPAU_GUID@@XZ (GameList::getSelectedGame)
  uint32_t* getSelectedGame();

  uint32_t guids[64][4] = {};  // +0x4f8
  int32_t numGames = 0;        // +0x8f8
  int32_t selected = 0;        // +0x8fc
  uint32_t selectedGuid[4] = {};  // +0x900
};

// MCX.EXE 2.99.7.2601 @ 0x006e7270 ?IsSessionDeleted@@YAHPAVFIDPSession@@@Z (IsSessionDeleted)
bool IsSessionDeleted(const uint32_t guid[4]);

// vtable 0x007820dc
class lSlider : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4cc); }
  // MCX.EXE 2.99.7.2601 @ 0x006e75d0 ??0lSlider@@QAE@XZ (lSlider::lSlider)
  lSlider();
  // MCX.EXE 2.99.7.2601 @ 0x006e7660 ??_GlSlider@@UAEPAXI@Z (lSlider::`vector deleting destructor')
  ~lSlider() override { lSlider::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x006e76a0 ?init@lSlider@@UAEJJJJJPAD@Z (lSlider::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e76e0 ?destroy@lSlider@@UAEXXZ (lSlider::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e7720 ?draw@lSlider@@UAEXXZ (lSlider::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e7800 ?handleEvent@lSlider@@UAEXPAVaEvent@@@Z (lSlider::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e77b0 ?setCurrentValue@lSlider@@QAEXJ@Z (lSlider::setCurrentValue)
  void setCurrentValue(int32_t value);

  int32_t minValue = 0;       // +0x4bc
  int32_t maxValue = 0;       // +0x4c0
  int32_t currentValue = 0;   // +0x4c4
  lPort* thumb = nullptr;     // +0x4c8
};

// vtable 0x0078196c
class FileScrollPane : public ScrollPane {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x00727580 ??2ScrollPane@@SAPAXI@Z (ScrollPane::operator new): 0x550 here
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x550); }
  // MCX.EXE 2.99.7.2601 @ 0x006e42c0 ??_GFileScrollPane@@UAEPAXI@Z (FileScrollPane::`vector deleting destructor')
  ~FileScrollPane() override { FileScrollPane::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x006e4172 (inline in GenericScreen::init; also 0x006e57d0) FileScrollPane::FileScrollPane
  FileScrollPane();

  // MCX.EXE 2.99.7.2601 @ 0x006e1ae0 ?init@FileScrollPane@@QAEXJJJJ@Z (FileScrollPane::init)
  void init(int32_t atX, int32_t atY, int32_t w, int32_t h);
  using ScrollPane::init;
  // MCX.EXE 2.99.7.2601 @ 0x006e1e10 ?destroy@FileScrollPane@@UAEXXZ (FileScrollPane::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e1fe0 ?draw@FileScrollPane@@UAEXXZ (FileScrollPane::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e2220 ?display@FileScrollPane@@UAEXXZ (FileScrollPane::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e2310 ?handleEvent@FileScrollPane@@UAEXPAVaEvent@@@Z (FileScrollPane::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e2680 ?setUpSlider@FileScrollPane@@UAEXXZ (FileScrollPane::setUpSlider)
  void setUpSlider() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e27d0 ?getFileAtPosition@FileScrollPane@@QAEJJJ@Z (FileScrollPane::getFileAtPosition)
  int32_t getFileAtPosition(int32_t atX, int32_t atY);
  // MCX.EXE 2.99.7.2601 @ 0x006e2860 ?setStartDirectory@FileScrollPane@@QAEXPAD@Z (FileScrollPane::setStartDirectory)
  void setStartDirectory(const char* directory);
  // MCX.EXE 2.99.7.2601 @ 0x006e28d0 ?drawFiles@FileScrollPane@@QAEXXZ (FileScrollPane::drawFiles)
  void drawFiles();
  // MCX.EXE 2.99.7.2601 @ 0x006e2a50 ?getAllFiles@FileScrollPane@@QAEXPAD_N@Z (FileScrollPane::getAllFiles)
  void getAllFiles(const char* extension, bool sort);
  // MCX.EXE 2.99.7.2601 @ 0x006e33a0 ?setSelectedFile@FileScrollPane@@QAEXJ@Z (FileScrollPane::setSelectedFile)
  void setSelectedFile(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006e3510 ?setMultiplayer@FileScrollPane@@QAEXH@Z (FileScrollPane::setMultiplayer)
  void setMultiplayer(int32_t on);

  int32_t selected = -1;            // +0x508
  int32_t multiplayer = 0;          // +0x50c
  lObject* header1 = nullptr;       // +0x510
  lObject* header2 = nullptr;       // +0x514
  lObject* header3 = nullptr;       // +0x518
  lPort* topArrow = nullptr;        // +0x51c
  lPort* bottomArrow = nullptr;     // +0x520
  char* directory = nullptr;        // +0x524
  char** names = nullptr;           // +0x528 (beside its block, namesBlock: docs/fixes.md)
  void* namesBlock = nullptr;       // +0x528 block, count * 4 bytes (docs/fixes.md)
  int32_t* operations = nullptr;    // +0x52c
  int32_t* missions = nullptr;      // +0x530
  int32_t* points = nullptr;        // +0x534
  int32_t count = 0;                // +0x538
  int32_t savePane = 0;             // +0x544
  lTextObject* nameEdit = nullptr;  // +0x548
  int32_t lineHeight = 0;           // +0x54c
};

// vtable 0x00781be0
class GenericScreen : public lObject {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x00710d40 ??2lObject@@SAPAXI@Z (lObject::operator new): the fields end at 0x4dc; MCSplashScreen's block is larger
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4dc); }
  // MCX.EXE 2.99.7.2601 @ 0x006e4d50 ??_GGenericScreen@@UAEPAXI@Z (GenericScreen::`vector deleting destructor')
  ~GenericScreen() override { GenericScreen::destroy(); }

  // MCX.EXE 2.99.7.2601 @ 0x006e3a10 ?init@GenericScreen@@QAEJPAVFitIniFile@@@Z (GenericScreen::init)
  int32_t init(FitIniFile* fit);
  using lObject::init;
  // MCX.EXE 2.99.7.2601 @ 0x006e3540 ?ShowGUIWindow@GenericScreen@@UAEXH@Z (GenericScreen::ShowGUIWindow)
  void ShowGUIWindow(int32_t show) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e3840 ?getPaletteFromArt@GenericScreen@@QAEPAEPAD@Z (GenericScreen::getPaletteFromArt)
  uint8_t* getPaletteFromArt(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x006e4310 ?destroy@GenericScreen@@UAEXXZ (GenericScreen::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e43e0 ?handleEvent@GenericScreen@@UAEXPAVaEvent@@@Z (GenericScreen::handleEvent)
  void handleEvent(aEvent* event) override;

  aObject** elements = nullptr;      // +0x4bc (beside its block, elementsBlock: docs/fixes.md)
  void* elementsBlock = nullptr;     // +0x4bc block, numElements * 4 bytes (docs/fixes.md)
  int32_t numElements = 0;           // +0x4c0
  int32_t field4c4 = 0;              // +0x4c4
  uint8_t* palette = nullptr;        // +0x4c8
  FileScrollPane* filePane = nullptr;  // +0x4cc
  lButton* actionButton = nullptr;   // +0x4d0
  lButton* deleteButton = nullptr;   // +0x4d4
  lButton* cancelButton = nullptr;   // +0x4d8
};

// vtable 0x00781d14
class lToolButton : public lButton {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4f4); }
  // MCX.EXE 2.99.7.2601 @ 0x0070b7d0 ?init@lToolButton@@UAEJJJJJPAD@Z (lToolButton::init)
  int32_t init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name = nullptr) override;
  // MCX.EXE 2.99.7.2601 @ 0x0070b820 ?handleEvent@lToolButton@@UAEXPAVaEvent@@@Z (lToolButton::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x0070b880 ?draw@lToolButton@@UAEXXZ (lToolButton::draw)
  void draw() override;

  int32_t toggled = 0;  // +0x4e4 (the difficulty buttons: EasyToggle, RegularToggle, HardToggle, ShowPreferences)
  int32_t team = 0;     // +0x4e8 (the session screen's techbase buttons: 1 or 2)
  int32_t isTech = 0;   // +0x4ec (the session screen's techbase buttons: 1 the Inner Sphere's, -1 the Clans')
  int32_t field4f0 = 0; // +0x4f0
};

// MCX.EXE 2.99.7.2601 @ 0x0070b6e0 ?lToolButtonEventHandler@@YAXPAVaObject@@PAVaEvent@@@Z (lToolButtonEventHandler)
void lToolButtonEventHandler(aObject* object, aEvent* event);
// MCX.EXE 2.99.7.2601 @ 0x0070b750 ?ChatTeamButtonEventHandler@@YAXPAVaObject@@PAVaEvent@@@Z (ChatTeamButtonEventHandler)
void ChatTeamButtonEventHandler(aObject* object, aEvent* event);
// MCX.EXE 2.99.7.2601 @ 0x0070b780 ?lScreenSwitchEventHandler@@YAXPAVaObject@@PAVaEvent@@@Z (lScreenSwitchEventHandler)
void lScreenSwitchEventHandler(aObject* object, aEvent* event);

// vtable 0x00783790 (0x5d4 bytes)
class lChatInput : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x5d4); }
  // MCX.EXE 2.99.7.2601 @ 0x0070bd20 ??_GlChatInput@@UAEPAXI@Z (lChatInput::`scalar deleting destructor')
  ~lChatInput() override { lChatInput::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x0070bbb0 ?init@lChatInput@@UAEJJJJJPAD@Z (lChatInput::init)
  int32_t init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) override;
  using lObject::init;
  // MCX.EXE 2.99.7.2601 @ 0x0070bd20 ?destroy@lChatInput@@UAEXXZ (lChatInput::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x0070bd50 ?draw@lChatInput@@UAEXXZ (lChatInput::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x0070be80 ?display@lChatInput@@UAEXXZ (lChatInput::display)
  void display() override;
  // MCX.EXE 2.99.7.2601 @ 0x0070bee0 ?handleEvent@lChatInput@@UAEXPAVaEvent@@@Z (lChatInput::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x0070c160 ?setCursorPos@lChatInput@@QAEXJ@Z (lChatInput::setCursorPos)
  void setCursorPos(int32_t position);

  lToolButton* teamButton = nullptr;  // +0x4bc
  char text[0x100] = {};      // +0x4c0
  int32_t length = 0;         // +0x5c0
  int32_t cursorX = 0;        // +0x5c4
  int32_t cursorY = 0;        // +0x5c8
  int32_t blink = 0;          // +0x5cc
  aFont* font = nullptr;      // +0x5d0
};

// vtable 0x00781aac
class MCSplashScreen : public GenericScreen {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4e4); }
  // MCX.EXE 2.99.7.2601 @ 0x006e4b70 ??0MCSplashScreen@@QAE@XZ (MCSplashScreen::MCSplashScreen)
  MCSplashScreen();
  // MCX.EXE 2.99.7.2601 @ 0x006e4c50 ??_GMCSplashScreen@@UAEPAXI@Z (MCSplashScreen::`scalar deleting destructor')
  // MCX.EXE 2.99.7.2601 @ 0x006e4c80 ??1MCSplashScreen@@UAE@XZ (MCSplashScreen::~MCSplashScreen)
  ~MCSplashScreen() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e4d90 ?init@MCSplashScreen@@QAEJPAVFitIniFile@@@Z (MCSplashScreen::init)
  int32_t init(FitIniFile* fit);
  using GenericScreen::init;
  // MCX.EXE 2.99.7.2601 @ 0x006e60a0 ?destroy@MCSplashScreen@@UAEXXZ (MCSplashScreen::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006e6120 ?ShowGUIWindow@MCSplashScreen@@UAEXH@Z (MCSplashScreen::ShowGUIWindow)
  void ShowGUIWindow(int32_t show) override;
  // MCX.EXE 2.99.7.2601 @ 0x006e61d0 ?showBlock@MCSplashScreen@@QAEXJ@Z (MCSplashScreen::showBlock)
  void showBlock(int32_t index);

  int32_t blockCount = -1;           // +0x4dc
  uint8_t** blocks = nullptr;        // +0x4e0 (beside its block, blocksBlock: docs/fixes.md)
  void* blocksBlock = nullptr;       // +0x4e0 block, blockCount * 4 bytes (docs/fixes.md)

  static lPort* genericPort;               // 0x008084f0
  static char genericPortFileName[0x100];  // 0x008083f0
  static int32_t instanceCount;            // 0x008084f4
};

// vtable 0x007832b0
class LogChatWindow : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4d0); }
  // MCX.EXE 2.99.7.2601 @ 0x006f0530 ??_GLogChatWindow@@UAEPAXI@Z (LogChatWindow::`scalar deleting destructor')
  // MCX.EXE 2.99.7.2601 @ 0x0070b1b0 ??1LogChatWindow@@UAE@XZ (LogChatWindow::~LogChatWindow)
  ~LogChatWindow() override;
  // MCX.EXE 2.99.7.2601 @ 0x0070aed0 ?init@LogChatWindow@@QAEXJJJJJ@Z (LogChatWindow::init)
  void init(int32_t atX, int32_t atY, int32_t w, int32_t h, int32_t scrollback);
  using lObject::init;
  // MCX.EXE 2.99.7.2601 @ 0x0070b1e0 ?ShowGUIWindow@LogChatWindow@@UAEXH@Z (LogChatWindow::ShowGUIWindow)
  void ShowGUIWindow(int32_t show) override;
  // MCX.EXE 2.99.7.2601 @ 0x0070b1f0 ?destroy@LogChatWindow@@UAEXXZ (LogChatWindow::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x0070b270 ?handleNetworkMessage@LogChatWindow@@QAEXKPBX@Z (LogChatWindow::handleNetworkMessage)
  void handleNetworkMessage(uint32_t from, const void* message);
  // MCX.EXE 2.99.7.2601 @ 0x0070b2a0 ?processChatString@LogChatWindow@@QAEXKPADJ@Z (LogChatWindow::processChatString)
  void processChatString(uint32_t from, const char* text, int32_t kind);
  // MCX.EXE 2.99.7.2601 @ 0x0070b460 ?handleEvent@LogChatWindow@@UAEXPAVaEvent@@@Z (LogChatWindow::handleEvent)
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x0070b490 ?resize@LogChatWindow@@QAEXJ@Z (LogChatWindow::resize)
  void resize(int32_t h);
  using lObject::resize;
  // MCX.EXE 2.99.7.2601 @ 0x0070b640 ?reset@LogChatWindow@@QAEXXZ (LogChatWindow::reset)
  void reset();

  ScrollPane* scroll = nullptr;  // +0x4bc
  lPort* strip = nullptr;        // +0x4c0
  lChatInput* input = nullptr;   // +0x4c4
  int32_t field4c8 = 0;          // +0x4c8
  int32_t scrollback = 0;        // +0x4cc
};

// MCX.EXE 2.99.7.2601 @ 0x006edbf0 ?MyGetUserName@@YAHPADPAK@Z (MyGetUserName): the registry's Player Name, else the system's user name.
// FIX (A): docs/fixes.md (Logistics::init).
int32_t MyGetUserName(char* name, uint32_t* size);

extern int32_t multiPlayerColors[6];    // 0x00808618
extern int32_t numReadyRoomTimerTicks;  // 0x00808644

aObject* newPurchaseScreen();  // logpur.cpp
aObject* newRepairScreen();    // logrep.cpp
aObject* newSessionScreen();
// What Logistics::init (0x006edcc0) builds with code of other stories. FIX (A): docs/fixes.md (Logistics::init).
struct LogInitHooks {
  aObject* (*newRepairScreen)() = ::newRepairScreen;  // stands for lObject::operator new 0x4d4, RepairScreen::init 0x00707410
  aObject* (*newPurchaseScreen)() = ::newPurchaseScreen;  // lObject::operator new 0x4ec, PurchaseScreen::init 0x007064c0
  aObject* (*newSessionScreen)() = ::newSessionScreen;  // lObject::operator new 0x554 and its inline constructor (SessionScreen, M3)
  void (*lanScreen)(aObject*, aEvent*) = nullptr;           // LanScreenHandleEvent 0x00705d30
  void (*playerList)(aObject*, aEvent*) = nullptr;          // PlayerListHandleEvent 0x00705ae0
  void (*modemScreen)(aObject*, aEvent*) = nullptr;         // ModemScreenHandleEvent 0x00706020
  void (*modemList)(aObject*, aEvent*) = nullptr;           // ModemListHandleEvent 0x00705a70
  void (*serialScreen)(aObject*, aEvent*) = nullptr;        // SerialScreenHandleEvent 0x00705fb0
  void (*comPortText)(aObject*, aEvent*) = nullptr;         // ComPortTextHandleEvent 0x00705f00
  void (*readyRoomPlayerList)(aObject*, aEvent*) = nullptr; // ReadyRoomPlayerListHandleEvent 0x00705be0
  void (*loadSaveScreen)(aObject*, aEvent*) = LoadSaveScreenHandleEvent;      // LoadSaveScreenHandleEvent 0x00705dd0
  void (*prefScreen)(aObject*, aEvent*) = PrefScreenHandleEvent;  // PrefScreenHandleEvent 0x00706080
  UserHeap* (*makeHeap)() = nullptr;  // test seam: the heap Logistics::init makes (UserHeap 0x00647cd0, init 0x00647d40) when set
  int32_t (*registryPlayerName)(char* name, uint32_t* size) = nullptr;  // 0x006edbf0 MyGetUserName: RegQueryValueExA
  int32_t (*systemUserName)(char* name, uint32_t* size) = nullptr;  // 0x006edbf0 MyGetUserName: GetUserNameA
};
extern LogInitHooks logInitHooks;
