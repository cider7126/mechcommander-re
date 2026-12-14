// The probe's teams and contacts (MC1-84): the potential contact manager, the sensors and their manager, the teams
// and the commanders, made, read and called. For tests/differential/contacts.py (the contact manager the objects'
// tests share) and test_teams.py.
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Object/cmponent.h"
#include "Object/comndr.h"
#include "Object/contact.h"
#include "Object/gameobj.h"
#include "Object/group.h"
#include "Object/mover.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "Sound/radio.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "gui/events.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
uint32_t objectBlock(const void* p) { return p != nullptr ? heapObjectAddress(objectCache, p) : 0; }
}  // namespace

// ---- The potential contact manager

// Made in objectCache (its operator new), init not yet run.
PROBE PotentialContactManager* probe_pcm_new() { return new PotentialContactManager; }
PROBE void probe_pcm_delete(PotentialContactManager* m) { delete m; }
PROBE int32_t probe_pcm_init(PotentialContactManager* m, FitIniFile* f) { return m->init(f); }
// The global (potentialContactManager) set, or cleared.
PROBE void probe_pcm_set(PotentialContactManager* m) { potentialContactManager = m; }
// Its block in objectCache.
PROBE uint32_t probe_pcm_block(PotentialContactManager* m) { return objectBlock(m); }
// Its 7 words as the original's: maxContacts, numFree, the lists' heads, the array, the free list (addresses).
PROBE void probe_pcm_fields(PotentialContactManager* m, uint32_t* out) {
  out[0] = uint32_t(m->maxContacts);
  out[1] = uint32_t(m->numFree);
  for (int32_t i = 0; i < 3; i++) out[2 + i] = m->addressOf(m->lists[i]);
  out[5] = m->contactsAddress;
  out[6] = m->addressOf(m->freeList);
}
// A record's owner (the port's table) and the record at an index.
PROBE BigGameObject* probe_pcm_owner(PotentialContactManager* m, int32_t i) {
  return m->owners != nullptr && i >= 0 && i < m->maxContacts ? m->owners[i] : nullptr;
}
PROBE _PotentialContact* probe_pcm_record(PotentialContactManager* m, int32_t i) { return m->byIndex(i); }
PROBE int32_t probe_pcm_index(PotentialContactManager* m, _PotentialContact* c) { return m->indexOf(c); }
PROBE _PotentialContact* probe_pcm_add(PotentialContactManager* m, int32_t side, BigGameObject* o, int32_t level) {
  return m->add(side, o, int8_t(level));
}
PROBE void probe_pcm_remove(PotentialContactManager* m, _PotentialContact* c) { m->remove(c); }
PROBE void probe_pcm_move(PotentialContactManager* m, _PotentialContact* c, int32_t side, int32_t level) {
  m->move(c, side, int8_t(level));
}
PROBE int32_t probe_pcm_counts(PotentialContactManager* m, int32_t* counts, int32_t team, int32_t homeOnly) {
  return m->getContactCounts(counts, team, homeOnly);
}
PROBE void probe_pcm_update(PotentialContactManager* m) { m->updateStatus(); }
PROBE void probe_pcm_destroy(PotentialContactManager* m) { m->destroy(); }
// A record's bytes written (a test's view of a contact), and its updateStatus for a team.
PROBE void probe_pc_write(_PotentialContact* c, int32_t offset, const uint8_t* bytes, int32_t n) {
  std::memcpy(reinterpret_cast<uint8_t*>(c) + offset, bytes, size_t(n));
}
PROBE void probe_pc_update(_PotentialContact* c, Team* t) { c->updateStatus(t); }

// ---- The world the teams reach (stood in for)

