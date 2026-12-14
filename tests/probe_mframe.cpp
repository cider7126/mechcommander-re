// Mover's per-frame functions (MC1-147) for tests/differential/test_mover_frame.py: a stand-in Mover whose weapon
// questions and shots are logged beside the original's, its pilot (a real MechWarrior with a Radio), the roster, the
// object list and the map's ground stood in for as the test sets them (docs/movers.md, "Each frame").
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "network/multplyr.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "Object/gameobj.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/warrior.h"
#include "Sound/radio.h"
#include "Terrain/terrain.h"
#include "gui/events.h"
#include "main.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
constexpr int32_t WIDTH = 16;
std::vector<std::array<int64_t, WIDTH>> mlog;
void L(int64_t a, int64_t b, int64_t c = 0, int64_t d = 0, int64_t e = 0, int64_t f = 0, int64_t g = 0, int64_t h = 0,
       int64_t i = 0, int64_t j = 0, int64_t k = 0, int64_t l = 0, int64_t m = 0, int64_t n = 0) {
  mlog.push_back({a, b, c, d, e, f, g, h, i, j, k, l, m, n, 0, 0});
}
int64_t bitsOf(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

int32_t seedValue = 0;
static MultiPlayer mfPlayer;

class MFObj : public Mover {
 public:
  int32_t id = 0;
  int32_t isWeaponIndex(int32_t i) override {
    L(id, 0x2c8, i);
    return (i * 5 + seedValue) % 3 != 0 ? 1 : 0;
  }
  int32_t isWeaponMissile(int32_t w) override {
    L(id, 0x2d4, w);
    return (w * 7 + seedValue) & 1;
  }
  int32_t handleWeaponFire(int32_t weapon, GameObject* target, vector_3d* where, int hit, float angle,
                           int32_t numMissiles, int32_t numMissilesHit, int32_t numAnti, int32_t hitLocation) override {
    L(id, 0x32c, weapon, target != nullptr ? static_cast<MFObj*>(target)->id : 0, where != nullptr,
      where != nullptr ? bitsOf(where->x) : 0, where != nullptr ? bitsOf(where->y) : 0,
      where != nullptr ? bitsOf(where->z) : 0, hit, bitsOf(angle), numMissiles, numMissilesHit, numAnti, hitLocation);
    return 0;
  }
};

ObjectQueueNode* node = nullptr;
ObjectQueue queue;
std::string lastAssert;
}  // namespace

PROBE void probe_mf_reset(const char* writeFolder) {
  setWriteFolder(writeFolder);
  mlog.clear();
  for (auto& r : mfPlayer.roster) r = nullptr;
  for (auto& r : MoverRoster) r = nullptr;
  delete node;
  node = new ObjectQueueNode("DEFAULT");
  queue.head = node;
  queue.tail = node;
  objectList = &queue;
  warriorHooks = WarriorHooks{};
  events.MPlayer = &mfPlayer;
  weaponChunkHooks = WeaponChunkHooks{};
  weaponChunkHooks.writeDebugFile = [](const char*, const char*) { L(0, 0xdb6); };
  assertHooks.stopMovies = [] {};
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
    const std::string text = assertState.exceptionText ? assertState.exceptionText : "";
    int64_t code = 9;
    if (text.find("NULL Mover Target") != std::string::npos) code = 1;
    if (text.find("NULL Terrain Target") != std::string::npos) code = 2;
    if (text.find("NULL Special Target") != std::string::npos) code = 3;
    if (text.find("bad targetType") != std::string::npos) code = 4;
    L(0, 0xa55, code);
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
}
PROBE void probe_mf_unhook() {
  events.MPlayer = nullptr;
  warriorHooks = WarriorHooks{};
  weaponChunkHooks = WeaponChunkHooks{};
  objectList = nullptr;
}

// The world: the time, the turn, the damage frequency, the weapon seed.
PROBE void probe_mf_world(float scenarioTime, int32_t turn, float frequency, int32_t seed) {
  events.scenarioTime = scenarioTime;
  events.turn = turn;
  DamageRateFrequency = frequency;
  seedValue = seed;
}

PROBE MFObj* probe_mf_mover_new(int32_t id, int32_t partId) {
  auto* m = ::new MFObj;
  m->id = id;
  m->partId = partId;
  return m;
}
PROBE void probe_mf_roster(int32_t index, MFObj* m) { mfPlayer.roster[size_t(index)] = m; }
PROBE void probe_mf_mover_roster(int32_t slot, MFObj* m) { MoverRoster[slot] = m; }
// The objects the object list holds, in order (their parts' ids searched in it).
PROBE void probe_mf_list(MFObj* const* objects, int32_t n) {
  node->head = nullptr;
  BaseObject* last = nullptr;
  for (int32_t i = 0; i < n; ++i) {
    objects[i]->queueNext = nullptr;
    if (last == nullptr)
      node->head = objects[i];
    else
      last->queueNext = objects[i];
    last = objects[i];
  }
  node->tail = last;
}

