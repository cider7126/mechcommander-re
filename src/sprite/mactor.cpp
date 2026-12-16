#include "sprite/mactor.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "crt/x87cmp.h"
#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Color/Color.h"
#include "Engine/cepoly.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Object/mech.h"
#include "Object/objstandin.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/canvas.h"
#include "Vfx/vfx.h"
#include "ai/move.h"
#include "crt/acos.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "sprite/sprtmgr.h"
#include "sprite/vfxshape.h"
#include "crt/x87trig.h"

const int8_t hotSpotFinderArray[28] = {0, 0, 0, 1, 2,  3,  4,  5,  6,  2,  3,  7,  8,  9,
                                       10, 11, 12, 13, 14, 15, 16, 17, 18, 11, 10, 0, 19, 19};
const int8_t mechSpeedStateArray[28] = {0, 0, 0, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1,
                                        1, 1, 2, 2, 1, 1, 2, 0, 0, 0, 0, 0, 0, 0};
const int8_t transitionArray[0x32c] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 1, 2, -1, -1, -1, -1, -1, -1, -1, -1,
    1, 2, 3, 4, -1, -1, -1, -1, -1, -1, 1, 2, 3, 4, 6, 7, -1, -1, -1, -1,
    1, 2, 10, 9, -1, -1, -1, -1, -1, -1, 1, 2, 3, 11, -1, -1, -1, -1, -1, -1,
    1, 2, 20, 2, -1, -1, -1, -1, -1, -1, 19, 15, 23, -1, -1, -1, -1, -1, -1, -1,
    18, 14, 24, -1, -1, -1, -1, -1, -1, -1, 1, 0, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 3, 4, -1, -1, -1, -1, -1, -1, -1, -1,
    3, 4, 6, 7, -1, -1, -1, -1, -1, -1, 10, 9, -1, -1, -1, -1, -1, -1, -1, -1,
    3, 11, -1, -1, -1, -1, -1, -1, -1, -1, 20, 2, -1, -1, -1, -1, -1, -1, -1, -1,
    19, 15, 23, -1, -1, -1, -1, -1, -1, -1, 18, 14, 24, -1, -1, -1, -1, -1, -1, -1,
    2, 1, 0, -1, -1, -1, -1, -1, -1, -1, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 6, 7, -1, -1, -1, -1, -1, -1, -1, -1,
    5, 10, 9, -1, -1, -1, -1, -1, -1, -1, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    20, 2, -1, -1, -1, -1, -1, -1, -1, -1, 15, 23, -1, -1, -1, -1, -1, -1, -1, -1,
    14, 24, -1, -1, -1, -1, -1, -1, -1, -1, 2, 1, 0, -1, -1, -1, -1, -1, -1, -1,
    2, -1, -1, -1, -1, -1, -1, -1, -1, -1, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 10, 9, -1, -1, -1, -1, -1, -1, -1, -1,
    11, -1, -1, -1, -1, -1, -1, -1, -1, -1, 20, 2, -1, -1, -1, -1, -1, -1, -1, -1,
    17, 15, 23, -1, -1, -1, -1, -1, -1, -1, 16, 14, 24, -1, -1, -1, -1, -1, -1, -1,
    2, 1, 0, -1, -1, -1, -1, -1, -1, -1, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    2, 3, 4, -1, -1, -1, -1, -1, -1, -1, 2, 3, 4, 6, 7, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 3, 11, -1, -1, -1, -1, -1, -1, -1, -1,
    20, 2, -1, -1, -1, -1, -1, -1, -1, -1, 3, 15, 23, -1, -1, -1, -1, -1, -1, -1,
    3, 14, 24, -1, -1, -1, -1, -1, -1, -1, 2, 1, 0, -1, -1, -1, -1, -1, -1, -1,
    2, -1, -1, -1, -1, -1, -1, -1, -1, -1, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    6, 7, -1, -1, -1, -1, -1, -1, -1, -1, 10, 9, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 20, 2, -1, -1, -1, -1, -1, -1, -1, -1,
    15, 23, -1, -1, -1, -1, -1, -1, -1, -1, 14, 24, -1, -1, -1, -1, -1, -1, -1, -1,
    1, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    3, 4, -1, -1, -1, -1, -1, -1, -1, -1, 3, 4, 6, 7, -1, -1, -1, -1, -1, -1,
    10, 9, -1, -1, -1, -1, -1, -1, -1, -1, 3, 11, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 22, 1, 0, -1, -1, -1, -1, -1, -1, -1,
    22, 2, -1, -1, -1, -1, -1, -1, -1, -1, 22, 3, 4, -1, -1, -1, -1, -1, -1, -1,
    22, 3, 4, 6, 7, -1, -1, -1, -1, -1, 22, 10, 9, -1, -1, -1, -1, -1, -1, -1,
    22, 3, 11, -1, -1, -1, -1, -1, -1, -1, 22, 20, 2, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    21, 22, 1, 0, -1, -1, -1, -1, -1, -1, 21, 22, 2, -1, -1, -1, -1, -1, -1, -1,
    21, 22, 3, 4, -1, -1, -1, -1, -1, -1, 21, 22, 3, 4, 6, 7, -1, -1, -1, -1,
    21, 22, 10, 9, -1, -1, -1, -1, -1, -1, 21, 22, 3, 11, -1, -1, -1, -1, -1, -1,
    21, 22, 20, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 0,
};
const int32_t equivalentGestureArray[9] = {0, -1, 1, -1, 2, -1, -1, 3, -1};
const float forceEightBottomArray[9] = {0.0f, 45.0f, 90.0f, 135.0f, 180.0f, 225.0f, 270.0f, 315.0f, 360.0f};
const float forceSixteenOtherArray[17] = {5.0f,   27.0f,  49.0f,  71.0f,  93.0f,  115.0f, 136.0f, 157.0f, 180.0f,
                                          201.0f, 224.0f, 245.0f, 267.0f, 289.0f, 311.0f, 333.0f, 355.0f};
int32_t singleStepMode = 1;

