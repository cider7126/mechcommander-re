// The game's built-ins (MC1-54, MC1-66, MC1-67) for tests/differential/test_abl_game.py: the real built-ins put
// back over the stand-ins tests/probe_abl.cpp sets, stand-in objects whose virtual functions log each call and
// answer what the test set, and ablGameHooks logging each call into the world the same way the original's stubs
// do (docs/abl.md, "The game's built-ins").
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <vector>

#include "netplayer.h"
#include "Object/artlry.h"
#include "Object/bldng.h"
#include "Object/bridge.h"
#include "Object/cmponent.h"
#include "Object/comndr.h"
#include "Object/contact.h"
#include "Object/gate.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Object/tbldng.h"
#include "Object/team.h"
#include "Object/terrobj.h"
#include "Object/train.h"
#include "Object/turret.h"
#include "Object/warrior.h"
#include "Lib/Heap.h"
#include "Object/gameobj.h"
#include "Object/objque.h"
#include "Object/Sortlist.h"
#include "Object/wchunk.h"
#include "Sound/radio.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "abl/ablgame.h"
#include "abl/ablgen.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"
#include "sprite/actor.h"
#include "sprite/bactor.h"
#include "iface/iface.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

// probe_warrior.cpp's, in the same library: a pilot's plain data and pointers in the original's layout.
extern "C" void probe_mw_get(MechWarrior* p, uint8_t* img, uint64_t* ptrs);
extern "C" void* probe_mw_field(MechWarrior* p, int32_t off);

