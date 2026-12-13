// The mechs' probe (tests/differential/test_mechs.py): a BattleMech's fields past Mover's in the original's layout,
// its body locations and critical spaces, its functions by number and write's file.
#include <new>
#include "netplayer.h"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <array>
#include <cstring>
#include <cstdio>
#include <string>
#include <map>
#include <vector>

#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Object/artlry.h"
#include "Object/control.h"
#include "Object/debris.h"
#include "Object/elemntl.h"
#include "Object/gvehicl.h"
#include "Object/smoke.h"
#include "mission/scenario.h"
#include "sprite/armactor.h"
#include "Object/mech.h"
#include "Object/mechctrl.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "gui/asystem.h"
#include "gui/aport.h"
#include "gui/awindow.h"
#include "gui/events.h"
#include "main.h"
#include "sprite/gvactor.h"
#include "sprite/mactor.h"
#include "sprite/puactor.h"
#include "iface/iface.h"

#define PROBE extern "C" __attribute__((visibility("default")))

extern "C" int32_t probe_gv_kind(GameObject* o);

namespace {
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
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
// hitInventoryItem's calls (battleMechHooks'): the mech, the item, the amount.
std::vector<uint64_t> bmLog;
// The jets: stand-ins for the original's Jets, each named by its twin (the test's address for it in the original).
struct ProbeJet : BigGameObject {
  static void* operator new(size_t n) { return std::calloc(1, n); }
  static void operator delete(void* p) { std::free(p); }
  uint32_t twin = 0;
  void render() override { bmLog.insert(bmLog.end(), {94, twin, 0, 0}); }
  ~ProbeJet() override;
};
std::map<uint32_t, ProbeJet*> jetByTwin;
std::vector<uint32_t> jetPool;
size_t jetNext = 0;
GameObject* (*createBefore)(ObjectType*) = nullptr;
int32_t hitAnswer = -1;
bool hitStandIn = false, jumpStandIn = false, inventoryStandIn = false, netStandIn = false;
uint64_t floatBits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
// Every test mech's vtable (make_mech's): each stand-in the real function until its probe turns it on.
// hitInventoryItem's (probe_bm_hooks): logged (70, the mech, the item, the amount), 0 back. The jump hooks'
// (probe_bm_jump_hooks): calcHitLocation (75, the mech, the weapon, the source; the test's answer; off again at
// probe_bm_jump_unhook), pilotingCheck (72, the mech, the roll, the modifier), handleWeaponHit (76, the mech, the
// damage, the location; 77, the mech, the cause, the chunk flag; 0 back; both on until probe_bm_unhook). The network's (probe_bm_net_hooks): handleCriticalHit (81, the mech, the location,
// the critical), handleEjection (82, the mech; 0 back).
struct HitStandInMech : BattleMech {
  int32_t calcHitLocation(GameObject* attacker, int32_t weapon, int32_t source, int32_t type) override {
    if (!hitStandIn) return BattleMech::calcHitLocation(attacker, weapon, source, type);
    bmLog.insert(bmLog.end(), {75, reinterpret_cast<uint64_t>(this), uint32_t(weapon), uint32_t(source)});
    return hitAnswer;
  }
  int32_t hitInventoryItem(int32_t item, int amount) override {
    if (!inventoryStandIn) return BattleMech::hitInventoryItem(item, amount);
    bmLog.insert(bmLog.end(), {70, reinterpret_cast<uint64_t>(this), uint64_t(uint32_t(item)), uint64_t(uint32_t(amount))});
    return 0;
  }
  void pilotingCheck(uint32_t roll, float modifier) override {
    if (!jumpStandIn) return BattleMech::pilotingCheck(roll, modifier);
    bmLog.insert(bmLog.end(), {72, reinterpret_cast<uint64_t>(this), roll, floatBits(modifier)});
  }
  int32_t handleWeaponHit(_WeaponShotInfo* shot, int32_t addChunk) override {
    if (!jumpStandIn) return BattleMech::handleWeaponHit(shot, addChunk);
    bmLog.insert(bmLog.end(), {76, reinterpret_cast<uint64_t>(this), floatBits(shot->damage), uint32_t(shot->hitLocation)});
    bmLog.insert(bmLog.end(), {77, reinterpret_cast<uint64_t>(this), uint32_t(shot->masterId), uint32_t(addChunk)});
    return 0;
  }
  void handleCriticalHit(int32_t location, int32_t critical) override {
    if (!netStandIn) return BattleMech::handleCriticalHit(location, critical);
    bmLog.insert(bmLog.end(), {81, reinterpret_cast<uint64_t>(this), uint32_t(location), uint32_t(critical)});
  }
  int32_t handleEjection() override {
    if (!netStandIn) return BattleMech::handleEjection();
    bmLog.insert(bmLog.end(), {82, reinterpret_cast<uint64_t>(this), 0, 0});
    return 0;
  }
};
ProbeJet* makeJet(uint32_t twin) {
  auto* jet = new ProbeJet;
  jet->twin = twin;
  jetByTwin[twin] = jet;
  return jet;
}
ProbeJet::~ProbeJet() {
  bmLog.insert(bmLog.end(), {73, twin, 0, 0});
  jetByTwin.erase(twin);
}
uint32_t twinOf(GameObject* o) {
  if (o == nullptr) return 0;
  auto* jet = dynamic_cast<ProbeJet*>(o);
  return jet != nullptr ? jet->twin : 0xbad0bad0u;
}
GameObject* jetOf(uint32_t twin) {
  if (twin == 0) return nullptr;
  auto it = jetByTwin.find(twin);
  return it != jetByTwin.end() ? it->second : makeJet(twin);
}
std::map<BattleMech*, std::array<float, 256>> heightTables;
int32_t (*collisionBefore)(ObjectType*, GameObject*, GameObject*) = nullptr;
std::map<const float*, uint32_t> heightTwins;
GameObject* createJet(ObjectType* type) {
  if (type->objTypeNum != 0x1c6) return createBefore != nullptr ? createBefore(type) : nullptr;
  const uint32_t twin = jetNext < jetPool.size() ? jetPool[jetNext++] : 0xbad1bad1u;
  return makeJet(twin);
}
}  // namespace

