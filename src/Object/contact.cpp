// object\contact: the potential contacts, the sensors and their managers (the original's
// L:\mcx\Object\Contact.cpp). docs/teams.md.
#include "Object/contact.h"

#include <cstring>

#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/Sortlist.h"
#include "Object/cmponent.h"
#include "Object/gameobj.h"
#include "Object/mover.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "crt/x87cmp.h"
#include "gui/events.h"

ContactHooks contactHooks;

uint8_t moverSensorSlot(GameObject* mover) { return static_cast<Mover*>(mover)->field134[3]; }  // +0x137
uint8_t moverEcmSlot(GameObject* mover) { return static_cast<Mover*>(mover)->field139; }  // +0x139
int32_t moverSlotBroken(GameObject* mover, uint8_t slot) {
  return static_cast<Mover*>(mover)->inventory[slot].broken;  // +0x114, the slot's +4
}
uint8_t moverSlotMasterId(GameObject* mover, uint8_t slot) {
  return static_cast<Mover*>(mover)->inventory[slot].masterId;  // the slot's +0
}

PotentialContactManager* potentialContactManager = nullptr;  // 0x007dd0b0
SensorSystemManager* sensorSystemManager = nullptr;          // 0x007dd0b4
int32_t SensorSystem::numSensors = 0;                        // 0x007dd0b8
SortList* SensorSystem::sortList = nullptr;                  // 0x007dd0bc
int32_t SensorAutomaticSuccess = 0;                          // 0x007dd0c0
float ContactUpdateFrequency = 4.0f;                         // 0x007932c8
int8_t SensorSkillMoveRange[4] = {45, 59, 69, 80};           // 0x0078ee68
float SensorSkillMoveFactor[4][2] = {{0.8f, 0.5f}, {0.85f, 0.55f}, {0.9f, 0.6f}, {0.95f, 0.65f}};  // 0x0078ee6c

namespace {
constexpr uint32_t CONTACT_SIZE = sizeof(_PotentialContact);

bool isMover(const GameObject* object) {
  const int32_t c = object->objectClass;
  return c == 2 || c == 3 || c == 4 || c == 8;
}

// A team's slot in a contact's per-team bytes. FIX (A): the original indexes them by any team id; past 2 they are
// the next fields' bytes, so a team outside 0 to 2 touches none of them here.
bool teamIdOk(int32_t id) { return id >= 0 && id < 3; }

BigGameObject* ownerOf(const _PotentialContact* contact) {
  return potentialContactManager != nullptr ? potentialContactManager->ownerOf(contact) : nullptr;
}

uint8_t sensorSlot(GameObject* mover) { return contactHooks.sensorSlot ? contactHooks.sensorSlot(mover) : 0xff; }
uint8_t ecmSlot(GameObject* mover) { return contactHooks.ecmSlot ? contactHooks.ecmSlot(mover) : 0xff; }
int32_t slotBroken(GameObject* mover, uint8_t slot) {
  return contactHooks.slotBroken ? contactHooks.slotBroken(mover, slot) : 0;
}

double skilledRange(SensorSystem* s) {
  if (!isMover(s->owner)) return double(s->multiplier) * double(s->skillRanges[0]);
  int32_t i = contactHooks.sensorRangeIndex ? contactHooks.sensorRangeIndex(s->owner) : 0;
  if (i < 0 || i > 2) i = 0;  // FIX (A): the original reads its other fields as a range
  const double f = double(s->skillRanges[i]) * double(s->multiplier);
  const int32_t turn = events.turn;
  if (!x87Equal(f, double(s->currentRange)) && s->targetTurn == -1) s->targetTurn = turn + 6;  // 0x658ea9
  if (s->targetTurn == -1) return f;
  if (s->targetTurn <= turn) {
    s->currentRange = float(f);
    s->targetTurn = -1;
    return f;
  }
  const double current = s->currentRange;
  return current - (current - f) * (1.0 / double(s->targetTurn - turn));
}
}  // namespace

// ---- _PotentialContact

void _PotentialContact::init() {
  owner = 0;
  side = 2;
  level = 0;
  for (int32_t i = 0; i < 3; i++) {
    contactType[i] = 0;
    contactCount[i] = 0;
    tagged[i] = 0;
    teamIndex[i] = 0xffff;
  }
  std::memset(sensorIndex, 0xff, sizeof sensorIndex);
  next = 0;
  prev = 0;
}

