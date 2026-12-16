// The original's L:\mcx\Object\artlry.cpp: an artillery strike, the camera drone a sensor strike launches, and their
// types. docs/objects.md, "Artillery and the camera drone".
#include "Object/artlry.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Engine/ceglist.h"
#include "Engine/cfont.h"
#include "Engine/elements.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/collsn.h"
#include "Object/comndr.h"
#include "Object/contact.h"
#include "Object/explode.h"
#include "Object/objevnt.h"
#include "Object/object.h"
#include "Object/objque.h"
#include "Object/gate.h"
#include "Object/team.h"
#include "Object/turret.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/vfx.h"
#include "crt/x87cmp.h"
#include "fixes/fixes.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "fixes/fixes.h"
#include "gui/afont.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "mission/scenario.h"
#include "network/multplyr.h"
#include "sprite/gvactor.h"
#include "sprite/sprtmgr.h"
#include "crt/x87trig.h"

ArtilleryHooks artilleryHooks;
GameObject* BadGuy = nullptr;
int32_t MineExplosion = 0;
float MineSplashDamage = 0;
float MineSplashRange = 0;
float MineDamage = 0;
float MineWaitTime = 0;
int32_t NumCameraDrones = 0;
uint8_t launchedColor = 0x1f;
const int32_t ArtilleryTypes[8] = {0xf9, 0xf8, 0xfa, 0x204, 0x1fc, 0x1fb, 0x1fd, 0x204};

void addToGameObjectMap(GameObject* object) {
  if (GameObjectMap != nullptr) GameObjectMap->addObject(object);  // 0x006bb4d0
}
void updateGameObjectMap(GameObject* object, int32_t arg) {
  if (GameObjectMap != nullptr) GameObjectMap->updateObject(object, arg);  // 0x006bb5f0
}
void terrainMarkRadiusSeen(vector_3d& position, vector_3d& facing, float arc, float range, uint8_t who) {
  if (land != nullptr) land->markRadiusSeen(position, facing, arc, range, who);  // 0x0073c600
}

namespace {

int32_t multiplayer() { return inNetworkGame() ? 1 : 0; }
int32_t multiplayerServer() { return isNetworkServer() ? 1 : 0; }

// Artillery's and the drone's handleEvent: selected and the +0x2c flag set or cleared by events 0x1c to 0x1f.
void selectionEvent(GameObject* object, ObjectEvent* event) {
  if (event->type != 0) return;
  switch (event->value) {
    case 0x1c: object->selected = 1; break;
    case 0x1d: object->selected = 0; break;
    case 0x1e: object->field2c = 1; break;
    case 0x1f: object->field2c = 0; break;
    default: break;
  }
}

}


// MCX.EXE 2.99.7.2601 @ 0x0064dda0 ?CallArtillery@@YAXJJVvector_3d@@JH@Z (CallArtillery)
void CallArtillery(int32_t commanderId, int32_t strikeType, vector_3d position, int32_t time, int32_t commanderLast) {
  if (uint32_t(strikeType) > 7) {
    Fatal(0, " ArtilleryStrike: Bad StrikeType ");
    // FIX (A): the game ends at Fatal; the original went on and read its type past the table's 8.
    return;
  }
  Commander* const commander = commanderAt(commanderId);
  // FIX (A): no commander (an id past the table, or none made): the original read through it.
  if (commander == nullptr) return;
  int32_t* const left = strikesLeft(commander, strikeType);
  if (*left <= 0) return;
  --*left;
  if (multiplayer()) {
    if (strikeType == 4)
      strikeType = 0;
    else if (strikeType == 5)
      strikeType = 1;
    else if (strikeType == 6)
      strikeType = 2;
  }
  auto* strike = static_cast<Artillery*>(createObject(ArtilleryTypes[strikeType]));
  // FIX (A): none made (no type manager, the heap full): the original went on through the null object.
  if (strike == nullptr) return;
  strike->commanderLast = commanderLast;
  // FIX (A): a commander with no team: the original read through it.
  if (Team* const team = commander->getTeam()) strike->setAlignment(team->alignment);
  addToFirstList(strike);
  strike->setPosition(position);
  if (commander == HomeCommander && artilleryHooks.refreshStrikeButtons != nullptr)
    artilleryHooks.refreshStrikeButtons();
  if (time != -1) strike->timeToImpact = float(time);
  if (time < 3) strike->timeToImpact = -1.0f;
  if (multiplayer() && multiplayerServer() && artilleryHooks.addArtilleryChunk != nullptr)
    artilleryHooks.addArtilleryChunk(commanderId, strikeType, position, time);
}

void* ArtilleryChunk::operator new(size_t size) {
  return systemHeap != nullptr ? systemHeap->malloc(uint32_t(size)) : std::malloc(size);
}

void ArtilleryChunk::operator delete(void* p) {
  if (systemHeap != nullptr)
    systemHeap->free(p);
  else
    std::free(p);
}

