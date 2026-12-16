// The original's L:\mcx\Object\terrobj.cpp: terrain objects and their type. docs/fire.md.
#include "Object/terrobj.h"

#include <cmath>
#include <cstdint>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Color/Color.h"
#include "Engine/bitflag.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/collsn.h"
#include "Object/fire.h"
#include "Object/object.h"
#include "Object/objevnt.h"
#include "Object/team.h"
#include "Object/wchunk.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "gui/events.h"
#include "network/multplyr.h"
#include "sprite/actor.h"
#include "crt/x87trig.h"

namespace {

int32_t multiplayer() { return inNetworkGame() ? 1 : 0; }
int32_t multiplayerServer() { return isNetworkServer() ? 1 : 0; }

}


void placeOnVertex(vector_3d& position, int32_t block, int32_t vertex, float px, double py) {
  const int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  if (vbs == 0 || bms == 0) return;  // FIX (A): no terrain: the original divided by 0
  const float mbs = Terrain::metersBlockSide, mpv = Terrain::metersPerVertex;
  const int32_t half = bms / 2;
  double x = double(block % bms - half) * mbs;
  float y = float(double(half - block / bms) * mbs);
  if (bms & 1) {
    const double h = double(mbs) * 0.5f;
    x -= h;
    y = float(h + y);
  }
  x += double(vertex % vbs) * mpv;
  y = float(double(y) - double(vertex / vbs) * mpv);
  const double angle = py == 0.0 ? 90.0 : std::atan(double(px) / py) * 57.2957795132;
  const float dist = float(std::sqrt(double(px) * px + py * py));
  const double rad = (60.0 - angle) * 0.0174532925199;
  const float c = float(crtSin(rad) * dist / crtSin(1.047197551194));
  position.y = y;
  position.x = float(x);
  const float elevation = land != nullptr ? land->getTerrainElevation(position) : 0.0f;  // FIX (A): no terrain
  position.x = float(crtCos(rad) * dist + crtCos(1.047197551194) * c + position.x);
  position.y = float(double(position.y) - c);
  position.z = elevation;
}

void mapVertex(int32_t block, int32_t vertex, int32_t& col, int32_t& row, float& x, float& y, float& elevation,
               const char* assertText) {
  const int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  if (vbs == 0 || bms == 0) return;  // FIX (A): no terrain: the original divided by 0
  col = (block % bms) * vbs + vertex % vbs;
  row = (block / bms) * vbs + vertex / vbs;
  const int32_t half = (vbs * bms) >> 1;
  x = float(double(col - half) * Terrain::metersPerVertex);
  y = float(double(half - row) * Terrain::metersPerVertex);
  // FIX (A): no map: the original read its size through 0.
  const bool on = GameMap != nullptr && row > -1 && row < GameMap->height && col > -1 && col < GameMap->width;
  Assert(on, 0, assertText);
  Assert(on, 0, " Map Tile out of bounds ");
  // FIX (A): off the map (the Asserts return) the original read past the map's cells; its cell read as 0 here.
  const uint32_t word0 = on ? GameMap->map[GameMap->width * row + col].word0 : 0;
  const int32_t base = GameMap != nullptr ? GameMap->baseElevation : 0;
  elevation = float(double(uint32_t(int32_t((word0 >> 7) & 0x3f) + base)) * Terrain::metersPerElevLevel);
}

int32_t seenCorners(int32_t row, int32_t col) {
  // FIX (A): no home team: the original read its id through 0.
  ByteFlag* bits =
      homeTeam != nullptr && homeTeam->alignment != -1 ? Terrain::terrainVisibleBits : Terrain::ClanVisibleBits;
  if (bits == nullptr) return 0;  // FIX (A): no visibility map
  int32_t count = 0;
  if (bits->getFlag(uint32_t(row), uint32_t(col)) != 0) count++;
  if (bits->getFlag(uint32_t(row + 1), uint32_t(col)) != 0) count++;
  if (bits->getFlag(uint32_t(row + 1), uint32_t(col + 1)) != 0) count++;
  if (bits->getFlag(uint32_t(row), uint32_t(col + 1)) != 0) count++;
  return count;
}

uint8_t* cornerHaze(int32_t corners) {
  // FIX (A): no camera or palette: the original read through 0.
  if (corners == 0 || corners == 4 || eye == nullptr || gamePalette == nullptr || eye->hazeLevel == 0x7fff)
    return nullptr;
  const int32_t level = eye->hazeLevel, add = eye->hazeInc * corners;
  return gamePalette->getHazePalette(level < 0 && add + level > 0 ? 0 : level + add);
}

