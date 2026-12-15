// The pilots (docs/pilots.md): where the original reads or writes through address 0 or past its memory, the port's
// guards (FIX (A), docs/fixes.md), which the differential test keeps clear of. Each runs a case the original would
// take out of bounds; under the address sanitizer, a read or write past our memory fails the run. The pilots, their
// orders and way paths are made in our own memory (not systemHeap's), so the sanitizer sees past them.
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <new>
#include <string>
#include <limits>
#include <vector>

#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/writefolder.h"
#include "Object/cmponent.h"
#include "Object/contact.h"
#include "Object/elemntl.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/wchunk.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/Sortlist.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "gui/events.h"
#include "network/multplyr.h"
#include "abl/abldbug.h"
#include "abl/ablgen.h"
#include "ai/move.h"
#include "check.h"
#include "gui/afont.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "main.h"

namespace {

std::string reports;

// The heaps, a 20 by 20 map (every cell crossable) on 128-meter vertices, the asserts and Fatals taken down and
// ignored, and none of the managers, teams or hooks until a test sets them.
struct World {
  UserHeap cache, sys;
  SortList* sorts = new SortList;  // Mover::sortList (Mover::destroy deletes it with the last mover)
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;
  ScenarioMap* savedMap = GameMap;
  AssertHooks savedAsserts = assertHooks;
  WarriorHooks savedHooks = warriorHooks;
  MoveHooks savedMoveHooks = moveHooks;
  SensorSystemManager* savedSensors = sensorSystemManager;
  PotentialContactManager* savedContacts = potentialContactManager;
  MovePathManager* savedManager = PathManager;
  MoveMap* savedFindMap = PathFindMap;
  GlobalMap* savedGlobal = GlobalMoveMap;
  int32_t savedNumMovers = Mover::numMovers;
  SortList* savedSortList = Mover::sortList;
  int32_t savedLongRange[3] = {LongRangeMovementEnabled[0], LongRangeMovementEnabled[1], LongRangeMovementEnabled[2]};
  int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  float mpv = Terrain::metersPerVertex, one = Terrain::OneOvermetersPerVertex;
  float cell = Terrain::metersPerVertexDivMAPCELL_DIM, side = Terrain::metersMapSide;
  ScenarioMap* map = nullptr;
  static constexpr int32_t N = 20;

  World() {
    reports.clear();
    const std::string dir = std::string(MCG_TEST_TMP) + "/warrior_bounds";
    std::filesystem::create_directories(dir);
    setWriteFolder(dir);  // the Fatal's report (default.1st, default.err)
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
    assertHooks.showDialog = [](const char*, uint32_t) {
      reports += std::string(assertState.exceptionText ? assertState.exceptionText : "") + "\n";
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    EXPECT(cache.init(0x40000, "warrior objects") == 0);
    EXPECT(sys.init(0x40000, "warrior system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    warriorHooks = WarriorHooks{};
    moveHooks = MoveHooks{};
    sensorSystemManager = nullptr, potentialContactManager = nullptr;
    PathManager = nullptr, PathFindMap = nullptr, GlobalMoveMap = nullptr;
    Mover::numMovers = 1, Mover::sortList = sorts;
    EXPECT(sorts->init(0x64) == 0);
    Terrain::verticesBlockSide = 20, Terrain::blocksMapSide = 6, Terrain::metersPerVertex = 128.0f;
    Terrain::OneOvermetersPerVertex = 1.0f / 128.0f, Terrain::metersPerVertexDivMAPCELL_DIM = 128.0f / 3.0f;
    Terrain::metersMapSide = 120.0f * 128.0f;
    map = new ScenarioMap;
    map->init(N, N);
    for (int32_t i = 0; i < N * N; i++) map->map[i] = MapTile{0xffffc000u, 0};
    GameMap = map;
  }
  ~World() {
    if (Mover::sortList == sorts) delete sorts;  // (its list in cache, gone with it)
    map->destroy();
    delete map;
    GameMap = savedMap;
    objectCache = savedCache, systemHeap = savedSystem;
    assertHooks = savedAsserts, warriorHooks = savedHooks, moveHooks = savedMoveHooks;
    sensorSystemManager = savedSensors, potentialContactManager = savedContacts;
    PathManager = savedManager, PathFindMap = savedFindMap, GlobalMoveMap = savedGlobal;
    Mover::numMovers = savedNumMovers, Mover::sortList = savedSortList;
    for (int32_t i = 0; i < 3; i++) LongRangeMovementEnabled[i] = savedLongRange[i];
    Terrain::verticesBlockSide = vbs, Terrain::blocksMapSide = bms, Terrain::metersPerVertex = mpv;
    Terrain::OneOvermetersPerVertex = one, Terrain::metersPerVertexDivMAPCELL_DIM = cell;
    Terrain::metersMapSide = side;
    cache.destroy();
    sys.destroy();
    setWriteFolder("");
  }
  // The world position of a tile's middle cell.
  static vector_3d at(int32_t row, int32_t col) {
    vector_3d p{};
    mapTileCellToWorldPos(row, col, 1, 1, p);
    return p;
  }
};

// A pilot, init'd, in our own memory (not systemHeap's), with two paths of its own.
struct Pilot {
  MechWarrior* w = ::new MechWarrior;
  MovePath* paths[2] = {::new MovePath, ::new MovePath};
  Pilot() {
    w->init();
    for (MovePath* p : paths) {
      std::memset(static_cast<void*>(p), 0, sizeof(MovePath));
      p->globalStep = -1;
    }
    w->moveOrders.movePath[0] = paths[0], w->moveOrders.movePath[1] = paths[1];
  }
  ~Pilot() {
    w->~MechWarrior();
    ::operator delete(static_cast<void*>(w));
    for (MovePath* p : paths) ::operator delete(static_cast<void*>(p));
  }
  // A path of n steps east along row 5, from column 2, as followed.
  void walk(int32_t n) {
    MovePath* p = paths[0];
    for (int32_t i = 0; i < n; i++) {
      PathStep& s = p->stepList[i];
      s = PathStep{5, int16_t(2 + i), 1, 1, float(n - 1 - i) * 42.0f, World::at(5, 2 + i), 2, {}};
    }
    p->numSteps = p->numStepsWhenNotPaused = n;
    p->goal = p->stepList[n - 1].destination;
  }
  // The pilot's bytes, to see that nothing was written but what a test expects.
  std::vector<uint8_t> image() const {
    const auto* b = reinterpret_cast<const uint8_t*>(w);
    return std::vector<uint8_t>(b, b + sizeof(MechWarrior));
  }
};

// A unit for the pilot to drive: in our own memory, standing at a tile's middle cell, not moving.
struct Unit {
  Mover* m = ::new Mover;
  _ObjectPosition place{};
  Unit(MechWarrior* pilot, int32_t row, int32_t col) {
    place.row = row, place.col = col, place.cellRow = 1, place.cellCol = 1;
    m->objPosition = &place;
    m->position = m->lastValidPosition = World::at(row, col);
    m->objectClass = 2;
    m->pilot = pilot;
    pilot->vehicle = m;
  }
  ~Unit() {
    m->pilot = nullptr, m->objPosition = nullptr;
    Mover::numMovers = 1;
    m->~Mover();
    ::operator delete(static_cast<void*>(m));
  }
};

// The bytes that differ between two images, as offsets.
std::vector<size_t> changed(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
  std::vector<size_t> out;
  for (size_t i = 0; i < a.size(); i++)
    if (a[i] != b[i]) out.push_back(i);
  return out;
}

bool within(const std::vector<size_t>& offsets, size_t from, size_t to) {
  for (size_t o : offsets)
    if (o < from || o >= to) return false;
  return true;
}

}  // namespace

// A way point outside an order's 15: the original read and wrote past the list (index 1000: past the order). The
// port's reads answer the origin and its writes write nothing.
TEST(warrior_order_way_point_outside_the_list) {
  World world;
  auto* o = ::new TacticalOrder;
  o->init();
  o->setWayPoint(14, vector_3d{1.0f, 2.0f, 3.0f});
  std::vector<uint8_t> before(reinterpret_cast<uint8_t*>(o), reinterpret_cast<uint8_t*>(o) + sizeof(TacticalOrder));
  for (int32_t bad : {15, 16, -1, 1000, -1000}) {
    o->setWayPoint(bad, vector_3d{9.0f, 9.0f, 9.0f});
    const vector_3d p = o->getWayPoint(bad);
    EXPECT(p.x == 0.0f && p.y == 0.0f && p.z == 0.0f);
  }
  EXPECT(std::memcmp(before.data(), o, sizeof(TacticalOrder)) == 0);
  EXPECT(o->getWayPoint(14).z == 3.0f);
  o->destroy();
  ::operator delete(static_cast<void*>(o));
}

// No team: the original's setTeam read the team's alignment through address 0. The port's sets none and keeps the
// alignment.
TEST(warrior_set_team_none) {
  World world;
  Pilot p;
  Team team;
  team.alignment = -1;
  p.w->setTeam(&team);
  EXPECT(p.w->team == &team && p.w->alignment == -1);
  p.w->setTeam(nullptr);
  EXPECT(p.w->team == nullptr && p.w->alignment == -1);
}

// No vehicle: the original's setVehicle read the class through address 0 before its Fatal. The port's reports the
// Fatal and leaves the pilot with none.
TEST(warrior_set_vehicle_none) {
  World world;
  Pilot p;
  p.w->setVehicle(nullptr);
  EXPECT(reports.find("bad vehicle type") != std::string::npos);
  EXPECT(p.w->vehicle == nullptr);
}

// No heap: the original's operator new called through a null systemHeap. The port's makes none.
TEST(warrior_new_without_a_heap) {
  World world;
  systemHeap = nullptr;
  MechWarrior* w = new MechWarrior;
  EXPECT(w == nullptr);
  systemHeap = &world.sys;
}

// A way path of more than 15 points: the original copied all of them, reading past the way path handed in and
// writing on past the pilot's 15 (over the count and the fields after). The port's copies 15; the count is kept.
// addMoveWayPoint past 15 likewise: the original wrote past the list; the port's drops it, the count still going up.
TEST(warrior_way_path_past_fifteen) {
  World world;
  Pilot p;
  auto* way = ::new _WayPath;
  way->numPoints = 40;
  for (int32_t i = 0; i < TacticalOrder::MAX_WAYPOINTS; i++) way->points[i] = vector_3d{float(i), 1.0f, 2.0f};
  p.w->setMoveWayPath(way, 1);
  EXPECT(p.w->moveOrders.numWayPoints == 40 && p.w->moveOrders.wayPoints[14].x == 14.0f);
  EXPECT(p.w->moveOrders.wayPointIndex == 0 && p.w->moveOrders.patrol == 1);
  ::operator delete(static_cast<void*>(way));

  const size_t list = reinterpret_cast<uint8_t*>(&p.w->moveOrders.wayPoints[0]) - reinterpret_cast<uint8_t*>(p.w);
  const size_t count = reinterpret_cast<uint8_t*>(&p.w->moveOrders.numWayPoints) - reinterpret_cast<uint8_t*>(p.w);
  for (int32_t n : {15, 16, 100, 127, -100}) {
    p.w->moveOrders.numWayPoints = int8_t(n);
    const auto before = p.image();
    p.w->addMoveWayPoint(vector_3d{7.0f, 7.0f, 7.0f}, 0);
    EXPECT(p.w->moveOrders.numWayPoints == int8_t(n + 1));
    EXPECT(within(changed(before, p.image()), count, count + 1));
  }
  // (a point inside the 15 is written)
  p.w->moveOrders.numWayPoints = 3;
  const auto before = p.image();
  p.w->addMoveWayPoint(vector_3d{7.0f, 7.0f, 7.0f}, 0);
  EXPECT(p.w->moveOrders.wayPoints[3].x == 7.0f && p.w->moveOrders.numWayPoints == 4);
  EXPECT(within(changed(before, p.image()), list + 3 * sizeof(vector_3d), count + 1));
}

// A route over the 0x50 steps: the original's Fatal returned and it copied the route on past the list (over the
// paths after it). The port's copies none.
TEST(warrior_global_path_too_long) {
  World world;
  Pilot p;
  std::vector<GlobalPathStep> route(0x60);
  for (size_t i = 0; i < route.size(); i++) route[i].area = int32_t(i) + 1;
  const auto before = p.image();
  p.w->setMoveGlobalPath(route.data(), 0x60);
  EXPECT(reports.find("Global Path Too Long") != std::string::npos);
  EXPECT(p.w->moveOrders.numRouteSteps == 0x60 && p.w->moveOrders.route[0].area == 0);
  EXPECT(p.w->moveOrders.movePath[0] == p.paths[0] && p.w->moveOrders.movePath[1] == p.paths[1]);
  const size_t counts = reinterpret_cast<uint8_t*>(&p.w->moveOrders.numRouteSteps) - reinterpret_cast<uint8_t*>(p.w);
  for (size_t o : changed(before, p.image())) EXPECT(o >= counts && o < counts + 2);
}

// A long route's path whose step is outside the route: the original read the step's cost past the list (500: past
// the pilot). The port's adds nothing.
TEST(warrior_distance_left_step_outside_the_route) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 2);
  p.walk(6);
  const double plain = p.w->getMoveDistanceLeft();
  EXPECT(plain > 0.0f);
  p.w->moveOrders.routeKind = 2;
  p.w->moveOrders.route[0].costLeft = 1000;
  p.paths[0]->globalStep = 0;
  EXPECT(p.w->getMoveDistanceLeft() == plain + 1000.0);
  for (int32_t bad : {0x50, 500, -1, -500}) {
    p.paths[0]->globalStep = bad;
    EXPECT(p.w->getMoveDistanceLeft() == plain);
  }
}

// A path missing: the original asserted, then read through address 0. The port's answers path[0] while it has
// steps, else none, and swaps nothing. And a unit with no pilot has no path (the original called through 0).
TEST(warrior_move_path_missing) {
  World world;
  Pilot p;
  p.walk(3);
  p.w->moveOrders.movePath[1] = nullptr;
  EXPECT(p.w->getMovePath() == p.paths[0]);
  EXPECT(reports.find("NULL move paths") != std::string::npos);
  p.paths[0]->numStepsWhenNotPaused = 0;
  EXPECT(p.w->getMovePath() == nullptr && p.w->moveOrders.movePath[0] == p.paths[0]);
  p.w->moveOrders.movePath[0] = nullptr, p.w->moveOrders.movePath[1] = p.paths[1];
  EXPECT(p.w->getMovePath() == nullptr && p.w->moveOrders.movePath[1] == p.paths[1]);
  EXPECT(movePathOf(nullptr) == nullptr);
}

// No path manager, the pilot waiting for a path: the original's clearMoveOrders took its request off the queue
// through address 0 (the queue's front written at the manager's +0). The port's leaves the request as it is.
TEST(warrior_clear_orders_without_a_path_manager) {
  World world;
  Pilot p;
  p.walk(3);
  p.w->moveOrders.numWayPoints = 4;
  _PathQueueRec waiting;
  waiting.pilot = p.w;
  p.w->queuedRequest = &waiting;
  p.w->clearMoveOrders();
  EXPECT(p.w->moveOrders.numWayPoints == 0 && p.w->moveOrders.goalKind == -1);
  EXPECT(p.paths[0]->numSteps == 0 && p.w->moveOrders.moveMode == 1);
  EXPECT(p.w->queuedRequest == &waiting);
  p.w->queuedRequest = nullptr;
}

// A team with no long-range table entry (none, or an id outside the 3): the original read the team's id through
// address 0, or past LongRangeMovementEnabled. The port's takes the long routes as off: the short path is tried
// (none: the unit can't move) and, with no long-range map, the alarm order answers -13.
TEST(warrior_calc_path_team_outside_the_table) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 2);
  for (int32_t i = 0; i < 3; i++) LongRangeMovementEnabled[i] = 1;
  Team team;
  for (int32_t id : {-1, 3, 5, 1000, -1000, 99}) {
    team.id = id;
    p.w->team = id == 99 ? nullptr : &team;
    p.w->moveOrders.goalKind = 0;
    p.w->moveOrders.goalTarget = nullptr;
    p.w->moveOrders.goalPoint = World::at(15, 17);
    p.w->moveOrders.routeKind = 0;
    EXPECT(p.w->calcMovePath(0, 0x20, 0) == -13);
    EXPECT(p.w->moveOrders.routeKind != 2);
  }
  p.w->team = nullptr;
}