// MCX.EXE 2.99.7.2601 @ 0x0064e000 ?build@ArtilleryChunk@@QAEXJJVvector_3d@@J@Z (ArtilleryChunk::build)
void ArtilleryChunk::build(int32_t commander, int32_t type, vector_3d position, int32_t secs) {
  commanderId = int8_t(commander);
  strikeType = int8_t(type);
  worldCoordToMapCell(position, row, col);
  seconds = int8_t(secs);
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064e050 ?pack@ArtilleryChunk@@QAEXXZ (ArtilleryChunk::pack)
void ArtilleryChunk::pack() {
  uint32_t w = (uint32_t(row) << 10) | uint32_t(col);
  w = (w << 3) | uint32_t(int32_t(strikeType));
  w <<= 3;
  w |= uint32_t(int32_t(seconds) + 1) << 26;
  w |= uint32_t(int32_t(commanderId));
  data = w;
}

// MCX.EXE 2.99.7.2601 @ 0x0064e080 ?unpack@ArtilleryChunk@@QAEXXZ (ArtilleryChunk::unpack)
void ArtilleryChunk::unpack() {
  uint32_t w = data;
  commanderId = int8_t(w & 7);
  w >>= 3;
  strikeType = int8_t(w & 7);
  w >>= 3;
  col = int32_t(w & 0x3ff);
  w >>= 10;
  row = int32_t(w & 0x3ff);
  seconds = int8_t(((w >> 10) & 0x3f) - 1);
}

// MCX.EXE 2.99.7.2601 @ 0x0064e0c0 ?equalTo@ArtilleryChunk@@QAEHPAV1@@Z (ArtilleryChunk::equalTo)
int32_t ArtilleryChunk::equalTo(ArtilleryChunk* chunk) {
  return commanderId == chunk->commanderId && strikeType == chunk->strikeType && row == chunk->row &&
         col == chunk->col && seconds == chunk->seconds;
}


// MCX.EXE 2.99.7.2601 @ 0x0064e120 ?createInstance@ArtilleryType@@UAEPAVBaseObject@@XZ (ArtilleryType::createInstance)
GameObject* ArtilleryType::createInstance() {
  auto* strike = new (0xd8) Artillery;
  if (strike == nullptr) return nullptr;
  strike->BaseObject::init();
  strike->GameObject::init();
  strike->BigGameObject::init();
  strike->Artillery::init();
  strike->timeToImpact = -1.0f;
  strike->timeToLaunch = -1.0f;
  strike->justCreated = 1;
  strike->commanderLast = 1;
  strike->currentFrame = 0;
  strike->frameTime = 0;
  strike->lastFrame = 0;
  strike->startTime = 0;
  strike->sensor = nullptr;
  strike->sensorRange = 0;
  strike->sensorTime = 0;
  strike->impactDone = 0;
  strike->soundPlayed = 0;
  if (strike->init(this) != 0) return nullptr;
  strike->field08 = int32_t(NextIdNumber++);
  return strike;
}

// MCX.EXE 2.99.7.2601 @ 0x0064f5b0 ?handleCollision@ArtilleryType@@UAEHPAVGameObject@@0@Z (ArtilleryType::handleCollision)
int32_t ArtilleryType::handleCollision(GameObject* collidee, GameObject* collider) {
  if (multiplayer() && !multiplayerServer()) return 0;
  auto* strike = static_cast<Artillery*>(collidee);
  if (strike->impactDone == 0) return 0;
  const vector_3d to = collider->getPosition();
  const vector_3d from = strike->getPosition();
  const double dx = double(to.x) - from.x;
  const double dy = double(to.y) - from.y;
  const float distance = float(std::sqrt(dx * dx + dy * dy) * metersPerWorldUnit);
  const int32_t colliderClass = collider->objectClass;
  if (colliderClass == 0x1e || colliderClass == 0x1f) {
    // A turret's or gate's little extent (their types' +0x58), in meters.
    float little = 0;
    if (auto* turret = dynamic_cast<TurretType*>(collider->objectType))
      little = turret->littleExtent;
    else if (auto* gate = dynamic_cast<GateType*>(collider->objectType))
      little = gate->littleExtent;
    const double edge = double(little) * metersPerWorldUnit;
    if (x87Below(edge, double(distance))) {  // 0x64f657
      const float beyond = float(distance - edge);
      if (beyond > static_cast<ArtilleryType*>(strike->getObjectType())->nominalMajorRange) return 0;
    }
  }
  const bool major = !(distance > static_cast<ArtilleryType*>(strike->getObjectType())->nominalMajorRange);
  for (int32_t i = 0;; i++) {
    auto* type = static_cast<ArtilleryType*>(strike->getObjectType());
    const float hits = major ? type->nominalMajorHits : type->nominalMinorHits;
    if (!x87Below(double(float(i)), double(hits))) break;  // 0x64f6f7, 0x64f7c9
    // FIX (bug): docs/fixes.md (ArtilleryType::handleCollision): a NaN hit count, no endless loop.
    if (std::isnan(hits) && mcfix::bugFixes()) break;
    _WeaponShotInfo shot;
    shot.init(nullptr, -3, static_cast<ArtilleryType*>(strike->getObjectType())->nominalDamage, 0, 0);
    if (colliderClass == 2 || colliderClass == 3 || colliderClass == 4 || colliderClass == 8) {
      const int32_t source = x87Below(double(minArtilleryHeadRange), double(distance)) ? 4 : 2;  // 0x64f740
      shot.hitLocation = collider->calcHitLocation(strike, -1, source, 0);
      shot.setEntryAngle(collider->relFacingTo(strike->getPosition(), -1));
    }
    collider->handleWeaponHit(&shot, multiplayer());
  }
  return 0;
}


// MCX.EXE 2.99.7.2601 @ 0x0064eed0 ??_EArtillery@@UAEPAXI@Z (Artillery's vector deleting destructor)
Artillery::~Artillery() { Artillery::destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x0064eec0 ?kill@Artillery@@UAEJXZ (Artillery::kill)
int32_t Artillery::kill() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x00650b20 ?init@Artillery@@UAEJPAVObjectType@@@Z (Artillery::init)
int32_t Artillery::init(ObjectType* type) {
  const int32_t result = GameObject::init(type);
  if (result != 0) return result;
  setExists(1);
  justCreated = 1;
  objectClass = 7;
  impactDone = 0;
  timeToImpact = -1.0f;
  auto* artType = static_cast<ArtilleryType*>(type);
  if (!x87Equal(double(artType->nominalDamage), 0.0)) {  // 0x650b46
    const uint32_t size = uint32_t(artType->numExplosions) * 4;
    explosionsDone = static_cast<int32_t*>(systemHeap->malloc(size));
    // FIX (A): the heap full: the original cleared through the null pointer.
    if (explosionsDone != nullptr) std::memset(explosionsDone, 0, size);
  } else {
    explosionsDone = nullptr;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064fe10 ?init@Artillery@@UAEXXZ (Artillery::init)
void Artillery::init() { startTime = events.scenarioTime; }

// MCX.EXE 2.99.7.2601 @ 0x00650ad0 ?destroy@Artillery@@UAEXXZ (Artillery::destroy)
void Artillery::destroy() {
  if (sensor != nullptr) {
    sensor->setTeam(nullptr);
    // FIX (A): no sensor manager (only in tests; the original calls through address 0).
    if (sensorSystemManager != nullptr) sensorSystemManager->freeSensor(sensor);
    sensor = nullptr;
  }
  if (systemHeap != nullptr) systemHeap->free(explosionsDone);
}

// MCX.EXE 2.99.7.2601 @ 0x006507c0 ?drawSelectBox@Artillery@@QAEXE@Z (Artillery::drawSelectBox)
void Artillery::drawSelectBox(uint8_t) {}

// MCX.EXE 2.99.7.2601 @ 0x006507d0 ?handleEvent@Artillery@@UAEJPAVObjectEvent@@@Z (Artillery::handleEvent)
int32_t Artillery::handleEvent(ObjectEvent* event) {
  selectionEvent(this, event);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064fec0 ?setJustCreated@Artillery@@QAEXXZ (Artillery::setJustCreated)
void Artillery::setJustCreated() {
  auto* type = static_cast<ArtilleryType*>(objectType);
  if (justCreated == 0) return;
  justCreated = 0;
  if (x87Equal(double(timeToImpact), -1.0)) timeToImpact = type->nominalTimeToImpact;  // 0x64fed7
  sensorTime = 0;
  field24 = 0;
  sensorActive = 0;
  sensorRange = type->nominalSensorRange;
  currentFrame = type->startFrame;
  timeToLaunch = type->nominalTimeToLaunch;
  if (!x87Equal(double(sensorRange), 0.0)) {  // 0x64ff17
    // FIX (A): no sensor manager (only in tests; the original calls through address 0): no sensor.
    sensor = sensorSystemManager != nullptr ? sensorSystemManager->newSensor() : nullptr;
    if (alignment == -1)
      setSensorData(clanTeam, -1.0f, -1.0f);
    else if (alignment == 1)
      setSensorData(innerSphereTeam, -1.0f, -1.0f);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00650750 ?setSensorData@Artillery@@QAEXPAVTeam@@MM@Z (Artillery::setSensorData)
void Artillery::setSensorData(Team* team, float time, float range) {
  if (!x87Equal(double(time), -1.0)) sensorTime = time;  // 0x650756
  if (!x87Equal(double(range), -1.0)) sensorRange = range;  // 0x650772
  // FIX (A): no sensor (the sensors full, or none made): the original wrote through the null one.
  if (sensor == nullptr) return;
  sensor->owner = this;
  sensor->setTeam(team);
  sensor->setRange(range);
  sensor->scanFrequency = 0.5f;
}

// MCX.EXE 2.99.7.2601 @ 0x00650610 ?recalcBounds@Artillery@@QAEHPAVCamera@@@Z (Artillery::recalcBounds)
int32_t Artillery::recalcBounds(Camera* camera) {
  boundsLeft = boundsRight = screenPos.x;
  boundsTop = boundsBottom = screenPos.y;
  auto* type = static_cast<ArtilleryType*>(objectType);
  if (type->shape != nullptr) {
    const uint32_t minxy = VFX_shape_minxy(type->shape, int32_t(currentFrame));
    boundsLeft = float(double(int32_t(minxy) >> 16) + screenPos.x);
    boundsTop = float(double(int16_t(minxy)) + screenPos.y);
    const uint32_t res = VFX_shape_resolution(type->shape, int32_t(currentFrame));
    boundsRight = float(double(int32_t(res) >> 16) + boundsLeft);
    boundsBottom = float(double(int16_t(res)) + boundsTop);
  }
  if (x87Below(double(boundsRight), 0.0) || x87Below(double(boundsBottom), 0.0)) return 0;  // 0x6506bc, 0x6506cf
  if (x87Below(double(int16_t(crt_ftol(std::floor(double(camera->width))))), double(boundsLeft))) return 0;  // 0x6506fe
  if (x87Below(double(int16_t(crt_ftol(std::floor(double(camera->height))))), double(boundsTop))) return 0;  // 0x65072a
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0064fe20 ?onScreen@Artillery@@UAEHXZ (Artillery::onScreen)
int32_t Artillery::onScreen() {
  Camera* camera = projectOnScreen(this);
  if (camera == nullptr || recalcBounds(camera) == 0) return 0;
  windowsVisible = events.turn;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00650830 ?render@Artillery@@UAEXXZ (Artillery::render)
void Artillery::render() {
  if (onScreen() == 0) return;
  if (objectType == nullptr) return;
  uint8_t* shape = static_cast<ArtilleryType*>(objectType)->shape;
  if (justCreated != 0) setJustCreated();
  if (getAlignment() != homeTeam->alignment && !x87Below(double(timeToImpact), 4.0)) return;  // 0x65087e
  if (shape == nullptr) return;
  if (!(timeToImpact > 0.0f) && x87Equal(double(static_cast<ArtilleryType*>(objectType)->nominalSensorTime), 0.0))  // 0x65089d, 0x6508b0
    return;
  int32_t frame = int32_t(currentFrame);
  if (selected != 0) {
    recalcBounds(eye);
    drawSelectBox(0xfd);
  }
  if (eye->cameraScale == 1) frame += int32_t(static_cast<ArtilleryType*>(objectType)->frameCount);
  ElementList->openGroup(-40000, 1);
  ElementList->add(new VFXElement(shape, screenPos.x, screenPos.y, frame, 0, nullptr, 1, 0));
  const int32_t whole = crt_ftol(std::floor(double(timeToImpact)));
  const int32_t seconds = whole < 0 ? int32_t(0u - uint32_t(whole)) : whole;
  // FIX (A): snprintf: past 9999 minutes the original's sprintf ran on past the 8 bytes.
  std::snprintf(timeString, sizeof timeString, "%01d:%02d", seconds / 60, seconds % 60);
  auto* type = static_cast<ArtilleryType*>(objectType);
  screenPos.x = float(double(type->fontXOffset) + screenPos.x + 6.0);
  screenPos.y = float(double(type->fontYOffset) + screenPos.y);
  aFont* font = timeToImpact > 0.0f ? guiFonts.yellowDropFont : guiFonts.blueDropFont;
  ElementList->add(new FontElement(font, screenPos, timeString, -40000));
}

// Part of update (0x0064ff90), inline there twice: each explosion whose delay has passed since impact, scattered by
int32_t Artillery::fireExplosions() {
  auto* type = static_cast<ArtilleryType*>(objectType);
  for (int32_t i = 0; i < type->numExplosions; i++) {
    if (!x87Below(double(type->explosionDelay[i]), std::fabs(double(timeToImpact))) ||  // 0x6500b8, 0x6502e5
        explosionsDone == nullptr || explosionsDone[i] != 0)
      continue;
    const float x = float(double(position.x) + type->explosionOffsetX[i]);
    const float y = float(double(position.y) + type->explosionOffsetY[i]);
    const float z = position.z;
    for (int32_t j = 0; j < type->explosionsPerExplosion; j++) {
      float rx = float(RandomNumber(static_cast<ArtilleryType*>(getObjectType())->explosionRandomOffsetX));
      float ry = float(RandomNumber(static_cast<ArtilleryType*>(getObjectType())->explosionRandomOffsetY));
      if (RollDice(50) != 0) rx = -rx;
      if (RollDice(50) != 0) ry = -ry;
      vector_3d at{float(double(rx) + x), float(double(ry) + y), z};
      type->createExplosion(at, 0, 0);
    }
    explosionsDone[i] = 1;
    if (i + 1 == type->numExplosions) return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0064ff90 ?update@Artillery@@UAEJXZ (Artillery::update)
int32_t Artillery::update() {
  if (justCreated != 0) setJustCreated();
  auto* type = static_cast<ArtilleryType*>(objectType);
  if (type != nullptr && type->shape != nullptr) {
    const double elapsed = double(shell.frameLength) + frameTime;
    frameTime = float(elapsed);
    const int32_t frames = crt_ftol(std::floor(elapsed * type->frameRate));
    if (frames > lastFrame) {
      const int32_t delta = frames - lastFrame;
      lastFrame = frames;
      currentFrame += uint32_t(delta);
      // FIX (A): a type of no frames: the original divided by 0.
      if (currentFrame >= type->frameCount && type->frameCount != 0) currentFrame %= type->frameCount;
    }
  }
  timeToImpact = float(double(timeToImpact) - shell.frameLength);
  timeToLaunch = float(double(timeToLaunch) - shell.frameLength);
  if (impactDone != 0 && type->nominalDamage > 0.0f) {
    field24 = 0;
    if (fireExplosions() != 0) return 0;
  }
  if (!(timeToImpact > 5.0f) && soundPlayed == 0 && soundSystem != nullptr && type->nominalDamage > 0.0f) {  // 0x6501db
    uint32_t bite = 0;
    const int32_t typeNum = getObjectType()->objTypeNum;
    if (typeNum >= 0x1fb && typeNum <= 0x1fd && x87Below(double(timeToImpact), 4.0))  // 0x650238
      bite = 0x3f;
    else if (x87Below(double(timeToImpact), 2.0))  // 0x650260
      bite = 0x3e;
    if (bite != 0) {
      soundPlayed = 1;
      soundSystem->playDigitalSample(bite, 1, this, 0, 0);
    }
  }
  if (impactDone == 0 && !(timeToImpact > 0.0f) && type->nominalDamage > 0.0f) {  // 0x65029f
    if (fireExplosions() != 0) return 0;
    if (commanderLast != 0) {
      RandomNumber(500);
      RandomNumber(500);
    }
    impactDone = 1;
    field24 = 1;
  }
  if (sensorTime > 0.0f && sensorActive != 0) {
    const double left = double(sensorTime) - shell.frameLength;
    sensorTime = float(left);
    const double range = left / type->nominalSensorTime * type->nominalSensorRange * worldUnitsPerMeter;
    sensorRange = float(range);
    // FIX (A): no sensor (none made): the original called through the null one.
    if (sensor != nullptr) sensor->setRange(float(range * metersPerWorldUnit));
  } else if (!(sensorTime > 0.0f) && sensorActive != 0) {  // 0x650503
    return 0;
  }
  if (x87Equal(double(type->nominalDamage), 0.0) && !(timeToImpact > 0.0f) && sensorActive == 0) {  // 0x650498, 0x6504af
    if (type->nominalSensorTime > 0.0f) {
      sensorActive = 1;
      sensorTime = type->nominalSensorTime;
      return 1;
    }
    if (NumCameraDrones == 1000) Fatal(0, " Artillery.update: Too many camera drones ");
    auto* drone = static_cast<CameraDrone*>(createObject(0x205));
    // FIX (A): no drone made (no type manager, the heap full): the original went on through the null object.
    if (drone == nullptr) return 0;
    const int32_t id = 0x802c8 + NumCameraDrones++;
    drone->startTime = events.scenarioTime;
    drone->setPartId(id);
    drone->setPosition(getPosition());
    drone->direction = -1;
    drone->setAlignment(alignment);
    if (artilleryHooks.addToObjectMap != nullptr) artilleryHooks.addToObjectMap(drone);
    addToFirstList(drone);
    drone->findNextTargetTile();
    return 0;
  }
  return 1;
}

namespace {

void explodeMine(int32_t r, int32_t c, uint32_t mark, int32_t state) {
  vector_3d at{};
  if (artilleryHooks.mapTileCellToWorldPos != nullptr) artilleryHooks.mapTileCellToWorldPos(r, c, 1, 1, at);
  GameMap->map[GameMap->width * r + c].word1 |= mark;
  if (multiplayer() && artilleryHooks.addMineChunk != nullptr) artilleryHooks.addMineChunk(r * 3, c * 3, state, 3, 2);
  CreateExplosion(MineExplosion, at, MineSplashDamage, float(double(worldUnitsPerMeter) * MineSplashRange));
}

}

// MCX.EXE 2.99.7.2601 @ 0x0064f900 ?handleStaticCollision@Artillery@@UAEXXZ (Artillery::handleStaticCollision)
void Artillery::handleStaticCollision() {
  if (field24 == 0) return;
  int32_t block = 0, vertex = 0;
  getBlockAndVertexNumber(block, vertex);
  int32_t tileRow = 0, tileCol = 0, cellRow = 0, cellCol = 0;
  if (GameMap != nullptr) {
    GameMap->worldToMapPos(getPosition(), tileRow, tileCol, cellRow, cellCol);
    for (int32_t r = tileRow - 1; r <= tileRow + 1; r++) {
      for (int32_t c = tileCol - 1; c <= tileCol + 1; c++) {
        if (r < 0 || r >= GameMap->height || c < 0 || c >= GameMap->width) continue;
        const uint32_t word = GameMap->map[GameMap->width * r + c].word1;
        const uint32_t mine = (word >> 11) & 3;
        if ((word & 0x6000) == 0x4000) explodeMine(r, c, 0x6000, 1);
        if (mine == 2) explodeMine(r, c, 0x1800, 0);
      }
    }
  }
  checkBlockObjects(this, block, CollisionSystem::detectStaticCollision);
}


// MCX.EXE 2.99.7.2601 @ 0x00650d80 ??_ECameraDrone@@UAEPAXI@Z (CameraDrone's vector deleting destructor)
CameraDrone::~CameraDrone() { CameraDrone::destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x00650cc0 ?init@CameraDrone@@UAEXXZ (CameraDrone::init)
void CameraDrone::init() {
  direction = -1;
  targetCol = -1;
  targetRow = -1;
  appearance = nullptr;
  step = 1;
  startTime = -1.0f;
  velocity = 0;
  health = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00650d00 ?getAppearance@CameraDrone@@UAEPAVAppearance@@XZ (CameraDrone::getAppearance)
void* CameraDrone::getAppearance() { return appearance; }
// MCX.EXE 2.99.7.2601 @ 0x00650d10 ?kill@CameraDrone@@UAEJXZ (CameraDrone::kill)
int32_t CameraDrone::kill() { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x00650d20 ?getFrame@CameraDrone@@UAE?AVframe_of_ref@@XZ (CameraDrone::getFrame)
frame_of_ref CameraDrone::getFrame() { return frame; }

// MCX.EXE 2.99.7.2601 @ 0x00650eb0 ?init@CameraDrone@@UAEJPAVObjectType@@@Z (CameraDrone::init)
int32_t CameraDrone::init(ObjectType* type) {
  int32_t result = GameObject::init(type);
  if (result != 0) return result;
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return int32_t(0xdefd0003);
  appearance = new GVAppearance;
  if (appearance == nullptr) return int32_t(0xdefd0004);
  if ((appType->appearanceNum & 0xff000000u) != 0x5000000u) return int32_t(0xdcdc0009);
  result = appearance->init(appType, this);
  if (result != 0) return result;
  auto* droneType = static_cast<CameraDroneType*>(type);
  objectClass = 0x1c;
  velocity = droneType->maxVelocity;
  health = droneType->maxDamage;
  curCV = maxCV = droneType->brValue;
  if (droneType->brValue > 0) setPotentialContact(1);
  frame = {UnitX, UnitY, UnitZ};
  const float s = float(crtSin(0.7853981633955001));
  const float c = float(crtCos(0.7853981633955001));
  const float oldI = frame.i.x;
  frame.i.x = float(s * frame.j.x) + float(c * frame.i.x);
  frame.j.x = float(c * frame.j.x) - float(s * oldI);
  const float oldIy = frame.i.y;
  frame.i.y = float(s * frame.j.y) + float(c * frame.i.y);
  frame.j.y = float(c * frame.j.y) - float(s * oldIy);
  const float oldIz = frame.i.z;
  frame.i.z = float(s * frame.j.z) + float(c * frame.i.z);
  frame.j.z = float(c * frame.j.z) - float(s * oldIz);
  field24 = 1;
  startTime = events.scenarioTime;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006512d0 ?destroy@CameraDrone@@UAEXXZ (CameraDrone::destroy)
void CameraDrone::destroy() {
  delete appearance;
  appearance = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006512f0 ?onScreen@CameraDrone@@UAEHXZ (CameraDrone::onScreen)
int32_t CameraDrone::onScreen() {
  Camera* camera = projectOnScreen(this);
  if (camera == nullptr) return 0;
  // FIX (A): no appearance (its init failed): the original called through the null one.
  if (appearance == nullptr || appearance->recalcBounds(camera) == 0) return 0;
  windowsVisible = events.turn;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00651640 ?handleEvent@CameraDrone@@UAEJPAVObjectEvent@@@Z (CameraDrone::handleEvent)
int32_t CameraDrone::handleEvent(ObjectEvent* event) {
  selectionEvent(this, event);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006516a0 ?render@CameraDrone@@UAEXXZ (CameraDrone::render)
void CameraDrone::render() {
  const int32_t visible = onScreen();
  if (appearance == nullptr) return;  // FIX (A), as onScreen
  appearance->field08 = visible;
  appearance->update();
  if (visible != 0) {
    windowsVisible = events.turn;
    appearance->hazeTable = nullptr;
    appearance->render(-150);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006516f0 ?handleWeaponHit@CameraDrone@@UAEJPAU_WeaponShotInfo@@H@Z (CameraDrone::handleWeaponHit)
int32_t CameraDrone::handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) {
  if (shot == nullptr) return 0;
  if (addMultiplayChunk != 0) sendWeaponHitChunk(this, shot, 0);
  if (isDestroyed() != 0) return 0;
  if (!(shot->damage > 0.0f)) return 0;
  BadGuy = shot->attacker;
  health = crt_ftol(double(health) - shot->damage);
  if (health <= 0) {
    objectType->handleDestruction(this, nullptr);
    objectType->createExplosion(position, 0, 0);
    if (appearance != nullptr) appearance->setTypeId(2);  // FIX (A), as onScreen
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00651790 ?findNextTargetTile@CameraDrone@@QAEXXZ (CameraDrone::findNextTargetTile)
void CameraDrone::findNextTargetTile() {
  const double s = crtSin(1.5707963267910001);
  const float c = float(crtCos(1.5707963267910001));
  const vector_3d oldI = frame.i;
  frame.i.x = float(double(c) * frame.i.x + s * frame.j.x);
  frame.i.y = float(double(float(c * frame.i.y)) + float(s * frame.j.y));
  frame.i.z = float(double(float(c * frame.i.z)) + float(s * frame.j.z));
  frame.j.x = float(c * frame.j.x) - float(s * oldI.x);
  frame.j.y = float(c * frame.j.y) - float(s * oldI.y);
  frame.j.z = float(c * frame.j.z) - float(s * oldI.z);
  direction = int8_t(direction + 1);
  if (direction > 3) direction = 0;
  if (direction % 2 != 0) step++;
  _ObjectPosition* at = getObjPosition();
  if (at == nullptr) return;  // FIX (A): no tile yet: the original read through the null one.
  switch (direction) {
    case 0: targetCol = at->col; targetRow = at->row - step; break;
    case 1: targetCol = at->col + step; targetRow = at->row; break;
    case 2: targetCol = at->col; targetRow = at->row + step; break;
    case 3: targetCol = at->col - step; targetRow = at->row; break;
    default: break;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006513a0 ?update@CameraDrone@@UAEJXZ (CameraDrone::update)
int32_t CameraDrone::update() {
  const float speed = velocity;
  if (isDestroyed() != 0) return 1;
  const double distance = double(shell.frameLength) * speed * worldUnitsPerMeter;
  const double half = double(Terrain::metersMapSide) * 0.5;
  const float tx = float(double(targetCol) * Terrain::metersPerVertex - half);
  const double ty = half - double(targetRow) * Terrain::metersPerVertex;
  const float dx = float(double(tx) - position.x);
  const float dy = float(ty - position.y);
  const double length = std::sqrt(double(dy) * dy + double(dx) * dx);
  const float lengthF = float(length);
  double ux;
  float uy, uz;
  if (!x87Equal(length, 0.0)) {  // 0x651431
    ux = double(dx) / lengthF;
    uy = float(double(dy) / lengthF);
    uz = float(0.0 / lengthF);
  } else {
    ux = dx;
    uy = dy;
    uz = 0;
  }
  position.x = float(ux * distance + position.x);
  position.y = float(double(float(uy * distance)) + position.y);
  position.z = float(double(float(uz * distance)) + position.z);
  bool clamped = false;
  if (-half > position.x) {
    position.x = float(-half);
    clamped = true;
  }
  if (position.x > half) {
    position.x = float(half);
    clamped = true;
  }
  if (-half > position.y) {
    position.y = float(-half);
    clamped = true;
  }
  if (x87Below(half, double(position.y))) {  // 0x6514d1
    position.y = float(half);
    return 0;
  }
  if (clamped) return 0;
  int32_t tileRow = 0, tileCol = 0;
  if (GameMap == nullptr) return 0;  // FIX (A): no map
  GameMap->worldToMapTilePos(position, tileRow, tileCol);
  if (tileRow <= -1 || tileRow >= GameMap->height || tileCol <= -1 || tileCol >= GameMap->width) return 0;
  if (artilleryHooks.updateObjectMap != nullptr) artilleryHooks.updateObjectMap(this, 0);
  {
    vector_3d facing = getFrame().j;
    const float sight = artilleryHooks.scenarioSightRange != nullptr ? artilleryHooks.scenarioSightRange() : 0.0f;
    const float range = float(double(sight) * 0.5);
    const uint8_t who = alignment == 1 ? 1 : 2;
    if (artilleryHooks.markRadiusSeen != nullptr)
      artilleryHooks.markRadiusSeen(position, facing, 360.0f, range, who);
    else if (land != nullptr)  // FIX (A): no terrain (the original's land is always there in a mission)
      land->markRadiusSeen(position, facing, 360.0f, range, who);
  }
  if (std::abs(targetCol - tileCol) <= 1 && std::abs(targetRow - tileRow) <= 1) findNextTargetTile();
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0064ef20 ?destroy@ArtilleryType@@UAEXXZ (ArtilleryType::destroy)
void ArtilleryType::destroy() {
  shapeHold.release();
  spriteManager->freeShapeRAM(shape);
  shape = nullptr;
  systemHeap->free(explosionOffsetX);
  explosionOffsetX = nullptr;
  systemHeap->free(explosionOffsetY);
  explosionOffsetY = nullptr;
  systemHeap->free(explosionDelay);
  explosionDelay = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0064ef80 ?init@ArtilleryType@@UAEJPAVFile@@K@Z (ArtilleryType::init)
int32_t ArtilleryType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  char spriteName[80];
  if ((result = fit.seekBlock("Artillery")) != 0) return result;
  if ((result = fit.readIdString("ArtillerySpriteName", spriteName, 79)) != 0) return result;
  if ((result = fit.readIdULong("FrameCount", frameCount)) != 0) return result;
  if ((result = fit.readIdULong("StartFrame", startFrame)) != 0) return result;
  if ((result = fit.readIdFloat("FrameRate", frameRate)) != 0) return result;
  if ((result = fit.readIdFloat("NominalTimeToImpact", nominalTimeToImpact)) != 0) return result;
  if (fit.readIdFloat("NominalTimeToLaunch", nominalTimeToLaunch) != 0) {
    nominalTimeToLaunch = float(double(nominalTimeToImpact) - 10.0);
  }
  if ((result = fit.readIdFloat("NominalDamage", nominalDamage)) != 0) return result;
  if ((result = fit.readIdFloat("NominalMajorRange", nominalMajorRange)) != 0) return result;
  if ((result = fit.readIdFloat("NominalMajorHits", nominalMajorHits)) != 0) return result;
  if ((result = fit.readIdFloat("NominalMinorRange", nominalMinorRange)) != 0) return result;
  if ((result = fit.readIdFloat("NominalMinorHits", nominalMinorHits)) != 0) return result;
  if ((result = fit.readIdFloat("NominalSensorTime", nominalSensorTime)) != 0) return result;
  if ((result = fit.readIdFloat("NominalSensorRange", nominalSensorRange)) != 0) return result;
  if ((result = fit.readIdFloat("fontScale", fontScale)) != 0) return result;
  if ((result = fit.readIdFloat("fontXOffset", fontXOffset)) != 0) return result;
  if ((result = fit.readIdFloat("fontYOffset", fontYOffset)) != 0) return result;
  if ((result = fit.readIdULong("fontColor", fontColor)) != 0) return result;
  if (nominalDamage == 0.0f) {
    explosionDelay = nullptr;
    explosionOffsetY = nullptr;
    explosionOffsetX = nullptr;
  } else {
    if ((result = fit.readIdLong("NumExplosions", numExplosions)) != 0) return result;
    const int32_t count = numExplosions;
    const uint32_t size = uint32_t(count) * 4;
    explosionOffsetX = static_cast<float*>(systemHeap->malloc(size));
    explosionOffsetY = static_cast<float*>(systemHeap->malloc(size));
    explosionDelay = static_cast<float*>(systemHeap->malloc(size));
    char key[52];
    for (int32_t i = 0; i < count; i++) {
      std::snprintf(key, sizeof key, "ExplosionDelay%d", i);
      if ((result = fit.readIdFloat(key, explosionDelay[i])) != 0) return result;
      std::snprintf(key, sizeof key, "ExplosionOffsetX%d", i);
      if ((result = fit.readIdFloat(key, explosionOffsetX[i])) != 0) return result;
      std::snprintf(key, sizeof key, "ExplosionOffsetY%d", i);
      if ((result = fit.readIdFloat(key, explosionOffsetY[i])) != 0) return result;
    }
    if ((result = fit.readIdLong("ExplosionsPerExplosion", explosionsPerExplosion)) != 0) return result;
    if ((result = fit.readIdLong("ExplosionRandomOffsetX", explosionRandomOffsetX)) != 0) return result;
    if ((result = fit.readIdLong("ExplosionRandomOffsetY", explosionRandomOffsetY)) != 0) return result;
    if (fit.readIdLong("MinArtilleryHeadRange", minArtilleryHeadRange) != 0) minArtilleryHeadRange = 5;
  }
  FullPathFileName name;
  name.init(shapesPath, spriteName, ".shp");
  File file;
  if ((result = file.open(name.fullName, READ, 50)) != 0) return result;
  const uint32_t size = file.fileSize();
  shape = spriteManager->mallocShapeRAM(size);
  if (shape == nullptr) {
    spriteManager->dumpLRU(size);
    shape = spriteManager->mallocShapeRAM(size);
    if (shape == nullptr) return int32_t(0xdefd0001);
  }
  file.read(shape, int32_t(size));
  file.close();
  shapeHold.hold(shape, size);  // FIX (A): the VFX reads only registered tables
  return ObjectType::init(&fit);
}

// MCX.EXE 2.99.7.2601 @ 0x00650bc0 ?createInstance@CameraDroneType@@UAEPAVBaseObject@@XZ (CameraDroneType::createInstance)
GameObject* CameraDroneType::createInstance() {
  auto* drone = new (0xc4) CameraDrone;
  if (drone == nullptr) return nullptr;
  drone->BaseObject::init();
  drone->GameObject::init();
  drone->BigGameObject::init();
  drone->frame = {UnitX, UnitY, UnitZ};
  drone->direction = -1;
  drone->targetCol = -1;
  drone->targetRow = -1;
  drone->appearance = nullptr;
  drone->step = 1;
  drone->startTime = -1.0f;
  drone->velocity = 0;
  drone->health = 0;
  if (drone->init(this) != 0) return nullptr;
  drone->field08 = int32_t(NextIdNumber++);
  return drone;
}

// MCX.EXE 2.99.7.2601 @ 0x00650e90 ?handleDestruction@CameraDroneType@@UAEHPAVGameObject@@0@Z (CameraDroneType::handleDestruction)
int32_t CameraDroneType::handleDestruction(GameObject* collidee, GameObject*) {
  collidee->status = 2;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00650dd0 ?init@CameraDroneType@@UAEJPAVFile@@K@Z (CameraDroneType::init)
int32_t CameraDroneType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("General")) != 0) return result;
  if ((result = fit.readIdFloat("maxVelocity", maxVelocity)) != 0) return result;
  if ((result = fit.readIdLong("maxDamage", maxDamage)) != 0) return result;
  if (fit.readIdLong("BRValue", brValue) != 0) brValue = 0;
  result = ObjectType::init(&fit);
  extentRadius = -1.0f;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x0066e23f (GroundVehicle::update, Artillery::update: scenario 0x00809404 +0x278)
float scenarioDroneSightRange() {
  if (events.scenario == nullptr) return 0.0f;  // FIX (A): docs/fixes.md (scenarioDroneSightRange)
  return events.scenario->sightRange;
}
