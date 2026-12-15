// The buildings' compares (docs/objects.md) where the differential test doesn't reach: the x87 sense a NaN takes in
// BuildingType::handleCollision (the test's colliders are buildings, a class it passes by).
#include <cstdint>
#include <limits>
#include <new>

#include "Object/bldng.h"
#include "Object/gameobj.h"
#include "check.h"
#include "gui/events.h"

namespace {

struct Unit : GameObject {
  float freeTime = 0.0f;
  int32_t hits = 0;
  float getCollisionFreeTime() override { return freeTime; }
  int32_t handleWeaponHit(_WeaponShotInfo*, int32_t) override { return ++hits, 0; }
};

alignas(Unit) unsigned char collideeSpace[sizeof(Unit)];
alignas(Unit) unsigned char colliderSpace[sizeof(Unit)];
alignas(BuildingType) unsigned char typeSpace[sizeof(BuildingType)];

}  // namespace

// A unit whose collision-free time is NaN: no hit (0x651fd9: C0, NaN below the scenario time); one whose time is
// past: a hit.
TEST(building_compares_nan_collision_free_time) {
  auto* type = ::new (typeSpace) BuildingType;
  auto* building = ::new (collideeSpace) Unit;
  auto* unit = ::new (colliderSpace) Unit;
  unit->objectClass = 2;
  const float savedTime = events.scenarioTime;
  events.scenarioTime = 10.0f;
  unit->freeTime = std::numeric_limits<float>::quiet_NaN();
  EXPECT(type->handleCollision(building, unit) == 1);
  EXPECT(building->hits == 0);
  unit->freeTime = 20.0f;
  EXPECT(type->handleCollision(building, unit) == 1);
  EXPECT(building->hits == 1);
  events.scenarioTime = savedTime;
}
