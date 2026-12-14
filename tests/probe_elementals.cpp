// The elementals' probe (tests/differential/test_elementals.py): an Elemental's fields past Mover's in the
// original's layout, its inventory, its functions by number, and the hooks' log.
#include <new>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "Appear/apprtype.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Object/bullet.h"
#include "Object/control.h"
#include "Object/laser.h"
#include "Object/objque.h"
#include "Object/prjlase.h"
#include "Object/dyn.h"
#include "Object/elemctrl.h"
#include "Object/elemntl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "Object/wchunk.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "mission/scenario.h"
#include "Object/contact.h"
#include "ai/move.h"
#include "Object/cmponent.h"
#include "Object/group.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "abl/ablgame.h"
#include "mission/scenario.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/canvas.h"
#include "gui/events.h"
#include "sprite/lactor.h"
#include "iface/iface.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

extern "C" int32_t probe_bd_kind(GameObject* o);

namespace {

std::vector<uint64_t> elLog;
void log(std::initializer_list<uint64_t> words) {
  elLog.push_back(words.size());
  elLog.insert(elLog.end(), words);
}
uint64_t w(const void* p) { return reinterpret_cast<uint64_t>(p); }
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fl(uint64_t v) {
  float f;
  const uint32_t u = uint32_t(v);
  std::memcpy(&f, &u, 4);
  return f;
}
template <class T>
void put(uint8_t* img, int off, T v) {
  std::memcpy(img + off, &v, sizeof v);
}
template <class T>
T at(const uint8_t* img, int off) {
  T v;
  std::memcpy(&v, img + off, sizeof v);
  return v;
}


}  // namespace

// 13 for an Elemental, else the buildings' probe's kinds.
PROBE int32_t probe_el_kind(GameObject* o) {
  return dynamic_cast<Elemental*>(o) != nullptr ? 13 : probe_bd_kind(o);
}

// A port pointer's block in the original's terms, by what holds it: 1 an object beside objectCache's block
// (the inventory), 2 objectCache's own bytes (the ammo totals, a weapon's ratings), 3 systemHeap's (the name),
// 4 the appearances' heap's object, 5 a Control's, 6 a Dynamics', 7 a ControlData's.
PROBE uint32_t probe_el_block(int32_t kind, const void* p) {
  if (p == nullptr) return 0;
  switch (kind) {
    case 1: return heapObjectAddress(objectCache, p);
    case 2: return objectCache->addressOf(p);
    case 3: return systemHeap->addressOf(p);
    case 4: return heapObjectAddress(AppearanceTypeList::appearanceHeap, p);
    case 5: return Control::blockOf(p);
    case 6: return Dynamics::blockOf(p);
    case 7: return ControlData::blockOf(p);
  }
  return 0;
}

// The fields from +0x8a0 (0x38 bytes; the carrier apart, a port pointer).
PROBE void probe_el_tail(Elemental* e, uint8_t* out, uint64_t* carrier) {
  std::memset(out, 0, 0x38);
  put(out, 0x00, e->jumpRange), put(out, 0x04, e->field8a4), put(out, 0x08, e->jumping);
  put(out, 0x0c, e->jumpGoal), put(out, 0x18, e->field8b8), put(out, 0x1c, e->field8bc);
  put(out, 0x20, e->maxHealth), put(out, 0x24, e->curHealth), put(out, 0x28, e->field8c8);
  put(out, 0x2c, e->typeCanJump), put(out, 0x30, e->field8d0);
  *carrier = w(e->carrier);
}
PROBE void probe_el_set_tail(Elemental* e, const uint8_t* in, GameObject* carrier) {
  e->jumpRange = at<float>(in, 0x00), e->field8a4 = at<float>(in, 0x04), e->jumping = at<int32_t>(in, 0x08);
  e->jumpGoal = at<vector_3d>(in, 0x0c), e->field8b8 = at<int32_t>(in, 0x18), e->field8bc = at<int32_t>(in, 0x1c);
  e->maxHealth = at<int32_t>(in, 0x20), e->curHealth = at<int32_t>(in, 0x24), e->field8c8 = at<int32_t>(in, 0x28);
  e->typeCanJump = at<int32_t>(in, 0x2c), e->field8d0 = at<int32_t>(in, 0x30);
  e->carrier = carrier;
}

