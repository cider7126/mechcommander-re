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
#include "Lib/file.h"
#include "Lib/win32file.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/misslog.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "network/multplyr.h"

LogMultiHooks logMultiHooks;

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

// MCX.EXE 2.99.7.2601 @ 0x0070fac0 ?fillDPIDArray@SessionScreen@@QAEXPAKAAJH@Z (M3): the stand-in, none
void logFillDPIDArray(aObject*, uint32_t*, int32_t* count, int32_t) { *count = 0; }
// The session screen's +0x504 or +0x505 (M3): the stand-in, the Inner Sphere's
char logSessionTechbase(aObject*, int32_t) { return 1; }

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

void logDestroyMultiplayer() { Logistics().destroyMultiplayer(); }
void logInitializeMultiplayer() { Logistics().initializeMultiplayer(); }
void logSetUpMPPurchasing(const char* file) { Logistics().setUpMPPurchasing(file); }
int32_t logPrepareMultiplayerScenario(char* name, const char* bridge) {
  return Logistics().prepareMultiplayerScenario(name, bridge);
}
