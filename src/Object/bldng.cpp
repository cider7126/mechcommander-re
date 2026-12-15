// The original's L:\mcx\Object\bldng.cpp: buildings and their type. docs/buildings.md.
#include "Object/bldng.h"

#include <cmath>
#include <cstring>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Color/Color.h"
#include "Engine/bitflag.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "crt/x87cmp.h"
#include "Object/bridge.h"
#include "Object/collsn.h"
#include "Object/contact.h"
#include "Object/fire.h"
#include "Object/gate.h"
#include "Object/object.h"
#include "Object/objevnt.h"
#include "Object/tbldng.h"
#include "Object/team.h"
#include "Object/terrobj.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/vfx.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/warrior.h"
#include "network/multplyr.h"
#include "sprite/bactor.h"
#include "sprite/lactor.h"

BuildingHooks buildingHooks;

namespace {

int32_t multiplayer() { return inNetworkGame() ? 1 : 0; }
int32_t multiplayerServer() { return isNetworkServer() ? 1 : 0; }

void stopSound(int32_t& sound) {
  if (sound == -1) return;
  if (soundSystem != nullptr) soundSystem->stopDigitalSample(uint32_t(sound));  // FIX (A): no sound system
  sound = -1;
}
void startSound(int32_t& sound, uint32_t effect, GameObject* object) {
  if (sound != -1 || effect == uint32_t(-1)) return;
  if (soundSystem == nullptr) return;  // FIX (A): no sound system: the original called through 0
  sound = soundSystem->playDigitalSample(effect, 0, object, 1, 0);
}

}


void makeBuildingFire(BigGameObject* building, int32_t typeNum, GameObject*& fire, int32_t& onFire,
                      int32_t destroyed) {
  GameObject* made = createObject(typeNum);
  if (made == nullptr) return;
  made->setPosition(building->position);
  if (made->objectClass == 6) {
    fire = made;
    made->setPotentialContact(3);
    if (Fire* f = asFire(made)) f->owner = building;
    made->setTonnage(40.0f);
    if (destroyed != 0) {
      made->update();
      onFire = 1;
    }
  } else if (destroyed != 0) {
    addToFirstList(made);
  } else {
    destroyObject(made);
  }
}

void buildingSensorData(BigGameObject* building, SensorSystem*& sensor, Team* team, float range, int32_t setTeam) {
  if (!(range > -1.0f)) return;
  if (sensor == nullptr) {
    // FIX (A): no manager (only in tests): none made, as when none is left.
    sensor = sensorSystemManager != nullptr ? sensorSystemManager->newSensor() : nullptr;
    if (sensor == nullptr) {
      Fatal(0, " No RAM for Sensor System ");
      return;  // FIX (A): Fatal returned (a test's): the original went on through 0
    }
  }
  sensor->owner = building;
  if (setTeam != 0) sensor->setTeam(team);
  sensor->setRange(range);
}

char* buildingNameCopy(int32_t textId) {
  char text[256];
  cLoadString(nullptr, uint32_t(textId), text, 0xfe);
  const size_t size = std::strlen(text) + 1;
  char* copy = static_cast<char*>(systemHeapMalloc(uint32_t(size)));
  if (copy != nullptr) std::memcpy(copy, text, size);  // FIX (A): systemHeap full: the original wrote to 0
  return copy;
}

Team* buildingTeam(int32_t teamId) {
  if (teamId >= 0 && teamId < 3) return TeamTable[teamId];
  switch (teamId) {
    case -1: return homeTeam;
    case -2: return innerSphereTeam;
    case -3: return alliedTeam;
    case -4: return clanTeam;
    default: return nullptr;  // FIX (A): past those, ContactSortList and other globals (no team): none
  }
}

int32_t vertexRow(int32_t block, int32_t vertex) {
  const int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  if (vbs == 0 || bms == 0) return 0;  // FIX (A): no terrain: the original divided by 0
  return (block / bms) * vbs + vertex / vbs;
}