namespace {
// A pilot: a real MechWarrior (its sensor skill +0x23 and state +0x34 set; no radio, so radioMessage says nothing),
// and its last target (getLastTarget's answer, still the teams' hook).
std::map<MechWarrior*, GameObject*> pilotTargets;

// A unit: BigGameObject with the parts a Mover has that the teams read (its pilot, its sensor's range band, its
// inventory's sensor and ECM, the unit fighting it, its group and local mover id).
class TestMover : public BigGameObject {
 public:
  MechWarrior* pilot = nullptr;
  int32_t rangeIndex = 0;
  uint8_t sensorSlot = 0xff, ecmSlot = 0xff;
  uint8_t masters[8] = {};
  int32_t broken[8] = {};
  GameObject* challenger = nullptr;
  MoverGroup* group = nullptr;
  int32_t localId = 0;
  int32_t hitAnswer = 0;
  MechWarrior* getPilot() override { return pilot; }
  int32_t getCurCV() override { return curCV; }
  int32_t calcHitLocation(GameObject* attacker, int32_t weapon, int32_t source, int32_t type) override;
  int32_t handleWeaponHit(_WeaponShotInfo* shot, int32_t multiplayer) override;
};

std::vector<uint64_t> tmLog;
void log(std::initializer_list<uint64_t> words) {
  tmLog.push_back(words.size());
  tmLog.insert(tmLog.end(), words);
}
uint64_t ptr(const void* p) { return reinterpret_cast<uint64_t>(p); }
std::vector<TestMover*> tmMovers;  // getMoverFromPartId's (each by its part id)
std::vector<GameObject*> tmScenarioObjects;
std::vector<int8_t> tmScenarioTeams;
TestMover* mover(GameObject* o) { return static_cast<TestMover*>(o); }

int32_t TestMover::calcHitLocation(GameObject* attacker, int32_t weapon, int32_t source, int32_t type) {
  log({9, ptr(this), ptr(attacker), uint32_t(weapon), uint32_t(source), uint32_t(type)});
  return hitAnswer;
}
int32_t TestMover::handleWeaponHit(_WeaponShotInfo* shot, int32_t multiplayer) {
  uint32_t damage, angle;
  std::memcpy(&damage, &shot->damage, 4);
  std::memcpy(&angle, &shot->entryAngle, 4);
  log({10, ptr(this), ptr(shot->attacker), uint32_t(shot->masterId), damage, uint32_t(shot->hitLocation), angle,
       uint32_t(multiplayer)});
  return 0;
}
}  // namespace

// The team code's pilot targets from the pilots themselves (MechWarrior::getLastTarget), as the original's own call
// does once the test stops standing in for it (test_mover's worlds: their movers call the port's directly).
PROBE void probe_tm_real_last_target() {
  teamHooks.lastTarget = [](MechWarrior* p) -> GameObject* { return p->getLastTarget(); };
}

PROBE void probe_tm_hooks() {
  tmLog.clear();
  teamHooks = TeamHooks{};
  teamHooks.moverFromPartId = [](int32_t id) -> GameObject* {
    if (id <= 0 || id > 0xfff) return nullptr;
    for (TestMover* m : tmMovers)
      if (m->partId == id) return m;
    return nullptr;
  };
  teamHooks.challenger = [](GameObject* m) { return mover(m)->challenger; };
  teamHooks.lastTarget = [](MechWarrior* p) -> GameObject* {
    auto it = pilotTargets.find(p);
    return it != pilotTargets.end() ? it->second : nullptr;
  };
  teamHooks.pilotState = [](MechWarrior* p) { return p->field34; };
  teamHooks.disable = [](GameObject* m, int32_t reason) { log({1, ptr(m), uint32_t(reason)}); };
  teamHooks.scenarioPartCount = [](void*) { return uint32_t(tmScenarioObjects.size() - 1); };
  teamHooks.scenarioPartObject = [](void*, uint32_t part) { return tmScenarioObjects[part]; };
  teamHooks.scenarioPartTeam = [](void*, uint32_t part) { return tmScenarioTeams[part]; };
  contactHooks = ContactHooks{};
  contactHooks.sensorRangeIndex = [](GameObject* m) { return mover(m)->rangeIndex; };
  contactHooks.sensorSlot = [](GameObject* m) { return mover(m)->sensorSlot; };
  contactHooks.ecmSlot = [](GameObject* m) { return mover(m)->ecmSlot; };
  contactHooks.slotBroken = [](GameObject* m, uint8_t s) { return mover(m)->broken[s & 7]; };
  contactHooks.slotMasterId = [](GameObject* m, uint8_t s) { return mover(m)->masters[s & 7]; };
  groupHooks = MoverGroupHooks{};
  groupHooks.add = [](MoverGroup* g, GameObject* m) -> int32_t {
    log({3, ptr(g), ptr(m)});
    return 0;
  };
  groupHooks.remove = [](MoverGroup* g, GameObject* m) -> int32_t {
    log({4, ptr(g), ptr(m)});
    return 0;
  };
  groupHooks.disband = [](MoverGroup* g) { log({5, ptr(g)}); };
  groupHooks.setPoint = [](MoverGroup* g, GameObject* m) { log({6, ptr(g), ptr(m)}); };
  groupHooks.addToGUI = [](MoverGroup* g, int32_t arg) { log({7, ptr(g), uint32_t(arg)}); };
  groupHooks.moverGroup = [](GameObject* m) { return mover(m)->group; };
  groupHooks.setLocalMoverId = [](GameObject* m, int32_t id) { mover(m)->localId = id; };
  tacticalMapHooks.draw = [](TacticalMap*) { log({8}); };  // the map's draw (vtable +0x40)
}
PROBE void probe_tm_unhook() {
  teamHooks = TeamHooks{};
  contactHooks = ContactHooks{};
  groupHooks = MoverGroupHooks{};
  tacticalMapHooks = TacticalMapHooks{};
  tmMovers.clear();
  tmScenarioObjects.clear();
  tmScenarioTeams.clear();
}
PROBE int32_t probe_tm_log(uint64_t* out, int32_t n) {
  const int32_t size = int32_t(tmLog.size());
  for (int32_t k = 0; k < size && k < n; k++) out[k] = tmLog[size_t(k)];
  tmLog.clear();
  return size;
}