// The smokes: stand-ins for the original's (the test's blocks), each named by its twin; update (91) and the delete (92)
// logged with it.
namespace {
struct ProbeSmoke : Smoke {
  static void* operator new(size_t n) { return std::calloc(1, n); }
  static void operator delete(void*) {}  // (kept: a slot's pointer names its twin after the delete)
  uint32_t twin = 0;
  int32_t update() override {
    bmLog.insert(bmLog.end(), {91, twin, 0, 0});
    return 1;
  }
  void render() override { bmLog.insert(bmLog.end(), {93, twin, 0, 0}); }
  ~ProbeSmoke() override;
};
std::map<uint32_t, ProbeSmoke*> smokeByTwin;
std::map<const GameObject*, uint32_t> smokeTwins;
ProbeSmoke::~ProbeSmoke() {
  bmLog.insert(bmLog.end(), {92, twin, 0, 0});
  smokeByTwin.erase(twin);
}
uint32_t smokeTwinOf(GameObject* o) {
  if (o == nullptr) return 0;
  auto it = smokeTwins.find(o);
  return it != smokeTwins.end() ? it->second : 0xbad2bad2u;
}
GameObject* smokeOf(uint32_t twin) {
  if (twin == 0) return nullptr;
  auto it = smokeByTwin.find(twin);
  if (it != smokeByTwin.end()) return it->second;
  auto* puff = new ProbeSmoke;
  puff->twin = twin;
  smokeByTwin[twin] = puff;
  smokeTwins[puff] = twin;
  return puff;
}
}  // namespace

// 15 for a BattleMech, else the vehicles' probe's kinds.
PROBE int32_t probe_bm_kind(GameObject* o) {
  return dynamic_cast<BattleMech*>(o) != nullptr ? 15 : probe_gv_kind(o);
}

// The fields from +0x8a0 (0xb8 bytes): the status window 1 when set; the name at +0x938 its block's address in
// systemHeap.
PROBE void probe_bm_tail(BattleMech* m, uint8_t* out) {
  std::memset(out, 0, 0xb8);
  out[0x00] = m->mechClass;
  put(out, 0x04, m->chassisBR);
  put(out, 0x08, m->legStatus), put(out, 0x09, m->torsoStatus);
  out[0x0a] = m->armActuator[0], out[0x0b] = m->armActuator[1];
  out[0x0c] = m->legActuator[0], out[0x0d] = m->legActuator[1];
  out[0x0e] = m->gyro, out[0x0f] = m->numJumpJets;
  put(out, 0x10, m->field8b0), put(out, 0x14, m->jumping), put(out, 0x18, m->jumpGoal);
  put(out, 0x24, m->field8c4);
  put(out, 0x28, m->field8c8), put(out, 0x2c, m->field8cc), put(out, 0x30, m->field8d0);
  put(out, 0x34, m->field8d4), put(out, 0x38, m->field8d8), put(out, 0x3c, m->field8dc);
  put(out, 0x40, m->torsoRotation), put(out, 0x44, m->rightArmRotation), put(out, 0x48, m->leftArmRotation);
  put(out, 0x4c, m->field8ec), put(out, 0x50, m->field8f0);
  put(out, 0x54, uint32_t(m->statusWindow != nullptr));
  put(out, 0x58, m->field8f8);
  for (int32_t i = 0; i < 4; i++) {
    put(out, 0x5c + 4 * i, smokeTwinOf(m->smoke[i]));
    put(out, 0x6c + 4 * i, m->smokeHotSpot[i]);
    put(out, 0x7c + 4 * i, m->smokeTime[i]);
  }
  put(out, 0x8c, twinOf(m->jets[0])), put(out, 0x90, twinOf(m->jets[1])), put(out, 0x94, m->maxTargetDamage);
  put(out, 0x98, m->ifaceString != nullptr ? systemHeap->addressOf(m->ifaceString) : 0u);
  put(out, 0x9c, m->pilotId), put(out, 0xa0, m->captureable), put(out, 0xa4, m->notMineYet);
  put(out, 0xa8, m->field948), put(out, 0xac, m->descIndex), put(out, 0xb0, m->nameIndex);
  put(out, 0xb4, m->nameVariant);
}
// The same set (the name and the status window kept: the test never sets them).
PROBE void probe_bm_set_tail(BattleMech* m, const uint8_t* in) {
  m->mechClass = in[0x00];
  m->chassisBR = at<int32_t>(in, 0x04);
  m->legStatus = at<int8_t>(in, 0x08), m->torsoStatus = at<int8_t>(in, 0x09);
  m->armActuator[0] = in[0x0a], m->armActuator[1] = in[0x0b];
  m->legActuator[0] = in[0x0c], m->legActuator[1] = in[0x0d];
  m->gyro = in[0x0e], m->numJumpJets = in[0x0f];
  m->field8b0 = at<float>(in, 0x10), m->jumping = at<int32_t>(in, 0x14), m->jumpGoal = at<vector_3d>(in, 0x18);
  m->field8c4 = at<float>(in, 0x24);
  m->field8c8 = at<int32_t>(in, 0x28), m->field8cc = at<int32_t>(in, 0x2c), m->field8d0 = at<int32_t>(in, 0x30);
  m->field8d4 = at<int32_t>(in, 0x34), m->field8d8 = at<int32_t>(in, 0x38), m->field8dc = at<int32_t>(in, 0x3c);
  m->torsoRotation = at<float>(in, 0x40), m->rightArmRotation = at<float>(in, 0x44);
  m->leftArmRotation = at<float>(in, 0x48);
  m->field8ec = at<int32_t>(in, 0x4c), m->field8f0 = at<int32_t>(in, 0x50);
  m->field8f8 = at<float>(in, 0x58);
  for (int32_t i = 0; i < 4; i++) {
    m->smoke[i] = smokeOf(at<uint32_t>(in, 0x5c + 4 * i));
    m->smokeHotSpot[i] = at<uint32_t>(in, 0x6c + 4 * i);
    m->smokeTime[i] = at<float>(in, 0x7c + 4 * i);
  }
  m->jets[0] = jetOf(at<uint32_t>(in, 0x8c)), m->jets[1] = jetOf(at<uint32_t>(in, 0x90)), m->maxTargetDamage = at<float>(in, 0x94);
  m->pilotId = at<int32_t>(in, 0x9c), m->captureable = at<int32_t>(in, 0xa0), m->notMineYet = at<int32_t>(in, 0xa4);
  m->field948 = at<int32_t>(in, 0xa8), m->descIndex = at<int32_t>(in, 0xac), m->nameIndex = at<int32_t>(in, 0xb0);
  m->nameVariant = at<int32_t>(in, 0xb4);
}