void drawExtentEllipse(const vector_3d& position, const vector_2d& axes) {
  if (eye == nullptr || ElementList == nullptr) return;  // FIX (A): no camera or list
  const vector_3d eyeAt = eye->position;
  const double scale = eye->cameraScale == 1 ? 0.5 : 1.0;
  const double dx = double(position.x) - eyeAt.x;
  const float dy = position.y - eyeAt.y;
  const float dz = position.z - eyeAt.z;
  const float x = float(dx * scale);
  const float y = float(double(dy) * scale);
  const double z = scale * dz;
  vector_2d center;
  center.x = float(double(y) * eye->projCos + double(x) * eye->projCos + eye->halfWidth);
  center.y = float(((double(x) * eye->projSin + eye->halfHeight) - double(y) * eye->projSin) - z);
  ElementList->openGroup(-50000, 1);
  ElementList->add(new EllipseElement(center, axes, 0xfe, -50000));
}


// MCX.EXE 2.99.7.2601 @ 0x006984c0 ?setTerrainPosition@TerrainObject@@UAEXAAVvector_2d@@0@Z (TerrainObject::setTerrainPosition)
void TerrainObject::setTerrainPosition(const vector_2d& offset, const vector_2d& place) {
  pixelOffsetX = crt_ftol(offset.x);
  pixelOffsetY = crt_ftol(offset.y);
  auto* type = static_cast<TerrainObjectType*>(objectType);
  if (type->basePixelOffsetX != 0) pixelOffsetX = type->basePixelOffsetX;
  if (type->basePixelOffsetY != 0) pixelOffsetY = type->basePixelOffsetY;
  vertexNumber = crt_ftol(place.x);
  blockNumber = crt_ftol(place.y);
}