// The units: in ordinary memory, their block the original's object's address (as probe_go_new's); init() run.
PROBE GameObject* probe_tm_mover_new(uint32_t block) {
  auto* raw = static_cast<uint8_t*>(std::calloc(1, 16 + sizeof(TestMover)));
  std::memcpy(raw, &block, 4);
  auto* m = ::new (raw + 16) TestMover;
  m->init();
  tmMovers.push_back(m);
  return m;
}
PROBE void probe_tm_mover_set(GameObject* o, MechWarrior* pilot, int32_t rangeIndex, int32_t sensorSlot,
                              int32_t ecmSlot, const uint8_t* masters, const int32_t* broken, GameObject* challenger,
                              MoverGroup* group) {
  TestMover* m = mover(o);
  m->pilot = pilot, m->rangeIndex = rangeIndex, m->challenger = challenger, m->group = group;
  m->sensorSlot = uint8_t(sensorSlot), m->ecmSlot = uint8_t(ecmSlot);
  std::memcpy(m->masters, masters, sizeof m->masters);
  std::memcpy(m->broken, broken, sizeof m->broken);
}
// A new world's units: the old ones kept (their blocks the original's), no longer found by part id.
PROBE void probe_tm_movers_reset() { tmMovers.clear(); }
PROBE int32_t probe_tm_mover_local_id(GameObject* o) { return mover(o)->localId; }
PROBE void probe_tm_mover_hit(GameObject* o, int32_t answer) { mover(o)->hitAnswer = answer; }
PROBE uint32_t probe_tm_seed() { return crt::randSeed(); }
PROBE void probe_tm_set_seed(uint32_t seed) { crt_srand(seed); }
PROBE MechWarrior* probe_tm_pilot_new(int32_t skill, int32_t state) {
  auto* p = ::new MechWarrior;  // (the plain heap: the teams' tests have no systemHeap)
  p->skills[2] = int8_t(skill), p->field34 = state;
  return p;
}
PROBE void probe_tm_pilot_target(MechWarrior* p, GameObject* target) { pilotTargets[p] = target; }
// A pilot that can speak (a scan's radioMessage): a radio (enabled, useSound 0: playMessage answers at once), its
// vehicle a Mover with this local id (under home command when not negative), and the times it last said 0x17 and
// 0x14 (+0x40, +0x4c). Its radio fields (+0x40 to +0x58) out as their bits.
PROBE void probe_tm_pilot_radio(MechWarrior* p, int32_t localId, float said17, float said14) {
  static std::map<MechWarrior*, Mover*> vehicles;
  Mover*& v = vehicles[p];
  if (v == nullptr) v = ::new Mover;
  v->localMoverId = localId;
  p->vehicle = v;
  delete p->radio;
  p->radio = new Radio;
  p->radio->owner = p;
  p->field40 = said17, p->field4c = said14;
  useSound = 0;
}
PROBE void probe_tm_pilot_said(MechWarrior* p, uint32_t* out) {
  std::memcpy(&out[0], &p->field40, 4), std::memcpy(&out[1], &p->field44, 4), std::memcpy(&out[2], &p->field48, 4);
  std::memcpy(&out[3], &p->field4c, 4), std::memcpy(&out[4], &p->field50, 4), std::memcpy(&out[5], &p->field54, 4);
  std::memcpy(&out[6], &p->field58, 4);
}
// The scenario's parts (from 1; entry 0 unused): each one's object and team.
PROBE void probe_tm_scenario(int32_t n, GameObject* const* objects, const int8_t* teams) {
  tmScenarioObjects.assign(objects, objects + n + 1);
  tmScenarioTeams.assign(teams, teams + n + 1);
}

