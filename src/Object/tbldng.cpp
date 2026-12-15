// The original's L:\mcx\Object\tbldng.cpp: buildings drawn as trees, and their type. docs/buildings.md.
#include "Object/tbldng.h"

#include <cmath>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Object/bldng.h"
#include "Object/contact.h"
#include "Object/fire.h"
#include "Object/object.h"
#include "Object/objevnt.h"
#include "Object/team.h"
#include "Object/terrobj.h"
#include "Object/tree.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/vfx.h"
#include "crt/ftol.h"
#include "gui/events.h"
#include "mission/scenario.h"
#include "Object/mover.h"
#include "network/multplyr.h"
#include "sprite/actor.h"

namespace {

int32_t multiplayer() { return inNetworkGame() ? 1 : 0; }
int32_t multiplayerServer() { return isNetworkServer() ? 1 : 0; }

void stopSound(int32_t& sound) {
  if (sound == -1) return;
  if (soundSystem != nullptr) soundSystem->stopDigitalSample(uint32_t(sound));  // FIX (A): no sound system
  sound = -1;
}

void addShadow(uint8_t* shadow, const vector_2d& screenPos, int32_t depth, uint8_t* haze) {
  if (ElementList == nullptr) return;  // FIX (A): no element list
  ElementList->openGroup(depth, 1);
  ElementList->add(new VFXElement(shadow, screenPos.x, screenPos.y, 0, 0, haze, 0, 0));
}

}


// MCX.EXE 2.99.7.2601 @ 0x006950d0 ?setTerrainPosition@TreeBuilding@@UAEXAAVvector_2d@@0@Z (TreeBuilding::setTerrainPosition)
void TreeBuilding::setTerrainPosition(const vector_2d& offset, const vector_2d& place) {
  pixelOffsetX = crt_ftol(offset.x);
  pixelOffsetY = crt_ftol(offset.y);
  vertexNumber = crt_ftol(place.x);
  blockNumber = crt_ftol(place.y);
}

// MCX.EXE 2.99.7.2601 @ 0x00695240 ?getRefitPoints@TreeBuilding@@UAEMXZ (TreeBuilding::getRefitPoints)
float TreeBuilding::getRefitPoints() {
  if (canRefit == 0) return 0.0f;
  return float(double(int32_t(static_cast<TreeBuildingType*>(objectType)->dmgLevel)) - damage);
}