// A long route whose step is outside the list (routeStep past 0x50, or under 0): the original read the step and
// the one before past the list (from 100 on: past the pilot). The port's reads them as zeros: area 0, door 0 (open
// here, so the unit's long-way path is asked for: none, the unit has no speed) and cell 0, 0.
TEST(warrior_calc_path_step_outside_the_route) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 2);
  GlobalMapArea area{};
  GlobalMapDoor door{};
  door.open = 1;
  GlobalMap g;
  g.height = g.width = World::N, g.sectorDim = 10;
  g.numAreas = 1, g.areas = &area, g.numDoors = 1, g.doors = &door;
  GlobalMoveMap = &g;
  MoveMap findMap;
  PathFindMap = &findMap;
  for (int32_t cur : {0x4f, 99, 110, -6}) {
    p.w->moveOrders.goalKind = 0;
    p.w->moveOrders.goalPoint = World::at(15, 17);
    p.w->moveOrders.routeKind = 2;
    p.w->moveOrders.routeStep = int8_t(cur);
    p.w->moveOrders.numRouteSteps = 120;
    p.w->moveOrders.route[0x4f] = GlobalPathStep{};
    EXPECT(p.w->calcMovePath(0, 0, 0) == -8);
    EXPECT(p.w->moveOrders.routeStep == int8_t(cur));
  }
  PathFindMap = nullptr, GlobalMoveMap = nullptr;
}

// A blown-bridge look at a unit off the long-range map (area -1) and along a route past the list: the original read
// the area record before the table, and the route's steps past the list (from routeStep on, to the count). The
// port's takes no area as open and stops at the list's end. An area outside the map's list reads as zeros (type 0:
// the look ends).
TEST(warrior_blown_bridge_outside_the_tables) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 2);
  p.walk(4);
  world.map->map[5 * World::N + 2].word1 = 37;  // (a bridge overlay under the unit)
  GlobalMapArea bridges[2]{};
  bridges[0].type = 1, bridges[1].type = 2;
  GlobalMap g;
  g.height = g.width = World::N;
  g.numAreas = 2, g.areas = bridges;
  GlobalMoveMap = &g;
  p.w->moveOrders.routeKind = 2;
  p.w->moveOrders.routeStep = 0x4d;
  p.w->moveOrders.numRouteSteps = 120;
  for (int32_t i = 0x4d; i < 0x50; i++) p.w->moveOrders.route[i].area = i & 1;
  EXPECT(p.w->movingOverBlownBridge() == 0);
  bridges[1].closed = 1;
  EXPECT(p.w->movingOverBlownBridge() == 1);
  p.w->moveOrders.route[0x4d].area = 0;
  p.w->moveOrders.route[0x4e].area = 2;  // (past the map's two: type 0, the look ends before 0x4f's closed one)
  EXPECT(p.w->movingOverBlownBridge() == 0);
  GlobalMoveMap = nullptr;
}

// The pilots' list with no room for it: the original's Fatal returned and it cleared count entries at address 0.
// The port's list is empty. An index outside the list: the original wrote and read past it; the port's does
// nothing and answers none.
TEST(warrior_manager_outside_the_list) {
  World world;
  MechWarriorManager mgr;
  mgr.init(0x1000000);
  EXPECT(reports.find("No RAM for MechWarrior Manager") != std::string::npos);
  EXPECT(mgr.numWarriors == 0 && mgr.get(0) == nullptr);
  mgr.set(0, nullptr);
  mgr.init(4);
  EXPECT(mgr.numWarriors == 4);
  MechWarrior* w = new MechWarrior;
  w->init();
  mgr.set(1, w);
  for (int32_t bad : {4, 5, -1, 1000}) {
    mgr.set(bad, w);
    EXPECT(mgr.get(bad) == nullptr);
  }
  EXPECT(mgr.get(1) == w && mgr.get(0) == nullptr && mgr.get(3) == nullptr);
  mgr.destroy();
  EXPECT(mgr.numWarriors == 0);
}

// A walk off the map's memory: the original's vectorOffset read tiles past the map. The port's walk ends at the
// first tile past the map's memory, where it stands.
TEST(warrior_vector_offset_off_the_map) {
  World world;
  const vector_3d from{-90000.0f, -90000.0f, 0.0f}, to{-89000.0f, -89500.0f, 0.0f};
  const vector_3d r = vectorOffset(from, to, 0);
  EXPECT(r.x == from.x && r.y == from.y);
  const vector_3d back = vectorOffset(from, to, 1);
  EXPECT(back.x == to.x && back.y == to.y);
}