// The components (MasterComponentList): each one's range (+0x54) and effect (+0x58), the rest 0.
PROBE void probe_tm_components(int32_t n, const float* ranges, const float* effects) {
  auto* list = new MasterComponent[size_t(n)]();
  for (int32_t i = 0; i < n; i++) list[i].sensor.range = ranges[i], list[i].sensor.effect = effects[i];
  MasterComponentList = list;
  NumMasterComponents = n;
}
PROBE void probe_tm_world(int32_t turn, float scenarioTime, int32_t multiplayer) {
  events.turn = turn;
  events.scenarioTime = scenarioTime;
  static int32_t network;
  events.MPlayer = multiplayer ? &network : nullptr;
}
// The teams by id, and which is the Clans', the Inner Sphere's, the allies' and the home team.
PROBE void probe_tm_teams(Team* t0, Team* t1, Team* t2, Team* clan, Team* is, Team* allied, Team* home) {
  TeamTable[0] = t0, TeamTable[1] = t1, TeamTable[2] = t2;
  clanTeam = clan;
  innerSphereTeam = is;
  alliedTeam = allied;
  homeTeam = home;
}
// The statics: SensorSystem::numSensors, its sortList made, ContactSortList made, inContact, SensorAutomaticSuccess.
PROBE void probe_tm_statics(int32_t* out) {
  out[0] = SensorSystem::numSensors;
  out[1] = SensorSystem::sortList != nullptr;
  out[2] = ContactSortList != nullptr;
  out[3] = int32_t(inContact);
  out[4] = SensorAutomaticSuccess;
}
PROBE void probe_tm_set_success(int32_t v) { SensorAutomaticSuccess = v; }
// The tactical map (1 a stand-in, 2 none; the one there kept, and put back with 0) and the home commander.
PROBE void probe_tm_tactical(int32_t on, Commander* home) {
  static TacticalMap* const map = ::new TacticalMap;
  static TacticalMap* saved;
  static bool kept = false;
  if (on != 0 && !kept) saved = Terrain::terrainTacticalMap, kept = true;
  if (on == 1) Terrain::terrainTacticalMap = map;
  if (on == 2) Terrain::terrainTacticalMap = nullptr;
  if (on == 0 && kept) Terrain::terrainTacticalMap = saved, kept = false;
  HomeCommander = home;
}

// ---- Teams

PROBE Team* probe_tm_team_new() { return new Team; }
PROBE void probe_tm_team_delete(Team* t) { delete t; }
PROBE void probe_tm_team_alignment(Team* t, int32_t a) { t->alignment = a; }
// The team's 0x818 bytes as the original's (the vtable 0): its roster and sensors' table by their systemHeap blocks,
// its trackers by theirs.
PROBE void probe_tm_team_image(Team* t, uint8_t* out) {
  std::memset(out, 0, 0x818);
  auto put = [&](int off, uint32_t v) { std::memcpy(out + off, &v, 4); };
  put(4, uint32_t(t->id)), put(8, uint32_t(t->alignment)), put(0xc, uint32_t(t->rosterSize));
  put(0x10, t->roster != nullptr ? systemHeap->addressOf(t->roster) : 0);
  put(0x14, uint32_t(t->field14)), put(0x18, uint32_t(t->field18)), put(0x1c, uint32_t(t->field1c));
  put(0x20, uint32_t(t->contactsPerFrame)), put(0x24, uint32_t(t->nextSensor));
  std::memcpy(out + 0x28, &t->lists, sizeof t->lists);
  put(0x804, t->sensorsBlock), put(0x808, uint32_t(t->maxSensors)), put(0x80c, uint32_t(t->numSensors));
  put(0x810, heapObjectAddress(systemHeap, t->ecmList)), put(0x814, heapObjectAddress(systemHeap, t->jammerList));
}
// A tracker's 0x14 bytes as the original's (its object by its block, prev and next by theirs).
PROBE void probe_tm_tracker(const _SystemTracker* k, uint32_t* out) {
  out[0] = objectBlock(k->object);
  out[1] = uint32_t(k->component);
  std::memcpy(&out[2], &k->effect, 4);
  out[3] = heapObjectAddress(systemHeap, k->prev);
  out[4] = heapObjectAddress(systemHeap, k->next);
}
PROBE _SystemTracker* probe_tm_tracker_next(Team* t, _SystemTracker* k, int32_t ecm) {
  return k != nullptr ? k->next : ecm ? t->ecmList : t->jammerList;
}
PROBE uint32_t probe_tm_system_block(const void* p) { return heapObjectAddress(systemHeap, p); }

