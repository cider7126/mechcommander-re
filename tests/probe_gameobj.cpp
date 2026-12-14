// The probe's objects (MC1-56): BaseObject, GameObject and BigGameObject made, their fields set and read in the
// original's layout, any virtual function called by its vtable slot; the watchers and ObjectEvent. For
// tests/differential/gameobj.py.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Object/gameobj.h"
#include "Object/mover.h"
#include "Object/objevnt.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/objwtch.h"
#include "ai/move.h"
#include "gui/events.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {

template <class T>
T at(const uint8_t* img, int off) {
  T v;
  std::memcpy(&v, img + off, sizeof v);
  return v;
}
template <class T>
void put(uint8_t* img, int off, T v) {
  std::memcpy(img + off, &v, sizeof v);
}
float fl(uint64_t w) {
  float f;
  const uint32_t u = uint32_t(w);
  std::memcpy(&f, &u, 4);
  return f;
}
uint64_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

// What the hooks saw, in order: each a kind and its words (pointers as the port's values).
std::vector<uint64_t> goLog;
void log(std::initializer_list<uint64_t> words) {
  goLog.push_back(words.size());
  goLog.insert(goLog.end(), words);
}
int32_t goLineAnswer = 1;
CameraList goCameras;
Camera goCamera;
int32_t goCameraAdded = 0;

}  // namespace

// ---- Objects

// A GameObject (kind 0) or a BigGameObject (1), in ordinary memory, init() run. Its block (BaseObject::blockOf, the
// heapObjectNew header) is the original's object's address, so a contact names it as the original's does.
PROBE GameObject* probe_go_new(int32_t kind, uint32_t block) {
  const size_t size = kind == 0 ? sizeof(GameObject) : kind == 2 ? sizeof(Mover) : sizeof(BigGameObject);
  auto* raw = static_cast<uint8_t*>(std::calloc(1, 16 + size));
  std::memcpy(raw, &block, 4);
  GameObject* o = kind == 0   ? static_cast<GameObject*>(::new (raw + 16) GameObject)
                  : kind == 2 ? static_cast<GameObject*>(::new (raw + 16) Mover)
                              : ::new (raw + 16) BigGameObject;
  o->init();
  return o;
}
// Let go without destroy (the hooks and managers are the test's), the memory with it.
PROBE void probe_go_free(GameObject* o) { heapObjectAbandon(o); }

