// Mover's core (docs/movers.md): where the original reads or writes through address 0 or past its memory, the port's
// guards (FIX (A), docs/fixes.md), which the differential test keeps clear of. Each runs a case the original would
// take out of bounds; under the address sanitizer, a read or write past our memory fails the run.
#include <cstdint>
#include <cstring>
#include <limits>
#include <filesystem>
#include <string>
#include <new>
#include <utility>
#include <vector>

#include "Lib/Heap.h"
#include "Object/cmponent.h"
#include "Object/group.h"
#include "Object/contact.h"
#include "Object/mover.h"
#include "Object/objevnt.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "Object/gameobj.h"
#include "Object/Sortlist.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "celltables.h"
#include "check.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"

namespace {

// The heaps, and none of the teams, managers or component table until a test sets them.
struct World {
  UserHeap cache, sys;
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;
  SensorSystemManager* savedSensors = sensorSystemManager;
  PotentialContactManager* savedContacts = potentialContactManager;
  Team* savedTable[3] = {TeamTable[0], TeamTable[1], TeamTable[2]};
  Team* savedHome = homeTeam;
  MasterComponent* savedComponents = MasterComponentList;
  int32_t savedNumComponents = NumMasterComponents;
  int32_t savedNumMovers = Mover::numMovers;
  SortList* savedSortList = Mover::sortList;

  World() {
    EXPECT(cache.init(0x40000, "mover objects") == 0);
    EXPECT(sys.init(0x40000, "mover system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    sensorSystemManager = nullptr, potentialContactManager = nullptr;
    TeamTable[0] = TeamTable[1] = TeamTable[2] = nullptr;
    homeTeam = nullptr;
    MasterComponentList = nullptr, NumMasterComponents = 0;
    Mover::numMovers = 1, Mover::sortList = nullptr;  // (destroy lets the last mover's sort list go: none here)
  }
  ~World() {
    objectCache = savedCache, systemHeap = savedSystem;
    sensorSystemManager = savedSensors, potentialContactManager = savedContacts;
    for (int32_t i = 0; i < 3; i++) TeamTable[i] = savedTable[i];
    homeTeam = savedHome;
    MasterComponentList = savedComponents, NumMasterComponents = savedNumComponents;
    Mover::numMovers = savedNumMovers, Mover::sortList = savedSortList;
    cache.destroy();
    sys.destroy();
  }
};

// A mover in our own memory (the sanitizer sees past it and after it), constructed, no init.
Mover* newMover() { return ::new Mover; }
// Let go: its destructor runs destroy.
void deleteMover(Mover* m) {
  Mover::numMovers = 1;
  m->~Mover();
  ::operator delete(static_cast<void*>(m));
}

// A mover whose weapon questions say yes and whose shots are kept (target, point).
class FireMover : public Mover {
 public:
  std::vector<std::pair<GameObject*, bool>> shots;
  std::vector<int32_t> weapons;
  int32_t isWeaponIndex(int32_t) override { return 1; }
  int32_t handleWeaponFire(int32_t weapon, GameObject* target, vector_3d* where, int, float, int32_t, int32_t, int32_t,
                           int32_t) override {
    weapons.push_back(weapon);
    shots.push_back({target, where != nullptr});
    return 0;
  }
};

// The asserts the test lets through, so they continue as "ignore" (assertState.errorReturn).
struct QuietAsserts {
  AssertHooks saved = assertHooks;
  QuietAsserts() {
    const std::string dir = std::string(MCG_TEST_TMP) + "/mover_bounds";
    std::filesystem::create_directories(dir);
    setWriteFolder(dir);
    assertHooks.stopMovies = [] {};
    assertHooks.symbolFromAddress = [](uint32_t) { return ""; };
    assertHooks.locationFromAddress = [](uint32_t) { return ""; };
    assertHooks.captureAddress = []() -> uint32_t { return 0; };
    assertHooks.initStackWalk = [] {};
    assertHooks.walkStack = []() -> uint32_t { return 0; };
    assertHooks.processorDetails = [](FixedLengthString&) {};
    assertHooks.machineDetails = [](FixedLengthString&) {};
    assertHooks.gameDetails = [](FixedLengthString&) {};
    assertHooks.hideCursor = [] {};
    assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
  }
  ~QuietAsserts() { assertHooks = saved; }
};

}  // namespace

// A mover that changed sides leaves its ECM and jammer on its old team's lists (setTeam adds new ones and never takes
// the old ones off); destroyed, the original's lists go on naming its freed block, and the team's ECM check reads it.
// The port's destroy takes every tracker naming it off all three teams' lists.
TEST(mover_destroy_takes_its_old_sides_trackers) {
  World world;
  MasterComponentList = new MasterComponent[0x30]();
  NumMasterComponents = 0x30;
  MasterComponentList[0x26].sensor.range = 1000.0f;
  MasterComponentList[0x26].sensor.effect = 0.5f;
  Team* teams[2];
  for (int32_t i = 0; i < 2; i++) {
    teams[i] = new Team;
    teams[i]->init(i, 4);
    TeamTable[i] = teams[i];
  }
  Mover* m = newMover();
  auto* items = new MoverInventoryItem[2];
  items[0].masterId = items[1].masterId = 0x26;
  m->inventory = items;
  m->ecmItem = 0, m->jammerItem = 1;
  m->flags = 7;
  m->setTeam(teams[0]);
  m->setTeam(teams[1]);
  EXPECT(teams[0]->ecmList != nullptr && teams[0]->ecmList->object == m);
  EXPECT(teams[0]->jammerList != nullptr && teams[0]->jammerList->object == m);
  EXPECT(teams[0]->getECMEffect(m->position) == 0.5f);  // (it still jams for its old side while it lives)
  EXPECT(m->ecm == teams[1]->ecmList && m->jammer == teams[1]->jammerList);
  m->inventory = nullptr;  // (destroy frees it to objectCache: ours is ordinary memory)
  delete[] items;
  deleteMover(m);
  for (Team* t : teams) EXPECT(t->ecmList == nullptr && t->jammerList == nullptr);
  EXPECT(teams[0]->getECMEffect({0.0f, 0.0f, 0.0f}) == 1.0f);
  for (Team* t : teams) {
    t->destroy();
    delete t;
  }
  delete[] MasterComponentList;
  MasterComponentList = nullptr;
}

// setPartId outside the roster (ids 0x200 to 0xfff): the original writes 0x007df6c0 + 4 * id, another table's
// memory; getMoverFromPartId of ids 1 to 0x1ff reads the bytes before the roster. The port leaves both alone.
TEST(mover_part_ids_outside_the_roster) {
  World world;
  Mover* m = newMover();
  BaseObject* first = MoverRoster[0];
  BaseObject* last = MoverRoster[0xdff];
  for (int32_t id : {-1, 0, 5, 0x1ff, 0x1000, 0x7fffffff}) {
    m->setPartId(id);
    EXPECT(m->partId == id && MoverRoster[0] == first && MoverRoster[0xdff] == last);
    EXPECT(getMoverFromPartId(id) == nullptr);
  }
  m->setPartId(0xfff);
  EXPECT(MoverRoster[0xdff] == m && getMoverFromPartId(0xfff) == m);
  MoverRoster[0xdff] = last;
  deleteMover(m);
}

// The ammo table's getters with an index outside it: they read on through objectCache's memory, as the original
// (-1's last word is the block's header's second); only past the heap's memory, or with no table, they give 0.
TEST(mover_ammo_type_past_its_table) {
  World world;
  Mover* m = newMover();
  auto* totals = static_cast<int32_t*>(world.cache.malloc(0x18));
  const int32_t words[6] = {1, 2, 3, 4, 5, 6};
  std::memcpy(totals, words, sizeof words);
  m->ammoTypeTotals = totals;
  m->numAmmoTypes = 2;
  EXPECT(m->getAmmoType(1) == 4 && m->getAmmoTypeTotal(1) == 5 && m->getAmmoTypeStart(1) == 6);
  const auto* header = reinterpret_cast<const HeapBlock*>(reinterpret_cast<uint8_t*>(totals) - 8);
  EXPECT(m->getAmmoTypeStart(-1) == int32_t(header->upperBlock));
  int32_t past[3];
  std::memcpy(past, totals + 6, sizeof past);
  EXPECT(m->getAmmoType(2) == past[0] && m->getAmmoTypeTotal(2) == past[1] && m->getAmmoTypeStart(2) == past[2]);
  EXPECT(m->getAmmoType(0x10000) == 0 && m->getAmmoType(-0x10000) == 0);  // (0xc0000 bytes away: off the heap)
  m->ammoTypeTotals = nullptr;
  EXPECT(m->getAmmoType(0) == 0);
  world.cache.free(totals);
  deleteMover(m);
}

// A fire chunk's item past the inventory (WeaponFireChunk::unpack asks for numOther + a 5-bit index): the original reads
// past the inventory's block. The port's answers not a missile.
TEST(mover_missile_item_past_the_inventory) {
  World world;
  Mover* m = newMover();
  MasterComponent masters[2] = {};
  masters[1].form = 9;
  MasterComponentList = masters, NumMasterComponents = 2;
  void* block = heapObjectNew(objectCache, 3 * sizeof(MoverInventoryItem), 3 * 0x1c);
  EXPECT(block != nullptr);
  m->inventory = new (block) MoverInventoryItem[3];
  m->inventory[1].masterId = 1;
  m->numOther = 1, m->numWeapons = 1, m->numAmmos = 1;
  EXPECT(m->isWeaponMissile(1) == 1 && m->isWeaponMissile(0) == 0);
  EXPECT(m->isWeaponMissile(3) == 0 && m->isWeaponMissile(33) == 0 && m->isWeaponMissile(-1) == 0);
  heapObjectDelete(objectCache, block);
  m->inventory = nullptr, m->numOther = m->numWeapons = m->numAmmos = 0;
  deleteMover(m);
}

// What the original reaches through address 0: no team (setTeam, lineOfSight, destroy with an ECM or jammer), no
// pilot (setPilot, isWithdrawing), no home team (disable), no interface name (getVitalInfo), no type (setPosition
// off the map), no sensor manager (destroy with a sensor). The port's skip it.
TEST(mover_with_none_of_its_parts) {
  World world;
  Mover* m = newMover();
  EXPECT(m->setTeam(nullptr) == 0 && m->team == nullptr);
  EXPECT(m->lineOfSight(vector_3d{1.0f, 2.0f, 0.0f}) == 0 && m->lineOfSight(m) == 0);
  m->setPilot(nullptr);
  EXPECT(m->pilot == nullptr && m->isWithdrawing() == 0);
  m->disable(1);
  EXPECT(m->status == 1 && m->disableThisFrame == 1);
  EXPECT(m->getVitalInfo(nullptr) > 0);
  m->checkMapEdge = 1;
  m->objectType = nullptr;
  vector_3d far{1.0e6f, 0.0f, 0.0f};
  m->setPosition(far);
  SensorSystem sensor;
  sensor.init();
  _SystemTracker ecm, jammer;
  m->sensor = &sensor, m->ecm = &ecm, m->jammer = &jammer;
  deleteMover(m);
  sensor.destroy();
}

namespace {
struct DestructionCount : ObjectType {
  int32_t told = 0;
  int32_t handleDestruction(GameObject*, GameObject*) override { return ++told, 0; }
};
}  // namespace

// The original's edge compares take a NaN as off the map: a NaN y is put on the far edge, a NaN x fails the diamond.
TEST(mover_nan_position_is_off_the_map) {
  World world;
  Mover* m = newMover();
  DestructionCount type;
  m->objectType = &type;
  m->checkMapEdge = 1;
  const float nan = std::numeric_limits<float>::quiet_NaN();
  vector_3d p{nan, 0.0f, 0.0f};
  m->setPosition(p);
  EXPECT(type.told == 1);
  vector_3d q{0.0f, nan, 0.0f};
  m->setPosition(q);
  EXPECT(type.told == 2 && q.y == float(double(Terrain::metersMapSide) * 0.5) && m->position.y == q.y);
  m->objectType = nullptr;
  deleteMover(m);
}

namespace {

// A 20 by 20 map in the world's systemHeap, every cell free; the move hooks cleared.
struct MapWorld : World {
  ScenarioMap* savedMap = GameMap;
  MoveHooks savedMoveHooks = moveHooks;
  ScenarioMap* map = nullptr;
  static constexpr int32_t N = 20;