// MCX.EXE 2.99.7.2601 @ 0x00695260 ?burnRefitPoints@TreeBuilding@@UAEHM@Z (TreeBuilding::burnRefitPoints)
int32_t TreeBuilding::burnRefitPoints(float points) {
  if (canRefit == 0) return 0;
  if (getRefitPoints() > points)
    damageObject(points);
  else
    damageObject(getRefitPoints());
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00695720 ?isVisible@TreeBuilding@@QAEHPAVCamera@@@Z (TreeBuilding::isVisible)
int32_t TreeBuilding::isVisible(Camera* camera) {
  if (camera == nullptr || camera->active == 0) return 0;
  int32_t visible = camera->vertexProject(blockNumber, vertexNumber, screenPos);
  if (appearance != nullptr) visible = appearance->recalcBounds(camera);
  uint8_t* shadow = static_cast<TreeBuildingType*>(objectType)->normalShadow;
  if (shadow != nullptr) {
    const vector_2d at = screenPos;
    const uint32_t minxy = VFX_shape_minxy(shadow, 0);
    const double scale = camera->cameraScale == 1 ? 0.5 : 1.0;
    const float x = float(double(int32_t(minxy) >> 16) * scale + at.x);
    const float y = float(double(int16_t(minxy)) * scale + at.y);
    const uint32_t size = VFX_shape_resolution(shadow, 0);
    const float right = float(double(int32_t(size) >> 16) * scale + x);
    const double bottom = scale * double(int16_t(size)) + y;
    if (!(right < 0.0f) && !(bottom < 0.0) &&
        !(double(int16_t(crt_ftol(std::floor(double(camera->width))))) < x) &&
        !(double(int16_t(crt_ftol(std::floor(double(camera->height))))) < y))
      visible = 1;
  }
  if (visible == 0) return 0;
  if (windowsVisible < events.turn - 2) sound = -1;
  windowsVisible = events.turn;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00695900 ?isCaptureable@TreeBuilding@@UAEHXZ (TreeBuilding::isCaptureable)
int32_t TreeBuilding::isCaptureable() {
  if (captureable == 0) return 0;
  if (!multiplayer() && isCaptured() != 0) return 0;
  return isDestroyed() == 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00695960 ?update@TreeBuilding@@UAEJXZ (TreeBuilding::update)
int32_t TreeBuilding::update() {
  if (justCreated == 0) return 1;
  justCreated = 0;
  placeOnVertex(position, blockNumber, vertexNumber, float(pixelOffsetX), double(pixelOffsetY));
  mapVertex(blockNumber, vertexNumber, tileCol, tileRow, tileX, tileY, tileElevation, " tbldg MapTile Out of Bounds ");
  if (appearance == nullptr) return 1;  // FIX (A): no appearance: the original wrote through 0
  appearance->field08 = 1;
  appearance->update();
  appearance->recalcBounds(eye);
  if (canRefit != 0) appearance->setTypeId(0, 0);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00695c40 ?setAlignment@TreeBuilding@@UAEXJ@Z (TreeBuilding::setAlignment)
void TreeBuilding::setAlignment(int32_t newAlignment) {
  BigGameObject::setAlignment(newAlignment);
  if (isDestroyed() != 0 || sensor == nullptr) return;
  if (alignment == -1)
    sensor->setTeam(clanTeam);
  else if (alignment == 1)
    sensor->setTeam(innerSphereTeam);
  else if (alignment == 0)
    sensor->setTeam(alliedTeam);
}

// MCX.EXE 2.99.7.2601 @ 0x00695cc0 ?handleEvent@TreeBuilding@@UAEJPAVObjectEvent@@@Z (TreeBuilding::handleEvent)
int32_t TreeBuilding::handleEvent(ObjectEvent* event) {
  if (event->type != 0) return 0;
  switch (event->value) {
    case 0x1c: selected = 1; break;
    case 0x1d: selected = 0; break;
    case 0x1e: field2c = 1; break;
    case 0x1f: field2c = 0; break;
    default: break;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00695d20 ?lightOnFire@TreeBuilding@@QAEXM@Z (TreeBuilding::lightOnFire)
void TreeBuilding::lightOnFire(float time) {
  const int32_t effect = int32_t(static_cast<TreeBuildingType*>(objectType)->blownEffectId);
  if (effect == -1) {
    _WeaponShotInfo shot;
    shot.init(nullptr, -1, 1.0f, 0, 0.0f);
    if (!multiplayer())
      handleWeaponHit(&shot, 0);
    else if (multiplayerServer())
      handleWeaponHit(&shot, 1);
    return;
  }
  if (fire == nullptr) makeBuildingFire(this, effect, fire, onFire, 0);
  if (Fire* f = fire != nullptr ? asFire(fire) : nullptr) {
    f->addTimeLeftToBurn(time);
    onFire = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00695e10 ?isRevealed@TreeBuilding@@UAEHXZ (TreeBuilding::isRevealed)
int32_t TreeBuilding::isRevealed() {
  return seenCorners(vertexRow(blockNumber, vertexNumber), vertexCol(blockNumber, vertexNumber)) != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00695ef0 ?render@TreeBuilding@@UAEXXZ (TreeBuilding::render)
void TreeBuilding::render() {
  if (justCreated != 0) return;
  auto* type = static_cast<TreeBuildingType*>(objectType);
  burnBuilding(this, fire, onFire, burnTime, type->timeToBurnDamage, type->burnDamagePerTime);
  if (appearance != nullptr) {
    appearance->field08 = isVisible(eye);
    if (appearance->update() == 0 && falling != 0) {
      falling = 0;
      fallen = 1;
      if (appearance->state == 1)
        appearance->setTypeId(2, 0xff);
      else if (appearance->state == 4)
        appearance->setTypeId(5, 0xff);
      appearance->update();
    }
  }
  drawBuildingBlip(this, 0);
  if (windowsVisible != events.turn) {
    stopSound(sound);
    return;
  }
  const int32_t corners = seenCorners(vertexRow(blockNumber, vertexNumber), vertexCol(blockNumber, vertexNumber));
  uint8_t* haze = cornerHaze(corners);
  if (appearance == nullptr) return;  // FIX (A): no appearance: the original wrote through 0
  appearance->table = haze;
  if (corners == 0) {
    stopSound(sound);
  } else {
    appearance->render(appearance->state != 0 ? crt_ftol(screenPos.y) : 0);
    if (appearance->state != 0) {
      if (type->destroyedShadow != nullptr) addShadow(type->destroyedShadow, screenPos, crt_ftol(screenPos.y), haze);
    } else if (type->normalShadow != nullptr) {
      addShadow(type->normalShadow, screenPos, crt_ftol(-double(screenPos.y)), haze);
    }
    if (sound == -1 && type->normalEffectId != uint32_t(-1) && soundSystem != nullptr)  // FIX (A): no sound system
      sound = soundSystem->playDigitalSample(type->normalEffectId, 0, this, 1, 0);
  }
  if (drawExtents == 0 || eye == nullptr) return;  // FIX (A): no camera
  vector_2d axes{type->extentRadius, type->extentRadius};
  if (eye->cameraScale == 1) axes = {float(axes.x * 0.5f), float(axes.y * 0.5f)};
  drawExtentEllipse(position, axes);
}

// MCX.EXE 2.99.7.2601 @ 0x00696650 ?destroy@TreeBuilding@@UAEXXZ (TreeBuilding::destroy)
void TreeBuilding::destroy() {
  delete appearance;
  appearance = nullptr;
  if (sensor != nullptr) {
    if (sensorSystemManager != nullptr) sensorSystemManager->freeSensor(sensor);  // FIX (A): no manager
    sensor = nullptr;
  }
  systemHeapFree(name);
  name = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006966b0 ?setSensorData@TreeBuilding@@UAEXPAVTeam@@MH@Z (TreeBuilding::setSensorData)
void TreeBuilding::setSensorData(Team* newTeam, float range, int32_t setTeam) {
  buildingSensorData(this, sensor, newTeam, range, setTeam);
}

// MCX.EXE 2.99.7.2601 @ 0x00696730 ?init@TreeBuilding@@UAEJPAVObjectType@@@Z (TreeBuilding::init)
int32_t TreeBuilding::init(ObjectType* type) {
  int32_t result = GameObject::init(type);
  if (result != 0) return result;
  setExists(1);
  justCreated = 1;
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return int32_t(0xdcdc0007);
  appearance = new VFXAppearance;
  if (appearance == nullptr) return int32_t(0xdcdc0008);
  if ((appType->appearanceNum & 0xff000000u) != 0x2000000u) return int32_t(0xdcdc0009);
  result = appearance->init(appType, this);
  if (result != 0) return result;
  auto* own = static_cast<TreeBuildingType*>(objectType);
  objectClass = 0x1b;
  hit = 0;
  sound = -1;
  if (own->extentRadius > 0.0f) field24 = 1;
  tonnage = own->tonnage;
  explRad = own->explosionRadius;
  explDmg = own->explosionDamage;
  maxCV = curCV = own->battleRating;
  canRefit = own->canRefit;
  mechBay = own->mechBay;
  name = buildingNameCopy(own->buildingName);
  const float range = own->sensorRange;
  const int32_t teamId = own->teamId;
  ownTeam = buildingTeam(teamId);
  if (range > -1.0f) {
    if (teamId == 0) {
      setSensorData(innerSphereTeam, range, 0);
      setAlignment(1);
    } else if (teamId == 1) {
      setSensorData(clanTeam, range, 0);
      setAlignment(-1);
    } else if (teamId == 2) {
      setSensorData(alliedTeam, range, 0);
      setAlignment(0);
    }
  }
  captureable = 0;
  refitting = nullptr;
  if (own->dmgLevel == 0) {
    field24 = 0;
    status = 2;
    hit = 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006969c0 ?createBuildingMarines@TreeBuilding@@QAEXXZ (TreeBuilding::createBuildingMarines)
// Building's (bldng.cpp), but each stands at a random direction from it (a whole number each way, up to its type's
void TreeBuilding::createBuildingMarines() {
  const int32_t wanted = static_cast<TreeBuildingType*>(objectType)->numMarines;
  if (wanted == 0) return;
  int32_t count = 0;
  MechWarrior** list = scenarioHooks.warriors ? scenarioHooks.warriors(&count) : nullptr;
  if (list == nullptr) return;
  int32_t made = 0;
  for (int32_t i = 0; MechWarrior* pilot = nextMarinePilot(i, count, list); i++) {
    FullPathFileName name;
    FitIniFile file;
    Mover* marine = makeMarine(pilot, name, file);
    if (marine == nullptr) return;
    const float r = objectType->extentRadius;
    float x = float(double(RandomNumber(crt_ftol(double(r) + double(r)))) - double(r));
    float y = float(double(RandomNumber(crt_ftol(double(r) + double(r)))) - double(r));
    float z = 0.0f;
    const double zz = double(RandomNumber(crt_ftol(double(z) + double(z)))) - double(z);
    z = float(zz);
    const double length = std::sqrt(zz * zz + double(y) * double(y) + double(x) * double(x));
    if (length != 0.0) {
      x = float(double(x) / length);
      y = float(double(y) / length);
      z = float(zz / length);
    }
    const vector_3d offset{float(double(r) * double(x) * 1.5), float(double(r) * double(y) * 1.5), z};
    marine->setPosition(vector_3d{float(double(offset.x) + double(position.x)),
                                  float(double(offset.y) + double(position.y)), float(double(z) + double(position.z))});
    marine->setLastValidPosition(position + offset);
    GameObjectMap->addObject(marine);
    finishMarine(marine, this, pilot);
    if (++made == wanted) return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00696e00 ?handleWeaponHit@TreeBuilding@@UAEJPAU_WeaponShotInfo@@H@Z (TreeBuilding::handleWeaponHit)
int32_t TreeBuilding::handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) {
  if (shot == nullptr) return 0;
  if (addMultiplayChunk != 0) sendWeaponHitChunk(this, shot, 0);
  if (isDestroyed() != 0) return 0;
  auto* type = static_cast<TreeBuildingType*>(objectType);
  const float total = float(double(getDamage()) + shot->damage);
  setDamage(total);
  hit = 1;
  if (float(int32_t(type->dmgLevel)) > total || fallen != 0 || falling != 0) return 0;  // 0x696e69
  falling = 1;
  field24 = 0;
  status = 2;
  if (isCaptured() != 0 && buildingHooks.removeSalvage != nullptr) buildingHooks.removeSalvage(this, 1);
  GameObject* attacker = shot->attacker;
  if (attacker != nullptr) {
    const int32_t cls = attacker->objectClass;
    if ((cls == 2 || cls == 3 || cls == 4 || cls == 8) && buildingHooks.triggerAlarm != nullptr)
      buildingHooks.triggerAlarm(attacker->getPilot(), 0xc, uint32_t(partId));
  }
  if (!multiplayer() && buildingHooks.createBuildingMarines != nullptr) buildingHooks.createBuildingMarines(this);
  if (type->damageEffectId != uint32_t(-1) && events.turn > 5 && soundSystem != nullptr)  // FIX (A): no sound system
    soundSystem->playDigitalSample(type->damageEffectId, 1, this, 1, 0);
  if (sensor != nullptr) sensor->disable();
  if (appearance != nullptr) appearance->setTypeId(hit != 0 ? 4 : 1, 0xff);  // FIX (A): no appearance
  if (onFire == 0) {
    if (int32_t(type->blownEffectId) != -1) makeBuildingFire(this, int32_t(type->blownEffectId), fire, onFire, 1);
  } else if (fire != nullptr) {
    if (Fire* f = asFire(fire)) f->addTimeLeftToBurn(2.0f);
  }
  objectType->createExplosion(position, explDmg, explRad);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00694f50 ?createInstance@TreeBuildingType@@UAEPAVBaseObject@@XZ (TreeBuildingType::createInstance)
GameObject* TreeBuildingType::createInstance() {
  auto* object = new (0x138) TreeBuilding;
  if (object == nullptr) return nullptr;
  object->BaseObject::init();
  object->GameObject::init();
  object->BigGameObject::init();
  object->frame = frame_of_ref{UnitX, UnitY, UnitZ};
  object->justCreated = 1;
  object->appearance = nullptr;
  object->vertexNumber = 0;
  object->field9c = 0;
  object->fieldA0 = 500000;
  object->onFire = 0;
  object->fire = nullptr;
  object->burnTime = 0.0f;
  object->falling = 0;
  object->fallen = 0;
  object->hit = 0;
  object->sound = -1;
  object->sensor = nullptr;
  object->commanderId = -1;
  object->name = nullptr;
  for (MechWarrior*& cell : object->prisoners) cell = nullptr;
  object->canRefit = 0;
  object->mechBay = 0;
  if (object->init(this) != 0) return nullptr;
  object->field08 = int32_t(NextIdNumber++);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x00695320 ?destroy@TreeBuildingType@@UAEXXZ (TreeBuildingType::destroy)
void TreeBuildingType::destroy() {
  freeTypeShape(normalShadow);
  freeTypeShape(destroyedShadow);
}

// MCX.EXE 2.99.7.2601 @ 0x00695360 ?init@TreeBuildingType@@UAEJPAVFile@@K@Z (TreeBuildingType::init)
int32_t TreeBuildingType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("TreeData")) != 0) return result;
  if ((result = fit.readIdULong("DmgLevel", dmgLevel)) != 0) return result;
  fit.readIdULong("NormalEffectId", normalEffectId);
  fit.readIdULong("BlownEffectId", blownEffectId);
  fit.readIdULong("DamageEffectId", damageEffectId);
  if (fit.readIdBoolean("CanRefit", canRefit) != 0) canRefit = 0;
  if (canRefit != 0) {
    if (fit.readIdBoolean("MechBay", mechBay) != 0) mechBay = 0;
  }
  char shadow[80];
  if (fit.readIdString("NormalShadow", shadow, 79) == 0) {
    if ((result = readTypeShape(shadow, normalShadow)) != 0) return result;
  }
  char destroyed[80];
  if (fit.readIdString("DestroyedShadow", destroyed, 79) == 0) {
    if ((result = readTypeShape(destroyed, destroyedShadow)) != 0) return result;
  }
  if (fit.readIdFloat("ExplosionRadius", explosionRadius) != 0) explosionRadius = 0.0f;
  if (fit.readIdFloat("ExplosionDamage", explosionDamage) != 0) explosionDamage = 0.0f;
  if (fit.readIdFloat("TimeToBurnDamage", timeToBurnDamage) != 0) timeToBurnDamage = 5.0f;
  if (fit.readIdFloat("BurnDamagePerTime", burnDamagePerTime) != 0) burnDamagePerTime = 1.0f;
  if (fit.readIdFloat("DamageLvlForBurn", damageLvlForBurn) != 0) damageLvlForBurn = float(dmgLevel);
  if (fit.readIdFloat("SensorRange", sensorRange) == 0) {
    if (fit.readIdLong("TeamID", teamId) != 0) teamId = -1;
  } else {
    sensorRange = -1.0f;
  }
  if (fit.readIdFloat("Tonnage", tonnage) != 0) tonnage = 20.0f;
  if (fit.readIdLong("BattleRating", battleRating) != 0) battleRating = 20;
  if (fit.readIdLong("NumMarines", numMarines) != 0) numMarines = 0;
  if (fit.readIdLong("BuildingName", buildingName) != 0) buildingName = 163;
  return ObjectType::init(&fit);
}