int32_t vertexCol(int32_t block, int32_t vertex) {
  const int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  if (vbs == 0 || bms == 0) return 0;  // FIX (A): no terrain
  return (block % bms) * vbs + vertex % vbs;
}

void burnBuilding(BigGameObject* building, GameObject* fire, int32_t& onFire, float& burnTime, float timeToBurn,
                  float damagePerTime) {
  if (fire == nullptr) {
    onFire = 0;
    return;
  }
  const double time = double(shell.frameLength) + burnTime;
  burnTime = float(time);
  if (!(time > timeToBurn)) return;
  burnTime = 0.0f;
  _WeaponShotInfo shot;
  shot.init(nullptr, -1, damagePerTime, 0, 0.0f);
  if (!multiplayer())
    building->handleWeaponHit(&shot, 0);
  else if (multiplayerServer())
    building->handleWeaponHit(&shot, 1);
}

void drawBuildingBlip(BigGameObject* building, int32_t named) {
  if (homeTeam == nullptr || building->getContactType(homeTeam->id) != 2) return;  // FIX (A): no home team
  if (events.scenario == nullptr || ElementList == nullptr) return;  // FIX (A): no mission or element list
  uint8_t* shape;
  const char* blip;
  if (building->getTonnage() > 50.0f) {
    shape = events.scenario->sensorShapes[0], blip = "blip1";
  } else if (building->getTonnage() > 35.0f) {
    shape = events.scenario->sensorShapes[2], blip = "blip2";
  } else {
    shape = events.scenario->sensorShapes[4], blip = "blip3";
  }
  if (shape == nullptr) return;
  if (building->field78 > VFX_shape_count(shape)) {
    if (soundSystem != nullptr && useSound != 0) soundSystem->playDigitalSample(0x14, 1, building, 0, 1);
    building->field78 = 0;
  }
  ElementList->openGroup(-100000, 1);
  auto* element = new VFXElement(shape, building->screenPos.x, building->screenPos.y, building->field78, 0, nullptr,
                                 0, 0);
  if (named != 0) std::strcpy(element->name, blip);
  ElementList->add(element);
  const double time = double(shell.frameLength) + building->field7c;
  building->field7c = float(time);
  if (time > 0.067) {
    building->field78 = crt_ftol(time * 14.925373134328357 + building->field78 + 0.5);
    building->field7c = 0.0f;
  }
}


// MCX.EXE 2.99.7.2601 @ 0x00651b90 ?setTerrainPosition@Building@@UAEXAAVvector_2d@@0@Z (Building::setTerrainPosition)
void Building::setTerrainPosition(const vector_2d& offset, const vector_2d& place) {
  pixelOffsetX = crt_ftol(offset.x);
  pixelOffsetY = crt_ftol(offset.y);
  if (tile != 10) {
    auto* type = static_cast<BuildingType*>(objectType);
    if (type->basePixelOffsetX != 0) pixelOffsetX = type->basePixelOffsetX;
    if (type->basePixelOffsetY != 0) pixelOffsetY = type->basePixelOffsetY;
  }
  vertexNumber = crt_ftol(place.x);
  blockNumber = crt_ftol(place.y);
}

