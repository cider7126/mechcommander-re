// The ground vehicles' update, render and window probe (tests/differential/test_gvupdate.py): the world the three read
// (the frame, the camera, the scenario's sensor shapes, the way point markers), an appearance that logs what the
// vehicle asks of it, the functions called by number, and the draw list with the lines it holds.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Engine/ceglist.h"
#include "Engine/cepoly.h"
#include "Engine/elements.h"
#include "Object/artlry.h"
#include "Object/control.h"
#include "Object/gvehdyn.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/smoke.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/awindow.h"
#include "gui/events.h"
#include "mission/scenario.h"
#include "sprite/gvactor.h"
#include "sprite/puactor.h"
#include "sprite/sprtmgr.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

extern "C" void probe_ar_setup(int32_t poolSize, int32_t maxElements, int32_t maxGroups);
extern "C" int32_t probe_dl_element(int32_t kind, const void* e, uint32_t* out);

namespace {
std::vector<uint64_t> guLog;
int32_t guSeen = 0;
int32_t guControlResult = 1;
Scenario guScenario;
uint8_t guShapes[6][16];
uint8_t guMarkers[32768];
float guSight = 0;

void log(std::initializer_list<uint64_t> words) { guLog.insert(guLog.end(), words); }
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
template <class T>
T at(const uint8_t* img, int off) {
  T v;
  std::memcpy(&v, img + off, sizeof v);
  return v;
}

// An appearance that answers what it is told to and logs each call: 30 update, 31 render(depth), 32 recalcBounds,
// 33 setTypeId(state). The vehicle's state word (+0x74) is what setTypeId leaves.
struct LoggingAppearance : GVAppearance {
  int32_t update() override {
    log({30});
    return 0;
  }
  int32_t render(int32_t depth) override {
    log({31, uint32_t(depth)});
    return 0;
  }
  int32_t recalcBounds(Camera*) override {
    log({32});
    return guSeen;
  }
  void setTypeId(int32_t s) override {
    log({33, uint32_t(s)});
    state = s;
  }
};

// A window that logs what the vehicle does to it: 42 setBackColor(color), 43 draw, 44 addChild, 45 destroy, each with
// its number (0 the vehicle's own, 1 the pilot's, 2 the screen's).
struct LoggingWindow : aObject {
  int32_t id = 0;
  void destroy() override { log({45, uint32_t(id)}); }
  void addChild(aObject*) override { log({44, uint32_t(id)}); }
  void draw() override { log({43, uint32_t(id)}); }
  void setBackColor(int32_t color) override { log({42, uint32_t(id), uint32_t(color)}); }
};
LoggingWindow* const guWindows = new LoggingWindow[3];

// The shape's place as test_trains' list dump gives it: the scenario's sensor shapes 0x10 + k, the markers 0x20.
void shapePlace(const uint8_t* shape, uint32_t* out) {
  out[0] = out[1] = 0;
  if (shape == nullptr) return;
  for (int k = 0; k < 6; k++)
    if (shape == guShapes[k]) {
      out[0] = uint32_t(0x10 + k);
      return;
    }
  if (shape == guMarkers) {
    out[0] = 0x20;
    return;
  }
  out[0] = 0xff;
}
}  // namespace