// An inventory item in the original's 0x1c bytes (its ratings' block named in objectCache's terms); and set.
PROBE void probe_el_item(Mover* m, int32_t i, uint8_t* out) {
  std::memcpy(out, &m->inventory[i], 0x18);
  put(out, 0x18, m->inventory[i].data != nullptr ? objectCache->addressOf(m->inventory[i].data) : 0u);
}
PROBE void probe_el_set_item(Mover* m, int32_t i, const uint8_t* in) { std::memcpy(&m->inventory[i], in, 0x18); }
// One word of the ammo totals (3 a type), as the test sets the original's.
PROBE void probe_el_set_ammo_word(Mover* m, int32_t k, int32_t v) {
  if (m->ammoTypeTotals != nullptr) m->ammoTypeTotals[k] = v;
}

// Mover::calcAttackChance's world: the difficulty, the skills (player's 2, enemy's 2), WeaponRange (3), how long a
// target must stand still, the fire modifiers (30) and the frame's length.
PROBE void probe_el_fire_world(int32_t difficulty, const int32_t* skills, const float* ranges, float stationary,
                               const float* modifiers, float frameLength) {
  shell.frameLength = frameLength;
  GameDifficulty = difficulty;
  globalPlayerSkills[0] = skills[0], globalPlayerSkills[1] = skills[1];
  globalEnemySkills[0] = skills[2], globalEnemySkills[1] = skills[3];
  for (int k = 0; k < 3; k++) WeaponRange[k] = ranges[k];
  MaxStationaryTime = stationary;
  for (int k = 0; k < 30; k++) WeaponFireModifiers[k] = modifiers[k];
}

// The hooks: InterfaceObject::RemoveMech (43: the part id).
PROBE void probe_el_hooks() {
  interfaceHooks.called = [](uint32_t address, int32_t partId, int32_t, int32_t, int32_t) {
    if (address == 0x6d05f0) log({43, uint32_t(partId)});
  };
}
// ElementalType::handleCollision's globals: objectCollisionThreshold, tonnageCollisionThreshold, treeDeflection.
PROBE void probe_el_collision_world(float object, float tonnage, float deflection) {
  objectCollisionThreshold = object, tonnageCollisionThreshold = tonnage, treeDeflection = deflection;
}
PROBE void probe_el_zero_allocs(int32_t on) { heapZeroAllocations = on != 0; }

PROBE void probe_el_unhook() {
  interfaceHooks.called = nullptr;
}
PROBE int32_t probe_el_log(uint64_t* out, int32_t max) {
  const int32_t n = int32_t(elLog.size()) < max ? int32_t(elLog.size()) : max;
  std::memcpy(out, elLog.data(), size_t(n) * 8);
  elLog.clear();
  return n;
}

// loadElementalGameSystem and its globals.
PROBE int32_t probe_el_game_system(FitIniFile* f) { return loadElementalGameSystem(f); }
PROBE void probe_el_game_globals(float* out) { out[0] = elmDamageOnImpact, out[1] = ElementalTargetNoJumpDistance; }