// Body location i in the original's 20 bytes: the first two words, the critical spaces' presence (+8), the
// structure left (+0xc), the hot spot (+0x10), the most (+0x11) and the state (+0x12).
PROBE void probe_bm_body(BattleMech* m, int32_t i, uint8_t* out) {
  std::memset(out, 0, 0x14);
  const MoverBodyLocation& b = m->body[i];
  std::memcpy(out, b.field00, 8);
  put(out, 0x08, b.data != nullptr ? 1u : 0u);
  put(out, 0x0c, b.curStructure);
  out[0x10] = b.field10, out[0x11] = b.maxStructure, out[0x12] = b.state;
}
// Location i's critical spaces' block's address in objectCache (0 none).
PROBE uint32_t probe_bm_spaces(BattleMech* m, int32_t i) {
  return m->body[i].data != nullptr ? objectCache->addressOf(m->body[i].data) : 0u;
}
// Location i's critical spaces' bytes (NumLocationCriticalSpaces[i] records of 8); 0 back when it has none.
PROBE int32_t probe_bm_crit(BattleMech* m, int32_t i, uint8_t* out) {
  if (m->body[i].data == nullptr) return 0;
  std::memcpy(out, m->body[i].data, size_t(NumLocationCriticalSpaces[i]) * 8);
  return 1;
}
// The same bytes set (the heap's padding the test settles).
PROBE void probe_bm_set_crit(BattleMech* m, int32_t i, const uint8_t* in) {
  if (m->body[i].data != nullptr) std::memcpy(m->body[i].data, in, size_t(NumLocationCriticalSpaces[i]) * 8);
}
// The armor's 0x58 bytes (0 back when it has none), and the same set.
PROBE int32_t probe_bm_armor_bytes(BattleMech* m, uint8_t* out) {
  if (m->armor == nullptr) return 0;
  std::memcpy(out, m->armor, 0x58);
  return 1;
}
PROBE void probe_bm_set_armor_bytes(BattleMech* m, const uint8_t* in) {
  if (m->armor != nullptr) std::memcpy(m->armor, in, 0x58);
}
// The same set, and the first two words (the profile's CASE, the space used).
PROBE void probe_bm_set_body(BattleMech* m, int32_t i, const uint8_t* in) {
  MoverBodyLocation& b = m->body[i];
  std::memcpy(b.field00, in, 8);
  b.curStructure = at<float>(in, 0x0c);
  b.field10 = in[0x10], b.maxStructure = in[0x11], b.state = in[0x12];
}

// A plate of the armor (the 8-byte records at +0x10c).
PROBE void probe_bm_armor(BattleMech* m, int32_t k, float cur, int32_t maximum) {
  auto* plate = static_cast<MoverArmorLocation*>(m->armor) + k;
  plate->cur = cur;
  plate->max = uint8_t(maximum);
}

// hitInventoryItem's stand-in on (HitStandInMech).
PROBE void probe_bm_hooks() { inventoryStandIn = true; }
PROBE void probe_bm_unhook() {
  battleMechHooks = BattleMechHooks{};
  hitStandIn = jumpStandIn = inventoryStandIn = netStandIn = false;
}
// The jump's and the mines' stand-ins, each logged: HitStandInMech's (72, 75, 76, 77), Jet::setOwner (74, the owner,
// the jet's twin), a mine chunk (78, the row, the column, the side, size and kind), a mech type's handleCollision
// (79, the collidee; 80, the collider), answering 0; a Jet's delete (73, its twin).
// The JetType's instances: ProbeJets, their twins the pool's in turn; other types as before.
PROBE void probe_bm_jump_hooks(const uint32_t* pool, int32_t n, int32_t hit) {
  jetPool.assign(pool, pool + n);
  jetNext = 0;
  hitAnswer = hit;
  battleMechHooks.setJetOwner = [](GameObject* jet, BaseObject* owner) {
    bmLog.insert(bmLog.end(), {74, reinterpret_cast<uint64_t>(owner), twinOf(jet), 0});
  };
  hitStandIn = jumpStandIn = true;
  artilleryHooks.addMineChunk = [](int32_t row, int32_t col, int32_t side, int32_t size, int32_t kind) {
    bmLog.insert(bmLog.end(), {78, uint32_t(row), uint32_t(col), uint32_t(side * 256 + size * 16 + kind)});
  };
  collisionBefore = objectTypeHooks.handleCollision;
  objectTypeHooks.handleCollision = [](ObjectType*, GameObject* collidee, GameObject* collider) -> int32_t {
    bmLog.insert(bmLog.end(), {79, reinterpret_cast<uint64_t>(collidee), 0, 0, 80, reinterpret_cast<uint64_t>(collider), 0, 0});
    return 0;
  };
  if (objectTypeHooks.createInstance != createJet) createBefore = objectTypeHooks.createInstance;
  objectTypeHooks.createInstance = createJet;
}
// The original's address for the probe's height table, 0 for another.
PROBE uint32_t probe_bm_heights_twin(const float* table) {
  auto it = heightTwins.find(table);
  return it != heightTwins.end() ? it->second : 0;
}
// The network's stand-ins, each logged: HitStandInMech's (81, 82), DebugStatusChunk (83 and 84 the first chunk's words, 85 and 86 the second's: field04, field08,
// field0c; field1a and field1c, field20, field24); the roster's size MPlayer answers.
namespace {
int32_t bmRoster = 0;
void statusWords(uint64_t first, const StatusChunk* c) {
  bmLog.insert(bmLog.end(), {first, uint32_t(c->field04), c->field08, uint32_t(c->field0c), first + 1,
                             uint32_t(uint16_t(c->field1a)) << 16 | uint16_t(c->field1c), uint32_t(c->field20),
                             uint32_t(c->field24)});
}
}  // namespace
PROBE void probe_bm_net_hooks() {
  netStandIn = true;
  statusChunkHooks.debugStatusChunk = [](StatusChunk* a, StatusChunk* b) {
    statusWords(83, a);
    statusWords(85, b);
  };
}
PROBE void probe_bm_net_unhook() {
  netStandIn = false;
  statusChunkHooks.debugStatusChunk = statusChunkDebug;
}
PROBE void probe_bm_roster(int32_t n) {
  bmRoster = n;
  testMultiPlayer().numMovers = n;
}
PROBE void probe_bm_jump_unhook() {
  hitStandIn = false;
  objectTypeHooks.handleCollision = collisionBefore;
  artilleryHooks.addMineChunk = networkAddMineChunk;
  objectTypeHooks.createInstance = createBefore;
  createBefore = nullptr;
}
// The mech's block and vertex.
PROBE void probe_bm_block(BattleMech* m, int32_t* out) { m->getBlockAndVertexNumber(out[0], out[1]); }
// objectList's list of that name (the first, as findList answers).
PROBE ObjectQueueNode* probe_bm_find_list(const char* name) { return objectList->findList(name); }
// A list's objects taken off it (their next links cleared), the list left empty.
PROBE void probe_bm_list_clear(ObjectQueueNode* list) {
  for (BaseObject* o = list->head; o != nullptr;) {
    BaseObject* next = o->queueNext;
    o->queueNext = nullptr;
    o = next;
  }
  list->head = list->tail = nullptr;
}
// calcHitLocation's answer.
PROBE void probe_bm_hit_answer(int32_t hit) { hitAnswer = hit; }
// The actor's jump heights: n of them (the probe's own table for the mech, the original's at twin), or none.
PROBE void probe_bm_heights(BattleMech* m, const float* values, int32_t n, uint32_t twin) {
  auto* a = static_cast<MechActor*>(m->appearance);
  if (a == nullptr) return;
  if (n <= 0) {
    a->jumpHeights = nullptr;
    return;
  }
  std::array<float, 256>& table = heightTables[m];
  std::memcpy(table.data(), values, sizeof(float) * size_t(n < 256 ? n : 256));
  heightTwins[table.data()] = twin;
  a->jumpHeights = table.data();
}