// A NaN, infinite or huge height: the distance never runs out, so the walk goes on to a crossable cell (as the
// original) or, with none, to the end of the map's memory, where the port stops (the original read on past it).
TEST(warrior_vector_offset_endless_distance) {
  World world;
  for (int32_t i = 0; i < World::N * World::N; i++) world.map->map[i].word0 &= 0x3fffu;  // nothing crossable
  const vector_3d from = World::at(10, 10);
  for (float z : {std::nanf(""), INFINITY, 1e30f}) {
    vector_3d to = World::at(10, 12);
    to.z = z;
    const vector_3d r = vectorOffset(from, to, 0);
    int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
    GameMap->worldToMapPos(r, row, col, cellRow, cellCol);
    EXPECT(int64_t(World::N) * row + col >= int64_t(World::N) * World::N);  // past the map's memory
    EXPECT(r.x > to.x);
  }
  // A crossable tile past the goal: the walk stops a step past it, beyond the goal.
  world.map->map[10 * World::N + 15].word0 |= 0xffffc000u;
  vector_3d to = World::at(10, 12);
  to.z = std::nanf("");
  const vector_3d r = vectorOffset(from, to, 0);
  EXPECT(r.x > World::at(10, 14).x && r.x < World::at(10, 17).x);
}

// The step's x as the original's: the difference and the length unrounded (x87, 0x6a55c8 to 0x6a5631), the y a float.
TEST(warrior_vector_offset_x_step_is_not_rounded) {
  World world;
  for (int32_t i = 0; i < World::N * World::N; i++) world.map->map[i].word0 |= 0xffffc000u;
  world.map->map[10 * World::N + 10].word0 &= 0x3fffu;
  // (points where a step rounded to a float lands elsewhere, found by search)
  const float cases[3][4] = {{-6318.8701171875f, 6368.1767578125f, -4498.138671875f, 4275.0556640625f},
                             {-6331.94091796875f, 6375.85205078125f, -4577.79931640625f, 4229.431640625f},
                             {-6371.22412109375f, 6298.45703125f, -4533.50390625f, 4272.1845703125f}};
  for (const auto& c : cases) {
    const float fx = c[0], fy = c[1], tx = c[2], ty = c[3];
    int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
    GameMap->worldToMapPos(vector_3d{fx, fy, 0.0f}, row, col, cellRow, cellCol);
    EXPECT(row == 10 && col == 10);
    double across = double(tx) - double(fx);
    float dy = ty - fy;
    const double len = std::sqrt(double(dy) * dy + across * across);
    across /= len;
    dy = float(double(dy) / len);
    const float scale = float(double(Terrain::metersPerVertexDivMAPCELL_DIM) * 0.5);
    const float sx = float(across * double(scale)), sy = float(double(dy) * double(scale));
    const vector_3d r = vectorOffset(vector_3d{fx, fy, 0.0f}, vector_3d{tx, ty, 0.0f}, 0);
    float x = fx, y = fy;
    bool on = false;
    for (int32_t k = 0; k < 40 && !on; ++k) {
      x = sx + x, y = sy + y;
      on = r.x == x && r.y == y;
    }
    EXPECT(on);
  }
}

// The withdrawal's walk tests its distance unrounded (0x6a5b0a), the first one as a float (0x6a59c4): a range the
// distance rounds up to is one step short of it, so the walk takes one more.
TEST(warrior_withdraw_goal_walk_compares_unrounded) {
  World world;
  Pilot p, q;
  Unit me(p.w, 10, 10), enemy(q.w, 11, 11);
  static Mover* them;
  them = enemy.m;
  enemy.m->position = vector_3d{me.m->position.x - 3.0f, me.m->position.y + 4.0f, 0.0f};  // (within every range)
  Team mine, other;
  int32_t roster[1] = {7};
  other.rosterSize = 1, other.roster = roster;
  const TeamHooks savedTeamHooks = teamHooks;
  teamHooks.moverFromPartId = [](int32_t id) -> GameObject* { return id == 7 ? them : nullptr; };
  Team* const savedIS = innerSphereTeam;
  Team* const savedClan = clanTeam;
  innerSphereTeam = &mine, clanTeam = &other;
  p.w->team = &mine;
  const vector_3d away = other.calcEscapeVector(me.m, 1.0e6f);
  const float scale = float(double(Terrain::metersPerVertexDivMAPCELL_DIM) * 0.5);
  const vector_3d step{away.x * scale, away.y * scale, away.z * scale};
  const vector_3d start = me.m->position;
  vector_3d cur = start, points[8];
  double gone[8];
  for (int32_t k = 0; k < 8; ++k) {
    points[k] = cur;
    const vector_3d d{cur.x - start.x, cur.y - start.y, cur.z - start.z};
    gone[k] = std::sqrt(double(d.z) * d.z + double(d.y) * d.y + double(d.x) * d.x) * double(metersPerWorldUnit);
    cur = vector_3d{cur.x + step.x, step.y + cur.y, step.z + cur.z};
  }
  int32_t tried = 0;
  for (int32_t k = 1; k < 7; ++k) {
    const float range = float(gone[k]);
    if (!(double(range) > gone[k])) continue;
    ++tried;
    const vector_3d r = p.w->calcWithdrawGoal(range);
    EXPECT(r.x == points[k + 1].x && r.y == points[k + 1].y);
  }
  EXPECT(tried > 0);
  innerSphereTeam = savedIS, clanTeam = savedClan, teamHooks = savedTeamHooks;
  other.roster = nullptr, other.rosterSize = 0;
}

// An order with no heap: the original's new called through address 0. The port's hands back none.
TEST(warrior_order_new_without_a_heap) {
  World world;
  systemHeap = nullptr;
  EXPECT(new TacticalOrder == nullptr);
  systemHeap = &world.sys;
  TacticalOrder* t = new TacticalOrder;
  EXPECT(t != nullptr);
  delete t;
}

namespace {
// An order with room after it, to see that nothing past the order is written.
struct OrderBox {
  TacticalOrder t;
  uint8_t after[0x200];
  OrderBox() { std::memset(static_cast<void*>(this), 0xcd, sizeof *this); }
  std::vector<uint8_t> image() const {
    const auto* b = reinterpret_cast<const uint8_t*>(this);
    return std::vector<uint8_t>(b, b + sizeof *this);
  }
};
constexpr size_t TARGET_AT = 0x11c;
}  // namespace

// A way path of more than 15 points: past the fifteenth the original reports it, skips the sixteenth and writes the
// rest on, 12 bytes and a run flag each, over the order's later fields, the target and past the order. The port's
// keeps each store before the target (+0x11c), as the original's, and drops the rest.
TEST(warrior_order_way_path_past_fifteen) {
  World world;
  auto* box = ::new OrderBox;
  std::vector<LocationNode> nodes(40);
  for (size_t i = 0; i < nodes.size(); i++) {
    nodes[i].pos = vector_3d{float(i) + 0.5f, float(i) + 0.25f, float(i) + 0.125f};
    nodes[i].runFlag = int32_t(i & 1);
    nodes[i].nextNode = i + 1 < nodes.size() ? &nodes[i + 1] : nullptr;
  }
  const auto before = box->image();
  box->t.initWayPath(&nodes[0]);
  EXPECT(reports.find("Way Path Too Long") != std::string::npos);
  EXPECT(box->t.field1c == 40 && box->t.wayPoints[14].x == 14.5f && box->t.fieldd9[0] == 1);
  float f;
  std::memcpy(&f, &box->t.attackRange, 4);
  EXPECT(f == 18.25f);  // (the nineteenth point's y: 0x24 + 12 * 18 + 4; the run flags end at 0xd8 + 39)
  EXPECT(box->t.field110.y == 20.5f && box->t.field110.z == 20.25f);  // (the twenty-first's, up to the target)
  const auto after = box->image();
  EXPECT(within(changed(before, after), 0, TARGET_AT));

  // addWayPoint at 15 and on: reported, and stored up to the target.
  reports.clear();
  box->t.field1c = 15;
  box->t.addWayPoint(vector_3d{1.0f, 2.0f, 3.0f}, 1);
  EXPECT(reports.find("too many") != std::string::npos && box->t.field1c == 16);
  EXPECT(box->t.fieldd8 == 0 && box->t.fieldd9[2] == 0x3f);  // (the point over the first flags: 1.0f is 0000803f)
  EXPECT(box->t.fieldd9[0xe] == 1);                          // (its own run flag at 0xd8 + 15)
  for (int32_t n : {20, 21, 100, -40}) {
    box->t.field1c = n;
    const auto b = box->image();
    box->t.addWayPoint(vector_3d{7.0f, 8.0f, 9.0f}, 0xab);
    EXPECT(box->t.field1c == n + 1);
    EXPECT(within(changed(b, box->image()), 0, TARGET_AT));
  }
  ::operator delete(static_cast<void*>(box));
}

// An object order packed with no target: the original read the target's class through address 0. The port's
// packs no target (0), the order's word as the original's.
TEST(warrior_order_pack_without_a_target) {
  World world;
  for (int32_t code : {3, 5, 0x10, 0x15, 0x16, 0x17}) {
    TacticalOrder t;
    t.init();
    t.code = code;
    t.target = nullptr;
    t.pack(nullptr, nullptr);
    EXPECT((t.field130 & 0x1f) == code);
    EXPECT((uint32_t(t.field134) >> 9) == 0 && (t.field134 & 7) == 4);  // (no target; the range 0, plus 4)
  }
}

// handleAlarm with no vehicle: the original asserts, then calls through address 0. The port's handles nothing.
TEST(warrior_alarm_without_a_vehicle) {
  World world;
  Pilot p;
  p.w->vehicle = nullptr;
  const auto before = p.image();
  EXPECT(p.w->handleAlarm(6, 0) == 0);
  EXPECT(reports.find("bad vehicle for pilot") != std::string::npos);
  EXPECT(changed(before, p.image()).empty());
}