// The elemental's functions by number (test_elementals.py's FUNCTIONS); a's words in, out's words back (floats as
// their bits). The answer.
PROBE int32_t probe_el_call(Elemental* e, int32_t fn, const uint64_t* a, uint64_t* out) {
  auto I = [&](int k) { return int32_t(uint32_t(a[k])); };
  auto P = [&](int k) { return reinterpret_cast<void*>(a[k]); };
  switch (fn) {
    case 0: return e->init(), 0;
    case 1: return e->init(static_cast<ObjectType*>(P(0)));
    case 2: return e->init(static_cast<FitIniFile*>(P(0)));
    case 3: return e->setControl(uint32_t(a[0]), uint32_t(a[1]), 0);
    case 4: return e->calcCV(I(0));
    case 5: {
      if (a[0] == 0) return e->handleWeaponHit(nullptr, 0);
      _WeaponShotInfo shot;
      shot.attacker = static_cast<GameObject*>(P(1));
      shot.masterId = I(2), shot.damage = fl(a[3]), shot.hitLocation = I(4), shot.entryAngle = fl(a[5]);
      return e->handleWeaponHit(&shot, 0);
    }
    case 6: return e->getVitalInfo(P(0));
    case 60: return e->getObjectType()->handleCollision(e, static_cast<GameObject*>(P(0)));
    case 61: return e->getObjectType()->handleDestruction(e, static_cast<GameObject*>(P(0)));
    case 7: {
      int32_t rangeClass = -7;
      vector_3d point{fl(a[7]), fl(a[8]), fl(a[9])};
      const float f = e->calcAttackChance(static_cast<GameObject*>(P(0)), I(1), fl(a[2]), I(3), fl(a[4]),
                                          a[5] ? &rangeClass : nullptr, a[6] ? &point : nullptr);
      out[0] = bits(f), out[1] = uint32_t(rangeClass);
      return 0;
    }
    case 8: {
      vector_3d goal{-1.0f, -1.0f, -1.0f};
      const int32_t r = e->isJumping(a[0] ? &goal : nullptr);
      out[0] = bits(goal.x), out[1] = bits(goal.y), out[2] = bits(goal.z);
      return r;
    }
    case 9: {
      int32_t offsets = -7, cost = -7;
      const float f = e->getJumpRange(a[0] ? &offsets : nullptr, a[1] ? &cost : nullptr);
      out[0] = bits(f), out[1] = uint32_t(offsets), out[2] = uint32_t(cost);
      return 0;
    }
    case 10: return e->canJump();
    case 11: return e->isMarine();
    case 12: return e->inTransport();
    case 13: return e->canFireWeapons();
    case 14: return e->getThrottle();
    case 15: {
      const vector_3d v = e->getPositionFromHS(uint32_t(a[0]));
      out[0] = bits(v.x), out[1] = bits(v.y), out[2] = bits(v.z);
      return 0;
    }
    case 16: return e->getBodyState();
    case 17: return e->calcHitLocation(static_cast<GameObject*>(P(0)), I(1), I(2), I(3));
    case 18: return e->hitInventoryItem(I(0), I(1));
    case 19: return e->updatePathLock(I(0)), 0;
    case 20: return e->calcWeaponEffectiveness(I(0)), 0;
    case 21: return e->calcAmmoTotals(), 0;
    case 22: return e->calcLongestRangeWeapon();
    case 23: return e->getWeaponShots(I(0));
    case 24: return e->isWeaponIndex(I(0));
    case 25: return e->Elemental::destroy(), 0;
    case 26: return e->Elemental::updateJump();
    case 27: return e->Elemental::pivotTo();
    case 28: return e->Elemental::updateMoveStateGoal(), 0;
    case 29: {
      int8_t steer = int8_t(I(0)), throttle = int8_t(I(1));
      float turn = fl(a[2]);
      int32_t jump = I(3), newMode = I(4), low = I(5), high = I(6);
      const int32_t r = e->Elemental::updateMovePath(steer, throttle, turn, jump, newMode, low, high);
      out[0] = uint32_t(int32_t(steer)), out[1] = uint32_t(int32_t(throttle)), out[2] = bits(turn);
      out[3] = uint32_t(jump), out[4] = uint32_t(newMode), out[5] = uint32_t(low), out[6] = uint32_t(high);
      return r;
    }
    case 30: {
      int8_t throttle = int8_t(I(0));
      int32_t jump = I(1);
      e->Elemental::setNextMovePath(throttle, jump);
      out[0] = uint32_t(int32_t(throttle)), out[1] = uint32_t(jump);
      return 0;
    }
    case 31: {
      int8_t steer = int8_t(I(0)), throttle = int8_t(I(1));
      float turn = fl(a[2]);
      int32_t jump = I(3), low = I(4), high = I(5);
      e->Elemental::setControlSettings(steer, throttle, turn, jump, low, high);
      out[0] = uint32_t(int32_t(steer)), out[1] = uint32_t(int32_t(throttle)), out[2] = bits(turn);
      out[3] = uint32_t(jump), out[4] = uint32_t(low), out[5] = uint32_t(high);
      return 0;
    }
    case 32: return e->Elemental::updateMovement(), 0;
    case 33: return e->Elemental::update();
    case 34: out[0] = bits(e->getProbeEffect()); return 0;
    case 36: return e->Elemental::render(), 0;
    case 37: return e->weaponInRange(I(0), fl(a[1]));
    case 38: return e->isWeaponReady(I(0));
    case 39: return e->reduceAmmo(I(0), I(1));
    case 40: return e->deductWeaponShot(I(0), I(1)), 0;
    case 41: return e->reduceAntiMissileAmmo(I(0)), 0;
    case 42: {
      int32_t shot = -7;
      const int32_t r = e->fireAntiMissileSystem(I(0), shot);
      out[0] = uint32_t(shot);
      return r;
    }
    case 43: return e->pilot->updateAttackerStatus(uint32_t(a[0]), fl(a[1])), 0;
    case 35: {
      // Elemental's onScreen, then BigGameObject's on the same camera (its answer and screen position in out[2..4],
      // the elemental's state put back after).
      const int32_t r = e->Elemental::onScreen();
      out[0] = bits(e->screenPos.x), out[1] = bits(e->screenPos.y), out[5] = uint32_t(e->windowsVisible);
      const vector_2d screen = e->screenPos;
      const int32_t visible = e->windowsVisible;
      out[2] = uint32_t(e->BigGameObject::onScreen());
      out[3] = bits(e->screenPos.x), out[4] = bits(e->screenPos.y);
      e->screenPos = screen, e->windowsVisible = visible;
      return r;
    }
  }
  return -0x7777;
}