// The globals the movement reads: the frame's length, the clock, MoveMarginOfError, a mech's FireArc; quiet 1: a
// SoundSystem with useSound 0 (playDigitalSample answers at once), 0: none.
PROBE void probe_bm_world(float frameLength, float clock, float margin0, float margin1, float fireArc,
                          int32_t quiet) {
  static SoundSystem* still = nullptr;
  FireArc[0] = fireArc;
  shell.frameLength = frameLength;
  events.scenarioTime = clock;
  MoveMarginOfError[0] = margin0;
  MoveMarginOfError[1] = margin1;
  if (quiet != 0) {
    if (still == nullptr) still = new SoundSystem;
    useSound = 0;
    soundSystem = still;
  } else {
    soundSystem = nullptr;
  }
}

// The orders (MechControlData) from +4 in the original's 0x24 bytes (+0x0d..+0x0f 0); 0 back with none.
PROBE int32_t probe_bm_orders(BattleMech* m, int32_t set, uint8_t* img) {
  if (m->control == nullptr || m->control->data == nullptr) return 0;
  auto* d = static_cast<MechControlData*>(m->control->data);
  if (set != 0) {
    d->flags = at<uint32_t>(img, 0);
    d->field08 = at<int8_t>(img, 4), d->throttle = at<int8_t>(img, 5), d->field0a = at<int8_t>(img, 6);
    d->field0b = at<int8_t>(img, 7), d->field0c = at<int8_t>(img, 8);
    d->gestureGoal = at<int32_t>(img, 0xc), d->field14 = at<int32_t>(img, 0x10), d->field18 = at<int32_t>(img, 0x14);
    d->field1c = at<int32_t>(img, 0x18), d->field20 = at<int32_t>(img, 0x1c), d->field24 = at<int32_t>(img, 0x20);
    return 1;
  }
  std::memset(img, 0, 0x24);
  put(img, 0, d->flags);
  put(img, 4, d->field08), put(img, 5, d->throttle), put(img, 6, d->field0a), put(img, 7, d->field0b);
  put(img, 8, d->field0c);
  put(img, 0xc, d->gestureGoal), put(img, 0x10, d->field14), put(img, 0x14, d->field18), put(img, 0x18, d->field1c);
  put(img, 0x1c, d->field20), put(img, 0x20, d->field24);
  return 1;
}

// The actor's gesture, goal, state, jumping, jumpReady, inTransition, goalSet, airborne and frames[0]; 0 back with
// none.
PROBE int32_t probe_bm_actor(BattleMech* m, int32_t set, int32_t* w) {
  auto* a = static_cast<MechActor*>(m->appearance);
  if (a == nullptr) return 0;
  int32_t* f[] = {&a->gesture,      &a->goal,    &a->state,    &a->jumping,  &a->jumpReady,
                  &a->inTransition, &a->goalSet, &a->airborne, &a->frames[0]};
  for (int k = 0; k < 9; ++k) {
    if (set != 0)
      *f[k] = w[k];
    else
      w[k] = *f[k];
  }
  return 1;
}
// The log's words, up to n; then cleared. Its length back.
PROBE int32_t probe_bm_log(uint64_t* out, int32_t n) {
  const int32_t len = int32_t(bmLog.size());
  for (int32_t i = 0; i < len && i < n; ++i) out[i] = bmLog[size_t(i)];
  bmLog.clear();
  return len;
}

// write's bytes: the mech written to a new file at path.
PROBE int32_t probe_bm_write(BattleMech* m, const char* path) {
  File f;
  if (f.create(path) != 0) return -0x7778;
  const int32_t r = m->BattleMech::write(&f);
  f.close();
  return r;
}

