// The controls and dynamics (MC1-59) for tests/differential/test_control.py: stand-in movers, pilots, types and
// appearances whose virtual functions log each call and answer what the test set, beside the original's
// (docs/objects.md, "Control" and "Dynamics").
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <new>
#include <vector>

#include "Lib/Heap.h"
#include "Object/aictrl.h"
#include "Object/control.h"
#include "Object/dyn.h"
#include "Object/elemctrl.h"
#include "Object/elemdyn.h"
#include "Object/elemntl.h"
#include "Object/gameobj.h"
#include "Object/gvehctrl.h"
#include "Object/gvehdyn.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/mechctrl.h"
#include "Object/mechdyn.h"
#include "Object/mover.h"
#include "Object/netctrl.h"
#include "Object/plyrctrl.h"
#include "Object/warrior.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "sprite/gvactor.h"
#include "sprite/lactor.h"
#include "sprite/mactor.h"
#include "sprite/spritree.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<std::array<int64_t, 5>> clog;
void L(int64_t a, int64_t b, int64_t c = 0, int64_t d = 0, int64_t e = 0) { clog.push_back({a, b, c, d, e}); }
int64_t bitsOf(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

// The pilots: the real MechWarrior, its ids kept for the log.
std::map<const MechWarrior*, int32_t> pilotIds;

// The mover: a real GroundVehicle (its fields, whatever the unit's kind), GameObject's and Mover's virtual functions
// the controls call logged. image holds the fields a mech's hooks reach (+0x8d0 to +0x8e8), at their original offsets.
class CObj : public GroundVehicle {
 public:
  int32_t id = 0;
  uint8_t image[0x900] = {};
  int32_t disabled = 0, awake = 0;
  ObjectType* type = nullptr;
  MechWarrior* pilot = nullptr;
  frame_of_ref frame{};
  vector_3d position{};

  ObjectType* getObjectType() override {
    L(id, 0x10);
    return type;
  }
  void* getAppearance() override {
    L(id, 0x20);
    return appearance;
  }
  vector_3d getPosition() override {
    L(id, 0x6c);
    return position;
  }
  frame_of_ref getFrame() override {
    L(id, 0xac);
    return frame;
  }
  void setFrame(const frame_of_ref& f) override {
    L(id, 0xb0, bitsOf(f.i.x) << 32 | bitsOf(f.i.y), bitsOf(f.i.z) << 32 | bitsOf(f.j.x),
      bitsOf(f.j.y) << 32 | bitsOf(f.j.z));
    frame = f;
  }
  int32_t isDisabled() override {
    L(id, 0xb8);
    return disabled;
  }
  MechWarrior* getPilot() override {
    L(id, 0x110);
    return pilot;
  }
  int32_t getAwake() override {
    L(id, 0x128);
    return awake;
  }
  void updateMovement() override { L(id, 0x234); }
  void updateDamageTakenRate() override { L(id, 0x1f8); }
  int32_t updateWeaponFireChunks(int32_t which) override {
    L(id, 0x244, which);
    return 0;
  }
  int32_t updateCriticalHitChunks(int32_t which) override {
    L(id, 0x248, which);
    return 0;
  }
  int32_t updateRadioChunks(int32_t which) override {
    L(id, 0x24c, which);
    return 0;
  }
  void netUpdateMovement() override { L(id, 0x370); }
};

// The types: handleDestruction (+0x14) logged.
class CMechType : public BattleMechType {
 public:
  int32_t id = 0;
  int32_t handleDestruction(GameObject* collidee, GameObject* collider) override {
    L(id, 0x14, static_cast<CObj*>(collidee)->id, collider == nullptr ? 0 : static_cast<CObj*>(collider)->id);
    return 0;
  }
};
class CVehicleType : public GroundVehicleType {
 public:
  int32_t id = 0;
  int32_t handleDestruction(GameObject* collidee, GameObject* collider) override {
    L(id, 0x14, static_cast<CObj*>(collidee)->id, collider == nullptr ? 0 : static_cast<CObj*>(collider)->id);
    return 0;
  }
};
class CElementalType : public ElementalType {
 public:
  int32_t id = 0;
  int32_t handleDestruction(GameObject* collidee, GameObject* collider) override {
    L(id, 0x14, static_cast<CObj*>(collidee)->id, collider == nullptr ? 0 : static_cast<CObj*>(collider)->id);
    return 0;
  }
};

// The appearances: their virtual functions the controls and dynamics call logged; MechActor's own functions
// (setCombatMode, setJumpParameters, hitMech) run as ported.
class CMechActor : public MechActor {
 public:
  int32_t id = 0;
  SpriteTree tree;
  SpriteTreeSpecial special{};
  CMechActor() {
    tree.special = &special;
    type = &tree;
  }
  int32_t setGestureGoal(int32_t g) override {
    L(id, 0x24, g);
    return 0;
  }
};
class CVehicleActor : public GVAppearance {
 public:
  int32_t id = 0;
  int32_t update() override {
    L(id, 0x0c);
    return 0;
  }
  void setTypeId(int32_t state) override { L(id, 0x34, state); }
};
class CElementalActor : public ElementalActor {
 public:
  int32_t id = 0;
  int32_t setGestureGoal(int32_t g) override {
    L(id, 0x24, g);
    return 0;
  }
};

CObj* asMover(GameObject* g) { return static_cast<CObj*>(g); }

int32_t hookField(GameObject* m, int32_t off) {
  int32_t v;
  std::memcpy(&v, asMover(m)->image + off, 4);
  return v;
}
void hookSetField(GameObject* m, int32_t off, int32_t v) { std::memcpy(asMover(m)->image + off, &v, 4); }
float hookFieldFloat(GameObject* m, int32_t off) {
  float v;
  std::memcpy(&v, asMover(m)->image + off, 4);
  return v;
}
void hookSetFieldFloat(GameObject* m, int32_t off, float v) { std::memcpy(asMover(m)->image + off, &v, 4); }
void hookCall(GameObject* m, int32_t slot, int32_t arg) {
  (void)arg;
  L(asMover(m)->id, slot, 0);
}
// The classes by kind (the test's numbers): what each is and its fields' bytes after the vtable (the original's
// +4 on, at the port's +8: none of these hold a pointer past the base's; the port's size rounded to 8).
enum Kind : int32_t {
  K_MECH_DATA = 0, K_GV_DATA = 1, K_ELEM_DATA = 2,
  K_CONTROL = 10, K_MECH_AI = 11, K_GV_AI = 12, K_ELEM_AI = 13, K_MECH_NET = 14, K_GV_NET = 15, K_PLAYER = 16,
  K_DYN = 20, K_MECH_DYN = 21, K_GV_DYN = 22, K_ELEM_DYN = 23,
  K_DYNTYPE = 30, K_MECH_DYNTYPE = 31, K_GV_DYNTYPE = 32, K_ELEM_DYNTYPE = 33,
};
static_assert(sizeof(MechControlData) == ((0x28 + 4 + 7) & ~7));
static_assert(sizeof(GroundVehicleControlData) == ((0x18 + 4 + 7) & ~7));
static_assert(sizeof(ElementalControlData) == ((0x14 + 4 + 7) & ~7));
static_assert(sizeof(MechDynamicsType) == ((0x28 + 4 + 7) & ~7));
static_assert(sizeof(GroundVehicleDynamicsType) == ((0x1c + 4 + 7) & ~7));
static_assert(sizeof(ElementalDynamicsType) == ((0x10 + 4 + 7) & ~7));
static_assert(sizeof(Dynamics) == 0x18);
static_assert(sizeof(MechDynamics) == ((0x18 + 0xc + 7) & ~7));
static_assert(sizeof(GroundVehicleDynamics) == ((0x18 + 0x10 + 7) & ~7));
static_assert(sizeof(ElementalDynamics) == ((0x18 + 0xc + 7) & ~7));

uint32_t originalSize(int32_t kind) {
  switch (kind) {
    case K_MECH_DATA: return 0x28;
    case K_GV_DATA: return 0x18;
    case K_ELEM_DATA: return 0x14;
    case K_MECH_DYN: case K_ELEM_DYN: return 0x18;
    case K_GV_DYN: return 0x1c;
    case K_DYN: return 0xc;
    case K_MECH_DYNTYPE: return 0x28;
    case K_GV_DYNTYPE: return 0x1c;
    case K_ELEM_DYNTYPE: return 0x10;
    case K_PLAYER: case K_CONTROL: return 0xc;
    default: return 0x14;
  }
}

// The dynamics types, made by placement in plain memory (their heap, objectTypeCache, isn't the test's).
void* typeSlot() { return ::operator new(0x200); }
}  // namespace

