#include "sprite/bactor.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "Camera/camera.h"
#include "crt/x87cmp.h"
#include "Engine/ceglist.h"
#include "Engine/cepoly.h"
#include "Engine/elements.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Object/objstandin.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "Vfx/vfx.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "sprite/sprtmgr.h"
#include "sprite/vfxshape.h"

// MCX.EXE 2.99.7.2601 @ 0x00639d50 ?init@VFXBuildingAppearanceType@@UAEJPAVFile@@KJ@Z (VFXBuildingAppearanceType::init)
int32_t VFXBuildingAppearanceType::init(PacketFile* file, uint32_t size, int32_t keepIt) {
  const int32_t result = loadIniFile(file, size);
  if (result != 0) return result;
  keep = keepIt;
  numShapes = uint32_t(spriteManager->getShapePackets(appearanceNum & 0xffffff));
  if (!shapes.make(spriteManager->dataHeap, numShapes * 4)) return -0x4152fffe;
  for (uint32_t i = 0; i < (numShapes & 0x3fffffff); ++i) shapes.words[i] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00639dd0 ?removeShape@VFXBuildingAppearanceType@@UAEXPAVShape@@@Z (VFXBuildingAppearanceType::removeShape)
void VFXBuildingAppearanceType::removeShape(Shape* shape) {
  for (int32_t i = 0; i < int32_t(numShapes); ++i) {
    if (shapes[i] == shape) shapes.set(i, nullptr);
  }
  for (AppearanceUser* u = usersHead; u != nullptr; u = u->next) {
    auto* a = static_cast<VFXBuildingAppearance*>(u->appearance);
    if (a->currentShape == shape) a->currentShape = nullptr;
    if (a->tileShape == shape) a->tileShape = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00639e20 ?loadIniFile@VFXBuildingAppearanceType@@QAEJPAVFile@@K@Z (VFXBuildingAppearanceType::loadIniFile)
int32_t VFXBuildingAppearanceType::loadIniFile(PacketFile* file, uint32_t size) {
  FitIniFile fit;
  int32_t result = fit.open(file, size, 50);
  if (result != 0) return result;
  result = fit.seekBlock("Main Info");
  if (result == 0) result = fit.readIdULong("NumFrames", numFrames);
  if (result != 0) return result;
  if (fit.seekBlock("AnimationInfo") == 0) {
    result = fit.readIdULong("NumAnimStates", numAnimStates);
    if (result != 0) return result;
    const uint32_t count = numAnimStates;
    animStates = static_cast<BuildingAnimData*>(spriteManager->mallocDataRAM(count * 8));
    if (animStates == nullptr) return -0x4152ffff;
    for (int32_t i = 0; i < int32_t(count); ++i) {
      char name[20];
      std::snprintf(name, sizeof(name), "AnimState%d", i);
      result = fit.seekBlock(name);
      if (result == 0) result = fit.readIdULong("numFrames", animStates[i].numFrames);
      if (result == 0) result = fit.readIdFloat("frameRate", animStates[i].frameRate);
      if (result != 0) return result;
    }
  } else {
    numAnimStates = 0;
    animStates = nullptr;
  }
  fit.close();
  return 0;
}

Shape* VFXBuildingAppearanceType::frameAt(uint32_t packet) {
  Shape* shape = shapes[int32_t(packet)];
  if (shape != nullptr) {
    shape->lastTurnUsed = uint32_t(events.turn);
    return shape;
  }
  dynamicFrameTiming = 0;
  shape = spriteManager->getShapeData(appearanceNum & 0xffffff, packet, events.turn, this, 0);
  shapes.set(int32_t(packet), shape);
  return shape;
}

// MCX.EXE 2.99.7.2601 @ 0x00639fc0 ?getShape@VFXBuildingAppearanceType@@QAEPAVShape@@K@Z (VFXBuildingAppearanceType::getShape)
Shape* VFXBuildingAppearanceType::getShape(uint32_t frame) {
  const uint32_t packet = frame + 0xc;
  if (numShapes <= packet) return nullptr;
  return frameAt(packet);
}

// MCX.EXE 2.99.7.2601 @ 0x0063a030 ?getTileShape@VFXBuildingAppearanceType@@QAEPAVShape@@K@Z (VFXBuildingAppearanceType::getTileShape)
Shape* VFXBuildingAppearanceType::getTileShape(uint32_t tile) {
  if (tile > 9) return nullptr;
  if (numShapes <= tile) return nullptr;
  return frameAt(tile);
}

// MCX.EXE 2.99.7.2601 @ 0x0063a0b0 ?destroy@VFXBuildingAppearanceType@@UAEXXZ (VFXBuildingAppearanceType::destroy)
void VFXBuildingAppearanceType::destroy() {
  for (int32_t i = 0; i < int32_t(numShapes); ++i) {
    spriteManager->clearOwnerAt(shapes.words[i]);
  }
  spriteManager->freeDataRAM(shapes.words);
  shapes.words = nullptr;
  shapes.forget();
}


int32_t VFXBuildingAppearance::init(AppearanceType* t, GameObject* obj) {
  table = nullptr;
  damageSet = 0;
  damageFrame = 0;
  boundsSet = 0;
  field94 = -1;
  VFXAppearance::init(t, obj);
  buildingType = static_cast<VFXBuildingAppearanceType*>(t);
  return 0;
}

uint32_t VFXBuildingAppearance::tile() const {
  // FIX (A): docs/fixes.md (VFXBuildingAppearance::tile).
  const uint32_t block = AppearanceType::blockOf(this);
  if (block == 0) return tileWord;
  uint32_t word;
  std::memcpy(&word, AppearanceTypeList::appearanceHeap->at(block + 0x88), 4);
  return word;
}

void VFXBuildingAppearance::setTile(uint32_t t) {
  const uint32_t block = AppearanceType::blockOf(this);
  if (block == 0) {
    tileWord = t;
    return;
  }
  std::memcpy(AppearanceTypeList::appearanceHeap->at(block + 0x88), &t, 4);
}

int32_t VFXBuildingAppearance::update() {
  if (field08 != 0 && object->isCaptured() && flashed == 0 && flashing == 0) {
    flashing = 1;
    flashTime = 3.0f;
  }
  return 1;
}

void VFXBuildingAppearance::setDamageLvl(uint32_t damage) {
  damageSet = 1;
  damageFrame = damage & 0xf;
  if (damageFrame != 0 && damageFrame >= buildingType->numFrames) damageFrame = buildingType->numFrames - 1;
  if (tile() >= 10) setTile(0);
}

int32_t VFXBuildingAppearance::recalcBounds(Camera* /*camera*/) {
  int32_t result = 0;
  float tileLeft = shapeLeft, tileTop = shapeTop, tileWidth = shapeWidth, tileHeight = shapeHeight;
  if (currentShape != nullptr && currentShape->frameList != nullptr) {
    uint32_t minxy = VFX_shape_minxy(currentShape->frameList, 0);
    shapeLeft = float(int32_t(minxy) >> 16);
    shapeTop = float(int16_t(minxy));
    uint32_t res = VFX_shape_resolution(currentShape->frameList, 0);
    result = int32_t(res);
    shapeWidth = float(int32_t(res) >> 16);
    shapeHeight = float(int16_t(res));
    if (tileShape != nullptr && tileShape->frameList != nullptr) {
      minxy = VFX_shape_minxy(tileShape->frameList, 0);
      tileLeft = float(int32_t(minxy) >> 16);
      tileTop = float(int16_t(minxy));
      res = VFX_shape_resolution(tileShape->frameList, 0);
      result = int32_t(res);
      tileWidth = float(int32_t(res) >> 16);
      tileHeight = float(int16_t(res));
    }
    boundsSet = 1;
  }
  if (eye == nullptr) return result;
  ObjectStandIn* obj = object;
  int32_t offsetX = 0, offsetY = 0;
  const bool building = buildingDrawOffsetOf(obj, offsetX, offsetY);
  const float scale = eye->cameraScale == 1 ? 0.5f : 1.0f;
  const vector_2d pos = obj->getScreenPos(0);
  double x = pos.x;
  float y = pos.y;
  if (building) {
    x = double(offsetX) * scale + x;
    y = float(double(offsetY) * scale + y);
  }
  const double left = double(scale) * shapeLeft + x;
  upperLeftX = float(left);
  const float top = float(double(scale) * shapeTop + y);
  upperLeftY = top;
  lowerRightX = float(double(scale) * shapeWidth + left);
  lowerRightY = float(double(scale) * shapeHeight + top);
  const float minLeft = x87Below(tileLeft, shapeLeft) ? tileLeft : shapeLeft;  // 0x0063a360
  const float minTop = x87Below(tileTop, shapeTop) ? tileTop : shapeTop;  // 0x0063a371
  const float maxWidth = tileWidth > shapeWidth ? tileWidth : shapeWidth;
  const float maxHeight = tileHeight > shapeHeight ? tileHeight : shapeHeight;
  const float l = float(double(minLeft) * scale + x);
  const float t = float(double(minTop) * scale + y);
  const double r = double(maxWidth) * scale + l;
  const float b = float(double(maxHeight) * scale + t);
  if (x87Below(r, 0.0) || x87Below(b, 0.0)) return result;  // 0x0063a3d2
  if (x87Below(int16_t(crt_ftol(std::floor(double(eye->width)))), l)) return result;  // 0x0063a414
  if (x87Below(int16_t(crt_ftol(std::floor(double(eye->height)))), t)) return result;  // 0x0063a442
  return 1;
}

void VFXBuildingAppearance::calcCollideBounds() {
  float offsetX = 0, offsetY = 0;
  int32_t dx = 0, dy = 0;
  if (buildingDrawOffsetOf(object, dx, dy)) {
    offsetX = float(dx);
    offsetY = float(dy);
  }
  upperLeftX = offsetX;
  upperLeftY = offsetY;
  lowerRightY = offsetY;
  lowerRightX = offsetX;
  if (currentShape == nullptr || currentShape->frameList == nullptr) return;
  int32_t frame = currentFrame;
  const int32_t count = VFX_shape_count(currentShape->frameList);
  if (frame == -1) frame = 0;
  if (count <= frame) frame = count - 1;
  const uint32_t minxy = VFX_shape_minxy(currentShape->frameList, frame);
  upperLeftX = float(double(int32_t(minxy) >> 16) + offsetX);
  upperLeftY = float(double(int16_t(minxy)) + offsetY);
  const uint32_t res = VFX_shape_resolution(currentShape->frameList, frame);
  lowerRightX = float(double(int32_t(res) >> 16) + upperLeftX);
  lowerRightY = float(double(int16_t(res)) + upperLeftY);
}

int32_t VFXBuildingAppearance::render(int32_t /*depth*/) {
  const int32_t camera = eye->id - 1;
  int32_t offsetX = 0, offsetY = 0;
  const bool building = buildingDrawOffsetOf(object, offsetX, offsetY);
  if (building) screenPos = object->getScreenPos(camera);
  Shape* shape = buildingType->getShape(damageFrame);
  currentShape = shape;
  Shape* tileFrame = buildingType->getTileShape(tile());
  tileShape = tileFrame;
  const float scale = eye->cameraScale == 1 ? 0.5f : 1.0f;
  ElementList->openGroup(20000000, 1);
  if (tileFrame != nullptr && tileFrame->frameList != nullptr) {
    const int32_t full = scale == 1.0f ? 1 : 0;
    auto* e = new VFXElement(tileFrame->frameList, screenPos.x, screenPos.y, full ? 0 : 1, 0, table, 1, 0);
    std::strcpy(e->name, full ? "bactor1" : "bactor2");
    ElementList->add(e);
  }
  if (building) {
    screenPos.x = float(double(offsetX) * scale + screenPos.x);
    screenPos.y = float(double(offsetY) * scale + screenPos.y);
  }
  if (shape != nullptr && shape->frameList != nullptr) {
    const float y = screenPos.y;
    if (field94 != -1) {
      const int32_t count = VFX_shape_count(shape->frameList);
      if (count <= currentFrame) currentFrame = count - 1;
      ElementList->openGroup(crt_ftol(-double(y)), 1);
      auto* e = new VFXElement(shape->frameList, screenPos.x, y, currentFrame, 0, table, 1, 0);
      std::strcpy(e->name, "bactor3");
      ElementList->add(e);
    } else {
      ElementList->openGroup(crt_ftol(-double(y)), 1);
      const int32_t full = scale == 1.0f ? 1 : 0;
      auto* e = new VFXElement(shape->frameList, screenPos.x, y, full ? 0 : 1, 0, table, 1, 0);
      std::strcpy(e->name, full ? "bactor4" : "bactor5");
      ElementList->add(e);
    }
  }
  if (object->selected == 1 || object->getNumAttackers() > 0) drawBars();
  ObjectStandIn* obj = object;
  if (obj != nullptr && obj->selected != 0) {
    const int32_t home = homeTeam->alignment;
    if (obj->getAlignment() != home && obj->getAlignment() != 0 && uint8_t(obj->status) != 2) {
      recalcBounds(eye);
      drawSelectBrackets(0xcf);
    } else {
      recalcBounds(eye);
      drawSelectBox(0xe1);
    }
  }
  if (events.drawTerrainGrid != 0) drawSelectBox(0xe1);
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

void VFXBuildingAppearance::destroy() { type->removeUsers(this); }

void VFXBuildingAppearance::drawBars() {
  double left, top;
  float right;
  AppearanceType* t = getAppearanceType();
  if (t == nullptr || (t->upperLeftX == 0 && t->upperLeftY == 0 && t->lowerRightX == 0 && t->lowerRightY == 0)) {
    left = upperLeftX;
    top = upperLeftY;
    right = lowerRightX;
  } else {
    const int32_t shift = eye->cameraScale == 1 ? 1 : 0;
    left = double(t->upperLeftX >> shift) + screenPos.x;
    top = double(t->upperLeftY >> shift) + screenPos.y;
    right = float(double(t->lowerRightX >> shift) + screenPos.x);
  }
  const double zoom = eye->cameraScale == 1 ? 0.5 : 1.0;
  const double gap = zoom * 5.0;
  const float width = float(zoom * 38.0);
  const float height = float(zoom * 4.0);
  const float barY = float((((top - gap) - height) - gap) - height);
  const float barX = float((left + (double(right) - left) * 0.5) - double(width) * 0.5);
  ObjectStandIn* obj = object;
  if (obj == nullptr) return;
  ElementList->openGroup(-50000, 1);
  PolyElementData data{};  // FIX (A): docs/fixes.md (VFXBuildingAppearance::drawBars).
  data.statusBar = 1;
  data.statusBarColor = 0x101;
  data.vertices[0].vx = uint32_t(crt_ftol(double(barX) - 1.0));
  data.vertices[0].vy = uint32_t(crt_ftol(double(barY) - 1.0));
  data.vertices[1].vx = uint32_t(crt_ftol(double(barX) + width + 1.0));
  data.vertices[1].vy = uint32_t(crt_ftol(double(barY) + height + 1.0));
  const int32_t level = damageLevelOf(obj);
  const float full = float(level);
  const double remaining = double(full) - obj->getDamage();
  float health = float(remaining);
  if (x87Below(remaining, 0.0)) health = 0.0f;  // 0x0063ab50: st0 unrounded, C0
  const double quotient = double(health) / level;
  const float ratio = float(quotient);
  double fill = quotient * width;
  if (x87Below(fill, 1.0) && ratio > 0.001) fill = 1.0;  // 0x0063ab77
  data.statusBarFill = crt_ftol(fill);
  if (data.statusBarFill > 0) ElementList->add(new PolygonElement(&data, -50000));
}