namespace {
float f(uint64_t w) {
  float v;
  const uint32_t b = uint32_t(w);
  std::memcpy(&v, &b, 4);
  return v;
}
uint64_t fbits(float v) {
  uint32_t b;
  std::memcpy(&b, &v, 4);
  return b;
}
vector_3d vec(const uint64_t* a) { return {f(a[0]), f(a[1]), f(a[2])}; }
template <class T>
T* p(uint64_t w) {
  return reinterpret_cast<T*>(w);
}
}  // namespace

// A Team function by number with its arguments (pointers as the port's, floats by their bits); `out` gets the
// answer and any list it fills. Returns the list's length (or 0).
PROBE int32_t probe_tm_team_call(Team* t, int32_t fn, const uint64_t* a, uint64_t* out) {
  GameObject* list[600] = {};
  int32_t ids[600] = {};
  int32_t n = 0;
  switch (fn) {
    case 0: out[0] = uint32_t(t->init(int32_t(a[0]), int32_t(a[1]))); break;
    case 1: t->init(); break;
    case 2: t->buildRoster(nullptr); break;
    case 3: t->addSensor(p<SensorSystem>(a[0])); break;
    case 4: t->removeSensor(p<SensorSystem>(a[0])); break;
    case 5: t->updateSensors(); break;
    case 6: n = t->getLOSContacts(list); break;
    case 7: n = t->getSensorContacts(list); break;
    case 8:
      n = t->getContacts(p<GameObject>(a[0]), ids, int32_t(a[1]), int32_t(a[2]));
      for (int32_t i = 0; i < n && i < 600; i++) out[1 + i] = uint32_t(ids[i]);
      out[0] = uint32_t(n);
      return n;
    case 9: out[0] = uint32_t(t->getContactType(p<GameObject>(a[0]))); break;
    case 10: out[0] = uint32_t(t->isContact(p<GameObject>(a[0]), int32_t(a[1]))); break;
    case 11: t->scanBattlefield(); break;
    case 12: t->incNumEnemyContacts(); break;
    case 13: t->decNumEnemyContacts(); break;
    case 15: t->removeLOSContact(int32_t(a[0])); break;
    case 18: t->removeSensorContact(int32_t(a[0])); break;
    case 20: n = t->getRoster(list); break;
    case 21: t->disableTargets(); break;
    case 22: t->destroyTargets(); break;
    case 23: out[0] = uint32_t(t->isTargeting(uint32_t(a[0]), uint32_t(a[1]))); break;
    case 24: out[0] = ptr(t->addJammer(p<GameObject>(a[0]), int32_t(a[1]))); break;
    case 25: t->removeJammer(p<_SystemTracker>(a[0])); break;
    case 26: out[0] = fbits(t->getJammerEffect()); break;
    case 27: out[0] = ptr(t->addECM(p<GameObject>(a[0]), int32_t(a[1]))); break;
    case 28: t->removeECM(p<_SystemTracker>(a[0])); break;
    case 29: out[0] = fbits(t->getECMEffect(vec(a))); break;
    case 30: {
      const vector_3d v = t->calcEscapeVector(p<GameObject>(a[0]), f(a[1]));
      out[0] = fbits(v.x), out[1] = fbits(v.y), out[2] = fbits(v.z);
      break;
    }
    case 31: {
      int32_t counts[9];
      for (int32_t i = 0; i < 9; i++) counts[i] = int32_t(a[i]);
      t->statusCount(counts);
      for (int32_t i = 0; i < 9; i++) out[i] = uint32_t(counts[i]);
      break;
    }
    case 32: out[0] = uint32_t(t->lineOfSight(vec(a))); break;
    case 33: t->destroy(); break;
    default: return -1;
  }
  if (fn == 6 || fn == 7 || fn == 20) {
    out[0] = uint32_t(n);
    for (int32_t i = 0; i < n && i < 600; i++) out[1 + i] = ptr(list[i]);
  }
  return n;
}