PROBE void probe_ct_reset() {
  clog.clear();
  moverHooks.field = hookField;
  moverHooks.setField = hookSetField;
  moverHooks.fieldFloat = hookFieldFloat;
  moverHooks.setFieldFloat = hookSetFieldFloat;
  moverHooks.call = hookCall;
}
PROBE void probe_ct_unhook() { moverHooks = MoverHooks{}; }
PROBE void probe_ct_set_object_cache(UserHeap* heap) { objectCache = heap; }

PROBE int32_t probe_ct_log(int64_t* out, int32_t max) {
  int32_t n = 0;
  for (const auto& e : clog) {
    if (n >= max) break;
    for (int k = 0; k < 5; ++k) out[5 * n + k] = e[k];
    ++n;
  }
  clog.clear();
  return n;
}

PROBE void probe_ct_world(float frameLength, int32_t key, int32_t turn, float walkSpeed) {
  shell.frameLength = frameLength;
  events.keySetting = char(key);
  events.turn = turn;
  gvWalkSpeed = walkSpeed;
}
PROBE int32_t probe_ct_key() { return int8_t(events.keySetting); }

// Movers.
PROBE CObj* probe_ct_mover_new(int32_t id) {
  auto* m = ::new CObj;
  m->id = id;
  return m;
}
PROBE void probe_ct_mover_set(CObj* m, const uint8_t* image, int32_t objectClass, const float* frame9,
                              const float* pos3, int32_t disabled, int32_t awake) {
  std::memcpy(m->image, image, sizeof m->image);
  std::memcpy(&m->shutDownThisFrame, image + 0x17c, 4);
  std::memcpy(&m->disableThisFrame, image + 0x184, 4);
  std::memcpy(&m->turretRotation, image + 0x8ac, 4);
  std::memcpy(&m->field8b0, image + 0x8b0, 4);
  m->objectClass = objectClass;
  std::memcpy(&m->frame, frame9, 36);
  m->position = {pos3[0], pos3[1], pos3[2]};
  m->disabled = disabled;
  m->awake = awake;
}
PROBE void probe_ct_mover_links(CObj* m, ObjectType* type, Appearance* appearance, Control* control,
                                MechWarrior* pilot) {
  m->type = type;
  m->appearance = appearance;
  m->control = control;
  m->pilot = pilot;
}
PROBE void probe_ct_mover_get(CObj* m, uint8_t* image, float* frame9) {
  std::memcpy(image, m->image, sizeof m->image);
  std::memcpy(image + 0x17c, &m->shutDownThisFrame, 4);
  std::memcpy(image + 0x184, &m->disableThisFrame, 4);
  std::memcpy(image + 0x8ac, &m->turretRotation, 4);
  std::memcpy(image + 0x8b0, &m->field8b0, 4);
  std::memcpy(frame9, &m->frame, 36);
}

