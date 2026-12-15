// ExplosionType::handleCollision's damage test (docs/objects.md): the x87 sense a NaN damage takes, which the
// differential test can't see (its colliders' handleWeaponHit is GameObject's, doing nothing).
#include <cstdint>
#include <limits>

#include "Object/explode.h"
#include "Object/gameobj.h"
#include "check.h"

namespace {

struct Target : GameObject {
  int32_t hits = 0;
  int32_t handleWeaponHit(_WeaponShotInfo*, int32_t) override { return ++hits, 0; }
};

}  // namespace

TEST(explosion_collision_nan_damage_takes_the_x87_sense) {
  auto* type = ::new ExplosionType;
  type->damageChunkSize = 5.0f;
  auto* blast = ::new BigGameObject;
  blast->explDmg = std::numeric_limits<float>::quiet_NaN();
  Target target;
  target.objectClass = 0x13;
  type->handleCollision(blast, &target);
  EXPECT(target.hits == 0);  // 0x65fa52: C3, NaN "equal" to 0: no hit
  blast->explDmg = 3.0f;
  type->handleCollision(blast, &target);
  EXPECT(target.hits == 1);
}
