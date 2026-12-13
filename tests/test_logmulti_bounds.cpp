// MC1-284: Logistics' network set-up's guards (logistics/logmulti.cpp, docs/fixes.md): where the original reads or writes
// past Logistics' lists, its stack's tables or multiPlayerColors, or divides by an empty team. Under the address
// sanitizer, a read or write past our memory fails the run. The differential test
// (tests/differential/test_logistics_multi.py) has the same functions against the original.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "Lib/Heap.h"
#include "check.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "netplayer.h"
#include "netsession.h"
#include "network/multplyr.h"

namespace {
namespace fs = std::filesystem;
int32_t asserts = 0;
std::string assertsSeen;

struct World {
  fs::path before = fs::current_path();
  const AssertHooks assertsSaved = assertHooks;
  const LogMultiHooks hooks = logMultiHooks;
  void* player = events.MPlayer;
  UserHeap* heap = logisticsHeap;
  const LogisticsFields fields = logFields;
  const int32_t points = ResourcePoints, lan = NumLANPlayers;
  int32_t colors[6];
  char paths[3][80];
  explicit World(const char* name) {
    const fs::path root = fs::path(MCG_TEST_TMP) / name;
    fs::remove_all(root);
    for (const char* sub : {"prof", "mission", "temp"}) fs::create_directories(root / sub);
    fs::current_path(root);
    std::memcpy(paths[0], profilePath, 80), std::memcpy(paths[1], missionPath, 80), std::memcpy(paths[2], saveTempPath, 80);
    std::strcpy(profilePath, "prof/"), std::strcpy(missionPath, "mission/"), std::strcpy(saveTempPath, "temp/");
    for (const char* list : {"netmechs", "netwars", "netvhcls"}) {
      FILE* f = std::fopen((std::string("prof/") + list + ".rsp").c_str(), "wb");
      std::fputs("one\r\ntwo\r\n", f);
      std::fclose(f);
    }
    asserts = 0;
    assertsSeen.clear();
    assertHooks.showDialog = [](const char* text, uint32_t) {
      ++asserts;
      assertsSeen += text ? text : "";
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    logisticsHeap = new UserHeap;
    logisticsHeap->init(0x100000, "LogisticsHeap");
    logFields = LogisticsFields{};
    std::memcpy(colors, multiPlayerColors, sizeof colors);
  }
  ~World() {
    fs::current_path(before);
    std::memcpy(profilePath, paths[0], 80), std::memcpy(missionPath, paths[1], 80), std::memcpy(saveTempPath, paths[2], 80);
    assertHooks = assertsSaved, logMultiHooks = hooks, events.MPlayer = player;
    logFields = fields;
    logisticsHeap = heap;
    ResourcePoints = points, NumLANPlayers = lan;
    std::memcpy(multiPlayerColors, colors, sizeof colors);
    testSessionClear();
  }
};

// The session: players 1..n, the local one 1, those in `home` on group 10 (the Inner Sphere), the rest on group 20.
MultiPlayer& session(int32_t n, int32_t home) {
  SessionManager& m = testSessionClear();
  testSessionGroup(0, 0);
  auto* is = new FIDPGroup;
  is->id = 10;
  auto* clan = new FIDPGroup;
  clan->id = 20;
  for (int32_t i = 1; i <= n; ++i) {
    char name[8];
    std::snprintf(name, sizeof name, "P%d", i);
    FIDPPlayer* p = testSessionAdd(uint32_t(i), i % 6, name, i == 1);
    auto* group = static_cast<uint32_t*>(linkUpHeap->malloc(4));
    uint32_t id = uint32_t(i);
    *group = i <= home ? 10 : 20;
    p->groups.Add(group);
    (i <= home ? is : clan)->AddPlayer(id);
  }
  m.groups.Add(is);
  m.groups.Add(clan);
  m.localId = 1;
  MultiPlayer& mp = testMultiPlayer();
  mp.sessionManager = &m;
  mp.innerSphereGroup = 10, mp.clanGroup = 20, mp.teamTarget = 10, mp.enemyGroup = 20;
  NumLANPlayers = n;
  events.MPlayer = &mp;
  return mp;
}

uint32_t dpids[8] = {1, 2, 3, 4, 5, 6, 7, 8};
int32_t dpidCount = 0;

std::string slurp(const char* path) {
  std::string out;
  if (FILE* f = std::fopen(path, "rb")) {
    char buffer[4096];
    size_t n;
    while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) out.append(buffer, n);
    std::fclose(f);
  }
  return out;
}
}  // namespace