// The pointer fields, in order: objectType, objPosition, team, potentialContact, collisionFreeFrom, salvage.
// The object's image in the original's layout (0x84 bytes; a GameObject's first 0x38); its pointers apart.
PROBE void probe_go_set(GameObject* o, const uint8_t* img, const uint64_t* ptrs) {
  o->objectClass = at<int32_t>(img, 0x04), o->field08 = at<int32_t>(img, 0x08), o->partId = at<int32_t>(img, 0x0c);
  o->queueNext = reinterpret_cast<BaseObject*>(ptrs[6]);
  o->objectType = reinterpret_cast<ObjectType*>(ptrs[0]);
  o->position = {at<float>(img, 0x18), at<float>(img, 0x1c), at<float>(img, 0x20)};
  o->field24 = at<int32_t>(img, 0x24), o->selected = at<int32_t>(img, 0x28), o->field2c = at<int32_t>(img, 0x2c);
  o->status = at<int32_t>(img, 0x30), o->alignment = at<int32_t>(img, 0x34);
  auto* b = dynamic_cast<BigGameObject*>(o);
  if (b == nullptr) return;
  b->tonnage = at<float>(img, 0x38);
  b->objPosition = reinterpret_cast<_ObjectPosition*>(ptrs[1]);
  b->team = reinterpret_cast<Team*>(ptrs[2]);
  b->potentialContact = reinterpret_cast<_PotentialContact*>(ptrs[3]);
  b->damage = at<float>(img, 0x48);
  b->collisionFreeFrom = reinterpret_cast<GameObject*>(ptrs[4]);
  b->collisionFreeTime = at<float>(img, 0x50);
  b->screenPos = {at<float>(img, 0x54), at<float>(img, 0x58)};
  b->flags = img[0x5c];
  b->windowsVisible = at<int32_t>(img, 0x60);
  b->explRad = at<float>(img, 0x64), b->explDmg = at<float>(img, 0x68);
  b->salvage = reinterpret_cast<SalvageItem*>(ptrs[5]);
  b->maxCV = at<int32_t>(img, 0x70), b->curCV = at<int32_t>(img, 0x74), b->field78 = at<int32_t>(img, 0x78);
  b->field7c = at<float>(img, 0x7c), b->numAttackers = at<int32_t>(img, 0x80);
}
PROBE void probe_go_get(GameObject* o, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, 0x84);
  std::memset(ptrs, 0, 7 * sizeof(uint64_t));
  put(img, 0x04, o->objectClass), put(img, 0x08, o->field08), put(img, 0x0c, o->partId);
  ptrs[6] = reinterpret_cast<uint64_t>(o->queueNext);
  ptrs[0] = reinterpret_cast<uint64_t>(o->objectType);
  put(img, 0x18, o->position.x), put(img, 0x1c, o->position.y), put(img, 0x20, o->position.z);
  put(img, 0x24, o->field24), put(img, 0x28, o->selected), put(img, 0x2c, o->field2c);
  put(img, 0x30, o->status), put(img, 0x34, o->alignment);
  auto* b = dynamic_cast<BigGameObject*>(o);
  if (b == nullptr) return;
  put(img, 0x38, b->tonnage);
  ptrs[1] = reinterpret_cast<uint64_t>(b->objPosition);
  ptrs[2] = reinterpret_cast<uint64_t>(b->team);
  ptrs[3] = reinterpret_cast<uint64_t>(b->potentialContact);
  put(img, 0x48, b->damage);
  ptrs[4] = reinterpret_cast<uint64_t>(b->collisionFreeFrom);
  put(img, 0x50, b->collisionFreeTime);
  put(img, 0x54, b->screenPos.x), put(img, 0x58, b->screenPos.y);
  img[0x5c] = b->flags;
  put(img, 0x60, b->windowsVisible);
  put(img, 0x64, b->explRad), put(img, 0x68, b->explDmg);
  ptrs[5] = reinterpret_cast<uint64_t>(b->salvage);
  put(img, 0x70, b->maxCV), put(img, 0x74, b->curCV), put(img, 0x78, b->field78);
  put(img, 0x7c, b->field7c), put(img, 0x80, b->numAttackers);
}