  MapWorld() {
    moveHooks = MoveHooks{};
    map = new ScenarioMap;
    map->init(N, N);
    for (int32_t i = 0; i < N * N; i++) map->map[i] = MapTile{0xffffc000u, 0};
    GameMap = map;
  }
  ~MapWorld() {
    map->destroy();
    delete map;
    GameMap = savedMap;
    moveHooks = savedMoveHooks;
  }
  int32_t lockedCells() const {
    int32_t n = 0;
    for (int32_t i = 0; i < N * N; i++)
      for (int32_t k = 0; k < 9; k++) n += (map->map[i].word1 >> (15 + k)) & 1;
    return n;
  }
};

}  // namespace

// A neighbor asked of a movement cell or direction outside adjCellTable's 9 by 8: the original reads past the
// table. The port's answers not locked.
TEST(mover_adjacent_cell_outside_the_table) {
  MapWorld world;
  Mover* m = newMover();
  world.map->setCellPathLocked(5, 6, 0, 0, 1);
  EXPECT(m->getAdjacentCellPathLocked(5, 5, 0, 2, 2) == 1);  // (east of the tile's top right cell)
  for (int32_t bad : {9, 12, -1, 100}) {
    EXPECT(m->getAdjacentCellPathLocked(5, 5, bad / 3, bad % 3, 0) == 0);
  }
  for (int32_t dir : {8, -1, 1000}) EXPECT(m->getAdjacentCellPathLocked(5, 5, 1, 1, dir) == 0);
  deleteMover(m);
}

namespace {
// A 20 by 20 tile map at 128 meters a vertex (the map's middle at 0, 0; a tile's 3 cells 42.67 apart).
struct TerrainWorld {
  float savedMeters = Terrain::metersPerVertex, savedOver = Terrain::OneOvermetersPerVertex,
        savedCell = Terrain::metersPerVertexDivMAPCELL_DIM, savedSide = Terrain::metersMapSide;
  int32_t savedBlockSide = Terrain::verticesBlockSide, savedBlocks = Terrain::blocksMapSide;
  TerrainWorld() {
    Terrain::metersPerVertex = 128.0f, Terrain::OneOvermetersPerVertex = 1.0f / 128.0f;
    Terrain::metersPerVertexDivMAPCELL_DIM = 128.0f / 3.0f, Terrain::metersMapSide = 2560.0f;
    Terrain::verticesBlockSide = 20, Terrain::blocksMapSide = 1;
  }
  ~TerrainWorld() {
    Terrain::metersPerVertex = savedMeters, Terrain::OneOvermetersPerVertex = savedOver;
    Terrain::metersPerVertexDivMAPCELL_DIM = savedCell, Terrain::metersMapSide = savedSide;
    Terrain::verticesBlockSide = savedBlockSide, Terrain::blocksMapSide = savedBlocks;
  }
};
}  // namespace

// The original's zero tests (C3) take a NaN as zero: a NaN start gives start back. Its walk goes on while the
// distance compare is below or unordered (C0): with a NaN height it walks from an impassable goal to a crossable cell.
TEST(mover_offset_goal_nan_senses) {
  TerrainWorld terrain;
  MapWorld world;
  QuietAsserts quiet;
  Mover* m = newMover();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  vector_3d result{};
  EXPECT(m->calcOffsetMoveGoal(vector_3d{nan, 0.0f, 0.0f}, vector_3d{100.0f, 100.0f, 0.0f}, result) == 0);
  EXPECT(std::isnan(result.x) && result.y == 0.0f && result.z == 0.0f);
  world.map->map[9 * MapWorld::N + 12].word0 = 0;  // (the tile under x 256 to 384, y 0 to 128)
  m->calcOffsetMoveGoal(vector_3d{0.0f, 64.0f, nan}, vector_3d{300.0f, 64.0f, 0.0f}, result);
  EXPECT(result.x > 200.0f && result.x < 256.0f && result.y == 64.0f);
  deleteMover(m);
}

namespace {
class JumpingElemental : public Mover {
 public:
  float getJumpRange(int32_t* numOffsets, int32_t* jumpCost) override {
    if (numOffsets != nullptr) *numOffsets = 24;
    if (jumpCost != nullptr) *jumpCost = 7;
    return 100.0f;
  }
};
}  // namespace

// An elemental's path search: its target nearer than NoJumpRange takes the jump away. The original's compare (C0)
// counts a NaN distance as near: no jump (cost 0, 8 offsets), as the port's.
TEST(elemental_path_nan_target_distance_no_jump) {
  TerrainWorld terrain;
  MapWorld world;
  QuietAsserts quiet;
  int32_t notHome = 0;
  homeTeam = reinterpret_cast<Team*>(&notHome);  // (only compared: the pilot's team, none, isn't it)
  auto* findMap = new MoveMap;  // (in the system heap: its stores mirror it there)
  findMap->init(15, 15);
  MoveMap* const savedFind = PathFindMap;
  PathFindMap = findMap;
  auto* m = ::new JumpingElemental;
  m->objectClass = 4, m->maxMoveSpeed = 10.0f;
  MechWarrior pilot;
  BigGameObject target;
  target.alignment = 1;
  target.position = {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f};
  pilot.targetObject = &target;
  m->pilot = &pilot;
  auto* path = ::new MovePath;
  vector_3d escape{};
  m->calcEscapePath(path, vector_3d{0.0f, 0.0f, 0.0f}, vector_3d{100.0f, 0.0f, 0.0f}, nullptr, 0, escape);
  EXPECT(findMap->jumpCost == 0 && findMap->numOffsets == 8);
  ::delete path;
  m->pilot = nullptr;
  deleteMover(m);
  PathFindMap = savedFind;
  findMap->destroy();
  delete findMap;
}

// relativePosition's zero step test (C3) takes a NaN step as zero: a NaN distance gives the object's own x and y,
// height 0, as the original's (Mover's and GameObject's walks).
TEST(relative_position_nan_distance_is_the_object) {
  TerrainWorld terrain;
  MapWorld world;
  QuietAsserts quiet;
  Mover* m = newMover();
  m->position = {10.0f, 20.0f, 5.0f};
  const float nan = std::numeric_limits<float>::quiet_NaN();
  for (uint32_t flags : {1u, 3u}) {
    const vector_3d a = m->relativePosition(0.5f, nan, flags);
    EXPECT(a.x == 10.0f && a.y == 20.0f && a.z == 0.0f);
    const vector_3d b = m->GameObject::relativePosition(0.5f, nan, flags);
    EXPECT(b.x == 10.0f && b.y == 20.0f && b.z == 0.0f);
  }
  deleteMover(m);
}

// relativePositionToPoint 0x6b90b2 (C3): a NaN distance gives the point's x and y, height 0.
TEST(relative_position_to_point_nan_distance_is_the_point) {
  TerrainWorld terrain;
  MapWorld world;
  QuietAsserts quiet;
  const float nan = std::numeric_limits<float>::quiet_NaN();
  for (uint32_t flags : {0u, 2u}) {
    const vector_3d p = relativePositionToPoint(vector_3d{10.0f, 20.0f, 5.0f}, 0.5f, nan, flags);
    EXPECT(p.x == 10.0f && p.y == 20.0f && p.z == 0.0f);
  }
}

// lineOfSight's and lineOfFire's walks (0x6bad4f, 0x6baebf: C0) go on from a NaN start: one look at its cell
// (tile 0,0's first), which ends the walk when it blocks sight; else the walk stops there (FIX (bug)), as does
// lineOfSensor's.
TEST(line_of_sight_nan_walk_looks_once) {
  TerrainWorld terrain;
  MapWorld world;
  QuietAsserts quiet;
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const vector_3d from{nan, nan, nan}, to{100.0f, 100.0f, 0.0f};
  EXPECT(world.map->lineOfSight(from, to) == 1);
  EXPECT(world.map->lineOfFire(from, to) == 1);
  world.map->map[0].word0 &= ~0x8000u;
  EXPECT(world.map->lineOfSight(from, to) == 0);
  EXPECT(world.map->lineOfFire(from, to) == 0);
  int32_t terrainBlocks = -1, objectBlocks = -1;
  world.map->lineOfSensor(from, to, terrainBlocks, objectBlocks);
  EXPECT(terrainBlocks == 0 && objectBlocks == 0);
}

// A path's next steps locked, more of them than the ten records hold: the original writes the eleventh on over
// overlayWeightClass and the fields after it (and with a long enough range, past the mover). The port stops at ten;
// freeing reads no more than ten either.
TEST(mover_range_lock_past_ten_records) {
  MapWorld world;
  Mover* m = newMover();
  static MovePath path;
  path.init(15);
  path.curStep = 0;
  for (int32_t i = 0; i < 15; i++) path.stepList[i] = PathStep{int16_t(i), 3, 1, 1, 0, {}, 0, {}};
  path.numStepsWhenNotPaused = 15;
  MechWarrior pilot;  // (its path: getMovePath answers path[0], which has steps)
  static MovePath other;
  pilot.moveOrders.movePath[0] = &path, pilot.moveOrders.movePath[1] = &other;
  m->pilot = &pilot;
  m->overlayWeightClass = 3, m->timeToClearSelection = 2.5f;
  EXPECT(m->setPathRangeLock(1, 15) == 0);
  EXPECT(m->pathLockLength == 10 && world.lockedCells() == 10);
  EXPECT(m->overlayWeightClass == 3 && m->timeToClearSelection == 2.5f && m->salvageRoll == -999);
  // The fields after the records read as an eleventh: (2, 5, 1, 1), a cell locked by something else, stays locked.
  m->overlayWeightClass = 2;
  const int32_t five = 5;
  std::memcpy(&m->timeToClearSelection, &five, 4);
  const uint8_t cells[8] = {1, 0, 0, 0, 1, 0, 0, 0};
  std::memcpy(&m->stationaryTime, cells, 4);
  world.map->setCellPathLocked(2, 5, 1, 1, 1);
  m->pathLockLength = 14;
  EXPECT(m->setPathRangeLock(0, 0) == 0);
  EXPECT(m->pathLockLength == 0 && world.lockedCells() == 1 && world.map->getCellPathLocked(2, 5, 1, 1) != 0);
  m->pilot = nullptr;
  deleteMover(m);
}

// No place on the map (objPosition 0): the original's updateHustleTime and bounceToAdjCell read through address 0,
// and a movement cell outside its tile's nine reads past adjCellTable. The port's do nothing and answer -1.
TEST(mover_bounce_without_a_place) {
  MapWorld world;
  Mover* m = newMover();
  m->objPosition = nullptr;
  m->lastHustleTime = -1.0f;
  m->updateHustleTime();
  EXPECT(m->lastHustleTime == -1.0f);
  EXPECT(m->bounceToAdjCell() == -1);
  _ObjectPosition at;
  at.row = 5, at.col = 5, at.cellRow = 3, at.cellCol = 0;
  m->objPosition = &at;
  EXPECT(m->bounceToAdjCell() == -1);
  at.cellRow = -1;
  EXPECT(m->bounceToAdjCell() == -1);
  m->objPosition = nullptr;
  deleteMover(m);
}

// A long route's step (calcMovePath's door overload, the unit's +0x280) with no long-range map, or an area outside
// its list: the original read the area's record through address 0, or past the list. The port's clears the path and
// answers 0 with no map, and takes an area outside the list as in sector 0, 0 (here the unit has no speed: 0).
TEST(mover_route_step_area_outside_the_map) {
  MapWorld world;
  Mover* m = newMover();
  MoveMap findMap;
  MoveMap* savedFind = PathFindMap;
  GlobalMap* savedGlobal = GlobalMoveMap;
  PathFindMap = &findMap;
  GlobalMoveMap = nullptr;
  auto* path = ::new MovePath;
  path->numSteps = 5;
  const vector_3d at{0.0f, 0.0f, 0.0f};
  vector_3d goal{};
  int32_t cell[2] = {};
  EXPECT(m->calcMovePath(path, at, 3, 0, at, &goal, cell, 0) == 0 && path->numSteps == 0);
  GlobalMapArea areas[2]{};
  GlobalMap g;
  g.numAreas = 2, g.areas = areas, g.sectorDim = 10;
  GlobalMoveMap = &g;
  for (int32_t area : {-1, 2, 0x7fffffff, -0x7fffffff}) {
    path->numSteps = 5;
    EXPECT(m->calcMovePath(path, at, area, 0, at, &goal, cell, 0) == 0 && path->numSteps == 0);
  }
  ::delete path;
  PathFindMap = savedFind, GlobalMoveMap = savedGlobal;
  deleteMover(m);
}

// No pilot: the original's updatePathLock reads its +0x1dc4 through address 0. The port's takes it as 0 and locks
// no steps ahead (there's no path to lock without a pilot).
TEST(mover_path_lock_without_a_pilot) {
  MapWorld world;
  Mover* m = newMover();
  _ObjectPosition at;
  at.row = 4, at.col = 4, at.cellRow = 1, at.cellCol = 1;
  m->objPosition = &at;
  m->pilot = nullptr;
  m->crashBlockSelf = 1;
  m->updatePathLock(1);
  EXPECT(world.lockedCells() == 1 && world.map->getCellPathLocked(4, 4, 1, 1) != 0);
  m->updatePathLock(0);
  EXPECT(world.lockedCells() == 0);
  m->objPosition = nullptr;
  deleteMover(m);
}

// getFireRange(-2) with its longest-range weapon's index past its inventory (or no inventory), or a master id past
// the component list: the original reads outside those blocks. The port's answers -1.
TEST(mover_fire_range_weapon_outside_its_tables) {
  World world;
  Mover* m = newMover();
  MasterComponentList = new MasterComponent[0x30]();
  NumMasterComponents = 0x30;
  MasterComponentList[7].weapon.range[3] = 450.0f;
  auto* items = new MoverInventoryItem[2]();
  items[0].masterId = 7, items[1].masterId = 0x40;
  m->longRangeWeapon = 0;
  m->inventory = nullptr;
  EXPECT(m->getFireRange(-2) == -1.0f);
  m->inventory = items;
  m->numOther = 0, m->numWeapons = 2, m->numAmmos = 0;
  EXPECT(m->getFireRange(-2) == 450.0f);
  m->longRangeWeapon = 1;  // (master id 0x40, past the list's 0x30)
  EXPECT(m->getFireRange(-2) == -1.0f);
  m->longRangeWeapon = 2;  // (past the two items)
  EXPECT(m->getFireRange(-2) == -1.0f);
  m->longRangeWeapon = 0xff;
  EXPECT(m->getFireRange(-2) == -1.0f);
  m->inventory = nullptr, m->numWeapons = 0;
  delete[] items;
  delete[] MasterComponentList;
  MasterComponentList = nullptr;
  deleteMover(m);
}

// isWeaponMissile with no inventory or master list, or a master id past the list: the original reads through 0 or past
// the list. The port's answer is 0; a part of form 9 answers 1.
TEST(mover_is_weapon_missile_outside_its_tables) {
  World world;
  Mover* m = newMover();
  EXPECT(m->isWeaponMissile(0) == 0);
  MasterComponentList = new MasterComponent[0x30]();
  NumMasterComponents = 0x30;
  MasterComponentList[7].form = 9;
  MasterComponentList[8].form = 5;
  auto* items = new MoverInventoryItem[5]();
  items[0].masterId = 7, items[1].masterId = 8, items[2].masterId = 0x40, items[3].masterId = -1;
  items[4].masterId = 0x30;  // one past the list's end
  m->inventory = nullptr;
  EXPECT(m->isWeaponMissile(0) == 0);
  m->inventory = items;
  m->numWeapons = 5;
  EXPECT(m->isWeaponMissile(0) == 1);
  EXPECT(m->isWeaponMissile(1) == 0);
  EXPECT(m->isWeaponMissile(2) == 0);
  EXPECT(m->isWeaponMissile(3) == 0);
  EXPECT(m->isWeaponMissile(4) == 0);
  m->inventory = nullptr, m->numWeapons = 0;
  delete[] items;
  delete[] MasterComponentList;
  MasterComponentList = nullptr;
  deleteMover(m);
}

// A group's count past the 12 it holds: the original's getMovers copies on past its list (and the caller's). The
// port's copies 12 and answers the count.
TEST(group_movers_past_twelve) {
  auto* g = new (std::nothrow) uint8_t[sizeof(MoverGroup)];
  MoverGroup* group = ::new (g) MoverGroup;
  for (int32_t i = 0; i < MAX_MOVERGROUP_COUNT; i++) group->movers[i] = reinterpret_cast<GameObject*>(0x100 + i);
  group->numMovers = 20;
  auto** list = new GameObject*[MAX_MOVERGROUP_COUNT]();
  EXPECT(group->getMovers(list) == 20);
  EXPECT(list[0] == reinterpret_cast<GameObject*>(0x100) && list[11] == reinterpret_cast<GameObject*>(0x10b));
  delete[] list;
  group->~MoverGroup();
  delete[] g;
}

// A lock set or read on a tile outside the map's memory: the original writes and reads past the map's cells (into
// the heap's next blocks). The port's write nothing and answer not locked.
TEST(map_path_lock_off_the_map) {
  MapWorld world;
  const std::vector<uint8_t> before(world.sys.getHeapPtr(), world.sys.getHeapPtr() + 0x40000);
  const int32_t N = MapWorld::N;
  for (auto [row, col] : {std::pair{-1, 0}, {0, -1}, {N, 0}, {N - 1, N}, {-100, 3}}) {
    world.map->setCellPathLocked(row, col, 1, 1, 1);
    EXPECT(world.map->getCellPathLocked(row, col, 1, 1) == 0);
  }
  EXPECT(std::memcmp(before.data(), world.sys.getHeapPtr(), before.size()) == 0);
  world.map->setCellPathLocked(N - 1, N - 1, 2, 2, 1);
  EXPECT(world.lockedCells() == 1 && world.map->getCellPathLocked(N - 1, N - 1, 2, 2) == 1);
  // (Quirk, kept: a column past the edge inside the map's memory runs on into the next row.)
  world.map->setCellPathLocked(0, N, 0, 0, 1);
  EXPECT(world.lockedCells() == 2 && world.map->getCellPathLocked(1, 0, 0, 0) == 1);
}

// updateDamageTakenRate with a rate above 10 and no pilot: the original raises the alarm through address 0. The
// port's raises none, and the tally and the check time move on as ever.
TEST(mover_damage_rate_without_a_pilot) {
  World world;
  Mover* m = newMover();
  const float savedTime = events.scenarioTime, savedFrequency = DamageRateFrequency;
  events.scenarioTime = 100.0f;
  DamageRateFrequency = 10.0f;
  m->pilot = nullptr;
  m->damageRateTally = 1000.0f;
  m->damageRateCheckTime = 50.0f;
  m->updateDamageTakenRate();
  EXPECT(m->damageRateTally == 0.0f && m->damageRateCheckTime == 60.0f);
  events.scenarioTime = savedTime, DamageRateFrequency = savedFrequency;
  deleteMover(m);
}

// updateWeaponFireChunks naming a mover with no network game or a roster index past MPlayer's table, and a terrain
// object or special target with no object list, a cell with no map: the original reads through address 0 or past the
// table. The port asserts (as the original does for a missing target) and fires at none, the cell's ground at 0.
TEST(mover_weapon_fire_chunks_without_a_roster_or_object_list) {
  World world;
  QuietAsserts quiet;
  const WarriorHooks savedWarrior = warriorHooks;
  ObjectQueue* const savedList = objectList;
  warriorHooks = WarriorHooks{};
  objectList = nullptr;
  auto* m = ::new FireMover;
  ScenarioMap* const savedMap = GameMap;
  GameMap = nullptr;
  m->numWeaponFireChunks[1] = 5;
  m->weaponFireChunks[1][0] = 0u | (3u << 8);            // a mover, roster index 3, no network
  m->weaponFireChunks[1][1] = 1u | (5u << 8);            // a terrain object, no list
  m->weaponFireChunks[1][2] = 2u | (7u << 8);            // a special target, no list
  m->weaponFireChunks[1][3] = 0u | (0x1fu << 8);         // a mover, index 31, past the table
  m->weaponFireChunks[1][4] = 3u | (0x405u << 8);        // a map cell, no map
  m->numRadioChunks[1] = 0;
  EXPECT(m->updateWeaponFireChunks(1) == 0);
  EXPECT(m->shots.size() == 5);
  for (size_t i = 0; i < 4; ++i) EXPECT(m->shots[i].first == nullptr && !m->shots[i].second);
  EXPECT(m->shots[4].first == nullptr && m->shots[4].second);
  GameMap = savedMap;
  EXPECT(m->numWeaponFireChunks[1] == 0);
  warriorHooks = savedWarrior;
  objectList = savedList;
  deleteMover(m);
}

// The second radio list's messages start seven bytes after the first's, the original's offset: a count of seven in
// each stays inside the 16 bytes, and the lists are emptied.
TEST(mover_radio_chunks_second_list) {
  World world;
  Mover* m = newMover();
  m->localMoverId = 0;
  m->pilot = nullptr;
  for (int k = 0; k < 16; ++k) m->radioChunks[0][k] = uint8_t(k);
  m->numRadioChunks[0] = 7;
  m->numRadioChunks[1] = 7;
  EXPECT(m->updateRadioChunks(0) == 0 && m->numRadioChunks[0] == 0);
  EXPECT(m->updateRadioChunks(1) == 0 && m->numRadioChunks[1] == 0);
  deleteMover(m);
}

// MC1-189. The chunk lists' functions with a list other than the two (the original indexes past both: the original's
// lists of the next, then past the counts): the port answers 0 and changes nothing.
TEST(mover_chunk_lists_outside_their_tables) {
  World world;
  Mover* m = newMover();
  m->weaponFireChunks[0][0] = 0xdead;  // (where a list 2's count would be read and cleared)
  m->criticalHitChunks[0][0] = 0xee;
  std::vector<uint8_t> before(sizeof(Mover));
  std::memcpy(before.data(), static_cast<void*>(m), sizeof(Mover));
  uint32_t words[4] = {1, 2, 3, 4};
  uint8_t bytes[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  for (int32_t which : {2, -1, 0x7fffffff}) {
    EXPECT(m->clearWeaponFireChunks(which) == 0 && m->addWeaponFireChunks(which, words, 4) == 0);
    EXPECT(m->grabWeaponFireChunks(which, words, 4) == 0 && m->clearCriticalHitChunks(which) == 0);
    EXPECT(m->addCriticalHitChunks(which, bytes, 8) == 0 && m->grabCriticalHitChunks(which, bytes) == 0);
    EXPECT(m->clearRadioChunks(which) == 0 && m->addRadioChunk(which, 9) == 0);
    EXPECT(m->addRadioChunks(which, bytes, 8) == 0 && m->grabRadioChunks(which, bytes) == 0);
  }
  EXPECT(std::memcmp(before.data(), static_cast<void*>(m), sizeof(Mover)) == 0);
  EXPECT(words[0] == 1 && bytes[7] == 8);
  deleteMover(m);
}

// Lists at their limit: the Fatal (ignored here) and then nothing stored past the 0x80 of a fire or critical list
// (the original writes into the list after it), a radio list of 7 or a count past it takes nothing, and a grab of a
// count past the lists' sizes copies no more than they hold.
TEST(mover_chunk_lists_at_their_limit) {
  World world;
  QuietAsserts quiet;
  Mover* m = newMover();
  uint32_t words[0x90];
  uint8_t bytes[0x90];
  for (int32_t i = 0; i < 0x90; i++) words[i] = 0x100 + i, bytes[i] = uint8_t(i);
  m->numWeaponFireChunks[0] = 0x7e;
  m->numCriticalHitChunks[0] = 0x7e;
  m->weaponFireChunks[1][0] = 0xabcd, m->criticalHitChunks[1][0] = 0xab;
  EXPECT(m->addCriticalHitChunks(0, bytes, 4) == 0x82);
  EXPECT(m->criticalHitChunks[0][0x7e] == 0 && m->criticalHitChunks[0][0x7f] == 1 && m->criticalHitChunks[1][0] == 0xab);
  uint8_t out[0x90];
  std::memset(out, 0xee, sizeof out);
  EXPECT(m->grabCriticalHitChunks(0, out) == 0x82);
  EXPECT(out[0x7f] == 1 && out[0x80] == 0xee);
  m->numCriticalHitChunks[0] = 0x80;
  m->numWeaponFireChunks[0] = 0x7f;
  uint32_t wout[0x90];
  std::memset(wout, 0xee, sizeof wout);
  EXPECT(m->addWeaponFireChunks(0, words, 3) == 0x82);
  EXPECT(m->weaponFireChunks[0][0x7f] == 0x100 && m->weaponFireChunks[1][0] == 0xabcd);
  EXPECT(m->grabWeaponFireChunks(0, wout, 0x90) == 0x82 && m->numWeaponFireChunks[0] == 0);
  EXPECT(wout[0x7f] == 0x100 && wout[0x80] == 0xeeeeeeeeu);
  m->numRadioChunks[0] = 7;
  EXPECT(m->addRadioChunk(0, 5) == 7 && m->numRadioChunks[0] == 7);
  m->numRadioChunks[1] = 12;
  EXPECT(m->addRadioChunk(1, 5) == 12 && m->numRadioChunks[1] == 12);
  m->numRadioChunks[1] = -3;
  EXPECT(m->addRadioChunk(1, 5) == -3);
  m->numRadioChunks[1] = 12;
  std::memset(out, 0xee, sizeof out);
  EXPECT(m->grabRadioChunks(1, out) == 12 && out[7] == 0xee);
  m->numRadioChunks[0] = 5;
  EXPECT(m->addRadioChunks(0, bytes, 4) == 7 && m->radioChunks[0][5] == 0 && m->radioChunks[0][6] == 1);
  deleteMover(m);
}

namespace {
class ReadyMover : public Mover {
 public:
  int32_t isWeaponReady(int32_t item) override { return item % 2 == 0 ? 1 : 0; }
};
}  // namespace

// The weapon summaries with no list to fill, a list given a count and none, a mover with no pilot, inventory or
// team: the original reads through address 0.
TEST(mover_weapon_summaries_without_what_they_read) {
  World world;
  QuietAsserts quiet;
  auto* m = ::new ReadyMover;
  m->numOther = 1, m->numWeapons = 4;
  EXPECT(m->getWeaponsReady(nullptr, -1) == 2);
  EXPECT(m->getWeaponsReady(nullptr, 3) == 0 && m->getWeaponsLocked(nullptr, 3) == -2);
  int32_t list[5] = {1, 2, 3, 4, 2};
  EXPECT(m->getWeaponsReady(list, 5) == 3 && list[0] == 2 && list[1] == 4 && list[2] == 2);
  int32_t all[8] = {};
  EXPECT(m->getWeaponsReady(all, -1) == 2 && all[0] == 2 && all[1] == 4);
  EXPECT(m->getWeaponsReady(all, 0) == 0 && m->getWeaponsReady(all, -7) == 0);
  EXPECT(m->getWeaponsInRange(all, -1, 0.0f) == -2 && m->getWeaponsLocked(all, -1) == -2);
  int32_t chances[50] = {};
  EXPECT(m->sortWeapons(all, chances, -1, 0, 1) == -2 && m->sortWeapons(nullptr, chances, -1, 0, 1) == -2);
  EXPECT(m->tallyAmmo(3) == 0);
  EXPECT(m->getContacts(all, 0, 0) == 0);
  EXPECT(m->enemyRevealed() == 0);
  int32_t damageClass = -1, destroyed = -1;
  m->curCV = 0, m->maxCV = 0, m->status = 5;
  m->getDamageClass(damageClass, destroyed);
  EXPECT(damageClass == 4 && destroyed == 1);
  EXPECT(m->getEcmEffect() == 0.0f && m->getVisualRange() == m->getProbeEffect() + MaxVisualRadius);
  EXPECT(m->getChallenger() == nullptr);
  m->~ReadyMover();
  Mover::numMovers = 1;
  ::operator delete(static_cast<void*>(m));
}

namespace {
class HugeChanceMover : public Mover {
 public:
  float calcAttackChance(GameObject*, int32_t, float, int32_t, float, int32_t*, vector_3d*) override { return 3.0e9f; }
};
}  // namespace

// sortWeapons' chances go through __ftol: 3e9 wraps to its low 32 bits.
TEST(mover_sort_weapons_chance_wraps) {
  World world;
  QuietAsserts quiet;
  static SortList* list = nullptr;
  if (list == nullptr) {
    list = new (std::nothrow) SortList;
    list->init(0x64);
  }
  Mover::sortList = list;
  auto* m = ::new HugeChanceMover;
  MechWarrior pilot;
  BigGameObject target;
  target.alignment = 1;
  pilot.targetObject = &target;
  m->pilot = &pilot;
  int32_t weapons[1] = {1}, chances[1] = {};
  EXPECT(m->sortWeapons(weapons, chances, 1, 0, 1) == 0 && weapons[0] == 1 && chances[0] == int32_t(0xb2d05e00u));
  m->pilot = nullptr;
  m->~HugeChanceMover();
  Mover::numMovers = 1;
  ::operator delete(static_cast<void*>(m));
}

// MoverGroup with its twelve places full, a null among its movers and a mover whose status the counts have no slot
// for: the original's Fatal (ignored here) and then a write past the group's movers; a null mover's call through
// address 0; a count past a table of nine.
namespace {
class LiveMover : public Mover {
 public:
  int32_t getExists() override { return 1; }
  int32_t getAwake() override { return 1; }
};
}  // namespace

TEST(group_full_null_movers_and_wild_status) {
  World world;
  QuietAsserts quiet;
  auto* g = new MoverGroup;
  std::vector<Mover*> movers;
  for (int32_t i = 0; i < MAX_MOVERGROUP_COUNT; i++) {
    movers.push_back(::new LiveMover);
    EXPECT(moverGroupAdd(g, movers.back()) == 1);
  }
  EXPECT(g->numMovers == 12);
  Mover* extra = newMover();
  EXPECT(moverGroupAdd(g, extra) == 0 && g->numMovers == 12 && extra->group == nullptr);
  EXPECT(movers[3]->group == g && g->isMember(movers[3]) == 1 && g->isMember(extra) == 0);
  // statusCount: a status past the table counts nothing; a null mover is passed over.
  movers[0]->status = 200;
  movers[1]->status = 4;
  g->movers[2] = nullptr;
  int32_t counts[9] = {};
  g->statusCount(counts);
  int32_t total = 0;
  for (int32_t c : counts) total += c;
  EXPECT(total == 10 && counts[4] == 1);
  // selectPoint and disband with a null among them; setPoint of a stranger.
  EXPECT(g->selectPoint(0) == nullptr && g->point == nullptr);
  moverGroupSetPoint(g, extra);
  EXPECT(g->point == nullptr);
  moverGroupDisband(g);
  EXPECT(g->numMovers == 0 && g->point == nullptr && movers[3]->group == nullptr);
  // The orders over a group with a null mover or a mover with no pilot: passed over.
  g->movers[0] = nullptr, g->movers[1] = movers[1], g->numMovers = 2;
  EXPECT(g->orderPowerDown(1) == 0 && g->orderPowerUp(1) == 0 && g->orderEject(1) == 0);
  EXPECT(g->orderWithdraw(1, vector_3d{1, 2, 3}) == 0 && g->orderAttackObject(1, nullptr, 1, 2, 3, 4, 0) == 0);
  EXPECT(g->getPointPilot() == nullptr);
  for (Mover* m : movers) deleteMover(m);
  deleteMover(extra);
  delete g;
}

// A mover's events: a type, a message code and a combat code the original has no case for stop it (Fatal, ignored
// here), the others change nothing: answered 0.
TEST(mover_handle_event_codes) {
  World world;
  QuietAsserts quiet;
  Mover* m = newMover();
  ObjectEvent event;
  for (int32_t type : {0, 1, 2, 3, -1, 0x7fffffff}) {
    for (int32_t value : {0, 5, 6, 7, 8, 9, 0x1b, 0x1e, 0x1f, 0x20, -1}) {
      event.type = type, event.value = value, event.field54 = 3;
      EXPECT(m->handleEvent(&event) == 0);
    }
  }
  EXPECT(m->field2c == 0);
  event.type = 0, event.value = 0x1c, event.field54 = 7;
  EXPECT(m->handleEvent(&event) == 0 && m->selected == 1 && m->field18c == 7);
  deleteMover(m);
}

// The codes' range checks are unsigned (ja): a negative interface or combat code stops it too.
TEST(mover_negative_event_code_is_fatal) {
  World world;
  QuietAsserts quiet;
  static int32_t dialogs = 0;
  assertHooks.showDialog = [](const char*, uint32_t) {
    ++dialogs;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  Mover* m = newMover();
  ObjectEvent event;
  for (int32_t type : {0, 2}) {
    dialogs = 0;
    event.type = type, event.value = -1;
    EXPECT(m->handleEvent(&event) == 0 && dialogs == 1);
  }
  deleteMover(m);
}

namespace {
class SleepyMover : public Mover {
 public:
  int32_t exists = 1, awake = 1;
  int32_t getExists() override { return exists; }
  int32_t getAwake() override { return awake; }
};
}  // namespace

// MoverGroup::statusCount's buckets: gone (8), asleep (7), a pilot with field34 2 (6), else the mover's own status.
TEST(group_status_count_buckets) {
  World world;
  auto* g = new MoverGroup;
  auto* gone = ::new SleepyMover;
  auto* asleep = ::new SleepyMover;
  auto* plain = ::new SleepyMover;
  gone->exists = 0, asleep->awake = 0;
  plain->status = 3;
  for (Mover* m : {static_cast<Mover*>(gone), static_cast<Mover*>(asleep), static_cast<Mover*>(plain)}) EXPECT(moverGroupAdd(g, m) == 1);
  int32_t counts[9] = {};
  g->statusCount(counts);
  EXPECT(counts[8] == 1 && counts[7] == 1 && counts[3] == 1 && counts[6] == 0);
  moverGroupDisband(g);
  for (Mover* m : {static_cast<Mover*>(gone), static_cast<Mover*>(asleep), static_cast<Mover*>(plain)}) deleteMover(m);
  delete g;
}

// MC1-203. The tactical orders. A unit with no pilot, no target for a jump and no map: the original read each through
// address 0 (the pilot's radio and order functions, the jump's target, GameMap). The port passes them over and
// answers 0; a code with no case is the Assert and answer 1.
TEST(mover_tactical_order_with_no_pilot_target_or_map) {
  World world;
  QuietAsserts quiet;
  ScenarioMap* const savedMap = GameMap;
  GameMap = nullptr;
  auto* m = ::new LiveMover;
  m->objectClass = 2;
  m->pilot = nullptr;
  for (int32_t code : {1, 2, 3, 4, 5, 6, 7, 8, 0x10, 0x15, 0x19}) {
    for (int32_t origin = 0; origin < 3; ++origin) {
      for (int32_t pack = 0; pack < 2; ++pack) {
        TacticalOrder order;
        order.init();
        order.code = code, order.origin = origin, order.attackKind = 1;
        order.setWayPoint(0, vector_3d{10.0f, 20.0f, 0.0f});
        EXPECT(m->handleTacticalOrder(order, 1, pack) == 0);
      }
    }
  }
  for (int32_t code : {0, 0x1a, -1}) {
    TacticalOrder order;
    order.init();
    order.code = code;
    EXPECT(m->handleTacticalOrder(order, 0, 0) == 1);
  }
  deleteMover(m);
  GameMap = savedMap;
}

namespace {
class NanJumpMover : public LiveMover {
 public:
  float getJumpRange(int32_t*, int32_t*) override { return std::numeric_limits<float>::quiet_NaN(); }
};
}  // namespace

// A jump order to a point at a NaN jump range: the original's compare (0x41) drops the jump only past the range, so a
// NaN keeps it and the order goes to the pilot.
TEST(mover_jump_order_nan_range_is_carried_out) {
  World world;
  QuietAsserts quiet;
  ScenarioMap* const savedMap = GameMap;
  GameMap = nullptr;
  auto* m = ::new NanJumpMover;
  m->objectClass = 2;
  MechWarrior pilot;
  m->pilot = &pilot;
  TacticalOrder order;
  order.init();
  order.code = 4, order.origin = 1;
  order.setWayPoint(0, vector_3d{10.0f, 20.0f, 0.0f});
  EXPECT(m->handleTacticalOrder(order, 0, 0) == 0);
  EXPECT(pilot.field460 == 1 && pilot.tacOrder[0].code == 4);
  m->pilot = nullptr;
  deleteMover(m);
  GameMap = savedMap;
}

// MoverGroup::handleTacticalOrder: a null member, members with no pilot, more members than the group holds, no sort
// list, a sort list smaller than the awake members, a jump with no target, no goals and no map, goals given: the
// original wrote past the sort list and read through address 0; the port hands the order to no one and leaves each
// member's place in the delays at -1 (0x668643).
TEST(group_tactical_order_with_nothing_to_hand_it_to) {
  World world;
  QuietAsserts quiet;
  ScenarioMap* const savedMap = GameMap;
  GameMap = nullptr;
  auto* g = new MoverGroup;
  std::vector<Mover*> movers;
  for (int32_t i = 0; i < 3; i++) {
    movers.push_back(::new LiveMover);
    movers.back()->pilot = nullptr;
    EXPECT(moverGroupAdd(g, movers.back()) == 1);
  }
  g->movers[3] = nullptr, g->numMovers = 4;
  TacticalOrder order;
  order.init();
  order.origin = 1, order.code = 2;
  order.setWayPoint(0, vector_3d{100.0f, 200.0f, 0.0f});
  Mover::sortList = nullptr;
  EXPECT(g->handleTacticalOrder(order, 0, nullptr, 0) == 0);
  SortListNode nodes[1] = {};
  SortList small;
  small.list = nodes, small.maxSize = 1;
  Mover::sortList = &small;
  for (int32_t code : {2, 3}) {
    order.code = code;
    EXPECT(g->handleTacticalOrder(order, 0, nullptr, 0) == 0);
  }
  vector_3d goals[MAX_MOVERGROUP_COUNT] = {};
  for (int32_t code : {4, 5, 0x10}) {
    order.code = code, order.attackKind = 1, order.target = nullptr;
    EXPECT(g->handleTacticalOrder(order, 0, nullptr, 0) == 0);
    EXPECT(g->handleTacticalOrder(order, 0, goals, 0) == 0);
  }
  g->numMovers = MAX_MOVERGROUP_COUNT + 5;  // (a count the group's 12 places can't hold)
  order.code = 4;
  EXPECT(g->handleTacticalOrder(order, 0, goals, 1) == 0);
  EXPECT(g->calcJumpGoals(order.getWayPoint(0), goals, nullptr) == 0);
  g->numMovers = 0;
  EXPECT(g->handleTacticalOrder(order, 0, nullptr, 0) == 0);
  g->numMovers = 4;
  order.code = 0x7f;
  EXPECT(g->handleTacticalOrder(order, 0, nullptr, 0) == 1);
  for (Mover* m : movers) EXPECT(m->field18c == -1);
  Mover::sortList = nullptr;  // (destroy of the last mover lets go of it: ours is on the stack)
  g->numMovers = 0;
  for (Mover* m : movers) {
    m->group = nullptr;
    deleteMover(m);
  }
  delete g;
  GameMap = savedMap;
}

namespace {
constexpr int32_t kJumpSide = 40;  // the map's tiles a side
// A map of our own cells (all passable, the middle tile's overlay a table's index past its end), the terrain's sizes
// set so that the world's origin is the middle tile.
struct JumpMap {
  CellTablesGuard cellTables{false};
  ScenarioMap* savedMap = GameMap;
  int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  float mpv = Terrain::metersPerVertex, mbs = Terrain::metersBlockSide, one = Terrain::OneOvermetersPerVertex;
  float vertices = VerticesMapSideDivTwo, meters = MetersMapSideDivTwo;
  ScenarioMap* map = nullptr;
  MapTile* mapCells = nullptr;
  std::vector<MapTile> tiles = std::vector<MapTile>(size_t(kJumpSide) * kJumpSide, MapTile{0xffffffffu, 0});
  JumpMap() {
    Terrain::verticesBlockSide = 20, Terrain::blocksMapSide = 2, Terrain::metersPerVertex = 128.0f;
    Terrain::metersBlockSide = 20 * 128.0f, Terrain::OneOvermetersPerVertex = 1.0f / 128.0f;
    map = new ScenarioMap;
    map->init(kJumpSide, kJumpSide);
    VerticesMapSideDivTwo = float(kJumpSide / 2), MetersMapSideDivTwo = float(kJumpSide / 2) * 128.0f;
    mapCells = map->map;
    map->map = tiles.data();
    GameMap = map;
  }
  ~JumpMap() {
    map->map = mapCells;
    map->destroy();
    delete map;
    GameMap = savedMap;
    Terrain::verticesBlockSide = vbs, Terrain::blocksMapSide = bms, Terrain::metersPerVertex = mpv;
    Terrain::metersBlockSide = mbs, Terrain::OneOvermetersPerVertex = one;
    VerticesMapSideDivTwo = vertices, MetersMapSideDivTwo = meters;
  }
};
}  // namespace

// CalcJumpGoals with no map (every goal -99999, none found), a goal far off the map (its cell is in none of the nine
// tiles: the original read the stack past the cells), a tile whose overlay is past OverlayIsBridge's 76, and no place
// for the goals.
TEST(calc_jump_goals_with_no_map_off_the_map_and_a_wild_overlay) {
  World world;
  QuietAsserts quiet;
  vector_3d goals[3];
  for (vector_3d& g : goals) g = vector_3d{1.0f, 2.0f, 3.0f};
  GameMap = nullptr;
  EXPECT(CalcJumpGoals(vector_3d{0, 0, 0}, 3, goals, nullptr) == 0);
  for (const vector_3d& g : goals) EXPECT(g.x == -99999.0f && g.y == -99999.0f && g.z == -99999.0f);
  EXPECT(CalcJumpGoals(vector_3d{0, 0, 0}, 3, nullptr, nullptr) == 0);
  {
    JumpMap map;
    EXPECT(CalcJumpGoals(vector_3d{0, 0, 0}, 3, goals, nullptr) == 3);  // (the middle tile's cells free)
    EXPECT(CalcJumpGoals(vector_3d{1.0e7f, -1.0e7f, 0}, 3, goals, nullptr) == 0);
    for (const vector_3d& g : goals) EXPECT(g.x == -99999.0f);
    EXPECT(CalcJumpGoals(vector_3d{-1.0e7f, 1.0e7f, 0}, 2, goals, nullptr) == 0);
    map.tiles[size_t(kJumpSide / 2) * kJumpSide + kJumpSide / 2].word1 = 100;  // (an overlay past the table)
    map.tiles[size_t(kJumpSide / 2) * kJumpSide + kJumpSide / 2 + 1].word1 = 0x7f;
    EXPECT(CalcJumpGoals(vector_3d{0, 0, 0}, 3, goals, nullptr) == 3);
    EXPECT(CalcJumpGoals(vector_3d{0, 0, 0}, 3, nullptr, nullptr) == 0);  // (no places for them: none placed)
  }
}

// 0x00683d80, 0x00644a30 to 0x00644af0 (docs/port-inventory.md)
TEST(mover_globals_start_as_the_original) {
  const WeaponFireChunk c = startingWeaponFireChunk();  // what CurMoverWeaponFireChunk starts as (other tests write it)
  EXPECT(c.hitLocation == -1);
  EXPECT(c.targetType == 0 && c.targetId == 0 && c.targetBlockOrTrainNumber == 0 && c.targetVertexOrCarNumber == 0);
  EXPECT(c.targetItemNumber == 0 && c.targetCellRC[0] == 0 && c.targetCellRC[1] == 0 && c.weaponIndex == 0);
  EXPECT(c.hit == 0 && c.entryAngle == 0 && c.numMissiles == 0 && c.numMissilesHit == 0 && c.numAntiMissiles == 0);
  EXPECT(c.data == 0);
  EXPECT(NULL_frame_of_ref.i.x == 1.0f && NULL_frame_of_ref.i.y == 0.0f && NULL_frame_of_ref.i.z == 0.0f);
  EXPECT(NULL_frame_of_ref.j.x == 0.0f && NULL_frame_of_ref.j.y == 1.0f && NULL_frame_of_ref.j.z == 0.0f);
  EXPECT(NULL_frame_of_ref.k.x == 0.0f && NULL_frame_of_ref.k.y == 0.0f && NULL_frame_of_ref.k.z == 1.0f);
  EXPECT(NULL_vector_3d.x == 0.0f && NULL_vector_3d.y == 0.0f && NULL_vector_3d.z == 0.0f);
}

// 0x0064e310 (docs/port-inventory.md, "Re-check")
TEST(baseobject_block_and_vertex_are_none) {
  BaseObject object;
  int32_t block = 7, vertex = 9;
  object.getBlockAndVertexNumber(block, vertex);
  EXPECT(block == -1 && vertex == -1);
}

// 0x006654e0 (docs/port-inventory.md, "Re-check"): a NaN tonnage takes the first branch, as the x87 compare's C0 does.
TEST(mech_class_of_a_nan_tonnage_is_light) {
  BigGameObject object;
  object.objectClass = 2;
  object.tonnage = std::numeric_limits<float>::quiet_NaN();
  EXPECT(object.getMechClass() == MECH_CLASS_LIGHT);
  object.tonnage = 100.0f;
  EXPECT(object.getMechClass() == MECH_CLASS_ASSAULT);
}

// 3.34 * 10 rounded to a float first gives 33.699997 here; the original's 80-bit lift gives 33.7.
TEST(gameobject_line_lift_is_not_rounded) {
  const float savedUnits = worldUnitsPerMeter;
  const GameObjectHooks savedHooks = gameObjectHooks;
  static vector_3d seen[2];
  gameObjectHooks.mapLineOfSight = [](vector_3d f, vector_3d t) { seen[0] = f, seen[1] = t; return 1; };
  gameObjectHooks.mapLineOfFire = gameObjectHooks.mapLineOfSight;
  worldUnitsPerMeter = 3.34f;
  BigGameObject a, b;
  a.position = {0.0f, 0.0f, 0.3f};
  b.position = {0.0f, 0.0f, 0.1f};
  const float liftedA = float(double(3.34f) * 10.0 + double(0.3f));
  const float liftedB = float(double(3.34f) * 10.0 + double(0.1f));
  a.lineOfSight(&b);
  EXPECT(seen[0].z == liftedA && seen[1].z == liftedB && liftedA == 33.7f);
  a.lineOfFire(&b);
  EXPECT(seen[0].z == liftedA && seen[1].z == liftedB);
  worldUnitsPerMeter = savedUnits;
  gameObjectHooks = savedHooks;
}

// 25 * float(1 / 25) is 0.99999998: the original floors it to 0; rounded to a float first, it is 1.
TEST(gameobject_block_number_product_is_not_rounded) {
  const float savedMeters = Terrain::metersPerVertex, savedOver = Terrain::OneOververticesBlockSide;
  const int32_t savedSide = Terrain::verticesBlockSide, savedBlocks = Terrain::blocksMapSide,
                savedMap = Terrain::verticesMapSide;
  Terrain::metersPerVertex = 128.0f;
  Terrain::verticesBlockSide = 25;
  Terrain::OneOververticesBlockSide = 1.0f / 25.0f;
  Terrain::verticesMapSide = 25;
  Terrain::blocksMapSide = 2;
  BigGameObject object;
  object.position = {0.0f, -128.0f, 0.0f};
  int32_t block = -1, vertex = -1;
  object.getBlockAndVertexNumber(block, vertex);
  EXPECT(block == 0 && vertex == 650);
  Terrain::metersPerVertex = savedMeters, Terrain::OneOververticesBlockSide = savedOver;
  Terrain::verticesBlockSide = savedSide, Terrain::blocksMapSide = savedBlocks, Terrain::verticesMapSide = savedMap;
}

// The height less the camera's is stored as a float (0x665424): 1 - 2^-30 is 1, so a half height of 1 puts it at 0.
TEST(onscreen_height_difference_is_a_float) {
  CameraList* const savedList = cameraList;
  static CameraList* list = nullptr;
  static Camera* camera = nullptr;
  if (list == nullptr) {
    list = ::new CameraList;  // (the class allocators take systemHeap)
    camera = ::new Camera;
    list->add(camera);
  }
  cameraList = list;
  camera->id = 1;
  camera->active = 1;
  camera->cameraScale = 0;
  camera->projSin = 0.0f, camera->projCos = 0.0f;
  camera->width = 100.0f, camera->height = 100.0f, camera->halfWidth = 1.0f, camera->halfHeight = 1.0f;
  camera->position = {0.0f, 0.0f, 1.0f / 1073741824.0f};
  BigGameObject object;
  object.position = {0.0f, 0.0f, 1.0f};
  EXPECT(object.onScreen() == 1 && object.screenPos.y == 0.0f);
  cameraList = savedList;
}