// The unit knocked out with no unit, no second path and no path manager: the original asserts, ejects through
// address 0, empties the missing path through 0 and leaves the path manager's queue through 0. The port's asserts,
// empties the path it has and keeps both, and leaves the request as it is.
TEST(warrior_incapacitated_without_a_vehicle_path_or_manager) {
  World world;
  Pilot p;
  p.walk(3);
  p.w->moveOrders.movePath[1] = nullptr;
  _PathQueueRec waiting;
  waiting.pilot = p.w;
  p.w->queuedRequest = &waiting;
  EXPECT(p.w->handleOwnVehicleIncapacitation(0) == 0);
  EXPECT(reports.find("pilot has no vehicle") != std::string::npos);
  EXPECT(p.paths[0]->numSteps == 0 && p.w->moveOrders.movePath[0] == p.paths[0]);
  EXPECT(p.w->moveOrders.movePath[1] == nullptr && p.w->queuedRequest == &waiting);

  // clearCurTacOrder, taking up the order below, likewise.
  reports.clear();
  p.walk(3);
  EXPECT(p.paths[0]->numSteps == 3);
  p.w->clearCurTacOrder(1, 0);
  EXPECT(reports.find("bad warrior path") != std::string::npos);
  EXPECT(p.paths[0]->numSteps == 0 && p.w->moveOrders.movePath[0] == p.paths[0]);
  EXPECT(p.w->moveOrders.movePath[1] == nullptr && p.w->queuedRequest == &waiting);
  p.w->queuedRequest = nullptr;
  p.w->moveOrders.movePath[1] = p.paths[1];
}

// ---- Part 2b, the orders (MC1-99).

namespace {

// A status window whose destroy is counted.
struct CountedWindow : aObject {
  int32_t destroyed = 0;
  void destroy() override { ++destroyed; }
};

// guiHeap, an application and a 64 by 48 screen port, with a system font of 128 characters 3 by 4 pixels, for the
// "Game System" window's lines; all gone again on leaving.
struct Screen {
  std::vector<uint8_t> pixels = std::vector<uint8_t>(64 * 48, 0);
  std::vector<uint8_t> fontData;
  aFont font;
  aFont* savedFont = guiFonts.systemFont;
  aSystem* madeApp = nullptr;
  Screen() {
    guiHeap = new UserHeap;
    guiHeap->init(0x100000, "GuiHeap");
    if (!application) application = madeApp = new aSystem;
    application->screenWidth = 64;
    application->screenHeight = 48;
    screenPort = new aPort;
    screenPort->init(64, 48);
    screenPort->bitmap()->buffer = pixels.data();
    constexpr uint32_t kCount = 128, kTable = 0x10 + kCount * 4, kGlyph = 4 + 3 * 4;
    fontData.assign(kTable + kCount * kGlyph, 0);
    auto put = [&](uint32_t at, uint32_t v) { std::memcpy(&fontData[at], &v, 4); };
    put(0, 0x2e31);
    put(4, kCount);
    put(8, 4);
    for (uint32_t k = 0; k < kCount; ++k) {
      put(0x10 + 4 * k, kTable + k * kGlyph);
      put(kTable + k * kGlyph, 3);
      std::memset(&fontData[kTable + k * kGlyph + 4], int(k + 1), 12);
    }
    font.data = fontData.data();
    for (int i = 0; i < 256; ++i) font.colors[i] = uint8_t(i);
    guiFonts.systemFont = &font;
  }
  ~Screen() {
    guiFonts.systemFont = savedFont;
    screenPort->bitmap()->buffer = nullptr;
    screenPort->destroy();
    delete screenPort;
    screenPort = nullptr;
    if (madeApp) {
      delete madeApp;
      application = nullptr;
    }
    guiHeap->destroy();
    delete guiHeap;
    guiHeap = nullptr;
  }
};

}  // namespace

// No unit: the original's jump, power and fire-range orders read or called through address 0, its attack order read
// the weapons through 0, its withdraw order read the unit through 0 (in calcWithdrawGoal) and its eject order called
// through 0 after its assert. The port's change nothing but the speed (orderUseSpeed) and the cleared attack, and
// assert for the withdraw and eject orders.
TEST(warrior_orders_without_a_unit) {
  World world;
  Pilot p, q;
  Unit there(q.w, 5, 5);
  const vector_3d goal = World::at(6, 6);
  auto before = p.image();
  EXPECT(p.w->orderJumpToPoint(0, 1, 1, goal, -1) == 1);
  EXPECT(p.w->orderJumpToObject(0, 1, 1, there.m, -1) == 1);
  EXPECT(p.w->orderPowerUp(0, 1) == 1 && p.w->orderPowerUp(0, 2) == 1);
  EXPECT(p.w->orderPowerDown(0, 1) == 1);
  EXPECT(p.w->orderUseFireRange(2) == 1);
  EXPECT(changed(before, p.image()).empty());

  EXPECT(p.w->orderUseSpeed(30.0f) == 1);
  const size_t speedAt = size_t(reinterpret_cast<uint8_t*>(&p.w->moveOrders.moveSpeedVelocity) -
                                reinterpret_cast<uint8_t*>(p.w));
  EXPECT(within(changed(before, p.image()), speedAt, speedAt + 4) && p.w->moveOrders.moveSpeedVelocity == 30.0f);

  p.w->attackOrders.target = there.m;
  EXPECT(p.w->orderAttackObject(0, 1, there.m, 0, 0, 0, -1, 0) == 1);
  EXPECT(p.w->attackOrders.target == nullptr);

  before = p.image();
  EXPECT(p.w->orderWithdraw(0, 1, goal) == 1);
  EXPECT(reports.find("orderWithdraw:Warrior has no Vehicle") != std::string::npos);
  EXPECT(changed(before, p.image()).empty());
  reports.clear();
  EXPECT(p.w->orderEject(0, 0, 0) == 1);
  EXPECT(reports.find("orderWithdraw:Warrior has no Vehicle") != std::string::npos);
  EXPECT(changed(before, p.image()).empty());
}

// Fire odds outside FireOddsTable's 5: the original read past the table. The port's keep the odds.
TEST(warrior_fire_odds_outside_the_table) {
  World world;
  Pilot p;
  p.w->field1e18 = 7.0f;
  for (int32_t bad : {-1, 5, 6, 1000, -1000, INT32_MIN, INT32_MAX}) {
    EXPECT(p.w->orderUseFireOdds(bad) == 1);
    EXPECT(p.w->field1e18 == 7.0f);
  }
  const float odds[5] = {20.0f, 35.0f, 50.0f, 65.0f, 80.0f};
  for (int32_t i = 0; i < 5; i++) {
    EXPECT(p.w->orderUseFireOdds(i) == 1);
    EXPECT(p.w->field1e18 == odds[i]);
  }
}

// No status window: the original's closeStatusWindow called destroy through address 0. The port's destroys none; an
// open one is destroyed once and forgotten.
TEST(warrior_close_status_window_none) {
  World world;
  Pilot p;
  EXPECT(p.w->statusWindow == nullptr);
  EXPECT(p.w->closeStatusWindow() == 0 && p.w->statusWindow == nullptr);
  auto* window = ::new CountedWindow;
  p.w->statusWindow = window;
  EXPECT(p.w->closeStatusWindow() == 0);
  EXPECT(window->destroyed == 1 && p.w->statusWindow == nullptr);
  EXPECT(p.w->closeStatusWindow() == 0 && window->destroyed == 1);
  ::operator delete(static_cast<void*>(window));
}

// The attack orders' "Game System" lines with no longest-range weapon (index 0xff), an index past the inventory, and a
// master id past the list: the original read inventory[0xff], past the inventory, and past the master list. The
// port's name no weapon, range 0.
TEST(warrior_attack_lines_outside_the_lists) {
  World world;
  Screen screen;
  ScrollingTextWindow window;
  window.init();
  EXPECT(window.init(0, 0, 60, 40, "Game System") == 0);
  ScrollingTextWindow* savedWindow = GameSystemWindow;
  GameSystemWindow = &window;
  MasterComponent* savedList = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  MasterComponentList = nullptr, NumMasterComponents = 0;
  Pilot p;
  Unit u(p.w, 5, 5);
  auto* items = ::new MoverInventoryItem[1];
  items[0].masterId = 200;
  u.m->inventory = items;
  u.m->numWeapons = 1;
  const vector_3d point = World::at(6, 6);
  WINDOW* b = window.port()->bitmap();
  uint8_t* pixels = b->buffer;
  const size_t count = size_t(b->x_max + 1) * size_t(b->y_max + 1);
  for (uint8_t index : {uint8_t(0xff), uint8_t(1), uint8_t(0)}) {
    u.m->longRangeWeapon = index;
    std::fill(pixels, pixels + count, uint8_t(0));
    EXPECT(p.w->orderAttackPoint(0, 0, point, 0, 0, 0, 0) == 0);
    EXPECT(std::any_of(pixels, pixels + count, [](uint8_t c) { return c > 1; }));  // (lines written)
  }
  u.m->inventory = nullptr, u.m->numWeapons = 0;
  ::delete[] items;
  MasterComponentList = savedList, NumMasterComponents = savedCount;
  GameSystemWindow = savedWindow;
}

// No path manager (only in tests): the original's orderMoveToPoint called request through address 0. The port's
// sets the goal and asks for no path.
TEST(warrior_move_order_without_a_path_manager) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 5);
  EXPECT(PathManager == nullptr);
  const vector_3d goal = World::at(6, 7);
  EXPECT(p.w->orderMoveToPoint(0, 1, 1, goal, -1, 1) == 0);
  EXPECT(p.w->moveOrders.running == 1);
  EXPECT(p.w->field460 == 1 && p.w->tacOrder[0].code == 2);  // (kept as the general order)
}

// ---- Part 2c, carrying an order out (MC1-100).

// No unit: the original's execute read the unit's refit partner through address 0 first, and its status measured the
// moves and the jump from it. The port's skip both: execute carries the order out with no refit to end, status
// answers done for the moves (codes 2 and 3) and under way for the jump (5) and code 0x14.
TEST(warrior_execute_and_status_without_a_unit) {
  World world;
  Pilot p, q;
  Unit there(q.w, 5, 5);
  TacticalOrder t;
  t.init();
  t.init(1, 0xa, 0);
  int32_t message = 5;
  EXPECT(t.execute(p.w, &message) == 0 && message == -1);
  EXPECT(t.fieldf8 == 1 && t.attackRange == -1 && t.field108 == 1);
  // The attacks (0x10 at a unit, 0x11 at a point) work out no fire range with no unit: the original called the
  // unit's calcOptimalRange through address 0.
  for (const int32_t code : {0x10, 0x11}) {
    t.init();
    t.init(1, code, 0);
    t.target = code == 0x10 ? there.m : nullptr;
    t.field110 = World::at(6, 6);
    message = 5;
    t.execute(p.w, &message);
    EXPECT(message == -1);
  }
  const int32_t codes[] = {2, 3, 5, 0x14};
  const int32_t answers[] = {1, 1, 0, 0};
  for (int i = 0; i < 4; ++i) {
    t.init();
    t.init(1, codes[i], 0);
    t.target = there.m;
    t.wayPoints[0] = World::at(6, 6);
    EXPECT(t.status(p.w) == answers[i]);
  }
  t.destroy();
}

