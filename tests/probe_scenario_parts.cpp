// The mission's parts' probe (tests/differential/test_scenario_parts.py, MC1-136): a Scenario with a parts table, the
// pilots' table, the held-back objects' list, and its createPartObject, createScenarioObject, destroyPartObject,
// destroyWarriors and destroy; the lists the objects are put on.
#include "netplayer.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "Lib/Heap.h"
#include "Object/gameobj.h"
#include "Object/elemntl.h"
#include "Object/gvehicl.h"
#include "Object/objtype.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/warrior.h"
#include "gui/events.h"
#include "abl/ablgame.h"
#include "mission/scenario.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
Scenario sp;
int32_t partCount = 0;
int32_t localPlayerId = 0;
std::vector<uint64_t> hookLog;  // (function, object, player) per call
Scenario* saved = nullptr;
std::vector<std::string> assertTexts;

void put32(uint8_t* image, int off, int32_t v) { std::memcpy(image + off, &v, 4); }
int32_t get32(const uint8_t* image, int off) {
  int32_t v;
  std::memcpy(&v, image + off, 4);
  return v;
}
}  // namespace

// A scenario with `count` parts, all zero, and the pilots table (list[0..pilots], the original's: an array of
// pointers in systemHeap), and the held-back objects' queue with one list.
PROBE void probe_sp_new(int32_t count, MechWarrior** list, int32_t pilots) {
  sp = Scenario();
  partCount = count;
  sp.parts = static_cast<ScenarioPart*>(heapObjectNew(systemHeap, size_t(count) * sizeof(ScenarioPart), uint32_t(count) * 0x58));
  if (list != nullptr) {
    sp.warriors = static_cast<MechWarrior**>(
        heapObjectNew(systemHeap, size_t(pilots + 1) * sizeof(MechWarrior*), uint32_t(pilots + 1) * 4));
    for (int32_t i = 0; i <= pilots; ++i) sp.warriors[i] = list[i];
    sp.numWarriors = pilots;
  }
  sp.scenarioObjectList = ::new ObjectQueue;
  sp.scenarioObjectList->addList(::new ObjectQueueNode("SCEN"));
  saved = events.scenario;
  events.scenario = &sp;
}
PROBE void probe_sp_restore() { events.scenario = saved; }

// A part from the original's 0x58 bytes (its object word is left: 0), and back out.
PROBE void probe_sp_set_part(int32_t i, const uint8_t* image) {
  ScenarioPart& p = sp.parts[i];
  std::memset(&p, 0, sizeof p);
  p.objectNumber = get32(image, 4), p.paintScheme = get32(image, 8), p.awake = get32(image, 0xc);
  p.onMap = get32(image, 0x10), p.destroyed = get32(image, 0x14);
  std::memcpy(&p.x, image + 0x18, 12);
  std::memcpy(&p.velocity, image + 0x24, 4);
  std::memcpy(&p.rotation, image + 0x28, 4);
  p.gesture = get32(image, 0x2c);
  p.alignment = int8_t(image[0x30]), p.team = int8_t(image[0x31]);
  p.commanderId = get32(image, 0x34), p.field38 = get32(image, 0x38);
  p.controlType = get32(image, 0x3c), p.controlData = get32(image, 0x40);
  std::memcpy(p.profile, image + 0x44, 12);
  p.warriorIndex = get32(image, 0x50), p.unitNumber = get32(image, 0x54);
}
PROBE GameObject* probe_sp_get_part(int32_t i, uint8_t* image) {
  const ScenarioPart& p = sp.parts[i];
  std::memset(image, 0, 0x58);
  put32(image, 4, p.objectNumber), put32(image, 8, p.paintScheme), put32(image, 0xc, p.awake);
  put32(image, 0x10, p.onMap), put32(image, 0x14, p.destroyed);
  std::memcpy(image + 0x18, &p.x, 12);
  std::memcpy(image + 0x24, &p.velocity, 4);
  std::memcpy(image + 0x28, &p.rotation, 4);
  put32(image, 0x2c, p.gesture);
  image[0x30] = uint8_t(p.alignment), image[0x31] = uint8_t(p.team);
  put32(image, 0x34, p.commanderId), put32(image, 0x38, p.field38);
  put32(image, 0x3c, p.controlType), put32(image, 0x40, p.controlData);
  std::memcpy(image + 0x44, p.profile, 12);
  put32(image, 0x50, p.warriorIndex), put32(image, 0x54, p.unitNumber);
  return p.object;
}
PROBE void probe_sp_set_object(int32_t i, GameObject* object) { sp.parts[i].object = object; }