extern "C" int32_t probe_dl_element(int32_t kind, const void* e, uint32_t* out);
// render's stand-ins: the appearance logs its calls (30 render(depth), 32 recalcBounds, answering emSeen); the scenario's
// sensor shapes are four-word tables of `counts[k]` frames.
namespace {
int32_t emSeen = 0;
Scenario emScenario;
uint8_t emShapes[6][16];
struct LoggingActor : ElementalActor {
  int32_t render(int32_t depth) override {
    log({30, uint32_t(depth)});
    return 0;
  }
  int32_t recalcBounds(Camera*) override {
    log({32});
    return emSeen;
  }
};
_PotentialContact emContacts[64];
int32_t emContactsUsed = 0;
}  // namespace
PROBE void probe_em_swap_actor(Elemental* e) {
  static_assert(sizeof(LoggingActor) == sizeof(ElementalActor));
  alignas(LoggingActor) unsigned char scratch[sizeof(LoggingActor)];
  ::new (static_cast<void*>(scratch)) LoggingActor;
  std::memcpy(static_cast<void*>(e->appearance), scratch, sizeof(void*));
}
// The home team's alignment and id, drawTerrainGrid, the sensor shapes' frame counts (6), what recalcBounds answers,
// the sound system (none, or one with no bites) and useSound; the scenario set.
PROBE void probe_em_render_world(int32_t alignment, int32_t id, int32_t grid, const int32_t* counts, int32_t seen,
                                 int32_t haveSound, int32_t use) {
  static SoundSystem* system = new SoundSystem();
  static bool registered = false;
  if (!registered) {
    sprites::registerTable(emShapes, sizeof emShapes);
    registered = true;
  }
  homeTeam->alignment = alignment, homeTeam->id = id;
  events.drawTerrainGrid = grid;
  for (int k = 0; k < 6; k++) {
    std::memset(emShapes[k], 0, 16);
    std::memcpy(emShapes[k], "1.10", 4);
    std::memcpy(emShapes[k] + 4, &counts[k], 4);
    emScenario.sensorShapes[k] = emShapes[k];
  }
  events.scenario = &emScenario;
  emSeen = seen;
  soundSystem = haveSound != 0 ? system : nullptr;
  useSound = use;
}
// The elemental's contact record: each team's type and tag (3 each).
PROBE void probe_em_contact(Elemental* e, const uint8_t* types, const uint8_t* tags) {
  if (types == nullptr) {
    e->potentialContact = nullptr;
    return;
  }
  _PotentialContact& c = emContacts[emContactsUsed++ % 64];
  c = _PotentialContact{};
  std::memcpy(c.contactType, types, 3);
  std::memcpy(c.tagged, tags, 3);
  e->potentialContact = &c;
}
// The elemental's place on the map (row, col), none at a negative row.
PROBE void probe_em_place(Elemental* e, int32_t row, int32_t col) {
  static _ObjectPosition place;
  if (row < 0) {
    e->objPosition = nullptr;
    return;
  }
  place = _ObjectPosition{};
  place.row = row, place.col = col;
  e->objPosition = &place;
}
// The draw list: groups (depth bits, sortable, count), then elements: 4 a shape element (the sensor shape's number or
// 0xff, then probe_dl_element's words), 8 a line (depth, from, to, color, drawn), 9 another.
PROBE int32_t probe_em_list(uint32_t* out, int32_t room) {
  ElementBuffer& b = *ElementList;
  int32_t n = 0;
  out[n++] = uint32_t(b.numGroups);
  for (int32_t g = 0; g < b.numGroups && n + 3 < room; g++) {
    const ElementGroup& grp = b.groups[g];
    out[n++] = bits(grp.depth), out[n++] = uint32_t(grp.sortable), out[n++] = uint32_t(grp.count);
  }
  out[n++] = uint32_t(b.count);
  for (int32_t i = 0; i < b.count && n + 64 < room; i++) {
    if (const auto* e = dynamic_cast<const LineElement*>(b.elements[i])) {
      out[n++] = 8;
      out[n++] = bits(e->depth), out[n++] = bits(e->from.x), out[n++] = bits(e->from.y);
      out[n++] = bits(e->to.x), out[n++] = bits(e->to.y), out[n++] = uint32_t(e->color), out[n++] = uint32_t(e->drawn);
      continue;
    }
    const auto* v = dynamic_cast<const VFXElement*>(b.elements[i]);
    if (v == nullptr) {
      out[n++] = 9;
      continue;
    }
    out[n++] = 4;
    out[n] = 0xff;
    for (int k = 0; k < 6; k++)
      if (v->shapes == emShapes[k]) out[n] = uint32_t(k);
    n++;
    n += probe_dl_element(4, v, out + n);
  }
  return n;
}