// An elemental riding a carrier (code 0x10): the order aims at the carrier (+0x8d4) and keeps it as its target; the
// carrier's class is what the order records. (MC1-108 ported the carrier field: the hook is gone.)
TEST(warrior_attack_a_rider_aims_at_its_carrier) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 5);
  Elemental* r = ::new Elemental;
  r->objectClass = 4;
  r->carrier = u.m;
  TacticalOrder t;
  t.init();
  t.init(1, 0x10, 0);
  t.target = r;
  int32_t message = 5;
  t.execute(p.w, &message);
  EXPECT(t.target == u.m && t.field120 == u.m->objectClass);
  t.destroy();
  // No carrier: inTransport is 0, so the order stays on the elemental itself (the old test's state, inTransport 1
  // with no carrier, came from a stand-in; a real Elemental says 1 only with a carrier, so that guard is dead).
  r->carrier = nullptr;
  t.init();
  t.init(1, 0x10, 0);
  t.target = r;
  message = 5;
  t.execute(p.w, &message);
  EXPECT(t.target == r && t.field120 == 4);
  t.destroy();
  Mover::numMovers = 1;
  r->~Elemental();
  ::operator delete(static_cast<void*>(r));
}

// MC1-108. The capture, refit, load and unload orders (0x15 to 0x19) with no unit, and with a unit and no target: the
// original read the unit's fields and the target's through address 0. The port's: the order is done (status) or left
// (execute), and nothing is written through a null.
TEST(warrior_capture_refit_and_carrier_orders_without_a_unit_or_target) {
  World world;
  Pilot p, q;
  Unit there(q.w, 5, 5);
  for (const int32_t code : {0x15, 0x16, 0x17, 0x18, 0x19}) {
    TacticalOrder t;
    t.init();
    t.init(1, code, 0);
    t.target = there.m;
    t.field128 = 1;  // (under way: state 1)
    t.wayPoints[0] = World::at(6, 6);
    int32_t message = 5;
    t.execute(p.w, &message);  // (p has no unit)
    const int32_t answer = t.status(p.w);
    EXPECT(answer == 0 || answer == 1);
    t.destroy();
  }
  Unit mine(p.w, 4, 4);
  for (const int32_t code : {0x15, 0x16, 0x17, 0x18, 0x19}) {
    TacticalOrder t;
    t.init();
    t.init(1, code, 0);
    t.target = nullptr;
    t.field128 = 1;
    t.wayPoints[0] = World::at(6, 6);
    int32_t message = 5;
    t.execute(p.w, &message);
    t.field128 = 1;
    const int32_t answer = t.status(p.w);
    EXPECT(answer == 0 || answer == 1);
    t.destroy();
  }
}

// MC1-116. The orders for a bay, a carrier and an unload with no unit: the original read the unit's class through
// address 0; the port refuses them (1).
TEST(warrior_bay_and_carrier_orders_without_a_unit) {
  World world;
  Pilot p, q;
  Unit there(q.w, 5, 5);
  GroundVehicle* g = ::new GroundVehicle;
  MoverArmorLocation locations[5] = {};
  g->objectClass = 3;
  g->canRefit = 1;
  g->armor = locations;
  locations[4].cur = 10.0f;
  EXPECT(p.w->orderGetFixed(1, g, 0) == 1);
  g->armor = nullptr;
  Mover::numMovers = 1;
  g->~GroundVehicle();
  ::operator delete(static_cast<void*>(g));
  EXPECT(p.w->orderGetFixed(1, there.m, 0) == 1);
  EXPECT(p.w->orderLoadIntoCarrier(1, there.m, 0) == 1);
  EXPECT(p.w->orderDeployElementals(1, 0) == 1);
  EXPECT(p.w->orderGetFixed(1, nullptr, 0) == 1);
}

// MC1-116. orderGetFixed to a repair vehicle (not a bay): it needs refit points above 0 (a NaN counts as none), and its
// +0x130 (the ECM tracker) decides which units it takes: a mech needs it set, a vehicle needs it not 1.
TEST(warrior_get_fixed_by_a_repair_vehicle) {
  World world;
  Pilot p;
  Unit unit(p.w, 4, 4);
  GroundVehicle* g = ::new GroundVehicle;
  g->objectClass = 3;
  g->canRefit = 1;
  MoverArmorLocation locations[5] = {};
  g->armor = locations;
  _SystemTracker* const fake = reinterpret_cast<_SystemTracker*>(uintptr_t(8));
  locations[4].cur = 10.0f;
  g->ecm = fake;
  unit.m->objectClass = 2;
  EXPECT(p.w->orderGetFixed(0, g, 0) == 0);
  unit.m->objectClass = 3;
  EXPECT(p.w->orderGetFixed(0, g, 0) == 0);
  g->ecm = nullptr;
  EXPECT(p.w->orderGetFixed(0, g, 0) == 0);
  unit.m->objectClass = 2;
  EXPECT(p.w->orderGetFixed(0, g, 0) == 1);
  g->ecm = fake;
  locations[4].cur = 0.0f;
  EXPECT(p.w->orderGetFixed(0, g, 0) == 1);
  locations[4].cur = std::numeric_limits<float>::quiet_NaN();
  EXPECT(p.w->orderGetFixed(0, g, 0) == 1);
  g->ecm = nullptr;
  g->armor = nullptr;
  Mover::numMovers = 1;
  g->~GroundVehicle();
  ::operator delete(static_cast<void*>(g));
}

// MC1-108. DoRefit on a unit with no pilot, no armor and no body: the original asked the pilot for its messages through
// address 0 and walked the lists' pointers; the port's says nothing and mends nothing.
TEST(warrior_do_refit_without_a_pilot_or_parts) {
  World world;
  Mover* m = ::new Mover;
  m->objectClass = 2;
  m->pilot = nullptr;
  m->localMoverId = 0;  // (the local player's: the done message and Betty are asked for)
  SoundSystem* const savedSound = soundSystem;
  soundSystem = nullptr;
  float used = 0.0f;
  const int32_t answer = DoRefit(m, 25.0f, used, 0);
  EXPECT(answer == 0 || answer == 1);
  const int32_t ammoOnly = DoRefit(m, 25.0f, used, 1);
  EXPECT(ammoOnly == 0 || ammoOnly == 1);
  EXPECT(m->needsRefit(0) == 0);
  soundSystem = savedSound;
  Mover::numMovers = 1;
  m->~Mover();
  ::operator delete(static_cast<void*>(m));
}

// MC1-108. The vehicles' refit slots with no armor block: the original read the fifth location through address 0.
TEST(warrior_vehicle_refit_points_without_armor) {
  World world;
  GroundVehicle* g = ::new GroundVehicle;
  g->canRefit = 1;
  EXPECT(g->getRefitPoints() == 0.0f);
  EXPECT(g->burnRefitPoints(5.0f) == 0);
  BattleMech* mech = ::new BattleMech;
  mech->captureable = 1;
  Team* const savedHome = homeTeam;
  homeTeam = nullptr;
  EXPECT(mech->isCaptureable() == 0);  // (no home team: no capture)
  homeTeam = savedHome;
  Mover::numMovers = 1;
  g->~GroundVehicle();
  ::operator delete(static_cast<void*>(g));
  mech->~BattleMech();
  ::operator delete(static_cast<void*>(mech));
}

// MC1-108. A capture by a ground vehicle whose file gives more seats than its array holds (the load asserts below 5):
// the original looped to the seats byte, past the array and the object; the port stops at 4.
TEST(warrior_capture_with_more_seats_than_the_array) {
  World world;
  Pilot p, q, r;
  GroundVehicle* g = ::new GroundVehicle;
  g->objectClass = 3;
  g->seats = 200;
  _ObjectPosition place{};
  place.row = 4, place.col = 4, place.cellRow = 1, place.cellCol = 1;
  g->objPosition = &place;
  g->position = g->lastValidPosition = World::at(4, 4);
  g->pilot = p.w;
  p.w->vehicle = g;
  BattleMech* mech = ::new BattleMech;
  _ObjectPosition there{};
  there.row = 4, there.col = 4, there.cellRow = 1, there.cellCol = 1;
  mech->objPosition = &there;
  mech->position = mech->lastValidPosition = World::at(4, 4);
  mech->captureable = 1;
  mech->pilot = q.w;
  Team home;
  Team* const savedHome = homeTeam;
  homeTeam = &home;
  ObjectQueueNode noMechs("none");  // (no mech to block the capture)
  ObjectQueueNode* const savedClan = clanMechList;
  ObjectQueueNode* const savedInner = innerSphereMechList;
  clanMechList = innerSphereMechList = &noMechs;
  TacticalOrder t;
  t.init();
  t.init(1, 0x15, 0);
  t.target = mech;
  t.field128 = 1;
  t.wayPoints[0] = World::at(4, 4);
  // (the seats past the array are the object's other fields and what follows it: nothing there is a pilot to give)
  (void)r;
  const int32_t answer = t.status(p.w);
  EXPECT(answer == 0 || answer == 1);
  EXPECT(mech->pilot == q.w);  // (no seat gave its pilot: the four are empty and none past them is read)
  t.destroy();
  clanMechList = savedClan, innerSphereMechList = savedInner;
  homeTeam = savedHome;
  g->pilot = nullptr, g->objPosition = nullptr;
  mech->pilot = nullptr, mech->objPosition = nullptr;
  Mover::numMovers = 1;
  g->~GroundVehicle();
  ::operator delete(static_cast<void*>(g));
  mech->~BattleMech();
  ::operator delete(static_cast<void*>(mech));
}

// MC1-108. The tactical map's salvage list when full: the original cut it back to 99 and took nothing.
TEST(warrior_salvage_list_full) {
  World world;
  TacticalMap* map = ::new TacticalMap;
  Mover* m = ::new Mover;
  m->objectClass = 3;
  map->numSalvage = 100;
  EXPECT(map->AddSalvage(m) == 0 && map->numSalvage == 99);
  map->numSalvage = MAX_SALVAGE + 7;
  EXPECT(map->AddSalvage(m) == 0 && map->numSalvage == 99);
  Mover::numMovers = 1;
  m->~Mover();
  ::operator delete(static_cast<void*>(m));
  ::operator delete(static_cast<void*>(map));
}

