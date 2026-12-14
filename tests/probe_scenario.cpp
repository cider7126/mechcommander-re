// The probe's Scenario (MC1-135) for tests/differential/test_scenario.py: one scenario with ten objectives and
// four areas, the globals its functions touch, each read and set as one flat list of 32-bit words, and the timers it
// puts on the application's manager.
#include <cstdint>
#include <cstring>

#include "Lib/Heap.h"
#include "Object/gameobj.h"
#include "gui/asystem.h"
#include "gui/atimer.h"
#include "gui/display.h"
#include "gui/events.h"
#include "Sound/soundsys.h"
#include "main.h"
#include "sprite/mactor.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "sprite/sprtmgr.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
constexpr int32_t OBJECTIVES = 10, AREAS = 4;
constexpr int32_t GLOBAL_WORDS = 17, FIELD_WORDS = 10;

Scenario sc;
ScenarioObjective objectives[OBJECTIVES];
ScenarioArea areas[AREAS];
Mission missionStandIn;
uint32_t playerClock = 0;

uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float flt(uint32_t u) {
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

class AreaObject : public GameObject {
 public:
  vector_3d where{};
  vector_3d getPosition() override { return where; }
};
AreaObject areaObject;
}  // namespace

// The globals, the fields, then each objective's and area's words.
PROBE void probe_sc_set(const uint32_t* in) {
  shell.frameLength = flt(in[0]);
  minFrameLength = flt(in[1]);
  dynamicFrameTiming = int32_t(in[2]);
  events.scenarioTime = flt(in[3]);
  MissionStartTime = in[4];
  runningTime = flt(in[5]);
  events.actualTime = flt(in[6]);
  events.MPlayer = in[7] ? &sc : nullptr;
  events.turn = int32_t(in[8]);
  nextStep = int32_t(in[9]);
  prevStep = int32_t(in[10]);
  startMusic = int32_t(in[11]);
  events.scenarioResult = in[12];
  missionStandIn.over = int32_t(in[13]);
  maxDeployTonnage = int32_t(in[14]);
  curDeployTonnage = int32_t(in[15]);
  tonnageDivisor = int32_t(in[16]);
  const uint32_t* f = in + GLOBAL_WORDS;
  sc.numObjectives = int32_t(f[0]);
  sc.numAreas = int32_t(f[1]);
  sc.musicTune = uint8_t(f[2]);
  sc.timeLimit = int32_t(f[3]);
  sc.timeWarningA = int32_t(f[4]);
  sc.timeWarningB = int32_t(f[5]);
  sc.noise = int32_t(f[6]);
  sc.noiseOdds = int32_t(f[7]);
  sc.turnsA = int32_t(f[8]);
  sc.turnsB = int32_t(f[9]);
  std::memcpy(objectives, in + GLOBAL_WORDS + FIELD_WORDS, sizeof objectives);
  std::memcpy(areas, in + GLOBAL_WORDS + FIELD_WORDS + sizeof objectives / 4, sizeof areas);
  sc.objectives = objectives;
  sc.areas = areas;
  events.scenario = &sc;
  events.mission = &missionStandIn;
}

PROBE void probe_sc_get(uint32_t* out) {
  out[0] = bits(shell.frameLength);
  out[1] = bits(minFrameLength);
  out[2] = uint32_t(dynamicFrameTiming);
  out[3] = bits(events.scenarioTime);
  out[4] = MissionStartTime;
  out[5] = bits(runningTime);
  out[6] = bits(events.actualTime);
  out[7] = events.MPlayer ? 1 : 0;
  out[8] = uint32_t(events.turn);
  out[9] = uint32_t(nextStep);
  out[10] = uint32_t(prevStep);
  out[11] = uint32_t(startMusic);
  out[12] = events.scenarioResult;
  out[13] = uint32_t(missionStandIn.over);
  out[14] = uint32_t(maxDeployTonnage);
  out[15] = uint32_t(curDeployTonnage);
  out[16] = uint32_t(tonnageDivisor);
  uint32_t* f = out + GLOBAL_WORDS;
  f[0] = uint32_t(sc.numObjectives);
  f[1] = uint32_t(sc.numAreas);
  f[2] = sc.musicTune;
  f[3] = uint32_t(sc.timeLimit);
  f[4] = uint32_t(sc.timeWarningA);
  f[5] = uint32_t(sc.timeWarningB);
  f[6] = uint32_t(sc.noise);
  f[7] = uint32_t(sc.noiseOdds);
  f[8] = uint32_t(sc.turnsA);
  f[9] = uint32_t(sc.turnsB);
  std::memcpy(out + GLOBAL_WORDS + FIELD_WORDS, objectives, sizeof objectives);
  std::memcpy(out + GLOBAL_WORDS + FIELD_WORDS + sizeof objectives / 4, areas, sizeof areas);
}