// The mech's functions by number (test_mechs.py's FUNCTIONS); a's words in, out's words back.
PROBE int32_t probe_bm_call(BattleMech* m, int32_t fn, const uint64_t* a, uint64_t* out) {
  auto I = [&](int k) { return int32_t(uint32_t(a[k])); };
  auto P = [&](int k) { return reinterpret_cast<void*>(a[k]); };
  auto F = [&](int k) {
    float f;
    const uint32_t u = uint32_t(a[k]);
    std::memcpy(&f, &u, 4);
    return f;
  };
  switch (fn) {
    case 0: return m->BattleMech::init(), 0;
    case 1: return m->BattleMech::init(static_cast<ObjectType*>(P(0)));
    case 2: return m->BattleMech::init(static_cast<FitIniFile*>(P(0)));
    case 3: return m->BattleMech::setControl(uint32_t(a[0]), uint32_t(a[1]), 0);
    case 4: return m->BattleMech::calcCV(I(0));
    case 5: return m->BattleMech::destroy(), 0;
    case 6: return m->damageLoadedComponents(), 0;
    case 7: {
      const vector_3d p = m->BattleMech::getPositionFromHS(uint32_t(a[0]));
      out[0] = bits(p.x), out[1] = bits(p.y), out[2] = bits(p.z);
      return 0;
    }
    case 8: return m->BattleMech::getIfaceName() == m->ifaceString ? 1 : 0;
    case 9: return m->BattleMech::isCrippled();
    case 10: out[0] = bits(m->BattleMech::getWeaponHeat(I(0))); return 0;
    case 11: return m->BattleMech::canMove();
    case 12: return m->BattleMech::canJump();
    case 13: return m->BattleMech::canPowerUp();
    case 14: out[0] = bits(m->BattleMech::calcMaxTargetDamage()); return 0;
    case 15: return m->setTeam(static_cast<Team*>(P(0)));
    case 16: return m->BattleMech::init(static_cast<File*>(P(0)));
    case 18: out[0] = bits(float(m->frame.myAcos(F(0)))); return 0;
    case 20: return m->pivotTo();
    case 21: return m->updateMoveStateGoal(), 0;
    case 22: {  // steer, throttle, turn, gesture, newMode, low, high
      int8_t steer = int8_t(a[0]), throttle = int8_t(a[1]);
      float turn = F(2);
      int32_t gesture = I(3), newMode = I(4), low = I(5), high = I(6);
      const int32_t r = m->updateMovePath(steer, throttle, turn, gesture, newMode, low, high);
      out[0] = uint8_t(steer), out[1] = uint8_t(throttle), out[2] = bits(turn), out[3] = uint32_t(gesture);
      out[4] = uint32_t(newMode), out[5] = uint32_t(low), out[6] = uint32_t(high);
      return r;
    }
    case 25: {  // steer, throttle, turn, gesture, low, high
      int8_t steer = int8_t(a[0]), throttle = int8_t(a[1]);
      float turn = F(2);
      int32_t gesture = I(3), low = I(4), high = I(5);
      m->setControlSettings(steer, throttle, turn, gesture, low, high);
      out[0] = uint8_t(steer), out[1] = uint8_t(throttle), out[2] = bits(turn), out[3] = uint32_t(gesture);
      out[4] = uint32_t(low), out[5] = uint32_t(high);
      return 0;
    }
    case 23: {
      int8_t throttle = int8_t(a[0]);
      int32_t gesture = I(1);
      m->setNextMovePath(throttle, gesture);
      out[0] = uint8_t(throttle), out[1] = uint32_t(gesture);
      return 0;
    }
    case 24: return m->updateTorso(F(0)), 0;
    case 26: return m->BattleMech::updateMovement(), 0;
    case 27: return m->BattleMech::getSpeedState();
    case 28: return m->BattleMech::getBodyState();
    case 29: out[0] = bits(m->BattleMech::calcMaxSpeed()); return 0;
    case 30: out[0] = bits(m->BattleMech::calcSlowSpeed()); return 0;
    case 31: out[0] = bits(m->BattleMech::calcModerateSpeed()); return 0;
    case 33: return m->updateJump();
    case 34: {
      const vector_3d p = m->getJumpPosition(I(0));
      out[0] = bits(p.x), out[1] = bits(p.y), out[2] = bits(p.z);
      return 0;
    }
    case 35: return m->startJump({F(0), F(1), F(2)});
    case 36: {
      vector_3d goal{-7.0f, -7.0f, -7.0f};
      const int32_t r = m->BattleMech::isJumping(a[0] != 0 ? &goal : nullptr);
      out[0] = bits(goal.x), out[1] = bits(goal.y), out[2] = bits(goal.z);
      return r;
    }
    case 37: {
      int32_t offsets = -7, cost = -7;
      out[0] = bits(m->BattleMech::getJumpRange(a[0] != 0 ? &offsets : nullptr, a[1] != 0 ? &cost : nullptr));
      out[1] = uint32_t(offsets), out[2] = uint32_t(cost);
      return 0;
    }
    case 38: return m->createJumpFX(), 0;
    case 39: return m->endJumpFX(), 0;
    case 40: return m->BattleMech::crashAvoidanceSystem();
    case 41: return m->BattleMech::mineCheck(), 0;
    case 42: return m->BattleMech::handleStaticCollision(), 0;
    case 43: {  // steer, throttle, turn, gesture, newMode, low, high
      int8_t steer = int8_t(a[0]), throttle = int8_t(a[1]);
      float turn = F(2);
      int32_t gesture = I(3), newMode = I(4), low = I(5), high = I(6);
      const int32_t r = m->netUpdateMovePath(steer, throttle, turn, gesture, newMode, low, high);
      out[0] = uint8_t(steer), out[1] = uint8_t(throttle), out[2] = bits(turn), out[3] = uint32_t(gesture);
      out[4] = uint32_t(newMode), out[5] = uint32_t(low), out[6] = uint32_t(high);
      return r;
    }
    case 44: return m->BattleMech::netUpdateMovement(), 0;
    case 45: return m->BattleMech::buildStatusChunk();
    case 46: return m->BattleMech::handleStatusChunk(I(0), uint32_t(a[1]));
    case 47: return m->BattleMech::buildMoveChunk();
    case 48: return m->BattleMech::handleMoveChunk(uint32_t(a[0]));
    case 49: return m->BattleMech::updateCriticalHitChunks(I(0));
    case 50: return m->BattleMech::update();
    case 32: {
      int32_t state = -7, percent = -7;
      const int32_t r = m->BattleMech::calcSpriteSpeed(F(0), uint32_t(a[1]), state, percent);
      out[0] = uint32_t(state), out[1] = uint32_t(percent);
      return r;
    }
  }
  return -0x7777;
}

