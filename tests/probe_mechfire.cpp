// The mechs' weapon fire probe (tests/differential/test_mechfire.py, MC1-132): BattleMech's relFacingTo,
// isWeaponReady, calcAttackChance and calcHitLocation by number, the skill and rank globals fireWeapon reads, and a
// target standing as a camera drone's start time.
#include <cstdint>
#include <cstring>

#include "Object/artlry.h"
#include "Object/cmponent.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objque.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
uint64_t bitsOf(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fl(uint64_t v) {
  const uint32_t u = uint32_t(v);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
}  // namespace

// 0 relFacingTo(a[0..2], a[3]) (out[0] the float); 1 isWeaponReady(a[0]); 2 calcAttackChance(target, aim a[0],
// weapon a[1], modifiers a[2], point a[3..5] if a[6]) (out[0], out[1] the double's words, out[2] the range class);
// 3 calcHitLocation(attacker, weapon a[0], source a[1], type a[2]).
PROBE int32_t probe_bf_call(BattleMech* m, int32_t fn, GameObject* other, const uint64_t* a, uint64_t* out) {
  switch (fn) {
    case 0:
      out[0] = bitsOf(m->BattleMech::relFacingTo(vector_3d{fl(a[0]), fl(a[1]), fl(a[2])}, int32_t(a[3])));
      return 0;
    case 1: return m->BattleMech::isWeaponReady(int32_t(a[0]));
    case 2: {
      vector_3d point{fl(a[3]), fl(a[4]), fl(a[5])};
      int32_t rangeClass = -77;
      const double d = m->attackChanceExact(other, int32_t(a[0]), int32_t(a[1]), fl(a[2]), &rangeClass,
                                            a[6] != 0 ? &point : nullptr);
      uint64_t w;
      std::memcpy(&w, &d, 8);
      out[0] = w & 0xffffffffu, out[1] = w >> 32, out[2] = uint32_t(rangeClass);
      return 0;
    }
    case 3: return m->BattleMech::calcHitLocation(other, int32_t(a[0]), int32_t(a[1]), int32_t(a[2]));
    default: return -1;
  }
}

// SkillTry, SkillSuccess and RankVersusChassisCombatModifier (4, 4 and 20 floats).
PROBE void probe_bf_globals(const float* skillTry, const float* skillSuccess, const float* rank) {
  std::memcpy(SkillTry, skillTry, sizeof SkillTry);
  std::memcpy(SkillSuccess, skillSuccess, sizeof SkillSuccess);
  std::memcpy(RankVersusChassisCombatModifier, rank, sizeof RankVersusChassisCombatModifier);
}

// The start time a target standing as a camera drone (class 0x1c) is read for: set (answers what it was).
PROBE float probe_bf_drone_time(GameObject* target, float value) {
  auto* drone = static_cast<CameraDrone*>(target);
  const float was = drone->startTime;
  drone->startTime = value;
  return was;
}

// The weapon list holding n objects of the test's (fireWeapon's and handleWeaponFire's 200), or emptied (0).
PROBE void probe_bf_weapons(int32_t n) {
  static BaseObject fillers[200];
  if (weaponList == nullptr) return;
  weaponList->head = weaponList->tail = nullptr;
  for (int32_t k = 0; k < n && k < 200; k++) {
    fillers[k].queueNext = nullptr;
    if (weaponList->tail != nullptr) weaponList->tail->queueNext = &fillers[k];
    else weaponList->head = &fillers[k];
    weaponList->tail = &fillers[k];
  }
}

// A part's missile count (+0x60) set; answers what it was.
PROBE int32_t probe_bf_missiles(int32_t masterId, int32_t n) {
  const int32_t was = MasterComponentList[masterId].weapon.numMissiles;
  MasterComponentList[masterId].weapon.numMissiles = n;
  return was;
}
