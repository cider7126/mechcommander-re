// Turrets (docs/turrets.md, MC1-184): where the original reads or writes past the map's cells, calls through address 0
// (no appearance, camera, palette or home team, no list of appearance types) or reads a target it hasn't, the port's
// guards (FIX (A), docs/fixes.md). Each runs a case the original would take out of bounds; under the address
// sanitizer, a read or write past our memory fails the run.
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <new>
#include <string>
#include <vector>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Engine/bitflag.h"
#include "Engine/ceglist.h"
#include "Lib/Heap.h"
#include "Lib/writefolder.h"
#include "Object/gameobj.h"
#include "Object/objblck.h"
#include "Object/smoke.h"
#include "Object/smokmgr.h"
#include "Object/team.h"
#include "Object/turret.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "check.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "main.h"
#include "network/multplyr.h"

namespace {

constexpr int32_t kSide = 40;  // the map's vertices a side: 2 blocks of 20

std::string asserts;  // the Asserts' and Fatals' texts (each answered "ignore")

// A world with the heaps and a map whose cells are our own: no sound system, camera, palette, draw list, terrain,
// home team or appearance types until a test sets one.
struct World {
  UserHeap cache, sys;
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;
  ScenarioMap* savedMap = GameMap;
  Terrain* savedLand = land;
  SoundSystem* savedSound = soundSystem;
  ElementBuffer* savedElements = ElementList;
  Camera* savedEye = eye;
  Team* savedHome = homeTeam;
  AppearanceTypeList* savedTypes = appearanceTypeList;
  void* savedPlayer = events.MPlayer;
  ByteFlag* savedVisible = Terrain::terrainVisibleBits;
  ByteFlag* savedClanVisible = Terrain::ClanVisibleBits;
  AssertHooks savedAsserts = assertHooks;
  int32_t savedExtents = drawExtents, savedTurn = events.turn;
  int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  float mpv = Terrain::metersPerVertex, mbs = Terrain::metersBlockSide, mpe = Terrain::metersPerElevLevel;
  ScenarioMap* map = nullptr;
  MapTile* mapCells = nullptr;  // (ScenarioMap::init's, put back for its destroy)
  std::vector<MapTile> tiles = std::vector<MapTile>(kSide * kSide, MapTile{0, 0});
  std::vector<GameObject*> objects;