namespace {
// pi 0x0077c2f0
// pi/4 0x0077c2e0
constexpr double kPi = 0x1.921fb5443e88cp+1;
constexpr double kQuarterPi = 0x1.921fb5443e88cp-1;

BattleMech* realMech(ObjectStandIn* o) { return dynamic_cast<BattleMech*>(static_cast<GameObject*>(o)); }
float& torsoOf(ObjectStandIn* o) {
  BattleMech* m = realMech(o);
  return m != nullptr ? m->torsoRotation : o->torsoRotation;  // +0x8e0
}
float& rightArmOf(ObjectStandIn* o) {
  BattleMech* m = realMech(o);
  return m != nullptr ? m->rightArmRotation : o->rightArmRotation;  // +0x8e4
}
float& leftArmOf(ObjectStandIn* o) {
  BattleMech* m = realMech(o);
  return m != nullptr ? m->leftArmRotation : o->leftArmRotation;  // +0x8e8
}
// +0x37c
int32_t fallOf(ObjectStandIn* o, int32_t forward) {
  BattleMech* m = realMech(o);
  return m != nullptr ? m->handleFall(forward) : o->handleFall(forward);
}
// +0x110 getPilot, +0x964, +0xa74 (0x0063f014)
void markJump(ObjectStandIn* o, uint8_t stage) {
  if (BattleMech* m = realMech(o)) {
    MechWarrior* pilot = m->getPilot();
    if (pilot != nullptr && pilot->curTacOrder.code == 4) pilot->curTacOrder.field128 = stage;
    return;
  }
  // FIX (A): docs/fixes.md (MechActor::update).
  if (MechWarriorStandIn* pilot = o->standInPilot(); pilot != nullptr && pilot->field964 == 4) pilot->fieldA74 = stage;
}
// +0x10 getObjectType, +0x7c (0x0063f13b)
float* heightsOf(ObjectStandIn* o, int32_t index) {
  if (BattleMech* m = realMech(o)) {
    auto* type = static_cast<BattleMechType*>(m->objectType);
    // FIX (A): a table shorter than the index (the original reads past it)
    if (type->outlines == nullptr || uint32_t(index) > type->numHotSpotPackets) return nullptr;
    const uint32_t table = type->outlines[index];
    return table != 0 ? reinterpret_cast<float*>(ObjectTypeManager::objectTypeCache->at(table)) : nullptr;
  }
  float** heights = o->standInType()->hotSpotHeights;
  return heights != nullptr ? heights[index] : nullptr;
}
}

int32_t only45Pixel = 0;
int32_t mechElements = 0;
int32_t nextStep = 0;
int32_t prevStep = 0;
MechActorHooks mechActorHooks;

// MCX.EXE 2.99.7.2601 @ 0x0063faaf (MechActor::update's fall sound)
// FIX (A): docs/fixes.md (MechActorHooks): no sound system, no sample.
void mechPlaySample(uint32_t sample, GameObject* mech) {
  if (soundSystem != nullptr) soundSystem->playDigitalSample(sample, 1, mech, 0, 0);
}

PacketFile* MechActor::shadows = nullptr;
uint32_t* MechActor::shadowShapes = nullptr;
int32_t MechActor::numShadows = 0;

namespace {
uint8_t* shadowPtrs[0x80] = {};
// 1/360 0x0077c270
constexpr double kOneOver360 = 0.0027777777777777779;
bool below(double a, double b) { return !(a >= b); }
float scaleFactor(const Camera* c) { return c->cameraScale == 1 ? 0.5f : 1.0f; }
}

uint8_t* MechActor::shadowShape(int32_t i) { return (i >= 0 && i < 0x80) ? shadowPtrs[i] : nullptr; }

int32_t MechActor::held(uint32_t offset) const {
  // FIX (A): docs/fixes.md (MechActor::held).
  const uint32_t block = AppearanceType::blockOf(this);
  const int32_t slot = offset == 0x124 ? 0 : offset == 0x128 ? 1 : offset == 0x16c ? 2 : 3;
  if (block == 0) return heldWords[slot];
  int32_t word;
  std::memcpy(&word, AppearanceTypeList::appearanceHeap->at(block + offset), 4);
  return word;
}

void MechActor::setHeld(uint32_t offset, int32_t value) {
  const uint32_t block = AppearanceType::blockOf(this);
  const int32_t slot = offset == 0x124 ? 0 : offset == 0x128 ? 1 : offset == 0x16c ? 2 : 3;
  if (block == 0) {
    heldWords[slot] = value;
    return;
  }
  std::memcpy(AppearanceTypeList::appearanceHeap->at(block + offset), &value, 4);
}

const SpriteTreeGesture* MechActor::gestureRecord(int32_t g) const {
  return &type->gestures[g];
}

float MechActor::facingAngle() const {
  const frame_of_ref f = object->getFrame();
  const vector_3d& i = f.i;
  const double sum = (double(UnitX.z) * i.z + double(UnitX.y) * i.y) + double(UnitX.x) * i.x;
  float dot = float(sum);
  if (below(sum, -1.0)) dot = -1.0f;
  if (dot > 1.0) dot = 1.0f;
  float degrees = float(crt_acos(dot) * 57.2957795132);
  if (below(i.y, 0.0)) degrees = -degrees;
  return degrees;
}

void MechActor::readShadows() {
  if (shadows->getNumPackets() >= 0x80) Fatal(0xffffffff, " Too Many shadow Shapes ", nullptr);
  numShadows = shadows->getNumPackets();
  for (int32_t i = 0; i < shadows->getNumPackets(); ++i) {
    shadows->seekPacket(i);
    const int32_t size = shadows->getPacketSize();
    auto* shape = static_cast<uint8_t*>(systemHeapMalloc(uint32_t(size)));
    shadowPtrs[i] = shape;
    shadowShapes[i] = shape != nullptr && systemHeapRunning() ? systemHeap->addressOf(shape) : 0;
    if (shape == nullptr) Fatal(0xffffffff, " no RAM for shadows ", nullptr);
    shadows->readPacket(i, shape);
    sprites::registerTable(shape, size_t(size));  // FIX (A): docs/fixes.md (MechActor::readShadows).
  }
}

