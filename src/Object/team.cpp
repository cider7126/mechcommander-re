// object\team: a side of the battle (the original's L:\mcx\Object\Team.cpp). docs/teams.md.
#include "Object/team.h"

#include <cmath>
#include <cstring>

#include "Engine/bitflag.h"
#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Object/Sortlist.h"
#include "Object/cmponent.h"
#include "Object/contact.h"
#include "Object/gameobj.h"
#include "Object/mover.h"
#include "Object/warrior.h"
#include "mission/scenario.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "ai/move.h"
#include "crt/x87cmp.h"
#include "gui/asystem.h"
#include "gui/events.h"

TeamHooks teamHooks;

Team* clanTeam = nullptr;            // 0x007e4938
Team* alliedTeam = nullptr;          // 0x007e493c
Team* innerSphereTeam = nullptr;     // 0x007e4940
Team* homeTeam = nullptr;            // 0x007e4944
Team* TeamTable[3] = {};             // 0x007e4948
SortList* ContactSortList = nullptr;  // 0x007e4954

GameObject* moverChallenger(GameObject* mover) { return static_cast<Mover*>(mover)->getChallenger(); }  // 0x00688060
GameObject* pilotLastTarget(MechWarrior* pilot) { return pilot->getLastTarget(); }  // 0x006a3180
GameObject* partIdMover(int32_t partId) { return getMoverFromPartId(partId); }  // 0x00684880
uint32_t scenarioParts(void* scenario) { return uint32_t(static_cast<Scenario*>(scenario)->numParts); }  // +0x220
GameObject* scenarioPartObjectOf(void* scenario, uint32_t part) {
  return static_cast<Scenario*>(scenario)->parts[part].object;  // +0x224, 0x58 each, the record's +0
}
int8_t scenarioPartTeamOf(void* scenario, uint32_t part) {
  return static_cast<Scenario*>(scenario)->parts[part].team;  // the record's +0x31
}

namespace {
bool isMover(const GameObject* object) {
  const int32_t c = object->objectClass;
  return c == 2 || c == 3 || c == 4 || c == 8;
}
bool teamIdOk(int32_t id) { return id >= 0 && id < 3; }

GameObject* moverFromPartId(int32_t partId) {
  return teamHooks.moverFromPartId ? teamHooks.moverFromPartId(partId) : nullptr;
}
GameObject* lastTarget(MechWarrior* pilot) {
  // FIX (A): no pilot, no target (the original reads its field through address 0).
  return pilot != nullptr && teamHooks.lastTarget ? teamHooks.lastTarget(pilot) : nullptr;
}

_PotentialContact* contactAt(int32_t index) {
  return potentialContactManager != nullptr ? potentialContactManager->byIndex(index) : nullptr;
}
GameObject* contactOwner(int32_t index) {
  _PotentialContact* c = contactAt(index);
  return c != nullptr ? potentialContactManager->ownerOf(c) : nullptr;
}

// getContacts' values (0x007e4614), calcEscapeVector's distances (0x007e4480) and vectors (0x007e3fd0).
float contactValues[200];
float escapeDistances[100];
vector_3d escapeVectors[100];

void insertTracker(_SystemTracker*& list, _SystemTracker* tracker) {
  _SystemTracker* before = nullptr;
  for (_SystemTracker* t = list; t != nullptr; before = t, t = t->next) {
    if (t->effect <= tracker->effect) {
      if (before == nullptr) list = tracker;
      else before->next = tracker;
      tracker->prev = t->prev;
      tracker->next = t;
      t->prev = tracker;
      return;
    }
  }
  if (before != nullptr) {
    before->next = tracker;
    tracker->prev = before;
  } else {
    list = tracker;
  }
}

void unlinkTracker(_SystemTracker*& list, _SystemTracker* tracker) {
  if (tracker->next != nullptr) tracker->next->prev = tracker->prev;
  if (tracker->prev == nullptr) list = tracker->next;
  else tracker->prev->next = tracker->next;
  tracker->object = nullptr;
  delete tracker;
}

float componentFigure(int32_t masterId, bool effect) {
  // FIX (A): no component table, or an id outside it: 0 (the original reads past it).
  if (MasterComponentList == nullptr || masterId < 0 || masterId >= NumMasterComponents) return 0.0f;
  return effect ? MasterComponentList[masterId].sensor.effect : MasterComponentList[masterId].sensor.range;
}
}


