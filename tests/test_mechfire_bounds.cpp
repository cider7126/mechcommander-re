// The BattleMechs' weapon fire (docs/mechs.md "Weapon fire"): where the original reads or writes through address 0
// or past its memory, the port's guards (FIX (A), docs/fixes.md), which the differential test keeps clear of. Each
// runs a case the original would take out of bounds; under the address sanitizer, a read or write past our memory
// fails the run.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "Object/bullet.h"
#include "Object/cmponent.h"
#include "Object/elemntl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "Terrain/terrain.h"
#include "abl/ablgen.h"
#include "ai/move.h"
#include "check.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"
#include "sprite/mactor.h"

namespace {

std::string asserts;  // the Asserts' and Fatals' texts (each answered "ignore")

// The heaps, a parts table of 0x40 parts, a home team, and every other global the shots reach set to none.
struct World {
  UserHeap cache, sys;
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;
  MasterComponent* savedComponents = MasterComponentList;
  int32_t savedNumComponents = NumMasterComponents;
  int32_t savedNumMovers = Mover::numMovers;
  ScenarioMap* savedMap = GameMap;
  Terrain* savedLand = land;
  Team* savedHome = homeTeam;
  Team* home = ::new Team;
  Scenario* savedScenario = events.scenario;
  ObjectQueueNode *savedWeapons = weaponList, *savedClan = clanMechList, *savedInner = innerSphereMechList;
  ObjectTypeManager* savedTypes = objectTypeManager;
  GameObject* (*savedCreate)(ObjectType*) = objectTypeHooks.createInstance;
  float savedTime = events.scenarioTime;
  float savedRank[4][5];
  AssertHooks savedAsserts = assertHooks;
  std::string dir;