PROBE void probe_sc_clock(uint32_t now) {
  playerClock = now;
  scenarioHooks.timeGetTime = [] { return playerClock; };
}

// A new timer manager on the application (the objective timers' object).
PROBE void probe_sc_timers_reset() {
  if (!guiHeap) {
    guiHeap = new UserHeap;
    guiHeap->init(0x4000000, "GuiHeap");
  }
  if (!application) application = new aSystem;
  if (application->timerManager) {
    application->timerManager->destroy();
    aTimerManager::operator delete(application->timerManager);
  }
  application->timerManager = new aTimerManager;
  application->timerManager->Init();
  display.tickCount = [] { return 0u; };
}

// count, then each timer: the object is the application (1), id, interval, last, event type, param, scenario-timed.
PROBE int32_t probe_sc_timers(uint32_t* out) {
  aTimerManager* m = application->timerManager;
  uint32_t* p = out;
  *p++ = uint32_t(m->count);
  for (int32_t i = 0; i < m->count; ++i) {
    aTimer* t = m->slot(i);
    *p++ = t->object == application ? 1 : 0;
    *p++ = uint32_t(uint16_t(t->id));
    *p++ = t->interval;
    *p++ = t->last;
    *p++ = uint32_t(t->eventType);
    *p++ = uint32_t(t->param);
    *p++ = uint32_t(t->scenarioTimed);
  }
  return int32_t(p - out);
}

// The text string 0x376 is, as the port loads it.
PROBE void probe_sc_string(const char* exe, char* out) {
  loadStringResources(exe);
  out[0] = 0;
  cLoadString(nullptr, 0x376, out, 0xfe);
}

PROBE void probe_sc_object(float x, float y, float z) { areaObject.where = {x, y, z}; }

// 0 update, 1 startObjectiveTimers, 2 setObjectiveTimer(a, float b), 3 checkObjectiveTimer(a), 4 setObjectiveStatus,
// 5 checkObjectiveStatus, 6 setObjectiveType, 7 checkObjectiveType, 8 setObjectivePos(a, b, c, d floats),
// 9 getResourcePoints, 10 setupBonus, 11 objectInArea(object, a), 12 render(window 0).
PROBE void probe_sc_call(int32_t fn, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t* ret, double* fret) {
  *ret = 0;
  *fret = 0;
  switch (fn) {
    case 0: *ret = uint32_t(sc.update()); break;
    case 1: sc.startObjectiveTimers(); break;
    case 2: *ret = uint32_t(sc.setObjectiveTimer(int32_t(a), flt(b))); break;
    case 3: *fret = sc.checkObjectiveTimer(int32_t(a)); break;
    case 4: *ret = uint32_t(sc.setObjectiveStatus(int32_t(a), b)); break;
    case 5: *ret = sc.checkObjectiveStatus(int32_t(a)); break;
    case 6: *ret = uint32_t(sc.setObjectiveType(int32_t(a), b)); break;
    case 7: *ret = sc.checkObjectiveType(int32_t(a)); break;
    case 8: sc.setObjectivePos(int32_t(a), flt(b), flt(c), flt(d)); break;
    case 9: *ret = uint32_t(sc.getResourcePoints()); break;
    case 10: sc.setupBonus(); break;
    case 11: *ret = uint32_t(sc.objectInArea(&areaObject, int32_t(a))); break;
    case 12: *ret = uint32_t(sc.render(nullptr)); break;
  }
}