int32_t MechActor::init(AppearanceType* t, GameObject* obj) {
  appearanceClass = 0x70000000;
  field08 = 0;
  object = static_cast<ObjectStandIn*>(obj);
  type = static_cast<SpriteTree*>(t);
  if (t != nullptr) t->addUsers(this);
  leftArmGone = rightArmGone = field134 = 0;
  gestureSet = 0;
  paletteIndex = -1;
  destroyed = 0;
  if (shadowShapes == nullptr) {
    shadowShapes = static_cast<uint32_t*>(systemHeapMalloc(0x200));
    std::memset(shadowShapes, 0, 0x200);
    shadows = new PacketFile;
    if (shadows != nullptr) {
      FullPathFileName name;
      name.init(spritePath, "shadow", ".pak");
      if (shadows->open(name.fullName, READ, 50) == 0) {
        readShadows();
        shadows->close();
      } else {
        FullPathFileName cd;
        cd.init(CDspritePath, "shadow", ".pak");
        if (shadows->open(cd.fullName, READ, 50) != 0) {
          numShadows = 0;
        } else {
          readShadows();
          shadows->close();
        }
      }
    }
    delete shadows;
    shadows = nullptr;
  }
  for (int32_t i = 0; i < 4; ++i) {
    shapes[i] = nullptr;
    frames[i] = -1;
    field64[i] = 0;
    rates[i] = 15.0f;
    fieldB4[i] = 0;
    field94[i] = 0;
    order[i] = 0;
  }
  stepTime = 0;
  field88[0] = field88[1] = field88[2] = 0;
  field08 = 0;
  shapeLeft = shapeTop = -25.0f;
  shapeWidth = shapeHeight = 25.0f;
  jumpVelocity = 0;
  fieldC8 = 0;
  goalSet = 0;
  gesture = 0;
  goal = -1;
  state = 0;
  inTransition = 0;
  stepNow = 0;
  nextGesture = -1;
  reverse = 0;
  field15C = 3.0f;
  lastFrameHeld = 0;
  turnAfterRise = 0;
  turnAfterFall = 0;
  field150 = field14C = 0;
  field154 = -1;
  jumpHeights = nullptr;
  field1A8 = 0;
  jumping = 0;
  jumpReady = 0;
  jumpTime = 0;
  jumpGoal = {0, 0, 0};
  jumpPlays = 1;
  jumpSpeed = field11C = 0;
  airborne = 0;
  field174 = field178 = 0;
  boundsSet = 0;
  moveSpeed = 0;
  field194 = 0;
  gunUp = raisingGun = loweringGun = 0;
  return 0;
}

void MechActor::destroy() {
  type->removeUsers(this);
  appearanceTypeList->removeAppearance(type);
}

void MechActor::destroyShadows() {
  if (shadowShapes == nullptr || numShadows == 0) return;
  for (int32_t i = 0; i < numShadows; ++i) {
    if (shadowPtrs[i] != nullptr) sprites::forgetTable(shadowPtrs[i]);
    systemHeapFree(shadowPtrs[i]);
    shadowPtrs[i] = nullptr;
    shadowShapes[i] = 0;
  }
  systemHeapFree(shadowShapes);
  shadowShapes = nullptr;
}

int32_t MechActor::setGesture(uint32_t g) {
  if (gestureSet != 0) return int32_t(0xeade0004);
  gestureSet = 1;
  gesture = int32_t(g);
  state = equivalentGestureArray[g];
  return 0;
}

float MechActor::getNumFramesInGesture(uint32_t g) { return float(type->gestures[g].numFrames); }

float MechActor::getVelocityOfGesture(uint32_t g) {
  if (g < type->info->numGestures) return type->gestures[g].startVelocity;
  return -1.0f;
}

uint32_t MechActor::getHotSpotIndex(uint32_t g) { return uint32_t(int32_t(hotSpotFinderArray[g])); }

int32_t MechActor::setGestureGoal(int32_t g) {
  if (goalSet != 0) return int32_t(0xeada0005);
  if (g == state) return int32_t(0xeade0001);
  if (inTransition != 0) return int32_t(0xeade0002);
  if (g == 6) {
    if (jumpReady == 0) return int32_t(0xeada0006);
  } else if (g < 0 || g > 8) {
    return int32_t(0xeade0003);
  }
  const frame_of_ref f = object->getFrame();
  const vector_3d& i = f.i;
  const double sum = (double(UnitX.z) * i.z + double(UnitX.x) * i.x) + double(UnitX.y) * i.y;
  float dot = float(sum);
  if (below(sum, -1.0)) dot = -1.0f;
  if (dot > 1.0) dot = 1.0f;
  double degrees = crt_acos(dot) * 57.2957795132;
  if (below(i.y, 0.0)) degrees = -degrees;
  // +0x8e0
  const double facing = degrees + double(torsoOf(object));
  const SpriteTreeGesture& rec = type->gestures[g];
  if ((below(facing, 0.0) || facing >= 180.0) && (rec.symmetrical != 0 || rec.armSymmetrical != 0) && g == 8) g = 7;
  transitionStep = 0;
  if ((g + state * 9) * 10 == -1) return int32_t(0xeade0003);
  goal = g;
  goalSet = 1;
  return 0;
}

void MechActor::setCombatMode(int32_t on) {
  const SpriteTreeSpecial* sp = type->special;
  int32_t g = gesture;
  if (on == 0) {
    if (gunUp == 0) return;
    if (loweringGun == 0) {
      gunUp = 0;
      loweringGun = 1;
      gunPoseReset = 1;
    }
    g = gesture;
    if (g >= 2 && g < 0xc) return;
  } else {
    if (gunUp != 0) return;
    if (g < 2 || g > 0xb) return;
    if (sp->standToGunPose == 0 && g == 2) return;
    if (sp->walkToGunPose == 0 && g > 2 && g < 6) return;
    if (g > 8) return;
    if (sp->runToGunPose == 0 && g > 5 && g < 9) return;
    if (raisingGun == 0) {
      raisingGun = 1;
      gunPoseReset = 1;
    }
    if (g < 0xc) return;
  }
  loweringGun = gunUp = gunPoseReset = 0;
}

int32_t MechActor::setJumpParameters(const vector_3d& dest, int32_t) {
  if (jumping != 0) return int32_t(0xeada0007);
  jumpTime = 4.0f;
  jumpReady = 1;
  jumpGoal = dest;
  return 0;
}

float MechActor::getVelocityMagnitude() {
  const uint32_t g = uint32_t(gesture);
  if (g == 0x14 || g == 0xc || g == 0xd) return jumpVelocity;
  const uint32_t count = type->info->numGestures;
  double start = g < count ? double(type->gestures[g].startVelocity) : -1.0;
  const float end = g < count ? type->gestures[g].endVelocity : -1.0f;
  if (g >= 0xe && g <= 0x13) start = 0;
  if (g >= 0xe && g <= 0x13) return below(start, -1999.0) ? 0.0f : float(start);
  if (start == end || std::isnan(start) || std::isnan(end)) return below(start, -1999.0) ? 0.0f : float(start);
  if (below(start, -1999.0) || below(end, -1999.0)) return 0.0f;
  const uint32_t n = type->gestures[g].numFrames;
  const double r = 1.0 - double(uint32_t(n - uint32_t(frames[0]))) / double(int32_t(n));
  return float((double(end) - start) * r + start);
}