// 0x006f05a0: no MPlayer Asserts, then the original reads through it; past six teammates or enemies the ids' tables
// on the stack and the 12 lists run out, and a fourth enemy's vehicle list lands past them (+0x204 on).
TEST(logmulti_bounds_initialize_keeps_to_its_tables) {
  World world("logmulti_init");
  events.MPlayer = nullptr;
  Logistics().initializeMultiplayer();
  EXPECT(asserts == 1);
  EXPECT(logFields.requiredAssigned == 0);
  for (void* l : logFields.mpLists) EXPECT(l == nullptr);
  session(8, 8);
  dpidCount = 8;
  logMultiHooks.fillDPIDArray = [](aObject*, uint32_t* out, int32_t* count, int32_t) {
    for (int32_t i = 0; i < 6; ++i) out[i] = dpids[i];
    *count = dpidCount;
  };
  logMultiHooks.sessionTechbase = [](aObject*, int32_t) { return char(0); };
  asserts = 0;
  Logistics().initializeMultiplayer();
  EXPECT(asserts == 0);
  EXPECT(logFields.requiredAssigned == 1);
  for (void* l : logFields.mpLists) EXPECT(l != nullptr);
  EXPECT(static_cast<LogMechList*>(logFields.mpLists[5])->owner == 3);  // the enemies' third over the team's sixth
  EXPECT(logFields.mpWarriors != nullptr && logFields.networkMission != nullptr);
  EXPECT(logFields.netMechs.count == 1 && logFields.netVehicles.count == 1);  // the line read at the end is dropped
  EXPECT(std::strcmp(logFields.purchaseFile, "clanpur") == 0);
  for (int32_t i = 0; i < 12; ++i) EXPECT(logFields.deploySlot[i] == (i == 0 ? 1 : 0));
  Logistics().destroyMultiplayer();
  EXPECT(logFields.requiredAssigned == 0 && logFields.netMechs.count == 0 && logFields.netWarriors.count == 0);
  // The local player not among the teammates: the Assert, then SetupSlotsForMultiplayer(-1, n) writes below the flags
  // (+0x228..+0x23c, the logistics heap's pointer among them).
  dpids[0] = 9;
  dpidCount = 2;
  for (int32_t& s : logFields.deploySlot) s = 7;
  Logistics().initializeMultiplayer();
  EXPECT(asserts == 1 && assertsSeen.find("Local player not in teammate list.") != std::string::npos);
  for (int32_t i = 0; i < 16; ++i) EXPECT(logFields.deploySlot[i] == (i < 12 ? 0 : 7));
  Logistics().destroyMultiplayer();
  dpids[0] = 1;
}

// 0x006f0b10: no players divides by zero; a local index past them or below zero writes past the 16 flags.
TEST(logmulti_bounds_slots_stay_in_their_flags) {
  World world("logmulti_slots");
  for (int32_t& s : logFields.deploySlot) s = 7;
  Logistics log;
  log.SetupSlotsForMultiplayer(0, 0);
  for (int32_t s : logFields.deploySlot) EXPECT(s == 7);
  log.SetupSlotsForMultiplayer(3, 2);
  for (int32_t i = 0; i < 12; ++i) EXPECT(logFields.deploySlot[i] == 0);
  for (int32_t i = 12; i < 16; ++i) EXPECT(logFields.deploySlot[i] == 7);
  log.SetupSlotsForMultiplayer(-1, 1);
  for (int32_t i = 12; i < 16; ++i) EXPECT(logFields.deploySlot[i] == 7);
  log.SetupSlotsForMultiplayer(2, 2);
  for (int32_t i = 0; i < 16; ++i) EXPECT(logFields.deploySlot[i] == (i >= 12 ? 1 : 0));  // 0x240 + 4 * 12..15: the original's own
  log.SetupSlotsForMultiplayer(1, 3);
  for (int32_t i = 0; i < 12; ++i) EXPECT(logFields.deploySlot[i] == (i >= 4 && i < 8 ? 1 : 0));
}