// MC1-108. The network game's hit queue when full (0x400): the original reported it and wrote past the queue, into the
// object's next fields; the port queues nothing and answers the count.
TEST(warrior_hit_queue_full) {
  World world;
  MultiPlayer* mp = ::new MultiPlayer;
  mp->numWeaponHitChunks = MAX_WEAPON_HIT_CHUNKS;
  for (uint32_t& w : mp->weaponHitChunks) w = 0xabcd1234u;
  WeaponHitChunk c;
  EXPECT(mp->addWeaponHitChunk(&c) == MAX_WEAPON_HIT_CHUNKS);
  EXPECT(mp->numWeaponHitChunks == MAX_WEAPON_HIT_CHUNKS);
  for (uint32_t w : mp->weaponHitChunks) EXPECT(w == 0xabcd1234u);
  ::operator delete(static_cast<void*>(mp));
}

// Part 2d (MC1-104). checkAlarms with a brain but no unit, and the handlers that look up a part id with no objectList:
// the original read the unit's class (checkAlarms), its part id (handleUnitMateDeath) and the list's lists
// (handleCollision, handleKilledTarget) through address 0. The port's: no class, no unit to match, nothing found.
TEST(warrior_alarms_without_a_unit_or_list) {
  World world;
  Pilot p;
  ObjectQueue* const savedList = objectList;
  objectList = nullptr;
  p.w->vehicle = nullptr;
  p.w->brain = 0x1234;  // (its functions none: never run)
  std::memset(p.w->alarmFns, 0, sizeof p.w->alarmFns);
  for (int32_t alarm : {3, 10, 12}) {
    p.w->alarms[alarm].triggerCount = 1;
    p.w->alarms[alarm].triggers[0] = alarm == 3 ? 0x300 : 0x1234;  // (from 0x1000 the list's lists are read)
  }
  CurObjectClass = 7;
  EXPECT(p.w->checkAlarms() == 0);
  EXPECT(CurObjectClass == 0 && CurObject == nullptr && CurWarrior == nullptr);
  for (int32_t alarm : {3, 10, 12}) EXPECT(p.w->alarms[alarm].triggerCount == 0);
  EXPECT(p.w->handleUnitMateDeath() == -1);  // (no mover 0x300)
  EXPECT(p.w->handleCollision() == 0);
  const float points = p.w->skillPoints[3];
  EXPECT(p.w->handleKilledTarget() == 0);
  EXPECT(p.w->skillPoints[3] == points);
  objectList = savedList;
}

namespace {
// A brain parameters file in the test's folder; its path.
std::string brainFile(const std::string& text) {
  const std::string dir = std::string(MCG_TEST_TMP) + "/warrior_bounds";
  std::filesystem::create_directories(dir);
  const std::string name = dir + "/brain.fit";
  File f;
  EXPECT(f.create(name.c_str()) == 0);
  f.writeString(text.c_str());
  f.close();
  return name;
}
// "l[n] Values=1,1,..." over lines of 100 values.
std::string longArray(int32_t n) {
  std::string s = "l[" + std::to_string(n) + "] Values=";
  for (int32_t i = 0; i < n; i++) s += (i % 100 == 99 || i == n - 1) ? "1\r\n" : "1,";
  return s;
}
}  // namespace

// loadBrainParameters with no brain, its cells past the pilot's plain data: the original's Fatal returned, it wrote
// each cell at +0x2c0 + Cell * 4 wherever that was (Cell 107 is +0x46c, the first pointer after the data; -151 is
// +0x64, the unit; and the far ones) and set the statics through address 0. The port's reports the Fatal, stores
// only the cells inside +0x068..+0x46c (here 106, the last word, and -150, the first) and sets no static.
TEST(warrior_brain_parameters_outside_the_pilot) {
  World world;
  Pilot p;
  p.w->brain = 0;
  std::string text = "FITini\r\n[Warrior3]\r\nl NumCells=6\r\nl NumStaticVars=1\r\n";
  const int32_t cells[6] = {106, -150, 107, -151, 2000000000, -2000000000};
  for (int32_t i = 0; i < 6; i++)
    text += "[Warrior3Cell" + std::to_string(i) + "]\r\nl Cell=" + std::to_string(cells[i]) +
            "\r\nl MemType=0\r\nl Value=" + std::to_string(0x51525354 + i) + "\r\n";
  text += "[Warrior3Static0]\r\nl type=0\r\nst Name=\"runs\"\r\nl Value=5\r\nFITend\r\n";
  FitIniFile fit;
  EXPECT(fit.open(brainFile(text).c_str()) == 0);
  const auto before = p.image();
  EXPECT(p.w->loadBrainParameters(&fit, 3) == 0);
  fit.close();
  EXPECT(reports.find("NULL brain") != std::string::npos);
  const auto after = p.image();
  const size_t last = reinterpret_cast<const uint8_t*>(&p.w->field468) - reinterpret_cast<const uint8_t*>(p.w);
  const size_t first = reinterpret_cast<const uint8_t*>(&p.w->alignment) - reinterpret_cast<const uint8_t*>(p.w);
  for (size_t at : changed(before, after)) EXPECT((at >= last && at < last + 4) || (at >= first && at < first + 4));
  uint32_t a, b;
  std::memcpy(&a, &p.w->field468, 4);
  std::memcpy(&b, &p.w->alignment, 4);
  EXPECT(a == 0x51525354 && b == 0x51525355);
}

// An array static whose NumValues is past the original's 1024-value stack array, or below 0 (taken unsigned), with a
// Values line as long: the original read the line's values on past its array. The port's reader takes at most
// 1024, so the line is too many for it (and the static isn't set).
TEST(warrior_brain_parameters_array_past_the_stack) {
  World world;
  Pilot p;
  p.w->brain = 0;
  for (const char* count : {"1100", "-3"}) {
    for (const char* kind : {"2", "3"}) {
      std::string array = longArray(1100);
      if (kind[0] == '3') array[0] = 'f';
      const std::string text = std::string("FITini\r\n[Warrior0]\r\nl NumCells=0\r\nl NumStaticVars=1\r\n") +
                               "[Warrior0Static0]\r\nl type=" + kind + "\r\nst Name=\"sa\"\r\nl NumValues=" + count +
                               "\r\n" + array + "FITend\r\n";
      FitIniFile fit;
      EXPECT(fit.open(brainFile(text).c_str()) == 0);
      EXPECT(p.w->loadBrainParameters(&fit, 0) == FIT_TOO_MANY);
      fit.close();
    }
  }
}

// An array static the brain has, with NumValues below 0: the original's reader took any line (the count unsigned)
// and its set copied with the count as 0xffffffff-odd words, over the brain's static data and on. The port doesn't
// set it; the statics after it are set as the original's.
TEST(warrior_brain_parameters_array_count_below_zero) {
  World world;
  Pilot p;
  const std::string dir = std::string(MCG_TEST_TMP) + "/warrior_bounds";
  const std::filesystem::path saved = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  if (FILE* f = std::fopen("brain.abl", "w")) {
    std::fputs("module Brain : integer;\nvar\n    static integer runs;\n    static integer[4] sa;\n"
               "    static real[2] sra;\ncode\n    runs = runs + 1;\nendmodule.\n", f);
    std::fclose(f);
  }
  ABLi_init(1023999, 511999, 307199, 20479, 51199, 200, 1000, nullptr, 0, 0, 0);
  char name[] = "brain.abl";
  int32_t errors = 0, lines = 0, files = 0;
  const int32_t handle = ABLi_preProcess(name, &errors, &lines, &files, 0);
  EXPECT(handle >= 0 && errors == 0);
  const AblAddr address = ABLModule::operator_new(sizeof(ABLModule));
  ABLModule* m = ABLModule::at(address);
  m->id = -1;
  m->name[0] = 0;
  m->handle = -1;
  m->staticData = 0;
  m->initCalled = 0;
  m->watchManager = m->breakPointManager = 0;
  m->trace = m->step = m->traceEntry = m->traceExit = 0;
  EXPECT(m->init(handle) == 0);
  p.w->brain = address;
  const std::string text =
      "FITini\r\n[Warrior0]\r\nl NumCells=0\r\nl NumStaticVars=3\r\n"
      "[Warrior0Static0]\r\nl type=2\r\nst Name=\"sa\"\r\nl NumValues=-1\r\nl[2] Values=9,8\r\n"
      "[Warrior0Static1]\r\nl type=3\r\nst Name=\"sra\"\r\nl NumValues=-5\r\nf[1] Values=1.5\r\n"
      "[Warrior0Static2]\r\nl type=0\r\nst Name=\"runs\"\r\nl Value=31\r\nFITend\r\n";
  auto slot = [&](const char* symbol) {
    char n[16];
    std::snprintf(n, sizeof n, "%s", symbol);
    const AblAddr id = m->findSymbol(n, 0, 0);
    EXPECT(id != 0);
    return ablGet32(m->staticData + static_cast<AblAddr>(sym(id)->defn.data.offset * 4));
  };
  const AblAddr sa = AblAddr(slot("sa")), sra = AblAddr(slot("sra"));
  std::vector<int32_t> before;
  for (int32_t i = 0; i < 4; i++) before.push_back(ablGet32(sa + 4 * i));
  for (int32_t i = 0; i < 2; i++) before.push_back(ablGet32(sra + 4 * i));
  FitIniFile fit;
  EXPECT(fit.open(brainFile(text).c_str()) == 0);
  EXPECT(p.w->loadBrainParameters(&fit, 0) == 0);
  fit.close();
  EXPECT(slot("runs") == 31);
  for (int32_t i = 0; i < 4; i++) EXPECT(ablGet32(sa + 4 * i) == before[i]);
  for (int32_t i = 0; i < 2; i++) EXPECT(ablGet32(sra + 4 * i) == before[4 + i]);
  EXPECT(reports.empty());
  p.w->brain = 0;
  NumOpenFiles = 0;
  ABLi_close();
  std::filesystem::current_path(saved);
}