// Any virtual function by its vtable slot (the original's offset). Arguments: words (ints, float bits, pointers);
// a vector by value or by reference takes 3 words (a frame 9, a vector_2d 2). The answer in out: an int, float bits,
// a pointer, or the vector's words; what a reference argument got after it. 1 when the slot is known.
PROBE int32_t probe_go_call(GameObject* o, int32_t slot, const uint64_t* a, uint64_t* out) {
  auto* b = static_cast<BigGameObject*>(o);
  auto I = [&](int k) { return int32_t(uint32_t(a[k])); };
  auto F = [&](int k) { return fl(a[k]); };
  auto V = [&](int k) { return vector_3d{fl(a[k]), fl(a[k + 1]), fl(a[k + 2])}; };
  auto P = [&](int k) { return reinterpret_cast<void*>(a[k]); };
  auto v3 = [&](vector_3d v) { out[0] = bits(v.x), out[1] = bits(v.y), out[2] = bits(v.z); };
  auto i32 = [&](int32_t v) { out[0] = uint32_t(v); };
  auto f32 = [&](float v) { out[0] = bits(v); };
  auto ptr = [&](const void* p) { out[0] = reinterpret_cast<uint64_t>(p); };
  switch (slot) {
    case 0x00: return i32(o->init(static_cast<ObjectType*>(P(0)))), 1;
    case 0x04: return o->init(), 1;
    case 0x08: return o->destroy(), 1;
    case 0x10: return ptr(o->getObjectType()), 1;
    case 0x14: return i32(o->kill()), 1;
    case 0x18: return i32(o->update()), 1;
    case 0x1c: return o->render(), 1;
    case 0x20: return ptr(o->getAppearance()), 1;
    case 0x24: return i32(o->handleEvent(static_cast<ObjectEvent*>(P(0)))), 1;
    case 0x28: return v3(o->getPositionFromHS(uint32_t(a[0]))), 1;
    case 0x2c: return i32(o->underPlayerControl()), 1;
    case 0x30: return i32(o->getGroupId()), 1;
    case 0x34: return i32(o->getUseMe()), 1;
    case 0x38: return o->setAwake(I(0)), 1;
    case 0x3c: return o->setPartId(I(0)), 1;
    case 0x40: return o->handleStaticCollision(), 1;
    case 0x44: {
      int32_t block = I(0), vertex = I(1);
      o->getBlockAndVertexNumber(block, vertex);
      out[0] = uint32_t(block), out[1] = uint32_t(vertex);
      return 1;
    }
    case 0x48: return i32(o->init(static_cast<FitIniFile*>(P(0)))), 1;
    case 0x4c: return i32(o->onScreen()), 1;
    case 0x50: return i32(o->calcHitLocation(static_cast<GameObject*>(P(0)), I(1), I(2), I(3))), 1;
    case 0x54: return o->reduceAntiMissileAmmo(I(0)), 1;
    case 0x58: {
      int32_t shot = I(1);
      i32(o->fireAntiMissileSystem(I(0), shot));
      out[1] = uint32_t(shot);
      return 1;
    }
    case 0x5c: return i32(o->handleWeaponHit(static_cast<_WeaponShotInfo*>(P(0)), I(1))), 1;
    case 0x60: return i32(o->setControl(uint32_t(a[0]), uint32_t(a[1]), I(2))), 1;
    case 0x64: return o->killFireObject(), 1;
    case 0x68: return ptr(o->getTeam()), 1;
    case 0x6c: return v3(o->getPosition()), 1;
    case 0x70: return v3(o->relativePosition(F(0), F(1), uint32_t(a[2]))), 1;
    case 0x74: return o->setPosition(V(0)), 1;
    case 0x78: return o->setTerrainPosition({F(0), F(1)}, {F(2), F(3)}), 1;
    case 0x7c: return i32(o->isPotentialContact()), 1;
    case 0x80: return o->setPotentialContact(I(0)), 1;
    case 0x84: return ptr(o->getPotentialContact()), 1;
    case 0x88: return o->updateContactStatus(static_cast<Team*>(P(0))), 1;
    case 0x8c: return i32(o->incContactCount(I(0))), 1;
    case 0x90: return o->setContactTagged(I(0), I(1)), 1;
    case 0x94: return i32(o->getContactTagged(I(0))), 1;
    case 0x98: return i32(o->getContactType(I(0))), 1;
    case 0x9c: {
      int32_t tagged = I(1);
      i32(o->getContactType(I(0), tagged));
      out[1] = uint32_t(tagged);
      return 1;
    }
    case 0xa0: return v3(o->getVelocity()), 1;
    case 0xa4: {
      const vector_2d s = o->getScreenPos(I(0));
      out[0] = bits(s.x), out[1] = bits(s.y);
      return 1;
    }
    case 0xa8: return o->setVelocity(V(0)), 1;
    case 0xac: {
      const frame_of_ref f = o->getFrame();
      const float* w = &f.i.x;
      for (int k = 0; k < 9; ++k) out[k] = bits(w[k]);
      return 1;
    }
    case 0xb0: return o->setFrame({V(0), V(3), V(6)}), 1;
    case 0xb4: return i32(o->isCrippled()), 1;
    case 0xb8: return i32(o->isDisabled()), 1;
    case 0xbc: return i32(o->isDestroyed()), 1;
    case 0xc0: return f32(o->getDamage()), 1;
    case 0xc4: return o->setDamage(F(0)), 1;
    case 0xc8: return o->setAlignment(I(0)), 1;
    case 0xcc: return o->setCommanderId(I(0)), 1;
    case 0xd0: return i32(o->getCommanderId()), 1;
    case 0xd4: return i32(o->write(static_cast<File*>(P(0)))), 1;
    case 0xd8: return f32(o->distanceFrom(V(0))), 1;
    case 0xdc: return i32(o->lineOfSight(static_cast<GameObject*>(P(0)))), 1;
    case 0xe0: return i32(o->lineOfSight(V(0))), 1;
    case 0xe4: return i32(o->lineOfFire(static_cast<GameObject*>(P(0)))), 1;
    case 0xe8: return f32(o->relFacingTo(V(0), I(3))), 1;
    case 0xec: return f32(o->relViewFacingTo(V(0))), 1;
    case 0xf0: return i32(o->openStatusWindow(I(0), I(1), I(2), I(3))), 1;
    case 0xf4: return i32(o->closeStatusWindow()), 1;
    case 0xf8: return i32(o->getMoveState()), 1;
    case 0xfc: return o->setSelected(I(0)), 1;
    case 0x100: return o->orderWithdraw(), 1;
    case 0x104: return i32(o->isWithdrawing()), 1;
    case 0x108: return f32(o->getExtentRadius()), 1;
    case 0x10c: return o->setExtentRadius(F(0)), 1;
    case 0x110: return ptr(o->getPilot()), 1;
    case 0x114: return i32(o->isBuilding()), 1;
    case 0x118: return i32(o->getMechClass()), 1;
    case 0x11c: return i32(o->inTransport()), 1;
    case 0x120: return i32(o->isCaptureable()), 1;
    case 0x124: return i32(o->isPrison()), 1;
    case 0x128: return i32(o->getAwake()), 1;
    case 0x12c: return i32(o->getExists()), 1;
    case 0x130: return i32(o->getExistsAndAwake()), 1;
    case 0x134: return o->setUseMe(I(0)), 1;
    case 0x138: return o->setExists(I(0)), 1;
    case 0x13c: return o->setCaptured(), 1;
    case 0x140: return o->clearCaptured(), 1;
    case 0x144: return i32(o->isCaptured()), 1;
    case 0x148: return o->setTonnage(F(0)), 1;
    case 0x14c: return f32(o->getTonnage()), 1;
    case 0x150: return o->setHeat(F(0)), 1;
    case 0x154: return f32(o->getHeat()), 1;
    case 0x158: return o->setCollisionFreeFrom(static_cast<GameObject*>(P(0))), 1;
    case 0x15c: return ptr(o->getCollisionFreeFrom()), 1;
    case 0x160: return o->setCollisionFreeTime(F(0)), 1;
    case 0x164: return f32(o->getCollisionFreeTime()), 1;
    case 0x168: return o->setObjPosition(static_cast<_ObjectPosition*>(P(0))), 1;
    case 0x16c: return ptr(o->getObjPosition()), 1;
    case 0x170: return o->damageObject(F(0)), 1;
    case 0x174: return i32(o->getAlignment()), 1;
    case 0x178: return o->setExplDmg(F(0)), 1;
    case 0x17c: return o->setExplRad(F(0)), 1;
    case 0x180: return f32(o->getExplDmg()), 1;
    case 0x184: return o->setSalvage(static_cast<SalvageItem*>(P(0))), 1;
    case 0x188: return ptr(o->getSalvage()), 1;
    case 0x18c: return i32(o->getWindowsVisible()), 1;
    case 0x190: return i32(o->isRevealed()), 1;
    case 0x194: return ptr(o->getCaptureBlocker(I(0))), 1;
    case 0x198: return o->clearLineOfFire(), 1;
    case 0x19c: return o->restoreLineOfFire(), 1;
    case 0x1a0: return i32(o->getCurCV()), 1;
    case 0x1a4: return i32(o->getMaxCV()), 1;
    case 0x1a8: return o->setCurCV(I(0)), 1;
    case 0x1ac: return i32(o->isMarine()), 1;
    case 0x1b0: return f32(o->getRefitPoints()), 1;
    case 0x1b4: return i32(o->burnRefitPoints(F(0))), 1;
    case 0x1b8: return o->incrementAttackers(), 1;
    case 0x1bc: return o->decrementAttackers(), 1;
    case 0x1c0: return i32(o->getNumAttackers()), 1;
    case 0x1c4: return i32(b->setTeam(static_cast<Team*>(P(0)))), 1;
    case 0x1c8: return i32(b->getContactCount(I(0))), 1;
    case 0x1cc: return i32(b->getVitalInfo(P(0))), 1;
    default: return 0;
  }
}