int32_t MechActor::setMovePath(const MovePath* path) {
  if (path == nullptr) {
    moveSpeed = 0;
    field194 = 0;
    return 0;
  }
  if (path->numSteps != 0 && path->curStep < path->numSteps) {
    moveSpeed = 5.0f;
    return 0;
  }
  moveSpeed = 0;
  return 0;
}

int32_t MechActor::checkStop() {
  if (field1A8 != 0) return 0;
  if (!(moveSpeed == 0.0f || std::isnan(moveSpeed))) return 0;
  if (gesture <= 2 || gesture >= 0xc) return 0;
  if (goal >= 7) return 0;
  return 1;
}

int32_t calcRotation(float angle, int32_t rotations) {
  double a = angle;
  if (a > 180.0) {
    a -= 360.0;
  } else if (below(a, -180.0)) {
    a += 360.0;
  }
  if (below(a, 0.0)) a += 360.0;
  int32_t r = int16_t(crt_ftol(std::floor(a * double(rotations + 1) * kOneOver360)));
  if (r >= 32) r = 31;
  return r;
}

int32_t MechActor::recalcBounds(Camera* camera) {
  if (camera == nullptr) return 0;
  const vector_2d pos = object->getScreenPos(camera->id - 1);
  const float x = pos.x;
  const float y = pos.y;
  upperLeftX = lowerRightX = x;
  upperLeftY = lowerRightY = y;
  if (boundsSet == 0) {
    for (int32_t i = 0; i < 4; ++i) {
      const uint32_t p = order[i];
      if (p >= 4) continue;
      const Shape* shape = shapes[p];
      if (shape == nullptr || shape->frameList == nullptr) continue;
      const uint8_t* fl = shape->frameList;
      int32_t frame = frames[p];
      if (frame < 0) frame = 0;
      const int32_t count = VFX_shape_count(fl);
      if (frame >= count) frame = count - 1;
      const int32_t minxy = int32_t(VFX_shape_minxy(fl, frame));
      if (!(double(minxy >> 16) >= shapeLeft)) shapeLeft = float(minxy >> 16);
      if (!(double(int16_t(minxy)) >= shapeTop)) shapeTop = float(int16_t(minxy));
      const int32_t res = int32_t(VFX_shape_resolution(fl, frame));
      if (double(res >> 16) > shapeWidth) shapeWidth = float(res >> 16);
      if (double(int16_t(res)) > shapeHeight) shapeHeight = float(int16_t(res));
    }
    boundsSet = 1;
  }
  const double s = camera->cameraScale == 1 ? 0.5 : 1.0;
  const float left = float(2.0 * s * shapeLeft + x);
  upperLeftX = left;
  const float top = float(2.0 * s * shapeTop + y);
  upperLeftY = top;
  const float right = float(s * shapeWidth + x);
  lowerRightX = right;
  const double bottom = s * shapeHeight + y;
  lowerRightY = float(bottom);
  if (!(right >= 0.0f) || !(bottom >= 0.0)) return 0;
  if (!(double(int16_t(crt_ftol(std::floor(double(camera->width))))) >= left)) return 0;
  if (!(double(int16_t(crt_ftol(std::floor(double(camera->height))))) >= top)) return 0;
  return 1;
}

void MechActor::renderJump() {
  if (jumpHeights == nullptr) return;
  const frame_of_ref f = object->getFrame();
  {
    const float s = float(crtSin(kQuarterPi));
    const float c = float(crtCos(kQuarterPi));
    vector_3d unused1, unused2;
    unused1.x = float(double(f.i.x) * c + double(f.j.x) * s);
    unused2.x = float(double(f.j.x) * c - double(f.i.x) * s);
    (void)unused1;
    (void)unused2;
  }
  if (gesture != 0x14) return;
  const double height = double(jumpHeights[frames[0]]) * 30.0f;
  if (frames[0] >= held(0x124)) {
    jumpVelocity = jumpSpeed;
    fieldE4 = field11C;
    airborne = 1;
  }
  if (frames[0] >= held(0x128) && airborne != 0) {
    jumpVelocity = fieldE4 = 0;
    airborne = 0;
  }
  const vector_3d pos = object->getPosition();
  vector_3d p;
  p.x = float(double(pos.x) + float(double(f.k.x) * height));
  p.y = float(double(pos.y) + float(double(f.k.y) * height));
  p.z = float(double(pos.z) + float(double(f.k.z) * height));
  vector_3d d;
  d.x = p.x - eye->position.x;
  d.y = p.y - eye->position.y;
  d.z = p.z - eye->position.z;
  const float scale = scaleFactor(eye);
  d.x *= scale;
  d.y *= scale;
  d.z *= scale;
  const float X = float((double(d.x) * eye->projCos + double(d.y) * eye->projCos) + eye->halfWidth);
  const float Y = float(((double(d.x) * eye->projSin + eye->halfHeight) - double(d.y) * eye->projSin) - d.z);
  screenPos.x = X;
  screenPos.y = Y;
  const double s2 = eye->cameraScale == 1 ? 0.5 : 1.0;
  upperLeftX = float(2.0 * s2 * shapeLeft + X);
  upperLeftY = float(2.0 * s2 * shapeTop + Y);
  lowerRightX = float(s2 * shapeWidth + X);
  lowerRightY = float(s2 * shapeHeight + Y);
}

void MechActor::turnFrameAround() {
  frame_of_ref f = object->getFrame();
  const float s = float(crtSin(kPi));
  const float c = float(crtCos(kPi));
  const vector_3d i = f.i;
  const vector_3d j = f.j;
  f.i.x = float(s * j.x) + float(c * i.x);
  f.i.y = float(s * j.y) + float(c * i.y);
  f.i.z = float(s * j.z) + float(c * i.z);
  f.j.x = float(c * j.x) - float(s * i.x);
  f.j.y = float(c * j.y) - float(s * i.y);
  f.j.z = float(c * j.z) - float(s * i.z);
  object->setFrame(f);
}

void MechActor::turnFrameAroundExtended() {
  frame_of_ref f = object->getFrame();
  const double s = crtSin(kPi);
  const float c = float(crtCos(kPi));
  const vector_3d i = f.i;
  const vector_3d j = f.j;
  f.i.x = float(double(c) * i.x + s * j.x);
  f.i.y = float(double(float(double(c) * i.y)) + float(s * j.y));
  f.i.z = float(double(float(double(c) * i.z)) + float(s * j.z));
  f.j.x = float(double(c) * j.x - double(float(s * i.x)));
  f.j.y = float(double(float(double(c) * j.y)) - float(s * i.y));
  f.j.z = float(double(float(double(c) * j.z)) - s * i.z);
  object->setFrame(f);
}