void* _SystemTracker::operator new(size_t size) noexcept {
  return systemHeap != nullptr ? heapObjectNew(systemHeap, size, 0x14) : nullptr;  // FIX (A): no heap, none
}

void _SystemTracker::operator delete(void* p) noexcept {
  if (p != nullptr) heapObjectDelete(systemHeap, p);
}


Team::~Team() {
  delete[] sensors;
  sensors = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00697050 ?init@Team@@UAEXXZ (Team::init)
void Team::init() {
  field1c = 1;
  id = 0;
  alignment = 0;
  rosterSize = 0;
  roster = nullptr;
  contactsPerFrame = 3;
  nextSensor = 0;
  lists.numEnemyContacts = 0;
  lists.numLOSContacts = 0;
  lists.numSensorContacts = 0;
  field14 = 0;
  field18 = 0;
  sensorsBlock = 0;
  sensorBlocks = nullptr;
  delete[] sensors;
  sensors = nullptr;
  maxSensors = 0;
  numSensors = 0;
  jammerList = nullptr;
  ecmList = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006970b0 ?init@Team@@UAEJJJ@Z (Team::init)
int32_t Team::init(int32_t newId, int32_t newMaxSensors) {
  id = newId;
  maxSensors = newMaxSensors;
  // FIX (A): with no heap, or no room, the team has no table and takes no sensor (the original wrote to 0).
  sensorBlocks = systemHeap != nullptr && newMaxSensors > 0 && newMaxSensors < 0x40000000
                     ? static_cast<uint32_t*>(systemHeap->malloc(uint32_t(newMaxSensors) * 4))
                     : nullptr;
  sensorsBlock = sensorBlocks != nullptr ? systemHeap->addressOf(sensorBlocks) : 0;
  delete[] sensors;
  sensors = sensorBlocks != nullptr ? new SensorSystem*[size_t(newMaxSensors)]() : nullptr;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006970f0 ?buildRoster@Team@@QAEXPAVScenario@@@Z (Team::buildRoster)
void Team::buildRoster(void* scenario) {
  const uint32_t parts = teamHooks.scenarioPartCount ? teamHooks.scenarioPartCount(scenario) : 0;
  auto onTeam = [&](uint32_t part) -> GameObject* {
    GameObject* o = teamHooks.scenarioPartObject ? teamHooks.scenarioPartObject(scenario, part) : nullptr;
    // FIX (A): a part with no object (the original reads its class through address 0) is on no team.
    if (o == nullptr || !isMover(o)) return nullptr;
    const int8_t team = teamHooks.scenarioPartTeam ? teamHooks.scenarioPartTeam(scenario, part) : 0;
    return int32_t(team) == id ? o : nullptr;
  };
  int32_t count = 0;
  for (uint32_t part = 1; int32_t(part) < int32_t(parts + 1); part++)
    if (onTeam(part) != nullptr) count++;
  rosterSize = count;
  contactsPerFrame = count < 3 ? count : 3;
  if (roster != nullptr) {
    if (systemHeap != nullptr) systemHeap->free(roster);
    roster = nullptr;
  }
  if (count != 0) {
    roster = systemHeap != nullptr ? static_cast<int32_t*>(systemHeap->malloc(uint32_t(count) * 4)) : nullptr;
    if (roster == nullptr) {
      Fatal(0, " No Memory for Team Roster ");
      rosterSize = 0;  // FIX (A): the original writes the part ids through address 0
      return;
    }
  }
  int32_t n = 0;
  for (uint32_t part = 1; int32_t(part) < int32_t(parts + 1); part++)
    if (GameObject* o = onTeam(part)) roster[n++] = o->partId;
}

// MCX.EXE 2.99.7.2601 @ 0x00697250 ?addSensor@Team@@UAEXPAVSensorSystem@@@Z (Team::addSensor)
void Team::addSensor(SensorSystem* sensor) {
  if (numSensors == maxSensors) {
    Fatal(0, " Too Many Sensors, sir! ");
    return;  // FIX (A): the original writes past its table
  }
  if (sensors == nullptr || numSensors < 0 || numSensors >= maxSensors) return;  // FIX (A)
  sensor->teamIndex = numSensors;
  sensors[numSensors] = sensor;
  sensorBlocks[numSensors] = heapObjectAddress(objectCache, sensor);
  numSensors++;
}

// MCX.EXE 2.99.7.2601 @ 0x006972a0 ?removeSensor@Team@@UAEXPAVSensorSystem@@@Z (Team::removeSensor)
void Team::removeSensor(SensorSystem* sensor) {
  const int32_t count = numSensors;
  const int32_t i = sensor->teamIndex;
  sensor->teamIndex = -1;
  // FIX (A): the table written only within it. A sensor not in it (-1) or past it: the original writes before or
  auto inTable = [&](int32_t k) { return sensors != nullptr && k >= 0 && k < maxSensors; };
  if (inTable(i)) sensors[i] = nullptr, sensorBlocks[i] = 0;
  if (i < count - 1) {
    SensorSystem* last = inTable(count - 1) ? sensors[count - 1] : nullptr;
    if (inTable(i)) sensors[i] = last, sensorBlocks[i] = inTable(count - 1) ? sensorBlocks[count - 1] : 0;
    if (last != nullptr) last->teamIndex = i;  // FIX (A): none there (0): the original writes at address 0x10
    if (inTable(count - 1)) sensors[count - 1] = nullptr, sensorBlocks[count - 1] = 0;
  }
  numSensors--;
}

// MCX.EXE 2.99.7.2601 @ 0x00697300 ?updateSensors@Team@@UAEXXZ (Team::updateSensors)
void Team::updateSensors() {
  const int32_t count = numSensors;
  if (count <= 0 || sensors == nullptr) return;
  for (int32_t i = 0; i < count && i < maxSensors; i++)
    if (sensors[i] != nullptr) sensors[i]->updateScan(0);  // FIX (A): an empty slot
  for (int32_t k = contactsPerFrame; k > 0; k--) {
    if (nextSensor >= numSensors) nextSensor = 0;
    const int32_t i = nextSensor;
    if (i >= 0 && i < maxSensors && sensors[i] != nullptr) sensors[i]->updateContacts();  // FIX (A)
    nextSensor = i + 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00697360 ?getLOSContacts@Team@@QAEJPAPAVGameObject@@@Z (Team::getLOSContacts)
int32_t Team::getLOSContacts(GameObject** list) {
  const int32_t count = lists.numLOSContacts;
  for (int32_t i = 0; i < count; i++) {
    int16_t index = -1;
    listEntry(lists.losContacts, i, index);
    list[i] = contactOwner(index);
  }
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x006973b0 ?getSensorContacts@Team@@QAEJPAPAVGameObject@@@Z (Team::getSensorContacts)
int32_t Team::getSensorContacts(GameObject** list) {
  const int32_t count = lists.numSensorContacts;
  for (int32_t i = 0; i < count; i++) {
    int16_t index = -1;
    listEntry(lists.sensorContacts, i, index);
    list[i] = contactOwner(index);
  }
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x00697400 ?getContacts@Team@@UAEJPAVGameObject@@PAJJJ@Z (Team::getContacts)
int32_t Team::getContacts(GameObject* looker, int32_t* list, int32_t flags, int32_t sortType) {
  const int32_t enemy = alignment == -1 ? 1 : -1;
  const int16_t* from = lists.losContacts;
  int32_t count = lists.numLOSContacts;
  if ((flags & 0x10) != 0) {
    from = lists.sensorContacts;
    count = lists.numSensorContacts;
  }
  int32_t n = 0;
  for (int32_t i = 0; i < count; i++) {
    int16_t index = -1;
    listEntry(from, i, index);
    GameObject* m = contactOwner(index);
    if (m == nullptr) continue;  // FIX (A): a let-go contact (the original reads through address 0)
    if ((flags & 8) != 0 && isMover(m) && teamHooks.challenger && teamHooks.challenger(m) != nullptr) continue;
    if ((flags & 1) != 0 && m->getAlignment() != enemy) continue;
    list[n] = m->partId;
    // FIX (A): past its 200 values the original writes on into the teams' pointers; the sort takes 200 anyway.
    float* value = n < 200 ? &contactValues[n] : nullptr;
    if (sortType == 0) {
      if (value) *value = 0.0f;
    } else if (sortType == 1) {
      const float cv = isMover(m) ? float(m->getCurCV()) : 0.0f;
      if (value) *value = cv;
    } else if (sortType == 2) {
      const float d = looker->distanceFrom(m->getPosition());
      if (value) *value = d;
    }
    n++;
  }
  if (n <= 0 || sortType == 0) return n;
  if (ContactSortList == nullptr) {
    ContactSortList = new SortList;
    ContactSortList->init(200);
  }
  SortList* sorted = ContactSortList;
  sorted->clear(sortType != 2);
  for (int32_t i = 0; i < n && i < sorted->maxSize && i < 200; i++) {
    sorted->list[i].id = list[i];
    sorted->list[i].value = contactValues[i];
  }
  sorted->sort(sortType != 2);
  // FIX (A): past the list's 200 the original reads on past it; here those keep their unsorted ids.
  for (int32_t i = 0; i < n && i < sorted->maxSize; i++) list[i] = sorted->list[i].id;
  return n;
}

// MCX.EXE 2.99.7.2601 @ 0x00697650 ?getContactType@Team@@UAEJPAVGameObject@@@Z (Team::getContactType)
int32_t Team::getContactType(GameObject* object) { return object->getContactType(id); }

// MCX.EXE 2.99.7.2601 @ 0x00697670 ?isContact@Team@@QAEHPAVGameObject@@J@Z (Team::isContact)
int32_t Team::isContact(GameObject* object, int32_t flags) {
  const int32_t type = object->getContactType(id);
  if (type == 0) return 0;
  if ((flags & 1) != 0 && object->getAlignment() == alignment) return 0;
  if ((flags & 2) != 0 && type != 1) return 0;
  if ((flags & 8) != 0 && isMover(object) && teamHooks.challenger && teamHooks.challenger(object) != nullptr)
    return 0;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00697710 ?scanBattlefield@Team@@UAEXXZ (Team::scanBattlefield)
void Team::scanBattlefield() {
  const int32_t count = numSensors;
  if (count == 0 || count <= 0 || sensors == nullptr) return;
  for (int32_t i = 0; i < count && i < maxSensors; i++)
    if (sensors[i] != nullptr) sensors[i]->updateScan(1);  // FIX (A): an empty slot
}

// MCX.EXE 2.99.7.2601 @ 0x00697740 ?incNumEnemyContacts@Team@@UAEXXZ (Team::incNumEnemyContacts)
void Team::incNumEnemyContacts() {
  lists.numEnemyContacts++;
  if (this == homeTeam && lists.numEnemyContacts != 0) inContact = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00697770 ?decNumEnemyContacts@Team@@UAEXXZ (Team::decNumEnemyContacts)
void Team::decNumEnemyContacts() {
  lists.numEnemyContacts--;
  if (lists.numEnemyContacts == 0) {
    if (this == homeTeam) inContact = 0;
  } else if (lists.numEnemyContacts < 0) {
    Fatal(0, " Negative Team Contact Count ");
  }
}

bool Team::listEntry(const int16_t* list, int32_t index, int16_t& value) const {
  const auto* base = reinterpret_cast<const uint8_t*>(&lists);
  const int64_t at = int64_t(reinterpret_cast<const uint8_t*>(list) - base) + int64_t(index) * 2;
  if (at < 0 || at + 2 > int64_t(sizeof lists)) return false;
  std::memcpy(&value, base + at, 2);
  return true;
}

void Team::setListEntry(int16_t* list, int32_t index, int16_t value) {
  auto* base = reinterpret_cast<uint8_t*>(&lists);
  const int64_t at = int64_t(reinterpret_cast<uint8_t*>(list) - base) + int64_t(index) * 2;
  if (at < 0 || at + 2 > int64_t(sizeof lists)) return;
  std::memcpy(base + at, &value, 2);
}

// MCX.EXE 2.99.7.2601 @ 0x006977b0 ?addLOSContact@Team@@QAEXPAU_PotentialContact@@@Z (Team::addLOSContact)
void Team::addLOSContact(_PotentialContact* contact) {
  // sensor list (the lists' bytes; FIX (A) past them).
  if (lists.numSensorContacts >= MAX_TEAM_CONTACTS) return;
  setListEntry(lists.losContacts, lists.numLOSContacts, contact->index);
  const int32_t at = lists.numLOSContacts;
  if (teamIdOk(id)) contact->teamIndex[id] = uint16_t(at);  // FIX (A): a team outside 0 to 2
  lists.numLOSContacts = at + 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006977f0 ?removeLOSContact@Team@@QAEXJ@Z (Team::removeLOSContact)
void Team::removeLOSContact(int32_t listIndex) {
  int16_t index = -1;
  listEntry(lists.losContacts, listIndex, index);
  _PotentialContact* c = contactAt(index);
  // FIX (A): a place past the lists, a contact past the array or a team outside 0 to 2 changes no contact.
  if (c != nullptr && teamIdOk(id)) c->teamIndex[id] = 0xffff;
  const int32_t count = --lists.numLOSContacts;
  if (count > 0 && listIndex != count) {
    int16_t last = -1;
    listEntry(lists.losContacts, count, last);
    setListEntry(lists.losContacts, listIndex, last);
    int16_t moved = -1;
    listEntry(lists.losContacts, lists.numLOSContacts, moved);
    if (_PotentialContact* m = contactAt(moved); m != nullptr && teamIdOk(id)) m->teamIndex[id] = uint16_t(listIndex);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00697860 ?removeLOSContact@Team@@QAEXPAU_PotentialContact@@@Z (Team::removeLOSContact)
void Team::removeLOSContact(_PotentialContact* contact) {
  if (!teamIdOk(id)) return;  // FIX (A)
  if (contact->teamIndex[id] < 0xffff) removeLOSContact(int32_t(contact->teamIndex[id]));
}

// MCX.EXE 2.99.7.2601 @ 0x00697890 ?addSensorContact@Team@@QAEXPAU_PotentialContact@@@Z (Team::addSensorContact)
void Team::addSensorContact(_PotentialContact* contact) {
  if (lists.numSensorContacts >= MAX_TEAM_CONTACTS) return;
  setListEntry(lists.sensorContacts, lists.numSensorContacts, contact->index);
  const int32_t at = lists.numSensorContacts;
  if (teamIdOk(id)) contact->teamIndex[id] = uint16_t(at);  // FIX (A)
  lists.numSensorContacts = at + 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006978d0 ?removeSensorContact@Team@@QAEXJ@Z (Team::removeSensorContact)
void Team::removeSensorContact(int32_t listIndex) {
  int16_t index = -1;
  listEntry(lists.sensorContacts, listIndex, index);
  _PotentialContact* c = contactAt(index);
  if (c != nullptr && teamIdOk(id)) c->teamIndex[id] = 0xffff;  // FIX (A) as removeLOSContact
  const int32_t count = --lists.numSensorContacts;
  if (count > 0 && listIndex != count) {
    int16_t last = -1;
    listEntry(lists.sensorContacts, count, last);
    setListEntry(lists.sensorContacts, listIndex, last);
    int16_t moved = -1;
    listEntry(lists.sensorContacts, lists.numSensorContacts, moved);
    if (_PotentialContact* m = contactAt(moved); m != nullptr && teamIdOk(id)) m->teamIndex[id] = uint16_t(listIndex);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00697950 ?removeSensorContact@Team@@QAEXPAU_PotentialContact@@@Z (Team::removeSensorContact)
void Team::removeSensorContact(_PotentialContact* contact) {
  if (!teamIdOk(id)) return;  // FIX (A)
  if (contact->teamIndex[id] < 0xffff) removeSensorContact(int32_t(contact->teamIndex[id]));
}

// MCX.EXE 2.99.7.2601 @ 0x00697980 ?getRoster@Team@@UAEJPAPAVGameObject@@@Z (Team::getRoster)
int32_t Team::getRoster(GameObject** list) {
  int32_t n = 0;
  for (int32_t i = 0; i < rosterSize; i++)
    if (GameObject* m = moverFromPartId(roster[i])) list[n++] = m;
  return n;
}

// MCX.EXE 2.99.7.2601 @ 0x006979d0 ?disableTargets@Team@@QAEXXZ (Team::disableTargets)
void Team::disableTargets() {
  for (int32_t i = 0; i < rosterSize; i++) {
    GameObject* m = moverFromPartId(roster[i]);
    if (m == nullptr || !isMover(m)) continue;
    GameObject* target = lastTarget(m->getPilot());
    if (target != nullptr && isMover(target) && teamHooks.disable) teamHooks.disable(target, 0x42);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00697a50 ?destroyTargets@Team@@QAEXXZ (Team::destroyTargets)
void Team::destroyTargets() {
  for (int32_t i = 0; i < rosterSize; i++) {
    GameObject* m = moverFromPartId(roster[i]);
    if (m == nullptr || !isMover(m)) continue;
    GameObject* target = lastTarget(m->getPilot());
    if (target == nullptr || !isMover(target)) continue;
    _WeaponShotInfo shot;
    shot.init(nullptr, -3, 5.0f, 0, 0.0f);
    for (int32_t k = 0; k < 100; k++) {
      const int32_t kind = RollDice(30) == 0 ? 4 : 2;
      shot.hitLocation = target->calcHitLocation(nullptr, -1, kind, 0);
      target->handleWeaponHit(&shot, events.MPlayer != nullptr ? 1 : 0);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00697b60 ?isTargeting@Team@@QAEHKK@Z (Team::isTargeting)
int32_t Team::isTargeting(uint32_t targetPartId, uint32_t attackerPartId) {
  for (int32_t i = 0; i < rosterSize; i++) {
    if (attackerPartId != 0 && uint32_t(roster[i]) == attackerPartId) continue;
    GameObject* m = moverFromPartId(roster[i]);
    if (m == nullptr) continue;
    MechWarrior* pilot = m->getPilot();
    if (pilot == nullptr) continue;
    GameObject* target = lastTarget(pilot);
    if (target != nullptr && uint32_t(target->partId) == targetPartId) return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00697c20 ?addJammer@Team@@QAEPAU_SystemTracker@@PAVGameObject@@J@Z (Team::addJammer)
_SystemTracker* Team::addJammer(GameObject* object, int32_t masterId) {
  auto* tracker = new _SystemTracker;
  if (tracker == nullptr) {
    Fatal(0, " Cannot allocate SystemTracker ");
    return nullptr;  // FIX (A): the original fills in a tracker at address 0
  }
  tracker->object = object;
  tracker->component = masterId;
  tracker->prev = nullptr;
  tracker->next = nullptr;
  tracker->effect = componentFigure(masterId, false);
  insertTracker(jammerList, tracker);
  return tracker;
}

// MCX.EXE 2.99.7.2601 @ 0x00697d00 ?removeJammer@Team@@QAEXPAU_SystemTracker@@@Z (Team::removeJammer)
void Team::removeJammer(_SystemTracker* tracker) {
  if (tracker != nullptr) unlinkTracker(jammerList, tracker);
}

// MCX.EXE 2.99.7.2601 @ 0x00697d50 ?getJammerEffect@Team@@QAEMXZ (Team::getJammerEffect)
float Team::getJammerEffect() {
  for (_SystemTracker* t = jammerList; t != nullptr; t = t->next)
    if (t->object != nullptr) return t->effect;
  return 1.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x00697d80 ?addECM@Team@@QAEPAU_SystemTracker@@PAVGameObject@@J@Z (Team::addECM)
_SystemTracker* Team::addECM(GameObject* object, int32_t masterId) {
  auto* tracker = new _SystemTracker;
  if (tracker == nullptr) {
    Fatal(0, " Cannot allocate SystemTracker ");
    return nullptr;  // FIX (A) as addJammer
  }
  tracker->object = object;
  tracker->component = masterId;
  tracker->prev = nullptr;
  tracker->next = nullptr;
  tracker->effect = componentFigure(masterId, true);
  insertTracker(ecmList, tracker);
  return tracker;
}

// MCX.EXE 2.99.7.2601 @ 0x00697e60 ?removeECM@Team@@QAEXPAU_SystemTracker@@@Z (Team::removeECM)
void Team::removeECM(_SystemTracker* tracker) {
  if (tracker != nullptr) unlinkTracker(ecmList, tracker);
}

// MCX.EXE 2.99.7.2601 @ 0x00697eb0 ?getECMEffect@Team@@QAEMVvector_3d@@@Z (Team::getECMEffect)
float Team::getECMEffect(vector_3d position) {
  for (_SystemTracker* t = ecmList; t != nullptr; t = t->next) {
    const int32_t comp = t->component;
    if (comp != 0x26 && comp != 0x2a) continue;
    GameObject* o = t->object;
    if (o == nullptr) continue;
    const float reach = componentFigure(comp, false);
    if (o->distanceFrom(position) > reach) continue;  // 0x697efe
    if (o->getExistsAndAwake() == 0) continue;
    if (int8_t(o->status) != 0) continue;
    return componentFigure(comp, true);
  }
  return 1.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x00697f50 ?calcEscapeVector@Team@@QAE?AVvector_3d@@PAVMover@@M@Z (Team::calcEscapeVector)
vector_3d Team::calcEscapeVector(GameObject* mover, float range) {
  // FIX (A): past 100 movers the original's distances and vectors run on past their arrays (into each other).
  const int32_t count = rosterSize < 100 ? rosterSize : 100;
  int32_t farthest = 0, nearest = 0;
  for (int32_t i = 0; i < count; i++) {
    GameObject* m = moverFromPartId(roster[i]);
    if (m == nullptr) {
      escapeDistances[i] = -999.0f;
      continue;
    }
    const float d = mover->distanceFrom(m->getPosition());
    if (d > range) {  // 0x698005
      escapeDistances[i] = -999.0f;
      continue;
    }
    const vector_3d them = m->getPosition();
    const vector_3d me = mover->getPosition();
    escapeDistances[i] = d;
    escapeVectors[i] = {me.x - them.x, me.y - them.y, me.z - them.z};
    if (x87Below(double(float(farthest)), double(d))) farthest = i;  // 0x698056
    if (d < float(nearest)) nearest = i;
  }
  double x = 0, y = 0, z = 0;
  for (int32_t i = 0; i < count; i++) {
    if (x87Below(double(escapeDistances[i]), 0.0)) continue;  // 0x6980c4
    const double f = double(escapeDistances[farthest]) / double(escapeDistances[i]);
    vector_3d& v = escapeVectors[i];
    v.x = float(f * v.x);
    v.y = float(f * v.y);
    v.z = float(f * v.z);
    x += v.x;
    y += v.y;
    z += v.z;
  }
  const double length = std::sqrt((y * y + z * z) + x * x);
  if (!x87Equal(length, 0.0)) {  // 0x698127
    x /= length;
    y /= length;
    z /= length;
  }
  return {float(x), float(y), float(z)};
}

// MCX.EXE 2.99.7.2601 @ 0x00698180 ?statusCount@Team@@QAEXPAJ@Z (Team::statusCount)
void Team::statusCount(int32_t* counts) {
  for (int32_t i = 0; i < rosterSize; i++) {
    GameObject* m = moverFromPartId(roster[i]);
    Assert(m != nullptr, uint32_t(i), " Team.statusCount: NULL roster object ");
    if (m == nullptr) continue;  // FIX (A): the original calls through address 0
    MechWarrior* pilot = m->getPilot();
    if (m->getExists() == 0) {
      counts[8]++;
    } else if (m->getAwake() == 0) {
      counts[7]++;
    } else if (pilot != nullptr && teamHooks.pilotState && teamHooks.pilotState(pilot) == 2) {
      counts[6]++;
    } else {
      const uint8_t status = uint8_t(m->status);
      if (status > 5) {
        Fatal(status, " Status out of bounds ");
        continue;  // FIX (A): the original counts it past the table
      }
      counts[status]++;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00698260 ?destroy@Team@@UAEXXZ (Team::destroy)
void Team::destroy() {
  if (sensorBlocks != nullptr) {
    if (systemHeap != nullptr) systemHeap->free(sensorBlocks);
    sensorBlocks = nullptr;
    sensorsBlock = 0;
    delete[] sensors;
    sensors = nullptr;
  }
  for (_SystemTracker* list : {ecmList, jammerList}) {
    for (_SystemTracker* t = list; t != nullptr;) {
      _SystemTracker* next = t->next;
      delete t;
      t = next;
    }
  }
  ecmList = nullptr;
  jammerList = nullptr;
  if (roster != nullptr) {
    if (systemHeap != nullptr) systemHeap->free(roster);
    roster = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006982f0 ?lineOfSight@Team@@QAEHVvector_3d@@@Z (Team::lineOfSight)
int32_t Team::lineOfSight(vector_3d position) {
  if (GameMap == nullptr) return 0;  // FIX (A): no map (only in tests)
  int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
  GameMap->worldToMapPos(position, row, col, cellRow, cellCol);
  ByteFlag* seen = alignment == 1 ? Terrain::terrainVisibleBits : alignment == -1 ? Terrain::ClanVisibleBits : nullptr;
  if (seen == nullptr) return 0;
  if (seen->getFlag(uint32_t(row), uint32_t(col)) != 0) return 1;
  if (seen->getFlag(uint32_t(row), uint32_t(col + 1)) != 0) return 1;
  if (seen->getFlag(uint32_t(row + 1), uint32_t(col + 1)) != 0) return 1;
  if (seen->getFlag(uint32_t(row + 1), uint32_t(col)) != 0) return 1;
  return 0;
}

void disableHomeTeamTargets() {
  if (homeTeam != nullptr) homeTeam->disableTargets();  // FIX (A): no home team (only in tests)
}

void killHomeTeamTargets() {
  if (homeTeam != nullptr) homeTeam->destroyTargets();  // FIX (A)
}
