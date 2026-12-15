// The collision system's compares (docs/collision.md) where the differential test doesn't reach: the x87 senses a NaN
// takes in checkCollisionAlerts (the test's stop times end it before its overlap test) and timeToImpact.
#include <cstdint>
#include <limits>
#include <new>

#include "Object/collsn.h"
#include "Object/gameobj.h"
#include "check.h"

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

struct Unit : GameObject {
  vector_3d at{}, speed{};
  float extent = 5.0f;
  vector_3d getPosition() override { return at; }
  vector_3d getVelocity() override { return speed; }
  float getExtentRadius() override { return extent; }
  int32_t getAlignment() override { return 1; }
};

alignas(Unit) unsigned char firstSpace[sizeof(Unit)];
alignas(Unit) unsigned char secondSpace[sizeof(Unit)];
alignas(CollisionSystem) unsigned char systemSpace[sizeof(CollisionSystem)];

void longStop(GameObject*, float& stopTime, float& stopDistance) { stopTime = 1.0e8f, stopDistance = 0.0f; }

}  // namespace

// A NaN ground distance goes on (0x657a27: C0, NaN below the warning distance); a NaN reach finds the pair
// overlapping (0x657d10: C0): both answer the time (1e7, standing still), not -1.
TEST(collision_compares_nan_alerts) {
  auto* system = ::new (systemSpace) CollisionSystem;
  auto* a = ::new (firstSpace) Unit;
  auto* b = ::new (secondSpace) Unit;
  a->objectClass = 2, b->objectClass = 2;
  const float savedWarning = CollisionSystem::warningDist;
  const CollisionHooks savedHooks = collisionHooks;
  CollisionSystem::warningDist = 10000.0f;
  collisionHooks.getStopInfo = longStop;
  b->at = {3.0f, 4.0f, 0.0f};
  EXPECT(system->checkCollisionAlerts(a, b, 0) == 1.0e7f);  // (near and overlapping: the control)
  b->at = {300.0f, 0.0f, 0.0f};
  EXPECT(system->checkCollisionAlerts(a, b, 0) == -1.0f);  // (beyond the warning distance)
  b->at = {kNaN, 0.0f, 0.0f};
  EXPECT(system->checkCollisionAlerts(a, b, 0) == 1.0e7f);
  b->at = {50.0f, 0.0f, 0.0f};
  EXPECT(system->checkCollisionAlerts(a, b, 0) == -1.0f);  // (within warning, not overlapping)
  b->extent = kNaN;
  EXPECT(system->checkCollisionAlerts(a, b, 0) == 1.0e7f);
  CollisionSystem::warningDist = savedWarning;
  collisionHooks = savedHooks;
}

// Two objects a NaN apart are touching (0x658019: C0): 0, not -1.
TEST(collision_compares_nan_time_to_impact) {
  auto* system = ::new (systemSpace) CollisionSystem;
  auto* a = ::new (firstSpace) Unit;
  auto* b = ::new (secondSpace) Unit;
  b->at = {300.0f, 0.0f, 0.0f};
  EXPECT(system->timeToImpact(a, b) == -1.0f);  // (apart and still: the control)
  b->at = {kNaN, 0.0f, 0.0f};
  EXPECT(system->timeToImpact(a, b) == 0.0f);
}
