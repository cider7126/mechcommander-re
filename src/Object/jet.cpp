// The original's L:\mcx\Object\jet.cpp (the type). docs/objects.md.
#include "Object/jet.h"

#include <cmath>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Lib/Inifile.h"
#include "Object/mech.h"
#include "Object/object.h"
#include "Object/smoke.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "crt/acos.h"
#include "crt/x87cmp.h"
#include "gui/events.h"
#include "sprite/armactor.h"
#include "sprite/mactor.h"

// MCX.EXE 2.99.7.2601 @ 0x00672860 ?createInstance@JetType@@UAEPAVBaseObject@@XZ (JetType::createInstance)
GameObject* JetType::createInstance() {
  auto* jet = new (0xa8) Jet;
  if (jet == nullptr) return nullptr;
  jet->BaseObject::init();
  jet->GameObject::init();
  jet->BigGameObject::init();
  jet->owner = nullptr;
  jet->jetIndex = 0;
  jet->justCreated = 1;
  jet->appearance = nullptr;
  jet->smoke = nullptr;
  jet->light = nullptr;
  jet->depth = 0;
  if (jet->init(this) != 0) return nullptr;
  jet->field08 = int32_t(NextIdNumber++);
  return jet;
}

// MCX.EXE 2.99.7.2601 @ 0x00672990 ?init@JetType@@UAEJPAVFile@@K@Z (JetType::init)
int32_t JetType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if (fit.seekBlock("JetData") == 0) {
    if ((result = fit.readIdULong("SoundEffectId", soundEffectId)) != 0) return result;
    if ((result = fit.readIdULong("SmokeObjectId", smokeObjectId)) != 0) return result;
  }
  return ObjectType::init(&fit);
}

// MCX.EXE 2.99.7.2601 @ 0x00672e30 ?init@Jet@@UAEJPAVObjectType@@@Z (Jet::init)
int32_t Jet::init(ObjectType* type) {
  int32_t result = GameObject::init(type);
  if (result != 0) return result;
  justCreated = 1;
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return int32_t(0xdcdc005e);
  if ((appType->appearanceNum & 0xff000000u) != 0x6000000u) return int32_t(0xdcdc0050);
  appearance = new ArmAppearance;
  if (appearance == nullptr) return int32_t(0xdcdc005f);
  result = appearance->init(appType, this);
  if (result != 0) return result;
  auto* own = static_cast<JetType*>(objectType);
  if (own->smokeObjectId != uint32_t(-1)) smoke = static_cast<Smoke*>(createObject(int32_t(own->smokeObjectId)));
  if (own->field38 != -1) light = createObject(own->field38);
  objectClass = 0x19;
  falling = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00672de0 ?destroy@Jet@@UAEXXZ (Jet::destroy)
void Jet::destroy() {
  delete appearance;
  appearance = nullptr;
  delete smoke;
  smoke = nullptr;
  delete light;
  light = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00672a70 ?isVisible@Jet@@QAEHXZ (Jet::isVisible)
int32_t Jet::isVisible() {
  Camera* camera = projectOnScreen(this);
  if (camera == nullptr || appearance == nullptr || appearance->recalcBounds(camera) == 0) return 0;
  windowsVisible = events.turn;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00672b20 ?update@Jet@@UAEJXZ (Jet::update)
// FIX (A): docs/fixes.md (Jet): no owner after its first update, no sound system, no terrain: the original reads through 0.
int32_t Jet::update() {
  auto* mech = static_cast<BattleMech*>(owner);
  if (justCreated != 0) {
    justCreated = 0;
    field24 = 0;
    if (mech != nullptr) position = mech->getJumpPosition(jetIndex);
    lastHeight = position.z;
    const uint32_t sound = static_cast<JetType*>(objectType)->soundEffectId;
    if (sound != uint32_t(-1) && soundSystem != nullptr) soundSystem->playDigitalSample(sound, 1, this, 0, 0);
  }
  if (mech == nullptr) return 1;
  position = mech->getJumpPosition(jetIndex);
  auto* actor = static_cast<MechActor*>(mech->appearance);
  if (actor != nullptr && actor->airborne != 0 && lastHeight > position.z) falling = 1;
  lastHeight = position.z;
  const vector_3d velocity = mech->getVelocity();
  appearance->field08 = isVisible();
  appearance->update();
  const frame_of_ref frame = mech->getFrame();
  const float facing = float((double(UnitX.z) * double(frame.i.z) + double(UnitX.y) * double(frame.i.y)) +
                             double(UnitX.x) * double(frame.i.x));
  double angle = frame.myAcos(facing) * 57.2957795132;
  if (x87Below(frame.i.y, 0.0)) angle = -angle;
  depth = std::fabs(angle) > 90.0 ? -150 : 150;
  if (smoke != nullptr) {
    smoke->setOwnerPosition(position);
    smoke->setOwnerVelocity(velocity);
    if (falling != 0) smoke->stopSmoking();
    smoke->update();
  }
  if (light != nullptr) {
    vector_3d at = position;
    if (land != nullptr) at.z = land->getTerrainElevation(position);
    light->setPosition(at);
    light->update();
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00672d80 ?render@Jet@@UAEXXZ (Jet::render)
void Jet::render() {
  if (justCreated != 0) return;
  if (falling == 0) appearance->render(depth);
  if (smoke != nullptr) {
    smoke->depth = depth;
    smoke->render();
  }
  if (light != nullptr) light->render();
}