PROBE void probe_sp_create(int32_t i) { sp.createPartObject(i); }
PROBE void probe_sp_create_scenario(int32_t partId) { sp.createScenarioObject(partId); }
PROBE void probe_sp_destroy_part(int32_t i) { sp.destroyPartObject(i); }
PROBE void probe_sp_destroy_warriors() { sp.destroyWarriors(); }
PROBE void probe_sp_destroy() { sp.destroy(); }

// The pilots' table now: its count, then each pointer (null when let go).
PROBE int32_t probe_sp_warriors(MechWarrior** out, int32_t max) {
  if (sp.warriors == nullptr) return -1;
  for (int32_t i = 0; i <= sp.numWarriors && i < max; ++i) out[i] = sp.warriors[i];
  return sp.numWarriors;
}
PROBE int32_t probe_sp_flags(int32_t* out) {
  out[0] = sp.parts != nullptr, out[1] = sp.scenarioObjectList != nullptr, out[2] = sp.warriors != nullptr;
  out[3] = endingScenario, out[4] = sp.numWarriors;
  return 5;
}

// A queue's objects, list by list (a null between lists): which 0 scenarioObjectList, 1 objectList.
PROBE int32_t probe_sp_list(int32_t which, BaseObject** out, int32_t max) {
  ObjectQueue* queue = which == 0 ? sp.scenarioObjectList : objectList;
  int32_t n = 0;
  for (ObjectQueueNode* node = queue ? queue->head : nullptr; node != nullptr; node = node->next) {
    for (BaseObject* o = node->head; o != nullptr; o = o->queueNext)
      if (n < max) out[n++] = o;
    if (n < max) out[n++] = nullptr;
  }
  return n;
}
PROBE int32_t probe_sp_clear_list(int32_t which) {
  ObjectQueue* queue = which == 0 ? sp.scenarioObjectList : objectList;
  for (ObjectQueueNode* node = queue ? queue->head : nullptr; node != nullptr; node = node->next)
    node->head = node->tail = nullptr;
  return 0;
}

// The network game's roster calls (MultiPlayer's, not ported): logged, as (1 mover, 2 player's mover, 3 local).
PROBE void probe_sp_mp(int32_t on, int32_t localId) {
  hookLog.clear();
  localPlayerId = localId;
  if (!on) {
    events.MPlayer = nullptr;
    scenarioHooks.addToMoverRoster = nullptr;
    scenarioHooks.addToPlayerMoverRoster = nullptr;
    scenarioHooks.addToLocalMovers = nullptr;
    return;
  }
  testMultiPlayer().localPlayer = localId;
  events.MPlayer = &testMultiPlayer();
  scenarioHooks.addToMoverRoster = [](Mover* m) { hookLog.insert(hookLog.end(), {1, reinterpret_cast<uint64_t>(m), 0}); };
  scenarioHooks.addToPlayerMoverRoster = [](int32_t player, Mover* m) {
    hookLog.insert(hookLog.end(), {2, reinterpret_cast<uint64_t>(m), uint64_t(uint32_t(player))});
  };
  scenarioHooks.addToLocalMovers = [](Mover* m) { hookLog.insert(hookLog.end(), {3, reinterpret_cast<uint64_t>(m), 0}); };
}
PROBE int32_t probe_sp_mp_log(uint64_t* out, int32_t max) {
  const int32_t n = int32_t(hookLog.size());
  for (int32_t i = 0; i < n && i < max; ++i) out[i] = hookLog[size_t(i)];
  hookLog.clear();
  return n / 3;
}

// The parts a script makes later (createdPartRoster, 0x00808ca8: a part id and 1 when created, 8 bytes each).
PROBE void probe_sp_roster(int32_t count, const int32_t* ids) {
  currentCreatorPart = count;
  for (int32_t i = 0; i < count; ++i) createdPartRoster[i].part = ids[i], createdPartRoster[i].created = 0;
}
PROBE int32_t probe_sp_roster_get(int32_t* created) {
  for (int32_t i = 0; i < currentCreatorPart; ++i) created[i] = createdPartRoster[i].created;
  return currentCreatorPart;
}