namespace {
// The real built-ins, as linked, before any setup puts stand-ins over them.
struct RealRoutines {
  AblGameRoutine table[0xc9];
  RealRoutines() { std::memcpy(table, ablGameRoutines, sizeof table); }
} realRoutines;

// The log: (code, then up to nine values). An object's virtual call: its vtable slot, its part id, its arguments.
// The world's calls: the codes below (the test's own).
using Entry = std::array<int64_t, 10>;
std::vector<Entry> glog;
void L(std::initializer_list<int64_t> values) {
  Entry e{};
  size_t i = 0;
  for (int64_t v : values) e[i++] = v;
  glog.push_back(e);
}
int64_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fromBits(int32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
enum : int64_t {
  GROUP_MOVERS = 0x1000, GROUP_STATUS, SET_STRIKES,
  CREATE_OBJECT = 0x1008, SET_OBJ_TIMER, CHECK_OBJ_TIMER, SET_OBJ_STATUS, CHECK_OBJ_STATUS, SET_OBJ_TYPE,
  CHECK_OBJ_TYPE, SET_OBJ_POS, ACTIVATE_MECH, CALL_STRIKE, MUSIC, STOP_MUSIC, SFX, VIDEO, BETTY, ADD_TIMER,
  REMOVE_TIMER, ELEVATION, MARK_SEEN,
  // MC1-66's.
  NEEDS_REFIT = 0x101b, ORDER_CAPTURE, ORDER_FIXED, ADD_SALVAGE, REMOVE_SALVAGE, SET_RANGE, SET_TYPE_ID,
  // MC1-67's.
  POINT_PILOT = 0x1022, LAST_TARGET, SET_TARGET, SET_MOVE_GOAL, MOVE_PATH, ATTACKER_INFO, ATTACKERS, ALARM,
  RADIO_MSG, TAC_PARAMS, ORDER_WAIT, ORDER_MOVE_POINT, ORDER_MOVE_OBJECT, ORDER_POWER_UP, ORDER_POWER_DOWN,
  ORDER_ATTACK, ORDER_WITHDRAW, ORDER_REFIT, ORDER_LOAD, ORDER_DEPLOY, GROUP_MOVE_POINT, GROUP_MOVE_OBJECT,
  GROUP_POWER_DOWN, GROUP_POWER_UP, GROUP_ATTACK, GROUP_WITHDRAW, VISUAL_RANGE, SET_CHALLENGER, CHALLENGER,
};

// The teams (the real ones, a test's own, kept apart from the game's): 0 the Clans', 1 the allies', 2 the Inner
// Sphere's. Each one's roster of part ids is kept here (the game's is in systemHeap).
Team teams[3];
int32_t rosterStore[3][64];
// The potential contacts the teams' lists name: one record for each object (its owner), made with the world.
PotentialContactManager* contactManager = nullptr;
std::vector<_PotentialContact> contactRecords;
std::vector<BigGameObject*> contactOwners;
// The commanders' groups (commander * 32 + group) and their movers.
std::map<int32_t, std::vector<GameObject*>> groups;
// The pilots: real MechWarriors (MC1-106), made and init'd with the world, by index. The pilot's pointers the
// built-ins read, the vehicle (+0x64) and the radio (+0x1e4c), are the real members; the radios are the world's own.
MechWarrior* pilotObj[16];
Radio radios[16];
int64_t pilotIndex(const void* p) {
  if (p == reinterpret_cast<void*>(intptr_t(-1))) return -1;
  for (int i = 0; i < 16; i++)
    if (p == pilotObj[i]) return 100 + i;
  return p ? -2 : 0;
}
int32_t pilotSlot(const void* p) { return int32_t(pilotIndex(p) - 100); }
// The groups CurGroup names (commander * 32 + group): a word each, its address the group.
int32_t groupTokens[96];
int64_t groupKey(const MoverGroup* g) {
  for (int i = 0; i < 96; i++)
    if (reinterpret_cast<const int32_t*>(g) == &groupTokens[i]) return i;
  return g ? -2 : -1;
}
// What a pilot was last attacked by and when (getAttackerInfo's): (pilot, attacker id, the time).
std::vector<AttackerRecStandIn> attackerRecs;
std::vector<int32_t> attackerPilots;
// The groups' point pilots (getPointPilot), -1 for none.
int32_t pointPilots[96];
// The master component list (getweaponranges reads a weapon's short range there).
std::vector<MasterComponent> masters;
// The mission's pilots (addprisoner's), counted from 1.
MechWarrior* warriors[17];
// The commanders (the real ones: their strikes left are what getstrikes, setstrikes and addstrikes reach).
Commander commanders[3];
struct World {
  int32_t fireRangeWord = 0, network = 0, scenario = 0, warriorCount = 0;
  float elevation = 0;
} world;

// What a test object answers and holds.
struct Data {
  int32_t awake = 0, exists = 0, disabled = 0, destroyed = 0, withdrawing = 0, commander = 0, side = 0;
  int32_t control = 0, groupId = 0, team = -1, pilot = -1, moverGroup = -1;
  ObjectType* type = nullptr;
  float x = 0, y = 0, z = 0, distance = 0;
  std::set<int32_t> sees;
  // MC1-66's: getCurCV, isBuilding, isCaptured, isCaptureable, getDamage, getRefitPoints, needsRefit; the salvage.
  int32_t cv = 0, building = 0, captured = 0, captureable = 0, needRefit = 0;
  float damage = 0, refit = 0;
  SalvageItem* salvage = nullptr;
  // MC1-67's: getFireRange's -1 and -2 (the first set to optimal by calcOptimalRange), getContactType's answer and
  // tag, relFacingTo's and getVisualRange's answers, the challenger (its part id, 0 none).
  float fire1 = 0, fire2 = 0, optimal = 0, facing = 0, visual = 0;
  float fireArc = 0, viewFacing = 0;
  int32_t canPower = 1;
  int32_t blocker = 0;
  int32_t contactType = 0, tagged = 0, challenger = 0;
  // The mover's sensor slot (its +0x137; 0xff none) and whether its slot is broken (the slot's +4 in its inventory).
  int32_t sensorSlot = 0xff, slotBroken = 0;
  // The fields of the classes still to come (classField), each by its offset, room for four pointers.
  std::map<int32_t, std::array<uint64_t, 4>> fields;
};
std::map<const GameObject*, Data*> dataOf;
Data& D(const GameObject* o) { return *dataOf.at(o); }

// A test object: GObjT<GameObject>, or GObjT<Artillery> for an artillery piece (setsensorrange reads its own).
template <class B>
class GObjT : public B {
 public:
  using B::lineOfSight;
  using B::partId;
  Data d;
  GObjT() { dataOf[this] = &d; }
  static void operator delete(void* p) { ::operator delete(p); }
  ~GObjT() override;
  ObjectType* getObjectType() override {
    L({0x10, partId});
    return d.type;
  }
  int32_t underPlayerControl() override {
    L({0x2c, partId});
    return d.control;
  }
  int32_t getGroupId() override {
    L({0x30, partId});
    return d.groupId;
  }
  void setAwake(int32_t a) override {
    L({0x38, partId, a});
    d.awake = a;
  }
  Team* getTeam() override {
    L({0x68, partId});
    return d.team < 0 ? nullptr : &teams[d.team];
  }
  vector_3d getPosition() override {
    L({0x6c, partId});
    vector_3d p;
    p.x = d.x, p.y = d.y, p.z = d.z;
    return p;
  }
  // A stand-in: the position moved by the distance in x and the angle in y; z the flags' low byte.
  vector_3d relativePosition(float angle, float dist, uint32_t flags) override {
    L({0x70, partId, bits(angle), bits(dist), flags});
    vector_3d p;
    p.x = float(double(d.x) + double(dist)), p.y = float(double(d.y) + double(angle)), p.z = float(flags & 0xff);
    return p;
  }
  void setPotentialContact(int32_t level) override { L({0x80, partId, level}); }
  int32_t isDisabled() override {
    L({0xb8, partId});
    return d.disabled;
  }
  int32_t isDestroyed() override {
    L({0xbc, partId});
    return d.destroyed;
  }
  void setAlignment(int32_t a) override {
    L({0xc8, partId, a});
    d.side = a;
  }
  int32_t getCommanderId() override {
    L({0xd0, partId});
    return d.commander;
  }
  int32_t getContactType(int32_t teamId) override {
    L({0x98, partId, teamId});
    return d.contactType;
  }
  int32_t getContactType(int32_t teamId, int32_t& tagged) override {
    L({0x9c, partId, teamId});
    tagged = d.tagged;
    return d.contactType;
  }
  float relFacingTo(vector_3d goal, int32_t isMover) override {
    L({0xe8, partId, bits(goal.x), bits(goal.y), bits(goal.z), isMover});
    return d.facing;
  }
  float distanceFrom(const vector_3d& goal) override {
    L({0xd8, partId, bits(goal.x), bits(goal.y), bits(goal.z)});
    return d.distance;
  }
  int32_t lineOfSight(GameObject* target) override {
    int32_t part = target ? target->partId : 0;
    L({0xdc, partId, part});
    return d.sees.count(part) ? 1 : 0;
  }
  int32_t isWithdrawing() override {
    L({0x104, partId});
    return d.withdrawing;
  }
  MechWarrior* getPilot() override {
    L({0x110, partId});
    return d.pilot < 0 ? nullptr : pilotObj[d.pilot];
  }
  int32_t getAwake() override {
    L({0x128, partId});
    return d.awake;
  }
  int32_t getExists() override {
    L({0x12c, partId});
    return d.exists;
  }
  int32_t getExistsAndAwake() override {
    L({0x130, partId});
    return d.exists && d.awake ? 1 : 0;
  }
  int32_t getAlignment() override {
    L({0x174, partId});
    return d.side;
  }
  // MC1-66's.
  int32_t handleWeaponHit(_WeaponShotInfo* shot, int32_t chunk) override;
  float getDamage() override {
    L({0xc0, partId});
    return d.damage;
  }
  int32_t isBuilding() override {
    L({0x114, partId});
    return d.building;
  }
  int32_t isCaptureable() override {
    L({0x120, partId});
    return d.captureable;
  }
  GameObject* getCaptureBlocker(int32_t alignment) override {
    L({0x194, partId, alignment});
    return d.blocker ? this : nullptr;
  }
  void incrementAttackers() override { L({0x1b8, partId}); }
  void decrementAttackers() override { L({0x1bc, partId}); }
  void setCaptured() override { L({0x13c, partId}); }
  void clearCaptured() override { L({0x140, partId}); }
  int32_t isCaptured() override {
    L({0x144, partId});
    return d.captured;
  }
  void setTonnage(float tons) override { L({0x148, partId, bits(tons)}); }
  void setExplDmg(float v) override { L({0x178, partId, bits(v)}); }
  void setExplRad(float v) override { L({0x17c, partId, bits(v)}); }
  void setSalvage(SalvageItem* item) override {
    L({0x184, partId, item ? item->field00 : -1, item ? item->field01 : -1, item && item->next ? 1 : 0});
    d.salvage = item;
  }
  SalvageItem* getSalvage() override {
    L({0x188, partId});
    return d.salvage;
  }
  int32_t getCurCV() override {
    L({0x1a0, partId});
    return d.cv;
  }
  void setCurCV(int32_t cv) override { L({0x1a8, partId, cv}); }
  float getRefitPoints() override {
    L({0x1b0, partId});
    return d.refit;
  }
};

std::map<const void*, int32_t> partOfPointer;  // every object made, deleted ones too
std::set<const void*> deleted;
template <class B>
GObjT<B>::~GObjT() {
  L({0x0c, partId});
  deleted.insert(static_cast<GameObject*>(this));
}
int64_t partOf(const void* p) {
  if (p == nullptr) return 0;
  auto at = partOfPointer.find(p);
  return at == partOfPointer.end() ? -1 : at->second;
}
template <class B>
int32_t GObjT<B>::handleWeaponHit(_WeaponShotInfo* shot, int32_t chunk) {
  L({0x5c, partId, partOf(shot->attacker), shot->masterId, bits(shot->damage), shot->hitLocation,
     bits(shot->entryAngle), chunk});
  return 0;
}
using GObj = GObjT<GameObject>;
GameObject* objectOfPart(int32_t part) {
  for (auto& [o, d] : dataOf)
    if (o->partId == part) return const_cast<GameObject*>(o);
  return nullptr;
}
int64_t vecBits(const vector_3d& v, int k) { return bits(k == 0 ? v.x : k == 1 ? v.y : v.z); }
using GArt = GObjT<Artillery>;
// A unit a pilot can drive: its Mover fields are the port's own, the calls the orders make on it logged and answered
// from its data (slots as the original's: shutDown 0x310, startUp 0x314, canPowerUp 0x334, getFireArc 0x348,
// relViewFacingTo 0xec).
template <class B>
class GMoverT : public GObjT<B> {
 public:
  void shutDown() override { L({0x310, this->partId}); }
  void startUp() override { L({0x314, this->partId}); }
  int32_t canPowerUp() override {
    L({0x334, this->partId});
    return this->d.canPower;
  }
  float getFireRange(int32_t which) override {
    L({0x2c0, this->partId, which});
    return which == -1 ? this->d.fire1 : which == -2 ? this->d.fire2 : 0.0f;
  }
  float getFireArc() override {
    L({0x348, this->partId});
    return this->d.fireArc;
  }
  float relViewFacingTo(vector_3d goal) override {
    L({0xec, this->partId, bits(goal.x), bits(goal.y), bits(goal.z)});
    return this->d.viewFacing;
  }
};
using GMover = GMoverT<Mover>;
using GVehicle = GMoverT<GroundVehicle>;
using GBay = GObjT<TreeBuilding>;

// The sensors (the real ones: setsensorrange's), by the test's number.
std::map<const SensorSystem*, int32_t> sensorIds;
// A tree building's appearance: setTypeId logged.
class TestAppearance : public VFXAppearance {
 public:
  int32_t id = 0;
  void setTypeId(int32_t state, uint8_t subState) override { L({SET_TYPE_ID, id, state, subState}); }
};

int32_t putMovers(const std::vector<GameObject*>& movers, GameObject** list) {
  for (size_t i = 0; i < movers.size(); i++) list[i] = movers[i];
  return int32_t(movers.size());
}
int32_t* findCreated(int32_t part) {
  for (auto& r : createdPartRoster)
    if (r.part == part) return &r.created;
  return nullptr;
}

void setHooks() {
  AblGameHooks& h = ablGameHooks;
  h = AblGameHooks{};
  interfaceHooks.called = nullptr;
  h.networkGame = [] { return world.network; };
  h.groupMovers = [](int32_t c, int32_t g, GameObject** list) {
    L({GROUP_MOVERS, c, g});
    return putMovers(groups[c * 32 + g], list);
  };
  h.groupStatusCount = [](int32_t c, int32_t g, AblAddr counts) { L({GROUP_STATUS, c, g, counts}); };
  h.moverGroupMovers = [](GameObject* mover, GameObject** list) {
    int32_t g = D(mover).moverGroup;
    if (g < 0) return -1;
    L({GROUP_MOVERS, g / 32, g % 32});
    return putMovers(groups[g], list);
  };
  h.pilotStatus = [](MechWarrior* p) { return p->field34; };
  h.classField = [](GameObject* o, int32_t offset) -> void* { return D(o).fields[offset].data(); };
  h.needsRefit = [](GameObject* o, int32_t arg) {
    L({NEEDS_REFIT, o->partId, arg});
    return D(o).needRefit;
  };
  scenarioHooks.warriors = [](int32_t* count) -> MechWarrior** {
    if (!world.scenario) return nullptr;
    *count = world.warriorCount;
    return warriors;
  };
  h.addSalvage = [](GameObject* o) {
    L({ADD_SALVAGE, o->partId});
    return o->partId & 3;
  };
  h.removeSalvage = [](GameObject* o, int32_t arg) {
    L({REMOVE_SALVAGE, o->partId, arg});
    return (o->partId & 3) + 4;
  };
  h.fireRangeWord = [] { return world.fireRangeWord; };
  h.createScenarioObject = [](int32_t part) {
    L({CREATE_OBJECT, part});
    if (int32_t* created = findCreated(part)) *created = 1;
  };
  h.setObjectiveTimer = [](int32_t o, float ms) {
    L({SET_OBJ_TIMER, o, bits(ms)});
    return o * 3 + 1;
  };
  h.checkObjectiveTimer = [](int32_t o) {
    L({CHECK_OBJ_TIMER, o});
    return float(o) * 1.5f + 0.25f;
  };
  h.setObjectiveStatus = [](int32_t o, uint32_t s) {
    L({SET_OBJ_STATUS, o, s});
    return int32_t(uint32_t(o) + s);
  };
  h.checkObjectiveStatus = [](int32_t o) {
    L({CHECK_OBJ_STATUS, o});
    return uint32_t(o + 7);
  };
  h.setObjectiveType = [](int32_t o, uint32_t t) {
    L({SET_OBJ_TYPE, o, t});
    return int32_t(uint32_t(o) - t);
  };
  h.checkObjectiveType = [](int32_t o) {
    L({CHECK_OBJ_TYPE, o});
    return uint32_t(o * 2);
  };
  h.setObjectivePos = [](int32_t o, float x, float y, float z) { L({SET_OBJ_POS, o, bits(x), bits(y), bits(z)}); };
  interfaceHooks.called = [](uint32_t address, int32_t part, int32_t, int32_t, int32_t) {
    if (address == 0x6d05a0) L({ACTIVATE_MECH, part});
  };
  interfaceHooks.strikeCalled = [](int32_t type, vector_3d* p, GameObject* target, int32_t a4, int32_t a5, float a6) {
    L({CALL_STRIKE, type, p ? 1 : 0, p ? bits(p->x) : 0, p ? bits(p->y) : 0, p ? bits(p->z) : 0,
       target ? target->partId : 0, a4, a5, bits(a6)});
  };
  h.playABLDigitalMusic = [](int32_t t) { L({MUSIC, t}); };
  h.stopABLMusic = [] { L({STOP_MUSIC}); };
  h.playABLSFX = [](int32_t e) { L({SFX, e}); };
  h.playABLVideo = [](int32_t v) { L({VIDEO, v}); };
  h.playBettySample = [](uint32_t s) {
    L({BETTY, s});
    return int32_t(s + 100);
  };
  h.addTimer = [](int16_t id, int32_t ms) {
    L({ADD_TIMER, id, ms});
    return 0;
  };
  h.removeTimer = [](int16_t id) { L({REMOVE_TIMER, id}); };
  h.terrainElevation = [](vector_3d& p) {
    L({ELEVATION, bits(p.x), bits(p.y), bits(p.z)});
    return world.elevation;
  };
  h.markRadiusSeen = [](vector_3d& p, vector_3d& f, float arc, float range, uint8_t who) {
    L({MARK_SEEN, bits(p.x), bits(p.y), bits(p.z), bits(f.x), bits(f.y), bits(f.z), bits(arc), bits(range), who});
  };
  // MC1-67's: the pilots', the groups', the movers', the teams' and the sensors' calls.
  h.pilotField = [](MechWarrior* p, int32_t offset) -> void* { return probe_mw_field(p, offset); };
  h.attackerInfo = [](MechWarrior* p, uint32_t id) -> AttackerRecStandIn* {
    L({ATTACKER_INFO, pilotIndex(p), id});
    for (size_t k = 0; k < attackerRecs.size(); k++)
      if (attackerPilots[k] == pilotSlot(p) && attackerRecs[k].attackerId == id) return &attackerRecs[k];
    return nullptr;
  };
  h.attackers = [](MechWarrior* p, AblAddr list, float secs) {
    L({ATTACKERS, pilotIndex(p), list, bits(secs)});
    ablPut32(list, int32_t(pilotIndex(p) + 50));
    return 1;
  };
  h.pointPilot = [](MoverGroup* g) -> MechWarrior* {
    int64_t key = groupKey(g);
    L({POINT_PILOT, key});
    int32_t k = key >= 0 ? pointPilots[key] : -1;
    return k < 0 ? nullptr : pilotObj[k];
  };
  h.groupMoveToPoint = [](MoverGroup* g, int32_t a, int32_t b, vector_3d v, uint32_t flag) {
    L({GROUP_MOVE_POINT, groupKey(g), a, b, vecBits(v, 0), vecBits(v, 1), vecBits(v, 2), flag});
    return 21;
  };
  h.groupMoveToObject = [](MoverGroup* g, int32_t a, int32_t b, GameObject* o, uint32_t c) {
    L({GROUP_MOVE_OBJECT, groupKey(g), a, b, partOf(o), c});
    return 22;
  };
  h.groupPowerDown = [](MoverGroup* g, int32_t origin) {
    L({GROUP_POWER_DOWN, groupKey(g), origin});
    return 23;
  };
  h.groupPowerUp = [](MoverGroup* g, int32_t origin) {
    L({GROUP_POWER_UP, groupKey(g), origin});
    return 24;
  };
  h.groupAttackObject = [](MoverGroup* g, int32_t a, GameObject* t, int32_t b, int32_t c, int32_t d, int32_t e,
                           uint32_t flag) {
    L({GROUP_ATTACK, groupKey(g), a, partOf(t), b, c, d, e, flag});
    return 25;
  };
  h.groupWithdraw = [](MoverGroup* g, int32_t a, vector_3d v) {
    L({GROUP_WITHDRAW, groupKey(g), a, vecBits(v, 0), vecBits(v, 1), vecBits(v, 2)});
    return 26;
  };
  h.visualRange = [](GameObject* o) {
    L({VISUAL_RANGE, o->partId});
    return D(o).visual;
  };
  h.setChallenger = [](GameObject* o, GameObject* c) {
    L({SET_CHALLENGER, o->partId, partOf(c)});
    D(o).challenger = int32_t(partOf(c));
  };
  h.challenger = [](GameObject* o) -> GameObject* {
    L({CHALLENGER, o->partId});
    return D(o).challenger ? objectOfPart(D(o).challenger) : nullptr;
  };
  h.weaponsReady = [](GameObject* o, AblAddr list, int32_t count) {
    L({0x298, o->partId, list, count});
    return count + 1;
  };
  h.weaponsLocked = [](GameObject* o, AblAddr list, int32_t count) {
    L({0x29c, o->partId, list, count});
    return count + 2;
  };
  h.weaponsInRange = [](GameObject* o, AblAddr list, int32_t count, float distance) {
    L({0x2a0, o->partId, list, count, bits(distance)});
    return count + 3;
  };
  h.weaponShots = [](GameObject* o, int32_t w) {
    L({0x2a4, o->partId, w});
    return w * 2 + 1;
  };
  h.calcOptimalRange = [](GameObject* o, GameObject* t) {
    L({0x2b8, o->partId, partOf(t)});
    D(o).fire1 = D(o).optimal;
    return 0;
  };
  h.fireRange = [](GameObject* o, int32_t which) {
    L({0x2c0, o->partId, which});
    return which == -1 ? D(o).fire1 : which == -2 ? D(o).fire2 : 0.0f;
  };
  h.sortWeapons = [](GameObject* o, AblAddr list, int32_t*, int32_t a, int32_t b, int32_t c) {
    L({0x2fc, o->partId, list, a, b, c});
    return 0;
  };
  // The real teams' and sensors' own reaches into the movers and pilots, which are still stand-ins: the roster's
  // movers (getMoverFromPartId, real), a pilot's last target and status, a mover's challenger, and the sensor and
  // ECM slots of a mover's inventory.
  teamHooks = TeamHooks{};
  teamHooks.moverFromPartId = [](int32_t partId) -> GameObject* { return getMoverFromPartId(partId); };
  teamHooks.challenger = [](GameObject* m) { return ablGameHooks.challenger(m); };
  teamHooks.lastTarget = [](MechWarrior* p) { return p->getLastTarget(); };
  teamHooks.pilotState = [](MechWarrior* p) { return ablGameHooks.pilotStatus(p); };
  contactHooks = ContactHooks{};
  contactHooks.sensorSlot = [](GameObject* m) { return uint8_t(D(m).sensorSlot); };
  contactHooks.slotBroken = [](GameObject* m, uint8_t) { return D(m).slotBroken; };
}

std::vector<GameObject*> objects;
ObjectQueueNode* makeList(const char* name, GameObject** list, int32_t n) {
  auto* node = ::new ObjectQueueNode(name);
  node->head = n ? list[0] : nullptr;
  node->tail = n ? list[n - 1] : nullptr;
  for (int32_t i = 0; i < n; i++) list[i]->queueNext = i + 1 < n ? list[i + 1] : nullptr;
  return node;
}
}  // namespace

// The real built-ins back in ablGameRoutines (after probe_abl_run_setup), and the logging hooks.
PROBE void probe_ag_real() {
  for (int32_t k = 0; k < 0xc9; k++)
    if (realRoutines.table[k]) ablGameRoutines[k] = realRoutines.table[k];
  setHooks();
}
PROBE int32_t probe_ag_is_real(int32_t key) { return realRoutines.table[key] != nullptr ? 1 : 0; }

// A fresh world: no objects, lists, roster, groups or teams; the world's numbers. ints: numCommanders,
// fireRangeWord, network, sound (soundSystem set or not), allies (alliedTeam set or not), the home team (0 to 2),
// currentCreatorPart, the three teams' numbers and enemies; the elevation's bits; strikes: 12; created: 200 (part,
// created).
PROBE void probe_ag_world(const int32_t* ints, int32_t elevation, const int32_t* strikesIn, const int32_t* created) {
  glog.clear();
  objects.clear();
  dataOf.clear();
  sensorIds.clear();
  partOfPointer.clear();
  deleted.clear();
  groups.clear();
  std::memset(MoverRoster, 0, sizeof MoverRoster);
  std::memset(moverList, 0, sizeof moverList);
  objectList = nullptr, clanMechList = innerSphereMechList = nullptr;
  NumCommanders = ints[0], world.fireRangeWord = ints[1], world.network = ints[2];
  setTestNetwork(world.network, testMultiPlayer().isServer);
  world.elevation = fromBits(elevation);
  events.turn = 3, useSound = 0;  // (the frame count radioMessage wants; no sound: a radio's playMessage answers at once)
  soundSystem = ints[3] ? reinterpret_cast<SoundSystem*>(&world) : nullptr;  // (never reached: the hooks stand in)
  clanTeam = &teams[0];
  alliedTeam = ints[4] ? &teams[1] : nullptr;
  innerSphereTeam = &teams[2];
  homeTeam = &teams[ints[5]];
  currentCreatorPart = ints[6];
  for (int i = 0; i < 3; i++) {
    teams[i].init();  // (lets go of its sensors' array)
    std::memset(&teams[i].lists, 0, sizeof teams[i].lists);
    teams[i].id = ints[7 + i];
  }
  contactRecords.clear(), contactOwners.clear();
  potentialContactManager = nullptr;
  ContactSortList = nullptr;
  for (int c = 0; c < MAX_COMMANDERS; c++) CommanderTable[c] = c < 3 ? &commanders[c] : nullptr;
  HomeCommander = nullptr;
  for (int c = 0; c < 3; c++) {
    Commander& m = commanders[c];
    const int32_t* n = strikesIn + 4 * c;
    m.numSmallStrikes = n[0], m.numLargeStrikes = n[1], m.numSensorStrikes = n[2], m.numCameraDrones = n[3];
  }
  for (int i = 0; i < kCreatedPartRosterSize; i++)
    createdPartRoster[i].part = created[2 * i], createdPartRoster[i].created = created[2 * i + 1];
  CurObject = nullptr;
}
// A pilot let go (destroy, then its block), and made (in systemHeap, init'd, its status set): on the original's side
// MechWarrior's operator new and delete, init and destroy, one pilot at a time as here (the heap's blocks are
// compared).
PROBE uint32_t probe_ag_pilot_free(int32_t i) {
  if (pilotObj[i] == nullptr) return 0;
  const uint32_t block = heapObjectAddress(systemHeap, pilotObj[i]);
  pilotObj[i]->destroy();
  delete pilotObj[i];
  pilotObj[i] = nullptr;
  return block;
}
PROBE uint32_t probe_ag_pilot_make(int32_t i, int32_t status) {
  if (MechWarrior::sortList == nullptr) MechWarrior::sortList = new SortList;  // (a pilot's init makes it; an empty one: nothing here uses it)
  pilotObj[i] = new MechWarrior;
  pilotObj[i]->init();
  pilotObj[i]->field34 = status;
  radios[i] = Radio{};
  return heapObjectAddress(systemHeap, pilotObj[i]);
}
PROBE void probe_ag_pilots() {
  attackerRecs.clear(), attackerPilots.clear();
  for (int32_t& k : pointPilots) k = -1;
  masters.clear();
  MasterComponentList = nullptr, NumMasterComponents = 0;
}
// MC1-67's: a pilot's vehicle (+0x64, nullptr for none), radio (+0x1e4c: -1 none, else its enabled) and target
// (getLastTarget's).
PROBE void probe_ag_pilot_links(int32_t pilot, GameObject* vehicle, int32_t radio, GameObject* target) {
  MechWarrior* p = pilotObj[pilot];
  p->vehicle = static_cast<Mover*>(vehicle);
  p->radio = radio < 0 ? nullptr : &radios[pilot];
  radios[pilot].enabled = radio < 0 ? 1 : radio;
  radios[pilot].owner = p;
  p->targetObject = target;
}
// What getAttackerInfo finds: a pilot's attacker and the time it last attacked (its bits).
PROBE void probe_ag_attacker(int32_t pilot, uint32_t id, int32_t time) {
  attackerRecs.push_back(AttackerRecStandIn{id, fromBits(time)});
  attackerPilots.push_back(pilot);
}
// A group's point pilot.
PROBE void probe_ag_point(int32_t key, int32_t pilot) { pointPilots[key] = pilot; }
// The master component list: each component's short range (weapon.range[1], its bits).
PROBE void probe_ag_masters(const int32_t* ranges, int32_t n) {
  masters.assign(size_t(n), MasterComponent{});
  for (int32_t i = 0; i < n; i++) masters[size_t(i)].weapon.range[1] = fromBits(ranges[i]);
  MasterComponentList = n ? masters.data() : nullptr, NumMasterComponents = n;
}
// The scripts' selections and the orders' globals: CurWarrior (a pilot, -1 none), CurGroup (a group's key, -1
// none), CurContact, IsUnitOrder, CurAlarm, TacOrderOrigin, the scenario's time (its bits).
PROBE void probe_ag_selected(int32_t warrior, int32_t group, GameObject* contact, int32_t unitOrder, int32_t alarm,
                             int32_t origin, int32_t time) {
  CurWarrior = warrior < 0 ? nullptr : pilotObj[warrior];
  CurGroup = group < 0 ? nullptr : &groupTokens[group];
  CurContact = contact;
  IsUnitOrder = unitOrder, CurAlarm = alarm, TacOrderOrigin = origin;
  events.scenarioTime = fromBits(time);
}
// After a run: a pilot's block in the original's layout (its plain data; the pointers are 0 there), the names of its
// pointers in the layout's order (a part id of a test object, -1 a radio, 0 none, -2 another), and its radio's
// enabled (-1 none).
PROBE int32_t probe_ag_pilot_block(int32_t pilot, int32_t* out, int32_t* names) {
  uint64_t ptrs[32] = {};
  std::memset(out, 0, 0x1e60);
  probe_mw_get(pilotObj[pilot], reinterpret_cast<uint8_t*>(out), ptrs);
  for (int k = 0; k < 32; k++) {
    const void* q = reinterpret_cast<const void*>(ptrs[k]);
    names[k] = q == nullptr ? 0 : q == &radios[pilot] ? -1 : partOf(q) >= 0 ? int32_t(partOf(q)) : -2;
  }
  return pilotObj[pilot]->radio ? pilotObj[pilot]->radio->enabled : -1;
}
// After a run: CurWarrior (a pilot's index as pilotIndex gives it), CurContact's part id.
PROBE void probe_ag_selection(int32_t* out) {
  out[0] = int32_t(pilotIndex(CurWarrior));
  out[1] = int32_t(partOf(CurContact));
}
// A pilot's word at an offset (+0x18 its id, +0x2c its wounds' bits).
PROBE void probe_ag_pilot_field(int32_t pilot, int32_t offset, int32_t value) {
  if (void* at = probe_mw_field(pilotObj[pilot], offset)) std::memcpy(at, &value, 4);
}
PROBE int32_t probe_ag_pilot_word(int32_t pilot, int32_t offset) {
  int32_t value = 0;
  if (void* at = probe_mw_field(pilotObj[pilot], offset)) std::memcpy(&value, at, 4);
  return value;
}
// The scenario (none, or its pilots: indexes into the pilots, -1 for an empty slot), and the tactical map (set or
// not).
PROBE void probe_ag_scenario(int32_t has, const int32_t* list, int32_t n, int32_t tacticalMap) {
  world.scenario = has, world.warriorCount = n;
  std::memset(warriors, 0, sizeof warriors);
  for (int32_t i = 0; i < n && i < 16; i++)
    warriors[i + 1] = list[i] < 0 ? nullptr : pilotObj[list[i]];
  Terrain::terrainTacticalMap = tacticalMap ? reinterpret_cast<TacticalMap*>(&world) : nullptr;
}

// An object: ints (class, part id, status, awake, exists, disabled, destroyed, withdrawing, commander, side,
// control, groupId, team, pilot, moverGroup, its type's number or -1 for none; MC1-66's: cv, building, captured,
// captureable, damage's bits, refit points' bits, needsRefit's answer, 1 for an artillery piece; its type's words
// from +0x30 to +0x44; MC1-67's: the fire ranges' bits (-1, -2, optimal), relFacingTo's and getVisualRange's
// bits, getContactType's answer and tag, the challenger's part id); the bits of x, y, z and distance.
PROBE GameObject* probe_ag_object(const int32_t* ints, const int32_t* floats) {
  const bool moverClass = ints[0] == 2 || ints[0] == 3 || ints[0] == 4 || ints[0] == 8;
  GameObject* o = ints[23]          ? static_cast<GameObject*>(::new GArt)
                  : ints[0] == 3    ? static_cast<GameObject*>(::new GVehicle)
                  : moverClass      ? static_cast<GameObject*>(::new GMover)
                  : ints[0] == 0x1b ? static_cast<GameObject*>(::new GBay)
                                    : static_cast<GameObject*>(::new GObj);
  Data& d = D(o);
  o->objectClass = ints[0], o->partId = ints[1], o->status = ints[2];
  d.awake = ints[3], d.exists = ints[4], d.disabled = ints[5], d.destroyed = ints[6];
  d.withdrawing = ints[7], d.commander = ints[8], d.side = ints[9], d.control = ints[10];
  d.groupId = ints[11], d.team = ints[12], d.pilot = ints[13], d.moverGroup = ints[14];
  d.sensorSlot = ints[38], d.slotBroken = ints[39];
  if (moverClass) {
    auto* m = static_cast<Mover*>(o);
    m->localMoverId = ints[40];
    D(o).fireArc = fromBits(ints[41]), D(o).viewFacing = fromBits(ints[42]), D(o).canPower = ints[43];
    m->numWeapons = uint8_t(ints[44]);
    m->checkMapEdge = ints[45];
    D(o).blocker = ints[46];
  }
  if (ints[15] >= 0) {
    // Its class's type, its words from the original's +0x30 to +0x44 (ints[24] to ints[29]) where it has them.
    const uint32_t w30 = uint32_t(ints[24]);
    ObjectType* t = nullptr;
    switch (ints[0]) {
    case 0x10:
      t = ::new BuildingType, static_cast<BuildingType*>(t)->dmgLevel = w30;
      break;
    case 0x16:
      t = ::new TerrainObjectType, static_cast<TerrainObjectType*>(t)->dmgLevel = w30;
      break;
    case 0x1b:
      t = ::new TreeBuildingType, static_cast<TreeBuildingType*>(t)->dmgLevel = w30;
      break;
    case 0x1d:
      t = ::new TrainCarType, static_cast<TrainCarType*>(t)->damage = ints[29];
      break;
    case 0x1e:
      t = ::new TurretType, static_cast<TurretType*>(t)->dmgLevel = w30;
      break;
    case 0x1f:
      t = ::new GateType, static_cast<GateType*>(t)->dmgLevel = w30;
      break;
    default: {
      auto* m = ::new MiscTerrainObjectType;
      m->wallDmgLevel = w30, m->mediumWallDmgLevel = uint32_t(ints[25]);
      m->lightWallDmgLevel = uint32_t(ints[26]), m->bridgeDmgLevel = uint32_t(ints[27]);
      m->forestDmgLevel = uint32_t(ints[28]);
      t = m;
    }
    }
    t->objTypeNum = ints[15];
    d.type = t;
  }
  d.cv = ints[16], d.building = ints[17], d.captured = ints[18], d.captureable = ints[19];
  d.damage = fromBits(ints[20]), d.refit = fromBits(ints[21]), d.needRefit = ints[22];
  d.x = fromBits(floats[0]), d.y = fromBits(floats[1]), d.z = fromBits(floats[2]);
  d.distance = fromBits(floats[3]);
  // MC1-67's.
  d.fire1 = fromBits(ints[30]), d.fire2 = fromBits(ints[31]), d.optimal = fromBits(ints[32]);
  d.facing = fromBits(ints[33]), d.visual = fromBits(ints[34]);
  d.contactType = ints[35], d.tagged = ints[36], d.challenger = ints[37];
  objects.push_back(o);
  partOfPointer[o] = o->partId;
  partOfPointer[static_cast<BaseObject*>(o)] = o->partId;
  return o;
}
// The Mover members the orders read and write, after a run: status, checkMapEdge, numWeapons, localMoverId.
PROBE void probe_ag_members(GameObject* o, int32_t* out) {
  auto* m = static_cast<Mover*>(o);
  out[0] = int32_t(uint32_t(m->status)), out[1] = m->checkMapEdge, out[2] = m->numWeapons, out[3] = m->localMoverId;
}
// The path manager's first sixteen records (priority's bits, the pilot's block, selection index, move params, +0x10,
// +0x14, initPos), seven words each.
PROBE void probe_ag_requests(int32_t* out) {
  for (int32_t i = 0; i < 16; i++) {
    const _PathQueueRec& r = PathManager->pool[i];
    int32_t* w = out + 7 * i;
    w[0] = int32_t(bits(r.priority)), w[1] = int32_t(r.pilotBlock), w[2] = r.selectionIndex;
    w[3] = int32_t(r.moveParams), w[4] = r.field10, w[5] = r.field14, w[6] = r.initPos;
  }
}
PROBE void probe_ag_sees(GameObject* o, int32_t part) { D(o).sees.insert(part); }

// A field of an object (MC1-66), by its offset in the original's: kind 0 a word; 1 a pilot (vals[0] its index, -1
// the word -1, -2 none); 3 armor ((current's bits, most) each); 4 body locations ((current's bits, most, state)
// each); 5 a train (top speed's bits, speed's bits); 6 a building's appearance (its type's states, +0x94, +0x40);
// 7 a tree building's appearance (its number); 8 a sensor (its number; an artillery piece's own at +0xb4); 9 an
// object (ptr); 10 something there (a pointer to nothing the built-ins read); 11 the salvage ((a, b) each); 13 an
// inventory (MC1-67: each item's master id, 0x1c bytes each). (12, a name, only watched.)
PROBE void probe_ag_field(GameObject* o, int32_t offset, int32_t kind, const int32_t* vals, int32_t n,
                          GameObject* ptr) {
  Data& d = D(o);
  auto& slot = d.fields[offset];
  slot.fill(0);
  void* at = slot.data();
  if (dynamic_cast<TreeBuilding*>(o))
    if (void* real = buildingField(o, offset)) at = real;
  auto putPointer = [&](void* p) { std::memcpy(at, &p, sizeof p); };
  if (auto* vehicle = dynamic_cast<GroundVehicle*>(o)) {
    if (offset == 0x8e8 && kind == 10) vehicle->canCarry = 1;
  }
  if (auto* mover = dynamic_cast<Mover*>(o)) {
    if (offset == 0x7cc && kind == 10) mover->refitPartner = reinterpret_cast<GameObject*>(&world);
  }
  switch (kind) {
  case 0:
    std::memcpy(at, vals, 4);
    if (o->objectClass == 7 && dynamic_cast<GArt*>(o) && offset == 0xac)
      static_cast<Artillery*>(static_cast<GArt*>(o))->sensorRange = fromBits(vals[0]);
    break;
  case 1:
    for (int32_t i = 0; i < n; i++) {
      void* p = vals[i] == -1 ? reinterpret_cast<void*>(intptr_t(-1)) : vals[i] < 0 ? nullptr : pilotObj[vals[i]];
      std::memcpy(static_cast<char*>(at) + i * sizeof p, &p, sizeof p);
    }
    break;
  case 3: {
    auto* a = new ArmorLocationStandIn[size_t(n / 2) + 1]();
    for (int32_t i = 0; i < n / 2; i++) a[i].curArmor = fromBits(vals[2 * i]), a[i].maxArmor = uint8_t(vals[2 * i + 1]);
    putPointer(a);
    break;
  }
  case 4: {
    auto* b = new BodyLocationStandIn[size_t(n / 3) + 1]();
    for (int32_t i = 0; i < n / 3; i++) {
      b[i].curInternalStructure = fromBits(vals[3 * i]);
      b[i].maxInternalStructure = uint8_t(vals[3 * i + 1]), b[i].damageState = uint8_t(vals[3 * i + 2]);
    }
    putPointer(b);
    break;
  }
  case 5: {
    auto* t = new TrainStandIn;
    t->maxSpeed = fromBits(vals[0]), t->speed = fromBits(vals[1]);
    putPointer(t);
    break;
  }
  case 6: {
    auto* type = ::new VFXBuildingAppearanceType;  // (the global new: its own is a heap a test has none of)
    type->numAnimStates = uint32_t(vals[0]);
    auto* app = ::new VFXBuildingAppearance;
    app->buildingType = type;
    app->field94 = vals[1], app->currentFrame = vals[2];
    putPointer(app);
    break;
  }
  case 7: {
    auto* app = ::new TestAppearance;
    app->id = vals[0];
    putPointer(static_cast<VFXAppearance*>(app));
    break;
  }
  case 8: {
    SensorSystem* sensor = nullptr;
    if (vals[0]) {
      sensor = ::new SensorSystem;  // (its own new takes objectCache, none here)
      sensorIds[sensor] = vals[0];
      if (!dynamic_cast<GArt*>(o)) sensor->owner = o, sensor->teamIndex = 1;  // (a mover's: enabled() reads both)
    }
    if (GArt* art = dynamic_cast<GArt*>(o))
      static_cast<Artillery*>(art)->sensor = sensor;
    else
      putPointer(sensor);
    break;
  }
  case 9:
    putPointer(ptr);
    break;
  case 10:
    putPointer(&world);
    break;
  case 11: {
    SalvageItem* head = nullptr;
    for (int32_t i = n / 2 - 1; i >= 0; i--) {
      auto* item = new SalvageItem;
      item->field00 = uint8_t(vals[2 * i]), item->field01 = uint8_t(vals[2 * i + 1]), item->next = head;
      head = item;
    }
    d.salvage = head;
    break;
  }
  case 13: {
    auto* items = new InventoryStandIn[size_t(n) + 1]();
    for (int32_t i = 0; i < n; i++) items[i].masterID = uint8_t(vals[i]);
    putPointer(items);
    break;
  }
  default:
    break;
  }
}
// After a run, what a field holds now (the kinds above, 12 a name's bytes or -1 for none; n the count for 1, 3 and
// 4): into out, how many words.
PROBE int32_t probe_ag_watch(GameObject* o, int32_t offset, int32_t kind, int32_t n, int32_t* out) {
  Data& d = D(o);
  void* at = d.fields[offset].data();
  if (dynamic_cast<TreeBuilding*>(o))
    if (void* real = buildingField(o, offset)) at = real;
  void* p = nullptr;
  std::memcpy(&p, at, sizeof p);
  int32_t k = 0;
  switch (kind) {
  case 0:
    if (GArt* art = dynamic_cast<GArt*>(o); art && offset == 0xac)
      out[k++] = int32_t(bits(static_cast<Artillery*>(art)->sensorRange));
    else
      std::memcpy(&out[k++], at, 4);
    break;
  case 1:
    for (int32_t i = 0; i < n; i++) {
      void* q = nullptr;
      std::memcpy(&q, static_cast<char*>(at) + i * sizeof q, sizeof q);
      out[k++] = int32_t(pilotIndex(q));
    }
    break;
  case 3:
    for (int32_t i = 0; i < n; i++) out[k++] = int32_t(bits(static_cast<ArmorLocationStandIn*>(p)[i].curArmor));
    break;
  case 4:
    for (int32_t i = 0; i < n; i++)
      out[k++] = int32_t(bits(static_cast<BodyLocationStandIn*>(p)[i].curInternalStructure));
    break;
  case 5:
    out[k++] = int32_t(bits(static_cast<TrainStandIn*>(p)->speed));
    break;
  case 6:
    out[k++] = static_cast<VFXBuildingAppearance*>(p)->field94;
    out[k++] = static_cast<VFXBuildingAppearance*>(p)->currentFrame;
    break;
  case 11:
    for (SalvageItem* item = d.salvage; item && k < 64; item = item->next)
      out[k++] = item->field00, out[k++] = item->field01;
    break;
  case 12:
    if (p == nullptr) {
      out[k++] = -1;
    } else {
      for (const char* c = static_cast<const char*>(p); *c && k < 300; c++) out[k++] = uint8_t(*c);
    }
    break;
  default:
    break;
  }
  return k;
}
// The exe's strings for cLoadString (setbuildingname's).
PROBE int32_t probe_ag_strings(const char* exe) { return loadStringResources(exe) ? 1 : 0; }
// A key run by another routine (the preserved ones' tests): address one of ablPreservedGameRoutines', or 0 for
// the routine at key from.
PROBE int32_t probe_ag_redirect(int32_t key, uint32_t address, int32_t from) {
  if (address == 0) {
    ablGameRoutines[key] = realRoutines.table[from];
    return 1;
  }
  for (const AblPreservedRoutine& r : ablPreservedGameRoutines)
    if (r.address == address) {
      ablGameRoutines[key] = r.routine;
      return 1;
    }
  return 0;
}

// A list of movers for a commander's group (commander * 32 + group) or a team (-1 - team).
PROBE void probe_ag_movers(int32_t which, GameObject** movers, int32_t n) {
  std::vector<GameObject*> v(movers, movers + n);
  groups[which] = v;
}
// A team (0 the Clans', 1 the allies', 2 the Inner Sphere's): its side, its roster's part ids (to 64), and the
// records its sight list and sensor list name (the world's objects by their place in the order made: up to 7 and 4
// each in the lists, wherever the original's lists are), its sensors' owners (to 3: each one a sensor with that
// owner, its team index 0).
PROBE void probe_ag_team(int32_t t, int32_t alignment, const int32_t* roster, int32_t rosterCount,
                         const int32_t* sight, int32_t sightCount, const int32_t* sensed, int32_t sensedCount,
                         GameObject** sensorOwners, int32_t sensorCount) {
  Team& team = teams[t];
  team.alignment = alignment;
  team.rosterSize = rosterCount;
  for (int32_t i = 0; i < rosterCount && i < 64; i++) rosterStore[t][i] = roster[i];
  team.roster = rosterStore[t];
  team.lists.numLOSContacts = sightCount;
  for (int32_t i = 0; i < sightCount; i++) team.setListEntry(team.lists.losContacts, i, int16_t(sight[i]));
  team.lists.numSensorContacts = sensedCount;
  for (int32_t i = 0; i < sensedCount; i++) team.setListEntry(team.lists.sensorContacts, i, int16_t(sensed[i]));
  if (sensorCount > 0) {
    team.sensors = new SensorSystem*[size_t(sensorCount)];
    for (int32_t i = 0; i < sensorCount; i++) {
      auto* sensor = ::new SensorSystem;
      sensor->owner = sensorOwners[i], sensor->team = &team, sensor->teamIndex = 0, sensor->range = 1.0f;
      sensor->teamSlot = t == 0 ? 1 : t == 1 ? 2 : 0;  // (the side's: the Inner Sphere 0, the Clans 1, the allies 2)
      team.sensors[i] = sensor;
    }
    team.maxSensors = team.numSensors = sensorCount;
  }
}
// The potential contacts: a record for each object (its place in the order made), its owner the object. The
// original's sight lists read the owner by the record's index.
PROBE void probe_ag_contacts(GameObject** owners, int32_t n) {
  contactRecords.assign(size_t(n), _PotentialContact{});
  contactOwners.assign(size_t(n), nullptr);
  for (int32_t i = 0; i < n; i++) {
    contactRecords[size_t(i)].index = int16_t(i);
    contactRecords[size_t(i)].owner = 1;  // (the record's block: any, not 0)
    contactOwners[size_t(i)] = reinterpret_cast<BigGameObject*>(owners[i]);
  }
  contactManager = ::new PotentialContactManager;
  contactManager->maxContacts = n;
  contactManager->contacts = contactRecords.data();
  contactManager->owners = contactOwners.data();
  potentialContactManager = contactManager;
}
// getContacts' sort list, made before the first sort (the original's own is made on the first, from a heap a test
// has none of).
PROBE void probe_ag_sort_list() {
  ContactSortList = ::new SortList;
  ContactSortList->list = ::new SortListNode[200]();
  ContactSortList->maxSize = 200;
}
// objectList: the other objects' list first, then the Inner Sphere's mechs and the Clans'; MoverRoster.
PROBE void probe_ag_lists(GameObject** misc, int32_t nMisc, GameObject** is, int32_t nIs, GameObject** clan,
                          int32_t nClan) {
  ObjectQueueNode* first = makeList("Misc", misc, nMisc);
  innerSphereMechList = makeList("ISMechs", is, nIs);
  clanMechList = makeList("ClMechs", clan, nClan);
  first->next = innerSphereMechList;
  innerSphereMechList->next = clanMechList;
  objectList = ::new ObjectQueue;
  objectList->head = first, objectList->tail = clanMechList;
  for (GameObject* o : objects)
    if (o->partId >= 0x200 && o->partId < 0x1000) MoverRoster[o->partId - 0x200] = o;
}
PROBE void probe_ag_current(GameObject* o) { CurObject = static_cast<BaseObject*>(o); }

// The sensor of that test number's ranges, as the original's +0x14 to +0x28 (the range, the three by skill, the
// current range, the turn): 0 if none.
PROBE int32_t probe_ag_sensor_ranges(int32_t id, uint32_t* out) {
  for (auto& [sensor, n] : sensorIds) {
    if (n != id) continue;
    std::memcpy(out, &sensor->range, 4);
    std::memcpy(out + 1, sensor->skillRanges, 12);
    std::memcpy(out + 4, &sensor->currentRange, 4);
    std::memcpy(out + 5, &sensor->targetTurn, 4);
    return 1;
  }
  return 0;
}
// After a run: the selected object's part id (0 for none), moverList's part ids (-1 past the movers set),
// strikes (12), createdPartRoster (200), the objects' awake and side (2 each, in the order made; -9 once
// deleted).
PROBE void probe_ag_state(int32_t* out) {
  int32_t k = 0;
  out[k++] = int32_t(partOf(CurObject));
  for (GameObject* g : moverList) out[k++] = int32_t(partOf(g));
  for (Commander& m : commanders)
    out[k++] = m.numSmallStrikes, out[k++] = m.numLargeStrikes, out[k++] = m.numSensorStrikes,
    out[k++] = m.numCameraDrones;
  for (auto& r : createdPartRoster) out[k++] = r.part, out[k++] = r.created;
  for (GameObject* o : objects) {
    const bool gone = deleted.count(o) != 0;
    out[k++] = gone ? -9 : D(o).awake, out[k++] = gone ? -9 : D(o).side;
  }
}
PROBE int32_t probe_ag_log(int64_t* out, int32_t max) {
  const int32_t n = int32_t(glog.size());
  for (int32_t i = 0; i < n && i < max; i++) std::memcpy(out + 10 * i, glog[size_t(i)].data(), sizeof(Entry));
  glog.clear();
  return n;
}
