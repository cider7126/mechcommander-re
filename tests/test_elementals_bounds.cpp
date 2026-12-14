// The elementals (docs/elementals.md): where the original reads or writes through address 0 or past its memory, the
// port's guards (FIX (A), docs/fixes.md), which the differential test keeps clear of. Each runs a case the original
// would take out of bounds; under the address sanitizer, a read or write past our memory fails the run.
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "iface/iface.h"
#include "netplayer.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "Object/bullet.h"
#include "Object/cmponent.h"
#include "Object/contact.h"
#include "Object/control.h"
#include "Object/bldng.h"
#include "Object/elemntl.h"
#include "Object/group.h"
#include "Object/team.h"
#include "Object/gvehicl.h"
#include "Object/gameobj.h"
#include "Object/mover.h"
#include "mission/scenario.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "check.h"
#include "gui/events.h"
#include "main.h"

namespace {

std::string asserts;  // the Asserts' and Fatals' texts (each answered "ignore")

// The heaps, the parts table (0x40 parts, none set) and nothing else the elementals reach until a test sets it.
struct World {
  UserHeap cache, sys;
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;
  SensorSystemManager* savedSensors = sensorSystemManager;
  PotentialContactManager* savedContacts = potentialContactManager;
  MasterComponent* savedComponents = MasterComponentList;
  int32_t savedNumComponents = NumMasterComponents;
  int32_t savedClanAms = MasterClanAntiMissileSystemID, savedIsAms = MasterInnerSphereAntiMissileSystemID;
  int32_t savedNumMovers = Mover::numMovers;
  SortList* savedSortList = Mover::sortList;
  InterfaceHooks savedHooks = interfaceHooks;
  ObjectTypeHooks savedTypeHooks = objectTypeHooks;
  AssertHooks savedAsserts = assertHooks;
  std::string dir;