// ElementalType::handleDestruction (the original's 0x0065b3b0) is a hook (MC1-109): logged here, as 5 (the collidee, its
// type's block, which the object's removal may let go before the test reads it), and answered 1; every other type's
// goes on to the hook that was there.
PROBE void probe_sp_hooks(int32_t on) {
  static int32_t (*previous)(ObjectType*, GameObject*, GameObject*) = nullptr;
  static bool hooked = false;
  if (!on) {
    if (hooked) objectTypeHooks.handleDestruction = previous;
    hooked = false;
    return;
  }
  if (hooked) return;
  previous = objectTypeHooks.handleDestruction;
  hooked = true;
  objectTypeHooks.handleDestruction = [](ObjectType* type, GameObject* collidee, GameObject* collider) -> int32_t {
    if (dynamic_cast<ElementalType*>(type) != nullptr) {
      hookLog.insert(hookLog.end(), {5u, reinterpret_cast<uint64_t>(collidee), ObjectType::blockOf(type)});
      return 1;
    }
    return previous != nullptr ? previous(type, collidee, collider) : 0;
  };
}

// ---- destroy's world: every global it tests null but the sides and the pilots, the blocks it frees given.

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Engine/elements.h"
#include "Object/objwtch.h"
#include "main.h"
#include "gui/asystem.h"
#include "Camera/camlist.h"
#include "Engine/ceglist.h"
#include "Engine/crater.h"
#include "Lib/Pqueue.h"
#include "Object/collsn.h"
#include "Object/comndr.h"
#include "Object/contact.h"
#include "Object/fire.h"
#include "Object/smokmgr.h"
#include "Object/team.h"
#include "Object/train.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "gui/asystem.h"
#include "sprite/sprtmgr.h"

// The blocks destroy frees, from systemHeap in the order the test's original makes them: the objectives (count of
// 0x70), tempBuffer, the six sensor shapes (sizes), one each; none when the size is 0.
PROBE void probe_sp_blocks(int32_t objectives, int32_t tempSize, const int32_t* shapeSizes, int32_t numObjectives) {
  sp.numObjectives = numObjectives;
  sp.objectives = objectives > 0 ? static_cast<ScenarioObjective*>(systemHeap->malloc(uint32_t(objectives) * 0x70)) : nullptr;
  tempBuffer = tempSize > 0 ? static_cast<uint8_t*>(systemHeap->malloc(uint32_t(tempSize))) : nullptr;
  for (int32_t i = 0; i < 6; ++i)
    sp.sensorShapes[i] = shapeSizes[i] > 0 ? static_cast<uint8_t*>(systemHeap->malloc(uint32_t(shapeSizes[i]))) : nullptr;
}

// Every global destroy tests but the teams and the commanders: null (kept, to put back after).
static std::vector<std::pair<void**, void*>> nulled;
PROBE void probe_sp_null_world() {
  nulled.clear();
  auto null = [](auto& global) {
    nulled.emplace_back(reinterpret_cast<void**>(&global), reinterpret_cast<void*>(global));
    global = nullptr;
  };
  null(collisionSystem), null(ElementList), null(craterManager), null(land), null(sensorSystemManager);
  null(potentialContactManager), null(objectTypeManager), null(trainManager), null(smokeManager);
  null(appearanceTypeList), null(spriteManager), null(cameraList), null(eye), null(GameMap), null(GameObjectMap);
  null(GlobalMoveMap), null(PathFindMap), null(PathManager), null(openList), null(objectList), null(clanMechList);
  null(innerSphereMechList), null(iconList), null(weaponList), null(objectWatchers);
  sp.module = 0, sp.moduleParams = 0, sp.savedPalette = nullptr, sp.numObjectives = 0;
  endingScenario = 0;
}
PROBE void probe_sp_put_back_world() {
  for (auto& [at, value] : nulled) *at = value;
  nulled.clear();
}

// What is left after destroy, as flags: the globals (null: 0), the scenario's fields.
PROBE int32_t probe_sp_left(int32_t* out) {
  int32_t n = 0;
  for (const void* p : {static_cast<const void*>(collisionSystem), static_cast<const void*>(ElementList),
                        static_cast<const void*>(craterManager), static_cast<const void*>(land),
                        static_cast<const void*>(sensorSystemManager), static_cast<const void*>(potentialContactManager),
                        static_cast<const void*>(objectTypeManager), static_cast<const void*>(trainManager),
                        static_cast<const void*>(smokeManager), static_cast<const void*>(appearanceTypeList),
                        static_cast<const void*>(spriteManager), static_cast<const void*>(cameraList),
                        static_cast<const void*>(GameMap), static_cast<const void*>(GameObjectMap),
                        static_cast<const void*>(GlobalMoveMap), static_cast<const void*>(PathFindMap),
                        static_cast<const void*>(PathManager), static_cast<const void*>(openList),
                        static_cast<const void*>(tempBuffer), static_cast<const void*>(Fire::maxFiresList),
                        static_cast<const void*>(clanTeam), static_cast<const void*>(alliedTeam),
                        static_cast<const void*>(innerSphereTeam), static_cast<const void*>(TeamTable[0]),
                        static_cast<const void*>(TeamTable[1]), static_cast<const void*>(TeamTable[2]),
                        static_cast<const void*>(waypointMarkers)})
    out[n++] = p != nullptr;
  out[n++] = NumCommanders > 0 && CommanderTable[0] != nullptr;
  out[n++] = CommanderTable[1] != nullptr;
  out[n++] = sp.parts != nullptr, out[n++] = sp.objectives != nullptr, out[n++] = sp.scenarioObjectList != nullptr;
  out[n++] = sp.warriors != nullptr, out[n++] = sp.numWarriors, out[n++] = endingScenario;
  for (int32_t i = 0; i < 6; ++i) out[n++] = sp.sensorShapes[i] != nullptr;
  out[n++] = sp.moduleParams != 0, out[n++] = sp.module != 0, out[n++] = eye != nullptr;
  return n;
}