// ---- Sensors and their manager

PROBE SensorSystemManager* probe_tm_ssm_new() { return new SensorSystemManager; }
PROBE int32_t probe_tm_ssm_init(SensorSystemManager* m, FitIniFile* f) { return m->init(f); }
PROBE void probe_tm_ssm_set(SensorSystemManager* m) { sensorSystemManager = m; }
PROBE uint32_t probe_tm_ssm_block(SensorSystemManager* m) { return objectBlock(m); }
// Its 3 words as the original's: numFree, the table's block, the free list's sensor (its block).
PROBE void probe_tm_ssm_fields(SensorSystemManager* m, uint32_t* out) {
  out[0] = uint32_t(m->numFree), out[1] = m->tableBlock, out[2] = objectBlock(m->freeList);
}
PROBE SensorSystem* probe_tm_sensor(SensorSystemManager* m, int32_t id) { return m->sensor(id); }
PROBE uint32_t probe_tm_sensor_block(SensorSystem* s) { return objectBlock(s); }
// A sensor's 0x1ec bytes as the original's: its owner by its block, its team 0 (given apart), prev and next by
// their blocks.
PROBE void probe_tm_sensor_image(SensorSystem* s, uint8_t* out, Team** team) {
  std::memset(out, 0, 0x1ec);
  auto put = [&](int off, uint32_t v) { std::memcpy(out + off, &v, 4); };
  auto putf = [&](int off, float v) { std::memcpy(out + off, &v, 4); };
  put(0, uint32_t(s->id)), put(4, objectBlock(s->owner)), put(0xc, uint32_t(s->teamSlot));
  put(0x10, uint32_t(s->teamIndex)), putf(0x14, s->range);
  for (int32_t i = 0; i < 3; i++) putf(0x18 + 4 * i, s->skillRanges[i]), putf(0x2c + 4 * i, s->teamMultipliers[i]);
  putf(0x24, s->currentRange), put(0x28, uint32_t(s->targetTurn)), putf(0x38, s->multiplier);
  putf(0x3c, s->nextScanTime), putf(0x40, s->lastScanTime), putf(0x44, s->multiplierTime);
  putf(0x48, s->scanFrequency);
  std::memcpy(out + 0x4c, s->contacts, sizeof s->contacts);
  put(0x1dc, uint32_t(s->numContacts)), put(0x1e0, uint32_t(s->totalContacts));
  put(0x1e4, objectBlock(s->prev)), put(0x1e8, objectBlock(s->next));
  *team = s->team;
}
// A sensor's function by number (as probe_tm_team_call).
PROBE int32_t probe_tm_sensor_call(SensorSystem* s, int32_t fn, const uint64_t* a, uint64_t* out) {
  switch (fn) {
    case 0: s->init(); break;
    case 1: s->destroy(); break;
    case 2: s->setRange(f(a[0])); break;
    case 3: out[0] = fbits(s->getSkilledRange()); break;
    case 4: s->setTeam(p<Team>(a[0])); break;
    case 5: out[0] = uint32_t(s->enabled()); break;
    case 6: s->disable(); break;
    case 7: out[0] = fbits(s->calcTeamEffect(p<Team>(a[0]))); break;
    case 8: s->calcTeamMultipliers(); break;
    case 9: s->removeSensorContact(int32_t(a[0])); break;
    case 10: s->clearSensorContacts(); break;
    case 11: s->updateContacts(); break;
    case 12: s->updateScan(int32_t(a[0])); break;
    case 13: out[0] = uint32_t(s->scanBattlefield(int32_t(a[0]))); break;
    case 14: out[0] = uint32_t(s->scanBattlefield()); break;
    case 15: out[0] = uint32_t(s->onSensors(p<GameObject>(a[0]))); break;
    case 16: s->owner = p<GameObject>(a[0]); break;  // (the owner set, as a unit's init does)
    default: return -1;
  }
  return 0;
}
PROBE SensorSystem* probe_tm_new_sensor(SensorSystemManager* m) { return m->newSensor(); }
PROBE void probe_tm_free_sensor(SensorSystemManager* m, SensorSystem* s) { m->freeSensor(s); }
PROBE void probe_tm_ssm_destroy(SensorSystemManager* m) { m->destroy(); }