void _PotentialContact::updateStatus(Team* team) {
  if (team == nullptr) return;
  const int32_t id = team->id;
  if (!teamIdOk(id)) return;  // FIX (A)
  BigGameObject* object = ::ownerOf(this);
  if (object == nullptr) return;  // FIX (A): a free record's owner is 0, which the original calls through
  const uint8_t was = contactType[id];
  uint8_t now = 0;
  if (team->lineOfSight(object->getPosition()) == 0) {
    if (contactCount[id] != 0) now = 2;
  } else if (level != 3) {
    now = 1;
  }
  if (was == now) return;
  contactType[id] = now;
  if (was == 1) {
    team->removeLOSContact(this);
  } else if (was == 2) {
    tagged[id] = 0;
    team->removeSensorContact(this);
  }
  if (now == 1) {
    team->addLOSContact(this);
  } else if (now == 2) {
    if (was == 1) tagged[id] = 1;
    team->addSensorContact(this);
  }
}

// ---- PotentialContactManager

void* PotentialContactManager::operator new(size_t size) noexcept {
  return objectCache != nullptr ? heapObjectNew(objectCache, size, 0x1c) : nullptr;  // FIX (A): no heap, none
}

void PotentialContactManager::operator delete(void* p) noexcept {
  if (p != nullptr) heapObjectDelete(objectCache, p);
}

PotentialContactManager::~PotentialContactManager() { delete[] owners; }