  World() {
    asserts.clear();
    const std::string dir = std::string(MCG_TEST_TMP) + "/turrets_bounds";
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
    EXPECT(cache.init(0x40000, "turrets objects") == 0);
    EXPECT(sys.init(0x40000, "turrets system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    land = nullptr, soundSystem = nullptr, ElementList = nullptr, eye = nullptr, homeTeam = nullptr;
    appearanceTypeList = nullptr;
    events.MPlayer = nullptr;
    Terrain::terrainVisibleBits = nullptr, Terrain::ClanVisibleBits = nullptr;
    drawExtents = 0;
    events.turn = 10;
    Terrain::verticesBlockSide = 20, Terrain::blocksMapSide = 2, Terrain::metersPerVertex = 128.0f;
    Terrain::metersBlockSide = 20 * 128.0f, Terrain::metersPerElevLevel = 2.0f;
    map = new ScenarioMap;
    map->init(kSide, kSide);
    mapCells = map->map;
    map->map = tiles.data();
    GameMap = map;
  }
  ~World() {
    for (GameObject* o : objects) delete o;
    map->map = mapCells;
    map->destroy();
    delete map;
    objectCache = savedCache, systemHeap = savedSystem, GameMap = savedMap, land = savedLand;
    soundSystem = savedSound, ElementList = savedElements, eye = savedEye, homeTeam = savedHome;
    appearanceTypeList = savedTypes, events.MPlayer = savedPlayer;
    Terrain::terrainVisibleBits = savedVisible, Terrain::ClanVisibleBits = savedClanVisible;
    assertHooks = savedAsserts;
    drawExtents = savedExtents, events.turn = savedTurn;
    Terrain::verticesBlockSide = vbs, Terrain::blocksMapSide = bms, Terrain::metersPerVertex = mpv;
    Terrain::metersBlockSide = mbs, Terrain::metersPerElevLevel = mpe;
    cache.destroy();
    sys.destroy();
    setWriteFolder("");
  }
  // A turret as createInstance leaves it with no appearance (its init failed before it), on a block and vertex.
  Turret* turret(TurretType* type, int32_t block, int32_t vertex) {
    auto* t = new (0x168) Turret;
    t->BaseObject::init();
    t->GameObject::init();
    t->BigGameObject::init();
    t->objectType = type;
    t->alignment = -1;
    t->blockNumber = block, t->vertexNumber = vertex;
    objects.push_back(t);
    return t;
  }
};

// A turret type with DmgLevel 20, no effects and no fire offsets.
void turretType(TurretType& type) {
  type.dmgLevel = 20;
  type.tonnage = 20.0f;
}

}  // namespace

// No map, or a turret whose vertex is off it: its first update and its seen-ness touch no cell (the original read the
// map's size through 0, or a cell past the cells). On the map, its tile is read.
TEST(turrets_off_the_map) {
  World world;
  TurretType type;
  turretType(type);
  const int32_t places[4][2] = {{1000, -500}, {-3, 0}, {4, 0}, {1, 820}};  // (block, vertex)
  for (const auto& at : places) {
    auto* t = world.turret(&type, at[0], at[1]);
    EXPECT(t->update() == 1);
    EXPECT(t->justCreated == 0);
    EXPECT(t->isRevealed() == 0);
    EXPECT(t->enemyRevealed() == 0);
  }
  EXPECT(asserts.find("tbldg MapTile Out of Bounds") != std::string::npos);
  GameMap = nullptr;
  auto* t = world.turret(&type, 1, 21);
  EXPECT(t->update() == 1);
}

// No appearance (its init failed before it), no camera, palette, draw list, home team or visibility map: update,
// render (seen, with the extent's circle asked for), isVisible, handleWeaponHit (destroying it) go on without; the
// original wrote or called through 0.
TEST(turrets_no_appearance) {
  World world;
  TurretType type;
  turretType(type);
  drawExtents = 1;
  auto* t = world.turret(&type, 0, 0);
  EXPECT(t->update() == 1);
  EXPECT(t->justCreated == 0 && t->awake == 1);
  t->render();  // (not on screen)
  t->windowsVisible = events.turn;
  t->render();  // (seen: no corners, no appearance)
  EXPECT(t->isVisible(nullptr) == 0);
  EXPECT(t->getAppearance() == nullptr);
  _WeaponShotInfo shot;
  shot.init(nullptr, -1, 25.0f, 0, 0.0f);
  EXPECT(t->handleWeaponHit(&shot, 0) == 0);  // (past its DmgLevel: destroyed)
  EXPECT(t->destroyed == 1 && t->status == 2 && t->getDamage() == 25.0f);
  t->render();
  EXPECT(t->update() == 1);  // (destroyed: nothing more)
  EXPECT(t->handleWeaponHit(nullptr, 0) == 0);
}

// No list of appearance types: init answers its error (the original read the list through 0).
TEST(turrets_no_appearance_types) {
  World world;
  TurretType type;
  turretType(type);
  Turret* t = world.turret(&type, 0, 0);
  EXPECT(uint32_t(t->init(&type)) == 0xdcdc0007u);
  EXPECT(t->appearance == nullptr);
}

// No target (none given, or one the turret let go): update takes no position through 0, aims nothing, fires nothing
// (the weapon's hooks unset); its facing stays. A fire the type names is asked for with none to make.
TEST(turrets_no_target) {
  World world;
  TurretType type;
  turretType(type);
  auto* t = world.turret(&type, 0, 0);
  t->facing = 12.5f;
  t->sawIS = t->sawClan = 1;
  EXPECT(t->update() == 1 && t->update() == 1);
  EXPECT(t->target == nullptr && t->facing == 12.5f && t->awake == 1);
  type.blownEffectId = uint32_t(-1);
  t->lightOnFire(5.0f);  // (no effect: the 1 damage it makes leaves it standing)
  EXPECT(t->destroyed == 0);
  t->setAlignment(1);
  EXPECT(t->alignment == 1 && t->target == nullptr);
}

// 64 turrets on a network game's roster: the 65th is refused with a Fatal, the roster as it was (the original wrote
// past its table).
TEST(turrets_roster_full) {
  World world;
  TurretType type;
  turretType(type);
  MultiPlayer player;
  events.MPlayer = &player;
  std::vector<Turret*> all;
  for (int32_t i = 0; i < 0x41; i++) {
    all.push_back(world.turret(&type, 0, 0));
    player.addToTurretRoster(all.back());
  }
  EXPECT(player.numTurrets == 0x40);
  EXPECT(all[0x3f]->rosterIndex == 0x3f && all[0x40]->rosterIndex == -1);
  EXPECT(asserts.find("Too many turrets for multiplay") != std::string::npos);
  events.MPlayer = nullptr;
}

// Part 2 (MC1-185): a type whose weapon is outside the master parts list (none loaded, or a number past it) is no
// missile or streak, has no chance (-1) and no recycle, and fires nothing; the original read the list past its end.
TEST(turrets_fire_weapon_outside_list) {
  World world;
  TurretType type;
  turretType(type);
  type.weaponType = 5000;
  auto* attacker = world.turret(&type, 0, 0);
  auto* target = world.turret(&type, 0, 1);
  EXPECT(attacker->isWeaponMissile() == 0 && attacker->isWeaponStreak() == 0);
  attacker->readyTime = 3.0f;
  attacker->startWeaponRecycle();
  EXPECT(attacker->readyTime == 3.0f);
  int32_t rangeClass = -1;
  EXPECT(attacker->calcAttackChance(target, &rangeClass) == -1.0f && rangeClass == 0);
  EXPECT(attacker->calcAttackChance(nullptr, nullptr) == -1.0f);
  attacker->fireWeapon(nullptr);
  attacker->fireWeapon(target);
  EXPECT(attacker->numFireChunks[0] == 0);
  EXPECT(attacker->handleWeaponFire(0, target, nullptr, 1, 0.0f, 0, 0, 0, 0) == 0);
  type.weaponType = -1;
  EXPECT(attacker->isWeaponMissile() == 0 && attacker->handleWeaponFire(0, nullptr, nullptr, 0, 0.0f, 0, 0, 0, 0) == 0);
}

// No target, no map or a side that is neither 1 nor -1: no line of fire (the original took the tile column as the
// visibility bits' address for the third, and read the target through 0 for the first).
TEST(turrets_fire_line_of_fire_unguarded) {
  World world;
  TurretType type;
  turretType(type);
  auto* attacker = world.turret(&type, 0, 0);
  auto* target = world.turret(&type, 0, 1);
  EXPECT(attacker->lineOfFire(nullptr) == 0);
  attacker->alignment = 5;
  EXPECT(attacker->lineOfFire(target) == 0);
  attacker->alignment = 1;  // (no visibility bits)
  EXPECT(attacker->lineOfFire(target) == 0);
  GameMap = nullptr;
  EXPECT(attacker->lineOfFire(target) == 0);
}

// The fire chunk lists: a list other than 0 or 1 does nothing, and a word past the turret's 16 is counted and not
// stored (the original's limit of 0x80 wrote past the object).
TEST(turrets_fire_chunk_lists) {
  World world;
  TurretType type;
  turretType(type);
  auto* t = world.turret(&type, 0, 0);
  uint32_t words[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
  uint32_t out[16] = {};
  EXPECT(t->addWeaponFireChunks(2, words, 3) == 0 && t->addWeaponFireChunks(-1, words, 3) == 0);
  EXPECT(t->clearWeaponFireChunks(2) == 0 && t->grabWeaponFireChunks(-1, out) == 0);
  EXPECT(t->addWeaponFireChunks(1, words, 8) == 8);
  EXPECT(t->addWeaponFireChunks(1, words, 1) == 9);  // (the ninth word: past the list's 8 and the turret's 16)
  EXPECT(t->fireChunks[8] == 1 && t->fireChunks[15] == 8);
  EXPECT(t->grabWeaponFireChunks(1, out) == 9 && out[7] == 8);
  EXPECT(t->clearWeaponFireChunks(1) == 9 && t->numFireChunks[1] == 0);
  EXPECT(t->updateWeaponFireChunks(7) == 0 && t->updateWeaponFireChunks(0) == 0);
}

// A turret the object blocks place goes on the roster through the hook's default, when there is a network game,
// and on none when there isn't.
TEST(turrets_placed_on_roster) {
  World world;
  TurretType type;
  turretType(type);
  MultiPlayer player;
  auto* none = world.turret(&type, 0, 0);
  objectBlockHooks.addToTurretRoster(none);
  EXPECT(none->rosterIndex == -1);
  events.MPlayer = &player;
  auto* a = world.turret(&type, 0, 0);
  auto* b = world.turret(&type, 0, 1);
  objectBlockHooks.addToTurretRoster(a);
  objectBlockHooks.addToTurretRoster(b);
  EXPECT(player.numTurrets == 2 && a->rosterIndex == 0 && b->rosterIndex == 1);
  EXPECT(player.turretRoster[1] == b);
  events.MPlayer = nullptr;
}

// A destroyed turret's smoke whose time left is above -30 by less than a float's step: kept (0x6a16a5 compares the
// unrounded difference, MC1-373); the next hit takes it below and lets the smoke go.
TEST(turrets_smoke_time_unrounded) {
  World world;
  TurretType type;
  turretType(type);
  auto* t = world.turret(&type, 0, 0);
  SmokeManager* savedManager = smokeManager;
  SmokeManager manager;
  manager.objectHeap = &world.cache;
  smokeManager = &manager;
  SmokeType smokeType;
  auto* smoke = new (0xb4u) Smoke;
  EXPECT(smoke != nullptr);
  smoke->objectType = &smokeType;
  smoke->starting = 0;
  t->smoke = smoke;
  t->smokeTime = -29.0f;
  const float savedFrame = shell.frameLength;
  shell.frameLength = 1.0f - 0x1p-22f;  // (-30 + 2^-22: a float rounds it to -30)
  _WeaponShotInfo shot;
  shot.init(nullptr, -1, 25.0f, 0, 0.0f);
  EXPECT(t->handleWeaponHit(&shot, 0) == 0);
  EXPECT(t->smoke == smoke && t->smokeTime == -30.0f);
  EXPECT(t->handleWeaponHit(&shot, 0) == 0);
  EXPECT(t->smoke == nullptr);
  shell.frameLength = savedFrame;
  smokeManager = savedManager;
}