// The vehicle's own pieces made over by the logging kinds: only the vtable is taken from a throwaway one, so every
// field (and the block's heap place) stays what the world made.
namespace {
struct LoggingControl : Control {
  int32_t update() override { return guControlResult; }
};
template <class Derived, class Base>
void takeVtable(Base* object) {
  static_assert(sizeof(Derived) == sizeof(Base));
  alignas(Derived) unsigned char scratch[sizeof(Derived)];
  ::new (static_cast<void*>(scratch)) Derived;
  std::memcpy(static_cast<void*>(object), scratch, sizeof(void*));
}
}  // namespace
// A smoke that logs its update (50), its render (51) and its deleting destructor (52); its owner and the owner's place and speed are made already,
// so the vehicle's three setters only write.
namespace {
struct LoggingSmoke : Smoke {
  int32_t update() override {
    log({50});
    return 0;
  }
  void render() override { log({51}); }
  ~LoggingSmoke() override { log({52}); }
  static void operator delete(void*) {}  // (the block is the probe's own)
};
alignas(Smoke) unsigned char guSmokeBlock[sizeof(Smoke)];
}  // namespace
PROBE void* probe_gu_smoke() {
  auto* smoke = ::new (static_cast<void*>(guSmokeBlock)) Smoke;
  takeVtable<LoggingSmoke>(smoke);
  smoke->owner = nullptr;
  smoke->ownerPosition = new vector_3d{};  // (a smoke's destroy deletes them)
  smoke->ownerVelocity = new vector_3d{};
  return smoke;
}
// The smoke's owner and the place and speed it was given (6 floats), the owner returned.
PROBE void* probe_gu_smoke_get(float* out) {
  auto* smoke = reinterpret_cast<Smoke*>(guSmokeBlock);
  if (smoke->ownerPosition == nullptr || smoke->ownerVelocity == nullptr) return smoke->owner;  // (let go of)
  out[0] = smoke->ownerPosition->x, out[1] = smoke->ownerPosition->y, out[2] = smoke->ownerPosition->z;
  out[3] = smoke->ownerVelocity->x, out[4] = smoke->ownerVelocity->y, out[5] = smoke->ownerVelocity->z;
  return smoke->owner;
}
// A vehicle whose isRevealed answers what the test says and logs it (55, the answer).
int32_t guRevealed = 0;
struct RevealingVehicle : GroundVehicle {
  int32_t isRevealed() override {
    log({55, uint64_t(uint32_t(guRevealed))});
    return guRevealed;
  }
  // (the original's hit slot is a bare return in this world: a mine's hit does nothing on either side)
  int32_t handleWeaponHit(_WeaponShotInfo*, int32_t) override { return 0; }
};
PROBE void probe_gu_swap_vehicle(GroundVehicle* v) { takeVtable<RevealingVehicle>(v); }
PROBE void probe_gu_revealed(int32_t r) { guRevealed = r; }
// A sound system of zeros (no bites: playDigitalSample answers -1 at once) or none, and useSound.
PROBE void probe_gu_sound(int32_t have, int32_t use) {
  static SoundSystem* system = new SoundSystem();
  soundSystem = have != 0 ? system : nullptr;
  useSound = use;
}
PROBE void probe_gu_swap_app(GVAppearance* a) { takeVtable<LoggingAppearance>(a); }
PROBE void probe_gu_swap_control(Mover* m) { takeVtable<LoggingControl>(m->control); }
// The vehicle's dynamics given its owner and its type's dynamics (what Dynamics::init leaves).
PROBE void probe_gu_dynamics_link(Mover* m, GroundVehicleDynamics* d) {
  d->object = m;
  d->type = static_cast<GroundVehicleType*>(m->objectType)->dynamics;
}
// What the control's update answers.
PROBE void probe_gu_control_result(int32_t r) { guControlResult = r; }
// Whether recalcBounds says the vehicle is seen.
PROBE void probe_gu_seen(int32_t seen) { guSeen = seen; }
// The appearance's field08 and state.
PROBE void probe_gu_app_get(GVAppearance* a, int32_t* out) {
  out[0] = a->field08;
  out[1] = a->state;
}
// A PUAppearance (the one a vehicle's appearance is for a round, field8b8 clear): its type's frame counts for states 0 to 3,
// its current frame and state; it logs update (30), render (31) and recalcBounds (32) as the GVAppearance does.
namespace {
struct LoggingPU : PUAppearance {
  int32_t update() override {
    log({30});
    return 0;
  }
  int32_t render(int32_t depth) override {
    log({31, uint32_t(depth)});
    return 0;
  }
  int32_t recalcBounds(Camera*) override {
    log({32});
    return guSeen;
  }
};
PUAppearance* guPu = nullptr;
GVActorData guPuStates[4];
}  // namespace
PROBE void probe_gu_pu_set(const int32_t* numFrames, int32_t frame, int32_t state, int32_t field08) {
  if (guPu == nullptr) {
    alignas(PUAppearance) static unsigned char block[sizeof(PUAppearance)];
    guPu = ::new (static_cast<void*>(block)) PUAppearance;
    takeVtable<LoggingPU>(guPu);
    guPu->type = static_cast<PUAppearanceType*>(std::calloc(1, sizeof(PUAppearanceType)));
    guPu->type->states = guPuStates;
  }
  for (int32_t k = 0; k < 4; k++) guPuStates[k].numFrames = uint32_t(numFrames[k]);
  guPu->currentFrame = frame;
  guPu->state = state;
  guPu->field08 = field08;
}
// The vehicle's appearance for the round: the PUAppearance or its own.
PROBE void probe_gu_use_pu(GroundVehicle* v, int32_t on, GVAppearance* own) {
  v->appearance = on != 0 ? static_cast<Appearance*>(guPu) : static_cast<Appearance*>(own);
}
PROBE void probe_gu_app_sync(GVAppearance* a, int32_t field08, int32_t state) {
  a->field08 = field08;
  a->state = state;
}
PROBE void* probe_gu_pu_ptr() { return guPu; }
PROBE void probe_gu_pu_get(int32_t* out) {
  out[0] = guPu->field08, out[1] = guPu->currentFrame, out[2] = guPu->state;
}