// MCX.EXE 2.99.7.2601 @ 0x006587c0 ?init@PotentialContactManager@@QAEJPAVFitIniFile@@@Z (PotentialContactManager::init)
int32_t PotentialContactManager::init(FitIniFile* file) {
  maxContacts = 0;
  numFree = 0;
  lists[0] = lists[1] = lists[2] = nullptr;
  contacts = nullptr;
  freeList = nullptr;
  int32_t result = file->seekBlock("PotentialContactManager");
  if (result == 0) result = file->readIdLong("MaxPotentialContacts", maxContacts);
  if (result != 0) return result;
  const int32_t count = maxContacts;
  if (count < 2) {
    Fatal(0, " Way too few contacts in Potential Contact Manager! ");
    return 0;  // FIX (A): the original builds its free list from record 0 and -1 onward
  }
  if (objectCache != nullptr && uint64_t(count) * CONTACT_SIZE <= 0xffffffffu)
    contacts = static_cast<_PotentialContact*>(objectCache->malloc(uint32_t(count) * CONTACT_SIZE));
  if (contacts == nullptr) {
    Fatal(0xdddd0002, " No RAM For Potential Contact Manager ");
    return 0;  // FIX (A): the original writes the free list through address 0
  }
  contactsAddress = objectCache->addressOf(contacts);
  delete[] owners;
  owners = new BigGameObject*[size_t(count)]();
  for (int32_t i = 0; i < count; i++) {
    _PotentialContact* c = contacts + i;
    c->index = int16_t(i);
    c->owner = 0;
    c->prev = i == 0 ? 0 : addressOf(c - 1);
    c->next = i == count - 1 ? 0 : addressOf(c + 1);
  }
  freeList = contacts;
  numFree = count;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00658900 ?add@PotentialContactManager@@QAEPAU_PotentialContact@@JPAVBigGameObject@@D@Z (PotentialContactManager::add)
_PotentialContact* PotentialContactManager::add(int32_t side, BigGameObject* object, int8_t level) {
  if (numFree == 0) {
    Fatal(0, " No More Free Potential Contacts ");
    return nullptr;  // FIX (A): the original takes the free list's address 0 as a record
  }
  if (freeList == nullptr) return nullptr;  // FIX (A): (a count out of step with the list: only a test)
  numFree--;
  _PotentialContact* c = freeList;
  freeList = at(c->next);
  if (freeList != nullptr) freeList->prev = 0;
  c->init();
  c->owner = BaseObject::blockOf(object);
  if (const int32_t i = indexOf(c); i >= 0) owners[i] = object;
  c->side = int8_t(side);
  c->level = level;
  c->prev = 0;
  // FIX (A): a side outside 0 to 2 heads no list (the original's would be the manager's next fields, or past it).
  _PotentialContact* head = side >= 0 && side < 3 ? lists[side] : nullptr;
  c->next = addressOf(head);
  if (head != nullptr) head->prev = addressOf(c);
  if (side >= 0 && side < 3) lists[side] = c;
  return c;
}

// MCX.EXE 2.99.7.2601 @ 0x00658970 ?getContactCounts@PotentialContactManager@@QAEJPAJJH@Z (PotentialContactManager::getContactCounts)
int32_t PotentialContactManager::getContactCounts(int32_t* counts, int32_t teamId, int32_t homeOnly) {
  static const int8_t order[3][3] = {{1, 0, 2}, {0, 1, 2}, {1, 0, 2}};
  counts[0] = counts[1] = counts[2] = 0;
  // FIX (A): a team past 2 reads the stack past the orders; here it counts nothing.
  if (!teamIdOk(teamId)) return 0;
  const int32_t lists_ = homeOnly == 0 ? 3 : 1;
  for (int32_t k = 0; k < lists_; k++) {
    for (_PotentialContact* c = lists[order[teamId][k]]; c != nullptr; c = at(c->next)) {
      BigGameObject* o = ownerOf(c);
      if (o == nullptr) continue;  // FIX (A)
      int32_t tagged = 0;
      const int32_t type = o->getContactType(teamId, tagged);
      if (tagged != 0)
        counts[0]++;
      else if (type == 2)
        counts[2]++;
      else if (type == 1)
        counts[1]++;
    }
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00658a80 ?remove@PotentialContactManager@@QAEXPAU_PotentialContact@@@Z (PotentialContactManager::remove)
void PotentialContactManager::remove(_PotentialContact* contact) {
  if (contact == nullptr) return;
  for (int32_t k = 0; k < MAX_SENSORS; k++) {
    if (contact->sensorIndex[k] == 0xff) continue;
    // FIX (A): with no sensor manager (or its sensor gone) the original calls through address 0.
    if (SensorSystem* s = sensorSystemManager != nullptr ? sensorSystemManager->sensor(k) : nullptr)
      s->removeSensorContact(contact);
  }
  for (int32_t t = 0; t < 3; t++) {
    if (contact->teamIndex[t] == 0xffff) continue;
    Team* team = TeamTable[t];
    if (team == nullptr) continue;  // FIX (A)
    if (contact->contactType[t] == 1)
      team->removeLOSContact(contact);
    else if (contact->contactType[t] == 2)
      team->removeSensorContact(contact);
  }
  _PotentialContact* before = at(contact->prev);
  _PotentialContact* after = at(contact->next);
  if (before == nullptr) {
    if (contact->side >= 0 && contact->side < 3) lists[contact->side] = after;  // FIX (A) as add
  } else {
    before->next = contact->next;
  }
  if (after != nullptr) after->prev = contact->prev;
  contact->owner = 0;
  if (const int32_t i = indexOf(contact); i >= 0) owners[i] = nullptr;
  contact->prev = 0;
  contact->next = addressOf(freeList);
  freeList = contact;
  numFree++;
}

// MCX.EXE 2.99.7.2601 @ 0x00658b50 ?move@PotentialContactManager@@QAEXPAU_PotentialContact@@JD@Z (PotentialContactManager::move)
void PotentialContactManager::move(_PotentialContact* contact, int32_t side, int8_t level) {
  if (contact == nullptr) return;
  _PotentialContact* before = at(contact->prev);
  _PotentialContact* after = at(contact->next);
  if (before == nullptr) {
    if (contact->side >= 0 && contact->side < 3) lists[contact->side] = after;  // FIX (A) as add
  } else {
    before->next = contact->next;
  }
  if (after != nullptr) after->prev = contact->prev;
  contact->level = level;
  contact->side = int8_t(side);
  _PotentialContact* head = side >= 0 && side < 3 ? lists[side] : nullptr;
  contact->prev = 0;
  contact->next = addressOf(head);
  if (head != nullptr) head->prev = addressOf(contact);
  if (side >= 0 && side < 3) lists[side] = contact;
}

// MCX.EXE 2.99.7.2601 @ 0x00658bb0 ?updateStatus@PotentialContactManager@@QAEXXZ (PotentialContactManager::updateStatus)
void PotentialContactManager::updateStatus() {
  Team* const clan = clanTeam;
  Team* const innerSphere = innerSphereTeam;
  Team* const allied = alliedTeam;
  for (int32_t side = 0; side < 3; side++) {
    for (_PotentialContact* c = lists[side]; c != nullptr; c = at(c->next)) {
      BigGameObject* o = ownerOf(c);
      Team* team = o != nullptr ? o->getTeam() : nullptr;  // FIX (A): no owner (a free record): as no team
      if (team == clan) {
        c->updateStatus(innerSphere);
        c->updateStatus(allied);
      } else if (team == innerSphere) {
        c->updateStatus(clan);
        c->updateStatus(allied);
      } else {
        c->updateStatus(innerSphere);
        c->updateStatus(clan);
      }
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00658c30 ?destroy@PotentialContactManager@@QAEXXZ (PotentialContactManager::destroy)
void PotentialContactManager::destroy() {
  if (contacts != nullptr && objectCache != nullptr) objectCache->free(contacts);
  contacts = nullptr;
  contactsAddress = 0;
  delete[] owners;
  owners = nullptr;
  maxContacts = 0;
  numFree = 0;
  freeList = nullptr;
}

int32_t PotentialContactManager::indexOf(const _PotentialContact* contact) const {
  if (contact == nullptr || contacts == nullptr) return -1;
  const auto* p = reinterpret_cast<const uint8_t*>(contact);
  const auto* base = reinterpret_cast<const uint8_t*>(contacts);
  if (p < base || p >= base + size_t(maxContacts) * CONTACT_SIZE || (p - base) % CONTACT_SIZE != 0) return -1;
  return int32_t((p - base) / CONTACT_SIZE);
}

BigGameObject* PotentialContactManager::ownerOf(const _PotentialContact* contact) const {
  const int32_t i = indexOf(contact);
  return i >= 0 && owners != nullptr && contact->owner != 0 ? owners[i] : nullptr;
}

_PotentialContact* PotentialContactManager::at(uint32_t address) const {
  if (address == 0 || contacts == nullptr) return nullptr;
  const uint32_t offset = address - contactsAddress;
  if (offset % CONTACT_SIZE != 0 || offset / CONTACT_SIZE >= uint32_t(maxContacts)) return nullptr;  // FIX (A)
  return contacts + offset / CONTACT_SIZE;
}

uint32_t PotentialContactManager::addressOf(const _PotentialContact* contact) const {
  const int32_t i = indexOf(contact);
  return i >= 0 ? contactsAddress + uint32_t(i) * CONTACT_SIZE : 0;
}

_PotentialContact* PotentialContactManager::byIndex(int32_t index) const {
  return contacts != nullptr && index >= 0 && index < maxContacts ? contacts + index : nullptr;
}

// ---- SensorSystem

void* SensorSystem::operator new(size_t size) noexcept {
  return objectCache != nullptr ? heapObjectNew(objectCache, size, 0x1ec) : nullptr;  // FIX (A): no heap, none
}

void SensorSystem::operator delete(void* p) noexcept {
  if (p != nullptr) heapObjectDelete(objectCache, p);
}

// MCX.EXE 2.99.7.2601 @ 0x00658ca0 ?init@SensorSystem@@QAEXXZ (SensorSystem::init)
void SensorSystem::init() {
  const float made = float(double(numSensors) * 0.1 + 0.25);
  teamSlot = -1;
  teamIndex = -1;
  owner = nullptr;
  team = nullptr;
  range = -1.0f;
  teamMultipliers[0] = teamMultipliers[1] = teamMultipliers[2] = 1.0f;
  multiplier = 1.0f;
  lastScanTime = 0;
  id = numSensors++;
  nextScanTime = made;
  scanFrequency = ContactUpdateFrequency;
  multiplierTime = 0;
  numContacts = 0;
  totalContacts = 0;
  if (sortList == nullptr) {
    sortList = new SortList;
    if (sortList == nullptr) {
      Fatal(0, " Unable to create Contact::sortList ");
      return;  // FIX (A): the original inits the list at address 0
    }
    sortList->init(200);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00658d60 ?destroy@SensorSystem@@QAEXXZ (SensorSystem::destroy)
void SensorSystem::destroy() {
  if (--numSensors == 0) {
    if (sortList != nullptr) {
      sortList->destroy();
      delete sortList;
    }
    sortList = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00658da0 ?setRange@SensorSystem@@QAEXM@Z (SensorSystem::setRange)
void SensorSystem::setRange(float newRange) {
  range = newRange;
  skillRanges[0] = skillRanges[1] = skillRanges[2] = newRange;
  currentRange = newRange;
  targetTurn = -1;
  if (owner == nullptr || !isMover(owner) || owner->getPilot() == nullptr) return;
  float a = 1.0f, b = 1.0f;
  const int8_t skill = owner->getPilot()->skills[2];  // its sensor skill (+0x23)
  for (int32_t i = 0; i < 4; i++) {
    if (skill <= SensorSkillMoveRange[i]) {
      a = SensorSkillMoveFactor[i][0];
      b = SensorSkillMoveFactor[i][1];
      break;
    }
  }
  skillRanges[0] = newRange;
  skillRanges[1] = a * newRange;
  skillRanges[2] = b * newRange;
}

// MCX.EXE 2.99.7.2601 @ 0x00658e70 ?getSkilledRange@SensorSystem@@QAEMXZ (SensorSystem::getSkilledRange)
float SensorSystem::getSkilledRange() { return float(skilledRange(this)); }

// MCX.EXE 2.99.7.2601 @ 0x00658f10 ?setTeam@SensorSystem@@QAEXPAVTeam@@@Z (SensorSystem::setTeam)
void SensorSystem::setTeam(Team* newTeam) {
  clearSensorContacts();
  if (team != nullptr) {
    team->removeSensor(this);
    teamIndex = -1;
    teamSlot = -1;
  }
  team = newTeam;
  if (newTeam == nullptr) return;
  newTeam->addSensor(this);
  if (team == innerSphereTeam)
    teamSlot = 0;
  else if (team == clanTeam)
    teamSlot = 1;
  else if (team == alliedTeam)
    teamSlot = 2;
  else
    Fatal(0, " SensorSystem: Bad Team ");
}

// MCX.EXE 2.99.7.2601 @ 0x00658fa0 ?enabled@SensorSystem@@QAEHXZ (SensorSystem::enabled)
int32_t SensorSystem::enabled() {
  if (teamIndex < 0 || owner == nullptr) return 0;  // FIX (A): no owner
  if (owner->getExistsAndAwake() == 0) return 0;
  if (!isMover(owner)) return 1;
  if (int8_t(owner->status) == 5) return 0;
  const uint8_t slot = sensorSlot(owner);
  return slot != 0xff && slotBroken(owner, slot) == 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00659010 ?disable@SensorSystem@@QAEXXZ (SensorSystem::disable)
void SensorSystem::disable() {
  clearSensorContacts();
  setTeam(nullptr);
}

// MCX.EXE 2.99.7.2601 @ 0x00659030 ?calcTeamEffect@SensorSystem@@QAEMPAVTeam@@@Z (SensorSystem::calcTeamEffect)
float SensorSystem::calcTeamEffect(Team* jammer) {
  const float jamming = jammer->getJammerEffect();
  const float ecm = jammer->getECMEffect(owner->getPosition());
  return x87Below(double(jamming), double(ecm)) ? jamming : ecm;  // 0x659072
}

// MCX.EXE 2.99.7.2601 @ 0x00659090 ?calcTeamMultipliers@SensorSystem@@QAEXXZ (SensorSystem::calcTeamMultipliers)
void SensorSystem::calcTeamMultipliers() {
  if (x87Equal(double(events.scenarioTime), double(multiplierTime))) return;  // 0x65909e
  multiplierTime = events.scenarioTime;
  teamMultipliers[0] = teamMultipliers[1] = teamMultipliers[2] = 1.0f;
  Team* const innerSphere = innerSphereTeam;
  Team* const clan = clanTeam;
  Team* const allied = alliedTeam;
  const int32_t alignment = owner->getAlignment();
  if (alignment == -1) {
    const float a = innerSphere != nullptr ? calcTeamEffect(innerSphere) : 1.0f;
    const float b = allied != nullptr ? calcTeamEffect(allied) : 1.0f;
    teamMultipliers[0] = teamMultipliers[2] = x87Below(double(a), double(b)) ? a : b;  // 0x659171
  } else if (alignment == 0) {
    if (innerSphere != nullptr) teamMultipliers[0] = calcTeamEffect(innerSphere);
    if (clan != nullptr) teamMultipliers[1] = calcTeamEffect(clan);
    if (allied != nullptr) teamMultipliers[2] = calcTeamEffect(allied);
  } else if (alignment == 1) {
    if (clan != nullptr) teamMultipliers[1] = calcTeamEffect(clan);
  }
  multiplier = team == clan ? teamMultipliers[0] : teamMultipliers[1];
}

// MCX.EXE 2.99.7.2601 @ 0x006591b0 ?addSensorContact@SensorSystem@@QAEXPAU_PotentialContact@@@Z (SensorSystem::addSensorContact)
void SensorSystem::addSensorContact(_PotentialContact* contact) {
  // FIX (A): an id past the contact's 65 slots, or a team slot outside 0 to 2, reads and writes past them.
  if (id < 0 || id >= MAX_SENSORS || !teamIdOk(teamSlot)) return;
  if (numContacts < MAX_SENSOR_CONTACTS && contact->sensorIndex[id] == 0xff) {
    contacts[numContacts] = uint16_t(contact->index);
    contact->sensorIndex[id] = uint8_t(numContacts);
    contact->contactCount[teamSlot]++;
    numContacts++;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00659200 ?removeSensorContact@SensorSystem@@QAEXJ@Z (SensorSystem::removeSensorContact)
void SensorSystem::removeSensorContact(int32_t listIndex) {
  // FIX (A): a place past the list, a sensor or team slot past the contact's bytes, a contact index past the
  // array, or no manager: the original reads and writes past them (or through address 0).
  if (listIndex < 0 || listIndex >= MAX_SENSOR_CONTACTS || id < 0 || id >= MAX_SENSORS || !teamIdOk(teamSlot) ||
      potentialContactManager == nullptr)
    return;
  _PotentialContact* c = potentialContactManager->byIndex(contacts[listIndex]);
  if (c == nullptr) return;
  c->sensorIndex[id] = 0xff;
  c->contactCount[teamSlot]--;
  numContacts--;
  if (numContacts > 0 && listIndex != numContacts) {
    contacts[listIndex] = contacts[numContacts];
    if (_PotentialContact* moved = potentialContactManager->byIndex(contacts[numContacts]))
      moved->sensorIndex[id] = uint8_t(listIndex);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00659270 ?removeSensorContact@SensorSystem@@QAEXPAU_PotentialContact@@@Z (SensorSystem::removeSensorContact)
void SensorSystem::removeSensorContact(_PotentialContact* contact) {
  if (id < 0 || id >= MAX_SENSORS) return;  // FIX (A)
  if (contact->sensorIndex[id] < 0xff) removeSensorContact(int32_t(contact->sensorIndex[id]));
}

// MCX.EXE 2.99.7.2601 @ 0x006592a0 ?clearSensorContacts@SensorSystem@@QAEXXZ (SensorSystem::clearSensorContacts)
void SensorSystem::clearSensorContacts() {
  while (numContacts != 0) {
    const int32_t before = numContacts;
    removeSensorContact(0);
    if (numContacts == before) break;  // FIX (A): a remove the guards stopped (the original loops on)
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006592d0 ?updateContacts@SensorSystem@@QAEXXZ (SensorSystem::updateContacts)
void SensorSystem::updateContacts() {
  if (teamIndex == -1 || x87Equal(double(range), -1.0)) return;  // 0x6592e6
  // FIX (A): a sensor with no owner (given none) is as one shut down; the original calls through address 0.
  if (owner != nullptr && owner->getAwake() != 0 && owner->getExists() != 0 && enabled() != 0) {
    if (x87Equal(double(events.scenarioTime), double(lastScanTime))) return;  // 0x659333
    calcTeamMultipliers();
    for (int32_t i = 0; i < numContacts;) {
      _PotentialContact* c = potentialContactManager != nullptr ? potentialContactManager->byIndex(contacts[i]) : nullptr;
      BigGameObject* o = ::ownerOf(c);
      if (o != nullptr && o->isDisabled() == 0 && onSensors(o) != 0) {
        i++;
      } else {
        // FIX (A): a contact with no owner (let go) is dropped; the original called through address 0.
        const int32_t before = numContacts;
        removeSensorContact(i);
        if (numContacts == before) i++;  // FIX (A): a remove the guards stopped
      }
    }
    return;
  }
  clearSensorContacts();
}

// MCX.EXE 2.99.7.2601 @ 0x006593c0 ?updateScan@SensorSystem@@QAEXH@Z (SensorSystem::updateScan)
void SensorSystem::updateScan(int32_t forceScan) {
  if (forceScan == 0 && (teamIndex == -1 || x87Equal(double(range), -1.0) || events.turn <= 1)) return;  // 0x6593dc
  if (owner != nullptr && owner->getAwake() != 0 && owner->getExists() != 0 && enabled() != 0) {
    if (events.scenarioTime <= nextScanTime && forceScan == 0) return;
    owner->getAlignment();
    calcTeamMultipliers();
    if (scanBattlefield() > 0 && isMover(owner)) {
      MechWarrior* pilot = owner->getPilot();
      if (pilot != nullptr) pilot->radioMessage(0x14, 0);  // FIX (A): no pilot, no radio (the original read through 0)
    }
    lastScanTime = events.scenarioTime;
    if (forceScan != 0) return;
    nextScanTime = scanFrequency + nextScanTime;
    return;
  }
  clearSensorContacts();
}

// MCX.EXE 2.99.7.2601 @ 0x006594c0 ?scanBattlefield@SensorSystem@@QAEJW4PotentialContactType@@@Z (SensorSystem::scanBattlefield)
int32_t SensorSystem::scanBattlefield(int32_t side) {
  if (team == nullptr) Fatal(0, " Sensor Owner has no team ");
  if (teamIndex == -1 || x87Equal(double(range), -1.0)) return 0;  // 0x6594ec
  // FIX (A): no manager, or a side outside 0 to 2 (the manager's next fields), has nothing to scan.
  if (potentialContactManager == nullptr || side < 0 || side > 2 || !teamIdOk(teamSlot)) return 0;
  int32_t found = 0;
  Team* const mine = owner->getTeam();
  for (_PotentialContact* c = potentialContactManager->lists[side]; c != nullptr;
       c = potentialContactManager->at(c->next)) {
    BigGameObject* o = ::ownerOf(c);
    if (o == nullptr) continue;  // FIX (A)
    if (o->getTeam() == mine) continue;
    if (onSensors(o) == 0) {
      removeSensorContact(c);
    } else {
      if (c->contactType[teamSlot] == 0) found++;
      addSensorContact(c);
    }
  }
  totalContacts += found;
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x00659590 ?scanBattlefield@SensorSystem@@QAEJXZ (SensorSystem::scanBattlefield)
int32_t SensorSystem::scanBattlefield() {
  const int32_t alignment = owner->getAlignment();
  if (alignment == -1) {
    const int32_t a = scanBattlefield(0);
    return a + scanBattlefield(2);
  }
  if (alignment == 0) {
    const int32_t a = scanBattlefield(0);
    const int32_t b = scanBattlefield(1);
    return a + b + scanBattlefield(2);
  }
  if (alignment != 1) return 0;
  scanBattlefield(0);
  const int32_t a = scanBattlefield(1);
  return a + scanBattlefield(2);
}

// MCX.EXE 2.99.7.2601 @ 0x00659600 ?onSensors@SensorSystem@@QAEHPAVGameObject@@@Z (SensorSystem::onSensors)
int32_t SensorSystem::onSensors(GameObject* target) {
  if (teamIndex == -1) return 0;
  if (!(range > 0.0f)) return 0;  // 0x65961b
  if (SensorAutomaticSuccess != 0) return 1;
  if (_PotentialContact* c = target->getPotentialContact()) {
    if (c->level == 2) return 0;
    if (c->level == 3 && team != nullptr && team->lineOfSight(target->getPosition()) != 0) return 0;
  }
  float distance;
  double skilled;
  if (isMover(owner)) {
    const uint8_t sensor = sensorSlot(owner);
    if (sensor == 0xff) return 0;
    if (slotBroken(owner, sensor) != 0) return 0;
    distance = owner->distanceFrom(target->getPosition());
    skilled = skilledRange(this);
    double ecm = -1.0;
    const uint8_t slot = ecmSlot(owner);
    if (slot != 0xff && slotBroken(owner, slot) == 0) {
      const uint8_t master = contactHooks.slotMasterId ? contactHooks.slotMasterId(owner, slot) : 0;
      // FIX (A): no component table, or an id past it (the original reads past the table).
      if (MasterComponentList != nullptr && master < NumMasterComponents)
        ecm = double(MasterComponentList[master].sensor.range) * skilled;
    }
    if (!(double(distance) > ecm)) return !(double(distance) > skilled);  // 0x65974c, 0x659790
  } else {
    distance = owner->distanceFrom(target->getPosition());
    skilled = skilledRange(this);
  }
  if (int8_t(target->status) == 5) return 0;
  return !(double(distance) > skilled);  // 0x659790
}

// ---- SensorSystemManager

void* SensorSystemManager::operator new(size_t size) noexcept {
  return objectCache != nullptr ? heapObjectNew(objectCache, size, 0xc) : nullptr;  // FIX (A): no heap, none
}

void SensorSystemManager::operator delete(void* p) noexcept {
  if (p != nullptr) heapObjectDelete(objectCache, p);
}

// MCX.EXE 2.99.7.2601 @ 0x006597f0 ?init@SensorSystemManager@@QAEJPAVFitIniFile@@@Z (SensorSystemManager::init)
int32_t SensorSystemManager::init(FitIniFile*) {
  blocks = objectCache != nullptr ? static_cast<uint32_t*>(objectCache->malloc(MAX_SENSORS * 4)) : nullptr;
  tableBlock = blocks != nullptr ? objectCache->addressOf(blocks) : 0;
  if (blocks == nullptr) {
    Fatal(0, " No RAM For Sensor System Manager ");
    return 0;  // FIX (A): the original writes the table at address 0
  }
  for (int32_t i = 0; i < MAX_SENSORS; i++) {
    SensorSystem* s = new SensorSystem;
    if (s != nullptr) s->init();
    table[i] = s;
    blocks[i] = heapObjectAddress(objectCache, s);
  }
  for (int32_t i = 0; i < MAX_SENSORS; i++) {
    SensorSystem* s = table[i];
    if (s == nullptr) continue;  // FIX (A): a full heap (the original writes through address 0)
    s->id = i;
    s->prev = i == 0 ? nullptr : table[i - 1];
    s->next = i == MAX_SENSORS - 1 ? nullptr : table[i + 1];
  }
  freeList = table[0];
  numFree = MAX_SENSORS;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006598e0 ?newSensor@SensorSystemManager@@QAEPAVSensorSystem@@XZ (SensorSystemManager::newSensor)
SensorSystem* SensorSystemManager::newSensor() {
  if (numFree == 0) {
    Fatal(0, " No More Free Sensors ");
    return nullptr;  // FIX (A): the original hands out address 0
  }
  SensorSystem* s = freeList;
  if (s == nullptr) return nullptr;  // FIX (A)
  numFree--;
  freeList = s->next;
  if (freeList != nullptr) freeList->prev = nullptr;
  s->next = nullptr;
  return s;
}

// MCX.EXE 2.99.7.2601 @ 0x00659930 ?freeSensor@SensorSystemManager@@QAEXPAVSensorSystem@@@Z (SensorSystemManager::freeSensor)
void SensorSystemManager::freeSensor(SensorSystem* sensor) {
  SensorSystem* head = freeList;
  numFree++;
  freeList = sensor;
  sensor->prev = nullptr;
  sensor->next = head;
  if (head != nullptr) head->prev = sensor;  // FIX (A): an empty list (all handed out): the original writes at 0
}

// MCX.EXE 2.99.7.2601 @ 0x00659960 ?destroy@SensorSystemManager@@QAEXXZ (SensorSystemManager::destroy)
void SensorSystemManager::destroy() {
  for (int32_t i = 0; i < MAX_SENSORS; i++) {
    table[i] = nullptr;
    if (blocks != nullptr) blocks[i] = 0;
  }
  if (blocks != nullptr && objectCache != nullptr) objectCache->free(blocks);
  blocks = nullptr;
  tableBlock = 0;
  numFree = 0;
  freeList = nullptr;
}

SensorSystem* SensorSystemManager::sensor(int32_t id) const {
  return id >= 0 && id < MAX_SENSORS ? table[id] : nullptr;
}
