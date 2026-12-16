// The original's L:\mcx\Object\bridge.cpp: walls, bridges and forests (MiscTerrainObject) and their type.
// docs/bridges.md.
#include "Object/bridge.h"

#include <cmath>
#include <cstring>

#include "Camera/camera.h"
#include "Color/Color.h"
#include "Engine/ceglist.h"
#include "Engine/cepoly.h"
#include "Engine/elements.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/bldng.h"
#include "Object/fire.h"
#include "Object/object.h"
#include "Object/objevnt.h"
#include "Object/terrobj.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrtxm.h"
#include "Vfx/canvas.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "network/multplyr.h"
#include "crt/x87trig.h"

int32_t cellArray[9];

namespace {

int32_t multiplayer() { return inNetworkGame() ? 1 : 0; }
int32_t multiplayerServer() { return isNetworkServer() ? 1 : 0; }

// FIX (A): no map, or a tile off it (a block or vertex outside the map): none; the original read and wrote past
MapTile* tileUnder(const vector_3d& at, int32_t& tileRow, int32_t& tileCol) {
  tileRow = tileCol = 0;
  if (GameMap == nullptr || GameMap->map == nullptr) return nullptr;
  int32_t cellRow, cellCol;
  GameMap->worldToMapPos(at, tileRow, tileCol, cellRow, cellCol);
  if (tileRow < 0 || tileRow >= GameMap->height || tileCol < 0 || tileCol >= GameMap->width) return nullptr;
  return &GameMap->map[GameMap->width * tileRow + tileCol];
}
MapTile* tileUnder(const vector_3d& at) {
  int32_t row, col;
  return tileUnder(at, row, col);
}

int32_t passableCells(uint32_t word0) {
  int32_t count = 0;
  for (int32_t k = 0; k < 9; ++k) count += int32_t((word0 & (0x4000u << (2 * k))) >> (2 * k + 0xe));
  return count;
}
void setCells(MapTile* tile, uint32_t passable) {
  for (int32_t k = 0; k < 9; ++k) {
    const uint32_t shift = uint32_t(2 * k);
    tile->word0 = (passable << (shift + 0xe)) | (~(0x4000u << shift) & tile->word0);
    tile->word0 = (~(0x8000u << shift) & tile->word0) | (1u << (shift + 0xf));
  }
}
void openForestCells(MapTile* tile) {
  for (int32_t k = 0; k < 9; ++k) {
    const uint32_t shift = uint32_t(2 * k);
    if ((tile->word0 & 0x7f) != 0x29 && (tile->word0 & 0x7f) != 0x2a)
      tile->word0 = (1u << (shift + 0xe)) | (~(0x4000u << shift) & tile->word0);
    tile->word0 = (1u << (shift + 0xf)) | (~(0x8000u << shift) & tile->word0);
  }
}
void setOverlay(int32_t block, int32_t vertex, int32_t tile) {
  if (land != nullptr) land->setOverlayTile(block, vertex, tile);  // FIX (A): no terrain
  Terrain::forceRedraw = 1;
}
int32_t overlayOf(int32_t block, int32_t vertex) {
  return land != nullptr ? land->getOverlayTile(block, vertex) : 0;  // FIX (A): no terrain
}
bool kindLevel(const MiscTerrainObjectType* type, int32_t kind, int32_t& level) {
  switch (kind) {
    case 5: level = int32_t(type->bridgeDmgLevel); return true;
    case 6: level = int32_t(type->forestDmgLevel); return true;
    case 7: level = int32_t(type->wallDmgLevel); return true;
    case 8: level = int32_t(type->mediumWallDmgLevel); return true;
    case 9: level = int32_t(type->lightWallDmgLevel); return true;
    default: return false;
  }
}

}

