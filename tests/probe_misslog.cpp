// The mission's result writers' probe (tests/differential/test_misslog.py, MC1-229): mechs, a ground vehicle, pilots and
// the world the starting FIT reads (the scenario, the home team, the Inner Sphere's mech list, the tactical map's
// salvage) made from the test's numbers, and the four writers run on them in a folder of the port's own.
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

#include "Lib/Heap.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/misslog.h"
#include "mission/mission.h"
#include "mission/scenario.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<void*> mlKeep;
Scenario* mlScenario = nullptr;
MechWarrior* mlWarriorTable[0x40];
Team* mlTeam = nullptr;
ObjectQueueNode* mlList = nullptr;
alignas(TacticalMap) uint8_t mlMapStorage[sizeof(TacticalMap)];
TacticalMap* mlMap = nullptr;
Mission mlMission;
ScenarioObjective mlObjectives[9];

char* copyText(const char* s) {
  char* c = new char[std::strlen(s) + 1];
  std::strcpy(c, s);
  mlKeep.push_back(c);
  return c;
}

void setMoverCommon(Mover* m, const double* v, const char* const* s) {
  // v: 0 objectClass, 1 status, 2 objTypeNum, 3 alignment, 4 localMoverId, 5 notMineYet, 6 tonnage, 7 engine tonnage,
  // 8 rating, 9 maxMoveSpeed, 10 armor type, 11 armor tonnage, 12 numOther, 13 numWeapons, 14 numAmmos
  m->objectClass = int32_t(v[0]);
  m->status = int32_t(v[1]);
  auto* type = ::new ObjectType;
  type->objTypeNum = int32_t(v[2]);
  m->objectType = type;
  m->alignment = int32_t(v[3]);
  m->localMoverId = int32_t(v[4]);
  m->tonnage = float(v[6]);
  const float engine = float(v[7]);
  const uint32_t rating = uint32_t(v[8]);
  std::memcpy(m->field150 + 0x18, &engine, 4);
  std::memcpy(m->field150 + 0x1c, &rating, 4);
  m->maxMoveSpeed = float(v[9]);
  m->field104[0] = uint8_t(v[10]);
  const float armor = float(v[11]);
  std::memcpy(m->field104 + 4, &armor, 4);
  m->numOther = uint8_t(v[12]);
  m->numWeapons = uint8_t(v[13]);
  m->numAmmos = uint8_t(v[14]);
  m->ifaceName = copyText(s[0]);
  std::strncpy(m->name, s[2], sizeof m->name - 1);
}

void setItems(Mover* m, const double* items) {
  const int32_t count = m->numOther + m->numWeapons + m->numAmmos;
  m->inventory = new MoverInventoryItem[size_t(count)];
  for (int32_t i = 0; i < count; ++i) {
    m->inventory[i].masterId = uint8_t(items[3 * i]);
    m->inventory[i].facesForward = uint8_t(items[3 * i + 1]);
    m->inventory[i].amount = int16_t(items[3 * i + 2]);
  }
}

void setSalvage(BigGameObject* o, const double* v) {
  SalvageItem* head = nullptr;
  for (int32_t i = int32_t(v[0]) - 1; i >= 0; --i) {
    auto* item = new SalvageItem;
    item->field00 = uint8_t(v[1 + 2 * i]);
    item->field01 = uint8_t(v[2 + 2 * i]);
    item->next = head;
    head = item;
  }
  o->salvage = head;
}
}  // namespace

