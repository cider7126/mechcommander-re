// The trains' compares (docs/trains.md) where the differential test doesn't reach: the x87 senses a NaN takes in
// AddCar, RecalcInfo, Update and TrainCarType::handleCollision.
#include <cmath>
#include <cstdint>
#include <limits>
#include <new>
#include <vector>

#include "Lib/Heap.h"
#include "Object/gameobj.h"
#include "Object/train.h"
#include "check.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

// The heaps and no map: each function returns before what reads one.
struct World {
  UserHeap cache, sys;
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;
  ScenarioMap* savedMap = GameMap;
  float frame = shell.frameLength;
  TrainCarType type;
  std::vector<TrainCar*> cars;

  World() {
    EXPECT(cache.init(0x40000, "train compares objects") == 0);
    EXPECT(sys.init(0x40000, "train compares system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    GameMap = nullptr;
    shell.frameLength = 0.05f;
    type.acceleration = 2, type.deceleration = 3, type.topSpeed = 20, type.damage = 40, type.tonnageClass = 30;
  }
  ~World() {
    for (TrainCar* c : cars) delete c;
    objectCache = savedCache, systemHeap = savedSystem, GameMap = savedMap;
    shell.frameLength = frame;
    cache.destroy();
    sys.destroy();
  }
  TrainCar* car(float x, float y) {
    auto* c = new (0xd4u) TrainCar;
    c->objectType = &type;
    c->position = {x, y, 0.0f};
    c->setTonnage(type.tonnageClass);
    c->damage = float(type.damage);
    cars.push_back(c);
    return c;
  }
};

}  // namespace

// A head car with a NaN heading: the next car goes on the x side (0x699e23: C0) and behind it (0x699e32: 0x41).
TEST(train_compares_add_car_nan_heading) {
  World world;
  auto* train = new Train;
  TrainCar* a = world.car(100.0f, 200.0f);
  a->frame = {{kNaN, kNaN, kNaN}, {kNaN, kNaN, kNaN}, {kNaN, kNaN, kNaN}};
  EXPECT(train->AddCar(a) == 1);
  TrainCar* b = world.car(0.0f, 0.0f);
  EXPECT(train->AddCar(b) == 2);
  EXPECT(b->position.x == 100.0f - carOffset && b->position.y == 200.0f);
  train->RemoveCar(b, 0);
  train->RemoveCar(a, 0);
  delete train;
}

// A NaN target speed: RecalcInfo clamps it (0x69a062: C0) to the backward top speed (0x69a06e: 0x41); Update slows
// a train going forward (0x69934f: C0) and takes the NaN going backward (0x69937f: C0).
TEST(train_compares_nan_target_speed) {
  World world;
  auto* train = new Train;
  train->targetSpeed = kNaN;
  train->RecalcInfo();
  EXPECT(train->targetSpeed == -9999999.0f);
  TrainCar* a = world.car(0.0f, 0.0f);
  EXPECT(train->AddCar(a) == 1);
  train->accel = 2.0f, train->decel = 3.0f, train->maxSpeed = 20.0f;
  train->speed = 5.0f, train->targetSpeed = kNaN;
  train->Update();
  EXPECT(train->speed == float(5.0f - 0.05 * 3.0));
  train->speed = -1.0f, train->targetSpeed = kNaN;
  train->Update();
  EXPECT(std::isnan(train->speed));
  train->RemoveCar(a, 0);
  delete train;
}

// A collider of NaN tonnage doesn't stop the train (0x69a5c8: C0).
TEST(train_compares_nan_tonnage_collider) {
  World world;
  auto* train = new Train;
  TrainCar* a = world.car(0.0f, 0.0f);
  EXPECT(train->AddCar(a) == 1);
  TrainCar* other = world.car(0.0f, 0.0f);
  other->setTonnage(kNaN);
  other->objectClass = 0;
  train->speed = 7.0f;
  world.type.handleCollision(a, other);
  EXPECT(train->speed == 7.0f);
  other->setTonnage(20.0f);
  world.type.handleCollision(a, other);
  EXPECT(train->speed == 0.0f);
  train->RemoveCar(a, 0);
  delete train;
}