// The world past test_effects.py's: the frame and turn, the scenario's time, the hill and warp factors, the mine wait,
// drawExtents, the old projection, the sight range, the sensor shapes (each `counts[k]` frames) of a mission, the home team's number and id. After probe_gu_setup.
PROBE void probe_gu_world(const float* f, const int32_t* i, const int32_t* counts) {
  shell.frameLength = f[0];
  worldUnitsPerMeter = f[1];
  events.scenarioTime = f[2];
  gvHillSpeedFactor = f[3];
  WarpFactor = f[4];
  MineWaitTime = f[5];
  guSight = f[6];
  events.turn = i[0];
  events.gamePaused = i[1];
  drawExtents = i[2];
  useOldProject = i[3];
  events.drawTerrainGrid = i[4];
  for (int k = 0; k < 6; k++) {
    std::memcpy(guShapes[k], "1.10", 4);
    std::memcpy(guShapes[k] + 4, &counts[k], 4);
    guScenario.sensorShapes[k] = guShapes[k];
  }
  events.scenario = i[5] != 0 ? &guScenario : nullptr;
  artilleryHooks.scenarioSightRange = []() -> float { return guSight; };
}
// The turn number alone (a vehicle updated turn after turn).
PROBE void probe_gu_turn(int32_t turn) { events.turn = turn; }
// The way point markers' shape table (n bytes, none at 0), as the original's side holds it.
PROBE void probe_gu_markers(const uint8_t* data, int32_t n) {
  std::memcpy(guMarkers, data, size_t(n));
  waypointMarkers = n != 0 ? guMarkers : nullptr;
}
// The draw list, the camera's pane and the list's pool as probe_ar_setup makes them, without its home team (the
// world's own stays).
PROBE void probe_gu_setup(int32_t poolSize, int32_t maxElements, int32_t maxGroups) {
  Team* home = homeTeam;
  probe_ar_setup(poolSize, maxElements, maxGroups);
  homeTeam = home;
  static bool registered = false;
  if (!registered) {
    sprites::registerTable(guShapes, sizeof guShapes);
    sprites::registerTable(guMarkers, sizeof guMarkers);
    registered = true;
  }
}