// ---- BattleMech::update (MC1-130): the idle control (its update answers the test's word), onScreen's answer,
// isRevealed's (the mech's vtable swapped), the scenario's god mode and sight range, footPrints, WarpFactor; the hooks,
// each logged: Jet::update (87, the jet's twin), InterfaceObject::RemoveMech (88, the part id), the type's
// handleDestruction (89, the collidee), an arm's piece made by createObject (90, the type number).
namespace {
int32_t bmControlAnswer = 1;
int32_t bmScreen = 0;
int32_t bmRevealed = 0;
Scenario bmScenario;
class BmIdleControl : public Control {
 public:
  int32_t update() override { return bmControlAnswer; }
};
struct RevealingMech : HitStandInMech {
  int32_t isRevealed() override { return bmRevealed; }
  int32_t onScreen() override { return bmScreen; }
};
template <class Derived, class Base>
void takeMechVtable(Base* object) {
  static_assert(sizeof(Derived) == sizeof(Base));
  alignas(Derived) unsigned char scratch[sizeof(Derived)];
  ::new (static_cast<void*>(scratch)) Derived;
  std::memcpy(static_cast<void*>(object), scratch, sizeof(void*));
}
struct ProbeDebris : Debris {
  static void* operator new(size_t n) { return std::calloc(1, n); }
  static void operator delete(void* p) { std::free(p); }
  uint32_t twin = 0;
};
constexpr int32_t kArmA = 0x7f01, kArmB = 0x7f02;
std::vector<uint32_t> debrisPool;
size_t debrisNext = 0;
std::vector<ProbeDebris*> debrisMade;
DebrisType bmArmType;
ObjectType* bmArmTypes[2] = {};
GameObject* (*updateCreateBefore)(ObjectType*) = nullptr;
int32_t (*destructionBefore)(ObjectType*, GameObject*, GameObject*) = nullptr;
Scenario* scenarioBefore = nullptr;
GameObject* createForUpdate(ObjectType* type) {
  if (type->objTypeNum != kArmA && type->objTypeNum != kArmB)
    return updateCreateBefore != nullptr ? updateCreateBefore(type) : nullptr;
  bmLog.insert(bmLog.end(), {90, uint32_t(type->objTypeNum), 0, 0});
  auto* piece = new ProbeDebris;
  piece->objectType = &bmArmType;
  piece->appearance = new ArmAppearance;
  piece->twin = debrisNext < debrisPool.size() ? debrisPool[debrisNext++] : 0xbad3bad3u;
  debrisMade.push_back(piece);
  return piece;
}
}  // namespace
PROBE void probe_bm_update_hooks(const uint32_t* pool, int32_t n) {
  debrisPool.assign(pool, pool + n);
  debrisNext = 0;
  battleMechHooks.updateJet = [](GameObject* jet) -> int32_t {
    bmLog.insert(bmLog.end(), {87, twinOf(jet), 0, 0});
    return 1;
  };
  interfaceHooks.called = [](uint32_t address, int32_t partId, int32_t, int32_t, int32_t) {
    if (address == 0x6d05f0) bmLog.insert(bmLog.end(), {88, uint32_t(partId), 0, 0});
  };
  destructionBefore = objectTypeHooks.handleDestruction;
  objectTypeHooks.handleDestruction = [](ObjectType*, GameObject* collidee, GameObject*) -> int32_t {
    bmLog.insert(bmLog.end(), {89, reinterpret_cast<uint64_t>(collidee), 0, 0});
    return 0;
  };
  updateCreateBefore = objectTypeHooks.createInstance;
  objectTypeHooks.createInstance = createForUpdate;
  for (int32_t k = 0; k < 2; k++) {
    if (bmArmTypes[k] == nullptr) {
      bmArmTypes[k] = ::new ObjectType;
      bmArmTypes[k]->objTypeNum = k == 0 ? kArmA : kArmB;
      objectTypeManager->add(bmArmTypes[k]);
    }
  }
  scenarioBefore = events.scenario;
  events.scenario = &bmScenario;
}
PROBE void probe_bm_update_unhook() {
  battleMechHooks.updateJet = nullptr;
  interfaceHooks.called = nullptr;
  objectTypeHooks.handleDestruction = destructionBefore;
  objectTypeHooks.createInstance = updateCreateBefore;
  events.scenario = scenarioBefore;
}
// The walker given the idle control (its orders kept) and the revealing vtable; its type's arm pieces the test's.
PROBE void probe_bm_update_mech(BattleMech* m) {
  auto* c = ::new (static_cast<uint8_t*>(std::calloc(1, 16 + sizeof(BmIdleControl))) + 16) BmIdleControl;  // heapObjectNew's 16-byte header: block 0
  c->object = m;
  c->data = m->control != nullptr ? m->control->data : nullptr;
  m->control = c;
  takeMechVtable<RevealingMech>(m);
  auto* type = static_cast<BattleMechType*>(m->objectType);
  type->rightArmPiece = kArmA, type->leftArmPiece = kArmB;
  type->explosionObject = -1;
}
// The walker given calcHitLocation's stand-in (the jump hooks').
PROBE void probe_bm_hit_stand_in(BattleMech* m) { takeMechVtable<HitStandInMech>(m); }
// The world update reads: f the sight range, WarpFactor, the arms' yaw and its range; i the control's answer,
// onScreen's, isRevealed's, god mode, footPrints.
PROBE void probe_bm_update_world(const float* f, const int32_t* i) {
  bmScenario.sightRange = f[0];
  WarpFactor = f[1];
  bmArmType.armFallYaw = f[2], bmArmType.armFallYawRange = f[3];
  bmControlAnswer = i[0], bmScreen = i[1], bmRevealed = i[2];
  bmScenario.godMode = uint8_t(i[3]);
  footPrints = uint8_t(i[4]);
}
// A smoke stand-in for the twin, made or reset: no owner, its place and speed made (zeros), the hot spot and depth 0.
PROBE void probe_bm_smoke_reset(uint32_t twin) {
  auto* puff = static_cast<ProbeSmoke*>(smokeOf(twin));
  puff->owner = nullptr;
  puff->ownerHotSpot = 0;
  puff->depth = 0;
  if (puff->ownerPosition == nullptr) puff->ownerPosition = new vector_3d{};
  if (puff->ownerVelocity == nullptr) puff->ownerVelocity = new vector_3d{};
  *puff->ownerPosition = {}, *puff->ownerVelocity = {};
}
// A live smoke's owner (null: none, or no such smoke: -1 in ints[0]), its place and speed (6 floats), hot spot and depth.
PROBE void* probe_bm_smoke_get(uint32_t twin, float* out, int32_t* ints) {
  auto it = smokeByTwin.find(twin);
  if (it == smokeByTwin.end()) {
    ints[0] = -1;
    return nullptr;
  }
  ProbeSmoke* puff = it->second;
  out[0] = puff->ownerPosition->x, out[1] = puff->ownerPosition->y, out[2] = puff->ownerPosition->z;
  out[3] = puff->ownerVelocity->x, out[4] = puff->ownerVelocity->y, out[5] = puff->ownerVelocity->z;
  ints[0] = int32_t(puff->ownerHotSpot), ints[1] = puff->depth;
  return puff->owner;
}
// The pieces made since the last ask: each one's twin, place, speed and frame (15 floats), paint; on the first list.
PROBE int32_t probe_bm_debris(int32_t k, uint32_t* twin, float* out, int32_t* paint, int32_t* listed) {
  if (k < 0 || k >= int32_t(debrisMade.size())) return 0;
  ProbeDebris* d = debrisMade[k];
  *twin = d->twin;
  const float f[15] = {d->position.x, d->position.y, d->position.z, d->velocity.x, d->velocity.y, d->velocity.z,
                       d->frame.i.x, d->frame.i.y, d->frame.i.z, d->frame.j.x, d->frame.j.y, d->frame.j.z,
                       d->frame.k.x, d->frame.k.y, d->frame.k.z};
  std::memcpy(out, f, sizeof f);
  *paint = d->appearance != nullptr ? d->appearance->paletteIndex : -7;
  *listed = 0;
  if (objectList != nullptr && objectList->head != nullptr)
    for (BaseObject* o = objectList->head->head; o != nullptr; o = o->queueNext) {
      if (o == d) *listed = 1;
    }
  return 1;
}