// The pilot's wounds (+0x2c), state (+0x34) and one alarm's trigger count set; its brain is 0.
PROBE MechWarrior* probe_ct_pilot_new(int32_t id, float wounds, int32_t state, int32_t alarm, int32_t count) {
  auto* p = ::new MechWarrior;
  pilotIds[p] = id;
  p->wounds = wounds;
  p->field34 = state;
  p->alarms[alarm].triggerCount = uint8_t(count);
  return p;
}
PROBE int32_t probe_ct_pilot_alarm(MechWarrior* p, int32_t alarm) { return p->alarms[alarm].triggerCount; }
// The time its brain runs next (+0x3d0, mainDecisionTree's).
PROBE float probe_ct_pilot_brain_time(MechWarrior* p) { return p->field3d0; }
// The time its combat tree runs next (+0x3d4, combatDecisionTree's).
PROBE float probe_ct_pilot_combat_time(MechWarrior* p) { return p->field3d4; }

// kind 0 mech, 1 ground vehicle, 2 elemental: the object type, its dynamics type set.
PROBE ObjectType* probe_ct_type_new(int32_t kind, int32_t id, DynamicsType* dynamics) {
  if (kind == 0) {
    auto* t = ::new CMechType;
    t->id = id;
    t->dynamics = dynamics;
    return t;
  }
  if (kind == 1) {
    auto* t = ::new CVehicleType;
    t->id = id;
    t->dynamics = dynamics;
    return t;
  }
  auto* t = ::new CElementalType;
  t->id = id;
  t->dynamics = dynamics;
  return t;
}