// 0x006fe6a0: no home players divides the tonnage and the slots' colors by zero; six on the other team take the colors
// past multiPlayerColors' six (globalLogPtr's address at 7).
TEST(logmulti_bounds_scenario_without_a_home_team) {
  World world("logmulti_scenario");
  MultiPlayer& mp = session(6, 0);
  mp.localPlayer = 2;
  FILE* f = std::fopen("mission/mp.fit", "wb");
  std::fputs("FITini\r\n[Header]\r\nl Version = 1\r\n[Campaign]\r\nst MapFile = \"m\"\r\nl MaxTonnage = 300\r\n"
             "l NumDropZones = 3\r\nst ISBriefingFile = \"b\"\r\nst ClanBriefingFile = \"c\"\r\n[ISArtillery]\r\n"
             "l NumLargeStrikes = 4\r\n[ClanArtillery]\r\nl NumLargeStrikes = 12\r\nl NumSmallStrikes = 6\r\n"
             "l NumSensorStrikes = 3\r\nl NumCameraStrikes = 0\r\nFITend\r\n", f);
  std::fclose(f);
  auto* warriors = new LogWarriorList;
  logFields.warriorsB = warriors;
  logFields.mpWarriors = new LogWarriorList;
  for (auto& d : logFields.deployedMech) d[0] = d[1] = -1;
  static LogVehicle vehicles[13] = {};
  static char name[] = "V", icon[] = "i";
  for (int32_t team = 0; team < 2; ++team)
    for (int32_t i = 0; i < 12; ++i) {
      auto* slot = new DropSlot;
      slot->zone = i / 4, slot->slot = i % 4, slot->unit = nullptr;
      logFields.dropSlots[team][i] = slot;
    }
  for (int32_t k = 0; k < 13; ++k) {
    LogVehicle& v = vehicles[k];
    v.two = 2, v.name = name, v.icon = icon, v.chassis = uint32_t(100 + k), v.commanderId = k % 3;
    v.inventory = new InventoryList;
  }
  logFields.dropSlots[0][5]->unit = &vehicles[12];  // a home slot: its color divided by the empty team
  for (int32_t i = 0; i < 12; ++i) logFields.dropSlots[1][i]->unit = &vehicles[i];
  ResourcePoints = 4321;
  for (int32_t k = 0; k < 6; ++k) multiPlayerColors[k] = 40 + k;
  char scenario[] = "mp";
  EXPECT(Logistics().prepareMultiplayerScenario(scenario, "out") == 0);
  EXPECT(assertsSeen.find("No Home Team") != std::string::npos);
  const std::string out = slurp("temp/out.fit");
  EXPECT(out.find("l MaxTonnage = 0\r\n") != std::string::npos);
  EXPECT(out.find("ul NumParts = 13\r\n") != std::string::npos);
  // The other team's 12 by twos: colors 3..8; 6 and 7 read 0, 8 ResourcePoints.
  for (const char* line : {"l PaintScheme           = 40\r\n", "l PaintScheme           = 43\r\n", "l PaintScheme           = 45\r\n",
                           "l PaintScheme           = 4321\r\n"})
    EXPECT(out.find(line) != std::string::npos);
  size_t zeros = 0;
  for (size_t at = out.find("PaintScheme           = 0\r\n"); at != std::string::npos; at = out.find("PaintScheme           = 0\r\n", at + 1))
    ++zeros;
  EXPECT(zeros == 4);  // colors 6 and 7 twice each (the home slot's is color 0)
  EXPECT(out.find("FITend\r\n\r\n") != std::string::npos);
}

// MC1-285 (logistics/logmulti.cpp, docs/fixes.md). 0x006fd5e0: an id with no list Asserts and writes nomechlist.log, where
// the original reads the name of the player GetPlayer did not find (null + 4); the port writes no name.
TEST(logmulti_bounds_find_without_a_player) {
  World world("logmulti_find");
  session(2, 1);
  int32_t index = 7;
  EXPECT(Logistics().FindMPMechList(99, 1, &index) == nullptr);
  EXPECT(index == -1 && asserts == 1);
  EXPECT(assertsSeen.find(" Could not find a List to add mech to.  Save nomechlist.log file!!!!!!!!! ") != std::string::npos);
  const std::string log = slurp("nomechlist.log");
  EXPECT(log.find("Deploying mech - isTeammate = 1\n") != std::string::npos || log.find("Deploying mech - isTeammate = 1\r\n") != std::string::npos);
  EXPECT(log.find("Player is with id: 99") != std::string::npos);
  EXPECT(log.find("Friendly List DPID 2 = NULL List!") != std::string::npos && log.find("Enemy List DPID 0 = NULL List!") != std::string::npos);
  EXPECT(Logistics().FindMPVehicleList(99, 0) == nullptr && asserts == 2);
}