// ---- The world the objects reach

// An object type (ordinary memory): its explosion, destroyed object, extent radius and alignment.
PROBE ObjectType* probe_go_type_new(int32_t destroyed, int32_t explosion, float extent, int32_t alignment) {
  auto* t = ::new ObjectType;
  t->destroyedObject = destroyed, t->explosionObject = explosion, t->extentRadius = extent, t->alignment = alignment;
  return t;
}
PROBE float probe_go_type_extent(ObjectType* t) { return t->extentRadius; }
PROBE void probe_go_type_free(ObjectType* t) { ::operator delete(static_cast<void*>(t)); }

// A salvage list of n items (each let go by BigGameObject::destroy).
PROBE SalvageItem* probe_go_salvage_new(int32_t n) {
  SalvageItem* first = nullptr;
  for (int32_t i = 0; i < n; ++i) {
    auto* s = new SalvageItem;
    s->field00 = n - i;
    s->next = first;
    first = s;
  }
  return first;
}

// The hooks, each logging what it is given (kind 5 remove from the map, 6 line of sight, 7 line of fire, 8 add to the object list, 9 create; the lines of sight log both points
// and the objects' use-me flags as they were at the call), answering goLineAnswer and the next created object.
std::vector<GameObject*> goMade;
GameObject* goLosA = nullptr;
GameObject* goLosB = nullptr;
PROBE void probe_go_hooks(int32_t lineAnswer) {
  goLog.clear();
  goLineAnswer = lineAnswer;
  gameObjectHooks = GameObjectHooks{};
  gameObjectHooks.removeFromObjectMap = [](GameObject* o) { log({5, reinterpret_cast<uint64_t>(o)}); };
  auto line = [](uint64_t kind, vector_3d f, vector_3d t) {
    log({kind, bits(f.x), bits(f.y), bits(f.z), bits(t.x), bits(t.y), bits(t.z),
         uint64_t(goLosA ? goLosA->getUseMe() : -1), uint64_t(goLosB ? goLosB->getUseMe() : -1)});
    return goLineAnswer;
  };
  static decltype(line) lineFn = line;
  gameObjectHooks.mapLineOfSight = [](vector_3d f, vector_3d t) { return lineFn(6, f, t); };
  gameObjectHooks.mapLineOfFire = [](vector_3d f, vector_3d t) { return lineFn(7, f, t); };
  // What createObject makes (through probe_go_kill_world's types): an object, logged with its type's number.
  objectTypeHooks.createInstance = [](ObjectType* type) -> GameObject* {
    auto* made = static_cast<GameObject*>(::new BigGameObject);
    made->init();
    goMade.push_back(made);
    log({9, uint64_t(int64_t(type->objTypeNum)), reinterpret_cast<uint64_t>(made)});
    return made;
  };
}
// kill's world: objectTypeManager with a base type of each of the count numbers (createObject's objects made by the
// createInstance hook) and objectList with an empty first list; on 0, both as they were (none elsewhere: the
// objects' destroy would ask the manager to let their types go).
PROBE void probe_go_kill_world(int32_t on, const int32_t* numbers, int32_t count) {
  static ObjectTypeManager* types = nullptr;
  static ObjectQueue* queue = nullptr;
  static ObjectTypeManager* savedTypes = nullptr;
  static ObjectQueue* savedList = nullptr;
  if (on == 0) {
    objectTypeManager = savedTypes, objectList = savedList;
    return;
  }
  if (types == nullptr) {  // (never deleted: its types aren't in the types' heap)
    types = ::new ObjectTypeManager;
    queue = ::new ObjectQueue;
    queue->addList(::new ObjectQueueNode(DEFAULT_LIST_ID));
  }
  for (int32_t i = 0; i < count; ++i) {
    if (types->find(numbers[i]) != nullptr) continue;
    auto* type = ::new ObjectType;
    type->objTypeNum = numbers[i];
    types->add(type);
  }
  savedTypes = objectTypeManager, savedList = objectList;
  objectTypeManager = types, objectList = queue;
}
// The objects on objectList's first list, in order (then the list emptied); how many.
PROBE int32_t probe_go_listed(GameObject** out, int32_t max) {
  ObjectQueueNode* first = objectList ? objectList->head : nullptr;
  int32_t n = 0;
  for (BaseObject* o = first ? first->head : nullptr; o != nullptr; o = o->queueNext, ++n)
    if (n < max) out[n] = static_cast<GameObject*>(o);
  if (first) first->head = first->tail = nullptr;
  return n;
}
// The objects the line of sight's log reports the flags of.
PROBE void probe_go_los_objects(GameObject* a, GameObject* b) { goLosA = a, goLosB = b; }
// The log since the hooks were set: its words (each entry its count, then its words); how many.
// Another probe's entry in the same log (probe_mover's hooks), n words.
PROBE void probe_go_log_entry(const uint64_t* words, int32_t n) {
  goLog.push_back(uint64_t(n));
  goLog.insert(goLog.end(), words, words + n);
}
PROBE int32_t probe_go_log(uint64_t* out, int32_t max) {
  const int32_t n = int32_t(goLog.size());
  for (int32_t i = 0; i < n && i < max; ++i) out[i] = goLog[i];
  goLog.clear();
  return n;
}
// The objects kill made since the last call, in order; how many.
PROBE int32_t probe_go_made(GameObject** out, int32_t max) {
  const int32_t n = int32_t(goMade.size());
  for (int32_t i = 0; i < n && i < max; ++i) out[i] = goMade[i];
  goMade.clear();
  return n;
}
// The object blocks the port gave back since the last call (heapObjectFreed), in order; how many.
static std::vector<const void*> goFreed;
PROBE int32_t probe_go_freed(const void** out, int32_t max) {
  heapObjectFreed = [](const void* p) { goFreed.push_back(p); };
  const int32_t n = int32_t(goFreed.size());
  for (int32_t i = 0; i < n && i < max; ++i) out[i] = goFreed[i];
  goFreed.clear();
  return n;
}
PROBE void probe_go_unhook() {
  heapObjectFreed = nullptr;
  gameObjectHooks = GameObjectHooks{};
  objectTypeHooks.createInstance = nullptr;
}