  World() {
    asserts.clear();
    dir = std::string(MCG_TEST_TMP) + "/mechfire_bounds";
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
    assertHooks.showDialog = [](const char*, uint32_t) {
      asserts += std::string(assertState.exceptionText ? assertState.exceptionText : "") + "\n";
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    EXPECT(cache.init(0x40000, "mechfire objects") == 0);
    EXPECT(sys.init(0x40000, "mechfire system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    MasterComponentList = new MasterComponent[0x40]();
    NumMasterComponents = 0x40;
    Mover::numMovers = 1;
    home->alignment = 1;
    GameMap = nullptr, land = nullptr, homeTeam = home, events.scenario = nullptr;
    weaponList = clanMechList = innerSphereMechList = nullptr;
    objectTypeManager = nullptr, objectTypeHooks.createInstance = nullptr;
    events.scenarioTime = 10.0f;
    std::memcpy(savedRank, RankVersusChassisCombatModifier, sizeof savedRank);
  }
  ~World() {
    objectCache = savedCache, systemHeap = savedSystem;
    delete[] MasterComponentList;
    MasterComponentList = savedComponents, NumMasterComponents = savedNumComponents;
    Mover::numMovers = savedNumMovers;
    GameMap = savedMap, land = savedLand, homeTeam = savedHome, events.scenario = savedScenario;
    delete home;
    weaponList = savedWeapons, clanMechList = savedClan, innerSphereMechList = savedInner;
    objectTypeManager = savedTypes, objectTypeHooks.createInstance = savedCreate;
    events.scenarioTime = savedTime;
    std::memcpy(RankVersusChassisCombatModifier, savedRank, sizeof savedRank);
    assertHooks = savedAsserts;
    cache.destroy();
    sys.destroy();
  }
};

// A mech that sees and has a line of fire to anything (the sight and the map's line of fire are the movers' tests').
struct Seeing : BattleMech {
  int32_t lineOfSight(GameObject*) override { return 1; }
  int32_t lineOfSight(vector_3d) override { return 1; }
  int32_t lineOfFire(GameObject*) override { return 1; }
  int32_t lineOfFire(vector_3d) override { return 1; }
};

// A MechActor with no type, in our own memory (its destroy needs a type: never run), standing (gesture 1, state 1).
MechActor* standingActor() {
  alignas(MechActor) static uint8_t room[sizeof(MechActor)];
  auto* actor = ::new (room) MechActor;
  actor->gesture = 1;
  return actor;
}

template <class M = BattleMech>
M* newMech(BattleMechType* type) {
  auto* m = ::new M;
  m->objectType = type;
  m->BattleMech::init();
  return m;
}
void deleteMech(BattleMech* m) {
  Mover::numMovers = 1;
  m->control = nullptr;
  m->appearance = nullptr;
  m->pilot = nullptr;
  m->group = nullptr;
  m->potentialContact = nullptr;
  m->team = nullptr;
  m->statusWindow = nullptr;
  m->body = nullptr, m->armor = nullptr, m->inventory = nullptr, m->ammoTypeTotals = nullptr;
  m->~BattleMech();
  ::operator delete(static_cast<void*>(m));
}
MechWarrior* newPilot(BattleMech* m, int8_t gunnery) {
  auto* pilot = ::new MechWarrior;
  pilot->init();
  pilot->vehicle = m;
  pilot->skills[3] = gunnery;
  m->pilot = pilot;
  return pilot;
}
void deletePilot(MechWarrior* pilot) {
  pilot->~MechWarrior();
  ::operator delete(static_cast<void*>(pilot));
}

// One weapon (part 2: an energy weapon of the form given, its effect number given) and its item.
struct Armed {
  MoverInventoryItem items[1] = {};
  explicit Armed(BattleMech* m, int32_t form, uint8_t effect) {
    m->inventory = items;
    m->numOther = 0, m->numWeapons = 1, m->numAmmos = 0;
    items[0].masterId = 2;
    MasterComponent& part = MasterComponentList[2];
    part.form = form;
    part.weapon.damage = 3.0f;
    part.weapon.numMissiles = 4;
    part.weapon.field = effect;
    for (float& r : part.weapon.range) r = 10000.0f;
    part.weapon.range[0] = -1.0f;
  }
};

// createObject making a Bullet for each weapon effect's type (the manager in our own memory: its destroy deletes the
// object heap, never run).
struct Effects {
  Bullet made[8];
  int32_t next = 0;
  static Effects* self;
  Effects() {
    alignas(ObjectTypeManager) static uint8_t room[sizeof(ObjectTypeManager)];
    static ObjectTypeManager* types = nullptr;
    if (types == nullptr) {
      types = ::new (room) ObjectTypeManager;
      for (uint32_t number : weaponFXTable) {
        if (number == 0xffffffffu || types->find(int32_t(number)) != nullptr) continue;
        auto* type = ::new ObjectType;
        type->objTypeNum = int32_t(number);
        types->add(type);
      }
    }
    self = this;
    objectTypeManager = types;
    objectTypeHooks.createInstance = [](ObjectType*) -> GameObject* {
      return self->next < 8 ? &self->made[self->next++] : nullptr;
    };
  }
};
Effects* Effects::self = nullptr;

}  // namespace

// isWeaponReady with no inventory, or an index outside it (the original reads there): not ready. fireWeapon answers 3.
TEST(mechfire_weapon_ready_outside_the_inventory) {
  World world;
  BattleMechType type;
  BattleMech* m = newMech(&type);
  EXPECT(m->inventory == nullptr && m->isWeaponReady(0) == 0);
  Armed armed(m, 7, 0);
  EXPECT(m->isWeaponReady(0) == 1);
  EXPECT(m->isWeaponReady(1) == 0 && m->isWeaponReady(-1) == 0 && m->isWeaponReady(0x7fffffff) == 0);
  armed.items[0].readyTime = std::nanf("");
  EXPECT(m->isWeaponReady(0) == 1);
  m->appearance = standingActor();
  EXPECT(m->getBodyState() == 1);
  EXPECT(m->fireWeapon(nullptr, 0.0f, 5, 0, -1, nullptr) == 3);
  deleteMech(m);
}

// calcAttackChance with a pilot's rank and the mech's class past RankVersusChassisCombatModifier (the original reads
// the data after it): nothing added, the chance a rank and class whose entry is 0 have.
TEST(mechfire_rank_and_class_past_the_table) {
  World world;
  BattleMechType type;
  BattleMech* m = newMech(&type);
  Armed armed(m, 7, 0);
  MechWarrior* pilot = newPilot(m, 80);
  homeTeam = nullptr;  // (no difficulty: the gunnery as it is)
  vector_3d point{30.0f, 0.0f, 0.0f};
  int32_t rangeClass = 0;
  RankVersusChassisCombatModifier[0][0] = 0.0f;
  pilot->rank = 0, m->mechClass = 0;
  const double plain = m->attackChanceExact(nullptr, -1, 0, 0.0f, &rangeClass, &point);
  EXPECT(plain > 0.0);
  for (int8_t rank : {4, 9, 127, -1, -128}) {
    for (uint8_t cls : {0, 4, 5, 0x7f, 0x80, 0xff}) {
      pilot->rank = rank, m->mechClass = cls;
      const int32_t index = int32_t(rank) * 5 + int32_t(int8_t(cls));
      if (index >= 0 && index < 20) continue;
      EXPECT(m->attackChanceExact(nullptr, -1, 0, 0.0f, &rangeClass, &point) == plain);
    }
  }
  EXPECT(m->attackChanceExact(nullptr, -1, 1, 0.0f, &rangeClass, &point) == -1000.0);
  m->pilot = nullptr;
  deletePilot(pilot);
  deleteMech(m);
}

// calcHitLocation with an attack source past MechHitSectionTable's 5 (the original reads the data after it): section
// 0; source 3 with no actor: the side as it is. Each answer is a location, 0 to 10.
TEST(mechfire_hit_source_past_the_table_and_no_actor) {
  World world;
  BattleMechType type;
  BattleMech* m = newMech(&type);
  BattleMech* other = newMech(&type);
  other->position = {50.0f, 20.0f, 0.0f};
  for (int32_t source : {-1, 5, 6, 0x7fffffff, int32_t(0x80000000), 3}) {
    for (GameObject* attacker : {static_cast<GameObject*>(nullptr), static_cast<GameObject*>(other)}) {
      for (int k = 0; k < 20; k++) {
        const int32_t location = m->calcHitLocation(attacker, 0, source, 0);
        EXPECT(location >= 0 && location <= 10);
      }
    }
  }
  deleteMech(other);
  deleteMech(m);
}

// A hit location past a mech's 8 body locations (calcHitLocation answers up to 10; the original reads the hot spot
// past the body block): hot spot 0.
TEST(mechfire_hit_location_past_the_body) {
  World world;
  BattleMechType type;
  BattleMech* m = newMech(&type);
  EXPECT(m->numBodyLocations == 8);
  for (int32_t i = 0; i < 8; i++) m->body[i].field10 = uint8_t(i + 1);
  EXPECT(bodyPartOf(m, 7) == 8);
  for (int32_t location : {8, 9, 10, -1, -2}) EXPECT(bodyPartOf(m, location) == 0);
  deleteMech(m);
}

// fireWeapon with no pilot, a target with no pilot, and no weapon list, mech lists, scenario, land or map (the
// original reads and writes through address 0 for each): shots made and missed, the mine with no map set off by
// none.
TEST(mechfire_fire_with_nothing_around) {
  World world;
  BattleMechType type;
  auto* m = newMech<Seeing>(&type);
  auto* target = newMech<Seeing>(&type);
  m->appearance = standingActor();
  target->position = {40.0f, 0.0f, 0.0f};
  m->setAlignment(1);
  target->setAlignment(-1);
  vector_3d point{20.0f, 5.0f, 0.0f};
  for (int32_t form : {7, 9}) {
    Armed armed(m, form, 0);
    for (uint8_t effect : {uint8_t(0), uint8_t(99)}) {  // (an effect, and none: the mine at the point)
      MasterComponentList[2].weapon.field = effect;
      Effects effects;
      for (int32_t gunnery : {-1, 0, 120}) {  // (no pilot: always a miss; 120: always a hit)
        MechWarrior* pilot = gunnery >= 0 ? newPilot(m, int8_t(gunnery)) : nullptr;
        armed.items[0].readyTime = 0.0f;
        EXPECT(m->fireWeapon(target, 0.0f, 0, 0, -1, nullptr) == 0);
        armed.items[0].readyTime = 0.0f;
        EXPECT(m->fireWeapon(target, 0.0f, 0, 0, -1, &point) == 0);
        armed.items[0].readyTime = 0.0f;
        EXPECT(m->fireWeapon(nullptr, 0.0f, 0, 0, -1, &point) == 0);
        m->pilot = nullptr;
        if (pilot != nullptr) deletePilot(pilot);
      }
    }
    m->inventory = nullptr;
  }
  deleteMech(target);
  deleteMech(m);
}

// handleWeaponFire with no pilot, a target with no pilot, no weapon list or map, anti-missile shots with no target
// and a hit with neither target nor point (the original reads and writes through address 0): nothing done there.
TEST(mechfire_handled_with_nothing_around) {
  World world;
  BattleMechType type;
  BattleMech* m = newMech(&type);
  BattleMech* target = newMech(&type);
  vector_3d point{20.0f, 5.0f, 0.0f};
  for (int32_t form : {7, 9}) {
    Armed armed(m, form, 0);
    for (uint8_t effect : {uint8_t(0), uint8_t(99)}) {
      MasterComponentList[2].weapon.field = effect;
      Effects effects;
      EXPECT(m->handleWeaponFire(0, nullptr, &point, 1, 0.0f, 4, 3, 2, -1) == 0);
      EXPECT(m->handleWeaponFire(0, nullptr, nullptr, 1, 0.0f, 4, 3, 2, -1) == 0);
      EXPECT(m->handleWeaponFire(0, target, nullptr, 1, 0.0f, 4, 3, 0, 9) == 0);
      EXPECT(m->handleWeaponFire(0, nullptr, &point, 0, 0.0f, 4, 0, 0, -1) == 0);
    }
    m->inventory = nullptr;
  }
  EXPECT(asserts.find("Bad Hit Location") == std::string::npos);
  deleteMech(target);
  deleteMech(m);
}

// A streak's network miss (the original's Assert, after DebugWeaponFireChunk): reported, and the shot still used.
TEST(mechfire_handled_streak_miss_reports) {
  World world;
  BattleMechType type;
  BattleMech* m = newMech(&type);
  Armed armed(m, 7, 99);
  MasterComponentList[2].weapon.flags = 1;
  CurMoverWeaponFireChunk.init();  // (the chunk the network handed over: 0x682158 unpacks it)
  vector_3d point{20.0f, 5.0f, 0.0f};
  EXPECT(m->handleWeaponFire(0, nullptr, &point, 0, 0.0f, 0, 0, 0, -1) == 0);
  EXPECT(asserts.find("streaks shouldn't miss") != std::string::npos);
  EXPECT(armed.items[0].readyTime > 0.0f);
  m->inventory = nullptr;
  deleteMech(m);
}

// A fire chunk at a map cell dumped with no map (DebugWeaponFireChunk): the original reads GameMap through null; the
// port's ground is 0.
TEST(mechfire_chunk_dump_cell_with_no_map) {
  World world;
  ScenarioMap* const savedMap = GameMap;
  const WeaponChunkHooks savedHooks = weaponChunkHooks;
  GameMap = nullptr;
  weaponChunkHooks.writeDebugFile = nullptr;
  WeaponFireChunk c;
  c.init();
  c.targetType = 3;
  c.targetCellRC[0] = 5, c.targetCellRC[1] = 6;
  DebugWeaponFireChunk(&c, nullptr, nullptr);
  const std::string text = ChunkDebugMsg;
  const size_t at = text.find("target point = (");
  const size_t end = text.find(")\n", at);
  EXPECT(at != std::string::npos && end != std::string::npos);
  if (at != std::string::npos && end != std::string::npos) EXPECT(text.compare(end - 10, 10, ", 0.000000") == 0);
  weaponChunkHooks = savedHooks;
  GameMap = savedMap;
}

// A target standing off the map, past the map's memory (tile row -1): the line of fire to it saves and sets no tile's
// bits (the original read and wrote the word before its cells), and its tiles are as they were.
TEST(mechfire_line_of_fire_to_a_target_off_the_map) {
  World world;
  constexpr int32_t side = 40;
  int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  float mpv = Terrain::metersPerVertex, mbs = Terrain::metersBlockSide, one = Terrain::OneOvermetersPerVertex;
  float vertices = VerticesMapSideDivTwo, meters = MetersMapSideDivTwo;
  Terrain::verticesBlockSide = 20, Terrain::blocksMapSide = 2, Terrain::metersPerVertex = 128.0f;
  Terrain::metersBlockSide = 20 * 128.0f, Terrain::OneOvermetersPerVertex = 1.0f / 128.0f;
  auto* map = new ScenarioMap;
  map->init(side, side);
  VerticesMapSideDivTwo = float(side / 2), MetersMapSideDivTwo = float(side / 2) * 128.0f;
  MapTile* const cells = map->map;
  std::vector<MapTile> tiles(side * side, MapTile{0, 0});
  map->map = tiles.data();
  GameMap = map;
  BattleMechType type;
  BattleMech* m = newMech(&type);
  BattleMech* target = newMech(&type);
  m->position = {0.0f, 0.0f, 0.0f};
  for (vector_3d at : {vector_3d{0.0f, 2600.0f, 0.0f}, vector_3d{-2600.0f, 2600.0f, 0.0f}, vector_3d{0.0f, -1.0e7f, 0.0f}}) {
    int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
    map->worldToMapPos(at, row, col, cellRow, cellCol);
    EXPECT(int64_t(row) * side + col < 0 || int64_t(row) * side + col >= int64_t(side) * side);
    target->position = at;
    target->clearLineOfFire();
    target->restoreLineOfFire();
    EXPECT(m->Mover::lineOfFire(static_cast<GameObject*>(target)) == 0);
  }
  for (const MapTile& t : tiles) EXPECT(t.word0 == 0 && t.word1 == 0);
  deleteMech(target);
  deleteMech(m);
  map->map = cells;
  map->destroy();
  delete map;
  Terrain::verticesBlockSide = vbs, Terrain::blocksMapSide = bms;
  Terrain::metersPerVertex = mpv, Terrain::metersBlockSide = mbs, Terrain::OneOvermetersPerVertex = one;
  VerticesMapSideDivTwo = vertices, MetersMapSideDivTwo = meters;
}