  World() {
    asserts.clear();
    dir = std::string(MCG_TEST_TMP) + "/elementals_bounds";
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
    EXPECT(cache.init(0x40000, "elementals objects") == 0);
    EXPECT(sys.init(0x40000, "elementals system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    sensorSystemManager = nullptr, potentialContactManager = nullptr;
    MasterComponentList = new MasterComponent[0x40]();
    NumMasterComponents = 0x40;
    MasterClanAntiMissileSystemID = 0x30, MasterInnerSphereAntiMissileSystemID = 0x31;
    for (int32_t id : {0x30, 0x31}) MasterComponentList[id].form = COMPONENT_FORM_WEAPON_BALLISTIC;
    Mover::numMovers = 1, Mover::sortList = nullptr;
    interfaceHooks = InterfaceHooks{}, objectTypeHooks = ObjectTypeHooks{};
  }
  ~World() {
    objectCache = savedCache, systemHeap = savedSystem;
    sensorSystemManager = savedSensors, potentialContactManager = savedContacts;
    delete[] MasterComponentList;
    MasterComponentList = savedComponents, NumMasterComponents = savedNumComponents;
    MasterClanAntiMissileSystemID = savedClanAms, MasterInnerSphereAntiMissileSystemID = savedIsAms;
    Mover::numMovers = savedNumMovers, Mover::sortList = savedSortList;
    interfaceHooks = savedHooks, objectTypeHooks = savedTypeHooks;
    assertHooks = savedAsserts;
    cache.destroy();
    sys.destroy();
  }

  // A profile of these lines (after the header and its FileType) opened as a FIT file, then init(FitIniFile)'s
  // answer for it (`before` run once the file is open).
  int32_t profile(Elemental* e, const std::string& lines, const std::function<void()>& before = {}) {
    const std::string name = dir + "/profile.fit";
    std::ofstream(name, std::ios::binary) << "FITini\r\n[Header]\r\nst FileType = \"ElementalProfile\"\r\n" << lines
                                          << "FITend\r\n";
    auto* f = new FitIniFile;
    EXPECT(f->open(name.c_str(), READ) == 0);
    if (before) before();
    const int32_t result = e->init(f);
    f->close();
    f->FitIniFile::~FitIniFile();
    File::operator delete(f);
    return result;
  }
};

// The General and Engine blocks, then the inventory's counts (the items to follow).
std::string header(bool named, int32_t others, int32_t weapons, int32_t ammo) {
  std::string s = "[General]\r\n";
  if (named) s += "st Name = \"Hicks\"\r\n";
  s += "f CurTonnage = 1.0\r\nl CurHealth = 5\r\nst icon = \"elm.tga\"\r\n[Engine]\r\nuc MaxMoveSpeed = 3\r\n"
       "f JumpRange = 0.0\r\n[InventoryInfo]\r\n";
  s += "uc NumOther = " + std::to_string(others) + "\r\nuc NumWeapons = " + std::to_string(weapons) +
       "\r\nuc NumAmmo = " + std::to_string(ammo) + "\r\n";
  return s;
}
std::string item(int32_t i, int32_t id, bool weapon) {
  std::string s = "[Item:" + std::to_string(i) + "]\r\nuc MasterID = " + std::to_string(id) + "\r\n";
  if (weapon) s += "uc FacesForward = 1\r\n";
  return s;
}

// An elemental in our own memory (the sanitizer sees past it), constructed, no init; let go by its destructor.
Elemental* newElemental() { return ::new Elemental; }
void deleteElemental(Elemental* e) {
  Mover::numMovers = 1;
  e->~Elemental();
  ::operator delete(static_cast<void*>(e));
}

// A heap with no room left.
struct FullHeap {
  UserHeap heap;
  FullHeap() {
    EXPECT(heap.init(0x1000, "elementals full") == 0);
    while (heap.malloc(0x20) != nullptr) {
    }
  }
  ~FullHeap() { heap.destroy(); }
};

}  // namespace

// A hit on an elemental with no pilot: a marine's death, a jumper's (its type's handleDestruction) and a hit that
// leaves it standing. The original calls the pilot's handleOwnVehicleIncapacitation and triggerAlarm through address
// 0; the port tells no one.
TEST(elementals_hit_without_a_pilot) {
  World world;
  ElementalType type;
  for (int32_t jumps = 0; jumps < 2; ++jumps) {
    for (float damage : {20.0f, 1.0f}) {
      Elemental* e = newElemental();
      e->objectType = &type;
      e->typeCanJump = jumps, e->curHealth = 11, e->maxHealth = 11;
      _WeaponShotInfo shot{};
      shot.damage = damage, shot.masterId = -1, shot.hitLocation = 0;
      EXPECT(e->getPilot() == nullptr);
      EXPECT(e->handleWeaponHit(&shot, 0) == 0);
      EXPECT(e->curHealth == 11 - int32_t(damage));
      EXPECT(e->status == (damage > 11.0f ? 2 : 0));
      deleteElemental(e);
    }
  }
}

// getThrottle with no control, or a control with no orders: the original reads the orders' throttle through 0.
TEST(elementals_throttle_without_a_control) {
  World world;
  ElementalType type;  // (the AI control's dynamics type: its type's, none)
  Elemental* e = newElemental();
  e->objectType = &type;
  EXPECT(e->control == nullptr && e->getThrottle() == 0);
  EXPECT(e->setControl(2, 0, 0) == -0x5fff9);  // (the AI's control, its orders refused: none)
  EXPECT(e->control != nullptr && e->control->data == nullptr && e->getThrottle() == 0);
  EXPECT(e->setControl(3, 3, 0) == 0 && e->control->data != nullptr);
  deleteElemental(e);
}

// setControl(3) (keep the control) with none: the original writes the new orders through address 8.
TEST(elementals_kept_control_without_one) {
  World world;
  Elemental* e = newElemental();
  EXPECT(e->setControl(3, 3, 0) == -0x5fffa);
  EXPECT(e->control == nullptr);
  deleteElemental(e);
}

// A profile with no Name: the original copies its buffer's leftovers as the unit's name; the port's is empty.
TEST(elementals_profile_without_a_name) {
  World world;
  Elemental* e = newElemental();
  EXPECT(world.profile(e, header(false, 1, 0, 0) + item(0, 1, false)) == 0);
  EXPECT(e->ifaceName != nullptr && e->ifaceName[0] == 0);
  deleteElemental(e);
}

// Anti-missile systems past the 31st: the Fatal at the 16th, and their indices written on past the 32-byte list into
// the fields after it, as the original (a kept quirk); from the 128th, before it (originalByte's map).
TEST(elementals_profile_with_too_many_anti_missile_systems) {
  World world;
  std::string lines = header(true, 40, 0, 0);
  for (int32_t i = 0; i < 40; ++i) lines += item(i, i % 2 ? 0x30 : 0x31, false);
  Elemental* e = newElemental();
  EXPECT(world.profile(e, lines) == 0);
  EXPECT(asserts.find("Too many Anti-Missile Systems") != std::string::npos);
  EXPECT(e->field150[0] == 40);
  for (int32_t k = 0; k < 31; ++k) EXPECT(e->field150[1 + k] == k);
  const uint8_t after[9] = {31, 32, 33, 34, 35, 36, 37, 38, 39};  // +0x170, +0x174, the speed's first byte
  EXPECT(std::memcmp(after, &e->field170, 4) == 0 && std::memcmp(after + 4, &e->field174, 4) == 0);
  EXPECT(*reinterpret_cast<uint8_t*>(&e->maxMoveSpeed) == 39);
  // The 128th's index (the count read as -128) lands at +0xd1, the name's tenth byte; padding holds nothing.
  EXPECT(e->originalByte(0x151 - 128) == reinterpret_cast<uint8_t*>(&e->name[9]));
  EXPECT(e->originalByte(0x116) == reinterpret_cast<uint8_t*>(&e->inventory) + 2);
  EXPECT(e->originalByte(0x121) == nullptr && e->originalByte(0x1d4) == nullptr);
  deleteElemental(e);
}

// A sensor among the items with no free sensor left: the Fatal, and the original sets the sensor's owner and range
// through address 0; the port sets none.
TEST(elementals_profile_sensor_with_none_free) {
  World world;
  SensorSystemManager none;
  sensorSystemManager = &none;
  MasterComponentList[5].form = COMPONENT_FORM_SENSOR;
  Elemental* e = newElemental();
  EXPECT(world.profile(e, header(true, 1, 0, 0) + item(0, 5, false)) == 0);
  EXPECT(asserts.find("No More Free Sensors") != std::string::npos);
  EXPECT(e->sensor == nullptr && e->field134[3] == 0);
  sensorSystemManager = nullptr;
  deleteElemental(e);
}

// A weapon whose effect number is past the 32-word table (or "negative"): the original reads the type to load past
// it; the port loads nothing (and no type manager is there to ask).
TEST(elementals_profile_weapon_effect_past_its_table) {
  World world;
  for (int32_t id : {6, 7}) {
    MasterComponent& w = MasterComponentList[id];
    w.form = COMPONENT_FORM_WEAPON_ENERGY;
    w.weapon.damage = 3.0f, w.weapon.recycleTime = 2.0f, w.weapon.range[3] = 240.0f;
    w.weapon.ammoMasterId = 9, w.weapon.missileType = 0;
    w.weapon.field = id == 6 ? 32 : 0xff;
  }
  Elemental* e = newElemental();
  EXPECT(world.profile(e, header(true, 0, 2, 0) + item(0, 6, true) + item(1, 7, true)) == 0);
  EXPECT(e->numWeapons == 2 && e->inventory[0].effectiveness == 150 && e->inventory[1].effectiveness == 150);
  deleteElemental(e);
}

// The weapons' range ratings and the ammo totals with no room in objectCache: the Fatals, and the original clears
// the ratings and copies the totals through address 0. The name with no room in systemHeap: the original copies it
// to address 0. The port writes none of them; its count of ammo types stays, as the original's, and init matches
// none (the original reads them near address 0).
TEST(elementals_profile_with_no_room) {
  World world;
  MasterComponent& w = MasterComponentList[6];
  w.form = COMPONENT_FORM_WEAPON_ENERGY;
  w.weapon.damage = 3.0f, w.weapon.recycleTime = 2.0f, w.weapon.range[3] = 240.0f, w.weapon.field = 0xff;
  // objectCache with room for the inventory (one 0x1c-byte item) and nothing more; systemHeap, once the profile is
  // open, with none.
  UserHeap small;
  EXPECT(small.init(0x1000, "elementals small") == 0);
  void* last = nullptr;
  while (void* p = small.malloc(0x1c)) last = p;
  while (small.malloc(1) != nullptr) {
  }
  small.free(last);
  objectCache = &small;
  std::vector<void*> taken;
  Elemental* e = newElemental();
  EXPECT(world.profile(e, header(true, 0, 1, 0) + item(0, 6, true), [&] {
    while (void* p = world.sys.malloc(0x10)) taken.push_back(p);
    while (void* p = world.sys.malloc(1)) taken.push_back(p);
  }) == 0);
  for (void* p : taken) world.sys.free(p);
  EXPECT(asserts.find("No RAM for Weapon Range Ratings") != std::string::npos);
  EXPECT(asserts.find("No RAM for ammo type list") != std::string::npos);
  EXPECT(e->ifaceName == nullptr && e->inventory != nullptr && e->inventory[0].data == nullptr);
  EXPECT(e->ammoTypeTotals == nullptr && e->numAmmoTypes == 1 && e->inventory[0].ammoType == -1);
  EXPECT(e->getWeaponShots(0) == 9999);  // (an energy weapon's)
  EXPECT(e->getAmmoType(0) == 0 && e->getAmmoTypeTotal(0) == 0 && e->getAmmoTypeStart(0) == 0);
  deleteElemental(e);
  objectCache = &world.cache;
  small.destroy();
}

// No room for the inventory at all: -2, and the inventory it had is let go of (null), as the original.
TEST(elementals_profile_without_an_inventory) {
  World world;
  FullHeap full;
  Elemental* e = newElemental();
  EXPECT(world.profile(e, header(true, 1, 0, 0) + item(0, 1, false)) == 0 && e->inventory != nullptr);
  objectCache = &full.heap;
  EXPECT(world.profile(e, header(true, 1, 0, 0) + item(0, 1, false)) == -2);
  EXPECT(e->inventory == nullptr);
  objectCache = &world.cache;
  deleteElemental(e);
}

// getWeaponShots for a weapon whose ammo type is outside the totals: read on through objectCache's memory, as the
// original (-1: the block's header, its size word); past the heap's memory the port answers 0.
TEST(elementals_weapon_shots_past_the_ammo_totals) {
  World world;
  MasterComponent& w = MasterComponentList[6];
  w.form = COMPONENT_FORM_WEAPON_BALLISTIC, w.weapon.missileType = 4, w.weapon.ammoMasterId = 8;
  w.weapon.recycleTime = 1.0f, w.weapon.field = 0xff;
  MasterComponentList[8].form = COMPONENT_FORM_AMMO;
  Elemental* e = newElemental();
  std::string lines = header(true, 0, 1, 1) + item(0, 6, true) + "[Item:1]\r\nuc MasterID = 8\r\nl Amount = 12\r\n";
  EXPECT(world.profile(e, lines) == 0);
  EXPECT(e->numAmmoTypes == 1 && e->getWeaponShots(0) == 12);
  const uint8_t* totals = reinterpret_cast<const uint8_t*>(e->ammoTypeTotals);
  e->inventory[0].ammoType = -1;
  EXPECT(e->getWeaponShots(0) == int32_t(reinterpret_cast<const HeapBlock*>(totals - 8)->blockSize));
  e->inventory[0].ammoType = 1;
  int32_t past;
  std::memcpy(&past, totals + 0x10, 4);
  EXPECT(e->getWeaponShots(0) == past);
  e->inventory[0].ammoType = 0x7fff;  // (0x5fff4 bytes on: past the 0x40000-byte heap)
  EXPECT(e->getWeaponShots(0) == 0);
  deleteElemental(e);
}

// More than 100 ammo types among the weapons: the original writes past its 100-row table on the stack; the port
// keeps 100.
TEST(elementals_ammo_totals_past_a_hundred_types) {
  World world;
  delete[] MasterComponentList;
  MasterComponentList = new MasterComponent[0x100]();
  NumMasterComponents = 0x100;
  std::string lines = header(true, 0, 110, 0);
  for (int32_t i = 0; i < 110; ++i) {
    MasterComponent& w = MasterComponentList[i];
    w.form = COMPONENT_FORM_WEAPON_ENERGY, w.weapon.recycleTime = 1.0f, w.weapon.field = 0xff;
    w.weapon.ammoMasterId = uint8_t(0x80 + i), w.weapon.missileType = 1;
    lines += item(i, i, true);
  }
  Elemental* e = newElemental();
  EXPECT(world.profile(e, lines) == 0);
  EXPECT(e->numAmmoTypes == 100);
  for (int32_t k = 0; k < 100; ++k) EXPECT(e->ammoTypeTotals[k * 3] == 0x80 + k);
  EXPECT(e->inventory[99].ammoType == 99 && e->inventory[100].ammoType == -1);
  deleteElemental(e);
}

// calcCV for a speed past the speed table's last row (999 m/s): the original reads the word after the table,
// the class weights' second; the port reads it by name.
TEST(elementals_combat_value_past_the_speed_table) {
  World world;
  Elemental* e = newElemental();
  e->curHealth = e->maxHealth = 3;
  int32_t weight;
  std::memcpy(&weight, &MechClassWeights[1], 4);
  for (float speed : {1000.0f, 5000.0f}) {
    e->maxMoveSpeed = speed;
    const double expected = 3.0 + double(int32_t(uint32_t(weight) * 10u));
    EXPECT(e->calcCV(1) == int32_t(expected));
  }
  e->maxMoveSpeed = 999.0f;  // (the last row: 4)
  EXPECT(e->calcCV(1) == 43);
  deleteElemental(e);
}

// A marine finished (finishMarine, both createBuildingMarines) with no mech list for its side: the original tests the
// list before its addNode and leaves the marine off it; nothing is written through 0.
TEST(elementals_marine_with_no_mech_list) {
  World world;
  ObjectQueueNode* savedLists[2] = {clanMechList, innerSphereMechList};
  clanMechList = innerSphereMechList = nullptr;
  const int32_t savedMarines = NumMarines;
  NumMarines = 0;
  ElementalType type;
  for (int32_t side : {-1, 1}) {
    Elemental* building = newElemental();  // (only its side is read)
    building->alignment = side;
    Elemental* marine = newElemental();
    marine->objectType = &type;
    MechWarrior* pilot = ::new MechWarrior;
    pilot->init();
    finishMarine(marine, building, pilot);
    EXPECT(marine->getAlignment() == side);
    EXPECT(marine->partId == (side == -1 ? 0xfff : 0xffe));
    pilot->~MechWarrior();
    ::operator delete(static_cast<void*>(pilot));
    deleteElemental(marine);
    deleteElemental(building);
  }
  EXPECT(NumMarines == 2);
  NumMarines = savedMarines;
  clanMechList = savedLists[0], innerSphereMechList = savedLists[1];
}

// calcAttackChance with no pilot, with no home team, and with a place and an aim (no target to read a class from):
// the original reads through 0 at +0x964, the home team and the target's class; the port takes skill 0, the skill as
// it is, and class 0.
TEST(elementals_attack_chance_without_pilot_team_or_target) {
  World world;
  MasterComponent& w = MasterComponentList[6];
  w.weapon.range[0] = -1.0f, w.weapon.range[1] = w.weapon.range[2] = w.weapon.range[3] = 1e30f;
  Elemental* e = newElemental();
  MoverInventoryItem item{};
  item.masterId = 6;
  e->inventory = &item;
  e->numOther = 0, e->numWeapons = 1;
  e->position = vector_3d{0, 0, 0};
  Team* savedHome = homeTeam;
  homeTeam = nullptr;
  EXPECT(e->pilot == nullptr);
  vector_3d point{3.0f, 0.0f, 0.0f};
  int32_t rangeClass = -1;
  const float chance = e->Mover::calcAttackChance(nullptr, 2, 0.0f, 0, 0.0f, &rangeClass, &point);
  EXPECT(chance == 0.0f);  // (no pilot: skill 0)
  EXPECT(rangeClass == 0);
  EXPECT(e->Mover::calcAttackChance(nullptr, -1, 0.0f, 0, 0.0f, nullptr, nullptr) == -9999.0f);
  homeTeam = savedHome;
  e->inventory = nullptr;
  deleteElemental(e);
}

// triggerAlarm on a group of more than 12 movers, with a null mover and with a mover with no pilot: the original
// walks numMovers slots (past its 12) and calls through a null pilot's alarm; the port keeps to the 12 and skips both.
TEST(elementals_group_alarm_past_its_movers_or_without_a_pilot) {
  World world;
  MoverGroup group{};
  Elemental* e = newElemental();
  group.numMovers = 40;
  group.movers[0] = nullptr;
  group.movers[1] = e;
  EXPECT(e->getPilot() == nullptr);
  group.handleMateFiredWeapon(5);
  group.triggerAlarm(0xd, 0);
  deleteElemental(e);
}

namespace {
// An elemental whose sight, line of fire, range, shots and recycle are given, so fireWeapon reaches what its world
// lacks: the target, the lists, the scenario, the land, the objects it makes.
struct FiringElemental : Elemental {
  int32_t shotsLeft = 5;
  int32_t lineOfSight(GameObject*) override { return 1; }
  int32_t lineOfSight(vector_3d) override { return 1; }
  int32_t lineOfFire(GameObject*) override { return 1; }
  int32_t lineOfFire(vector_3d) override { return 1; }
  int32_t weaponInRange(int32_t, float) override { return 1; }
  int32_t getWeaponShots(int32_t) override { return shotsLeft; }
  void startWeaponRecycle(int32_t) override {}
  void deductWeaponShot(int32_t, int32_t) override {}
};

// One weapon (part 6, FX number 0) in an elemental, ready, its ranges open.
struct FiringWorld {
  MoverInventoryItem item{};
  FiringElemental* e = ::new FiringElemental;
  FiringElemental* t = ::new FiringElemental;
  float savedTime = events.scenarioTime;
  ObjectQueueNode* savedWeapons = weaponList;
  ObjectQueueNode* savedClan = clanMechList;
  ObjectQueueNode* savedInner = innerSphereMechList;
  Scenario* savedScenario = events.scenario;
  int32_t savedClusterSRM = ClusterSizeSRM, savedClusterLRM = ClusterSizeLRM;
  float savedModifiers[30];
  FiringWorld() {
    std::memcpy(savedModifiers, WeaponFireModifiers, sizeof savedModifiers);
    std::memset(WeaponFireModifiers, 0, sizeof savedModifiers);
    MasterComponent& w = MasterComponentList[6];
    w.form = COMPONENT_FORM_WEAPON_ENERGY;
    w.weapon.range[0] = -1.0f, w.weapon.range[1] = w.weapon.range[2] = w.weapon.range[3] = 1e30f;
    w.weapon.damage = 3.0f, w.weapon.numMissiles = 4, w.weapon.missileType = 0, w.weapon.flags = 0, w.weapon.field = 0;
    item.masterId = 6;
    e->inventory = &item;
    e->numOther = 0, e->numWeapons = 1;
    e->alignment = 1, t->alignment = -1;
    e->position = vector_3d{0, 0, 0}, t->position = vector_3d{10, 0, 0};
    events.scenarioTime = 5.0f;
    weaponList = nullptr, clanMechList = nullptr, innerSphereMechList = nullptr, events.scenario = nullptr;
  }
  ~FiringWorld() {
    e->inventory = nullptr;
    deleteElemental(e);
    deleteElemental(t);
    events.scenarioTime = savedTime;
    weaponList = savedWeapons, clanMechList = savedClan, innerSphereMechList = savedInner;
    events.scenario = savedScenario;
    ClusterSizeSRM = savedClusterSRM, ClusterSizeLRM = savedClusterLRM;
    std::memcpy(WeaponFireModifiers, savedModifiers, sizeof savedModifiers);
  }
};
}  // namespace

// fireWeapon's early answers, and a shot at a point with no target (the original dereferences the null target at
// 0x65e992: the port answers 4).
TEST(elementals_fire_without_a_target) {
  World world;
  FiringWorld w;
  w.e->status = 5;
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, -1, nullptr) == 1);
  w.e->status = 0;
  w.item.broken = 1;
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, -1, nullptr) == 3);
  w.item.broken = 0;
  EXPECT(w.e->fireWeapon(nullptr, 0.0f, 0, 0, -1, nullptr) == 4);
  vector_3d point{3.0f, 0.0f, 0.0f};
  EXPECT(w.e->fireWeapon(nullptr, 0.0f, 0, 0, -1, &point) == 4);
  EXPECT(w.e->fireWeapon(nullptr, 0.0f, 0, 0, 2, &point) == 4);
}