// The Assert reports (the report's dialog stood in for: the text and the flags), taken and cleared.
PROBE void probe_sp_asserts(int32_t on) {
  static std::string reports;
  static UserHeap* reportHeap = nullptr;
  if (!on) {
    assertHooks = AssertHooks{};
    return;
  }
  assertHooks.stopMovies = [] {
    reportHeap = systemHeap;
    systemHeap = nullptr;
  };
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
    assertTexts.push_back(assertState.exceptionText ? assertState.exceptionText : "");
    assertState.errorReturn = ERROR_RETURN_IGNORE;
    systemHeap = reportHeap;
  };
}
PROBE int32_t probe_sp_assert_text(int32_t i, char* out, int32_t max) {
  if (i >= int32_t(assertTexts.size())) {
    if (i == int32_t(assertTexts.size())) assertTexts.clear();
    return -1;
  }
  std::strncpy(out, assertTexts[size_t(i)].c_str(), size_t(max) - 1);
  out[max - 1] = 0;
  return 0;
}

// A scenario with only a pilots' table (list[0..pilots]), the table a block of the original's size.
PROBE void probe_sp_warriors_only(MechWarrior** list, int32_t pilots) {
  sp = Scenario();
  if (list != nullptr) {
    sp.warriors = static_cast<MechWarrior**>(
        heapObjectNew(systemHeap, size_t(pilots + 1) * sizeof(MechWarrior*), uint32_t(pilots + 1) * 4));
    for (int32_t i = 0; i <= pilots; ++i) sp.warriors[i] = list[i];
    sp.numWarriors = pilots;
  }
  saved = events.scenario;
  events.scenario = &sp;
}

// The heap's bytes at an address (as the original's), zeroed: the port's object stood beside its block, which holds
// what its last owner left there (the original's own bytes).
PROBE void probe_sp_zero(uint32_t address, uint32_t size) { std::memset(systemHeap->at(address), 0, size); }

// ---- createPartObject's guards, asked of the port alone (the original reads and writes through 0 there).

#include "Object/mech.h"
#include "sprite/mactor.h"
#include "Object/team.h"

namespace {
struct StandActor : MechActor {
  int32_t setGesture(uint32_t) override { return 0; }
};
struct StandVehicle : GroundVehicle {
  int32_t setControl(uint32_t, uint32_t, int32_t) override { return 0; }
  void setPosition(const vector_3d&) override {}
};
struct StandMech : BattleMech {
  int32_t setControl(uint32_t, uint32_t, int32_t) override { return 0; }
  void setPosition(const vector_3d&) override {}
};
// The type a part's object number names: its instance a bare vehicle (no appearance) or mech (a stand-in actor).
struct StandType : ObjectType {
  int32_t mode = 0;
  GameObject* createInstance() override {
    if (mode == 2) {
      auto* mech = ::new StandMech;
      static StandActor* actor = ::new StandActor;  // (never deleted: its destroy reads the sprite type)
      mech->appearance = actor;
      return mech;
    }
    auto* vehicle = ::new StandVehicle;
    vehicle->field8b8 = 1;  // (a vehicle whose appearance is wanted painted)
    vehicle->objectClass = 3;
    return vehicle;
  }
};
}  // namespace