// A mech: v 0-14 the movers' (above), 15 pilotId, 16 descIndex, 17 nameIndex, 18 nameVariant, 19-40 the plates
// (cur, max) x 11, 41-64 the body (CASE, structure, hot spot) x 8, 65-244 the items (id, faces, amount) x 60, 245-436 the
// critical spaces (item, second number) x 12 x 8, 437 the salvage count then its (id, count) pairs. s: the interface
// name, the interface string, the icon.
PROBE BattleMech* probe_ml_mech(const double* v, const char* const* s) {
  auto* m = ::new BattleMech;
  setMoverCommon(m, v, s);
  m->notMineYet = int32_t(v[5]);
  m->ifaceString = copyText(s[1]);
  m->pilotId = int32_t(v[15]);
  m->descIndex = int32_t(v[16]);
  m->nameIndex = int32_t(v[17]);
  m->nameVariant = int32_t(v[18]);
  auto* plates = new MoverArmorLocation[11];
  for (int32_t k = 0; k < 11; ++k) {
    plates[k].cur = float(v[19 + 2 * k]);
    plates[k].max = uint8_t(v[20 + 2 * k]);
  }
  m->armor = plates;
  m->body = new MoverBodyLocation[8];
  for (int32_t k = 0; k < 8; ++k) {
    m->body[k].field00[0] = uint8_t(v[41 + 3 * k]);
    m->body[k].curStructure = float(v[42 + 3 * k]);
    m->body[k].field10 = uint8_t(v[43 + 3 * k]);
    auto* spaces = new MechCriticalSpace[size_t(NumLocationCriticalSpaces[k])];
    for (int32_t j = 0; j < NumLocationCriticalSpaces[k]; ++j) {
      spaces[j].item = uint8_t(v[245 + 24 * k + 2 * j]);
      spaces[j].field04 = int32_t(v[246 + 24 * k + 2 * j]);
    }
    m->body[k].data = spaces;
  }
  setItems(m, v + 65);
  setSalvage(m, v + 437);
  return m;
}

// A ground vehicle: v 0-14 the movers', 15 descIndex, 16 nameIndex, 17-21 the structure x 5, 22-31 the armor (cur, max) x 5,
// 32-111 the items x 26, 112 the salvage count then its pairs. s: the interface name, the crew, the icon.
PROBE GroundVehicle* probe_ml_vehicle(const double* v, const char* const* s) {
  auto* g = ::new GroundVehicle;
  setMoverCommon(g, v, s);
  g->notMineYet = int32_t(v[5]);
  g->crew = copyText(s[1]);
  g->descIndex = int32_t(v[15]);
  g->nameIndex = int32_t(v[16]);
  auto* plates = new MoverArmorLocation[5];
  g->body = new MoverBodyLocation[5];
  for (int32_t k = 0; k < 5; ++k) {
    g->body[k].curStructure = float(v[17 + k]);
    plates[k].cur = float(v[22 + 2 * k]);
    plates[k].max = uint8_t(v[23 + 2 * k]);
  }
  g->armor = plates;
  setItems(g, v + 32);
  setSalvage(g, v + 112);
  return g;
}

// A pilot: v 0 paintScheme, 1 field34, 2 notMineYet, 3 descIndex, 4 nameIndex, 5 professionalism, 6 decorum, 7 courage,
// 8 aggressiveness, 9-12 the skills' levels, 13-16 original, 17-20 latest, 21-24 the points, 25 wounds, 26 alignment,
// 27 the current order's code. s: name, callsign, picture, video, audio, brain.
PROBE MechWarrior* probe_ml_warrior(const double* v, const char* const* s, Mover* vehicle) {
  auto* w = ::new MechWarrior;
  w->name = copyText(s[0]);
  w->callsign = copyText(s[1]);
  w->picture = copyText(s[2]);
  w->pilotVideo = copyText(s[3]);
  w->pilotAudio = copyText(s[4]);
  w->brainName = copyText(s[5]);
  w->paintScheme = int32_t(v[0]);
  w->field34 = int32_t(v[1]);
  w->notMineYet = int32_t(v[2]);
  w->descIndex = int32_t(v[3]);
  w->nameIndex = int32_t(v[4]);
  w->professionalism = int8_t(v[5]);
  w->decorum = int8_t(v[6]);
  w->courage = int8_t(v[7]);
  w->aggressiveness = int8_t(v[8]);
  for (int32_t i = 0; i < 4; ++i) {
    w->skillLevel[i] = float(v[9 + i]);
    w->originalSkills[i] = int8_t(v[13 + i]);
    w->latestSkills[i] = int8_t(v[17 + i]);
    w->skillPoints[i] = float(v[21 + i]);
  }
  w->wounds = float(v[25]);
  w->alignment = int8_t(v[26]);
  w->curTacOrder.code = int32_t(v[27]);
  w->vehicle = vehicle;
  return w;
}

