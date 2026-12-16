// mission\Scenario.
#include "mission/scenario.h"
#include "network/multplyr.h"

#include <chrono>
#include <cmath>
#include <cstdio>

#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Appear/apprtype.h"
#include "Color/Color.h"
#include "Engine/ceglist.h"
#include "Engine/celement.h"
#include "Engine/elements.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Pqueue.h"
#include "Object/comndr.h"
#include "Object/elemntl.h"
#include "Object/fire.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/object.h"
#include "Object/objtype.h"
#include "Object/smokmgr.h"
#include "abl/ablgame.h"
#include "sprite/gvactor.h"
#include "sprite/lactor.h"
#include "Engine/crater.h"
#include "Lib/aError.h"
#include "Object/collsn.h"
#include "Object/contact.h"
#include "Object/gameobj.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "Object/train.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "abl/ablgen.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "gui/asystem.h"
#include "gui/atimer.h"
#include "gui/events.h"
#include "mission/mission.h"
#include "main.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"
#include "crt/x87trig.h"

ScenarioHooks scenarioHooks;

float minFrameLength = 0.25f;
uint32_t MissionStartTime = 0;
float runningTime = 0.0f;
int32_t collisionSwitch = 1;
int32_t maxDeployTonnage = 0;
int32_t curDeployTonnage = 0;
uint8_t footPrints = 1;
int32_t tonnageDivisor = 5;
int32_t resourcesPerTonDivided = 200;
void* thisInstance = nullptr;
int32_t endingScenario = 0;          // 0x0080944c
uint8_t* waypointMarkers = nullptr;  // 0x00809440

namespace {
constexpr int32_t TIMER_BASE = 0x49f1;

bool inRange(const Scenario* s, int32_t objective) { return objective >= 0 && objective < s->numObjectives; }
// FIX (A): docs/fixes.md (Scenario::update): timeGetTime 0x0077a304 (import) is a steady clock in milliseconds; the
// hook is a test seam.
uint32_t gameClock() {
  if (scenarioHooks.timeGetTime) return scenarioHooks.timeGetTime();
  return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}
}