// The hooks the vehicle's windows go through, logged: 40 the vehicle's window (x, y, w, h), 41 the pilot's.
// What createObject makes: types of the numbers an explosion (0x30), the smoke (0x1c2) and the marine (DefaultPilotId) have; the
// first two make a BigGameObject (its type the one asked), the marine none. Each is logged (53, number). A first list to put
// an explosion on.
namespace {
BigGameObject* guMade[2] = {nullptr, nullptr};  // the explosion, the smoke
ObjectQueue* guQueue = nullptr;
ObjectTypeManager* guTypes = nullptr;
}  // namespace
PROBE void probe_gu_objects() {
  if (guTypes == nullptr) {
    guTypes = ::new ObjectTypeManager;
    guQueue = ::new ObjectQueue;
    guQueue->addList(::new ObjectQueueNode(DEFAULT_LIST_ID));
    for (int32_t number : {0x30, 0x1c2, DefaultPilotId}) {
      auto* type = ::new ObjectType;
      type->objTypeNum = number;
      guTypes->add(type);
    }
  }
  objectTypeManager = guTypes, objectList = guQueue;
  objectTypeHooks.createInstance = [](ObjectType* type) -> GameObject* {
    log({53, uint64_t(uint32_t(type->objTypeNum))});
    if (type->objTypeNum != 0x30 && type->objTypeNum != 0x1c2) return nullptr;
    auto* raw = static_cast<uint8_t*>(std::calloc(1, 16 + sizeof(BigGameObject)));
    auto* made = ::new (raw + 16) BigGameObject;
    made->init();
    made->objectType = type;
    guMade[type->objTypeNum == 0x30 ? 0 : 1] = made;
    return made;
  };
}
PROBE void probe_gu_objects_end() {
  objectTypeManager = nullptr, objectList = nullptr;
  objectTypeHooks.createInstance = nullptr;
}
// The vehicle's type's explosion (an object number or -1), its damage and radius.
PROBE void probe_gu_type_set(GroundVehicleType* type, int32_t explosion, float damage, float radius) {
  type->explosionObject = explosion, type->explosionDamage = damage, type->explosionRadius = radius;
}
// The first list emptied and the objects made forgotten.
PROBE void probe_gu_made_reset() {
  guMade[0] = guMade[1] = nullptr;
  for (int32_t number : {0x30, 0x1c2}) guTypes->find(number)->extentRadius = 0;  // (an explosion's radius is set on its type)
  ObjectQueueNode* first = guQueue->head;
  first->head = first->tail = nullptr;
}
// What an object made came to: 0 the explosion, 1 the smoke: its place, its type's extent radius, its damage (5 floats),
// whether it is the first list's last. Returns the object (none: null).
PROBE void* probe_gu_made(int32_t which, float* out, int32_t* last) {
  BigGameObject* made = guMade[which];
  if (made == nullptr) return nullptr;
  out[0] = made->position.x, out[1] = made->position.y, out[2] = made->position.z;
  out[3] = made->objectType->extentRadius, out[4] = made->explDmg;
  *last = guQueue->head->tail == made ? 1 : 0;
  return made;
}
// The vehicle's smoke forgotten (the made one is not a Smoke: its next turn would treat it as one).
PROBE void probe_gu_clear_smoke(GroundVehicle* v) { v->smoke = nullptr; }
// A stand-in window's address.
// The title GroundVehicleStatusWindow's draw (variant 0) or display (1) sets, for the pilot's callsign, the vehicle's
// interface name and side given (null: none), on a window over a 4 by 4 port of the back color; the color the port was
// wiped to is out.
PROBE void probe_gu_title(Mover* m, int32_t variant, const char* callsign, const char* name, int32_t side, int32_t color,
                          char* title, int32_t* wiped) {
  auto* v = static_cast<GroundVehicle*>(m);
  UserHeap heap;
  heap.init(0x40000, "title window");
  UserHeap* const savedGui = guiHeap;
  guiHeap = &heap;
  auto* window = new GroundVehicleStatusWindow;
  window->portValue = new aPort;
  window->portValue->init(4, 4);
  window->titleBar = new aTitleBar;
  window->showing = 0;
  window->vehicle = v;
  window->backColorValue = color;
  char* const savedCallsign = v->pilot->callsign;
  char* const savedName = v->ifaceName;
  const int32_t savedSide = v->alignment;
  v->pilot->callsign = const_cast<char*>(callsign), v->ifaceName = const_cast<char*>(name), v->alignment = side;
  std::memset(window->portValue->bits(), 0, 16);
  if (variant == 0)
    window->draw();
  else
    window->display();
  std::strcpy(title, window->titleBar->title);
  *wiped = static_cast<const uint8_t*>(window->portValue->bits())[0];
  v->pilot->callsign = savedCallsign, v->ifaceName = savedName, v->alignment = savedSide;
  guiHeap = savedGui;
  heap.destroy();
}
PROBE void* probe_gu_window_address(int32_t k) { return &guWindows[k]; }
// The windows the vehicle works with: the vehicle's own, its pilot's and the screen's, each there or not.
PROBE void probe_gu_windows(Mover* m, int32_t own, int32_t pilot, int32_t screen) {
  for (int32_t k = 0; k < 3; ++k) guWindows[k].id = k;
  auto* v = static_cast<GroundVehicle*>(m);
  v->statusWindow = own != 0 ? &guWindows[0] : nullptr;
  if (v->pilot != nullptr) v->pilot->statusWindow = pilot != 0 ? &guWindows[1] : nullptr;
  events.screenWindow = screen != 0 ? &guWindows[2] : nullptr;
}
// The vehicle's own window and its pilot's after a call: 0 none, else the window's number + 1.
PROBE void probe_gu_windows_get(Mover* m, int32_t* out) {
  auto* v = static_cast<GroundVehicle*>(m);
  out[0] = v->statusWindow == nullptr ? 0 : int32_t(static_cast<LoggingWindow*>(v->statusWindow)->id) + 1;
  out[1] = v->pilot == nullptr || v->pilot->statusWindow == nullptr
               ? 0
               : int32_t(static_cast<LoggingWindow*>(v->pilot->statusWindow)->id) + 1;
}
PROBE void probe_gu_unhook() {
  events.screenWindow = nullptr;
  artilleryHooks.scenarioSightRange = nullptr;
  events.scenario = nullptr;
  waypointMarkers = nullptr;
  drawExtents = 0;
  useOldProject = 0;
  soundSystem = nullptr;
  useSound = 0;
  probe_gu_objects_end();
}
// The log since the last call, cleared: how many words it has, and the first `cap` of them.
PROBE int32_t probe_gu_log(uint64_t* out, int32_t cap) {
  const int32_t n = int32_t(guLog.size());
  for (int32_t k = 0; k < n && k < cap; ++k) out[k] = guLog[size_t(k)];
  guLog.clear();
  return n;
}