// MC1-173. getGroup reads the commander's row of MultiPlayer's table (+0xc4, 12 each): the movers its bits name and
// its point; a commander past the 11 rows, or none, names none (the original reads past the table).
TEST(warrior_get_group_reads_the_commanders_row) {
  MultiPlayer* mp = ::new MultiPlayer;
  Mover* a = reinterpret_cast<Mover*>(0x1000);
  Mover* b = reinterpret_cast<Mover*>(0x2000);
  Mover* c = reinterpret_cast<Mover*>(0x3000);
  mp->commanders[2][1] = a, mp->commanders[2][5] = b, mp->commanders[2][7] = c;
  mp->commanders[0][1] = reinterpret_cast<Mover*>(0x9000);
  for (auto& r : mp->roster) r = reinterpret_cast<GameObject*>(0x7000);  // what a row -1 would read
  void* const saved = events.MPlayer;
  events.MPlayer = mp;
  TacticalOrder t;
  t.field12c = 1 << 1 | 1 << 5;
  t.field129 = 7;
  Mover* movers[12] = {};
  Mover* point = nullptr;
  EXPECT(t.getGroup(2, movers, &point, 0) == 2);
  EXPECT(movers[0] == a && movers[1] == b && point == c);
  EXPECT(t.getGroup(11, movers, &point, 0) == 2);
  EXPECT(movers[0] == nullptr && point == nullptr);
  EXPECT(t.getGroup(-1, movers, &point, 0) == 2);
  EXPECT(movers[1] == nullptr);
  events.MPlayer = saved;
  ::operator delete(static_cast<void*>(mp));
}

// MC1-152. removeQueuedTacOrder on the last pilot's places (TacOrderQueue's last 16) with all 16 queued: the
// original's moves run once per queued order, the last reading the place after them, past TacOrderQueue's end
// (0x6a276b). The port's stop at the end: 15 moved, the last place kept. executeTacOrderQueue then hands the next
// one to setPlayerTacOrder, queued: the queue isn't cleared.
TEST(warrior_remove_queued_order_at_the_queue_end) {
  World world;
  Pilot p;
  QueuedTacOrder* const q = TacOrderQueue + TAC_ORDER_QUEUE_LEN - PILOT_QUEUE_LEN;
  for (int32_t k = 0; k < PILOT_QUEUE_LEN; ++k) q[k] = QueuedTacOrder{uint32_t(100 + k), {float(k), 1.0f, 2.0f}, {0, 0}};
  p.w->queuedOrders = q;
  p.w->fieldd80[0] = PILOT_QUEUE_LEN;
  TacticalOrder order;
  order.init();
  EXPECT(p.w->removeQueuedTacOrder(&order) == 0);
  EXPECT(order.id == 100);
  EXPECT(order.getWayPoint(0).x == 0.0f && order.getWayPoint(0).y == 1.0f);
  EXPECT(p.w->fieldd80[0] == PILOT_QUEUE_LEN - 1);
  for (int32_t k = 0; k < PILOT_QUEUE_LEN - 1; ++k) EXPECT(q[k].orderId == uint32_t(101 + k));
  EXPECT(q[PILOT_QUEUE_LEN - 1].orderId == uint32_t(100 + PILOT_QUEUE_LEN - 1));
  order.destroy();

  for (int32_t k = 0; k < PILOT_QUEUE_LEN; ++k) q[k] = QueuedTacOrder{uint32_t(200 + k), {float(k), 3.0f, 4.0f}, {0, 0}};
  p.w->fieldd80[0] = PILOT_QUEUE_LEN;
  p.w->executeTacOrderQueue();
  EXPECT(p.w->fieldd7c == 1);
  EXPECT(p.w->tacOrder[1].id == 200 && p.w->field464 == 1 && p.w->fieldd74 == 1);
  EXPECT(p.w->fieldd80[0] == PILOT_QUEUE_LEN - 1);
  EXPECT(q[0].orderId == 201 && q[PILOT_QUEUE_LEN - 1].orderId == uint32_t(200 + PILOT_QUEUE_LEN - 1));
  p.w->queuedOrders = nullptr;
  for (int32_t k = 0; k < PILOT_QUEUE_LEN; ++k) q[k] = QueuedTacOrder{};
}

// MC1-203. addQueuedTacOrder with no queue, a full one, and a count past the queue's places (the original compared the
// count with 0x10 only, and wrote the place at the count: past the pilot's 16): nothing queued, answered 1 or 2. With
// room, the place at the count holds the order's id, first way point and pack words.
TEST(warrior_add_queued_order_to_a_missing_or_full_queue) {
  World world;
  Pilot p;
  std::vector<QueuedTacOrder> q(PILOT_QUEUE_LEN);  // (exactly the places: the sanitizer sees a write past them)
  TacticalOrder order;
  order.init();
  order.id = 55;
  order.setWayPoint(0, {1.0f, 2.0f, 3.0f});
  order.field130 = 7, order.field134 = 9;
  p.w->queuedOrders = nullptr;
  p.w->fieldd80[0] = 3;
  EXPECT(p.w->addQueuedTacOrder(order) == 1 && p.w->fieldd80[0] == 3);
  p.w->queuedOrders = q.data();
  for (uint8_t count : {uint8_t(PILOT_QUEUE_LEN), uint8_t(PILOT_QUEUE_LEN + 1), uint8_t(0x90), uint8_t(0xff)}) {
    p.w->fieldd80[0] = count;
    EXPECT(p.w->addQueuedTacOrder(order) == 2 && p.w->fieldd80[0] == count);
  }
  for (const QueuedTacOrder& place : q) EXPECT(place.orderId == 0);
  p.w->field464 = 1;  // (the player's order under way: the first one in is not carried out)
  p.w->fieldd80[0] = PILOT_QUEUE_LEN - 1;
  EXPECT(p.w->addQueuedTacOrder(order) == 0 && p.w->fieldd80[0] == PILOT_QUEUE_LEN);
  const QueuedTacOrder& last = q[PILOT_QUEUE_LEN - 1];
  EXPECT(last.orderId == 55 && last.firstWayPoint.x == 1.0f && last.firstWayPoint.y == 2.0f);
  EXPECT(last.packed[0] == 7 && last.packed[1] == 9);
  p.w->fieldd80[0] = 0;
  EXPECT(p.w->addQueuedTacOrder(order) == 0 && p.w->fieldd80[0] == 1 && q[0].orderId == 55);
  p.w->queuedOrders = nullptr;
  order.destroy();
}

// setPlayerTacOrder not queued, with no queue: the queue's count and flag cleared, no place in TacOrderQueue written
// (clearTacOrderQueue writes the pilot only).
TEST(warrior_set_player_order_without_a_queue) {
  World world;
  Pilot p;
  p.w->queuedOrders = nullptr;
  p.w->fieldd80[0] = 5;
  p.w->fieldd7c = 1;
  const QueuedTacOrder first = TacOrderQueue[0];
  TacticalOrder order;
  order.init();
  order.id = 77;
  p.w->setPlayerTacOrder(order, 0);
  EXPECT(p.w->tacOrder[1].id == 77 && p.w->field464 == 1 && p.w->fieldd74 == 0);
  EXPECT(p.w->fieldd80[0] == 0 && p.w->fieldd7c == 0);
  EXPECT(std::memcmp(&first, &TacOrderQueue[0], sizeof first) == 0);
  order.destroy();
}

// updateActions with no unit: the original read its isCaptured slot (0x6a7646) through address 0. The port's: not
// captured, the decision trees run: the combat tree's time moves on and it answers -1 (0x6a5054 called through 0),
// the movement tree stops before the unit (0x6a5d08 read through 0). (runBrain's: test_abl_pilots.cpp.)
TEST(warrior_actions_without_a_unit) {
  World world;
  Pilot p;
  p.w->vehicle = nullptr;
  const float now = events.scenarioTime;
  p.w->field3d4 = -1.0f;
  p.w->field3d8 = -1.0f;
  p.w->moveOrders.rerouteTime = -1.0f;
  p.w->moveOrders.yieldUntil = -1.0f;
  p.w->updateActions();
  EXPECT(p.w->field3d4 == float(double(CombatUpdateFrequency) + double(now)));
  EXPECT(p.w->field3d8 == -1.0f);
  EXPECT(p.w->combatDecisionTree() == -1);
  EXPECT(p.w->movementDecisionTree() == 1);
}

// MC1-152. A commander's mover by index read as the original reads the table, flat (0x6c6014): index 12 of commander
// 0 is commander 1's first. Past the last row, or before the first, none (the original reads MPlayer's next fields,
// or the roster).
TEST(warrior_commander_mover_past_a_row) {
  MultiPlayer* mp = ::new MultiPlayer;
  void* const saved = events.MPlayer;
  events.MPlayer = mp;
  auto* const a = reinterpret_cast<GameObject*>(uintptr_t(0x1000));
  auto* const b = reinterpret_cast<GameObject*>(uintptr_t(0x2000));
  mp->commanders[1][0] = a;
  mp->commanderSlot(NUM_NET_COMMANDERS * 12 - 1) = b;
  mp->roster[23] = b;
  EXPECT(networkCommanderMover(0, 12) == a && networkCommanderMover(1, 0) == a);
  EXPECT(networkCommanderMover(NUM_NET_COMMANDERS - 1, 11) == b && mp->turretRoster[59] == reinterpret_cast<Turret*>(b));
  EXPECT(networkCommanderMover(NUM_NET_COMMANDERS - 1, 12) == nullptr);
  EXPECT(networkCommanderMover(0, -1) == nullptr);
  events.MPlayer = saved;
  ::operator delete(static_cast<void*>(mp));
}

// MC1-153. calcWeaponsStatus with no unit: the original asked the unit through address 0 (0x6a4d73). The port
// answers -1 and writes nothing.
TEST(warrior_weapons_status_without_a_unit) {
  World world;
  Pilot p;
  p.w->vehicle = nullptr;
  vector_3d at = World::at(5, 5);
  const auto before = p.image();
  EXPECT(p.w->calcWeaponsStatus(nullptr, reinterpret_cast<int32_t*>(p.w->field3dc), &at) == -1);
  EXPECT(changed(before, p.image()).empty());
}

// MC1-153. A unit of 40 weapons: one status cell each from +0x3dc, the 32 of field3dc, then field45c and the three
// order flags (the pilot's own, kept as the original writes them), then past +0x46c into tacOrder[0], which the
// port leaves (the original wrote on through the pilot's orders).
TEST(warrior_weapons_status_past_the_cells) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 5);
  MasterComponent* const savedList = MasterComponentList;
  const int32_t savedCount = NumMasterComponents;
  MasterComponentList = new MasterComponent[1]();
  NumMasterComponents = 1;
  MasterComponentList[0].weapon.range[3] = 500.0f;
  constexpr int32_t n = 40;
  static MoverInventoryItem items[n];
  for (MoverInventoryItem& item : items) item = MoverInventoryItem{}, item.broken = 1;
  u.m->inventory = items;
  u.m->numOther = 0, u.m->numWeapons = n, u.m->numAmmos = 0;
  u.m->longRangeWeapon = 0;
  const auto before = p.image();
  EXPECT(p.w->calcWeaponsStatus(nullptr, reinterpret_cast<int32_t*>(p.w->field3dc), &u.m->position) == 0);
  const size_t cells = size_t(reinterpret_cast<uint8_t*>(p.w->field3dc) - reinterpret_cast<uint8_t*>(p.w));
  const auto diff = changed(before, p.image());
  EXPECT(!diff.empty() && within(diff, cells, cells + 36 * 4));
  int32_t cell[32];
  std::memcpy(cell, p.w->field3dc, sizeof cell);
  EXPECT(std::all_of(cell, cell + 32, [](int32_t c) { return c == -1; }));
  EXPECT(p.w->field45c == -1 && p.w->field460 == -1 && p.w->field464 == -1 && p.w->field468 == -1);
  u.m->inventory = nullptr;
  delete[] MasterComponentList;
  MasterComponentList = savedList, NumMasterComponents = savedCount;
}