// A shot that misses, and one that hits (a pilot of gunnery 100), with none of the world's lists, scenario or land,
// no objects to make and no weapon list: the original reads through address 0 at each; the port goes on.
TEST(elementals_fire_without_lists_scenario_land_or_objects) {
  World world;
  FiringWorld w;
  Team* savedHome = homeTeam;
  homeTeam = nullptr;
  WeaponChunkHooks savedChunkHooks = weaponChunkHooks;  // (a shot's init reads the home team unless a network game)
  setTestNetwork(1, 0);
  EXPECT(w.e->pilot == nullptr);
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, -1, nullptr) == 0);  // (no pilot: a chance of 0, a miss; no object)
  EXPECT(w.e->alignment == 1);
  w.e->alignment = -1;
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, -1, nullptr) == 0);
  MechWarrior* pilot = ::new MechWarrior;
  pilot->init();
  pilot->skills[3] = 100;
  w.e->pilot = pilot;
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, -1, nullptr) == 0);  // (a hit; no object made)
  MasterComponentList[6].form = COMPONENT_FORM_WEAPON_MISSILE;
  MasterComponentList[6].weapon.missileType = 1;
  ClusterSizeSRM = 0;  // (the original divides by it)
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, -1, nullptr) == 0);
  w.e->pilot = nullptr;
  pilot->~MechWarrior();
  ::operator delete(static_cast<void*>(pilot));
  weaponChunkHooks = savedChunkHooks;
  setTestNetwork(0, 0);
  homeTeam = savedHome;
}

