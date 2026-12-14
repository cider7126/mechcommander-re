// The ground vehicles' hits and damage (docs/vehicles.md, "Hits and damage"): where the original reads or writes
// through address 0 or past its memory, the port's guards (FIX (A), docs/fixes.md), which the differential test
// keeps clear of. Each runs a case the original would take out of bounds; under the address sanitizer, a read or
// write past our memory fails the run.
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>

#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "Object/artlry.h"
#include "Object/cmponent.h"
#include "Object/elemntl.h"
#include "Object/gvehdyn.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "check.h"
#include "gui/events.h"
#include "main.h"

namespace {

std::string asserts;  // the Asserts' and Fatals' texts (each answered "ignore")

struct World {
  UserHeap cache, sys;
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;
  MasterComponent* savedComponents = MasterComponentList;
  int32_t savedNumComponents = NumMasterComponents;
  int32_t savedNumMovers = Mover::numMovers;
  Team* savedHome = homeTeam;
  Team* home = ::new Team;
  AssertHooks savedAsserts = assertHooks;
  std::string dir;

  World() {
    asserts.clear();
    dir = std::string(MCG_TEST_TMP) + "/gvhits_bounds";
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
    EXPECT(cache.init(0x40000, "gvhits objects") == 0);
    EXPECT(sys.init(0x40000, "gvhits system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    MasterComponentList = new MasterComponent[0x40]();
    NumMasterComponents = 0x40;
    Mover::numMovers = 1;
    events.scenarioTime = 10.0f;
    events.CantTouchThis = 0;
    home->alignment = 1;
    home->id = 0;
    homeTeam = home;
  }
  ~World() {
    objectCache = savedCache, systemHeap = savedSystem;
    delete[] MasterComponentList;
    MasterComponentList = savedComponents, NumMasterComponents = savedNumComponents;
    Mover::numMovers = savedNumMovers;
    assertHooks = savedAsserts;
    homeTeam = savedHome;
    delete home;
    cache.destroy();
    sys.destroy();
  }
};

GroundVehicle* newVehicle(GroundVehicleType* type) {
  auto* v = ::new GroundVehicle;
  v->objectType = type;
  v->GroundVehicle::init();
  return v;
}
void deleteVehicle(GroundVehicle* v) {
  Mover::numMovers = 1;
  v->control = nullptr;
  v->appearance = nullptr;
  v->pilot = nullptr;
  v->group = nullptr;
  v->potentialContact = nullptr;
  v->team = nullptr;
  v->statusWindow = nullptr;
  v->armor = nullptr;
  v->body = nullptr;
  v->inventory = nullptr;
  v->~GroundVehicle();
  ::operator delete(static_cast<void*>(v));
}

// The critical hit table set so the roll lands on one entry, put back on leaving.
struct CriticalTable {
  int32_t saved[11];
  explicit CriticalTable(int32_t entry) {
    std::memcpy(saved, GroundVehicleCriticalHitTable, sizeof saved);
    for (int32_t i = 0; i < 11; ++i) GroundVehicleCriticalHitTable[i] = i == entry ? 100 : 0;
  }
  ~CriticalTable() { std::memcpy(GroundVehicleCriticalHitTable, saved, sizeof saved); }
};

}  // namespace

// A vehicle with no armor, body, inventory, pilot or type takes a hit at each location: nothing is read through address
// 0 (the original reads the armor, then the body, then the pilot and the type through it).
TEST(gvhits_bare_vehicle_takes_a_hit) {
  World world;
  GroundVehicle* v = newVehicle(nullptr);
  v->body = nullptr;
  v->armor = nullptr;
  v->inventory = nullptr;
  for (int32_t location = 0; location < 5; ++location) {
    _WeaponShotInfo shot;
    shot.init(nullptr, 5, 12.0f, location, 30.0f);
    EXPECT(v->handleWeaponHit(&shot, 1) == 0);
    EXPECT(shot.damage == 12.0f && shot.hitLocation == location);
  }
  EXPECT(v->handleWeaponHit(nullptr, 0) == 0);
  EXPECT(v->injureBodyLocation(2, 5.0f) == 0);
  MoverBodyLocation body[5] = {};  // (a location that is destroyed by the hit: no pilot to tell, no type to destroy it)
  for (auto& part : body) part.curStructure = 1.0f, part.maxStructure = 10;
  v->body = body;
  _WeaponShotInfo shot;
  shot.init(nullptr, 5, 12.0f, 1, 30.0f);
  EXPECT(v->handleWeaponHit(&shot, 0) == 0 && body[1].curStructure == 0.0f);
  v->body = nullptr;
  deleteVehicle(v);
}

// A hit location outside the five: the original reports it and goes on through the armor table past its end; the
// port reports it (the attacker told by its name, by its part id, or none) and leaves the vehicle alone.
TEST(gvhits_hit_location_outside_the_five) {
  World world;
  GroundVehicleType type;
  GroundVehicle* v = newVehicle(&type);
  MoverArmorLocation plates[5] = {};
  for (auto& plate : plates) plate.cur = 7.0f;
  v->armor = plates;
  GroundVehicle* attacker = newVehicle(&type);
  attacker->ifaceName = nullptr;
  GameObject* attackers[3] = {nullptr, attacker, v};
  for (GameObject* who : attackers) {
    for (int32_t location : {-1, 5, 99}) {
      asserts.clear();
      _WeaponShotInfo shot;
      shot.init(who, 3, 9.0f, 0, 0.0f);
      shot.hitLocation = location;
      EXPECT(v->handleWeaponHit(&shot, 0) == 0);
      EXPECT(asserts.find("GVehicle.handleWeaponHit: [") != std::string::npos);
      EXPECT(shot.hitLocation == location && shot.damage == 9.0f);
      for (const auto& plate : plates) EXPECT(plate.cur == 7.0f);
    }
  }
  v->armor = nullptr;
  deleteVehicle(attacker);
  deleteVehicle(v);
}

// An inventory item's hit, which a vehicle never takes, is reported and nothing more.
TEST(gvhits_inventory_item_hit_is_reported) {
  World world;
  GroundVehicleType type;
  GroundVehicle* v = newVehicle(&type);
  EXPECT(v->hitInventoryItem(1, 0) == 0);
  EXPECT(asserts.find("Vehicles should never suffer inventory item hit") != std::string::npos);
  deleteVehicle(v);
}

// Each critical hit on a vehicle with no pilot and no inventory (the original reads the pilot and the item list
// through address 0), and with an inventory whose item index is none (0xff: the original writes 7 KB past it).
TEST(gvhits_critical_hits_with_no_pilot_or_item) {
  World world;
  GroundVehicleType type;
  GroundVehicle* v = newVehicle(&type);
  for (int32_t entry = 0; entry < 11; ++entry) {
    CriticalTable table(entry);
    int32_t critical = -1;
    v->pilot = nullptr;
    v->inventory = nullptr;
    EXPECT(v->calcCriticalHitV(critical) == (entry == 1 || entry == 2 ? 1 : 0));
    EXPECT(critical == entry || entry == 9);
  }
  MoverInventoryItem items[3] = {};
  v->inventory = items;
  v->numOther = 1;
  v->numWeapons = 1;
  v->field134[1] = 0xff;
  for (int32_t entry : {4, 5}) {
    CriticalTable table(entry);
    int32_t critical = 0;
    v->calcCriticalHitV(critical);
  }
  EXPECT(items[0].health == 0 && items[0].broken == 0 && items[0].readyTime == 0.0f);  // (case 5 starts the weapon at numOther)
  EXPECT(items[1].broken == 0 && items[2].health == 0 && items[2].broken == 0 && items[2].readyTime == 0.0f);
  deleteVehicle(v);
}

// A critical hit on a network client makes no roll; in a network game it adds a chunk for the others, and a full
// list is reported, not written past.
TEST(gvhits_critical_chunk_list_full) {
  World world;
  GroundVehicleType type;
  GroundVehicle* v = newVehicle(&type);
  v->numCriticalHitChunks[0] = 0x80;
  EXPECT(v->addCriticalHitChunk(0, 0, 3) == 0x80);
  EXPECT(asserts.find("Too many criticalhit chunks") != std::string::npos);
  EXPECT(v->numCriticalHitChunks[0] == 0x80);
  v->numCriticalHitChunks[0] = 0x7f;
  EXPECT(v->addCriticalHitChunk(0, 2, 5) == 0x80);
  EXPECT(v->criticalHitChunks[0][0x7f] == 0x25);
  deleteVehicle(v);
}

// startWeaponRecycle with no inventory, no list of master components, and an item past the list (the original reads
// each through address 0 or past its end).
TEST(gvhits_weapon_recycle_with_no_inventory_or_part) {
  World world;
  GroundVehicleType type;
  GroundVehicle* v = newVehicle(&type);
  v->startWeaponRecycle(0);
  MoverInventoryItem items[2] = {};
  v->inventory = items;
  items[0].masterId = uint8_t(NumMasterComponents + 5);
  v->startWeaponRecycle(0);
  EXPECT(items[0].readyTime == 0.0f);
  MasterComponent* list = MasterComponentList;
  MasterComponentList = nullptr;
  items[0].masterId = 0;
  v->startWeaponRecycle(0);
  EXPECT(items[0].readyTime == 0.0f);
  MasterComponentList = list;
  items[1].masterId = 3;
  list[3].weapon.recycleTime = 4.5f;
  v->startWeaponRecycle(1);
  EXPECT(items[1].readyTime == 14.5f);
  v->inventory = nullptr;
  deleteVehicle(v);
}

namespace {
// A vehicle type whose dynamics are the given top speed (0: it doesn't turn when rammed); the dynamics let go before
// the type's destroy would hand them to a heap.
struct RamType {
  GroundVehicleType type;
  GroundVehicleDynamicsType dynamics;
  explicit RamType(float speed) {
    dynamics.maxVelocity = speed;
    type.dynamics = &dynamics;
  }
  ~RamType() { type.dynamics = nullptr; }
};
MechWarrior* newPilot(int8_t side) {
  auto* pilot = ::new MechWarrior;
  pilot->init();
  pilot->alignment = side;
  return pilot;
}
void deletePilot(MechWarrior* pilot) {  // (made with ::new: its own delete is a heap's)
  pilot->~MechWarrior();
  ::operator delete(static_cast<void*>(pilot));
}
}  // namespace

// MC1-352. GroundVehicleType::handleCollision with a mover on either side that has no pilot: the original reads the
// pilots' sides (+0x68) through address 0 (0x669a49, 0x669a4c); the port's does nothing. With no sound system: the
// original calls it through address 0 (0x66a0dd); the port's plays nothing, the collision handled.
TEST(gvhits_collision_with_no_pilot_or_sound) {
  World world;
  objectTypeHooks.handleCollision = nullptr;
  RamType ram(0.0f);
  GroundVehicle* a = newVehicle(&ram.type);
  GroundVehicle* b = newVehicle(&ram.type);
  for (int32_t cls : {2, 3}) {
    b->objectClass = cls;
    EXPECT(ram.type.handleCollision(a, b) == 0 && a->getCollisionFreeFrom() == nullptr);
  }
  a->pilot = newPilot(0);
  EXPECT(ram.type.handleCollision(a, b) == 0 && a->getCollisionFreeFrom() == nullptr);
  b->objectClass = 0x15;
  gvTonnageCollisionThreshold = 0.0f;
  EXPECT(ram.type.handleCollision(a, b) == 0);
  EXPECT(a->getCollisionFreeFrom() == b && a->getCollisionFreeTime() == 12.0f);
  deletePilot(a->pilot);
  deleteVehicle(a);
  deleteVehicle(b);
}

// MC1-352. An elemental (class 4) meeting a vehicle: one that can't jump (a building's marine, +0x8cc 0) is ignored
// (0x669a69); one that can, on the other side and rammed by the vehicle's order, hits it and frees it from that
// elemental for 2 s. The differential test's world has no elemental.
TEST(vehicle_rammed_by_an_elemental) {
  World world;
  objectTypeHooks.handleCollision = nullptr;
  RamType ram(0.0f);
  GroundVehicle* v = newVehicle(&ram.type);
  Elemental* e = ::new Elemental;
  e->objectClass = 4;
  v->pilot = newPilot(0);
  e->pilot = newPilot(1);
  v->pilot->curTacOrder.code = 0x10;
  v->pilot->curTacOrder.attackKind = 2;
  v->pilot->curTacOrder.target = e;
  e->typeCanJump = 0;
  EXPECT(ram.type.handleCollision(v, e) == 0 && v->getCollisionFreeFrom() == nullptr);
  e->typeCanJump = 1;
  EXPECT(ram.type.handleCollision(v, e) == 0);
  EXPECT(v->getCollisionFreeFrom() == e && v->getCollisionFreeTime() == 12.0f);
  v->pilot->curTacOrder.target = nullptr;  // (no ram either way: ignored)
  v->setCollisionFreeFrom(nullptr);
  EXPECT(ram.type.handleCollision(v, e) == 0 && v->getCollisionFreeFrom() == nullptr);
  deletePilot(v->pilot);
  deletePilot(e->pilot);
  e->pilot = nullptr;
  Mover::numMovers = 1;
  e->~Elemental();
  ::operator delete(static_cast<void*>(e));
  deleteVehicle(v);
}