// MC1-153. A weapon's ammo level with no ammo totals: the original read the totals near address 0 (0x68b812).
// The port reads none: 0 over 0.
TEST(warrior_ammo_level_without_totals) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 5);
  MoverInventoryItem item{};
  u.m->inventory = &item;
  u.m->numOther = 0, u.m->numWeapons = 1, u.m->numAmmos = 0;
  u.m->ammoTypeTotals = nullptr;
  EXPECT(std::isnan(u.m->getWeaponAmmoLevel(0)));
  u.m->inventory = nullptr;
}

// MC1-153. mainDecisionTree taking an order on with no move paths, and a path request waiting with no path manager:
// the original emptied the paths through address 0 (0x6a7f7b, 0x6a7f95) and took the request off the manager's
// queue there (0x6bd203). The port skips each (the request stays) and takes the order on.
TEST(warrior_decide_without_paths) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 5);
  static _PathQueueRec request;
  p.w->queuedRequest = &request;
  p.w->moveOrders.movePath[0] = p.w->moveOrders.movePath[1] = nullptr;
  p.w->tacOrder[0].init();
  p.w->tacOrder[0].init(1, 0xa, 0);
  p.w->field460 = 1;
  p.w->field1e3c[0] = 0;
  EXPECT(PathManager == nullptr);
  EXPECT(p.w->mainDecisionTree() == 0);
  EXPECT(p.w->curTacOrder.code == 0xa && p.w->field460 == 0 && p.w->field124 == -1.0f);
  EXPECT(p.w->moveOrders.movePath[0] == nullptr && p.w->moveOrders.movePath[1] == nullptr);
  EXPECT(p.w->queuedRequest == &request);
  p.w->queuedRequest = nullptr;
}

// MC1-193. triggerAlarm with a count past 10 (only a count of exactly 10 stops the original, 0x6a72db; a higher one
// wrote its cause past the record, into the next alarm's or the pilot's queue). The port's stops at 10 or more.
TEST(warrior_alarm_past_ten) {
  World world;
  Pilot p;
  p.w->alarms[3].triggerCount = 11;
  const auto before = p.image();
  EXPECT(p.w->triggerAlarm(3, 0x1234) == -1);
  EXPECT(changed(before, p.image()).empty());
  p.w->alarms[3].triggerCount = 10;
  EXPECT(p.w->triggerAlarm(3, 0x1234) == -1 && p.w->alarms[3].triggerCount == 10);
  p.w->alarms[3].triggerCount = 9;
  EXPECT(p.w->triggerAlarm(3, 0x1234) == 0 && p.w->alarms[3].triggerCount == 10);
  EXPECT(p.w->alarms[3].triggers[9] == 0x1234);
}

namespace {
// A unit whose fireWeapon (+0x328) says which weapons it was asked to fire.
struct FiringUnit : Mover {
  std::vector<int32_t> fired;
  int32_t fireWeapon(GameObject*, float, int32_t weapon, int32_t, int32_t, vector_3d*) override {
    fired.push_back(weapon);
    return 1;
  }
};
}  // namespace

// MC1-193. A unit of 40 weapons on an attack at a point, every cell saying fire: the 36 cells from +0x3dc to +0x46b
// are the pilot's own (field3dc, field45c and the three order flags); the original read the last 4 from
// tacOrder[0] (+0x46c on), whose bytes here say fire too. The port's read 0 there: 36 fired.
TEST(warrior_combat_cells_past_the_pilots) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 5);
  FiringUnit* const f = ::new FiringUnit;
  f->objPosition = &u.place;
  f->position = f->lastValidPosition = u.m->position;
  f->objectClass = 2;
  f->pilot = p.w;
  p.w->vehicle = f;
  constexpr int32_t n = 40;
  static MoverInventoryItem items[n];
  for (MoverInventoryItem& item : items) item = MoverInventoryItem{};
  f->inventory = items;
  f->numOther = 0, f->numWeapons = n, f->numAmmos = 0;
  uint8_t* const base = reinterpret_cast<uint8_t*>(&p.w->alignment) - 0x068;
  const int32_t fire[n] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                           1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
  std::memcpy(base + 0x3dc, fire, sizeof fire);
  p.w->curTacOrder.code = 0x11;
  p.w->curTacOrder.fieldf8 = 1;
  p.w->curTacOrder.field104 = -1;
  p.w->field1e58 = 1;
  EXPECT(p.w->combatDecisionTree() == 0);
  EXPECT(f->fired.size() == 36 && f->fired.front() == 0 && f->fired.back() == 35);
  p.w->tacOrder[0].init();
  p.w->vehicle = u.m;
  f->inventory = nullptr, f->pilot = nullptr, f->objPosition = nullptr;
  Mover::numMovers = 1;
  f->~FiringUnit();
  ::operator delete(static_cast<void*>(f));
}

// MC1-193. movementDecisionTree's attack on a point with a ram (attack kind 2): the original read the target's part
// id through 0 (0x6a6060). The port's goes on as a plain attack: the pursue flag off, it stands (+0x1dbc 5).
TEST(warrior_move_ram_at_a_point) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 5);
  events.scenarioTime = 10.0f;
  p.w->moveOrders.rerouteTime = p.w->moveOrders.yieldUntil = -1.0f;
  p.w->field3d8 = 0.0f;
  p.w->moveOrders.goalKind = -1;
  p.w->curTacOrder.code = 0x11;
  p.w->curTacOrder.attackKind = 2;
  p.w->attackOrders.pursue = 0;
  p.w->moveOrders.moveModeGoal = 1;
  EXPECT(p.w->movementDecisionTree() == 1);
  EXPECT(p.w->moveOrders.moveModeGoal == 5);
}

// MC1-193. movementDecisionTree with no move paths: the original read their step counts through 0 (0x6a5f0b the
// next path on a long route, 0x6a61ed when its weapons hold it, 0x6a6341 with a place to go). The port's: no next
// path asks for none, no path has no steps.
TEST(warrior_move_without_paths) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 5);
  static _PathQueueRec request;
  events.scenarioTime = 10.0f;
  p.w->moveOrders.movePath[0] = p.w->moveOrders.movePath[1] = nullptr;
  p.w->moveOrders.rerouteTime = p.w->moveOrders.yieldUntil = p.w->moveOrders.waitUntil = -1.0f;
  p.w->moveOrders.routeKind = 2, p.w->moveOrders.numRouteSteps = 3, p.w->moveOrders.routeStep = 0;
  p.w->queuedRequest = &request;
  // An attack at its own spot, in range (fire range 0), one weapon unlocked: it holds, with no path.
  p.w->field3d8 = 0.0f;
  p.w->moveOrders.goalKind = -1;
  p.w->curTacOrder.code = 0x11;
  p.w->curTacOrder.attackRange = -3;
  p.w->attackOrders.targetPoint = u.m->position;
  p.w->attackOrders.pursue = 1;
  static MoverInventoryItem item;
  u.m->inventory = &item;
  u.m->numOther = 0, u.m->numWeapons = 1, u.m->numAmmos = 0;
  const int32_t unlocked = -4;
  std::memcpy(p.w->field3dc, &unlocked, 4);
  p.w->field45c = 0;
  p.w->moveOrders.field1dc0 = 0;
  EXPECT(p.w->movementDecisionTree() == 1);
  EXPECT(p.w->moveOrders.moveModeGoal == 5);
  // A place to go, a request waiting.
  p.w->field3d8 = 0.0f;
  p.w->curTacOrder.code = 2;
  p.w->moveOrders.goalKind = 0;
  p.w->moveOrders.moveModeGoal = 1;
  EXPECT(p.w->movementDecisionTree() == 1);
  EXPECT(p.w->queuedRequest == &request && p.w->moveOrders.moveModeGoal == 1);
  p.w->queuedRequest = nullptr;
  u.m->inventory = nullptr;
}

// MC1-193. An elemental that can't jump whose path crosses a closed gate, with no path manager: the original took its
// request off the manager's queue through address 0 (0x6a5dc4). The port's skips that (the request stays) and stops
// as the original: paths emptied, moving again.
TEST(warrior_move_gate_without_a_manager) {
  World world;
  Pilot p;
  Unit u(p.w, 5, 5);
  Elemental* const e = ::new Elemental;
  e->objPosition = &u.place;
  e->position = e->lastValidPosition = u.m->position;
  e->objectClass = 4;
  e->typeCanJump = 0;
  e->pilot = p.w;
  p.w->vehicle = e;
  static _PathQueueRec request;
  p.w->queuedRequest = &request;
  events.scenarioTime = 10.0f;
  p.w->moveOrders.rerouteTime = p.w->moveOrders.yieldUntil = -1.0f;
  p.w->field3d8 = 1e9f;
  MovePath* const path = p.paths[0];
  path->numSteps = path->numStepsWhenNotPaused = 2;
  path->curStep = 0;
  path->stepList[0] = PathStep{5, 2, 1, 1, 42.0f, World::at(5, 2), 2, {}};
  path->stepList[1] = PathStep{5, 3, 1, 1, 0.0f, World::at(5, 3), 2, {}};
  world.map->map[5 * World::N + 3].word1 = 68;  // OverlayIsClosedGate[68]
  EXPECT(PathManager == nullptr);
  EXPECT(p.w->movementDecisionTree() == 1);
  EXPECT(path->numSteps == 0 && p.w->moveOrders.moveMode == 1 && p.w->moveOrders.rerouteTime == -1.0f);
  EXPECT(p.w->queuedRequest == &request);
  p.w->queuedRequest = nullptr;
  p.w->vehicle = u.m;
  e->pilot = nullptr, e->objPosition = nullptr;
  Mover::numMovers = 1;
  e->~Elemental();
  ::operator delete(static_cast<void*>(e));
}