// A hit that makes a bullet, at a class 2 target with no body and then with locations: the body part is 0, then the
// byte of the location hit (the original reads the location's block, past a short one).
TEST(elementals_fire_at_a_class_two_target) {
  World world;
  FiringWorld w;
  Team* savedHome = homeTeam;
  homeTeam = nullptr;
  WeaponChunkHooks savedChunkHooks = weaponChunkHooks;
  setTestNetwork(1, 0);
  static GameObject* made = nullptr;
  made = nullptr;
  auto* types = ::new ObjectTypeManager;  // (left undeleted: its destructor takes its types' heap)
  auto* type = ::new ObjectType;
  type->objTypeNum = 455;
  types->add(type);
  ObjectTypeManager* savedTypes = objectTypeManager;
  objectTypeManager = types;
  objectTypeHooks.createInstance = [](ObjectType*) -> GameObject* { return made = ::new Bullet; };
  MechWarrior* pilot = ::new MechWarrior;
  pilot->init();
  pilot->skills[3] = 100;
  w.e->pilot = pilot;
  w.t->objectClass = 2;
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, 5, nullptr) == 0);  // (aimed past its (no) locations)
  auto* bullet = static_cast<Bullet*>(made);
  EXPECT(bullet != nullptr && bullet->owner == w.e && bullet->target == w.t && bullet->targetHotSpot == 0);
  EXPECT(bullet->numShots == 1 && bullet->shots[0].hitLocation == 5);
  MoverBodyLocation body[2];
  body[1].field10 = 7;
  w.t->body = body, w.t->numBodyLocations = 2;
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, 5, nullptr) == 0);
  EXPECT(static_cast<Bullet*>(made)->targetHotSpot == 0);  // (location 5 is past its 2)
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, 1, nullptr) == 0);
  EXPECT(static_cast<Bullet*>(made)->targetHotSpot == 7);
  w.t->body = nullptr, w.t->numBodyLocations = 0;
  made = nullptr;  // (a salvo of SRMs with a cluster size of 0: the original divides by it; none is sent)
  MasterComponentList[6].form = COMPONENT_FORM_WEAPON_MISSILE;
  MasterComponentList[6].weapon.missileType = 1;
  ClusterSizeSRM = 0;
  EXPECT(w.e->fireWeapon(w.t, 0.0f, 0, 0, -1, nullptr) == 0);
  EXPECT(made == nullptr);
  objectTypeManager = savedTypes;
  w.e->pilot = nullptr;
  pilot->~MechWarrior();
  ::operator delete(static_cast<void*>(pilot));
  weaponChunkHooks = savedChunkHooks;
  setTestNetwork(0, 0);
  homeTeam = savedHome;
}