// The mover's fields at their original offsets in image (0x900 bytes): the class (+0x04), numOther (+0x118), the
// local id (+0x1d8), the damage tally and check time (+0xec, +0xf0), the counts and lists of the three chunk kinds.
PROBE void probe_mf_mover_set(MFObj* m, const uint8_t* image, MechWarrior* pilot) {
  std::memcpy(&m->objectClass, image + 4, 4);
  m->numOther = image[0x118];
  std::memcpy(&m->localMoverId, image + 0x1d8, 4);
  std::memcpy(&m->damageRateTally, image + 0xec, 4);
  std::memcpy(&m->damageRateCheckTime, image + 0xf0, 4);
  std::memcpy(m->numWeaponFireChunks, image + 0x268, 8);
  std::memcpy(m->weaponFireChunks, image + 0x270, 0x400);
  std::memcpy(m->numCriticalHitChunks, image + 0x670, 8);
  std::memcpy(m->numRadioChunks, image + 0x778, 8);
  std::memcpy(m->radioChunks, image + 0x780, 16);
  m->pilot = pilot;
  if (pilot != nullptr) pilot->vehicle = m;
}
PROBE void probe_mf_mover_get(MFObj* m, uint8_t* image) {
  std::memcpy(image + 0xec, &m->damageRateTally, 4);
  std::memcpy(image + 0xf0, &m->damageRateCheckTime, 4);
  std::memcpy(image + 0x268, m->numWeaponFireChunks, 8);
  std::memcpy(image + 0x670, m->numCriticalHitChunks, 8);
  std::memcpy(image + 0x778, m->numRadioChunks, 8);
}

// A pilot with a radio (owner none) and its unit; the fields the radio and the alarms set, at original offsets.
PROBE MechWarrior* probe_mf_pilot_new() {
  auto* p = ::new MechWarrior;
  p->radio = ::new Radio;
  return p;
}
// Sets the pilot's state in probe_mf_pilot_get's layout, and its +0x34.
PROBE void probe_mf_pilot_set(MechWarrior* p, const uint8_t* in, int32_t state) {
  p->field34 = state;
  std::memcpy(&p->field40, in + 0x0, 4);
  std::memcpy(&p->field44, in + 0x4, 4);
  std::memcpy(&p->field48, in + 0x8, 4);
  std::memcpy(&p->field4c, in + 0xc, 4);
  std::memcpy(&p->field50, in + 0x10, 4);
  std::memcpy(&p->field54, in + 0x14, 4);
  std::memcpy(&p->field58, in + 0x18, 4);
  std::memcpy(&p->alarms[2], in + 0x1c, 0x2c);
}
PROBE void probe_mf_pilot_get(MechWarrior* p, uint8_t* out) {  // +0x40..+0x5c, then alarm 2's record (0x2c)
  std::memcpy(out + 0x0, &p->field40, 4);
  std::memcpy(out + 0x4, &p->field44, 4);
  std::memcpy(out + 0x8, &p->field48, 4);
  std::memcpy(out + 0xc, &p->field4c, 4);
  std::memcpy(out + 0x10, &p->field50, 4);
  std::memcpy(out + 0x14, &p->field54, 4);
  std::memcpy(out + 0x18, &p->field58, 4);
  std::memcpy(out + 0x1c, &p->alarms[2], 0x2c);
}

// CurMoverWeaponFireChunk at its original offsets (0x28 bytes, the padding left) and TargetRolo.
PROBE void probe_mf_current(uint8_t* out, int32_t* targetRolo) {
  const WeaponFireChunk& c = CurMoverWeaponFireChunk;
  std::memset(out, 0, 0x28);
  out[0] = uint8_t(c.targetType);
  std::memcpy(out + 4, &c.targetId, 4);
  std::memcpy(out + 8, &c.targetBlockOrTrainNumber, 4);
  std::memcpy(out + 0xc, &c.targetVertexOrCarNumber, 4);
  out[0x10] = uint8_t(c.targetItemNumber);
  std::memcpy(out + 0x12, c.targetCellRC, 4);
  out[0x16] = c.weaponIndex;
  std::memcpy(out + 0x18, &c.hit, 4);
  out[0x1c] = uint8_t(c.entryAngle);
  out[0x1d] = uint8_t(c.numMissiles);
  out[0x1e] = uint8_t(c.numMissilesHit);
  out[0x1f] = uint8_t(c.numAntiMissiles);
  out[0x20] = uint8_t(c.hitLocation);
  std::memcpy(out + 0x24, &c.data, 4);
  *targetRolo = TargetRolo;
}
PROBE void probe_mf_current_clear() {
  CurMoverWeaponFireChunk = WeaponFireChunk{};
  TargetRolo = 0;
}

// fn 0 updateDamageTakenRate, 1 updateWeaponFireChunks, 2 updateCriticalHitChunks, 3 updateRadioChunks.
PROBE int32_t probe_mf_call(MFObj* m, int32_t fn, int32_t which) {
  switch (fn) {
    case 0: m->updateDamageTakenRate(); return 0;
    case 1: return m->updateWeaponFireChunks(which);
    case 2: return m->updateCriticalHitChunks(which);
    default: return m->updateRadioChunks(which);
  }
}
PROBE int32_t probe_mf_log(int64_t* out, int32_t max) {
  int32_t n = 0;
  for (const auto& e : mlog) {
    if (n >= max) break;
    for (int k = 0; k < WIDTH; ++k) out[WIDTH * n + k] = e[k];
    ++n;
  }
  mlog.clear();
  return n;
}