// Part i (a slot with no object) made from a stand-in type, mode 0: no pilot at the part's index; 1: a pilot and no
// appearance; 2: a pilot, a mech with an appearance and no home team. out: the part's object (0/1), its part
// number, and what it left on scenarioObjectList. The object, the type and the slot's bytes are put back.
PROBE int32_t probe_sp_guard(int32_t i, int32_t mode, int32_t* out) {
  static UserHeap scratchSystem, scratchObjects;  // (the case's own memory: the world's heaps stay as they are)
  if (scratchSystem.getHeapPtr() == nullptr) {
    scratchSystem.init(0x100000, "guard system");
    scratchObjects.init(0x100000, "guard objects");
  }
  UserHeap* const savedSystemHeap = systemHeap;
  UserHeap* const savedObjectHeap = objectCache;
  const ScenarioPart slot = sp.parts[i];
  const int32_t typeNum = 0x7ff0 + mode;
  auto* type = new (0x38) StandType;
  type->objTypeNum = typeNum, type->mode = mode;
  objectTypeManager->add(type);
  ScenarioPart& part = sp.parts[i];
  std::memset(&part, 0, sizeof part);
  part.objectNumber = typeNum, part.paintScheme = -1, part.team = 3, part.alignment = 1;
  std::strcpy(part.profile, "NONE");
  systemHeap = &scratchSystem, objectCache = &scratchObjects;
  MechWarrior* pilot = nullptr;
  MechWarrior* const savedSlot = sp.warriors != nullptr ? sp.warriors[0] : nullptr;
  if (mode != 0) {
    pilot = ::new MechWarrior;
    pilot->init();
    sp.warriors[0] = pilot;
  } else if (sp.warriors != nullptr) {
    sp.warriors[0] = nullptr;
  }
  part.warriorIndex = 0;
  Team* const savedHome = homeTeam;
  if (mode == 2) homeTeam = nullptr;
  sp.createPartObject(i);
  homeTeam = savedHome;
  GameObject* object = part.object;
  out[0] = object != nullptr;
  out[1] = object != nullptr ? object->field08 : -1;
  if (object != nullptr) {
    for (ObjectQueueNode* list = sp.scenarioObjectList->head; list != nullptr; list = list->next) {
      BaseObject* previous = nullptr;
      for (BaseObject* at = list->head; at != nullptr; previous = at, at = at->queueNext)
        if (at == object) {
          list->removeNode(previous, at);
          break;
        }
    }
    if (mode == 2) {
      static_cast<StandMech*>(object)->appearance = nullptr;
      static_cast<StandMech*>(object)->~StandMech();
      ::operator delete(static_cast<void*>(static_cast<StandMech*>(object)));
    } else {
      static_cast<StandVehicle*>(object)->~StandVehicle();
      ::operator delete(static_cast<void*>(static_cast<StandVehicle*>(object)));
    }
  }
  if (pilot != nullptr) {
    pilot->~MechWarrior();
    ::operator delete(static_cast<void*>(pilot));
  }
  if (sp.warriors != nullptr) sp.warriors[0] = savedSlot;
  systemHeap = savedSystemHeap, objectCache = savedObjectHeap;
  objectTypeManager->remove(type);
  sp.parts[i] = slot;
  return 0;
}

// ---- destroy's objective timers: the application's manager with one timer per id, and the ids left after.

#include "gui/atimer.h"
#include "gui/display.h"

namespace {
aSystem* savedApplication = nullptr;
bool madeApplication = false;
}  // namespace

namespace {
UserHeap timerHeap;  // the timers' own memory: the world's systemHeap stays as the original's
struct TimerHeap {
  UserHeap* saved = systemHeap;
  TimerHeap() {
    if (timerHeap.getHeapPtr() == nullptr) timerHeap.init(0x100000, "timers");
    systemHeap = &timerHeap;
  }
  ~TimerHeap() { systemHeap = saved; }
};
}  // namespace

PROBE void probe_sp_timers(const int32_t* ids, int32_t n) {
  TimerHeap heap;
  if (!guiHeap) {
    guiHeap = new UserHeap;
    guiHeap->init(0x4000000, "GuiHeap");
  }
  savedApplication = application;
  madeApplication = application == nullptr;
  if (!application) application = new aSystem;
  application->timerManager = new aTimerManager;
  application->timerManager->Init();
  display.tickCount = [] { return 0u; };
  for (int32_t k = 0; k < n; ++k) application->AddTimer(application, int16_t(ids[k]), 1000, 0x1405, 0, 1);
}

PROBE int32_t probe_sp_timers_left(int32_t* out) {
  aTimerManager* m = application->timerManager;
  for (int32_t i = 0; i < m->count; ++i) out[i] = int32_t(uint16_t(m->slot(i)->id));
  return m->count;
}

PROBE void probe_sp_timers_end() {
  TimerHeap heap;
  application->timerManager->destroy();
  aTimerManager::operator delete(application->timerManager);
  application->timerManager = nullptr;
  if (madeApplication) application = savedApplication;
}