// MCX.EXE 2.99.7.2601 @ 0x0072fa10 ?update@Scenario@@QAEJXZ (Scenario::update)
int32_t Scenario::update() {
  if (x87BelowOrEqual(shell.frameLength, 0.0)) shell.frameLength = 0.05f;  // 0x72fa2e
  if (!x87BelowOrEqual(shell.frameLength, minFrameLength)) shell.frameLength = minFrameLength;  // 0x72fa50
  if (dynamicFrameTiming == 0) dynamicFrameTiming = 1;
  events.scenarioTime = float(double(events.scenarioTime) + double(shell.frameLength));  // 0x72fa84
  if (MissionStartTime != 0) {
    const uint32_t elapsed = gameClock() - MissionStartTime;
    runningTime = float(double(elapsed) * 0.001);  // 0x72faa5
  } else if (events.MPlayer != nullptr && !x87BelowOrEqual(events.scenarioTime, 10.0)) {  // 0x72fabb
    Fatal(MissionStartTime, " runningTime is not working...why? ", nullptr);
  }
  events.actualTime = events.MPlayer != nullptr ? runningTime : events.scenarioTime;  // 0x72fadf, 0x72faf3
  const int32_t limit = events.scenario->timeLimit;  // 0x72fafe
  if (limit > 0) {
    if (timeWarningA == 0 && x87Below(double(limit) - double(events.actualTime), 120.0)) {  // 0x72fb1c
      // FIX (A): no sound system, no sample (the original calls it through 0). docs/fixes.md.
      if (soundSystem) soundSystem->playBettySample(8);
      timeWarningA = 1;
    }
    if (timeWarningB == 0 && x87Below(double(events.scenario->timeLimit) - double(events.actualTime), 30.0)) {  // 0x72fb5a
      if (soundSystem) soundSystem->playBettySample(7);
      timeWarningB = 1;
    }
  }
  const int32_t turnNow = events.turn + 1;
  const int32_t turnsEnd = int32_t(uint32_t(turnsA) + uint32_t(turnsB));
  nextStep = 0;
  prevStep = 0;
  events.turn = turnNow;
  if (turnNow < turnsEnd) {  // 0x72fba7
    noise = 1;
    noiseOdds = (turnsEnd - turnNow) * 10;  // 0x72fbb6
    return 0;
  }
  noise = 0;
  noiseOdds = 0;
  if (startMusic != 0) {
    if (soundSystem) {
      soundSystem->stopStaticNoise();
      if (soundSystem) soundSystem->playDigitalMusic(events.scenario->musicTune, false);  // 0x72fbed re-reads, 0x72fc06
    }
    application->showCursor(1);
    startMusic = 0;
    MissionStartTime = gameClock();  // 0x72fc20
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0072fc30 ?render@Scenario@@QAEJPAVaObject@@@Z (Scenario::render)
int32_t Scenario::render(aObject* window) {
  // FIX (A): no camera list, nothing (the original calls through 0). docs/fixes.md.
  if (events.turn > 1 && cameraList) cameraList->renderView(window);
  return 0;
}

MechWarrior** scenarioWarriors(int32_t* count) {
  *count = events.scenario != nullptr ? events.scenario->numWarriors : 0;  // +0x214, FIX (A): no mission
  return events.scenario != nullptr ? events.scenario->warriors : nullptr;  // +0x218
}

// MCX.EXE 2.99.7.2601 @ 0x007368b0 ?run@Scenario@@QAEJXZ (Scenario::run)
int32_t Scenario::run() {
  const bool network = events.MPlayer != nullptr;
  if (network && networkMissionHeld() == 0) {  // 0x7368c0
    if (scenarioHooks.processReceiveList) scenarioHooks.processReceiveList();
    return 0;
  }
  if (events.gamePaused != 0) {  // 0x7368d2
    if (cameraList) cameraList->update();
    return int32_t(events.scenarioResult);
  }
  // FIX (A): a world global that isn't there is passed over (the original calls through 0). docs/fixes.md.
  update();
  if (cameraList) cameraList->update();
  if (land) land->update();  // vtable +0x18
  if (craterManager) craterManager->update();
  if (PathManager) PathManager->update();
  if (trainManager) trainManager->UpdateTrains();
  if (objectList) objectList->update();
  if (clanTeam) clanTeam->updateSensors();  // vtable +0x20
  if (alliedTeam) alliedTeam->updateSensors();
  if (innerSphereTeam) innerSphereTeam->updateSensors();
  if (potentialContactManager) potentialContactManager->updateStatus();
  if (collisionSwitch != 0 && collisionSystem) collisionSystem->checkObjects();
  if (events.turn <= 1) startObjectiveTimers();  // 0x73696e
  ABLModule* mission = ABLModule::at(module);
  if (network) {
    CurMultiplayCode = 0;
    CurMultiplayParam = 0;
    mission->execute(moduleParams);  // 0x6224d0
    CurMultiplayCode = 0;
    CurMultiplayParam = 0;
    const bool server = isNetworkServer();  // 0x7369ba
    if (server) {
      const int32_t result = mission->returnVal;
      events.scenarioResult = uint32_t(result);
      if (result != 0 && scenarioHooks.sendEndScenario) scenarioHooks.sendEndScenario(0, result);
    } else {
      events.scenarioResult = networkResult();
    }
    if (server && scenarioHooks.updateClients) scenarioHooks.updateClients();
    if (scenarioHooks.processReceiveList) scenarioHooks.processReceiveList();
  } else {
    mission->execute(moduleParams);
    events.scenarioResult = uint32_t(mission->returnVal);
  }
  return int32_t(events.scenarioResult);
}

// MCX.EXE 2.99.7.2601 @ 0x00737c60 ?objectInArea@Scenario@@QAEHPAVGameObject@@J@Z (Scenario::objectInArea)
int32_t Scenario::objectInArea(GameObject* object, int32_t area) {
  // FIX (A): no areas, a negative index or no object: not in it (the original reads before the array or through 0).
  if (areas == nullptr || area >= numAreas || area < 0 || object == nullptr) return 0;
  const ScenarioArea& a = areas[area];
  // FIX (A): 0x737cd9 and 0x737cfe read [ebp - 0x10], a stack slot nothing sets; here 0.
  const double r = 0.0;
  const vector_3d p = object->getPosition();  // vtable +0x6c
  if (a.shape == 0) {
    const double s0 = double(a.x) - double(p.x);
    const double s1 = double(a.y) - double(p.y);
    const double s2 = double(a.z) - double(p.z);
    const double distance = std::sqrt(s2 * s2 + s1 * s1 + s0 * s0);
    return x87Below(distance, r) ? 1 : 0;  // 0x737cd9
  }
  if (a.shape != 1) return 0;
  if (!x87Below(r + double(a.x), double(p.x))) return 0;      // 0x737d0c
  if (x87BelowOrEqual(double(p.y) + double(a.x), double(p.x))) return 0;  // 0x737d1b
  if (!x87Below(double(p.x) + double(a.y), double(p.y))) return 0;  // 0x737d2c
  if (x87BelowOrEqual(double(p.z) + double(a.y), double(p.y))) return 0;  // 0x737d3c
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00737d60 ?startObjectiveTimers@Scenario@@QAEXXZ (Scenario::startObjectiveTimers)
void Scenario::startObjectiveTimers() {
  for (int32_t i = 0; i < numObjectives; ++i) {
    const float timer = objectives[i].timer;  // +0x54
    if (!x87BelowOrEqual(timer, 0.0)) setObjectiveTimer(i, float(double(timer) * 1000.0));
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00737dc0 ?setObjectiveTimer@Scenario@@QAEJJM@Z (Scenario::setObjectiveTimer)
int32_t Scenario::setObjectiveTimer(int32_t objective, float milliseconds) {
  if (!inRange(this, objective)) return SCENARIO_BAD_INDEX;
  const int16_t id = int16_t(objective + TIMER_BASE);
  application->RemoveTimer(application, id);
  application->AddTimer(application, id, crt_ftol(double(milliseconds)), 0x1405, 0, 1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00737e20 ?checkObjectiveTimer@Scenario@@QAEMJ@Z (Scenario::checkObjectiveTimer)
float Scenario::checkObjectiveTimer(int32_t objective) {
  if (!inRange(this, objective)) return 0.0f;
  aTimer* timer = application->timerManager->GetTimer(application, int16_t(objective + TIMER_BASE));
  uint32_t left = 0;
  if (timer) {
    const uint32_t due = timer->last + timer->interval;  // +0x04, +0x00
    left = uint32_t(crt_ftol(double(due) - double(events.scenarioTime) * 1000.0));
  }
  return float(double(left) * 0.001);
}

// MCX.EXE 2.99.7.2601 @ 0x00737eb0 ?setObjectiveStatus@Scenario@@QAEJJK@Z (Scenario::setObjectiveStatus)
int32_t Scenario::setObjectiveStatus(int32_t objective, uint32_t status) {
  if (!inRange(this, objective)) return SCENARIO_BAD_INDEX;
  objectives[objective].status = status;  // +0x58
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00737ef0 ?checkObjectiveStatus@Scenario@@QAEKJ@Z (Scenario::checkObjectiveStatus)
uint32_t Scenario::checkObjectiveStatus(int32_t objective) {
  if (!inRange(this, objective)) return 0x270f;
  return objectives[objective].status;
}

// MCX.EXE 2.99.7.2601 @ 0x00737f30 ?setObjectiveType@Scenario@@QAEJJK@Z (Scenario::setObjectiveType)
int32_t Scenario::setObjectiveType(int32_t objective, uint32_t type) {
  if (!inRange(this, objective)) return SCENARIO_BAD_INDEX;
  objectives[objective].type = type;  // +0x50
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00737f70 ?checkObjectiveType@Scenario@@QAEKJ@Z (Scenario::checkObjectiveType)
uint32_t Scenario::checkObjectiveType(int32_t objective) {
  if (!inRange(this, objective)) return 0x270f;
  return objectives[objective].type;
}

// MCX.EXE 2.99.7.2601 @ 0x00737fb0 ?setObjectivePos@Scenario@@QAEXJMMM@Z (Scenario::setObjectivePos)
void Scenario::setObjectivePos(int32_t objective, float x, float y, float z) {
  if (!inRange(this, objective)) return;
  ScenarioObjective& o = objectives[objective];
  o.x = x;  // +0x5c
  o.y = y;
  o.z = z;
}

// MCX.EXE 2.99.7.2601 @ 0x00737ff0 ?getResourcePoints@Scenario@@QAEJXZ (Scenario::getResourcePoints)
int32_t Scenario::getResourcePoints() {
  if (events.scenarioResult <= 3) return 0;  // 0x737ffb
  uint32_t points = 0;
  for (int32_t i = 0; i < SCENARIO_MAX_OBJECTIVES; ++i) {  // 0x738013
    const ScenarioObjective& o = objectives[i];
    if (o.status == 1 || events.mission->over != 0) points += uint32_t(o.resource);  // +0x58, +0x68, mission +0x44
  }
  return int32_t(points);
}

// MCX.EXE 2.99.7.2601 @ 0x00738030 ?setupBonus@Scenario@@QAEXXZ (Scenario::setupBonus)
void Scenario::setupBonus() {
  int32_t slot = 0;
  // FIX (A): the search stops at the ninth objective (the original reads +0x58 of a tenth, 0x738056). docs/fixes.md.
  while (slot < SCENARIO_MAX_OBJECTIVES && objectives[slot].status != SCENARIO_FREE_OBJECTIVE) ++slot;  // 0x738046
  Assert(slot < SCENARIO_MAX_OBJECTIVES, uint32_t(slot), " Too Many objectives in use ", nullptr);
  // FIX (A): all nine in use, no bonus (the original writes it past the table, 0x7380a3). docs/fixes.md.
  if (slot >= SCENARIO_MAX_OBJECTIVES) return;
  ScenarioObjective& bonus = objectives[slot];
  const int32_t tons = int32_t(uint32_t(maxDeployTonnage) - uint32_t(curDeployTonnage));
  const int32_t whole = tons / tonnageDivisor;  // 0x73809d
  bonus.status = 1;
  bonus.type = 3;
  bonus.resource = int32_t(uint32_t(whole) * uint32_t(resourcesPerTonDivided));  // 0x7380bd
  char format[0x100];
  format[0] = 0;
  cLoadString(thisInstance, 0x376, format, 0xfe);
  // FIX (A): the text is cut to the room left in the objectives' array (the original's sprintf runs on past it).
  const size_t room = size_t(SCENARIO_MAX_OBJECTIVES - slot) * sizeof(ScenarioObjective);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
  std::snprintf(bonus.name, room, format, int32_t(uint32_t(maxDeployTonnage) - uint32_t(curDeployTonnage)));
#pragma GCC diagnostic pop
}

// MCX.EXE 2.99.7.2601 @ 0x00738100 ?handleMultiplayMessage@Scenario@@QAEXJJ@Z (Scenario::handleMultiplayMessage)
void Scenario::handleMultiplayMessage(int32_t code, int32_t param) {
  if (multiplayHandler == 0) return;
  CurMultiplayCode = code;
  CurMultiplayParam = param;
  ABLModule::at(module)->execute(0, multiplayHandler, 0);  // 0x73812a
  CurMultiplayCode = 0;
  CurMultiplayParam = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00738150 ?checkAnyoneInCombat@Scenario@@QAEXXZ (Scenario::checkAnyoneInCombat)
void Scenario::checkAnyoneInCombat() {
  // FIX (A): no warriors array, none to look at (the original reads through it). Read from index 1 up to the count.
  for (int32_t i = 1; warriors != nullptr && i <= numWarriors; ++i) {  // 0x738177
    MechWarrior* pilot = warriors[i];
    if (pilot == nullptr || pilot->field34 != 0) continue;
    GameObject* target = pilot->getLastTarget();
    if (target == nullptr) continue;
    if (target->getAlignment() == int32_t(pilot->alignment)) continue;  // 0x738195
    if (target->getAlignment() == 0) continue;
    if (target->isDisabled() == 0) {  // vtable +0xb8
      inCombat = 1;
      return;
    }
  }
  inCombat = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007370f0 ?destroyWarriors@Scenario@@QAEXXZ (Scenario::destroyWarriors)
void Scenario::destroyWarriors() {
  if (warriors == nullptr) return;
  for (int32_t i = 0; i <= numWarriors; ++i) {
    MechWarrior* pilot = warriors[i];
    if (pilot == nullptr) continue;
    pilot->destroy();
    pilot->curTacOrder.destroy();
    pilot->lastTacOrder.destroy();
    for (int32_t k = 2; k >= 0; --k) pilot->tacOrder[k].destroy();
    MechWarrior::operator delete(pilot);
    warriors[i] = nullptr;
  }
  heapObjectDelete(systemHeap, warriors);
  warriors = nullptr;
  numWarriors = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00737bf0 ?destroyPartObject@Scenario@@QAEXJ@Z (Scenario::destroyPartObject)
void Scenario::destroyPartObject(int32_t part) {
  ScenarioPart& entry = parts[part];
  GameObject* object = entry.object;
  if (object == nullptr) return;
  object->getObjectType()->handleDestruction(object, nullptr);  // 0x737c0e
  for (ObjectQueueNode* list = objectList->head; list != nullptr; list = list->next)
    if (list->remove(object) != 0) break;
  entry.destroyed = 1;
  entry.awake = 0;
  entry.onMap = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007379d0 ?createScenarioObject@Scenario@@QAEXJ@Z (Scenario::createScenarioObject)
void Scenario::createScenarioObject(int32_t partId) {
  ObjectQueue* queue = scenarioObjectList;
  BaseObject* found = nullptr;
  found = queue->traverse(found);
  if (found == nullptr) return;
  while (found->partId != partId) {
    BaseObject* following = found->queueNext;
    if (following == nullptr) following = queue->traverse(found);
    found = following;
    if (following == nullptr) return;
  }
  auto* object = static_cast<GameObject*>(found);
  if (partId < 0x200 || partId > 0xfff) {
    Fatal(0, " Unknown Object in createScenarioObject ", nullptr);
    return;
  }
  for (ObjectQueueNode* list = queue->head; list != nullptr; list = list->next) {
    bool taken = false;
    BaseObject* previous = nullptr;
    for (BaseObject* at = list->head; at != nullptr; previous = at, at = at->queueNext) {
      if (at == object) {
        list->removeNode(previous, at);  // 0x737a73
        taken = true;
        break;
      }
    }
    if (taken) break;
  }
  ObjectQueueNode* mechList = object->getAlignment() != -1 ? innerSphereMechList : clanMechList;  // 0x737a86
  if (mechList != nullptr) mechList->addNode(object);
  object->setPotentialContact(object->objectClass == 4 ? 2 : 1);  // 0x737abc
  GameObjectMap->addObject(object);
  object->setExists(1);
  for (int32_t i = 0; i < currentCreatorPart; ++i) {
    if (createdPartRoster[i].part == object->partId) {
      createdPartRoster[i].created = 1;
      return;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007371b0 ?createPartObject@Scenario@@QAEXJ@Z (Scenario::createPartObject)
void Scenario::createPartObject(int32_t partNumber) {
  ScenarioPart& part = parts[partNumber];
  if (part.destroyed != 0) return;
  if (part.object != nullptr) return;
  part.object = createObject(part.objectNumber);
  if (part.object == nullptr) {
    char text[1024];
    std::snprintf(text, sizeof text, " Couldnt create object number %d  which is part Number %d", part.objectNumber,
                  partNumber);
    Fatal(uint32_t(part.objectNumber), text, nullptr);
    return;  // FIX (A): docs/fixes.md (Scenario::createPartObject).
  }
  GameObject* object = part.object;
  object->setAwake(part.awake);
  if (std::strcmp(part.profile, "NONE") != 0) {  // 0x737290
    FullPathFileName name;
    name.init(profilePath, part.profile, ".fit");
    auto* file = new FitIniFile;
    if (file->open(name, READ, 50) == 0) {
      if (object->init(file) != 0) Fatal(0xfaaf0007, " Bad Profile File ", nullptr);
    } else {
      FitIniFile saved;
      FullPathFileName savedName;
      savedName.init(saveTempPath, part.profile, ".fit");
      if (const int32_t error = saved.open(savedName, READ, 50); error != 0) Fatal(uint32_t(error), nullptr, nullptr);
      if (object->init(&saved) != 0) Fatal(0xfaaf0007, " Bad Profile File ", nullptr);
    }
    file->close();
    delete file;
  }
  Team* team = nullptr;
  switch (part.team) {
    case 0: team = innerSphereTeam; break;
    case 1: team = clanTeam; break;
    case 2: team = alliedTeam; break;
    default: break;
  }
  const int32_t objectClass = object->objectClass;
  MechWarrior* pilot = warriors != nullptr ? warriors[part.warriorIndex] : nullptr;
  // FIX (A): docs/fixes.md (Scenario::createPartObject): no pilot or no appearance leaves its paint scheme alone.
  const int32_t color = part.paintScheme == -1 && pilot != nullptr ? pilot->paintScheme : part.paintScheme;
  if (objectClass == 2) {
    auto* mech = static_cast<BattleMech*>(object);
    mech->setPilot(pilot);
    mech->setTeam(team);
    mech->calcWeaponEffectiveness(1);
    mech->calcWeaponEffectiveness(0);
    mech->calcWeaponRangeRatings();
    mech->captureable = part.unitNumber;  // 0x737525
    if (mech->appearance != nullptr) static_cast<MechActor*>(mech->appearance)->paletteIndex = color;  // 0x737552
  } else if (objectClass > 2 && objectClass < 5) {
    auto* mover = static_cast<Mover*>(object);
    mover->setPilot(pilot);
    mover->setTeam(team);
    mover->calcWeaponRangeRatings();
    const int32_t flag = objectClass == 3 ? static_cast<GroundVehicle*>(object)->field8b8
                                          : static_cast<Elemental*>(object)->field8b8;  // 0x737476
    if (flag != 0 && mover->appearance != nullptr) {
      if (objectClass == 3)
        static_cast<GVAppearance*>(mover->appearance)->paletteIndex = color;  // 0x7374a1
      else
        static_cast<ElementalActor*>(mover->appearance)->field80 = color;
    }
  }
  object->setControl(uint32_t(part.controlType), uint32_t(part.controlData), -1);
  object->setPosition(vector_3d{part.x, part.y, part.z});
  if (objectClass == 2 || objectClass == 3 || objectClass == 4 || objectClass == 8)
    static_cast<Mover*>(object)->setLastValidPosition(vector_3d{part.x, part.y, part.z});
  const double angle = double(part.rotation) * 0.0174532925199;  // 0x737629
  const float s = float(crtSin(angle));
  const float c = float(crtCos(angle));
  const vector_3d x = UnitX, y = UnitY;
  frame_of_ref frame;
  frame.i = vector_3d{float(y.x * s) + float(c * x.x), float(y.y * s) + float(x.y * c), float(y.z * s) + float(x.z * c)};
  frame.j = vector_3d{float(y.x * c) - float(x.x * s), float(y.y * c) - float(x.y * s), float(y.z * c) - float(x.z * s)};
  frame.k = UnitZ;
  object->setFrame(frame);
  if (objectClass == 2) {
    auto* actor = static_cast<MechActor*>(object->getAppearance());
    if (actor != nullptr) {
      actor->setGesture(uint32_t(part.gesture));
      // FIX (A): no home team (the original read address 8), no preload.
      if (homeTeam != nullptr && int32_t(part.alignment) == homeTeam->alignment)  // 0x737750
        actor->preloadGestures(part.gesture, part.rotation);
    }
  } else if (objectClass == 4) {
    auto* actor = static_cast<ElementalActor*>(object->getAppearance());
    if (actor != nullptr) {
      actor->setGesture(uint32_t(part.gesture));
      actor->preloadGestures(part.gesture, part.rotation);  // 0x7377a8
    }
  }
  object->field08 = partNumber;  // 0x7377b9
  if (events.MPlayer != nullptr) {
    auto* mover = static_cast<Mover*>(object);
    if (scenarioHooks.addToMoverRoster) scenarioHooks.addToMoverRoster(mover);
    if (scenarioHooks.addToPlayerMoverRoster) scenarioHooks.addToPlayerMoverRoster(part.commanderId, mover);
    if (part.commanderId == networkLocalPlayer() && scenarioHooks.addToLocalMovers)
      scenarioHooks.addToLocalMovers(mover);
  }
  if (part.onMap == 0) {
    object->setCommanderId(part.commanderId);
    object->setAlignment(int32_t(part.alignment));
    if (scenarioObjectList->head != nullptr) scenarioObjectList->head->addNode(object);  // 0x737981
    return;
  }
  if (objectClass < 2 || objectClass > 4) {
    object->setExists(1);
    if (objectList->head != nullptr) objectList->head->addNode(object);  // 0x7378ff
  } else {
    object->setCommanderId(part.commanderId);
    object->setAlignment(int32_t(part.alignment));
    ObjectQueueNode* list = part.alignment == -1 ? clanMechList : innerSphereMechList;  // 0x737872
    if (list != nullptr) list->addNode(object);
    object->setPotentialContact(objectClass == 4 ? 2 : 1);  // 0x7378ce
    object->setExists(1);
  }
  GameObjectMap->addObject(object);
}

// MCX.EXE 2.99.7.2601 @ 0x00736a50 ?destroy@Scenario@@QAEXXZ (Scenario::destroy)
void Scenario::destroy() {
  for (uint32_t id = 0x249f1; id < uint32_t(numObjectives) + 0x249f1; ++id) application->RemoveTimer(application, int16_t(id));
  endingScenario = 1;
  Assert(collisionSystem != nullptr, 0, " collisionSystem already NULL ", nullptr);
  if (collisionSystem != nullptr) {
    collisionSystem->destroy();
    CollisionSystem::operator delete(collisionSystem);
  }
  collisionSystem = nullptr;
  Assert(ElementList != nullptr, 0, " ElementList already NULL ", nullptr);
  if (ElementList != nullptr) {
    ElementList->free();
    ElementBuffer::operator delete(ElementList);
  }
  ElementList = nullptr;
  ElementPool::free();
  if (craterManager != nullptr) {
    craterManager->destroy();
    delete craterManager;
    craterManager = nullptr;
  }
  Assert(land != nullptr, 0, " land already NULL ", nullptr);
  if (land != nullptr) {
    land->destroy();  // 0x7367e0: Terrain's deleting destructor
    land->~Terrain();
    BaseObject::operator delete(land);
  }
  land = nullptr;
  Assert(scenarioObjectList != nullptr, 0, " scenarioObjectList already NULL ", nullptr);
  if (ObjectQueue* queue = scenarioObjectList; queue != nullptr) {
    while (queue->head != nullptr) {
      ObjectQueueNode* node = queue->head;
      ObjectQueueNode* following = node->next;
      node->destroy();
      delete node;
      queue->head = following;
    }
    queue->tail = nullptr;
    queue->head = nullptr;
    delete queue;
  }
  scenarioObjectList = nullptr;
  endObjects();
  if (sensorSystemManager != nullptr) {
    sensorSystemManager->destroy();
    delete sensorSystemManager;
    sensorSystemManager = nullptr;
    SensorSystem::sortList = nullptr;
    ContactSortList = nullptr;
  }
  if (potentialContactManager != nullptr) {
    potentialContactManager->destroy();
    potentialContactManager->~PotentialContactManager();
    heapObjectDelete(systemHeap, potentialContactManager);  // 0x00736c20
    potentialContactManager = nullptr;
  }
  if (objectTypeManager != nullptr) {
    objectTypeManager->destroy();
    delete objectTypeManager;  // 0x68e180: its deleting destructor, destroy again and the list let go
    objectTypeManager = nullptr;
  }
  if (trainManager != nullptr) {
    trainManager->destroy();
    TrainManager* manager = trainManager;
    manager->destroy();
    delete manager;
    trainManager = nullptr;
  }
  MechActor::destroyShadows();
  systemHeap->free(tempBuffer);
  tempBuffer = nullptr;
  Assert(parts != nullptr, 0, " parts already NULL ", nullptr);
  heapObjectDelete(systemHeap, parts);
  parts = nullptr;
  Assert(objectives != nullptr, 0, " parts already NULL ", nullptr);
  systemHeap->free(objectives);
  objectives = nullptr;
  for (int32_t i = 0; i < NumCommanders; ++i) {
    Commander* commander = CommanderTable[i];
    if (commander != nullptr) {
      commander->Commander::destroy();
      Commander::operator delete(commander);
    }
    CommanderTable[i] = nullptr;
  }
  for (Team** teamSlot : {&clanTeam, &alliedTeam, &innerSphereTeam}) {
    if (*teamSlot != nullptr) {
      (*teamSlot)->Team::destroy();
      ::operator delete(*teamSlot);
      *teamSlot = nullptr;
    }
  }
  TeamTable[0] = TeamTable[1] = TeamTable[2] = nullptr;
  for (const int32_t index : {0, 2, 4, 1, 3, 5}) {
    if (sensorShapes[index] != nullptr) {
      systemHeap->free(sensorShapes[index]);
      sensorShapes[index] = nullptr;
    }
  }
  if (smokeManager != nullptr) {
    smokeManager->destroy();
    delete smokeManager;
    smokeManager = nullptr;
  }
  Assert(appearanceTypeList != nullptr, 0, " appearanceTypeList already NULL ", nullptr);
  if (appearanceTypeList != nullptr) {
    appearanceTypeList->destroy();
    delete appearanceTypeList;
  }
  appearanceTypeList = nullptr;
  Assert(spriteManager != nullptr, 0, " spriteManager already NULL ", nullptr);
  if (spriteManager != nullptr) {
    spriteManager->destroy();
    delete spriteManager;
  }
  spriteManager = nullptr;
  Assert(cameraList != nullptr, 0, " cameraList already NULL ", nullptr);
  delete cameraList;  // 0x736820: CameraList's deleting destructor
  cameraList = nullptr;
  eye = nullptr;
  Assert(moduleParams != 0, 0, " scenarioParams already NULL ", nullptr);
  moduleParams = 0;  // 0x736f75; FIX (A): docs/fixes.md (Scenario::initScript).
  if (savedPalette != nullptr) {
    if (gamePalette != nullptr) {
      gamePalette->destroy();
      delete gamePalette;
    }
    gamePalette = savedPalette;
    savedPalette = nullptr;
  }
  if (GameMap != nullptr) {
    GameMap->destroy();
    delete GameMap;
    GameMap = nullptr;
  }
  if (GameObjectMap != nullptr) {
    GameObjectMap->destroy();
    delete GameObjectMap;
    GameObjectMap = nullptr;
  }
  if (GlobalMoveMap != nullptr) {
    GlobalMoveMap->destroy();
    delete GlobalMoveMap;
    GlobalMoveMap = nullptr;
  }
  if (PathFindMap != nullptr) {
    PathFindMap->destroy();
    delete PathFindMap;
    PathFindMap = nullptr;
  }
  if (PathManager != nullptr) {
    PathManager->destroy();
    delete PathManager;
    PathManager = nullptr;
  }
  freeMaxFiresList();  // 0x737059
  destroyWarriors();
  if (module != 0) {
    ABLModule::at(module)->destroy();
    ABLModule::operator_delete(module);
    module = 0;
  }
  if (openList != nullptr) openList->destroy();
  if (openList != nullptr) {
    openList->destroy();
    delete openList;
  }
  openList = nullptr;
  ABLi_close();
  ::operator delete(waypointMarkers);
  waypointMarkers = nullptr;
}

int32_t GameDifficulty = 1;
int32_t globalPlayerSkills[2] = {};
int32_t globalEnemySkills[2] = {};
int32_t globalPlayerWeapons[2] = {};
int32_t globalEnemyWeapons[2] = {};
int32_t globalSalvageModifier[2] = {};
float MaxVisualRadius = 0.0f;
int32_t drawRevealedTacMap = 0;

// MCX.EXE 2.99.7.2601 @ 0x0072fd00 ?applyDifficultyWeapon@@YAMMH@Z (applyDifficultyWeapon)
float applyDifficultyWeapon(float damage, int32_t isPlayer) {
  const int32_t* const percent = isPlayer != 0 ? globalPlayerWeapons : globalEnemyWeapons;
  if (GameDifficulty == 0) damage = float(double(damage) * (double(percent[0]) / 100.0));
  else if (GameDifficulty == 2) damage = float(double(damage) * (double(percent[1]) / 100.0));
  const int32_t quarters = crt_ftol(double(damage) / 0.25);
  if (!x87Equal(double(damage), double(quarters) * 0.25)) damage = float(double(crt_ftol(double(damage) / 0.25)) * 0.25);
  if (x87Below(double(damage), 0.0)) damage = 0.0f;
  if (!x87BelowOrEqual(double(damage), 255.0)) damage = 255.0f;
  return damage;
}

// MCX.EXE 2.99.7.2601 @ 0x0072fe10 ?InitDifficultySettings@@YAXPAVFitIniFile@@@Z (InitDifficultySettings)
void InitDifficultySettings(FitIniFile* gameSystemFile) {
  int32_t result = gameSystemFile->seekBlock("DifficultySettings");
  Assert(result == 0, uint32_t(result), "No Difficulty Settings in gameSys");
  result = gameSystemFile->readIdLongArray("PlayerSkills", globalPlayerSkills, 2);
  Assert(result == 0, uint32_t(result), "No Difficulty Settings for Player Skills in gameSys");
  result = gameSystemFile->readIdLongArray("EnemySkills", globalEnemySkills, 2);
  Assert(result == 0, uint32_t(result), "No Difficulty Settings for Enemy Skills in gameSys");
  result = gameSystemFile->readIdLongArray("PlayerWeapons", globalPlayerWeapons, 2);
  Assert(result == 0, uint32_t(result), "No Difficulty Settings for Player Weapons in gameSys");
  result = gameSystemFile->readIdLongArray("EnemyWeapons", globalEnemyWeapons, 2);
  Assert(result == 0, uint32_t(result), "No Difficulty Settings for Enemy Weapons in gameSys");
  result = gameSystemFile->readIdLongArray("SalvageChance", globalSalvageModifier, 2);
  Assert(result == 0, uint32_t(result), "Do Difficulty Settings for Salvage Chance in GameSys");
}

// MCX.EXE 2.99.7.2601 @ 0x0072fc60 ?applyDifficultySkill@@YAMMH@Z (applyDifficultySkill)
float applyDifficultySkill(float skill, int32_t isPlayer) {
  const int32_t* const percent = isPlayer != 0 ? globalPlayerSkills : globalEnemySkills;
  if (GameDifficulty == 0) return float(double(skill) * (double(percent[0]) / 100.0));
  if (GameDifficulty == 2) return float(double(skill) * (double(percent[1]) / 100.0));
  return skill;
}