// MCX.EXE 2.99.7.2601 @ 0x00652020 ?isVisible@Building@@QAEHPAVCamera@@@Z (Building::isVisible)
int32_t Building::isVisible(Camera* camera) {
  if (camera == nullptr || camera->active == 0) return 0;
  int32_t visible = camera->vertexProject(blockNumber, vertexNumber, screenPos);
  if (appearance != nullptr) visible = appearance->recalcBounds(camera);
  if (visible == 0) return 0;
  if (windowsVisible < events.turn - 2) sound = -1;
  windowsVisible = events.turn;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006520a0 ?update@Building@@UAEJXZ (Building::update)
int32_t Building::update() {
  if (justCreated == 0) return 1;
  justCreated = 0;
  auto* type = static_cast<BuildingType*>(objectType);
  const float px = type->collisionOffsetX != 0 ? float(type->collisionOffsetX) : float(pixelOffsetX);
  const double py = type->collisionOffsetY != 0 ? double(float(type->collisionOffsetY)) : double(pixelOffsetY);
  placeOnVertex(position, blockNumber, vertexNumber, px, py);
  mapVertex(blockNumber, vertexNumber, tileCol, tileRow, tileX, tileY, tileElevation, " bldng MapTile Out of Bounds ");
  if (!(type->extentRadius >= 0.0f) && appearance != nullptr) {  // FIX (A): no appearance
    appearance->field08 = 1;
    appearance->update();
    appearance->calcCollideBounds();
    const double dx = double(appearance->upperLeftX) - appearance->lowerRightX;
    const double dy = double(appearance->upperLeftY) - appearance->lowerRightY;
    const float extent = float(std::sqrt(dx * dx + dy * dy) / worldUnitsPerMeter * 1.25);
    if (!(double(CollisionSystem::gridRadius) >= extent))
      Fatal(uint32_t(crt_ftol(std::floor(double(extent)))), " Object extent radius TOO large ");
    type->extentRadius = extent;
  }
  if (type->extentRadius < 0.0f || type->extentRadius > 0.0f) field24 = 1;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00652440 ?setAlignment@Building@@UAEXJ@Z (Building::setAlignment)
void Building::setAlignment(int32_t newAlignment) {
  BigGameObject::setAlignment(newAlignment);
  if (sensor == nullptr) return;
  if (alignment == -1)
    sensor->setTeam(clanTeam);
  else if (alignment == 1)
    sensor->setTeam(innerSphereTeam);
  else if (alignment == 0)
    sensor->setTeam(alliedTeam);
}

// MCX.EXE 2.99.7.2601 @ 0x006524a0 ?handleEvent@Building@@UAEJPAVObjectEvent@@@Z (Building::handleEvent)
// An interface event (type 0): 0x1c and 0x1d select it and let go, 0x1e and 0x1f set and clear field2c.
int32_t Building::handleEvent(ObjectEvent* event) {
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

// MCX.EXE 2.99.7.2601 @ 0x00652500 ?lightOnFire@Building@@QAEXM@Z (Building::lightOnFire)
void Building::lightOnFire(float time) {
  const int32_t effect = int32_t(static_cast<BuildingType*>(objectType)->blownEffectId);
  if (effect == -1) return;
  if (fire == nullptr) makeBuildingFire(this, effect, fire, onFire, 0);
  if (Fire* f = fire != nullptr ? asFire(fire) : nullptr) {
    f->addTimeLeftToBurn(time);
    onFire = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006525a0 ?isCaptureable@Building@@UAEHXZ (Building::isCaptureable)
int32_t Building::isCaptureable() {
  if (captureable == 0) return 0;
  if (!multiplayer() && isCaptured() != 0) return 0;
  return isDestroyed() == 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00652610 ?isRevealed@Building@@UAEHXZ (Building::isRevealed)
int32_t Building::isRevealed() {
  return seenCorners(vertexRow(blockNumber, vertexNumber), vertexCol(blockNumber, vertexNumber)) != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006526f0 ?render@Building@@UAEXXZ (Building::render)
void Building::render() {
  if (justCreated != 0) return;
  const int32_t visible = isVisible(eye);
  if (appearance != nullptr) {
    appearance->field08 = visible;
    appearance->setTile(tile);
    appearance->update();
  }
  auto* type = static_cast<BuildingType*>(objectType);
  burnBuilding(this, fire, onFire, burnTime, type->timeToBurnDamage, type->burnDamagePerTime);
  drawBuildingBlip(this, 1);
  if (windowsVisible != events.turn) {
    stopSound(sound);
    return;
  }
  const int32_t corners = seenCorners(tileRow, tileCol);
  uint8_t* haze = nullptr;
  // FIX (A): no camera or palette: the original read through 0.
  if (corners != 4 && eye != nullptr && gamePalette != nullptr && eye->hazeLevel != 0x7fff) {
    const int32_t level = eye->hazeLevel, add = eye->hazeInc * corners;
    haze = gamePalette->getHazePalette(level < 0 && add + level > 0 ? 0 : level + add);
  }
  if (appearance == nullptr) return;  // FIX (A): no appearance: the original wrote through 0
  appearance->table = haze;
  if (corners == 0 || justCreated != 0) {
    stopSound(sound);
  } else {
    appearance->render(0);
    startSound(sound, type->normalEffectId, this);
  }
  if (drawExtents == 0 || eye == nullptr) return;  // FIX (A): no camera
  const float radius = type->extentRadius + type->extentRadius;
  vector_2d axes{float(eye->projCos * radius), float(eye->projSin * radius)};
  if (eye->cameraScale == 1) axes = {float(axes.x * 0.5f), float(axes.y * 0.5f)};
  drawExtentEllipse(position, axes);
}

// MCX.EXE 2.99.7.2601 @ 0x00652d70 ?destroy@Building@@UAEXXZ (Building::destroy)
void Building::destroy() {
  delete appearance;
  appearance = nullptr;
  if (sensor != nullptr) {
    if (sensorSystemManager != nullptr) sensorSystemManager->freeSensor(sensor);  // FIX (A): no manager
    sensor = nullptr;
  }
  systemHeapFree(name);
  name = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00652dd0 ?setDamage@Building@@UAEXM@Z (Building::setDamage)
void Building::setDamage(float newDamage) {
  damage = newDamage;
  const double sixteenth = double(int32_t(static_cast<BuildingType*>(objectType)->dmgLevel)) * 0.0625;
  int32_t level = crt_ftol(double(newDamage) / sixteenth);
  if (level > 15) level = 15;
  if (appearance != nullptr) appearance->setDamageLvl(uint32_t(level));  // FIX (A): no appearance
}

// MCX.EXE 2.99.7.2601 @ 0x00652e10 ?setSensorData@Building@@QAEXPAVTeam@@MH@Z (Building::setSensorData)
void Building::setSensorData(Team* newTeam, float range, int32_t setTeam) {
  buildingSensorData(this, sensor, newTeam, range, setTeam);
}

// MCX.EXE 2.99.7.2601 @ 0x00652e90 ?init@Building@@UAEJPAVObjectType@@@Z (Building::init)
int32_t Building::init(ObjectType* type) {
  int32_t result = GameObject::init(type);
  if (result != 0) return result;
  setExists(1);
  justCreated = 1;
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return int32_t(0xdcdc0007);
  appearance = new VFXBuildingAppearance;
  if (appearance == nullptr) return int32_t(0xdcdc0008);
  if ((appType->appearanceNum & 0xff000000u) != 0x7000000u) return int32_t(0xdcdc0009);
  result = appearance->init(appType, this);
  if (result != 0) return result;
  auto* own = static_cast<BuildingType*>(objectType);
  objectClass = 0x10;
  sound = -1;
  if (own->extentRadius > 0.0f) field24 = 1;
  tonnage = own->tonnage;
  explRad = own->explosionRadius;
  explDmg = own->explosionDamage;
  maxCV = curCV = own->battleRating;
  name = buildingNameCopy(own->buildingName);
  const float range = own->sensorRange;
  const int32_t teamId = own->teamId;
  team = buildingTeam(teamId);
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
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006535b0 ?handleWeaponHit@Building@@UAEJPAU_WeaponShotInfo@@H@Z (Building::handleWeaponHit)
int32_t Building::handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) {
  if (shot == nullptr) return 0;
  if (addMultiplayChunk != 0) sendWeaponHitChunk(this, shot, 0);
  if (isDestroyed() != 0) return 0;
  auto* type = static_cast<BuildingType*>(objectType);
  float total = float(double(getDamage()) + shot->damage);
  const float level = float(int32_t(type->dmgLevel));
  if (level <= total) {
    if (sensor != nullptr) sensor->disable();
    if (onFire == 0) {
      if (int32_t(type->blownEffectId) != -1) makeBuildingFire(this, int32_t(type->blownEffectId), fire, onFire, 1);
    } else if (fire != nullptr) {
      if (Fire* f = asFire(fire)) f->addTimeLeftToBurn(2.0f);
    }
    objectType->createExplosion(position, explDmg, explRad);
    status = 2;
    if (isCaptured() != 0 && buildingHooks.removeSalvage != nullptr) buildingHooks.removeSalvage(this, 1);
    if (!multiplayer() && buildingHooks.createBuildingMarines != nullptr) buildingHooks.createBuildingMarines(this);
    total = level;
  }
  setDamage(total);
  return 0;
}

// FIX (A): with no scenario none, where the original reads its count through null.
MechWarrior* nextMarinePilot(int32_t& i, int32_t count, MechWarrior** list) {
  for (; i < count; i++) {
    if (i < 1 || uint32_t(i) > uint32_t(count)) continue;
    MechWarrior* pilot = list[i];
    if (pilot == nullptr || int32_t(pilot->alignment) == homeTeam->alignment) continue;
    if (pilot->vehicle != nullptr) {
      const uint8_t status = uint8_t(pilot->vehicle->status);
      if (status != 2 && status != 1) continue;
    }
    return pilot;
  }
  return nullptr;
}

Mover* makeMarine(MechWarrior* pilot, FullPathFileName& name, FitIniFile& file) {
  auto* marine = static_cast<Mover*>(createObject(DefaultPilotId));
  if (marine == nullptr) {
    Fatal(uint32_t(-1), " Couldnt create Marine for Building ", nullptr);
    // FIX (A): the original goes on through null. createObject answers null when objectCache has no room or the
    return nullptr;
  }
  marine->setAwake(1);
  name.init(profilePath, marineProfileName, ".fit");
  if (const int32_t err = file.open(name, READ, 50); err != 0)
    Fatal(uint32_t(err), " Unable to open Vehicle Marine Profile ", nullptr);
  if (static_cast<GameObject*>(marine)->init(&file) != 0)
    Fatal(uint32_t(-1), " Bad Vehicle Marine Profile File ", nullptr);
  file.close();
  marine->setPilot(pilot);
  pilot->setVehicle(marine);
  pilot->lobotomy();
  marine->setControl(2, 3, -1);
  marine->setTeam(clanTeam);
  return marine;
}

// The rest (both createBuildingMarines, once placed): standing, its colors by the building's side, its part id (0xfff
void finishMarine(Mover* marine, GameObject* building, MechWarrior* pilot) {
  if (auto* actor = static_cast<ElementalActor*>(static_cast<Appearance*>(marine->getAppearance()))) {
    actor->setGesture(0);
    actor->paletteIndex = building->getAlignment() == -1 ? 0x1c : 0x12;
  }
  marine->field08 = 2500000;
  marine->setPartId(0xfff - NumMarines++);
  marine->setAlignment(building->getAlignment());
  if (ObjectQueueNode* list = building->getAlignment() == -1 ? clanMechList : innerSphereMechList)
    list->addNode(marine);
  marine->setPotentialContact(0);
  marine->setExists(1);
  pilot->clearAttackOrders();
  pilot->clearMoveOrders();
  pilot->orderMoveToPoint(0, 1, 0, vector_3d{0.0f, 0.0f, 0.0f}, -1, 1);
}

void Building::createBuildingMarines() {
  const int32_t wanted = static_cast<BuildingType*>(objectType)->numMarines;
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
    const float x = float(double(RandomNumber(crt_ftol(double(r) + double(r)))) - double(r));
    const float y = float(double(RandomNumber(crt_ftol(double(r) + double(r)))) - double(r));
    const int32_t z = RandomNumber(0);
    marine->setPosition(vector_3d{float(double(x) + double(position.x)), float(double(y) + double(position.y)),
                                  float(double(z) + double(position.z))});
    GameObjectMap->addObject(marine);
    marine->bounceToAdjCell();
    marine->bounceToAdjCell();
    finishMarine(marine, this, pilot);
    if (++made == wanted) return;
  }
}

void createMarines(GameObject* building) {
  if (building->objectClass == 0x1b) static_cast<TreeBuilding*>(building)->createBuildingMarines();
  else static_cast<Building*>(building)->createBuildingMarines();
}

void triggerPilotAlarm(MechWarrior* pilot, int32_t alarm, uint32_t partId) {
  if (pilot != nullptr) pilot->triggerAlarm(alarm, partId);
}

// MCX.EXE 2.99.7.2601 @ 0x00651a20 ?createInstance@BuildingType@@UAEPAVBaseObject@@XZ (BuildingType::createInstance)
GameObject* BuildingType::createInstance() {
  auto* object = new (0x100) Building;
  if (object == nullptr) return nullptr;
  object->BaseObject::init();
  object->GameObject::init();
  object->BigGameObject::init();
  object->sensor = nullptr;
  for (MechWarrior*& cell : object->prisoners) cell = nullptr;
  object->justCreated = 1;
  object->appearance = nullptr;
  object->vertexNumber = 0;
  object->pixelOffsetX = 0;
  object->pixelOffsetY = 0;
  object->blockNumber = 0;
  object->onFire = 0;
  object->field9c = 0;
  object->fieldA0 = 500000;
  object->tile = 0;
  object->burnTime = 0.0f;
  object->captureable = 0;
  object->fieldE4 = 0;
  object->commanderId = -1;
  object->name = nullptr;
  object->sound = -1;
  object->team = nullptr;
  object->fire = nullptr;
  if (object->init(this) != 0) return nullptr;
  object->field08 = int32_t(NextIdNumber++);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x00651f90 ?handleCollision@BuildingType@@UAEHPAVGameObject@@0@Z (BuildingType::handleCollision)
int32_t BuildingType::handleCollision(GameObject* collidee, GameObject* collider) {
  if (!multiplayer() || multiplayerServer()) {
    const int32_t cls = collider->objectClass;
    if (cls < 8 && cls != 7) {
      _WeaponShotInfo shot;
      shot.init(nullptr, -1, 10.0f, 0, 0.0f);
      if (!x87Below(double(collider->getCollisionFreeTime()), double(events.scenarioTime)))  // 0x651fd9
        collidee->handleWeaponHit(&shot, multiplayer());
    }
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00651cd0 ?init@BuildingType@@UAEJPAVFile@@K@Z (BuildingType::init)
int32_t BuildingType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("BuildingData")) != 0) return result;
  if ((result = fit.readIdULong("DmgLevel", dmgLevel)) != 0) return result;
  if ((result = fit.readIdULong("BlownEffectId", blownEffectId)) != 0) return result;
  if (fit.readIdULong("NormalEffectId", normalEffectId) != 0) normalEffectId = uint32_t(-1);
  if ((result = fit.readIdULong("DamageEffectId", damageEffectId)) != 0) return result;
  if (fit.readIdLong("BasePixelOffsetX", basePixelOffsetX) != 0) basePixelOffsetX = 0;
  if (fit.readIdLong("BasePixelOffsetY", basePixelOffsetY) != 0) basePixelOffsetY = 0;
  if (fit.readIdLong("CollisionOffsetX", collisionOffsetX) != 0) collisionOffsetX = 0;
  if (fit.readIdLong("CollisionOffsetY", collisionOffsetY) != 0) collisionOffsetY = 0;
  float extent = 0.0f;
  if (fit.readIdFloat("ExtentRadius", extent) != 0) extent = -1.0f;
  if (fit.readIdFloat("Tonnage", tonnage) != 0) tonnage = 20.0f;
  if (fit.readIdLong("BattleRating", battleRating) != 0) battleRating = 20;
  if (fit.readIdLong("NumMarines", numMarines) != 0) numMarines = 0;
  if (fit.readIdFloat("ExplosionRadius", explosionRadius) != 0) explosionRadius = 0.0f;
  if (fit.readIdFloat("ExplosionDamage", explosionDamage) != 0) explosionDamage = 0.0f;
  if (fit.readIdFloat("TimeToBurnDamage", timeToBurnDamage) != 0) timeToBurnDamage = 5.0f;
  if (fit.readIdFloat("BurnDamagePerTime", burnDamagePerTime) != 0) burnDamagePerTime = 1.0f;
  if (fit.readIdFloat("DamageLvlForBurn", damageLvlForBurn) != 0) damageLvlForBurn = float(dmgLevel);
  int32_t contact = 0;
  fit.readIdLong("PotentialContact", contact);
  potentialContact = contact == 1;
  if (fit.readIdLong("TeamID", teamId) != 0) teamId = -1;
  if (fit.readIdFloat("SensorRange", sensorRange) != 0) sensorRange = -1.0f;
  if (fit.readIdLong("BuildingName", buildingName) != 0) buildingName = 163;
  result = ObjectType::init(&fit);
  extentRadius = extent;
  return result;
}


void* buildingField(BaseObject* object, int32_t offset) {
  if (auto* b = dynamic_cast<Building*>(object)) {
    switch (offset) {
      case 0x88: return &b->appearance;
      case 0x8c: return &b->pixelOffsetX;
      case 0x90: return &b->pixelOffsetY;
      case 0x94: return &b->vertexNumber;
      case 0x98: return &b->blockNumber;
      case 0xdc: return &b->sensor;
      case 0xe0: return &b->captureable;
      case 0xec: return &b->name;
      default:
        if (offset >= 0xf0 && offset < 0x100 && (offset & 3) == 0) return &b->prisoners[(offset - 0xf0) / 4];
        return nullptr;
    }
  }
  if (auto* t = dynamic_cast<TreeBuilding*>(object)) {
    switch (offset) {
      case 0x88: return &t->appearance;
      case 0x8c: return &t->pixelOffsetX;
      case 0x90: return &t->pixelOffsetY;
      case 0x94: return &t->vertexNumber;
      case 0x98: return &t->blockNumber;
      case 0x10c: return &t->sensor;
      case 0x110: return &t->captureable;
      case 0x118: return &t->name;
      case 0x12c: return &t->canRefit;
      case 0x130: return &t->mechBay;
      case 0x134: return &t->refitting;
      default:
        if (offset >= 0x11c && offset < 0x12c && (offset & 3) == 0) return &t->prisoners[(offset - 0x11c) / 4];
        return nullptr;
    }
  }
  if (auto* g = dynamic_cast<Gate*>(object)) {
    switch (offset) {
      case 0x88: return &g->appearance;
      case 0x8c: return &g->pixelOffsetX;
      case 0x90: return &g->pixelOffsetY;
      case 0x94: return &g->vertexNumber;
      case 0x98: return &g->blockNumber;
      case 0xd4: return &g->destroyed;
      case 0xd8: return &g->lockedOpen;
      case 0xdc: return &g->lockedClosed;
      case 0xe0: return &g->wantOpen;
      case 0xe4: return &g->open;
      case 0xe8: return &g->opening;
      case 0xec: return &g->closed;
      case 0xf0: return &g->closing;
      case 0xf8: return &g->name;
      case 0xfc: return &g->offender;
      default: return nullptr;
    }
  }
  if (auto* m = dynamic_cast<MiscTerrainObject*>(object)) {
    switch (offset) {
      case 0x3c: return &m->vertexNumber;
      case 0x40: return &m->blockNumber;
      case 0x44: return &m->overlaySet;
      case 0x48: return &m->damage;
      case 0x4c: return &m->kind;
      case 0x50: return &m->fire;
      case 0x54: return &m->destroyed;
      default: return nullptr;
    }
  }
  return nullptr;
}
