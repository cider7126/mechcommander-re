// docs/logistics.md (M2)
#include <cstdio>
#include <cstring>
#include <new>

#include "HonorB.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/sessionmanager.h"
#include "Lib/Cident.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Lib/File.h"
#include "Lib/win32file.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/linkup.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/logsession.h"
#include "logistics/loggen.h"
#include "logistics/ticker.h"
#include "main.h"
#include "logistics/logistics.h"
#include "logistics/misslog.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "network/multplyr.h"

LogMultiHooks logMultiHooks;
char holdString[0x100];  // 0x008084fc

namespace {
MultiPlayer* mplayer() { return static_cast<MultiPlayer*>(events.MPlayer); }

void readNetList(File* file, FullPathFileName& path, const char* name, const char* missing, FLinkedList<char>& list) {
  path.init(profilePath, name, ".rsp");
  uint32_t result = uint32_t(file->open(path.fullName, READ, 0x32));
  Assert(result == 0, result, missing, nullptr);
  uint8_t* line;
  while (true) {
    line = static_cast<uint8_t*>(logisticsHeap->malloc(0x29));
    file->readLine(line, 0x28);
    if (file->eof() != 0) break;
    list.Add(reinterpret_cast<char*>(line));
  }
  logisticsHeap->free(line);
  file->close();
}

void deleteMechList(void*& slot) {
  auto* list = static_cast<LogMechList*>(slot);
  if (list == nullptr) return;
  list->destroy();
  delete list;
  slot = nullptr;
}

void deleteVehicleList(void*& slot) {
  auto* list = static_cast<LogVehicleList*>(slot);
  if (list == nullptr) return;
  list->destroy();
  delete list;
  slot = nullptr;
}

// ofstream in text mode: open 0x007761ae (ios::out, filebuf::openprot), each '\n' written as "\r\n" by the CRT.
// FIX (A): docs/fixes.md (Logistics::prepareMultiplayerScenario).
class TextOut {
 public:
  explicit TextOut(const char* name) : handle(win32::CreateFileA(name, win32::GENERIC_WRITE, win32::CREATE_ALWAYS)) {}
  ~TextOut() {
    if (handle != nullptr) win32::CloseHandle(handle);
  }
  TextOut(const TextOut&) = delete;
  TextOut& operator=(const TextOut&) = delete;
  TextOut& operator<<(const char* text) {  // 0x0077653a
    for (; *text != 0; ++text) put(*text);
    return *this;
  }
  TextOut& operator<<(char c) {  // 0x007762c7
    put(c);
    return *this;
  }
  TextOut& operator<<(int32_t value) {  // 0x00776365, 0x007772a5
    char text[16];
    std::snprintf(text, sizeof text, "%d", int(value));
    return *this << text;
  }
  TextOut& operator<<(uint32_t value) {  // 0x00776223
    char text[16];
    std::snprintf(text, sizeof text, "%u", unsigned(value));
    return *this << text;
  }
  TextOut& operator<<(double value) {  // 0x00777183: "%.6g", the CRT's three-digit exponent
    char text[64];
    std::snprintf(text, sizeof text, "%.6g", value);
    char* e = std::strchr(text, 'e');
    if (e != nullptr && std::strlen(e + 2) < 3) {
      char digits[8];
      std::snprintf(digits, sizeof digits, "%03d", std::atoi(e + 2));
      std::strcpy(e + 2, digits);
    }
    return *this << static_cast<const char*>(text);
  }

 private:
  void put(char c) {
    if (handle == nullptr) return;
    uint32_t written = 0;
    if (c == '\n') win32::WriteFile(handle, "\r\n", 2, &written);
    else win32::WriteFile(handle, &c, 1, &written);
  }
  win32::HANDLE handle;
};

// multiPlayerColors 0x00808618 read at 0..8: past its six, 0x00808630 (zero), globalLogPtr 0x00808634, ResourcePoints
// 0x00808638. FIX (A): docs/fixes.md (Logistics::prepareMultiplayerScenario).
int32_t paintScheme(int32_t index) {
  if (index >= 0 && index < 6) return multiPlayerColors[index];
  if (index == 8) return ResourcePoints;
  return 0;
}

int32_t unitType(const void* unit) { return *static_cast<const int32_t*>(unit); }
}

// MCX.EXE 2.99.7.2601 @ 0x0070fac0 ?fillDPIDArray@SessionScreen@@QAEXPAKAAJH@Z
void logFillDPIDArray(aObject* screen, uint32_t* out, int32_t* count, int32_t team) {
  if (screen == nullptr) {  // FIX (A): docs/fixes.md (SessionScreen::fillDPIDArray): no session screen
    *count = 0;
    return;
  }
  static_cast<SessionScreen*>(screen)->fillDPIDArray(out, count, team);
}
// The session screen's +0x504 (team 0, the local team's) or +0x505 byte
char logSessionTechbase(aObject* screen, int32_t team) {
  if (screen == nullptr) return 1;  // FIX (A): docs/fixes.md (SessionScreen::fillDPIDArray): no session screen
  return team == 0 ? static_cast<SessionScreen*>(screen)->techbase1 : static_cast<SessionScreen*>(screen)->techbase2;
}
// DoExit 0x00706290 (M1): the stand-in, none
void logDoExit() {}
void logSendToGroup(void* manager, uint32_t group, void* message, uint32_t size) {
  static_cast<SessionManager*>(manager)->SendMessageToGroupGuaranteed(group, message, size);
}