// The actor's words update reads past probe_bm_actor's: flips[0], lastFrameHeld, paletteIndex, jumpDirection (3 floats'
// bits), leftArmGone, rightArmGone, destroyed.
PROBE int32_t probe_bm_actor_more(BattleMech* m, int32_t set, int32_t* w) {
  auto* a = static_cast<MechActor*>(m->appearance);
  if (a == nullptr) return 0;
  void* f[] = {&a->flips[0], &a->lastFrameHeld, &a->paletteIndex, &a->jumpDirection.x, &a->jumpDirection.y,
               &a->jumpDirection.z, &a->leftArmGone, &a->rightArmGone, &a->destroyed};
  for (int k = 0; k < 9; ++k) {
    if (set != 0)
      std::memcpy(f[k], &w[k], 4);
    else
      std::memcpy(&w[k], f[k], 4);
  }
  return 1;
}
// The pieces made taken off the first list again.
PROBE void probe_bm_debris_unlist() {
  if (objectList == nullptr || objectList->head == nullptr) return;
  ObjectQueueNode* node = objectList->head;
  BaseObject* last = nullptr;
  BaseObject* o = node->head;
  node->head = nullptr;
  while (o != nullptr) {
    BaseObject* next = o->queueNext;
    bool piece = false;
    for (ProbeDebris* d : debrisMade) piece = piece || o == d;
    if (!piece) {
      if (last == nullptr)
        node->head = o;
      else
        last->queueNext = o;
      last = o;
    }
    o = next;
  }
  if (last != nullptr) last->queueNext = nullptr;
  node->tail = last;
}
PROBE void probe_bm_debris_clear() { debrisMade.clear(); }