// The anti-missile systems' figures (AntiMissileSystemStats, 4 words) and the Clan system's master id; scenarioTime.
PROBE void probe_em_anti(const int32_t* stats, int32_t clanId, float time) {
  for (int k = 0; k < 4; k++) AntiMissileSystemStats[k / 2][k % 2] = stats[k];
  MasterClanAntiMissileSystemID = clanId;
  events.scenarioTime = time;
}
// A group of `count` elementals, its handleMateFiredWeapon asked for `cause` when called as function 45.
namespace {
MoverGroup emGroup;
}
PROBE void probe_em_group(int32_t count, Elemental** list) {
  emGroup = MoverGroup{};
  emGroup.numMovers = count;
  for (int32_t k = 0; k < count && k < MAX_MOVERGROUP_COUNT; k++) emGroup.movers[k] = list[k];
}
PROBE void probe_em_mate_fired(uint32_t cause) { emGroup.handleMateFiredWeapon(cause); }

// Elemental::fireWeapon's world (MC1-163): its weapon list and the two mech lists (nodes of its own), the scenario's
// sight range and reveal range, what createObject makes (an object of the class asked, from the manager of the test's
// own types), the group it tells, and the body locations a class 2 target has.
namespace {
ObjectQueueNode* efWeapons = nullptr;
ObjectQueueNode* efClan = nullptr;
ObjectQueueNode* efInner = nullptr;
Scenario efScenario;
GameObject* efMade = nullptr;
int32_t efKind = 0;
MoverBodyLocation efBody[8];
}  // namespace
PROBE void probe_ef_world(float sight, float reveal) {
  if (efWeapons == nullptr) {
    efWeapons = ::new ObjectQueueNode("weapons");
    efClan = ::new ObjectQueueNode("clan");
    efInner = ::new ObjectQueueNode("inner");
  }
  weaponList = efWeapons, clanMechList = efClan, innerSphereMechList = efInner;
  efScenario.sightRange = sight, efScenario.field27c = reveal;
  events.scenario = &efScenario;
}
// The members of the clan and Inner Sphere lists (their queueNext chained), or none.
PROBE void probe_ef_lists(int32_t clanCount, Elemental** clan, int32_t innerCount, Elemental** inner) {
  auto link = [](ObjectQueueNode* node, int32_t count, Elemental** list) {
    node->head = node->tail = nullptr;
    for (int32_t k = 0; k < count; k++) {
      list[k]->queueNext = nullptr;
      if (node->tail != nullptr) node->tail->queueNext = list[k];
      else node->head = list[k];
      node->tail = list[k];
    }
  };
  link(efClan, clanCount, clan);
  link(efInner, innerCount, inner);
}
PROBE void probe_ef_unlink(Elemental* e) { e->queueNext = nullptr; }
PROBE void probe_ef_team(Elemental* e, Team* team) { e->team = team; }
PROBE void probe_ef_group(Elemental* e, int32_t on) { e->group = on != 0 ? &emGroup : nullptr; }
// A target's body locations: count of them, the byte at +0x10 of each (none: as it was).
PROBE void probe_ef_body(Elemental* e, int32_t count, const uint8_t* bytes) {
  static MoverBodyLocation* saved = nullptr;
  static int8_t savedCount = 0;
  if (count < 0) {
    e->body = saved, e->numBodyLocations = savedCount;
    return;
  }
  saved = e->body, savedCount = e->numBodyLocations;
  for (int32_t k = 0; k < count && k < 8; k++) efBody[k].field10 = bytes[k];
  e->body = efBody, e->numBodyLocations = int8_t(count);
}
// The weapon fire, createObject making an object of class `kind` (0x12, 0xe, 0x1a) for each type but none (kind 0).
PROBE int32_t probe_ef_fire(Elemental* e, GameObject* target, int32_t kind, const uint64_t* a) {
  static ObjectTypeManager* types = nullptr;
  if (types == nullptr) {
    types = ::new ObjectTypeManager;
    for (uint32_t number : weaponFXTable) {
      if (number == 0xffffffffu || types->find(int32_t(number)) != nullptr) continue;
      auto* type = ::new ObjectType;
      type->objTypeNum = int32_t(number);
      types->add(type);
    }
  }
  efKind = kind, efMade = nullptr;
  ObjectTypeManager* savedTypes = objectTypeManager;
  auto* savedHook = objectTypeHooks.createInstance;
  objectTypeManager = types;
  objectTypeHooks.createInstance = [](ObjectType* type) -> GameObject* {
    GameObject* made = nullptr;
    if (efKind == 0x12) made = ::new Bullet;
    else if (efKind == 0xe) made = ::new Laser;
    else if (efKind == 0x1a) made = ::new ProjectileLaser;
    efMade = made;
    log({9, uint64_t(int64_t(type->objTypeNum)), w(made)});
    return made;
  };
  vector_3d point{fl(a[3]), fl(a[4]), fl(a[5])};
  const int32_t answer = e->fireWeapon(target, fl(a[0]), int32_t(a[1]), int32_t(a[2]), int32_t(a[6]), a[7] != 0 ? &point : nullptr);
  objectTypeManager = savedTypes;
  objectTypeHooks.createInstance = savedHook;
  return answer;
}
PROBE GameObject* probe_ef_made() { return efMade; }
// The weapon list emptied and what was made let go (a laser's watchers).
PROBE void probe_ef_clear() {
  if (auto* laser = dynamic_cast<Laser*>(efMade)) {
    laser->owner.setWatcher(nullptr);
    laser->target.setWatcher(nullptr);
  }
  efMade = nullptr;
  if (efWeapons != nullptr) efWeapons->head = efWeapons->tail = nullptr;
}
// The weapon list's objects: how many, the first.
PROBE int32_t probe_ef_listed(GameObject** first) {
  int32_t n = 0;
  *first = nullptr;
  for (BaseObject* o = efWeapons->head; o != nullptr; o = o->queueNext, ++n)
    if (n == 0) *first = static_cast<GameObject*>(o);
  return n;
}
// The terrain projection and the turn onScreen reads (useOldProject, events.turn).
PROBE void probe_em_project(int32_t old, int32_t turn) { useOldProject = old, events.turn = turn; }

