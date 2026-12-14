// MC1-342, MC1-343: hooks left empty in the game (MC1-332's hook audit) now default to what the original does at their
// addresses. Each test shows the default reads what the original reads; the logic around each call has its
// differential (probe_move, probe_mover, probe_artlry, probe_gvupdate, probe_objque) with the same stand-ins.
#include <cstdint>
#include <cstring>
#include <new>

#include "Camera/camera.h"
#include "Object/artlry.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Lib/Heap.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/warrior.h"
#include "Terrain/terrmap.h"
#include "ai/move.h"
#include "check.h"
#include "gui/aobject.h"
#include "gui/events.h"
#include "iface/iface.h"
#include "mission/scenario.h"

namespace {
// Objects built in place and never destroyed: aObject's destructor walks a window the tests don't make.
template <typename T>
struct Raw {
  alignas(T) unsigned char bytes[sizeof(T)] = {};
  T* get() { return reinterpret_cast<T*>(bytes); }
};

GroundVehicle* newVehicle() { return ::new GroundVehicle; }
void deleteVehicle(GroundVehicle* g) {
  Mover::numMovers = 1;
  g->~GroundVehicle();
  ::operator delete(static_cast<void*>(g));
}
}  // namespace

// 0x006bb1f8: getOverlayWeight takes the weight class from the mover's own getOverlayWeightClass (vtable +0x204).
TEST(hook_overlay_weight_class_is_the_movers_own) {
  EXPECT(MoveHooks{}.overlayWeightClass == moverOverlayWeightClass);
  GroundVehicle* g = newVehicle();
  g->overlayWeightClass = 0;
  EXPECT(MoveHooks{}.overlayWeightClass(g) == 0);
  g->overlayWeightClass = 3;
  EXPECT(MoveHooks{}.overlayWeightClass(g) == 3);
  deleteVehicle(g);
}

// 0x006c1738: a moving vehicle that sweeps mines (+0x8d0) skips the mine costs in MoveMap::setUp.
TEST(hook_vehicle_skips_mines_when_it_sweeps_them) {
  EXPECT(MoveHooks{}.vehicleSkipsMines == groundVehicleSkipsMines);
  GroundVehicle* g = newVehicle();
  g->mineSweeper = 0;
  EXPECT(MoveHooks{}.vehicleSkipsMines(g) == 0);
  g->mineSweeper = 1;
  EXPECT(MoveHooks{}.vehicleSkipsMines(g) != 0);
  deleteVehicle(g);
}

// 0x006c1b20: a moving vehicle laying mines (+0x8d8) whose pilot's order has +0xa3c (curTacOrder +0xf0) at 1 seeks
// the cells' middles; laying with another order, or not laying, doesn't.
TEST(hook_vehicle_seeks_middles_while_laying_mines) {
  EXPECT(MoveHooks{}.vehicleSeeksMiddles == groundVehicleSeeksMiddles);
  GroundVehicle* g = newVehicle();
  Raw<MechWarrior> pilot;
  g->pilot = pilot.get();
  g->layingMines = 1;
  pilot.get()->curTacOrder.fieldf0 = 1;
  EXPECT(MoveHooks{}.vehicleSeeksMiddles(g) == 1);
  pilot.get()->curTacOrder.fieldf0 = 2;
  EXPECT(MoveHooks{}.vehicleSeeksMiddles(g) == 0);
  pilot.get()->curTacOrder.fieldf0 = 1;
  g->layingMines = 0;
  EXPECT(MoveHooks{}.vehicleSeeksMiddles(g) == 0);
  g->layingMines = 1;
  g->pilot = nullptr;
  EXPECT(MoveHooks{}.vehicleSeeksMiddles(g) == 0);
  deleteVehicle(g);
}

// 0x0066e23f: GroundVehicle::update and Artillery::update add scenario's +0x278 to their sight.
TEST(hook_sight_range_is_the_scenarios) {
  EXPECT(ArtilleryHooks{}.scenarioSightRange == scenarioDroneSightRange);
  Scenario* const saved = events.scenario;
  Raw<Scenario> scenario;
  scenario.get()->sightRange = 448.0f;
  events.scenario = scenario.get();
  EXPECT(ArtilleryHooks{}.scenarioSightRange() == 448.0f);
  events.scenario = nullptr;
  EXPECT(ArtilleryHooks{}.scenarioSightRange() == 0.0f);
  events.scenario = saved;
}

namespace {
int drawn = 0;
struct CountedButton : ArtilleryButton {
  void draw() override { ++drawn; }
};
}  // namespace

// 0x0064df00: CallArtillery for the home commander redraws theInterface's tactical map's four strike buttons.
TEST(hook_strike_buttons_redrawn_after_a_call) {
  EXPECT(ArtilleryHooks{}.refreshStrikeButtons == interfaceRefreshStrikeButtons);
  InterfaceObject* const saved = events.theInterface;
  Raw<InterfaceObject> face;
  Raw<TacticalMap> map;
  Raw<CountedButton> buttons[4];
  for (int32_t i = 0; i < 4; ++i) map.get()->artilleryButtons[i] = ::new (buttons[i].bytes) CountedButton;
  face.get()->tacMap = map.get();
  events.theInterface = face.get();
  drawn = 0;
  ArtilleryHooks{}.refreshStrikeButtons();
  EXPECT(drawn == 4);
  face.get()->tacMap = nullptr;
  ArtilleryHooks{}.refreshStrikeButtons();
  events.theInterface = nullptr;
  ArtilleryHooks{}.refreshStrikeButtons();
  EXPECT(drawn == 4);
  events.theInterface = saved;
}

namespace {
struct CameraWindow : aObject {
  Camera* camera = nullptr;
  Camera* GetCamera() override { return camera; }
};
}  // namespace

// 0x0068ed00: findObjectFromEvent bounds each object with the event window's camera (its vtable +0x100).
TEST(hook_event_camera_is_the_windows) {
  EXPECT(ObjectQueueHooks{}.eventCamera == eventWindowCamera);
  Raw<CameraWindow> storage;
  CameraWindow* const window = ::new (storage.bytes) CameraWindow;
  Raw<Camera> camera;
  window->camera = camera.get();
  EXPECT(ObjectQueueHooks{}.eventCamera(window) == camera.get());
  window->camera = nullptr;
  EXPECT(ObjectQueueHooks{}.eventCamera(window) == nullptr);
}

// MC1-343. 0x0068f4b0: a type with no createInstance of its own makes a BaseObject (0x14 bytes from objectCache),
// init'd with the type, given the next id.
TEST(hook_base_type_makes_a_base_object) {
  EXPECT(ObjectTypeHooks{}.createInstance == objectTypeCreateBaseObject);
  UserHeap* const saved = objectCache;
  UserHeap cache;
  EXPECT(cache.init(0x1000, "base objects") == 0);
  objectCache = &cache;
  Raw<ObjectType> type;
  const uint32_t id = NextIdNumber;
  auto* object = reinterpret_cast<BaseObject*>(ObjectTypeHooks{}.createInstance(type.get()));
  EXPECT(object != nullptr);
  EXPECT(object->field08 == int32_t(id) && NextIdNumber == id + 1);
  EXPECT(object->objectClass == 0 && object->partId == -1 && object->queueNext == nullptr);
  objectCache->free(object);
  objectCache = saved;
}