int32_t MechActor::render(int32_t depth) {
  ObjectStandIn* obj = object;
  screenPos = obj->getScreenPos(eye->id - 1);
  const float origX = screenPos.x;
  const float origY = screenPos.y;
  const int32_t use90 = eye->cameraScale != 1 ? 1 : 0;
  renderJump();
  const float facing = facingAngle();
  const float t = torsoOf(obj);
  const float R = rightArmOf(obj);
  const float L = leftArmOf(obj);
  const int32_t pose = gunUp != 0 ? 0x1a : (raisingGun != 0 || loweringGun != 0) ? 0x1b : gesture;
  shapes[0] = type->getGesture(gesture, 0, facing, facing, flips[0], rates[0], field08, use90);
  shapes[1] = type->getGesture(pose, 1, float(double(facing) + t), facing, flips[1], rates[1], field08, use90);
  const bool armSym = type->gestures[gesture].armSymmetrical != 0;
  const double aRaw = (double(facing) + L) + t;
  const float aF = float(aRaw);
  double aWrapped = aRaw;
  if (aWrapped > 180.0) {
    aWrapped = aWrapped - 180.0 - 180.0;
  } else if (below(aWrapped, -180.0)) {  // 0x0063e150
    aWrapped = aWrapped + 180.0 + 180.0;
  }
  if (armSym && below(aWrapped, 0.0)) {
    shapes[2] = leftArmGone != 0 ? nullptr
                                 : type->getGesture(pose, 3, aF, facing, flips[2], rates[2], field08, use90);
  } else {
    shapes[2] = leftArmGone != 0 ? nullptr
                                 : type->getGesture(pose, 2, aF, facing, flips[2], rates[2], field08, use90);
  }
  const float bF = float((double(facing) + R) + t);
  float bWrapped = bF;
  if (bF > 180.0) {
    bWrapped = float(double(bF) - 180.0 - 180.0);
  } else if (below(bF, -180.0)) {  // 0x0063e2e6
    bWrapped = float(double(bF) + 180.0 + 180.0);
  }
  if (armSym && below(bWrapped, 0.0)) {
    shapes[3] = rightArmGone != 0 ? nullptr
                                  : type->getGesture(pose, 2, bF, facing, flips[3], rates[3], field08, use90);
  } else if (rightArmGone != 0) {
    shapes[3] = nullptr;
  } else {
    shapes[3] = type->getGesture(gesture, 3, bF, facing, flips[3], rates[3], field08, use90);
    shapes[3] = type->getGesture(pose, 3, bF, facing, flips[3], rates[3], field08, use90);
  }
  if (destroyed != 0) shapes[1] = nullptr;

  ElementList->openGroup(int16_t(crt_ftol(std::floor(-double(origY)))), 1);
  {
    uint8_t* shadow = shadowShape(0);
    const int32_t rot = calcRotation(facing, 0x20);
    // FIX (A): docs/fixes.md (MechActor::render).
    if (shadow != nullptr) {
      auto* e = new VFXElement(shadow, origX, origY, rot, 0, nullptr, 0, use90PixelSprite != 0 ? 1 : 0);
      std::strcpy(e->name, use90PixelSprite != 0 ? "mshad2" : "mshad1");
      ElementList->add(e);
    }
  }
  ++mechElements;
  ElementList->openGroup(int16_t(crt_ftol(std::floor(double(depth) - screenPos.y))), 1);
  for (int32_t n = 0; n < 4; ++n) {
    const uint32_t p = order[n];
    if (shapes[p] == nullptr) continue;
    uint8_t* table = nullptr;
    if (paletteIndex != -1 && paletteIndex >= 0)
      table = gamePalette->fadeTables + ((uint32_t(paletteIndex) + uint32_t(gamePalette->numBitmapHazeLevels) * 2) << 8);
    const int32_t g = gesture;
    const bool fires = g == 4 || g == 7 || g == 9 || g == 0xb;
    firing = fires ? 1 : 0;
    const bool noPose = gunUp == 0 && raisingGun == 0 && loweringGun == 0;
    const SpriteTreeGesture& rec = type->gestures[g];
    if (fires && flips[p] != 0) {
      bool same = false;
      if (rec.armSymmetrical == 0) {
        same = frames[p] == frames[3];
      } else if (rec.symmetrical == 0) {
        same = frames[p] == frames[1];
      }
      if (same && noPose) {
        const uint32_t count = rec.numFrames;
        if (reverse == 0) {
          const int32_t f = int32_t(uint32_t(frames[p]) + (count >> 1));
          frames[p] = f;
          if (uint32_t(f) > count - 1) frames[p] = int32_t(uint32_t(f) % count);
        } else {
          const int32_t f = int32_t(uint32_t(frames[p]) - (count >> 1));
          frames[p] = f;
          if (f < 0) {
            const uint32_t rem = uint32_t(f < 0 ? -f : f) % count;
            frames[p] = int32_t(count - rem);
          }
        }
      }
    }
    firing = fires ? 1 : 0;
    if (fires && flips[p] == 0) {
      if (rec.armSymmetrical == 0) {
        if (frames[p] != frames[3] && noPose) frames[p] = frames[3];
      } else if (rec.symmetrical == 0) {
        if (frames[p] != frames[1] && noPose) frames[p] = frames[1];
      }
    }
    if (frames[p] < 0) frames[p] = 0;
    auto* e = new VFXElement(shapes[p]->frameList, screenPos.x, screenPos.y, frames[p], flips[p], table, 1, 0);
    ElementList->add(e);
    std::strcpy(e->name, "mactor");
    if (mech == nullptr) {
      std::strcpy(e->type, "unknown");
    } else {
      // FIX (A): docs/fixes.md (MechActor::render).
      char number[16];
      BattleMech* const real = dynamic_cast<BattleMech*>(mech);  // +0x10 getObjectType, +0x04
      std::snprintf(number, sizeof(number), "%i",
                    real != nullptr ? real->getObjectType()->objTypeNum
                                    : static_cast<ObjectStandIn*>(mech)->standInType()->objectTypeNum);
      std::memcpy(e->type, number, sizeof(e->type));
    }
    ++mechElements;
  }

  ObjectStandIn* o = object;
  bool attackers = true;
  switch (o->selected) {
    case -1:
    case 1:
      drawBars();
      attackers = false;
      break;
    case 2: {
      recalcBounds(eye);
      const int32_t side = o->getAlignment();
      if (side == -1) {
        drawSelectBrackets(0xfd);
      } else if (side == 0) {
        drawSelectBrackets(0xfe);
      } else if (side == 1) {
        drawSelectBrackets(o->getAlignment() == homeTeam->alignment ? 0xfc : 0xfb);
      }
      break;
    }
    case 3:
      recalcBounds(eye);
      drawSelectBrackets(0xf8);
      break;
    default:
      break;
  }
  if (attackers && object->getNumAttackers() > 0) {
    recalcBounds(eye);
    drawBars();
  }
  if (flashing != 0) {
    if (flashTime > 0.0f) {
      flashTime = float(double(flashTime) - shell.frameLength);
      drawSelectBox(0xfc);
      return 0;
    }
    flashed = 1;
  }
  return 0;
}