// MCX.EXE 2.99.7.2601 @ 0x00653740 ?createInstance@MiscTerrainObjectType@@UAEPAVBaseObject@@XZ (MiscTerrainObjectType::createInstance)
// +0x44, +0x48
GameObject* MiscTerrainObjectType::createInstance() {
  auto* object = new (0x58) MiscTerrainObject;
  if (object == nullptr) return nullptr;
  object->BaseObject::init();
  object->GameObject::init();
  object->justCreated = 1;
  object->vertexNumber = 0;
  object->blockNumber = 0;
  object->kind = -1;
  object->fire = nullptr;
  object->destroyed = 0;
  if (object->init(this) != 0) return nullptr;
  object->field08 = int32_t(NextIdNumber++);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x00653b60 ?handleCollision@MiscTerrainObjectType@@UAEHPAVGameObject@@0@Z (MiscTerrainObjectType::handleCollision)
int32_t MiscTerrainObjectType::handleCollision(GameObject* collidee, GameObject* collider) {
  auto* wall = dynamic_cast<MiscTerrainObject*>(collidee);
  if (wall == nullptr || wall->kind != 9) return 1;  // (FIX (A): another class's +0x4c isn't its kind)
  const int32_t cls = collider->objectClass;
  if (cls <= 1 || cls >= 4) return 1;
  _WeaponShotInfo shot;
  shot.init(collider, -1, 250.0f, 0, 0.0f);
  if (!multiplayer()) {
    collidee->handleWeaponHit(&shot, 0);
  } else if (multiplayerServer()) {
    collidee->handleWeaponHit(&shot, 1);
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006538b0 ?init@MiscTerrainObjectType@@UAEJPAVFile@@K@Z (MiscTerrainObjectType::init)
int32_t MiscTerrainObjectType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("BridgeData")) != 0) return result;
  if ((result = fit.readIdULong("WallDmgLevel", wallDmgLevel)) != 0) return result;
  if (fit.readIdULong("MediumWallDmgLevel", mediumWallDmgLevel) != 0) mediumWallDmgLevel = wallDmgLevel >> 1;
  if (fit.readIdULong("LightWallDmgLevel", lightWallDmgLevel) != 0) lightWallDmgLevel = lightWallDmgLevel >> 1;
  if ((result = fit.readIdULong("BridgeDmgLevel", bridgeDmgLevel)) != 0) return result;
  if ((result = fit.readIdULong("ForestDmgLevel", forestDmgLevel)) != 0) return result;
  if ((result = fit.readIdULong("WallFireFX", wallFireFX)) != 0) return result;
  if ((result = fit.readIdULong("BridgeFireFX", bridgeFireFX)) != 0) return result;
  if ((result = fit.readIdULong("ForestFireFX", forestFireFX)) != 0) return result;
  if ((result = fit.readIdULong("BlownEffectId", blownEffectId)) != 0) return result;
  if ((result = fit.readIdULong("NormalEffectId", normalEffectId)) != 0) return result;
  if ((result = fit.readIdULong("DamageEffectId", damageEffectId)) != 0) return result;
  char edges[252];
  if ((result = fit.readIdString("ForestEdges", edges, 249)) != 0) return result;
  if (Terrain::terrainTiles->notDefaultTiles == 1) std::strcat(edges, "x");
  FullPathFileName name;
  name.init(spritePath, edges, ".shp");
  File file;
  if ((result = file.open(name.fullName, READ, 50)) == 0) {
    const uint32_t size = file.fileSize();
    uint8_t* data = typeHeapMalloc(size);
    forestEdges = data;
    Assert(data != nullptr, 0, " No RAM for Forest Edge Shapes ");
    file.read(data, int32_t(size));
    file.close();
    // FIX (A): the VFX reads only registered tables (its block stays in the heap, as the original's; the heap's
    if (data != nullptr) sprites::registerTable(data, size);
    result = ObjectType::init(&fit);
  }
  return result;
}