// ---- Commanders

PROBE Commander* probe_tm_cmd_new() { return new Commander; }
PROBE void probe_tm_cmd_delete(Commander* c) { delete c; }
PROBE uint32_t probe_tm_cmd_block(Commander* c) { return probe_tm_system_block(c); }
PROBE MoverGroup* probe_tm_cmd_group(Commander* c, int32_t i) { return c->groups[i]; }
// The commander's 0x9c bytes as the original's (vtable 0, its team 0 (given apart), its groups by their blocks).
PROBE void probe_tm_cmd_image(Commander* c, uint32_t* out, Team** team) {
  std::memset(out, 0, 0x9c);
  out[1] = uint32_t(c->id);
  for (int32_t i = 0; i < MAX_GROUPS; i++) out[3 + i] = probe_tm_system_block(c->groups[i]);
  out[0x8c / 4] = uint32_t(c->numSmallStrikes), out[0x90 / 4] = uint32_t(c->numLargeStrikes);
  out[0x94 / 4] = uint32_t(c->numSensorStrikes), out[0x98 / 4] = uint32_t(c->numCameraDrones);
  *team = c->team;
}
// A group's words +4 to +0x44 as the original's (its movers and point by their blocks; the movers past its count
// as they are).
PROBE void probe_tm_group_image(MoverGroup* g, uint32_t* out) {
  out[0] = uint32_t(g->id), out[1] = uint32_t(g->numMovers);
  for (int32_t i = 0; i < MAX_MOVERGROUP_COUNT; i++) out[2 + i] = objectBlock(g->movers[i]);
  out[14] = objectBlock(g->point), out[15] = uint32_t(g->disbandOnNoPoint);
}
PROBE void probe_tm_group_set(MoverGroup* g, int32_t count, GameObject* const* movers) {
  g->numMovers = count;
  for (int32_t i = 0; i < MAX_MOVERGROUP_COUNT; i++) g->movers[i] = movers[i];
}
// Its strikes left (small, large, sensor, camera drones) written as they are, as the test writes the original's.
PROBE void probe_tm_cmd_strikes(Commander* c, const int32_t* n) {
  c->numSmallStrikes = n[0], c->numLargeStrikes = n[1], c->numSensorStrikes = n[2], c->numCameraDrones = n[3];
}
// CommanderTable (its slots past n none), NumCommanders and HomeCommander.
PROBE void probe_tm_commanders(Commander** table, int32_t n, Commander* home) {
  for (int32_t i = 0; i < MAX_COMMANDERS; i++) CommanderTable[i] = i < n ? table[i] : nullptr;
  NumCommanders = n;
  HomeCommander = home;
}
PROBE int32_t probe_tm_cmd_call(Commander* c, int32_t fn, const uint64_t* a, uint64_t* out) {
  switch (fn) {
    case 0: c->init(); break;
    case 1: c->destroy(); break;
    case 2: out[0] = uint32_t(c->getId()); break;
    case 3: c->setId(int32_t(a[0])); break;
    case 4: out[0] = ptr(c->getTeam()); break;
    case 5: c->setTeam(p<Team>(a[0])); break;
    case 6: out[0] = ptr(c->getGroup(int32_t(a[0]))); break;
    case 7: out[0] = uint32_t(c->setGroup(int32_t(a[0]), int32_t(a[1]), p<GameObject*>(a[2]), int32_t(a[3]))); break;
    case 8: c->setLocalMoverId(int32_t(a[0])); break;
    case 9: c->addToGUI(int32_t(a[0])); break;
    case 10: c->setNumSmallStrikes(int32_t(a[0])); break;
    case 11: c->setNumLargeStrikes(int32_t(a[0])); break;
    case 12: c->setNumSensorStrikes(int32_t(a[0])); break;
    case 13: c->setNumCameraDrones(int32_t(a[0])); break;
    default: return -1;
  }
  return 0;
}