PROBE void probe_ml_paths(const char* temp, const char* save) {
  std::strncpy(saveTempPath, temp, sizeof saveTempPath - 1);
  std::strncpy(savePath, save, sizeof savePath - 1);
}

// The world: the scenario (the warriors 1 to n, 9 objectives (status, resource), the mission's over), the home team's
// alignment, the Inner Sphere's mech list (in order), the tactical map's salvage objects, CurPlanet, scenarioResult.
PROBE void probe_ml_world(int32_t n, MechWarrior* const* warriors, const int32_t* objectives, int32_t over,
                          int32_t alignment, int32_t numMechs, BattleMech* const* mechs, int32_t numSalvage,
                          GameObject* const* salvage, int32_t planet, int32_t result) {
  if (mlScenario == nullptr) mlScenario = static_cast<Scenario*>(::operator new(sizeof(Scenario)));
  std::memset(static_cast<void*>(mlScenario), 0, sizeof(Scenario));
  for (int32_t i = 0; i < n; ++i) mlWarriorTable[i + 1] = warriors[i];
  mlScenario->numWarriors = n;
  mlScenario->warriors = mlWarriorTable;
  std::memset(static_cast<void*>(mlObjectives), 0, sizeof mlObjectives);
  for (int32_t i = 0; i < 9; ++i) {
    mlObjectives[i].status = uint32_t(objectives[2 * i]);
    mlObjectives[i].resource = objectives[2 * i + 1];
  }
  mlScenario->objectives = mlObjectives;
  std::strcpy(mlScenario->scenarioScript, "mlscript");
  events.scenario = mlScenario;
  mlMission.over = over;
  events.mission = &mlMission;
  if (mlTeam == nullptr) mlTeam = new Team;
  mlTeam->alignment = alignment;
  homeTeam = mlTeam;
  if (mlList == nullptr) mlList = new ObjectQueueNode("ISMECH");
  mlList->head = nullptr;
  for (int32_t i = 0; i < numMechs; ++i) {
    mechs[i]->queueNext = i + 1 < numMechs ? mechs[i + 1] : nullptr;
    if (i == 0) mlList->head = mechs[0];
  }
  innerSphereMechList = mlList;
  if (mlMap == nullptr) mlMap = ::new (mlMapStorage) TacticalMap;
  mlMap->numSalvage = numSalvage;
  for (int32_t i = 0; i < numSalvage; ++i) mlMap->salvage[i] = salvage[i];
  Terrain::terrainTacticalMap = mlMap;
  events.CurPlanet = planet;
  events.scenarioResult = uint32_t(result);
}

PROBE int32_t probe_ml_write(int32_t kind, const char* name, void* object, int32_t salvaged) {
  MissionLogisticsBridge bridge;
  switch (kind) {
    case 0: return bridge.missionResultsStartingFitWriter(name);
    case 1: return bridge.missionResultsMechProfileWriter(name, static_cast<BattleMech*>(object), salvaged);
    case 2: return bridge.missionResultsVehicleProfileWriter(name, static_cast<GroundVehicle*>(object));
    case 3: return bridge.missionResultsWarriorProfileWriter(name, static_cast<MechWarrior*>(object));
    default: return -1;
  }
}

PROBE void probe_ml_destroy_all(const char* path) { destroyAllFITFiles(path); }

PROBE int32_t probe_ml_notmine(BattleMech* m) { return m->notMineYet; }
