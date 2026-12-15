// Scenario (docs/scenario.md) where the original calls through a global nothing tests or reads before the areas
// (FIX (A), docs/fixes.md). Each runs a case the original takes out of
// bounds; under the address sanitizer, a read or write past our memory fails the run.
#include "network/multplyr.h"
#include <cstdint>
#include <cstring>

#include "Object/gameobj.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "check.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"

namespace {
class Stand : public GameObject {
 public:
  int32_t side = 0, disabled = 0;
  vector_3d where{};
  int32_t getAlignment() override { return side; }
  int32_t isDisabled() override { return disabled; }
  vector_3d getPosition() override { return where; }
};

struct Saved {
  Scenario* scenario = events.scenario;
  int32_t turn = events.turn, paused = events.gamePaused;
  void* mpl = events.MPlayer;
  uint32_t result = events.scenarioResult;
  int32_t useSoundSaved = useSound;
  ~Saved() {
    events.scenario = scenario;
    events.turn = turn;
    events.gamePaused = paused;
    events.MPlayer = mpl;
    events.scenarioResult = result;
    scenarioHooks = ScenarioHooks{};
    soundSystem = nullptr;
    useSound = useSoundSaved;
  }
};
}  // namespace

// update with a time limit and no sound system: the warnings are noted and no sample played.
TEST(scenario_update_no_sound_system) {
  Saved saved;
  Scenario s;
  s.timeLimit = 100;
  events.scenario = &s;
  events.scenarioTime = 0.0f;
  events.turn = 0;
  soundSystem = nullptr;
  useSound = 1;
  EXPECT(s.update() == 0);
  EXPECT(s.timeWarningA == 1 && s.timeWarningB == 0);
  s.timeLimit = 20;
  EXPECT(s.update() == 0);
  EXPECT(s.timeWarningA == 1 && s.timeWarningB == 1);
}

// render past the first turn with no camera list.
TEST(scenario_render_no_camera_list) {
  Saved saved;
  Scenario s;
  events.turn = 5;
  EXPECT(s.render(nullptr) == 0);
}

// run when paused, and in a network game with the message not yet through, with none of the world made.
TEST(scenario_run_with_no_world) {
  Saved saved;
  Scenario s;
  events.gamePaused = 1;
  events.scenarioResult = 7;
  EXPECT(s.run() == 7);
  events.gamePaused = 0;
  static int received;
  received = 0;
  MultiPlayer player;
  events.MPlayer = &player;
  scenarioHooks.processReceiveList = [] { ++received; };
  EXPECT(s.run() == 0);
  EXPECT(received == 1);
}

// objectInArea: no areas, an index below the array or past it, no object.
TEST(scenario_object_in_area_off_the_ends) {
  Scenario s;
  Stand object;
  EXPECT(s.objectInArea(&object, 0) == 0);
  s.numAreas = 2;
  EXPECT(s.objectInArea(&object, 0) == 0);
  ScenarioArea areas[2] = {};
  s.areas = areas;
  s.numAreas = 2;
  EXPECT(s.objectInArea(&object, -1) == 0);
  EXPECT(s.objectInArea(&object, 2) == 0);
  EXPECT(s.objectInArea(nullptr, 0) == 0);
}

// setupBonus in the last slot it takes: the objective after it is left alone.
TEST(scenario_bonus_last_slot) {
  Saved saved;
  static ScenarioObjective objectives[10];
  std::memset(objectives, 0, sizeof objectives);
  for (auto& o : objectives) o.status = 0;
  objectives[8].status = SCENARIO_FREE_OBJECTIVE;
  Scenario s;
  s.numObjectives = 10;
  s.objectives = objectives;
  maxDeployTonnage = 900000;
  curDeployTonnage = 872480;
  s.setupBonus();
  EXPECT(objectives[8].status == 1 && objectives[8].type == 3);
  EXPECT(objectives[9].status == 0);
}

// setupBonus with all nine objectives in use: no bonus, nothing past the ninth touched (0x738056, 0x7380a3).
TEST(scenario_bonus_all_nine_in_use) {
  Saved saved;
  static ScenarioObjective objectives[10];
  std::memset(objectives, 0, sizeof objectives);
  for (auto& o : objectives) o.status = 2, o.type = 1;
  objectives[9].status = 0x1234, objectives[9].type = 0x5678;
  Scenario s;
  s.numObjectives = 9;
  s.objectives = objectives;
  maxDeployTonnage = 900000;
  curDeployTonnage = 872480;
  const AssertHooks hooks = assertHooks;
  static int32_t asserts = 0;
  asserts = 0;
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
    asserts++;
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  s.setupBonus();
  assertHooks = hooks;
  EXPECT(asserts == 1);
  for (int32_t i = 0; i < 9; ++i) EXPECT(objectives[i].status == 2 && objectives[i].type == 1);
  EXPECT(objectives[9].status == 0x1234 && objectives[9].type == 0x5678 && objectives[9].name[0] == 0);
}

// checkAnyoneInCombat: no pilots array with a count; then a pilot fighting a unit of another side, one that is down.
TEST(scenario_combat_with_no_pilots_array) {
  Saved saved;
  Scenario s;
  s.numWarriors = 3;
  inCombat = 1;
  s.checkAnyoneInCombat();
  EXPECT(inCombat == 0);
}

TEST(scenario_combat_found_and_not) {
  Saved saved;
  Stand enemy;
  enemy.side = 2;
  MechWarrior* pilot = ::new MechWarrior;
  pilot->alignment = 1;
  pilot->field34 = 0;
  pilot->targetObject = &enemy;
  MechWarrior* list[2] = {nullptr, pilot};
  Scenario s;
  s.warriors = list;
  s.numWarriors = 1;
  s.checkAnyoneInCombat();
  EXPECT(inCombat == 1);
  enemy.disabled = 1;
  pilot->targetObject = &enemy;
  s.checkAnyoneInCombat();
  EXPECT(inCombat == 0);
  list[1] = nullptr;
  s.checkAnyoneInCombat();
  EXPECT(inCombat == 0);
  ::delete pilot;
}