// The world's numbers: metersPerWorldUnit, worldUnitsPerMeter, BlockCaptureRange, the turn.
PROBE void probe_go_world(float mpwu, float wupm, float range, int32_t turn) {
  metersPerWorldUnit = mpwu, worldUnitsPerMeter = wupm, BlockCaptureRange = range, events.turn = turn;
}
// The mech lists (each a list of objects joined by queueNext); whether each mover can block (its +0x119).
PROBE void probe_go_mech_lists(GameObject* clan, GameObject* innerSphere) {
  static ObjectQueueNode lists[2] = {ObjectQueueNode("clan"), ObjectQueueNode("is")};
  lists[0].head = clan, lists[1].head = innerSphere;
  clanMechList = &lists[0], innerSphereMechList = &lists[1];
}
PROBE void probe_go_range(float range) { BlockCaptureRange = range; }
PROBE void probe_go_can_block(GameObject* o, int32_t can) { static_cast<Mover*>(o)->numWeapons = uint8_t(can); }
PROBE void probe_go_can_block_clear() {}

// Camera 1 for onScreen: its fields from the original's 0x100 bytes (active, scale, position, the projection), or
// none (present 0).
PROBE void probe_go_camera(int32_t present, const uint8_t* w) {
  if (!goCameraAdded) {
    goCameras.add(&goCamera);
    goCameraAdded = 1;
  }
  cameraList = &goCameras;
  Camera& c = goCamera;
  c.id = present ? 1 : 99;
  c.projSin = at<float>(w, 0x0c), c.projCos = at<float>(w, 0x10);
  c.width = at<float>(w, 0x14), c.height = at<float>(w, 0x18);
  c.halfWidth = at<float>(w, 0x1c), c.halfHeight = at<float>(w, 0x20);
  c.position = {at<float>(w, 0xbc), at<float>(w, 0xc0), at<float>(w, 0xc4)};
  c.active = at<int32_t>(w, 0xd8), c.cameraScale = at<int32_t>(w, 0xe0);
}