int32_t MechActor::update() {
  ObjectStandIn* obj = object;
  goalSet = 0;
  if (checkStop() != 0) {
    gesture = 2;
    state = 1;
    if ((obj->status & 0xff) != 4) {
      goal = -1;
      nextGesture = -1;
      inTransition = 0;
      if (obj->isDisabled() == 0) obj->status = 0;
    }
  }
  const char* table = type->transitions != nullptr ? type->transitions : reinterpret_cast<const char*>(transitionArray);
  if (goal != -1 && inTransition == 0 && nextGesture == -1) {
    inTransition = 1;
    transitionStep = 0;
    nextGesture = int8_t(table[(goal + 9 * state) * 10]);
    if (nextGesture == -1) {
      goal = -1;
      inTransition = 0;
    }
    stepNow = goal > 6 ? 1 : 0;
  }
  if (inTransition != 0 && stepNow != 0) {
    const int32_t prev = gesture;
    gesture = nextGesture;
    ++transitionStep;
    const int32_t g0 = goal;
    nextGesture = int8_t(table[(g0 + 9 * state) * 10 + transitionStep]);
    if (nextGesture == -1) {
      state = g0 == 6 ? 1 : g0;
      goal = -1;
      inTransition = 0;
      if (state == 7 || state == 8) fallOf(obj, state == 7 ? 1 : 0);
      if (obj->isDisabled() == 0) {
        if (state == 1) {
          if ((obj->status & 0xff) != 4) obj->status = 0;
        } else if (state == 0) {
          obj->status = 5;
        }
      }
    }
    const SpriteTreeGesture& rec = type->gestures[gesture];
    int32_t start;
    if (nextGesture != -1 ? int32_t(rec.reverseResult) == nextGesture : below(rec.frameRate, 0.0)) {
      start = int32_t(rec.numFrames - 1);
      reverse = 1;
    } else {
      start = 0;
      reverse = 0;
    }
    firing = 0;
    jumpHeights = nullptr;
    if (destroyed != 0 && gesture != 0x17 && gesture != 0x18) {
      inTransition = 0;
      stepNow = 0;
      goal = -1;
      gesture = (gesture & 1) != 0 ? 0x18 : 0x17;
    }
    const SpriteTreeSpecial* sp = type->special;
    auto gunReset = [this] { gunPoseReset = gunUp = raisingGun = loweringGun = 0; };
    auto armsStraight = [obj] { torsoOf(obj) = rightArmOf(obj) = leftArmOf(obj) = 0; };
    switch (gesture) {
      case 0:
      case 1:
      case 2:
        field174 = field178 = 0;
        if (turnAfterFall != 0) {
          turnFrameAround();
          turnAfterFall = 0;
          armsStraight();
        }
        break;
      case 3:
      case 5:
      case 6:
      case 8:
      case 0xa:
        field174 = field178 = 0;
        break;
      case 4:
        firing = 1;
        field174 = field178 = 0;
        if (prev == 3 && sp->sWToWalkFrame != 0xffffffff) start = int32_t(sp->sWToWalkFrame);
        break;
      case 7:
        firing = 1;
        field174 = field178 = 0;
        if (sp->specialDuaneFlag != 0 && prev == 6) start = int32_t(type->gestures[7].numFrames >> 1);
        break;
      case 9:
        field174 = field178 = 0;
        if (sp->walkToWSFrame != 0xffffffff) start = int32_t(sp->walkToWSFrame);
        break;
      case 0xb:
        firing = 0;
        field174 = field178 = 0;
        break;
      case 0xc:
      case 0xd:
      case 0x17:
      case 0x18:
        field174 = field178 = 1;
        gunReset();
        break;
      case 0x10:
      case 0x12: {
        const uint32_t frame = gesture == 0x10 ? sp->rfbWfbFrame : sp->sfbWfbFrame;
        if (frame != 0xffffffff) {
          setHeld(0x16c, 1);
          setHeld(0x170, int32_t(frame));
        }
        if (sp->reallyStupidJamieReverseFlag != 0) turnAfterFall = 1;
        armsStraight();
        field174 = field178 = 1;
        gunReset();
        break;
      }
      case 0x11:
      case 0x13: {
        const uint32_t frame = gesture == 0x11 ? sp->rffWffFrame : sp->sffWffFrame;
        if (frame != 0xffffffff) {
          setHeld(0x16c, 1);
          setHeld(0x170, int32_t(frame));
        }
        if (sp->reallyStupidJamieReverseFlag != 0) turnAfterRise = 1;
        armsStraight();
        field174 = field178 = 1;
        gunReset();
        break;
      }
      case 0xe:
      case 0xf:
        if (held(0x16c) != 0) start = held(0x170);
        if (sp->reallyStupidJamieReverseFlag != 0) turnAfterRise = 1;
        setHeld(0x16c, 0);
        field174 = field178 = 1;
        armsStraight();
        gunReset();
        break;
      case 0x14: {
        jumping = 1;
        jumpReady = 0;
        markJump(obj, 2);
        const vector_3d pos = obj->getPosition();
        jumpDirection.x = jumpGoal.x - pos.x;
        jumpDirection.y = jumpGoal.y - pos.y;
        jumpDirection.z = jumpGoal.z - pos.z;
        const double x = jumpDirection.x, y = jumpDirection.y, z = jumpDirection.z;
        jumpDistance = float(std::sqrt(x * x + y * y + z * z));
        const double length = std::sqrt(x * x + y * y + z * z);
        if (!x87Equal(length, 0.0)) {  // 0x0063f0e2: C3
          jumpDirection.x = float(jumpDirection.x / length);
          jumpDirection.y = float(jumpDirection.y / length);
          jumpDirection.z = float(jumpDirection.z / length);
        }
        const float distance = float(double(jumpDistance) * 0.3 + jumpDistance);
        jumpDistance = distance;
        jumpHeights = heightsOf(obj, hotSpotFinderArray[0x14]);
        setHeld(0x124, 0);
        setHeld(0x128, 0);
        const SpriteTreeGesture& jump = type->gestures[0x14];
        bool fell = false, rose = false;
        for (int32_t i = 0; i < int32_t(jump.numFrames); ++i) {
          // FIX (A): docs/fixes.md (MechActor::update).
          const double diff = (i == 0 || jumpHeights == nullptr) ? 0.0 : double(jumpHeights[i]) - jumpHeights[i - 1];
          if (below(diff, 0.0) && !fell) fell = true;
          if (!below(diff, 0.0) && !rose && fell) {
            rose = true;
            setHeld(0x124, i);
          }
          if (below(diff, 0.0) && rose) {
            setHeld(0x128, i);
            break;
          }
        }
        const int32_t inAir = held(0x128) - held(0x124) + 5;
        field11C = 0;
        fieldE4 = 0;
        jumpPlays = 1;
        const double speed = double(distance) / (double(inAir) / jump.frameRate) * metersPerWorldUnit;
        jumpSpeed = float(speed);
        jumpTime = float(double(distance) / speed);
        // 0x0063f249
        if (auto* mech = dynamic_cast<BattleMech*>(static_cast<GameObject*>(obj)))
          mech->createJumpFX();
        else
          obj->createJumpFX();
        field174 = field178 = 0;
        break;
      }
      case 0x15: {
        turnAfterRise = 1;
        jumpHeights = heightsOf(obj, hotSpotFinderArray[0x15]);
        field174 = field178 = 1;
        if (sp->otherJamieReverseFlag != 0 || sp->reallyStupidJamieReverseFlag != 0) turnAfterRise = 0;
        if (turnAfterRise != 0 && sp->stupidJamieReverseFlag != 0) {
          turnFrameAroundExtended();
          turnAfterRise = 0;
          armsStraight();
        }
        gunReset();
        break;
      }
      case 0x16:
        if (turnAfterRise != 0 && sp->stupidJamieReverseFlag == 0) {
          turnFrameAroundExtended();
          turnAfterRise = 0;
          armsStraight();
        }
        field174 = field178 = 1;
        gunReset();
        if (sp->reallyStupidJamieReverseFlag != 0) turnAfterFall = 1;
        break;
      default:
        break;
    }
    stepNow = 0;
    frames[0] = frames[1] = frames[2] = frames[3] = start;
  }

  if (gunPoseReset != 0) {
    if (raisingGun != 0) {
      frames[1] = frames[2] = frames[3] = 0;
      gunPoseReset = 0;
    } else if (loweringGun != 0) {
      frames[1] = frames[2] = frames[3] = int32_t(type->gestures[0x1b].numFrames - 1);
      gunPoseReset = 0;
    }
  }

  rates[0] = type->gestures[gesture].frameRate;
  if (below(rates[0], 0.0)) rates[0] = -rates[0];
  const float facing = facingAngle();
  const float t = torsoOf(obj);
  const float L = leftArmOf(obj);
  const float armR = float((double(rightArmOf(obj)) + facing) + t);
  type->setGesture(gesture, 0, facing, facing, flips[0], rates[0]);
  const int32_t pose = gunUp != 0 ? 0x1a : (raisingGun != 0 || loweringGun != 0) ? 0x1b : gesture;
  type->setGesture(pose, 1, float(double(facing) + t), facing, flips[1], rates[1]);
  if (rightArmGone == 0) type->setGesture(pose, 3, armR, facing, flips[3], rates[3]);
  if (leftArmGone == 0) type->setGesture(pose, 2, float((double(facing) + L) + t), facing, flips[2], rates[2]);

  int32_t g = gesture;
  if (g == 0x14) {
    if (frames[0] >= held(0x124)) {
      jumpVelocity = jumpSpeed;
      fieldE4 = field11C;
      airborne = 1;
    }
    if (frames[0] >= held(0x128) && airborne != 0) {
      jumpVelocity = fieldE4 = 0;
      airborne = 0;
    }
  }
  lastFrameHeld = 0;
  const bool noPose = gunUp == 0 && raisingGun == 0 && loweringGun == 0;
  if (frames[0] == -1) {
    frames[0] = 0;
    if (noPose) frames[1] = frames[2] = frames[3] = 0;
  } else if (inTransition == 0 && (g == 0x17 || g == 0x18)) {
    const int32_t last = int32_t(type->gestures[g].numFrames - 1);
    frames[0] = frames[1] = frames[2] = frames[3] = last;
    lastFrameHeld = 1;
  } else {
    int32_t steps = 0;
    if (singleStepMode != 0) {
      steps = nextStep != 0 ? 1 : prevStep != 0 ? -1 : 0;
    } else {
      const double period = 1.0 / rates[0];
      const double time = double(shell.frameLength) + stepTime;
      stepTime = float(time);
      if (!below(time, period)) {
        steps = crt_ftol(time * rates[0]);
        stepTime = float(time / steps - period);
      }
      if (frames[0] == 10 && (g == 0xe || g == 0xf)) {
        if (mechActorHooks.playSample != nullptr) mechActorHooks.playSample(0x1d, obj);
      }
    }
    for (int32_t n = 0; n < 4; ++n) {
      const uint32_t p = order[n];
      if (p != 0) {
        if (gunUp != 0 && raisingGun == 0 && loweringGun == 0) continue;
        if (raisingGun != 0) {
          frames[p] += steps;
          if (frames[p] >= int32_t(type->gestures[0x1b].numFrames)) {
            frames[1] = frames[2] = frames[3] = 0;
            raisingGun = 0;
            gunUp = 1;
          }
          continue;
        }
        if (loweringGun != 0) {
          frames[p] -= steps;
          if (frames[p] <= 0) {
            loweringGun = 0;
            frames[1] = frames[2] = frames[3] = frames[0];
            gunUp = 0;
          }
          continue;
        }
      }
      if (steps == 0) continue;
      if (gesture == 0x14 && jumpPlays == 0) continue;
      frames[p] = reverse != 0 ? frames[p] - steps : frames[p] + steps;
      const uint32_t count = type->gestures[gesture].numFrames;
      if (frames[p] >= int32_t(count)) {
        if (inTransition == 0 && field14C == 0 && field150 == 0) {
          frames[p] = int32_t(uint32_t(frames[p]) % count);
          if (gesture == 0x14) stepNow = 0;
        } else {
          stepNow = 1;
          frames[p] = int32_t(count - 1);
          if (gesture == 0x14) {
            jumping = 0;
            state = 1;
            markJump(obj, 3);
          }
        }
      }
      if (inTransition != 0) {
        const SpriteTreeSpecial* sp = type->special;
        if (gesture == 4 && nextGesture == 6) stepNow = frames[p] >= int32_t(sp->walkToWRFrame) ? 1 : 0;
        if (gesture == 4 && nextGesture == 5 && int32_t(sp->walkToWSFrame) != -1)
          stepNow = frames[p] >= int32_t(sp->walkToWSFrame) ? 1 : 0;
        if (nextGesture == 8 && gesture == 7) stepNow = frames[p] >= int32_t(sp->runToRWFrame) ? 1 : 0;
      }
      if (frames[p] < 0) {
        if (inTransition == 0) {
          const int32_t f = frames[p];
          const uint32_t rem = uint32_t(f < 0 ? -f : f) % type->gestures[gesture].numFrames;
          frames[p] = int32_t(type->gestures[gesture].numFrames - rem);
        } else {
          stepNow = 1;
          frames[p] = 0;
        }
      }
    }
  }

  order[0] = 0;
  order[1] = 2;
  order[2] = 1;
  order[3] = 3;
  if (below(armR, 0.0)) {
    order[1] = 3;
    order[3] = 2;
  }
  if (gesture == 0x15) {
    order[1] = 3;
    order[3] = 2;
  }
  if (field08 != 0 && obj->isCaptured() != 0 && flashed == 0 && flashing == 0) {
    flashing = 1;
    flashTime = 3.0f;
  }
  return 1;
}

