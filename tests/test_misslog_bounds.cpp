// MC1-229: the mission's result writers (logistics/misslog.cpp, docs/logistics.md) on objects whose every block is exactly
// the size the original's loaders make (the critical spaces NumLocationCriticalSpaces of them, the inventory its three
// counts, eleven plates a mech, five a vehicle): under the address sanitizer, a read past one fails the run. The
// differential test (tests/differential/test_misslog.py) has the same writers' files against the original's.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>

#include "Lib/Cident.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "check.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/misslog.h"
#include "mission/mission.h"
#include "mission/scenario.h"

namespace {
namespace fs = std::filesystem;

struct Folders {
  std::string temp, save;
  fs::path before = fs::current_path();
  ~Folders() { fs::current_path(before); }
  Folders(const char* name) {
    const fs::path root = fs::path(MCG_TEST_TMP) / name;
    fs::create_directories(root / "temp");
    fs::create_directories(root / "save");
    temp = "temp/";
    save = "save/";
    fs::current_path(root);  // the path variables are short: the folders are reached from here
    std::strcpy(saveTempPath, "temp/");
    std::strcpy(savePath, "save/");
  }
};

char* text(const char* s) {
  char* c = new char[std::strlen(s) + 1];
  std::strcpy(c, s);
  return c;
}

void fillMover(Mover* m, int32_t numOther, int32_t numWeapons, int32_t numAmmos, int32_t salvage) {
  m->ifaceName = text("Atlas");
  std::strcpy(m->name, "ATLAS");
  m->numOther = uint8_t(numOther);
  m->numWeapons = uint8_t(numWeapons);
  m->numAmmos = uint8_t(numAmmos);
  const int32_t count = numOther + numWeapons + numAmmos;
  m->inventory = new MoverInventoryItem[size_t(count)];
  for (int32_t i = 0; i < count; ++i) m->inventory[i].masterId = uint8_t(i);
  m->objectType = ::new ObjectType;
  SalvageItem* head = nullptr;
  for (int32_t i = 0; i < salvage; ++i) {
    auto* item = new SalvageItem;
    item->field00 = uint8_t(i);
    item->field01 = 2;
    item->next = head;
    head = item;
  }
  m->salvage = head;
}

BattleMech* makeMech(int32_t numOther, int32_t numWeapons, int32_t numAmmos, float armor, int32_t salvage = 0) {
  auto* m = ::new BattleMech;
  fillMover(m, numOther, numWeapons, numAmmos, salvage);
  m->ifaceString = text("Atlas AS7-D");
  auto* plates = new MoverArmorLocation[11];
  for (int32_t k = 0; k < 11; ++k) plates[k].cur = armor;
  m->armor = plates;
  m->body = new MoverBodyLocation[8];
  for (int32_t k = 0; k < 8; ++k) {
    m->body[k].curStructure = armor;
    auto* spaces = new MechCriticalSpace[size_t(NumLocationCriticalSpaces[k])];
    for (int32_t j = 0; j < NumLocationCriticalSpaces[k]; ++j) spaces[j] = MechCriticalSpace{uint8_t(j), {}, j & 1};
    m->body[k].data = spaces;
  }
  return m;
}

GroundVehicle* makeVehicle(int32_t numOther, int32_t numWeapons, int32_t numAmmos, float armor) {
  auto* g = ::new GroundVehicle;
  fillMover(g, numOther, numWeapons, numAmmos, 0);
  g->crew = text("crew");
  auto* plates = new MoverArmorLocation[5];
  g->body = new MoverBodyLocation[5];
  for (int32_t k = 0; k < 5; ++k) {
    plates[k].cur = armor;
    g->body[k].curStructure = armor;
  }
  g->armor = plates;
  return g;
}

MechWarrior* makePilot(float level, float wounds) {
  auto* w = ::new MechWarrior;
  w->name = text("Pilot");
  w->callsign = text("Call");
  w->picture = text("pic");
  w->pilotVideo = text("vid");
  w->pilotAudio = text("aud");
  w->brainName = text("brain");
  for (float& l : w->skillLevel) l = level;
  w->wounds = wounds;
  w->alignment = 1;
  return w;
}

std::string slurp(const std::string& path) {
  std::string out;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    char buffer[4096];
    size_t n;
    while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) out.append(buffer, n);
    std::fclose(f);
  }
  return out;
}
}  // namespace