// The tile word under a position on GameMap, and objCellArray.
PROBE uint32_t probe_go_tile_word(int32_t row, int32_t col) { return GameMap->map[GameMap->width * row + col].word0; }
PROBE void probe_go_set_tile_word(int32_t row, int32_t col, uint32_t w) {
  GameMap->map[GameMap->width * row + col].word0 = w;
}
PROBE void probe_go_cells(int32_t* out) { std::memcpy(out, objCellArray, sizeof objCellArray); }
PROBE void probe_go_set_cells(const int32_t* in) { std::memcpy(objCellArray, in, sizeof objCellArray); }

// write's bytes: the object written to a new file at path.
PROBE int32_t probe_go_write(GameObject* o, const char* path) {
  File f;
  if (f.create(path) != 0) return -1;
  const int32_t r = o->write(&f);
  f.close();
  return r;
}

// ---- Watchers: a list of 200 (its array in ordinary memory), the watchers themselves in a table of slots.
namespace {
ObjectWatcherList goWatchers;
BaseObject** goWatcherArray[200];
BaseObjectWatcher goSlots[64];
}  // namespace
PROBE void probe_ow_reset() {
  goWatchers = ObjectWatcherList{};
  goWatchers.maxWatchers = 200;
  goWatchers.watchers = goWatcherArray;
  std::memset(goWatcherArray, 0, sizeof goWatcherArray);
  for (auto& s : goSlots) s.object = nullptr;
  objectWatchers = &goWatchers;
}
// Operations: 0 setWatcher(slot, object), 1 free(slot), 2 removeAnyWatches(object), 3 removeWatch(slot's address),
// 4 restart. The answer of 2 and 3.
PROBE int32_t probe_ow_op(int32_t op, int32_t slot, BaseObject* object) {
  switch (op) {
    case 0: return goSlots[slot].setWatcher(object), 0;
    case 1: return goSlots[slot].free(), 0;
    case 2: return objectWatchers->removeAnyWatches(object);
    case 3: return objectWatchers->removeWatch(&goSlots[slot].object);
    case 4: return objectWatchers->restart(), 0;
    default: return -1;
  }
}
// The list's count, then each entry as a slot number (-1 for an address that is no slot), then each slot's object.
PROBE void probe_ow_state(int64_t* out) {
  out[0] = goWatchers.numWatchers;
  for (int32_t i = 0; i < 200; ++i) {
    BaseObject** w = goWatcherArray[i];
    out[1 + i] = w == nullptr ? -2 : (w >= &goSlots[0].object && w <= &goSlots[63].object)
                                         ? int64_t(reinterpret_cast<BaseObjectWatcher*>(w) - goSlots)
                                         : -1;
  }
  for (int32_t s = 0; s < 64; ++s) out[201 + s] = reinterpret_cast<int64_t>(goSlots[s].object);
}