// An elemental's control orders (ElementalControlData): field04, field08, field0c (bits), throttle, field11 as words.
PROBE int32_t probe_em_orders(Elemental* e, int32_t set, int32_t* w) {
  if (e->control == nullptr || e->control->data == nullptr) return -1;
  ElementalControlData* d = static_cast<ElementalControlData*>(e->control->data);
  if (set) {
    d->field04 = w[0], d->field08 = w[1];
    std::memcpy(&d->field0c, &w[2], 4);
    d->throttle = int8_t(w[3]), d->field11 = int8_t(w[4]);
    return 0;
  }
  w[0] = d->field04, w[1] = d->field08;
  std::memcpy(&w[2], &d->field0c, 4);
  w[3] = d->throttle, w[4] = d->field11;
  return 0;
}

// An elemental's actor: gesture, jumpReady, velocity (bits) and jumping as words, read or set.
PROBE int32_t probe_em_actor(Elemental* e, int32_t set, int32_t* w) {
  ElementalActor* a = static_cast<ElementalActor*>(e->appearance);
  if (a == nullptr) return -1;
  if (set) {
    a->gesture = w[0], a->jumpReady = w[1];
    std::memcpy(&a->velocity, &w[2], 4);
    a->jumping = w[3];
    return 0;
  }
  w[0] = a->gesture, w[1] = a->jumpReady;
  std::memcpy(&w[2], &a->velocity, 4);
  w[3] = a->jumping;
  return 0;
}

// A control that does nothing (the original's own would run the pilot's brain): its orders the elemental's.
namespace {
class IdleControl : public Control {
 public:
  int32_t update() override { return 1; }
};
}  // namespace
PROBE void probe_em_standin(Elemental* e) {
  auto* c = ::new (static_cast<uint8_t*>(std::calloc(1, 16 + sizeof(IdleControl))) + 16) IdleControl;  // heapObjectNew's 16-byte header: block 0
  c->object = e;
  c->data = e->control != nullptr ? e->control->data : nullptr;
  e->control = c;
}