void MechActor::drawBars() {
  const float s = eye->cameraScale == 1 ? 0.5f : 1.0f;
  const float width = float(double(s) * 38.0);
  const float height = s * 4.0f;
  const float barY = float((double(upperLeftY) - double(s) * 24.0) - height);
  const float barX = float(std::floor(double(screenPos.x) - double(width) * 0.5f));
  ObjectStandIn* obj = object;
  if (obj == nullptr) return;
  const float working = weaponEffectivenessOf(obj);
  if (below(working, 0.0f)) return;
  if (working > maxWeaponEffectivenessOf(obj)) return;  // 0x006401a2: neither C0 nor C3
  const float share = totalEffectivenessOf(obj);
  int32_t color;
  if (!below(share, 0.5)) {
    color = 0x101;
  } else {
    color = !(share > 0.2) ? 0x103 : 0x102;  // 0x6401e5: C0 or C3 (NaN too)
  }
  ElementList->openGroup(-50000, 1);
  PolyElementData data{};  // FIX (A): docs/fixes.md (MechActor::drawBars).
  data.statusBar = 1;
  data.statusBarColor = uint32_t(color);
  data.vertices[0].vx = uint32_t(int32_t(int16_t(crt_ftol(std::floor(double(barX) - 1.0)))));
  data.vertices[0].vy = uint32_t(int32_t(int16_t(crt_ftol(std::floor(double(barY) - 1.0)))));
  data.vertices[1].vx = uint32_t(int32_t(int16_t(crt_ftol(std::floor((double(barX) + width) + 1.0)))));
  data.vertices[1].vy = uint32_t(int32_t(int16_t(crt_ftol(std::floor((double(barY) + height) + 1.0)))));
  const int32_t fill = int16_t(crt_ftol(std::floor(double(share) * width)));
  data.statusBarFill = fill;
  if (double(fill) < 1.0 && share > 0.001) data.statusBarFill = 1;
  if (obj->isDisabled() != 0 || obj->isDestroyed() != 0) return;
  ElementList->add(new PolygonElement(&data, -50000));
}