static_assert(offsetof(aEvent, field24) - offsetof(aEvent, left) == 0x1c, "aEvent from +0x08 as the original");
// ---- ObjectEvent: init (with the interface's event or none) or initCombat on an event whose 0x58 bytes are
// given; the bytes after (the event's +0x04 pointer as a word apart).
PROBE void probe_oe_run(int32_t op, uint8_t* img, int32_t value, const uint8_t* ev, GameObject* attacker,
                        GameObject* target) {
  ObjectEvent e;
  e.type = at<int32_t>(img, 0), e.attackerId = at<int32_t>(img, 4), e.targetId = at<int32_t>(img, 8);
  e.value = at<int32_t>(img, 0xc);
  std::memcpy(&e.event.type, img + 0x10, 4);
  e.event.object = reinterpret_cast<aObject*>(uintptr_t(at<uint32_t>(img, 0x14)));
  std::memcpy(&e.event.left, img + 0x18, 0x20);
  e.eventObject = reinterpret_cast<aObject*>(uintptr_t(at<uint32_t>(img, 0x38)));
  int32_t* rest = &e.field3c;
  for (int k = 0; k < 7; ++k) rest[k] = at<int32_t>(img, 0x3c + 4 * k);
  aEvent from;
  if (ev != nullptr) {
    std::memcpy(&from.type, ev, 4);
    from.object = reinterpret_cast<aObject*>(uintptr_t(at<uint32_t>(ev, 4)));
    std::memcpy(&from.left, ev + 8, 0x20);
  }
  if (op == 0) e.init(value, ev ? &from : nullptr);
  else e.initCombat(value, attacker, target);
  put(img, 0, e.type), put(img, 4, e.attackerId), put(img, 8, e.targetId), put(img, 0xc, e.value);
  std::memcpy(img + 0x10, &e.event.type, 4);
  put(img, 0x14, uint32_t(reinterpret_cast<uintptr_t>(e.event.object)));
  std::memcpy(img + 0x18, &e.event.left, 0x20);
  put(img, 0x38, uint32_t(reinterpret_cast<uintptr_t>(e.eventObject)));
  for (int k = 0; k < 7; ++k) put(img, 0x3c + 4 * k, rest[k]);
}