// A dynamics type of the kind, its fields (the original's from +4) as given.
PROBE DynamicsType* probe_ct_dyntype_new(int32_t kind, const uint8_t* fields) {
  void* at = typeSlot();
  if (at == nullptr) return nullptr;
  DynamicsType* t;
  switch (kind) {
    case K_MECH_DYNTYPE: t = ::new (at) MechDynamicsType; break;
    case K_GV_DYNTYPE: t = ::new (at) GroundVehicleDynamicsType; break;
    case K_ELEM_DYNTYPE: t = ::new (at) ElementalDynamicsType; break;
    default: t = ::new (at) DynamicsType; break;
  }
  if (kind != K_DYNTYPE) std::memcpy(reinterpret_cast<uint8_t*>(t) + 8, fields, originalSize(kind) - 4);
  return t;
}
PROBE Dynamics* probe_ct_create_instance(DynamicsType* t) { return t->createInstance(); }

// Control data, controls: made by their operator new.
PROBE ControlData* probe_ct_data_new(int32_t kind) {
  switch (kind) {
    case K_MECH_DATA: return new (0x28) MechControlData;
    case K_GV_DATA: return new (0x18) GroundVehicleControlData;
    default: return new (0x14) ElementalControlData;
  }
}
PROBE Control* probe_ct_control_new(int32_t kind) {
  switch (kind) {
    case K_MECH_AI: return new (0x14) MechAIControl;
    case K_GV_AI: return new (0x14) GroundVehicleAIControl;
    case K_ELEM_AI: return new (0x14) ElementalAIControl;
    case K_MECH_NET: return new (0x14) MechNetControl;
    case K_GV_NET: return new (0x14) GroundVehicleNetControl;
    case K_PLAYER: return new (0xc) PlayerControl;
    default: return new (0xc) Control;
  }
}
// Each one's heap block (0 for nullptr).
PROBE uint32_t probe_ct_block(void* p) { return heapObjectAddress(objectCache, p); }
PROBE void probe_ct_delete(int32_t kind, void* p) {
  if (kind < 10) {
    delete static_cast<ControlData*>(p);
  } else if (kind < 20) {
    delete static_cast<Control*>(p);
  } else {
    delete static_cast<Dynamics*>(p);
  }
}

// An object's fields after its vtable, as the original's bytes from +4 (n of them); its pointers apart: a control's
// object, data, pilot and dynamics type, a dynamics' type and object.
PROBE void probe_ct_fields_set(int32_t kind, void* p, const uint8_t* bytes, void* const* ptrs) {
  auto* raw = static_cast<uint8_t*>(p);
  if (kind < 10) {
    std::memcpy(raw + 8, bytes, originalSize(kind) - 4);
  } else if (kind < 20) {
    auto* c = static_cast<Control*>(p);
    c->object = static_cast<GameObject*>(ptrs[0]);
    c->data = static_cast<ControlData*>(ptrs[1]);
    if (kind != K_CONTROL && kind != K_PLAYER) {
      auto* pc = static_cast<PilotControl*>(c);
      pc->pilot = static_cast<MechWarrior*>(ptrs[2]);
      pc->dynamicsType = static_cast<DynamicsType*>(ptrs[3]);
    }
  } else {
    auto* d = static_cast<Dynamics*>(p);
    d->type = static_cast<DynamicsType*>(ptrs[0]);
    d->object = static_cast<GameObject*>(ptrs[1]);
    if (kind != K_DYN) std::memcpy(raw + 0x18, bytes + 8, originalSize(kind) - 0xc);
  }
}
PROBE void probe_ct_fields_get(int32_t kind, void* p, uint8_t* bytes, void** ptrs) {
  auto* raw = static_cast<uint8_t*>(p);
  if (kind < 10) {
    std::memcpy(bytes, raw + 8, originalSize(kind) - 4);
  } else if (kind < 20) {
    auto* c = static_cast<Control*>(p);
    ptrs[0] = c->object;
    ptrs[1] = c->data;
    if (kind != K_CONTROL && kind != K_PLAYER) {
      auto* pc = static_cast<PilotControl*>(c);
      ptrs[2] = pc->pilot;
      ptrs[3] = pc->dynamicsType;
    }
  } else {
    auto* d = static_cast<Dynamics*>(p);
    ptrs[0] = d->type;
    ptrs[1] = d->object;
    if (kind != K_DYN) std::memcpy(bytes + 8, raw + 0x18, originalSize(kind) - 0xc);
  }
}