void DrawBox(float left, float top, float right, float bottom) {
  ElementList->add(new LineElement({left, top}, {right, top}, 0x10, nullptr, -50000, -1));
  ElementList->add(new LineElement({right, top}, {right, bottom}, 0x10, nullptr, -50000, -1));
  ElementList->add(new LineElement({right, bottom}, {left, bottom}, 0x10, nullptr, -50000, -1));
  ElementList->add(new LineElement({left, top}, {left, bottom}, 0x10, nullptr, -50000, -1));
}

void MechActor::drawTargetDamage() {
  ObjectStandIn* self = object;
  if (self == nullptr || self->objectClass != 2) return;
  ObjectQueueNode* list = self->getAlignment() == 1 ? clanMechList : innerSphereMechList;
  const float cx = (upperLeftX + lowerRightX) * 0.5f;
  const float cy = (upperLeftY + lowerRightY) * 0.5f;
  const double dx0 = double(upperLeftX) - lowerRightX;
  const double dy0 = double(upperLeftY) - lowerRightY;
  const float radius = float(std::sqrt(dx0 * dx0 + dy0 * dy0) * 0.375f);
  // FIX (A): docs/fixes.md (MechActor::drawTargetDamage).
  if (list == nullptr) return;
  BattleMech* const me = realMech(self);
  for (auto* target = static_cast<GameObject*>(list->head); target != nullptr;
       target = static_cast<GameObject*>(target->queueNext)) {
    if (target->isDisabled() != 0) continue;
    int32_t team = 0;
    if (me != nullptr) {
      Team* const side = me->getTeam();  // +0x68
      if (side == nullptr) return;  // FIX (A): no team (0x640428 reads through 0)
      team = side->id;  // +0x04
    } else {
      team = self->getTeamWord4();
    }
    if (target->getContactType(team) != 1) continue;
    float damage = me != nullptr ? me->calcExpectedTargetDamage(target) : self->calcExpectedTargetDamage(target);  // +0x384
    if (!(damage > 0.0f)) continue;
    ElementList->openGroup(-50000, 1);
    ElementList->add(new EllipseElement({cx, cy}, {radius, radius}, 0xb, -50000));
    const vector_2d to = target->getScreenPos(0);
    const double dx = double(to.x) - screenPos.x;
    const float dy = float(double(to.y) - screenPos.y);
    const double angle = std::atan((double(to.y) - screenPos.y) / dx);
    const float c = float(std::fabs(crtCos(angle)));
    const float s = float(std::fabs(crtSin(angle)));
    const int32_t sx = dx > 0.0 ? 1 : -1;
    const float sy = dy > 0.0f ? 1.0f : -1.0f;
    const vector_2d from{float(double(sx) * c * radius + cx), float(double(sy) * s * radius + cy)};
    damage = float((double(damage) / (me != nullptr ? me->maxTargetDamage : self->field934)) * 60.0);  // +0x934
    const vector_2d end{float(double(sx) * damage * c + from.x), float(double(sy) * damage * s + from.y)};
    ElementList->add(new LineElement(from, end, 0xef, nullptr, -50000, -1));
  }
}