// 0x006fdbd0: row 3 (a slot past the 12) writes past both teams' drop slots; a sender with no list, or a mech, pilot or
// vehicle name past the network lists, adds through 0. The port leaves them.
TEST(logmulti_bounds_deploy_without_a_slot_or_list) {
  World world("logmulti_deploy");
  MultiPlayer& mp = session(3, 2);
  mp.localPlayer = 0;  // (the shared MultiPlayer keeps the last test's)
  uint8_t buffer[500] = {};
  logFields.field18f8 = buffer;
  for (auto& team : logFields.dropSlots)
    for (auto*& s : team) s = new DropSlot{};
  uint8_t message[0x20] = {0x20, 0x10};
  message[8] = 1 | 3 << 4;  // a mech of the Inner Sphere, row 3
  Logistics log;
  log.HandleDeployForceMessage(3, message);
  EXPECT(asserts == 0);
  for (auto& team : logFields.dropSlots)
    for (DropSlot* s : team) EXPECT(s->unit == nullptr);
  message[8] = 1 | 2 << 4;  // row 2: no list for player 3
  log.HandleDeployForceMessage(3, message);
  EXPECT(asserts == 1);
  message[8] = 0 | 2 << 4;  // a vehicle: no list either
  log.HandleDeployForceMessage(3, message);
  EXPECT(asserts == 2);
  // Lists, but names past the network lists (netMechs, netWarriors and netVehicles empty).
  auto* mechs = new LogMechList;
  mechs->owner = 3;
  auto* vehicles = new LogVehicleList;
  vehicles->owner = 3;
  logFields.mpLists[3] = mechs, logFields.mpLists[9] = vehicles;
  message[8] = 1 | 2 | 2 << 4;  // (Clan: the other team's lists)
  log.HandleDeployForceMessage(3, message);
  message[8] = 0 | 2 | 2 << 4;
  log.HandleDeployForceMessage(3, message);
  EXPECT(asserts == 2 && mechs->count == 0 && vehicles->count == 0);
  for (auto& team : logFields.dropSlots)
    for (DropSlot* s : team) EXPECT(s->unit == nullptr);
  EXPECT(mp.localPlayer == 0);
}

// 0x006fde70: a slot outside the 12, a drop slot not made, a unit whose sender has no list (removeMech and removeVehicle
// through 0) or a mech with no pilot (its id read through 0): the port takes the unit off its slot and leaves the rest.
TEST(logmulti_bounds_remove_without_a_list) {
  World world("logmulti_remove");
  session(3, 2);
  Logistics log;
  EXPECT(log.RemoveForceAtDropSlot(-1, 3, 0) == 0 && log.RemoveForceAtDropSlot(12, 3, 0) == 0);
  EXPECT(log.RemoveForceAtDropSlot(4, 3, 0) == 0);  // no drop slot
  for (auto& team : logFields.dropSlots)
    for (auto*& s : team) s = new DropSlot{};
  logFields.mpWarriors = new LogWarriorList;
  static LogMech mech;
  std::memset(static_cast<void*>(&mech), 0, sizeof mech);
  mech.one = 1;
  static LogVehicle vehicle;
  std::memset(static_cast<void*>(&vehicle), 0, sizeof vehicle);
  vehicle.two = 2;
  logFields.dropSlots[1][4]->unit = &mech;
  logFields.dropSlots[1][5]->unit = &vehicle;
  EXPECT(log.RemoveForceAtDropSlot(4, 3, 0) == 1 && asserts == 1);
  EXPECT(log.RemoveForceAtDropSlot(5, 3, 0) == 1 && asserts == 2);
  EXPECT(logFields.dropSlots[1][4]->unit == nullptr && logFields.dropSlots[1][5]->unit == nullptr);
  EXPECT(log.RemoveForceAtDropSlot(4, 3, 0) == 0 && asserts == 2);
}