// MCX.EXE 2.99.7.2601 @ 0x006987f0 ?isVisible@TerrainObject@@QAEHPAVCamera@@@Z (TerrainObject::isVisible)
int32_t TerrainObject::isVisible(Camera* camera) {
  if (camera == nullptr || camera->active == 0) return 0;
  int32_t visible = camera->vertexProject(blockNumber, vertexNumber, screenPos);
  if (appearance != nullptr) visible = appearance->recalcBounds(camera);
  if (visible == 0) return 0;
  windowsVisible = events.turn;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00698860 ?update@TerrainObject@@UAEJXZ (TerrainObject::update)
int32_t TerrainObject::update() {
  if (justCreated == 0) return 1;
  justCreated = 0;
  auto* type = static_cast<TerrainObjectType*>(objectType);
  const float px = type->collisionOffsetX != 0 ? float(type->collisionOffsetX) : float(pixelOffsetX);
  const double py = type->collisionOffsetY != 0 ? double(float(type->collisionOffsetY)) : double(pixelOffsetY);
  placeOnVertex(position, blockNumber, vertexNumber, px, py);
  mapVertex(blockNumber, vertexNumber, tileCol, tileRow, tileX, tileY, tileElevation,
            " terrobj MapTile Out of Bounds ");
  if (!(type->extentRadius >= 0.0f) && appearance != nullptr) {  // FIX (A): no appearance
    appearance->field08 = 1;
    appearance->update();
    appearance->recalcBounds(eye);
    const double dx = double(appearance->upperLeftX) - appearance->lowerRightX;
    const double dy = double(appearance->upperLeftY) - appearance->lowerRightY;
    const float extent = float(std::sqrt(dx * dx + dy * dy) / worldUnitsPerMeter * 2.0);
    if (!(double(CollisionSystem::gridRadius) >= extent))
      Fatal(uint32_t(crt_ftol(std::floor(double(extent)))), " Object extent radius TOO large ");
    type->extentRadius = extent;
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00698be0 ?handleEvent@TerrainObject@@UAEJPAVObjectEvent@@@Z (TerrainObject::handleEvent)
// An interface event (type 0): 0x1c and 0x1d select it and let go, 0x1e and 0x1f set and clear field2c.
int32_t TerrainObject::handleEvent(ObjectEvent* event) {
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

// MCX.EXE 2.99.7.2601 @ 0x00698c40 ?render@TerrainObject@@UAEXXZ (TerrainObject::render)
void TerrainObject::render() {
  if (justCreated != 0) return;
  const int32_t visible = isVisible(eye);
  if (appearance != nullptr) {
    appearance->field08 = visible;
    appearance->update();
  }
  if (windowsVisible != events.turn) return;
  const int32_t corners = seenCorners(tileRow, tileCol);
  uint8_t* haze = cornerHaze(corners);
  if (appearance == nullptr) return;  // FIX (A): no appearance: the original wrote through 0
  appearance->table = haze;
  if (justCreated == 0 && corners != 0) {
    appearance->render(0);
    if (fire != nullptr) fire->render();
  }
  if (drawExtents == 0 || eye == nullptr) return;  // FIX (A): no camera
  const float radius = objectType->extentRadius;
  vector_2d axes{float(eye->projCos * radius), float(eye->projSin * radius)};
  if (eye->cameraScale == 1) axes = {float(axes.x * 0.5f), float(axes.y * 0.5f)};
  drawExtentEllipse(position, axes);
}

// MCX.EXE 2.99.7.2601 @ 0x00698f30 ?destroy@TerrainObject@@UAEXXZ (TerrainObject::destroy)
void TerrainObject::destroy() {
  delete appearance;
  appearance = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00698f60 ?init@TerrainObject@@UAEJPAVObjectType@@@Z (TerrainObject::init)
int32_t TerrainObject::init(ObjectType* type) {
  int32_t result = GameObject::init(type);
  if (result != 0) return result;
  justCreated = 1;
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return int32_t(0xdcdc0007);
  appearance = new VFXAppearance;
  if (appearance == nullptr) return int32_t(0xdcdc0008);
  if ((appType->appearanceNum & 0xff000000u) != 0x2000000u) return int32_t(0xdcdc0009);
  result = appearance->init(appType, this);
  if (result != 0) return result;
  objectClass = 0x16;
  auto* own = static_cast<TerrainObjectType*>(objectType);
  if (own->extentRadius > 0.0f) field24 = 1;
  if (own->dmgLevel == 0) {
    field24 = 0;
    status = 2;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00699080 ?lightOnFire@TerrainObject@@QAEXM@Z (TerrainObject::lightOnFire)
void TerrainObject::lightOnFire(float time) {
  if (fire == nullptr && objectType->explosionObject != -1) {
    GameObject* made = createObject(objectType->explosionObject);
    if (made != nullptr) {
      fire = made;
      made->setPotentialContact(3);
      if (Fire* f = asFire(made)) f->owner = this;
      made->setTonnage(40.0f);
      made->setPosition(position);
    }
  }
  if (fire != nullptr) {
    if (Fire* f = asFire(fire)) f->addTimeLeftToBurn(time);
    onFire = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00699110 ?handleWeaponHit@TerrainObject@@UAEJPAU_WeaponShotInfo@@H@Z (TerrainObject::handleWeaponHit)
int32_t TerrainObject::handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) {
  if (shot == nullptr) return 0;
  if (addMultiplayChunk != 0) sendWeaponHitChunk(this, shot, 0);
  double total = double(getDamage()) + shot->damage;
  const float level = float(int32_t(static_cast<TerrainObjectType*>(objectType)->dmgLevel));
  if (total > level) total = level;
  setDamage(crt_ftol(total));
  if (onFire == 0) {
    if (objectType->explosionObject != -1) lightOnFire(10.0f);
  } else {
    lightOnFire(2.0f);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00698400 ?createInstance@TerrainObjectType@@UAEPAVBaseObject@@XZ (TerrainObjectType::createInstance)
GameObject* TerrainObjectType::createInstance() {
  auto* object = new (0xd0) TerrainObject;
  if (object == nullptr) return nullptr;
  object->BaseObject::init();
  object->GameObject::init();
  object->BigGameObject::init();
  object->justCreated = 1;
  object->appearance = nullptr;
  object->pixelOffsetY = 0;
  object->pixelOffsetX = 0;
  object->vertexNumber = 0;
  object->blockNumber = 0;
  object->fire = nullptr;
  object->field9c = 0;
  object->onFire = 0;
  object->fieldA0 = 500000;
  if (object->init(this) != 0) return nullptr;
  object->field08 = int32_t(NextIdNumber++);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x00698770 ?handleCollision@TerrainObjectType@@UAEHPAVGameObject@@0@Z (TerrainObjectType::handleCollision)
int32_t TerrainObjectType::handleCollision(GameObject* collidee, GameObject* collider) {
  if (!multiplayer() || multiplayerServer()) {
    const int32_t cls = collider->objectClass;
    if (cls < 8 && cls != 7) {
      _WeaponShotInfo shot;
      shot.init(nullptr, -1, 10.0f, 0, 0.0f);
      collidee->handleWeaponHit(&shot, multiplayer());
    }
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006985d0 ?init@TerrainObjectType@@UAEJPAVFile@@K@Z (TerrainObjectType::init)
int32_t TerrainObjectType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("TerrainObjectData")) != 0) return result;
  if ((result = fit.readIdULong("DmgLevel", dmgLevel)) != 0) return result;
  if (fit.readIdLong("BasePixelOffsetX", basePixelOffsetX) != 0) basePixelOffsetX = 0;
  if (fit.readIdLong("BasePixelOffsetY", basePixelOffsetY) != 0) basePixelOffsetY = 0;
  if (fit.readIdLong("CollisionOffsetX", collisionOffsetX) != 0) collisionOffsetX = 0;
  if (fit.readIdLong("CollisionOffsetY", collisionOffsetY) != 0) collisionOffsetY = 0;
  if (fit.readIdLong("SetImpassable", setImpassable) != 0) setImpassable = 0;
  if (fit.readIdLong("XImpasse", xImpasse) != 0) xImpasse = 0;
  if (fit.readIdLong("YImpasse", yImpasse) != 0) yImpasse = 0;
  float extent = 0.0f;
  if (fit.readIdFloat("ExtentRadius", extent) != 0) extent = -1.0f;
  if (fit.readIdFloat("ExplosionRadius", explosionRadius) != 0) explosionRadius = 0.0f;
  if (fit.readIdFloat("ExplosionDamage", explosionDamage) != 0) explosionDamage = 0.0f;
  result = ObjectType::init(&fit);
  extentRadius = extent;
  return result;
}
