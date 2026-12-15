// Artillery's compares (docs/objects.md, "Artillery and the camera drone") where the differential test doesn't reach:
// the x87 senses a NaN takes in handleCollision, render, recalcBounds and init, and the bug-fix switch's end to a NaN
// hit count (FIX (bug), docs/fixes.md), on which the original's loop never ends.
#include <cmath>
#include <cstdint>
#include <limits>
#include <new>

#include "Camera/camera.h"
#include "Engine/ceglist.h"
#include "Engine/celement.h"
#include "Lib/Heap.h"
#include "Object/artlry.h"
#include "Object/team.h"
#include "Object/gameobj.h"
#include "check.h"
#include "fixes/fixes.h"

namespace {

struct Target : GameObject {
  ArtilleryType* type = nullptr;
  int32_t hits = 0;
  int32_t source = -1;
  vector_3d at{};
  vector_3d getPosition() override { return at; }
  int32_t calcHitLocation(GameObject*, int32_t, int32_t attackSource, int32_t) override {
    source = attackSource;
    return 0;
  }
  int32_t handleWeaponHit(_WeaponShotInfo*, int32_t) override {
    // (an endless loop ended here, and counted)
    if (++hits == 50) type->nominalMajorHits = type->nominalMinorHits = 0.0f;
    return 0;
  }
  float relFacingTo(vector_3d, int32_t) override { return 0.0f; }
};

// (placement, never destroyed: their destroys reach the sprite and sensor managers a bare world hasn't)
alignas(ArtilleryType) unsigned char typeSpace[sizeof(ArtilleryType)];
alignas(Artillery) unsigned char strikeSpace[sizeof(Artillery)];
alignas(Target) unsigned char targetSpace[sizeof(Target)];

struct Strike {
  ArtilleryType* type = ::new (typeSpace) ArtilleryType;
  Artillery* strike = ::new (strikeSpace) Artillery;
  Target* target = ::new (targetSpace) Target;
  bool savedFixes = mcfix::options().bugFixes;
  Strike() {
    type->nominalDamage = 5.0f;
    type->nominalMajorRange = 10.0f;
    type->nominalMajorHits = 1.0f;
    type->nominalMinorHits = 1.0f;
    type->minArtilleryHeadRange = 5;
    strike->objectType = type;
    strike->impactDone = 1;
    strike->position = {0.0f, 0.0f, 0.0f};
    target->type = type;
    target->objectClass = 2;
  }
  ~Strike() { mcfix::options().bugFixes = savedFixes; }
};

}  // namespace

TEST(artillery_collision_nan_distance_takes_the_x87_senses) {
  Strike s;
  s.target->at = {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f};
  s.type->handleCollision(s.strike, s.target);
  // 0x64f6d5: NaN not past the major range, its hits; 0x64f740: C0, the head range below it (source 4).
  EXPECT(s.target->hits == 1);
  EXPECT(s.target->source == 4);
}

TEST(artillery_collision_nan_hits_end_with_the_fix) {
  Strike s;
  mcfix::options().bugFixes = true;
  s.type->nominalMajorHits = std::numeric_limits<float>::quiet_NaN();
  s.target->at = {1.0f, 0.0f, 0.0f};
  s.type->handleCollision(s.strike, s.target);
  EXPECT(s.target->hits == 0);
}

TEST(artillery_collision_nan_hits_loop_without_the_fix) {
  Strike s;
  mcfix::options().bugFixes = false;
  s.type->nominalMajorHits = std::numeric_limits<float>::quiet_NaN();
  s.target->at = {1.0f, 0.0f, 0.0f};
  s.type->handleCollision(s.strike, s.target);
  EXPECT(s.target->hits == 50);  // (the original's C0 test: on until the stand-in stops it)
}

namespace {

struct Shown : Artillery {
  int32_t onScreen() override { return 1; }
};
alignas(Shown) unsigned char shownSpace[sizeof(Shown)];

// render's draw: the elements it lists (0, or the shape and its time).
int32_t drawn(float impact, float sensorTime) {
  Strike s;
  static uint8_t shape[16];
  s.type->shape = shape;
  s.type->nominalSensorTime = sensorTime;
  auto* strike = ::new (shownSpace) Shown;
  strike->objectType = s.type;
  strike->justCreated = 0;
  strike->timeToImpact = impact;
  strike->alignment = 1;
  Team home;
  home.alignment = -1;
  Team* savedHome = homeTeam;
  homeTeam = &home;
  Camera camera;
  Camera* savedEye = eye;
  eye = &camera;
  EXPECT(ElementPool::init(0x100) == 0);
  ElementBuffer list;
  EXPECT(list.init(8, 4, 0) == 0);
  ElementBuffer* savedList = ElementList;
  ElementList = &list;
  strike->render();
  const int32_t count = list.count;
  ElementList = savedList, eye = savedEye, homeTeam = savedHome;
  list.free();
  return count;
}

}  // namespace

TEST(artillery_render_nan_time_takes_the_x87_senses) {
  // 0x65087e: an enemy strike's NaN time, C0 (below 4): drawn; 0x65089d: not past 0, its sensor time 1: drawn.
  EXPECT(drawn(std::numeric_limits<float>::quiet_NaN(), 1.0f) == 2);
  // 0x6508b0: C3, a NaN sensor time "equal" to 0: not drawn.
  EXPECT(drawn(-1.0f, std::numeric_limits<float>::quiet_NaN()) == 0);
}

TEST(artillery_recalc_bounds_nan_position_takes_the_x87_senses) {
  Strike s;
  Camera camera;
  camera.width = 640.0f;
  camera.height = 480.0f;
  s.strike->screenPos = {std::numeric_limits<float>::quiet_NaN(), 10.0f};
  EXPECT(s.strike->recalcBounds(&camera) == 0);  // 0x6506bc: C0, NaN below 0
}

TEST(artillery_init_nan_damage_takes_the_x87_sense) {
  Strike s;
  UserHeap sys;
  EXPECT(sys.init(0x10000, "artillery init") == 0);
  UserHeap* savedSystem = systemHeap;
  systemHeap = &sys;
  s.type->nominalDamage = std::numeric_limits<float>::quiet_NaN();
  s.type->numExplosions = 2;
  EXPECT(s.strike->init(s.type) == 0);
  EXPECT(s.strike->explosionsDone == nullptr);  // 0x650b46: C3, NaN "equal" to 0: no explosions
  systemHeap = savedSystem;
}