// MCX.EXE 2.99.7.2601 @ 0x006f05a0 ?initializeMultiplayer@Logistics@@QAEXXZ (Logistics::initializeMultiplayer)
void Logistics::initializeMultiplayer() {
  Assert(events.MPlayer != nullptr, 0, "initializeMultiplayer failed: no MPlayer object.", nullptr);
  MultiPlayer* mp = mplayer();
  if (mp == nullptr) return;  // FIX (A): docs/fixes.md (Logistics::initializeMultiplayer)
  if (logFields.requiredAssigned != 0) return;
  for (int32_t& checkedIn : mp->sessionCheckedIn) checkedIn = 0;
  mp->inMission = 1;
  if (logFields.field18f8 == nullptr) logFields.field18f8 = logisticsHeap->malloc(500);
  uint32_t teammates[6] = {};
  uint32_t enemies[6] = {};
  int32_t numTeammates = 0;
  int32_t numEnemies = 0;
  logMultiHooks.fillDPIDArray(logFields.sessionScreen, teammates, &numTeammates, 1);
  logMultiHooks.fillDPIDArray(logFields.sessionScreen, enemies, &numEnemies, 0);
  for (int32_t i = 0; i < numTeammates; ++i) {
    if (i >= 6) break;  // FIX (A): docs/fixes.md (Logistics::initializeMultiplayer)
    auto* mechs = new LogMechList;
    logFields.mpLists[i] = mechs;
    mechs->owner = teammates[i];
    auto* vehicles = new LogVehicleList;
    logFields.mpLists[6 + i] = vehicles;
    vehicles->owner = teammates[i];
  }
  for (int32_t i = 0; i < numEnemies; ++i) {
    if (i >= 6) break;  // FIX (A): docs/fixes.md (Logistics::initializeMultiplayer)
    auto* mechs = new LogMechList;
    logFields.mpLists[3 + i] = mechs;
    mechs->owner = enemies[i];
    auto* vehicles = new LogVehicleList;
    if (9 + i < 12) logFields.mpLists[9 + i] = vehicles;  // FIX (A): docs/fixes.md (Logistics::initializeMultiplayer)
    vehicles->owner = enemies[i];
  }
  auto* file = new File;
  FullPathFileName path;
  readNetList(file, path, "netmechs", "File <netmechs.rsp> not found", logFields.netMechs);
  readNetList(file, path, "netwars", "File <netwars.rsp> not found", logFields.netWarriors);
  readNetList(file, path, "netvhcls", "File <netvehicles.rsp> not found", logFields.netVehicles);
  auto* manager = static_cast<SessionManager*>(mp->sessionManager);
  int32_t local = -1;
  for (int32_t i = 0; i < numTeammates && i < 6; ++i) {
    if (teammates[i] == manager->localPlayer->id) {
      local = i;
      break;
    }
  }
  Assert(local != -1, 0, "Local player not in teammate list.", nullptr);
  SetupSlotsForMultiplayer(local, numTeammates);
  logFields.networkMission = static_cast<char*>(logisticsHeap->malloc(0x80));
  logFields.mpWarriors = new LogWarriorList;
  mp->chatCallback = missionHooks.logisticsChat;  // LogisticsChatCallback 0x006fe650
  for (int32_t zone = 0; zone < 3; ++zone) {
    for (int32_t slot = 0; slot < 4; ++slot) {
      auto* home = new DropSlot;
      if (home != nullptr) {
        home->zone = zone;
        home->slot = slot;
        home->unit = nullptr;
      }
      logFields.dropSlots[0][zone * 4 + slot] = home;
      auto* other = new DropSlot;
      if (other != nullptr) {
        other->zone = zone;
        other->slot = slot;
        other->unit = nullptr;
      }
      logFields.dropSlots[1][zone * 4 + slot] = other;
    }
  }
  const char techbase = logMultiHooks.sessionTechbase(logFields.sessionScreen, mp->localTeam);
  std::strcpy(logFields.purchaseFile, techbase == 1 ? "ispur" : "clanpur");
  logFields.requiredAssigned = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006f0b10 ?SetupSlotsForMultiplayer@Logistics@@IAEXHH@Z (Logistics::SetupSlotsForMultiplayer)
void Logistics::SetupSlotsForMultiplayer(int32_t local, int32_t players) {
  if (players == 0) return;  // FIX (A): docs/fixes.md (Logistics::SetupSlotsForMultiplayer)
  const int32_t perPlayer = 12 / players;
  const int32_t first = perPlayer * local;
  for (int32_t i = 0; i < 12; ++i) logFields.deploySlot[i] = 0;
  for (int32_t i = first; i < first + perPlayer; ++i) {
    if (i < 0 || i >= 16) continue;  // FIX (A): docs/fixes.md (Logistics::SetupSlotsForMultiplayer)
    logFields.deploySlot[i] = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006f0b60 ?destroyMultiplayer@Logistics@@QAEXXZ (Logistics::destroyMultiplayer)
void Logistics::destroyMultiplayer() {
  if (logFields.requiredAssigned == 0) return;
  logisticsHeap->free(logFields.networkMission);
  logFields.networkMission = nullptr;
  if (events.MPlayer != nullptr) mplayer()->chatCallback = multiPlayerHooks.handleAppChat;  // handleAppChat 0x00601df0
  FLinkedList<char>& mechs = logFields.netMechs;
  int32_t count = mechs.count;
  mechs.current = mechs.head;
  for (; count > 0; --count) {
    mechs.current = mechs.head;
    logisticsHeap->free(mechs.head != nullptr ? mechs.head->data : nullptr);
    mechs.Del(mechs.current->data);
    if (mechs.current != nullptr && mechs.current != mechs.tail) mechs.current = mechs.current->next;
  }
  // 0x006f0c09: from the current link, not the head; Del's current moves it on
  FLinkedList<char>& warriors = logFields.netWarriors;
  count = warriors.count;
  warriors.current = warriors.head;
  for (; count > 0; --count) {
    logisticsHeap->free(warriors.current->data);
    warriors.Del(warriors.current->data);
    if (warriors.current != nullptr && warriors.current != warriors.tail) warriors.current = warriors.current->next;
  }
  FLinkedList<char>& vehicles = logFields.netVehicles;
  count = vehicles.count;
  vehicles.current = vehicles.head;
  for (; count > 0; --count) {
    vehicles.current = vehicles.head;
    logisticsHeap->free(vehicles.head != nullptr ? vehicles.head->data : nullptr);
    vehicles.Del(vehicles.current->data);
    if (vehicles.current != nullptr && vehicles.current != vehicles.tail) vehicles.current = vehicles.current->next;
  }
  if (logFields.field18f8 != nullptr) {
    logisticsHeap->free(logFields.field18f8);
    logFields.field18f8 = nullptr;
  }
  // 0x006f0d0b: lists 0, 1, 3, 4, 5 and 6, 7, 9, 10, 11; this team's third (2 and 8) is left
  for (int32_t i = 0; i < 3; ++i) {
    if (i < 2) {
      deleteMechList(logFields.mpLists[i]);
      deleteVehicleList(logFields.mpLists[6 + i]);
    }
    deleteMechList(logFields.mpLists[3 + i]);
    deleteVehicleList(logFields.mpLists[9 + i]);
  }
  if (logFields.mpWarriors != nullptr) {
    logFields.mpWarriors->destroy();
    delete logFields.mpWarriors;
  }
  logFields.mpWarriors = nullptr;
  logFields.requiredAssigned = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006f2080 ?setUpMPPurchasing@Logistics@@QAEXPAD@Z (Logistics::setUpMPPurchasing)
void Logistics::setUpMPPurchasing(const char* purchaseFile) {
  auto* file = new FitIniFile;
  if (logFields.purchaseMechs != nullptr) campaignHooks.deleteMechList(logFields.purchaseMechs);
  PurMechList* mechList = campaignHooks.newMechList();
  logFields.purchaseMechs = mechList;
  if (logFields.purchaseVehicles != nullptr) campaignHooks.deleteVehicleList(logFields.purchaseVehicles);
  PurVehicleList* vehicleList = campaignHooks.newVehicleList();
  logFields.purchaseVehicles = vehicleList;
  if (logFields.purchasePilots != nullptr) {
    if (campaignHooks.destroyPilotList != nullptr)
      campaignHooks.destroyPilotList(logFields.purchasePilots);
    else
      logFields.purchasePilots->destroy();
    delete logFields.purchasePilots;
  }
  PurPilotList* pilotList = new PurPilotList{};
  logFields.purchasePilots = pilotList;
  if (logFields.purchaseComponents != nullptr) {
    logFields.purchaseComponents->destroy();
    delete logFields.purchaseComponents;
  }
  InventoryList* components = new InventoryList;
  logFields.purchaseComponents = components;
  campaignHooks.initMechList(mechList);
  campaignHooks.initVehicleList(vehicleList);
  pilotList->head = nullptr;
  pilotList->count = 0;
  char text[256];
  std::snprintf(text, sizeof text, "%s%s.fit", missionPath, purchaseFile);
  int32_t result = file->open(text, READ, 0x32);
  Assert(result == 0, 0, " could not open mission purchasing file ", nullptr);
  int32_t found = file->seekBlock("Header");
  Assert(found == 0, 0, " could not find header block in purchasing file ", nullptr);
  int32_t numMechs, numVehicles, numComponents, numWarriors, numGifts;
  found = file->readIdLong("NumMechs", numMechs);
  Assert(found == 0, 0, " could not read NumMechs in purchasing file ", nullptr);
  found = file->readIdLong("NumVehicles", numVehicles);
  Assert(found == 0, 0, " could not read NumVehicles in purchasing file ", nullptr);
  found = file->readIdLong("NumComponants", numComponents);
  Assert(found == 0, 0, " could not read NumComponants in purchasing file ", nullptr);
  found = file->readIdLong("NumWarriors", numWarriors);
  Assert(found == 0, 0, " could not read NumWarriors in purchasing file ", nullptr);
  found = file->readIdLong("NumGifts", numGifts);
  if (found != 0) numGifts = 0;
  char name[12] = {};
  char nameJ[12] = {};
  char nameW[12] = {};
  int32_t available = 0;
  int32_t availableJ = 0;
  int32_t availableW = 0;
  char type[4] = {};  // 0x006f22b7: the argument's own slot
  for (int32_t gift = 0; gift < numGifts; ++gift) {
    std::snprintf(text, sizeof text, "Gift%d", gift);
    found = file->seekBlock(text);
    Assert(found == 0, 0, " could not find Gift block in purchasing file ", nullptr);
    uint32_t read = uint32_t(file->readIdString("GiftType", type, 2));
    Assert(read == 0, read, " No gift type ", nullptr);
    int32_t status = file->readIdLong("NumAvailable", available);
    if (status == 0) status = file->readIdString("Filename", name, 9);
    Assert(status == 0, 0, "Error reading Gift data ", nullptr);
    std::snprintf(text, sizeof text, "pv%s", name);
    int32_t required = 0;
    found = file->readIdBoolean("Required", required);
    if (found != 0) required = 0;
    if (type[0] == 'V') {
      for (int32_t i = 0; i < available; ++i) logFields.vehiclesA->addVehicle(text, required, 0, 1);
    } else if (type[0] == 'M') {
      for (int32_t i = 0; i < available; ++i) logFields.mechsA->addMech(text, required, 1, 1);
    }
  }
  for (int32_t index = numMechs - 1; index >= 0; --index) {
    std::snprintf(text, sizeof text, "Mech%d", index);
    found = file->seekBlock(text);
    Assert(found == 0, 0, " could not find mech block in purchasing file ", nullptr);
    found = file->readIdLong("TypeAAvailable", available);
    if (found == 0) file->readIdString("TypeAFile", name, 9);
    found = file->readIdLong("TypeJAvailable", availableJ);
    if (found == 0) file->readIdString("TypeJFile", nameJ, 9);
    found = file->readIdLong("TypeWAvailable", availableW);
    if (found == 0) file->readIdString("TypeWFile", nameW, 9);
    campaignHooks.addPurMech(mechList, name, available, nameJ, availableJ, nameW, availableW);
  }
  for (int32_t index = numVehicles - 1; index >= 0; --index) {
    std::snprintf(text, sizeof text, "Vehicle%d", index);
    found = file->seekBlock(text);
    Assert(found == 0, 0, " could not find vehicle block in purchasing file ", nullptr);
    int32_t status = file->readIdLong("NumAvailable", available);
    if (status == 0) status = file->readIdString("Filename", name, 9);
    Assert(status == 0, 0, "Error reading Purchasing vehicle data ", nullptr);
    std::snprintf(text, sizeof text, "pv%s", name);
    campaignHooks.addPurVehicle(vehicleList, text, available);
  }
  for (int32_t index = 0; index < numComponents; ++index) {
    char label[128];
    std::snprintf(label, sizeof label, "Componant%d", index);
    uint32_t read = uint32_t(file->seekBlock(label));
    Assert(read == 0, read, " Could not find Purchasing Component block", nullptr);
    uint8_t masterId = 0;
    read = uint32_t(file->readIdUChar("ComponantID", masterId));
    Assert(read == 0, read, " Could not find Purchasing Component masterID", nullptr);
    int32_t count = 0;
    read = uint32_t(file->readIdLong("NumAvailable", count));
    Assert(read == 0, read, " Could not find Purchasing Component Num Available", nullptr);
    LogInventoryStat* stat = components->createStat(uint8_t(index), 0, 0, 0, int16_t(count), int16_t(count), 0xff);
    components->addItem(masterId, stat, index);
    components->loadDescription(components->getIndexFromMasterID(masterId), nullptr);
  }
  LogWarriorList* warriors = logFields.warriorsA;
  for (int32_t index = 0; index < numWarriors; ++index) {
    char profile[128];
    std::snprintf(profile, sizeof profile, "Warrior%d", index);
    uint32_t read = uint32_t(file->seekBlock(profile));
    Assert(read == 0, read, " Could not find Purchasing Warrior block", nullptr);
    read = uint32_t(file->readIdString("Profile", profile, 0x7f));
    Assert(read == 0, read, " Could not find Purchasing Warrior profile", nullptr);
    FitIniFile pilot;
    FullPathFileName path;
    path.init(warriorPath, profile, ".fit");
    read = uint32_t(pilot.open(path.fullName, READ, 0x32));
    Assert(read == 0, read, " could not open Purchasing Pilot profile file ", nullptr);
    read = uint32_t(pilot.seekBlock("General"));
    Assert(read == 0, read, " Could find General Block in PIlot file ", nullptr);
    char callsign[256];
    read = uint32_t(pilot.readIdString("Callsign", callsign, 0xff));
    Assert(read == 0, read, " Could not find Callsign in General Block ", nullptr);
    pilot.close();
    if (warriors->exists(callsign) == 0 && logFields.warriorsB->exists(callsign) == 0) {
      if (campaignHooks.addPilot != nullptr)
        campaignHooks.addPilot(pilotList, profile, 0);
      else
        pilotList->addPilot(profile, 0);
    }
  }
  file->close();
  delete file;
}

// MCX.EXE 2.99.7.2601 @ 0x006fe6a0 ?prepareMultiplayerScenario@Logistics@@QAEJPAD0@Z (Logistics::prepareMultiplayerScenario)
int32_t Logistics::prepareMultiplayerScenario(char* name, const char* bridge) {
  MultiPlayer* mp = mplayer();
  const int32_t home = mp->playersOnHomeTeam()->count;
  DropSlot** isSlots;
  DropSlot** clanSlots;
  int32_t homeTeamId, otherTeamId, isPlayers, clanPlayers;
  char side[256];
  if (mp->teamTarget == int32_t(mp->clanGroup)) {
    clanSlots = logFields.dropSlots[0];
    isSlots = logFields.dropSlots[1];
    homeTeamId = 1;
    otherTeamId = 0;
    std::snprintf(side, sizeof side, "Clan");
    clanPlayers = home;
    isPlayers = mp->numPlayers() - home;
  } else {
    isSlots = logFields.dropSlots[0];
    clanSlots = logFields.dropSlots[1];
    homeTeamId = 0;
    otherTeamId = 1;
    std::snprintf(side, sizeof side, "IS");
    isPlayers = home;
    clanPlayers = mp->numPlayers() - home;
  }
  char text[260];
  std::snprintf(text, sizeof text, "%s%s.fit", saveTempPath, bridge);
  TextOut out(text);
  std::snprintf(text, sizeof text, "%s%s.fit", missionPath, name);
  auto* in = new File;
  uint32_t result = uint32_t(in->open(text, READ, 0x32));
  Assert(result == 0, result, "Could not open input mission file", nullptr);
  uint8_t line[512];
  while (in->eof() == 0) {
    in->readLine(line, 0x1ff);
    const char* l = reinterpret_cast<const char*>(line);
    if (std::strstr(l, "[Campaign]") != nullptr || std::strstr(l, "FITend") != nullptr) break;
    out << l << '\n';
  }
  delete in;
  auto* mission = new FitIniFile;
  result = uint32_t(mission->open(text, READ, 0x32));
  Assert(result == 0, result, "Could not open input mission file", nullptr);
  result = uint32_t(mission->seekBlock("Campaign"));
  Assert(result == 0, result, "Could not find campaign block", nullptr);
  out << "[Campaign]" << '\n';
  result = uint32_t(mission->readIdString("MapFile", reinterpret_cast<char*>(line), 0x1ff));
  Assert(result == 0, result, "Could not find map file", nullptr);
  out << "st MapFile = \"" << reinterpret_cast<const char*>(line) << "\"" << '\n';
  int32_t value = 0;
  result = uint32_t(mission->readIdLong("MaxTonnage", value));
  Assert(result == 0, result, "Could not find max tonnage", nullptr);
  // 0x006fe9a8: idiv by the home team's count. FIX (A): docs/fixes.md (Logistics::prepareMultiplayerScenario)
  value = home != 0 ? value / home : 0;
  out << "l MaxTonnage = " << value << '\n';
  result = uint32_t(mission->readIdLong("NumDropZones", value));
  Assert(result == 0, result, "Could not find numdropzones", nullptr);
  out << "l NumDropZones = " << value << '\n';
  char key[256];
  std::snprintf(key, sizeof key, "%sBriefingFile", side);
  result = uint32_t(mission->readIdString(key, reinterpret_cast<char*>(line), 0x1ff));
  Assert(result == 0, result, "Could not find briefing file", nullptr);
  out << "st BriefingFile = \"" << reinterpret_cast<const char*>(line) << "\"" << '\n' << '\n';
  int32_t large[2], small[2], sensor[2], camera[2];
  Assert(mission->seekBlock("ISArtillery") == 0, 0, "No [ISArtillery] section in mission file", nullptr);
  mission->readIdLong("NumLargeStrikes", value);
  large[0] = isPlayers == 0 ? 0 : value / isPlayers;
  mission->readIdLong("NumSmallStrikes", value);
  small[0] = isPlayers == 0 ? 0 : value / isPlayers;
  mission->readIdLong("NumSensorStrikes", value);
  sensor[0] = isPlayers == 0 ? 0 : value / isPlayers;
  mission->readIdLong("NumCameraStrikes", value);
  camera[0] = isPlayers == 0 ? 0 : value / isPlayers;
  Assert(mission->seekBlock("ClanArtillery") == 0, 0, "No [Clan Artillery] section in mission file", nullptr);
  Assert(mission->readIdLong("NumLargeStrikes", value) == 0, 0, "No Clan NumLargeStrikes section in mission file", nullptr);
  large[1] = clanPlayers == 0 ? 0 : value / clanPlayers;
  Assert(mission->readIdLong("NumSmallStrikes", value) == 0, 0, "No Clan NumSmallStrikes section in mission file", nullptr);
  small[1] = clanPlayers == 0 ? 0 : value / clanPlayers;
  Assert(mission->readIdLong("NumSensorStrikes", value) == 0, 0, "No Clan NumSensorStrikes section in mission file", nullptr);
  sensor[1] = clanPlayers == 0 ? 0 : value / clanPlayers;
  Assert(mission->readIdLong("NumCameraStrikes", value) == 0, 0, "No Clan NumCameraStrikes section in mission file", nullptr);
  camera[1] = clanPlayers == 0 ? 0 : value / clanPlayers;
  auto* manager = static_cast<SessionManager*>(mp->sessionManager);
  FLinkedList<FIDPPlayer>* players = manager->GetPlayers(nullptr);
  for (FLink<FIDPPlayer>* link = players->head; link != nullptr && link->data != nullptr; link = link->next) {
    FIDPPlayer* player = link->data;
    const int32_t clan = player->IsInGroup(mp->innerSphereGroup) == 0 ? 1 : 0;
    out << "[Commander:" << player->playerNumber << "]" << '\n';
    out << "l NumSmallStrikes\t\t= " << small[clan] << '\n';
    out << "l NumLargeStrikes\t\t= " << large[clan] << '\n';
    out << "l NumSensorStrikes\t\t= " << sensor[clan] << '\n';
    out << "l NumCameraDrones\t\t= " << camera[clan] << '\n' << '\n';
  }
  LogWarriorList* remote = logFields.mpWarriors;
  const int32_t assigned = logFields.warriorsB->count;
  int32_t numWarriors = remote->count + assigned;
  int32_t warrior = 1;
  for (LogWarrior* w = logFields.warriorsB->head; w != nullptr; w = w->next, ++warrior) {
    out << "[Warrior" << warrior << "]" << '\n';
    out << "st Profile = \"" << w->fileName << "\"" << '\n';
    out << "st Brain = \"pbrain\"\n\n";
  }
  for (LogWarrior* w = remote->head; w != nullptr; w = w->next, ++warrior) {
    out << "[Warrior" << warrior << "]" << '\n';
    out << "st Profile = \"" << w->fileName << "\"\n";
    out << "st Brain = \"pbrain\"\n\n";
  }
  for (int32_t i = 0; i < 12; ++i) {
    const int32_t mechIndex = logFields.deployedMech[i][0];
    const int32_t vehicleIndex = logFields.deployedMech[i][1];
    DropSlot* slot = logFields.dropSlots[0][i];
    if (mechIndex < 0) {
      if (vehicleIndex < 0) continue;
      LogVehicle* vehicle = nullptr;
      logFields.vehiclesB->getVehicleInfo(vehicleIndex, vehicle);
      Assert(slot->unit == nullptr, 0, "local/remote vehicle conflict", nullptr);
      slot->unit = vehicle;
      vehicle->commanderId = mp->localPlayer;
    } else {
      LogMech* mech = nullptr;
      logFields.mechsB->getMechInfo(mechIndex, &mech);
      Assert(slot->unit == nullptr, 0, "local/remote mech conflict", nullptr);
      slot->unit = mech;
      mech->commanderId = mp->localPlayer;
    }
  }
  const int32_t controlType = 3 - (mp->isServer != 0 ? 1 : 0);
  const uint32_t homeCount = uint32_t(mp->playersOnHomeTeam()->count);
  const uint32_t enemyCount = uint32_t(mp->playersOnEnemyTeam()->count);
  Assert(enemyCount != 0, enemyCount, " No Enemy Team ", nullptr);
  Assert(homeCount != 0, homeCount, " No Home Team ", nullptr);
  // 0x006ff10c: idiv. FIX (A): docs/fixes.md (Logistics::prepareMultiplayerScenario)
  const int32_t homePer = homeCount != 0 ? 12 / int32_t(homeCount) : 0;
  const int32_t enemyPer = enemyCount != 0 ? 12 / int32_t(enemyCount) : 0;
  int32_t commanders[25] = {};  // ebp-0x130: each part's commander, 0xff after the last
  int32_t part = 1;
  MissionLogisticsBridge writer;
  DropSlot** tables[2] = {isSlots, clanSlots};
  for (int32_t t = 0; t < 2; ++t) {
    DropSlot** table = tables[t];
    const int32_t zoneBase = t * 3;
    const bool isHome = table == logFields.dropSlots[0];
    const int32_t colorBase = isHome ? 0 : 3;
    const int32_t per = isHome ? homePer : enemyPer;
    for (int32_t i = 0; i < 12; ++i) {
      DropSlot* slot = table[i];
      void* unit = slot->unit;
      if (unit == nullptr) continue;
      const int32_t color = (per != 0 ? i / per : 0) + colorBase;
      std::snprintf(text, sizeof text, "part%d", part);
      const int32_t type = unitType(unit);
      auto* mech = static_cast<LogMech*>(unit);
      auto* vehicle = static_cast<LogVehicle*>(unit);
      if (type == 1)
        writer.logisticsMechProfileWriter(text, mech, 0);
      else
        writer.logisticsVehicleProfileWriter(text, vehicle, 0);
      const uint32_t chassis = type == 1 ? mech->chassis : vehicle->chassis;
      const int32_t playerPart = type == 1 ? mech->field84 : vehicle->field84;
      const int32_t commander = type == 1 ? mech->commanderId : vehicle->commanderId;
      out << "[Part" << part << "]" << '\n';
      out << "ul ObjectNumber         = " << chassis << '\n';
      out << "ul ControlType          = " << controlType << '\n';
      out << "b PlayerPart            = " << (playerPart != 0 ? "True" : "False") << '\n';
      out << "ul ControlDataType      = " << type << '\n';
      out << "c MyIcon                = 0" << '\n';
      out << "c TeamId\t\t\t\t= " << (isHome ? homeTeamId : otherTeamId) << '\n';
      out << "l CommanderId\t\t    = " << commander << '\n';
      out << "st ObjectProfile        = \"" << static_cast<const char*>(text) << "\"" << '\n';
      out << "ul Gesture              = 2" << '\n';
      out << "l PaintScheme           = " << paintScheme(color) << '\n';
      out << "f Velocity              = 0.0" << '\n';
      out << "l Active                = 1" << '\n';
      out << "l Exists                = 1" << '\n';
      const int32_t zone = zoneBase + slot->zone;
      const int32_t at = zone * 4 + slot->slot;
      out << "f PositionX             = "
          << double(logFields.dropOffset[at][0]) + double(logFields.mpPosition(zone * 2)) << '\n';
      out << "f PositionY             = "
          << double(logFields.mpPosition(zone * 2 + 1)) + double(logFields.dropOffset[at][1]) << '\n';
      out << "f PositionZ             = -1.0" << '\n';
      out << "f Rotation              = " << double(logFields.dropOffset[at][2]) << '\n';
      if (type == 1) {
        const int32_t pilot = mech->field84 == 0 ? remote->getWarriorIndex(mech->warrior) + 1 + assigned : mech->pilot + 1;
        out << "ul Pilot                = " << pilot;
      } else {
        ++numWarriors;
        out << "ul Pilot                = " << numWarriors << '\n';
        out << '\n';
        out << "[Warrior" << numWarriors << "]" << '\n';
        out << "st Profile=\"PCREWB\"" << '\n';
        out << "st Brain=\"pbrain\"";
      }
      out << '\n';
      out << '\n';
      if (part - 1 < 24) commanders[part - 1] = commander;  // FIX (A): docs/fixes.md (Logistics::prepareMultiplayerScenario)
      ++part;
    }
  }
  out << "[Parts]" << '\n';
  out << "ul NumParts = " << part - 1 << '\n';
  out << "b AlliedTeam = False" << '\n';
  out << "[Warriors]\n";
  out << "ul NumWarriors = " << numWarriors << '\n';
  out << "uc CaptureChance = 0\n\n";
  if (part - 1 < 25) commanders[part - 1] = 0xff;
  // 0x006ff6f8: the groups, four slots at most, a commander's next group numbered on
  int32_t partAt = 0;
  int32_t current = commanders[0];
  for (int32_t t = 0; t < 2; ++t) {
    DropSlot** table = tables[t];
    int32_t inGroup = 0;
    int32_t group = 0;
    for (int32_t i = 0; i < 12;) {
      if (table[i]->unit != nullptr) {
        ++partAt;
        ++inGroup;
      }
      ++i;
      const int32_t next = partAt < 25 ? commanders[partAt] : 0;
      if (i % 4 == 0 || next != current) {
        if (inGroup > 0) {
          out << "[Commander" << current << "Group:" << group << "]" << '\n';
          out << "l[12] Mates             = ";
          for (int32_t k = partAt - inGroup + 1; k <= partAt; ++k) out << k << ", ";
          for (int32_t k = inGroup; k < 11; ++k) out << int32_t(0) << ", ";
          out << int32_t(0) << '\n';
          if (next == current) ++group;
        }
        if (next != current) group = 0;
        inGroup = 0;
        current = next;
      }
    }
  }
  out << '\n';
  out << "FITend" << '\n' << '\n';
  return 0;
}

namespace {
// Logistics +0x18d0, +0x18e0 walks (0x006fd99c, 0x006fd9d3)
const char* netName(FLinkedList<char>& list, uint32_t index) {
  FLink<char>* link = list.head;
  if (link == nullptr) return nullptr;
  for (; index != 0; --index) {
    if (link->next == nullptr) return nullptr;
    link = link->next;
  }
  return link->data;
}

uint32_t localId() { return static_cast<SessionManager*>(mplayer()->sessionManager)->localPlayer->id; }

void deleteLPort(lPort* port) { delete port; }

// message +0xd + 2 * k (0x006fe2eb)
uint32_t packInventory(const InventoryList* inventory, uint8_t* out) {
  uint32_t count = 0;
  for (LogInventoryItem* item = inventory->head; item != nullptr; item = item->next) {
    if (item->stats == nullptr) continue;
    const uint8_t master = item->masterId;
    for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
      if (count >= (500 - 0xd) / 2) return count;  // FIX (A): docs/fixes.md (Logistics::SendAddMechMessage)
      out[0xd + 2 * count] = master;
      out[0xe + 2 * count] = 0;
      ++count;
    }
  }
  return count;
}

void unpackInventory(InventoryList*& inventory, const uint8_t* message) {
  if (inventory != nullptr) {
    inventory->destroy();
    delete inventory;
  }
  inventory = new InventoryList;
  for (int32_t k = 0; k < message[0xc]; ++k) {
    LogInventoryStat* stat = inventory->createStat(uint8_t(k), 0, 0, 0, 0, 1, 0xff);
    inventory->addItem(message[0xd + 2 * k], stat, -1);
  }
}

uint32_t teamGroup(const uint8_t* message) {
  return (message[8] & 2) != 0 ? mplayer()->clanGroup : mplayer()->innerSphereGroup;
}
}

// MCX.EXE 2.99.7.2601 @ 0x006fd5e0 ?FindMPMechList@Logistics@@IAEPAVLogMechList@@KHPAH@Z (Logistics::FindMPMechList)
LogMechList* Logistics::FindMPMechList(uint32_t id, int32_t teammate, int32_t* index) {
  LogMechList* found = nullptr;
  void** lists = &logFields.mpLists[teammate != 0 ? 0 : 3];
  if (index != nullptr) *index = -1;
  for (int32_t i = 0; i < 3; ++i) {
    auto* list = static_cast<LogMechList*>(lists[i]);
    if (list != nullptr && list->owner == id) {
      found = list;
      if (index != nullptr) *index = i;
      break;
    }
  }
  if (found == nullptr) {
    TextOut out("nomechlist.log");
    out << "Deploying mech - isTeammate = " << teammate << '\n';
    FIDPPlayer* player = static_cast<SessionManager*>(mplayer()->sessionManager)->GetPlayer(id);
    // FIX (A): docs/fixes.md (Logistics::FindMPMechList)
    out << "Player is " << (player != nullptr ? player->shortName : "") << "with id: " << id << '\n';
    for (int32_t i = 0; i < 3; ++i) {
      out << "Sanity Check!!!" << '\n';
      auto* friendly = static_cast<LogMechList*>(logFields.mpLists[i]);
      out << "Friendly List DPID " << i << " = ";
      if (friendly == nullptr) out << "NULL List!";
      else out << int32_t(friendly->owner);
      out << '\n';
      auto* enemy = static_cast<LogMechList*>(logFields.mpLists[3 + i]);
      out << "Enemy List DPID " << i << " = ";
      if (enemy == nullptr) out << "NULL List!";
      else out << int32_t(enemy->owner);
      out << '\n';
    }
  }
  Assert(found != nullptr, 0, " Could not find a List to add mech to.  Save nomechlist.log file!!!!!!!!! ", nullptr);
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x006fd870 ?FindMPVehicleList@Logistics@@IAEPAVLogVehicleList@@KH@Z (Logistics::FindMPVehicleList)
LogVehicleList* Logistics::FindMPVehicleList(uint32_t id, int32_t teammate) {
  LogVehicleList* found = nullptr;
  void** lists = &logFields.mpLists[teammate != 0 ? 6 : 9];
  for (int32_t i = 0; i < 3; ++i) {
    auto* list = static_cast<LogVehicleList*>(lists[i]);
    if (list != nullptr && list->owner == id) {
      found = list;
      break;
    }
  }
  Assert(found != nullptr, 0, " Could not find a List to add vehicle to ", nullptr);
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x006fd950 ?AddMechFromNetworkMessage@Logistics@@IAEPAVLogPart@@PAVLogMechList@@PAVFIMessageHeader@@@Z (Logistics::AddMechFromNetworkMessage)
LogMech* Logistics::AddMechFromNetworkMessage(LogMechList* list, const uint8_t* message) {
  const uint32_t group = teamGroup(message);
  const char* name = netName(logFields.netMechs, uint32_t(message[9]) * 3 + ((message[8] & 0xc) >> 2));
  const char* pilot = netName(logFields.netWarriors, message[10]);
  if (list == nullptr || name == nullptr || pilot == nullptr) return nullptr;  // FIX (A): docs/fixes.md (Logistics::AddMechFromNetworkMessage)
  LogMech* mech = list->addMech(name, 0, 1, uint32_t(mplayer()->teamTarget) == group ? 1 : 0);
  LogWarriorList* warriors = logFields.mpWarriors;
  warriors->addWarrior(pilot, 0);
  LogWarrior* warrior = nullptr;
  warriors->getWarriorInfo(0, warrior);
  mech->warrior = warrior;
  unpackInventory(mech->inventory, message);
  return mech;
}

// MCX.EXE 2.99.7.2601 @ 0x006fdac0 ?AddVehicleFromNetworkMessage@Logistics@@IAEPAVLogPart@@PAVLogVehicleList@@PAVFIMessageHeader@@@Z (Logistics::AddVehicleFromNetworkMessage)
LogVehicle* Logistics::AddVehicleFromNetworkMessage(LogVehicleList* list, const uint8_t* message) {
  const uint32_t group = teamGroup(message);
  const char* name = netName(logFields.netVehicles, message[9]);
  if (list == nullptr || name == nullptr) return nullptr;  // FIX (A): docs/fixes.md (Logistics::AddMechFromNetworkMessage)
  LogVehicle* vehicle = list->addVehicle(name, 0, 0, uint32_t(mplayer()->teamTarget) == group ? 1 : 0);
  unpackInventory(vehicle->inventory, message);
  return vehicle;
}

// MCX.EXE 2.99.7.2601 @ 0x006fdbd0 ?HandleDeployForceMessage@Logistics@@QAEXKPBX@Z (Logistics::HandleDeployForceMessage)
void Logistics::HandleDeployForceMessage(uint32_t from, const void* body) {
  const auto* message = static_cast<const uint8_t*>(body);
  if (logFields.field18f8 == nullptr) initializeMultiplayer();
  MultiPlayer* mp = mplayer();
  Assert(from != localId(), 0, "Got a deploy message from ourselves!", nullptr);
  const uint32_t target = uint32_t(mp->teamTarget);
  const int32_t teammate = target == teamGroup(message) ? 1 : 0;
  Assert(target == mp->innerSphereGroup || target == mp->clanGroup, 0, "Local player is not on a team!", nullptr);
  const int32_t row = (message[8] >> 4) & 3;
  const int32_t column = message[8] >> 6;
  const int32_t slot = column + row * 4;
  if (slot >= 12) return;  // FIX (A): docs/fixes.md (Logistics::HandleDeployForceMessage)
  BriefingScreen* briefing = logFields.briefingScreen;
  void* part;
  if ((message[8] & 1) == 0) {
    LogVehicle* vehicle = AddVehicleFromNetworkMessage(FindMPVehicleList(from, teammate), message);
    if (vehicle == nullptr) return;  // FIX (A): docs/fixes.md (Logistics::AddMechFromNetworkMessage)
    vehicle->field84 = 0;
    if (teammate != 0) {
      auto* block = new MechBriefBlock;
      vehicle->field0c8 = block;
      block->init(vehicle, briefing, briefing->slots[slot].left, briefing->slots[slot].top);
    }
    part = vehicle;
  } else {
    LogMech* mech = AddMechFromNetworkMessage(FindMPMechList(from, teammate, nullptr), message);
    if (mech == nullptr) return;  // FIX (A): docs/fixes.md (Logistics::AddMechFromNetworkMessage)
    mech->field84 = 0;
    if (teammate != 0) {
      mech->calcStatus();
      auto* block = new MechBriefBlock;
      mech->field24c = block;
      block->init(mech, briefing, briefing->slots[slot].left, briefing->slots[slot].top);
    }
    part = mech;
  }
  FIDPPlayer* player = static_cast<SessionManager*>(mp->sessionManager)->GetPlayer(from);
  const int32_t commander = player != nullptr ? player->playerNumber : -1;  // FIX (A): docs/fixes.md (Logistics::HandleDeployForceMessage)
  if ((message[8] & 1) == 0) {
    auto* vehicle = static_cast<LogVehicle*>(part);
    vehicle->commanderId = commander;
    vehicle->dropRow = row, vehicle->dropColumn = column;
  } else {
    auto* mech = static_cast<LogMech*>(part);
    mech->commanderId = commander;
    mech->dropRow = row, mech->dropColumn = column;
  }
  Assert(commander != mp->localPlayer, 0, "Wrong commander!", nullptr);
  if (teammate == 0) {
    logFields.dropSlots[1][slot]->unit = part;
    return;
  }
  logFields.dropSlots[0][slot]->unit = part;
  briefing->mpCalcTonnages();
}

// MCX.EXE 2.99.7.2601 @ 0x006fde30 ?HandleRemoveForceMessage@Logistics@@QAEXKPBX@Z (Logistics::HandleRemoveForceMessage)
void Logistics::HandleRemoveForceMessage(uint32_t from, const void* body) {
  const auto* message = static_cast<const uint8_t*>(body);
  const int32_t teammate = mplayer()->isMyTeammate(from);
  RemoveForceAtDropSlot(int32_t(message[8]) + int32_t(message[9]) * 4, from, teammate);
}

// MCX.EXE 2.99.7.2601 @ 0x006fde70 ?RemoveForceAtDropSlot@Logistics@@IAEHJKH@Z (Logistics::RemoveForceAtDropSlot)
int32_t Logistics::RemoveForceAtDropSlot(int32_t slot, uint32_t id, int32_t teammate) {
  if (slot < 0 || slot >= 12) return 0;  // FIX (A): docs/fixes.md (Logistics::RemoveForceAtDropSlot)
  const int32_t row = slot / 4;
  const int32_t column = slot % 4;
  DropSlot* drop = logFields.dropSlots[teammate != 0 ? 0 : 1][slot];
  if (drop == nullptr) return 0;  // FIX (A): docs/fixes.md (Logistics::RemoveForceAtDropSlot)
  void* unit = drop->unit;
  if (unit == nullptr) return 0;
  LogMech* mech = nullptr;
  LogVehicle* vehicle = nullptr;
  if (unitType(unit) == 1) mech = static_cast<LogMech*>(unit);
  else vehicle = static_cast<LogVehicle*>(unit);
  drop->unit = nullptr;
  BriefingScreen* briefing = logFields.briefingScreen;
  if (teammate != 0) {
    briefing->mpCalcTonnages();
    if (briefing->shownBox != nullptr) {
      briefing->removeChild(reinterpret_cast<aObject*>(briefing->shownBox));  // vtable +0x2c
      briefing->shownBox = nullptr;
    }
  }
  if (mech == nullptr) {
    LogVehicleList* list = FindMPVehicleList(id, teammate);
    if (list != nullptr) list->removeVehicle(vehicle);  // FIX (A): docs/fixes.md (Logistics::RemoveForceAtDropSlot)
  } else {
    // FIX (A): docs/fixes.md (Logistics::RemoveForceAtDropSlot)
    if (mech->warrior != nullptr) logFields.mpWarriors->removeWarrior(uint8_t(mech->warrior->id));
    LogMechList* list = FindMPMechList(id, teammate, nullptr);
    if (list != nullptr) list->removeMech(mech);  // FIX (A): docs/fixes.md (Logistics::RemoveForceAtDropSlot)
  }
  if (teammate != 0) {
    auto* art = new lPort;
    char text[0x100];  // FIX (A): docs/fixes.md (Logistics::RemoveForceAtDropSlot)
    std::snprintf(text, sizeof text, "%slogart\\lsbdf06.tga", artPath);
    art->init(text);
    art->copyTo(briefing->lport()->frame(), briefing->slots[row * 4 + column].left + 1,
                briefing->slots[row * 4 + column].top + 1, 1);
    deleteLPort(art);
  }
  return mech != nullptr || vehicle != nullptr ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006fe070 ?HandleChatMessage@Logistics@@QAEXKPBX@Z (Logistics::HandleChatMessage)
void Logistics::HandleChatMessage(uint32_t from, const void* message) {
  aObject* current = logFields.currentScreen;
  BriefingScreen* briefing = logFields.briefingScreen;
  if (current != briefing || briefing->state != 1) {
    if (current == briefing && briefing->field4d4 == 0) {
      application->AddTimer(briefing, 5, 0xfa, 0, 0, 0);
      briefing->field4d4 = 1;
    } else {
      LogInvScreen* screen = logFields.purchaseScreen;
      int16_t timer = 7;
      if (current != screen || screen->timerOn != 0) {
        screen = static_cast<LogInvScreen*>(logFields.labScreen);
        timer = 8;
        if (current != screen || screen->timerOn != 0) screen = nullptr;
      }
      if (screen != nullptr) {
        application->AddTimer(screen, timer, 0xfa, 0, 0, 0);
        screen->timerOn = 1;
      }
    }
    briefing->chatTimer = 1;
    logGenHooks.playSample(0x14);
  }
  logFields.chatWindow->handleNetworkMessage(from, message);
}

// MCX.EXE 2.99.7.2601 @ 0x006fe160 ?SendRemoveForceMessage@Logistics@@QAEXHH@Z (Logistics::SendRemoveForceMessage)
void Logistics::SendRemoveForceMessage(int32_t row, int32_t column) {
  if (logFields.field18f8 == nullptr || events.MPlayer == nullptr) return;
  auto* message = static_cast<uint8_t*>(logFields.field18f8);
  std::memset(message, 0, 8);
  message[9] = uint8_t(row);
  message[8] = uint8_t(column);
  message[0] = 0x21, message[1] = 0x10;
  logMultiHooks.sendToGroup(mplayer()->sessionManager, 0, message, 10);
}

// MCX.EXE 2.99.7.2601 @ 0x006fe1c0 ?SendAddMechMessage@Logistics@@QAEXPAVLogMech@@HH@Z (Logistics::SendAddMechMessage)
void Logistics::SendAddMechMessage(LogMech* mech, int32_t row, int32_t column) {
  if (logFields.field18f8 == nullptr || events.MPlayer == nullptr) return;
  auto* message = static_cast<uint8_t*>(logFields.field18f8);
  std::memset(message, 0, 4);
  reinterpret_cast<MessageTagger*>(message + 2)->Clear();
  MultiPlayer* mp = mplayer();
  message[0] = 0x20, message[1] = 0x10;
  message[9] = 0, message[10] = 0xff, message[0xb] = 0xff, message[0xc] = 0, message[8] = 1;
  const uint32_t target = uint32_t(mp->teamTarget);
  Assert(target == mp->innerSphereGroup || target == mp->clanGroup, 0, "Local player is not on a team!", nullptr);
  message[8] = uint8_t((target != mp->innerSphereGroup ? 2 : 0) + 1);
  LogWarrior* warrior = nullptr;
  logFields.warriorsB->getWarriorInfo(mech->pilot, warrior);
  if (mech->nameVariant < 4) message[8] = uint8_t((message[8] & 0xf3) | (mech->nameVariant << 2));
  if (row < 4) message[8] = uint8_t((message[8] & 0xcf) | (row << 4));
  if (column < 4) message[8] = uint8_t((message[8] & 0x3f) | (column << 6));
  message[9] = uint8_t(mech->nameIndex);
  message[0xc] = mech->inventory->statCounter;
  // FIX (A): docs/fixes.md (Logistics::SendAddMechMessage)
  if (warrior != nullptr) message[10] = uint8_t(warrior->nameIndex);
  const uint32_t count = packInventory(mech->inventory, message);
  message[0xc] = uint8_t(count);
  logMultiHooks.sendToGroup(mp->sessionManager, 0, message, (count & 0xff) * 2 + 0xd);
}

// MCX.EXE 2.99.7.2601 @ 0x006fe330 ?SendAddVehicleMessage@Logistics@@QAEXPAVLogVehicle@@HH@Z (Logistics::SendAddVehicleMessage)
void Logistics::SendAddVehicleMessage(LogVehicle* vehicle, int32_t row, int32_t column) {
  if (logFields.field18f8 == nullptr || events.MPlayer == nullptr) return;
  auto* message = static_cast<uint8_t*>(logFields.field18f8);
  std::memset(message, 0, 8);
  MultiPlayer* mp = mplayer();
  message[9] = 0, message[0xc] = 0;
  message[0] = 0x20, message[1] = 0x10;
  message[10] = 0xff, message[0xb] = 0xff;
  message[8] = uint8_t(uint32_t(mp->teamTarget) != mp->innerSphereGroup ? 2 : 0);
  if (row < 4) message[8] = uint8_t(message[8] | (row << 4));
  if (column < 4) message[8] = uint8_t((message[8] & 0x3f) | (column << 6));
  message[9] = uint8_t(vehicle->nameIndex);
  message[0xc] = vehicle->inventory->statCounter;
  const uint32_t count = packInventory(vehicle->inventory, message);
  message[0xc] = uint8_t(count);
  logMultiHooks.sendToGroup(mp->sessionManager, 0, message, (count & 0xff) * 2 + 0xd);
}

// MCX.EXE 2.99.7.2601 @ 0x006fe470 ?LostPlayerHandler@@YAXJ@Z (LostPlayerHandler)
void LostPlayerHandler(int32_t result) {
  if (result == 1) {
    logMultiHooks.doExit();
    return;
  }
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->setText(holdString);
  dialog->setTwoButton(0);
  dialog->callbackRoutine = multiPlayerHooks.cancelBool;
  dialog->button1->callback()->setExec(nullptr);
  dialog->button1->setUpPicture("bh_okay.tga");
  dialog->button1->setDownPicture("bg_okay.tga");
  dialog->button1->disabled = 0;
  dialog->button1->draw();
  dialog->timeout = 5000;
  dialog->timeoutResult = 1;
  dialog->activate();
  dialog->keepCallback = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006fe570 ?handleLostPlayer@Logistics@@QAEXKH@Z (Logistics::handleLostPlayer)
void Logistics::handleLostPlayer(uint32_t id, int32_t) {
  char text[0x100];
  cLoadString(thisInstance, launchedFromLobby == 0 || events.MPlayer == nullptr ? 0x35f : 0x365, text, 0xfe);
  // FIX (A): docs/fixes.md (Logistics::handleLostPlayer)
  FIDPPlayer* player = events.MPlayer != nullptr ? static_cast<SessionManager*>(mplayer()->sessionManager)->GetPlayer(id) : nullptr;
  std::snprintf(holdString, sizeof holdString, "%s %s", player != nullptr ? player->shortName : "", text);
  ReusableDialog* dialog = logFields.reusableDialog;
  if (dialog->IsShowing() != 0 && dialog->button1->callback()->execRoutine == logMultiHooks.doExit) {  // vtable +0x104, +0x144
    dialog->callbackRoutine = LostPlayerHandler;
    return;
  }
  LostPlayerHandler(0);
}

// MCX.EXE 2.99.7.2601 @ 0x006fe650 ?LogisticsChatCallback@@YAXPAVFIDPMessage@@PAX@Z (LogisticsChatCallback)
void LogisticsChatCallback(FIDPMessage* message, void*) {
  if (globalLogPtr == nullptr) return;  // FIX (A): docs/fixes.md (LogisticsChatCallback)
  Logistics().HandleChatMessage(message->fromId, message->buffer);
}

// MCX.EXE 2.99.7.2601 @ 0x006fe670 ?handlePrepareScenarioMessage@Logistics@@QAEXXZ (Logistics::handlePrepareScenarioMessage)
void Logistics::handlePrepareScenarioMessage() {
  logGenHooks.playSample(0x3a);
  briefingScreenHooks.startScenario(logFields.networkMission);
}

// MCX.EXE 2.99.7.2601 @ 0x00700070 ?init@MPPlayerLights@@QAEXXZ (MPPlayerLights::init)
void MPPlayerLights::init() {
  lObject::init(0xd8, 0, 1, 0x10, nullptr, nullptr);
  numPlayers = 0;
  for (uint32_t& id : ids) id = 0;
  for (int32_t& s : status) s = 0;
  drawnOn = nullptr;
  timerOn = 0;
  blink = 0;
  char text[0x100];
  light = new lPort;
  std::snprintf(text, sizeof text, "%slogart\\lsc_p1.tga", artPath);
  light->init(text);
  lightWidth = light->width();
  light->destroy();  // vtable +0x04
  std::snprintf(text, sizeof text, "%slogart\\lsc_pn.tga", artPath);
  light->init(text);
  green = new lPort;
  std::snprintf(text, sizeof text, "%slogart\\lsc_pg.tga", artPath);
  green->init(text);
  greenDim = new lPort;
  std::snprintf(text, sizeof text, "%slogart\\lsc_pg1.tga", artPath);
  greenDim->init(text);
  draw();  // vtable +0x40
}

// MCX.EXE 2.99.7.2601 @ 0x00700220 ?destroy@MPPlayerLights@@UAEXXZ (MPPlayerLights::destroy)
void MPPlayerLights::destroy() {
  if (timerOn != 0) application->RemoveTimer(this, 3);
  for (lPort** port : {&light, &green, &greenDim}) {
    if (*port != nullptr) {
      deleteLPort(*port);
      *port = nullptr;
    }
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x007002e0 ?setNumPlayers@MPPlayerLights@@QAEXJ@Z (MPPlayerLights::setNumPlayers)
void MPPlayerLights::setNumPlayers(int32_t count) {
  numPlayers = count;
  resize(lightWidth * count, height());  // vtable +0x20, +0x10
}

// MCX.EXE 2.99.7.2601 @ 0x00700310 ?setPlayerID@MPPlayerLights@@QAEXJK@Z (MPPlayerLights::setPlayerID)
void MPPlayerLights::setPlayerID(int32_t index, uint32_t id) {
  if (index < 0 || index >= 6) return;  // FIX (A): docs/fixes.md (MPPlayerLights)
  if (index < numPlayers) ids[index] = id;
}

// MCX.EXE 2.99.7.2601 @ 0x00700330 ?setPlayerStatus@MPPlayerLights@@QAEXKJ@Z (MPPlayerLights::setPlayerStatus)
void MPPlayerLights::setPlayerStatus(uint32_t id, int32_t newStatus) {
  int32_t i = 0;
  for (; i < numPlayers && i < 6; ++i)  // FIX (A): docs/fixes.md (MPPlayerLights)
    if (ids[i] == id) break;
  if (newStatus >= 0 && newStatus < 3) {
    // 0x00700367: an id not among them lands at numPlayers; the seventh, +0x4f0, is lightWidth
    if (i < 6) status[i] = newStatus;
    else lightWidth = newStatus;
    draw();  // vtable +0x40
  }
  if (timerOn == 0 && newStatus == 2) {
    application->AddTimer(this, 3, 500, 0, 0, 0);
    timerOn = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007003b0 ?draw@MPPlayerLights@@UAEXXZ (MPPlayerLights::draw)
void MPPlayerLights::draw() {
  auto* art = new lPort;
  auto* overlay = new lPort;
  char text[0x100];
  if (drawnOn != parent) {
    std::snprintf(text, sizeof text, "%slogart\\lsc_p0.tga", artPath);
    art->init(text);
    art->copyTo(static_cast<lObject*>(parent)->lport()->frame(), 0xd3, 0, 0);
    art->destroy();  // vtable +0x04
  }
  for (int32_t i = 0; i < numPlayers && i < 6; ++i) {  // FIX (A): docs/fixes.md (MPPlayerLights)
    std::snprintf(text, sizeof text, "%slogart\\lsc_p%d.tga", artPath, i + 1);
    art->init(text);
    art->copyTo(lport()->frame(), art->width() * i, 0, 0);
    if (status[i] == 1) {
      std::snprintf(text, sizeof text, "%slogart\\lsc_ph.tga", artPath);
      overlay->init(text);
      overlay->copyTo(lport()->frame(), art->width() * i, 2, 1);
    } else if (status[i] == 2 && timerOn != 0) {
      (blink == 0 ? greenDim : green)->copyTo(lport()->frame(), lightWidth * i, 2, 1);
    }
  }
  deleteLPort(art);
  deleteLPort(overlay);
}

// MCX.EXE 2.99.7.2601 @ 0x00700620 ?handleEvent@MPPlayerLights@@UAEXPAVaEvent@@@Z (MPPlayerLights::handleEvent)
void MPPlayerLights::handleEvent(aEvent* event) {
  if (parent == nullptr) return;
  if (event->type == 0x13) {
    blink = blink == 0 ? 1 : 0;
    draw();  // vtable +0x40
  }
  if (lightWidth == 0) return;  // FIX (A): docs/fixes.md (MPPlayerLights)
  const int32_t i = (event->x - 0xd8) / lightWidth;
  if (i < 0 || i >= numPlayers || i >= 6 || logFields.ticker == nullptr || events.MPlayer == nullptr) return;
  auto* manager = static_cast<SessionManager*>(mplayer()->sessionManager);
  if (manager->GetPlayer(ids[i]) != nullptr) logFields.ticker->setString(manager->GetPlayer(ids[i])->shortName);
}

void logHandleDeployForceMessage(uint32_t from, const void* message) { Logistics().HandleDeployForceMessage(from, message); }
void logHandleRemoveForceMessage(uint32_t from, const void* message) { Logistics().HandleRemoveForceMessage(from, message); }
void logHandlePrepareScenarioMessage() { Logistics().handlePrepareScenarioMessage(); }
void logHandleLostPlayer(uint32_t id, int32_t teammate) { Logistics().handleLostPlayer(id, teammate); }
void logSetPlayerStatus(aObject* lights, uint32_t id, int32_t status) {
  static_cast<MPPlayerLights*>(lights)->setPlayerStatus(id, status);
}
void logSendAddMech(LogMech* mech, int32_t row, int32_t column) { Logistics().SendAddMechMessage(mech, row, column); }
void logSendAddVehicle(LogVehicle* vehicle, int32_t row, int32_t column) {
  Logistics().SendAddVehicleMessage(vehicle, row, column);
}
void logSendRemoveForce(int32_t row, int32_t column) { Logistics().SendRemoveForceMessage(row, column); }
void logDestroyMultiplayer() { Logistics().destroyMultiplayer(); }
void logInitializeMultiplayer() { Logistics().initializeMultiplayer(); }
void logSetUpMPPurchasing(const char* file) { Logistics().setUpMPPurchasing(file); }
int32_t logPrepareMultiplayerScenario(char* name, const char* bridge) {
  return Logistics().prepareMultiplayerScenario(name, bridge);
}

// MCX.EXE 2.99.7.2601 @ 0x006fe430 ?CancelBool@@YAXJ@Z (CancelBool)
void CancelBool(int32_t) {
  if (launchedFromLobby != 0 && events.MPlayer != nullptr) {
    logMainHooks.killTheGame();
    return;
  }
  Cancel();
}

// MCX.EXE 2.99.7.2601 @ 0x006fe450 ?BackToSession@@YAXXZ (BackToSession): never called; preserved.
void BackToSession() { static_cast<Logistics*>(globalLogPtr)->setUpSessionScreen(); }

// MCX.EXE 2.99.7.2601 @ 0x006fe460 ?BackToSessionBool@@YAXJ@Z (BackToSessionBool): never called; preserved.
void BackToSessionBool(int32_t) { static_cast<Logistics*>(globalLogPtr)->setUpSessionScreen(); }