// Appearances: kind 0 a mech's, 1 a ground vehicle's, 2 an elemental's.
PROBE Appearance* probe_ct_actor_new(int32_t kind, int32_t id) {
  if (kind == 0) {
    auto* a = ::new CMechActor;
    a->id = id;
    return a;
  }
  if (kind == 1) {
    auto* a = ::new CVehicleActor;
    a->id = id;
    return a;
  }
  auto* a = ::new CElementalActor;
  a->id = id;
  return a;
}
// A mech actor's words the controls and dynamics reach: +0x174, +0x178, +0xcc gesture, +0xec jumping, +0xf0
// jumpTime, +0xf4 jumpGoal (3), +0x10c jumpReady, +0x198 gunUp, +0x19c raisingGun, +0x1a0 loweringGun, +0x1a4
// gunPoseReset; then its tree's standToGunPose, walkToGunPose, runToGunPose. An elemental's: +0x58 gesture.
PROBE void probe_ct_actor_set(int32_t kind, Appearance* app, const int32_t* w) {
  if (kind == 0) {
    auto* a = static_cast<CMechActor*>(app);
    a->field174 = w[0];
    a->field178 = w[1];
    a->gesture = w[2];
    a->jumping = w[3];
    std::memcpy(&a->jumpTime, &w[4], 4);
    std::memcpy(&a->jumpGoal, &w[5], 12);
    a->jumpReady = w[8];
    a->gunUp = w[9];
    a->raisingGun = w[10];
    a->loweringGun = w[11];
    a->gunPoseReset = w[12];
    a->special.standToGunPose = uint32_t(w[13]);
    a->special.walkToGunPose = uint32_t(w[14]);
    a->special.runToGunPose = uint32_t(w[15]);
  } else if (kind == 2) {
    static_cast<CElementalActor*>(app)->gesture = w[0];
  }
}
PROBE void probe_ct_actor_get(int32_t kind, Appearance* app, int32_t* w) {
  if (kind == 0) {
    auto* a = static_cast<CMechActor*>(app);
    w[0] = a->field174;
    w[1] = a->field178;
    w[2] = a->gesture;
    w[3] = a->jumping;
    std::memcpy(&w[4], &a->jumpTime, 4);
    std::memcpy(&w[5], &a->jumpGoal, 12);
    w[8] = a->jumpReady;
    w[9] = a->gunUp;
    w[10] = a->raisingGun;
    w[11] = a->loweringGun;
    w[12] = a->gunPoseReset;
  } else if (kind == 2) {
    w[0] = static_cast<CElementalActor*>(app)->gesture;
  }
}

// A virtual function by the original's vtable offset, on an object of the kind; args are the original's words
// (pointers as the port's). The answer: an int, or a float's bits (getVelocity).
PROBE int64_t probe_ct_call(int32_t kind, void* p, int32_t slot, const int64_t* args) {
  if (kind < 10) {
    auto* d = static_cast<ControlData*>(p);
    switch (slot) {
      case 0x00: return d->init(int32_t(args[0]));
      case 0x04: d->destroy(); return 0;
      case 0x08: d->reset(); return 0;
      case 0x0c: return d->brake();
      case 0x10: return int32_t(d->getControlDataClass());
      case 0x100: return d->ControlData::init(int32_t(args[0]));
      case 0x104: d->ControlData::destroy(); return 0;
      case 0x108: d->ControlData::reset(); return 0;
    }
  } else if (kind < 20) {
    auto* c = static_cast<Control*>(p);
    switch (slot) {
      case 0x00: return c->init(reinterpret_cast<GameObject*>(args[0]), int32_t(args[1]));
      case 0x04: c->destroy(); return 0;
      case 0x08: return c->update();
      case 0x0c: return int32_t(c->getControlClass());
      case 0x10: return static_cast<PilotControl*>(c)->init(reinterpret_cast<GameObject*>(args[0]));
    }
  } else {
    auto* d = static_cast<Dynamics*>(p);
    switch (slot) {
      case 0x00:
        return d->init(reinterpret_cast<DynamicsType*>(args[0]), reinterpret_cast<GameObject*>(args[1]));
      case 0x04: d->destroy(); return 0;
      case 0x08: return d->update();
      case 0x0c: return d->brake();
      case 0x10: return int32_t(d->getDynamicsClass());
      case 0x14: return bitsOf(d->getVelocity());
    }
  }
  return -1;
}