// MCX.EXE 2.99.7.2601 @ 0x00654cf0 ?init@MiscTerrainObject@@UAEJPAVObjectType@@@Z (MiscTerrainObject::init)
int32_t MiscTerrainObject::init(ObjectType* type) {
  const int32_t result = GameObject::init(type);
  if (result != 0) return result;
  justCreated = 1;
  field24 = 0;
  objectClass = 0x18;
  damage = 0.0f;
  alignment = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00653bf0 ?update@MiscTerrainObject@@UAEJXZ (MiscTerrainObject::update)
int32_t MiscTerrainObject::update() {
  if (justCreated == 0) return 1;
  const int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  justCreated = 0;
  overlaySet = 0;
  field24 = 1;
  if (vbs == 0 || bms == 0) return 1;  // FIX (A): no terrain: the original divided by 0
  const int32_t row = vertexNumber / vbs;
  const double mbs = Terrain::metersBlockSide;
  double x = double(blockNumber % bms - bms / 2) * mbs;
  float y = float(double(bms / 2 - blockNumber / bms) * mbs);
  if ((bms & 1) != 0) {
    const double half = double(float(mbs * 0.5));
    x = x - half;
    y = float(half + double(y));
  }
  x = x + double(vertexNumber % vbs) * double(Terrain::metersPerVertex);
  y = float(double(y) - double(row) * double(Terrain::metersPerVertex));
  position.y = y;
  const double dist = 60.0;
  const double r = (60.0 - std::atan2(0.0, 1.0) * 57.2957795132) * 0.0174532925199;
  const float along = float(crtSin(r) * double(float(dist)) / crtSin(1.047197551194));
  position.x = float(x);
  const float elevation = land != nullptr ? land->getTerrainElevation(position) : 0.0f;  // FIX (A): no terrain
  position.x = float(crtCos(r) * double(float(dist)) + crtCos(1.047197551194) * double(along) + double(position.x));
  position.y = float(double(position.y) - double(along));
  position.z = elevation;
  const MapTile* tile = tileUnder(position);
  if (tile == nullptr) return 1;
  auto* type = static_cast<MiscTerrainObjectType*>(objectType);
  switch (kind) {
    case 5:
      for (int32_t k = 0; k < 9; ++k) {
        if (((tile->word0 & (0x4000u << (2 * k))) >> (2 * k + 0xe)) == 0) {
          status = 2;
          damage = float(int32_t(type->bridgeDmgLevel));
        }
      }
      return 1;
    case 6:
      if (passableCells(tile->word0) != 9) return 1;
      damage = float(int32_t(type->forestDmgLevel));
      break;
    case 7:
    case 8:
    case 9:
      if (passableCells(tile->word0) != 9) return 1;
      damage = float(int32_t(type->wallDmgLevel));
      break;
    default:
      return 1;
  }
  status = 2;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00653e60 ?handleEvent@MiscTerrainObject@@UAEJPAVObjectEvent@@@Z (MiscTerrainObject::handleEvent)
int32_t MiscTerrainObject::handleEvent(ObjectEvent* event) {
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

// MCX.EXE 2.99.7.2601 @ 0x00653ec0 ?getScreenPos@MiscTerrainObject@@QAE?AVvector_2d@@XZ (MiscTerrainObject::getScreenPos)
vector_2d MiscTerrainObject::getScreenPos() {
  vector_2d screen{};
  if (eye != nullptr) eye->vertexProject(blockNumber, vertexNumber, screen);  // FIX (A): no camera
  return screen;
}

// MCX.EXE 2.99.7.2601 @ 0x00653f00 ?render@MiscTerrainObject@@UAEXXZ (MiscTerrainObject::render)
void MiscTerrainObject::render() {
  if (fire == nullptr && destroyed != 0) {
    if (MapTile* tile = tileUnder(position)) {
      switch (kind) {
        case 5: setCells(tile, 0); break;
        case 6: openForestCells(tile); break;
        case 7:
        case 8:
        case 9: setCells(tile, 1); break;
        default: break;
      }
    }
  }
  if (eye == nullptr) return;  // FIX (A): no camera
  vector_2d screen{};
  if (eye->vertexProject(blockNumber, vertexNumber, screen) == 0 || isRevealed() == 0) return;
  if ((selected == -1 || selected == 1) && uint8_t(status) != 2) drawBars(screen);
  if (kind != 6) return;
  const int32_t overlay = overlayOf(blockNumber, vertexNumber);
  int32_t edge;
  if (overlay < 0xd0e) {
    edge = overlay - 0xd0a;
  } else {
    if (overlay >= 0xd6e || overlay - 0xd66 < 0) return;
    edge = overlay - 0xd62;
  }
  if (edge < 0) return;
  const int32_t corners = seenCorners(vertexRow(blockNumber, vertexNumber), vertexCol(blockNumber, vertexNumber));
  uint8_t* haze = nullptr;
  if (corners != 4 && gamePalette != nullptr) {  // FIX (A): no palette
    const int32_t level = eye->hazeLevel, add = eye->hazeInc * corners;
    haze = gamePalette->getHazePalette(level < 0 && add + level > 0 ? 0 : level + add);
  }
  int32_t frame = edge * 2, depth = 0x3a;
  if (eye->cameraScale == 1) {
    frame++;
    depth = 0x1d;
    if (Terrain::terrainTiles != nullptr && Terrain::terrainTiles->notDefaultTiles == 0) {
      screen.x = float(double(screen.x) + 79.0);
      screen.y = float(double(screen.y) + 29.0);
    }
  }
  if (ElementList == nullptr) return;  // FIX (A): no draw list
  ElementList->openGroup(crt_ftol(-double(screen.y) - double(depth)), 1);
  auto* element = new VFXElement(static_cast<MiscTerrainObjectType*>(objectType)->forestEdges, screen.x, screen.y,
                                 frame, 0, haze, 1, 0);
  std::strcpy(element->name, "terobj");
  ElementList->add(element);
}

// MCX.EXE 2.99.7.2601 @ 0x00654340 ?drawBars@MiscTerrainObject@@QAEXVvector_2d@@@Z (MiscTerrainObject::drawBars)
void MiscTerrainObject::drawBars(vector_2d screen) {
  if (eye == nullptr || ElementList == nullptr) return;  // FIX (A): no camera or draw list
  const float s = eye->cameraScale == 1 ? 0.5f : 1.0f;
  const double lift = double(s) * 6.0;
  const float width = float(double(s) * 38.0f);
  const float height = float(double(s) * 4.0f);
  const float top = float((double(screen.y) - lift) - double(height));
  const float left = float(std::floor(double(screen.x) - double(width) * 0.5f));
  int32_t dmg = int16_t(crt_ftol(std::floor(double(getDamage()))));
  int32_t level = 0;
  if (kindLevel(static_cast<MiscTerrainObjectType*>(getObjectType()), kind, level) && dmg > level) dmg = level;
  const double share = 1.0 - double(dmg) / double(level);
  int32_t color = 0x101;
  if (!(share >= 0.5)) color = !(share > 0.2) ? 0x103 : 0x102;
  float fill = float(share * double(width));
  if (!(share * double(width) >= 1.0) && share > 0.001) fill = 1.0f;
  ElementList->openGroup(-50000, 1);
  PolyElementData data{};  // FIX (A): the fields the original leaves as stack bytes cleared (the draw reads none)
  data.statusBar = 1;
  data.statusBarColor = color;
  data.vertices[0].vx = uint32_t(int32_t(int16_t(crt_ftol(std::floor(double(left) - 1.0)))));
  data.vertices[0].vy = uint32_t(int32_t(int16_t(crt_ftol(std::floor(double(top) - 1.0)))));
  data.vertices[1].vx = uint32_t(int32_t(int16_t(crt_ftol(std::floor((double(left) + width) + 1.0)))));
  data.vertices[1].vy = uint32_t(int32_t(int16_t(crt_ftol(std::floor((double(top) + height) + 1.0)))));
  data.statusBarFill = int16_t(crt_ftol(std::floor(double(fill))));
  if (data.statusBarFill <= 0) return;
  ElementList->add(new PolygonElement(&data, -50000));
}

// MCX.EXE 2.99.7.2601 @ 0x00654660 ?setDamage@MiscTerrainObject@@UAEXM@Z (MiscTerrainObject::setDamage)
// The damage; reaching its kind's DmgLevel the first time destroys it: its overlay changed (a bridge to 0xf, a
// forest to 4 or 8, a wall to 0x13), the terrain redrawn, its tile's overlay byte changed and its cells set: a
void MiscTerrainObject::setDamage(float newDamage) {
  if (newDamage < damage || newDamage > damage) damage = newDamage;
  auto* type = static_cast<MiscTerrainObjectType*>(objectType);
  int32_t level = 0;
  if (!kindLevel(type, kind, level)) return;
  if (double(level) > double(damage)) return;
  if (overlaySet != 0) return;
  int32_t tile = 0x13;
  if (kind == 5) {
    tile = 0xf;
  } else if (kind == 6) {
    const int32_t was = overlayOf(blockNumber, vertexNumber);
    tile = was < 0xd0a || was > 0xd0d ? 8 : 4;
  } else {
    overlayOf(blockNumber, vertexNumber);
  }
  setOverlay(blockNumber, vertexNumber, tile);
  overlaySet = 1;
  destroyed = 1;
  status = 2;
  int32_t tileRow, tileCol;
  MapTile* cell = tileUnder(position, tileRow, tileCol);
  if (cell == nullptr) return;
  switch (kind) {
    case 5: {
      const uint32_t was = cell->word1 & 0x7f;
      if (was == 0x25 || was == 0x27 || was == 0x37 || was == 0x39) cell->word1 = (cell->word1 & ~0x7fu) | (was + 1);
      // FIX (A): no long-range map (only in tests): no area to close; the original read through 0.
      const int32_t area = GlobalMoveMap != nullptr ? GlobalMoveMap->calcArea(tileRow, tileCol) : 0;
      if (area <= -1) {
        Fatal(0, "Bad Global Area to close");
      } else if (GlobalMoveMap != nullptr) {
        GlobalMoveMap->closeArea(area);  // 0x006c08c0
      }
      setCells(cell, 0);
      return;
    }
    case 6:
      cell->word1 = (cell->word1 & ~0x7fu) | 0x3f;
      openForestCells(cell);
      return;
    default:
      cell->word1 = (cell->word1 & ~0x7fu) | 0x3d;
      if (fire == nullptr) setCells(cell, 1);
      return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00654d30 ?lightOnFire@MiscTerrainObject@@QAEXM@Z (MiscTerrainObject::lightOnFire)
void MiscTerrainObject::lightOnFire(float time) {
  _WeaponShotInfo shot;
  shot.init(nullptr, -1, 1.0f, 0, 0.0f);
  if (!multiplayer()) {
    handleWeaponHit(&shot, 0);
  } else if (multiplayerServer()) {
    handleWeaponHit(&shot, 1);
  }
  if (fire != nullptr) {
    if (Fire* f = asFire(fire)) f->addTimeLeftToBurn(time);  // FIX (A): only a fire's (ForestFireFX another type)
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00654da0 ?clearLineOfFire@MiscTerrainObject@@UAEXXZ (MiscTerrainObject::clearLineOfFire)
void MiscTerrainObject::clearLineOfFire() {
  MapTile* tile = tileUnder(position);
  if (tile == nullptr) return;
  for (int32_t k = 0; k < 9; ++k) {
    const uint32_t shift = uint32_t(2 * k), mask = 0x8000u << shift;
    cellArray[k] = int32_t((tile->word0 & mask) >> (shift + 0xf));
    tile->word0 = (~mask & tile->word0) | (1u << (shift + 0xf));
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00654e40 ?restoreLineOfFire@MiscTerrainObject@@UAEXXZ (MiscTerrainObject::restoreLineOfFire)
void MiscTerrainObject::restoreLineOfFire() {
  MapTile* tile = tileUnder(position);
  if (tile == nullptr) return;
  for (int32_t k = 0; k < 9; ++k) {
    const uint32_t shift = uint32_t(2 * k);
    tile->word0 = (uint32_t(cellArray[k]) << (shift + 0xf)) | (~(0x8000u << shift) & tile->word0);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00654ed0 ?handleWeaponHit@MiscTerrainObject@@UAEJPAU_WeaponShotInfo@@H@Z (MiscTerrainObject::handleWeaponHit)
int32_t MiscTerrainObject::handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) {
  if (shot == nullptr) return 0;
  if (addMultiplayChunk != 0) sendWeaponHitChunk(this, shot, 0);
  if (destroyed != 0) return 0;
  auto* type = static_cast<MiscTerrainObjectType*>(objectType);
  const float total = float(double(getDamage()) + shot->damage);
  int32_t level = 0;
  const bool reached = kindLevel(type, kind, level) && !(double(level) > double(total));
  if (reached) {
    type->createExplosion(position, 0.0f, 0.0f);
    status = 2;
    if (kind == 9 && soundSystem != nullptr) soundSystem->playDigitalSample(0x48, 1, this, 0, 0);  // FIX (A): no sound system
  }
  if (kind == 6) {
    if (fire == nullptr) {
      if (GameObject* made = createObject(int32_t(type->forestFireFX))) {
        made->setPosition(position);
        fire = made;
        made->setPotentialContact(3);
        // FIX (A): the owner written only into a fire (another class's +0xa0 isn't its owner).
        if (Fire* f = asFire(made)) f->owner = this;
        made->setTonnage(40.0f);
        made->update();
      }
    }
    if (fire != nullptr) {
      if (Fire* f = asFire(fire)) f->addTimeLeftToBurn(1.0f);  // FIX (A): as lightOnFire's
    }
  }
  setDamage(total);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00655090 ?isRevealed@MiscTerrainObject@@UAEHXZ (MiscTerrainObject::isRevealed)
int32_t MiscTerrainObject::isRevealed() {
  return seenCorners(vertexRow(blockNumber, vertexNumber), vertexCol(blockNumber, vertexNumber)) != 0 ? 1 : 0;
}