// The functions by number: 0 update, 1 onScreen, 2 render, 3 getProbeEffect (the float's bits), 4 getVitalInfo (the
// size; `out` the bytes when `bytes` is set), 6 closeStatusWindow. The screen
// position onScreen leaves is out[0..1] (bits), windowsVisible out[2].
PROBE int64_t probe_gu_call(Mover* m, int32_t fn, const int32_t* a, uint8_t* bytes, uint32_t* out) {
  auto* v = static_cast<GroundVehicle*>(m);
  int64_t r = 0;
  switch (fn) {
    case 0: r = v->update(); break;
    case 1: r = v->onScreen(); break;
    case 2: v->render(); break;
    case 3: r = bits(v->getProbeEffect()); break;
    case 4: r = v->getVitalInfo(bytes); break;
    case 6: r = v->closeStatusWindow(); break;
    default: r = -1;
  }
  out[0] = bits(v->screenPos.x), out[1] = bits(v->screenPos.y);
  out[2] = uint32_t(v->windowsVisible);
  return r;
}

// The pilot's order queue (MechWarrior::getTacOrderQueue): the count asked of 0, then of a buffer of 0x30-byte entries
// (the id, the first way point and the two packed words).
PROBE int32_t probe_gu_queue(MechWarrior* w, int32_t* count, uint32_t* out) {
  *count = w->getTacOrderQueue(nullptr);
  QueuedTacOrder queue[PILOT_QUEUE_LEN + 1] = {};
  const int32_t n = w->getTacOrderQueue(queue);
  for (int32_t k = 0; k < n; ++k) {
    out[k * 6 + 0] = uint32_t(queue[k].orderId);
    out[k * 6 + 1] = bits(queue[k].firstWayPoint.x), out[k * 6 + 2] = bits(queue[k].firstWayPoint.y);
    out[k * 6 + 3] = bits(queue[k].firstWayPoint.z);
    out[k * 6 + 4] = queue[k].packed[0], out[k * 6 + 5] = queue[k].packed[1];
  }
  return n;
}