// ---- BattleMech drawn (MC1-131): isRevealed's answer the test's, the actor's render (95, the depth) and recalcBounds (96; it answers the test's
// word), the smoke's render (93) and the jets' (94), the windows' calls (45 destroy, 44 addChild, 43 draw, 42
// setBackColor and the color), all in bmLog with their stand-in's number.
namespace {
int32_t brSeen = 0, brRevealed = 0;
float brExpected = 0;
ObjectQueueNode* brClan = nullptr;
ObjectQueueNode* brInner = nullptr;
struct RevealedMech : HitStandInMech {
  int32_t isRevealed() override { return brRevealed; }
  float calcExpectedTargetDamage(GameObject* target) override {
    bmLog.insert(bmLog.end(), {92, reinterpret_cast<uint64_t>(target), 0, 0});
    return brExpected;
  }
};
struct LoggingMechActor : MechActor {
  int32_t render(int32_t depth) override {
    bmLog.insert(bmLog.end(), {95, uint32_t(depth), 0, 0});
    return 0;
  }
  int32_t recalcBounds(Camera*) override {
    bmLog.insert(bmLog.end(), {96, 0, 0, 0});
    return brSeen;
  }
};
struct BrWindow : aObject {
  int32_t id = 0;
  void destroy() override { bmLog.insert(bmLog.end(), {45, uint32_t(id), 0, 0}); }
  void addChild(aObject*) override { bmLog.insert(bmLog.end(), {44, uint32_t(id), 0, 0}); }
  void draw() override { bmLog.insert(bmLog.end(), {43, uint32_t(id), 0, 0}); }
  void setBackColor(int32_t color) override { bmLog.insert(bmLog.end(), {42, uint32_t(id), uint32_t(color), 0}); }
};
BrWindow* const brWindows = new BrWindow[3];
}  // namespace
// The mech's actor made a logging one (its own fields kept), and isRevealed the test's answer.
PROBE void probe_br_actor(BattleMech* m) {
  takeMechVtable<RevealedMech>(m);
  static_assert(sizeof(LoggingMechActor) == sizeof(MechActor));
  static LoggingMechActor* const model = new LoggingMechActor;
  std::memcpy(static_cast<void*>(m->appearance), static_cast<void*>(model), sizeof(void*));
}
PROBE void probe_br_seen(int32_t seen, int32_t revealed) { brSeen = seen, brRevealed = revealed; }
// calcExpectedTargetDamage's answer (logged, 92: the target), and the Clan's and Inner Sphere's mech lists.
PROBE void probe_br_expected(float answer) { brExpected = answer; }
PROBE void probe_br_lists(int32_t clanCount, BattleMech** clan, int32_t innerCount, BattleMech** inner) {
  auto link = [](ObjectQueueNode* node, int32_t count, BattleMech** list) {
    node->head = node->tail = nullptr;
    for (int32_t k = 0; k < count; k++) {
      list[k]->queueNext = nullptr;
      if (node->tail != nullptr) node->tail->queueNext = list[k];
      else node->head = list[k];
      node->tail = list[k];
    }
  };
  if (brClan == nullptr) brClan = ::new ObjectQueueNode("clan"), brInner = ::new ObjectQueueNode("inner sphere");
  link(brClan, clanCount, clan);
  link(brInner, innerCount, inner);
  clanMechList = clanCount >= 0 ? brClan : nullptr;
  innerSphereMechList = innerCount >= 0 ? brInner : nullptr;
}
PROBE void probe_br_unlink(BattleMech* m) { m->queueNext = nullptr; }
// The actor's screen place (+0x14, +0x18) and box (+0x28 to +0x34).
PROBE void probe_br_actor_rect(BattleMech* m, const float* f) {
  Appearance* const actor = m->appearance;
  actor->screenPos = {f[0], f[1]};
  actor->upperLeftX = f[2], actor->upperLeftY = f[3], actor->lowerRightX = f[4], actor->lowerRightY = f[5];
}
// The mech's actor's drawBars (0), drawTargetDamage (1), or GVAppearance's (2) or PUAppearance's (3) drawBars on an
// appearance holding the actor's Appearance fields.
PROBE void probe_br_bars(BattleMech* m, int32_t kind) {
  auto* actor = static_cast<MechActor*>(m->appearance);
  static GVAppearance* const gv = new GVAppearance;
  static PUAppearance* const pu = new PUAppearance;
  Appearance* const twin = kind == 2 ? static_cast<Appearance*>(gv) : static_cast<Appearance*>(pu);
  if (kind >= 2) {
    const Appearance& from = *actor;
    twin->appearanceClass = from.appearanceClass, twin->field08 = from.field08, twin->boundsSet = from.boundsSet;
    twin->object = from.object, twin->screenPos = from.screenPos, twin->flashTime = from.flashTime;
    twin->flashing = from.flashing, twin->flashed = from.flashed;
    twin->upperLeftX = from.upperLeftX, twin->upperLeftY = from.upperLeftY;
    twin->lowerRightX = from.lowerRightX, twin->lowerRightY = from.lowerRightY;
  }
  switch (kind) {
    case 0: actor->MechActor::drawBars(); break;
    case 1: actor->MechActor::drawTargetDamage(); break;
    case 2: gv->GVAppearance::drawBars(); break;
    case 3: pu->PUAppearance::drawBars(); break;
    default: break;
  }
}
PROBE void* probe_br_window_address(int32_t k) { return &brWindows[k]; }
// The windows: the mech's own, its pilot's and the screen's, each there or not.
PROBE void probe_br_windows(BattleMech* m, int32_t own, int32_t pilot, int32_t screen) {
  for (int32_t k = 0; k < 3; ++k) brWindows[k].id = k;
  m->statusWindow = own != 0 ? &brWindows[0] : nullptr;
  if (m->pilot != nullptr) m->pilot->statusWindow = pilot != 0 ? &brWindows[1] : nullptr;
  events.screenWindow = screen != 0 ? &brWindows[2] : nullptr;
}
// The mech's window and its pilot's after a call: 0 none, else the window's number + 1.
PROBE void probe_br_windows_get(BattleMech* m, int32_t* out) {
  auto number = [](aObject* w) { return w == nullptr ? 0 : int32_t(static_cast<BrWindow*>(w)->id) + 1; };
  out[0] = number(m->statusWindow);
  out[1] = m->pilot != nullptr ? number(m->pilot->statusWindow) : 0;
}
// 0 onScreen, 1 render, 2 closeStatusWindow, 3 getVitalInfo of none (the size).
PROBE int32_t probe_br_call(BattleMech* m, int32_t fn) {
  switch (fn) {
    case 0: return m->onScreen();
    case 1: m->render(); return 0;
    case 2: return m->closeStatusWindow();
    case 3: return m->getVitalInfo(nullptr);
    default: return -1;
  }
}
// MechStatusWindow's draw (variant 0) or display (1) on a window over a 4 by 4 port of the back color, for the
// pilot's callsign, the interface name and the side given (null: none): the title set, the color the port was wiped to.
PROBE void probe_br_title(BattleMech* m, int32_t variant, const char* callsign, const char* name, int32_t side,
                          int32_t color, char* title, int32_t* wiped) {
  UserHeap heap;
  heap.init(0x40000, "title window");
  UserHeap* const savedGui = guiHeap;
  guiHeap = &heap;
  auto* window = new MechStatusWindow;
  window->portValue = new aPort;
  window->portValue->init(4, 4);
  window->titleBar = new aTitleBar;
  window->showing = 0;
  window->mech = m;
  window->backColorValue = color;
  char* const savedCallsign = m->pilot->callsign;
  char* const savedName = m->ifaceName;
  const int32_t savedSide = m->alignment;
  m->pilot->callsign = const_cast<char*>(callsign), m->ifaceName = const_cast<char*>(name), m->alignment = side;
  std::memset(window->portValue->bits(), 0, 16);
  if (variant == 0)
    window->draw();
  else
    window->display();
  std::strcpy(title, window->titleBar->title);
  *wiped = static_cast<const uint8_t*>(window->portValue->bits())[0];
  m->pilot->callsign = savedCallsign, m->ifaceName = savedName, m->alignment = savedSide;
  guiHeap = savedGui;
  heap.destroy();
}
// display's lines, "x y text" each ending in a newline, into out (cap bytes); the length back.
PROBE int32_t probe_br_lines(BattleMech* m, char* out, int32_t cap) {
  std::string all;
  for (const MechStatusLine& line : mechStatusLines(m))
    all += std::to_string(line.x) + " " + std::to_string(line.y) + " " + line.text + "\n";
  std::snprintf(out, size_t(cap), "%s", all.c_str());
  return int32_t(all.size());
}
// Inventory item i's first 0x18 bytes set (its data pointer kept).
PROBE void probe_br_item(BattleMech* m, int32_t i, const uint8_t* in) {
  MoverInventoryItem& item = m->inventory[i];
  void* const data = item.data;
  std::memcpy(static_cast<void*>(&item), in, 0x18);
  item.data = data;
}