// 0x006fe1c0: a mech whose pilot is not in warriorsB reads the pilot's name index through 0 (the port leaves 0xff); more
// copies than the 500-byte message holds ((500 - 0xd) / 2) write past Logistics +0x18f8's buffer.
TEST(logmulti_bounds_send_keeps_to_the_message) {
  World world("logmulti_send");
  session(2, 2);
  static uint8_t buffer[600];
  std::memset(buffer, 0xee, sizeof buffer);
  logFields.field18f8 = buffer;
  logFields.warriorsB = new LogWarriorList;
  static uint32_t sentSize = 0;
  static int32_t sends = 0;
  sentSize = 0, sends = 0;
  logMultiHooks.sendToGroup = [](void*, uint32_t, void*, uint32_t size) { sentSize = size, ++sends; };
  auto* inventory = new InventoryList;
  static LogInventoryItem item;
  std::memset(static_cast<void*>(&item), 0, sizeof item);
  item.masterId = 9;
  LogInventoryStat** tail = &item.stats;
  for (int32_t k = 0; k < 300; ++k) {
    *tail = inventory->createStat(uint8_t(k), 0, 0, 0, 0, 1, 0xff);
    tail = &(*tail)->next;
  }
  inventory->head = &item;
  static LogMech mech;
  std::memset(static_cast<void*>(&mech), 0, sizeof mech);
  mech.one = 1, mech.pilot = 4, mech.inventory = inventory;
  Logistics().SendAddMechMessage(&mech, 1, 2);
  const uint32_t most = (500 - 0xd) / 2;
  EXPECT(sends == 1 && sentSize == most * 2 + 0xd && buffer[0xc] == uint8_t(most));
  EXPECT(buffer[10] == 0xff && buffer[0xd] == 9 && buffer[0xd + 2 * (most - 1)] == 9);
  for (size_t i = 0xd + 2 * most; i < sizeof buffer; ++i) EXPECT(buffer[i] == 0xee);
  EXPECT(asserts == 0);
}

// 0x00700310 and 0x00700330: an index outside the six ids writes past them; more than six players walk past the ids
// (the port stops at six, where the original's seventh is lightWidth: an unknown id's status lands there, kept);
// 0x00700620 divides by lightWidth 0.
TEST(logmulti_bounds_lights_keep_to_their_six) {
  alignas(MPPlayerLights) static uint8_t room[sizeof(MPPlayerLights)];
  auto* lights = ::new (static_cast<void*>(room)) MPPlayerLights();
  lights->numPlayers = 9;
  lights->lightWidth = 7;
  lights->setPlayerID(-1, 5);
  lights->setPlayerID(6, 5);
  lights->setPlayerID(8, 5);
  for (uint32_t id : lights->ids) EXPECT(id == 0);
  for (int32_t s : lights->status) EXPECT(s == 0);  // (ids[6] and ids[8]: status[0] and status[2])
  EXPECT(lights->lightWidth == 7 && lights->numPlayers == 9);  // (ids[-1]: numPlayers)
  for (int32_t i = 0; i < 6; ++i) lights->setPlayerID(i, uint32_t(i + 1));
  lights->setPlayerStatus(42, 3);  // (a status past 2: no light, no draw)
  EXPECT(lights->lightWidth == 7);
  for (int32_t s : lights->status) EXPECT(s == 0);
  lights->parent = reinterpret_cast<aObject*>(room);  // (only tested for null)
  lights->lightWidth = 0;
  aEvent event;
  event.type = 1;
  event.x = 0x100;
  lights->handleEvent(&event);
  lights->parent = nullptr;
  EXPECT(lights->lightWidth == 0);
}

// 0x006fe670: the server's prepare-scenario message (kind 0x1006, and sendPrepareScenario on the server itself) plays
// sample 0x3a and starts the network mission (Logistics +0x1904), the briefing's start stood in for.
TEST(logmulti_prepare_scenario_starts_the_network_mission) {
  World world("logmulti_prepare");
  const BriefingScreenHooks savedBrief = briefingScreenHooks;
  const LogGenHooks savedLog = logGenHooks;
  static int32_t sample = 0;
  static char* started = nullptr;
  sample = 0, started = nullptr;
  logGenHooks.playSample = [](uint32_t bite) { return sample = int32_t(bite); };
  briefingScreenHooks.startScenario = [](char* name) { started = name; };
  static char name[] = "mpmission";
  logFields.networkMission = name;
  EXPECT(multiPlayerHooks.handlePrepareScenarioMessage == logHandlePrepareScenarioMessage);
  multiPlayerHooks.handlePrepareScenarioMessage();
  EXPECT(sample == 0x3a && started == name);
  briefingScreenHooks = savedBrief;
  logGenHooks = savedLog;
}
