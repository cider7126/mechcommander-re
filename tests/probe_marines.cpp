// The marines' probe (tests/differential/test_marines.py): the mission's pilots, the buildings'
// createBuildingMarines, NumMarines, the random seed, the profile path and the mech lists.
#include <cstdint>
#include <cstring>
#include <vector>

#include "Object/bldng.h"
#include "Object/gvehicl.h"
#include "Object/objque.h"
#include "crt/rand.h"
#include "gui/asystem.h"
#include "mission/scenario.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<MechWarrior*> warriors;  // the mission's pilots, from 1 (0 unused)
bool haveScenario = false;
}  // namespace

// The mission's pilots: none (has 0: no scenario), else list[0..count] (counted from 1).
PROBE void probe_mr_scenario(int32_t has, MechWarrior** list, int32_t count) {
  haveScenario = has != 0;
  warriors.assign(list, list + (count > 0 ? count : 0) + 1);
  scenarioHooks.warriors = [](int32_t* n) -> MechWarrior** {
    if (!haveScenario) return nullptr;
    *n = int32_t(warriors.size()) - 1;
    return warriors.data();
  };
}
PROBE void probe_mr_unhook() { scenarioHooks = ScenarioHooks{}; }

// The building's createBuildingMarines (Building's or TreeBuilding's, by its class).
PROBE void probe_mr_make(GameObject* building) { createMarines(building); }

PROBE int32_t probe_mr_num_marines(int32_t set, int32_t value) {
  if (set) NumMarines = value;
  return NumMarines;
}
PROBE uint32_t probe_mr_seed(int32_t set, uint32_t value) {
  if (set) crt::randSeed() = value;
  return crt::randSeed();
}
PROBE void probe_mr_profile_path(const char* path) {
  std::strncpy(profilePath, path, sizeof profilePath - 1);
  profilePath[sizeof profilePath - 1] = 0;
}
PROBE void probe_mr_default_pilot(int32_t id) { DefaultPilotId = id; }

// A mech list's objects in order (which 1 the Clans', else the Inner Sphere's); their count.
PROBE int32_t probe_mr_list(int32_t which, BaseObject** out, int32_t max) {
  ObjectQueueNode* list = which == 1 ? clanMechList : innerSphereMechList;
  int32_t n = 0;
  for (BaseObject* o = list ? list->head : nullptr; o != nullptr; o = o->queueNext)
    if (n < max) out[n++] = o;
  return n;
}