TEST(misslog_bounds_profile_writers_stay_inside_their_blocks) {
  Folders folders("misslog_profiles");
  MissionLogisticsBridge bridge;
  const float edges[] = {0.0f, 1.5f, 255.9f, 256.7f, -3.0f, 1e30f, -1e30f, std::numeric_limits<float>::infinity(),
                         std::nanf("")};
  const int32_t counts[][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {5, 9, 4}, {255, 255, 255}};
  for (float edge : edges)
    for (const auto& c : counts) {
      BattleMech* mech = makeMech(c[0], c[1], c[2], edge);
      EXPECT(bridge.missionResultsMechProfileWriter("m", mech, 0) == 0);
      EXPECT(bridge.missionResultsMechProfileWriter("m", mech, 1) == 0);
      GroundVehicle* vehicle = makeVehicle(c[0], c[1], c[2], edge);
      EXPECT(bridge.missionResultsVehicleProfileWriter("v", vehicle) == 0);
      MechWarrior* pilot = makePilot(edge, edge);
      EXPECT(bridge.missionResultsWarriorProfileWriter("w", pilot) == 0);
    }
  EXPECT(slurp(folders.temp + "m.fit").find("[Header]") != std::string::npos);
  EXPECT(slurp(folders.temp + "v.fit").find("GroundVehicleProfile") != std::string::npos);
  EXPECT(slurp(folders.temp + "w.fit").find("[Skills]") != std::string::npos);
  EXPECT(bridge.missionResultsMechProfileWriter("nowhere/m", makeMech(0, 0, 0, 1.0f), 0) != 0);
}

TEST(misslog_bounds_starting_fit_walks_its_lists_inside_them) {
  Folders folders("misslog_start");
  // The globals set below put back after (a later test reads events.CurPlanet, and the list is this test's own).
  struct Restore {
    Team* home = homeTeam;
    Scenario* scenario = events.scenario;
    Mission* mission = events.mission;
    int32_t planet = events.CurPlanet, result = events.scenarioResult;
    TacticalMap* map = Terrain::terrainTacticalMap;
    ObjectQueueNode* list = innerSphereMechList;
    ~Restore() {
      homeTeam = home, events.scenario = scenario, events.mission = mission;
      events.CurPlanet = planet, events.scenarioResult = result;
      Terrain::terrainTacticalMap = map, innerSphereMechList = list;
    }
  } restore;
  static Scenario scenario;
  static ScenarioObjective objectives[9];
  static MechWarrior* table[8];
  static Team team;
  static Mission mission;
  alignas(TacticalMap) static unsigned char mapStorage[sizeof(TacticalMap)];
  team.alignment = 1;
  homeTeam = &team;
  scenario.objectives = objectives;
  scenario.warriors = table;
  std::strcpy(scenario.scenarioScript, "bounds");
  events.scenario = &scenario;
  events.mission = &mission;
  events.CurPlanet = 1;
  events.scenarioResult = 5;
  auto* map = ::new (mapStorage) TacticalMap;
  Terrain::terrainTacticalMap = map;
  BattleMech* home = makeMech(2, 3, 1, 10.0f, 3);
  home->alignment = 1;
  home->localMoverId = 4;
  BattleMech* away = makeMech(1, 1, 1, 10.0f);
  away->alignment = -1;
  home->queueNext = away;
  ObjectQueueNode list("ISMECH");
  list.head = home;
  innerSphereMechList = &list;
  MechWarrior* pilot = makePilot(5.0f, 1.0f);
  pilot->vehicle = home;
  table[1] = pilot;
  scenario.numWarriors = 1;
  BattleMech* captured = makeMech(1, 2, 0, 10.0f, 6);
  captured->notMineYet = 1;
  GroundVehicle* wreck = makeVehicle(0, 1, 0, 5.0f);
  map->numSalvage = 2;
  map->salvage[0] = captured;
  map->salvage[1] = wreck;
  MissionLogisticsBridge bridge;
  EXPECT(bridge.missionResultsStartingFitWriter("start") == 0);
  EXPECT(captured->notMineYet == 0);
  EXPECT(!fs::exists(folders.temp + "tpak0.fit"));
  EXPECT(fs::exists(folders.save + "start.pkk"));
  // Nothing in any list.
  map->numSalvage = 0;
  list.head = nullptr;
  scenario.numWarriors = 0;
  EXPECT(bridge.missionResultsStartingFitWriter("empty") == 0);
  EXPECT(fs::exists(folders.save + "empty.pkk"));
}

TEST(misslog_bounds_destroy_all_fit_files_keeps_the_rest) {
  Folders folders("misslog_destroy");
  for (const char* name : {"a.fit", "B.FIT", "c.txt", "d.fit.bak"}) std::fclose(std::fopen((folders.temp + name).c_str(), "wb"));
  fs::create_directories(folders.temp + "dir.fit");
  destroyAllFITFiles("temp/");
  EXPECT(!fs::exists(folders.temp + "a.fit"));
  EXPECT(!fs::exists(folders.temp + "B.FIT"));
  EXPECT(fs::exists(folders.temp + "c.txt"));
  EXPECT(fs::exists(folders.temp + "d.fit.bak"));
  EXPECT(fs::exists(folders.temp + "dir.fit"));
  destroyAllFITFiles("temp/nowhere/");
}