// The draw list as probe_tr_list gives it (groups, then elements: 7 an ellipse, 8 a line, 4 a shape element with its
// place), the way point markers' place 0x20, the sensor shapes' 0x10 + k.
int32_t probe_fx_polygon(const PolygonElement* poly, uint32_t* out);  // (probe_effects.cpp)
PROBE int32_t probe_gu_list(uint32_t* out, int32_t room) {
  ElementBuffer& b = *ElementList;
  int32_t n = 0;
  out[n++] = uint32_t(b.numGroups);
  for (int32_t g = 0; g < b.numGroups && n + 3 < room; g++) {
    const ElementGroup& grp = b.groups[g];
    out[n++] = bits(grp.depth), out[n++] = uint32_t(grp.sortable), out[n++] = uint32_t(grp.count);
  }
  out[n++] = uint32_t(b.count);
  for (int32_t i = 0; i < b.count && n + 64 < room; i++) {
    if (const auto* e = dynamic_cast<const EllipseElement*>(b.elements[i])) {
      out[n++] = 7;
      out[n++] = bits(e->depth), out[n++] = bits(e->center.x), out[n++] = bits(e->center.y);
      out[n++] = bits(e->axes.x), out[n++] = bits(e->axes.y), out[n++] = uint32_t(e->color);
      continue;
    }
    if (const auto* e = dynamic_cast<const LineElement*>(b.elements[i])) {
      out[n++] = 8;
      out[n++] = bits(e->depth), out[n++] = bits(e->from.x), out[n++] = bits(e->from.y);
      out[n++] = bits(e->to.x), out[n++] = bits(e->to.y), out[n++] = uint32_t(e->color), out[n++] = uint32_t(e->drawn);
      continue;
    }
    if (const auto* poly = dynamic_cast<const PolygonElement*>(b.elements[i])) {
      n += probe_fx_polygon(poly, out + n);  // (a health bar)
      continue;
    }
    const auto* v = dynamic_cast<const VFXElement*>(b.elements[i]);
    if (v == nullptr) {
      out[n++] = 9;
      continue;
    }
    out[n++] = 4;
    shapePlace(v->shapes, out + n);
    n += 2;
    n += probe_dl_element(4, v, out + n);
  }
  return n;
}

// The vehicle's five armor plates from the original's 0x28 bytes: each one's points (as bits) and most.
PROBE void probe_gu_plates(GroundVehicle* v, const uint8_t* in) {
  auto* plates = static_cast<MoverArmorLocation*>(v->armor);
  for (int32_t k = 0; k < 5; ++k) {
    std::memcpy(&plates[k].cur, in + 8 * k, 4);
    plates[k].max = in[8 * k + 4];
  }
}

// GVAppearance's (kind 0) or PUAppearance's (1) drawBars for the vehicle: an appearance of each whose object is the
// vehicle, its screen place and box (+0x14 to +0x34) from f.
PROBE void probe_gu_bars(GroundVehicle* v, int32_t kind, const float* f) {
  alignas(GVAppearance) static unsigned char gvRoom[sizeof(GVAppearance)];
  alignas(PUAppearance) static unsigned char puRoom[sizeof(PUAppearance)];
  static GVAppearance* const gv = ::new (gvRoom) GVAppearance;  // (not the appearance heap's: none in this world)
  static PUAppearance* const pu = ::new (puRoom) PUAppearance;
  Appearance* const a = kind == 0 ? static_cast<Appearance*>(gv) : static_cast<Appearance*>(pu);
  a->object = reinterpret_cast<ObjectStandIn*>(static_cast<BaseObject*>(v));
  a->screenPos = {f[0], f[1]};
  a->upperLeftX = f[2], a->upperLeftY = f[3], a->lowerRightX = f[4], a->lowerRightY = f[5];
  if (kind == 0)
    gv->GVAppearance::drawBars();
  else
    pu->PUAppearance::drawBars();
}

// The pilot's queue block: sixteen 0x18-byte entries, set from the bytes given; its address.
PROBE void* probe_gu_queue_block(const uint8_t* data) {
  static QueuedTacOrder block[PILOT_QUEUE_LEN];
  std::memcpy(block, data, sizeof block);
  return block;
}
