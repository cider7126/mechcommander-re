// The original's L:\mcx\Object\tree.cpp: trees and their type. docs/fire.md.
#include "Object/tree.h"

#include <cmath>
#include <cstdint>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/collsn.h"
#include "Object/fire.h"
#include "Object/object.h"
#include "Object/objevnt.h"
#include "Object/terrobj.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/canvas.h"
#include "Vfx/vfx.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "network/multplyr.h"
#include "sprite/actor.h"
#include "crt/x87trig.h"

int32_t readTypeShape(const char* shapeName, uint8_t*& data) {
  FullPathFileName name;
  name.init(spritePath, shapeName, ".shp");
  File file;
  const int32_t result = file.open(name.fullName, READ, 50);
  if (result != 0) return result;
  const uint32_t size = file.fileSize();
  data = typeHeapMalloc(size);
  file.read(data, int32_t(size));
  file.close();
  if (data != nullptr) sprites::registerTable(data, size);  // FIX (A): the VFX reads only registered tables
  return 0;
}

void freeTypeShape(uint8_t*& data) {
  if (data != nullptr) sprites::forgetTable(data);
  typeHeapFree(data);
  data = nullptr;
}

namespace {

int32_t multiplayer() { return inNetworkGame() ? 1 : 0; }
int32_t multiplayerServer() { return isNetworkServer() ? 1 : 0; }

// An appearance state's frame count (the fall's sound plays for more than one frame). FIX (A): 0 past the type's
int32_t stateFrames(VFXAppearance* appearance, int32_t state) {
  VFXAppearanceType* type = appearance->type;
  return type->numStates > state ? int32_t(type->states[state].numFrames) : 0;
}

}

// MCX.EXE 2.99.7.2601 @ 0x0069c500 ?createInstance@TreeType@@UAEPAVBaseObject@@XZ (TreeType::createInstance)
GameObject* TreeType::createInstance() {
  auto* tree = new (0x100) Tree;
  if (tree == nullptr) return nullptr;
  tree->BaseObject::init();
  tree->GameObject::init();
  tree->BigGameObject::init();
  tree->frame = {UnitX, UnitY, UnitZ};
  tree->justCreated = 1;
  tree->appearance = nullptr;
  tree->vertexNumber = 0;
  tree->blockNumber = 0;
  tree->onFire = 0;
  tree->field9c = 0;
  tree->fieldA0 = 500000;
  tree->hit = 0;
  tree->fallen = 0;
  tree->falling = 0;
  tree->fire = nullptr;
  if (tree->init(this) != 0) return nullptr;
  tree->field08 = int32_t(NextIdNumber++);
  return tree;
}

// MCX.EXE 2.99.7.2601 @ 0x0069ca10 ?handleCollision@TreeType@@UAEHPAVGameObject@@0@Z (TreeType::handleCollision)
int32_t TreeType::handleCollision(GameObject* collidee, GameObject* collider) {
  const int32_t cls = collider->objectClass;
  if (cls >= 8 || cls == 7 || cls == 6) return 1;
  auto* tree = static_cast<Tree*>(collidee);
  if (tree->fallen != 0 || tree->falling != 0) return 1;
  tree->falling = 1;
  const float facing = tree->relFacingTo(collider->getPosition(), -1);
  frame_of_ref frame = tree->getFrame();
  const vector_3d i = frame.i;
  const double rad = double(facing) * 0.0174532925199;
  const float s = float(crtSin(rad));
  const float c = float(crtCos(rad));
  const vector_3d js{frame.j.x * s, frame.j.y * s, frame.j.z * s};
  frame.i = {i.x * c + js.x, i.y * c + js.y, i.z * c + js.z};
  frame.j = {frame.j.x * c - i.x * s, frame.j.y * c - i.y * s, frame.j.z * c - i.z * s};
  tree->setFrame(frame);
  tree->field24 = 0;
  VFXAppearance* appearance = tree->appearance;
  if (appearance == nullptr) return 1;  // FIX (A): no appearance: the original called through 0
  int32_t frames;
  if (tree->hit != 0) {
    appearance->setTypeId(4, 0xff);
    frames = stateFrames(appearance, 4);
  } else {
    appearance->setTypeId(1, 0xff);
    frames = stateFrames(appearance, 1);
  }
  if (useSound != 0 && soundSystem != nullptr && frames > 1) soundSystem->playDigitalSample(0xe, 1, tree, 0, 0);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0069c610 ?setTerrainPosition@Tree@@UAEXAAVvector_2d@@0@Z (Tree::setTerrainPosition)
void Tree::setTerrainPosition(const vector_2d& offset, const vector_2d& place) {
  pixelOffsetX = crt_ftol(offset.x);
  pixelOffsetY = crt_ftol(offset.y);
  vertexNumber = crt_ftol(place.x);
  blockNumber = crt_ftol(place.y);
}

// MCX.EXE 2.99.7.2601 @ 0x0069cc30 ?isVisible@Tree@@QAEHPAVCamera@@@Z (Tree::isVisible)
int32_t Tree::isVisible(Camera* camera) {
  if (camera == nullptr || camera->active == 0) return 0;
  int32_t visible = camera->vertexProject(blockNumber, vertexNumber, screenPos);
  if (appearance != nullptr) visible = appearance->recalcBounds(camera);
  uint8_t* shadow = static_cast<TreeType*>(objectType)->normalShadow;
  if (shadow != nullptr) {
    const vector_2d at = screenPos;
    const double scale = camera->cameraScale == 1 ? 0.5 : 1.0;
    const uint32_t minxy = VFX_shape_minxy(shadow, 0);
    const float left = float(double(int32_t(minxy) >> 16) * scale + at.x);
    const float top = float(double(int16_t(minxy)) * scale + at.y);
    const uint32_t size = VFX_shape_resolution(shadow, 0);
    const float right = float(double(int32_t(size) >> 16) * scale + left);
    const double bottom = double(int16_t(size)) * scale + top;
    if (right >= 0.0f && bottom >= 0.0 && double(int16_t(crt_ftol(std::floor(double(camera->width))))) >= left &&
        double(int16_t(crt_ftol(std::floor(double(camera->height))))) >= top) {
      windowsVisible = events.turn;
      return 1;
    }
  }
  if (visible == 0) return 0;
  windowsVisible = events.turn;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0069ce00 ?update@Tree@@UAEJXZ (Tree::update)
int32_t Tree::update() {
  if (justCreated == 0) return 1;
  justCreated = 0;
  placeOnVertex(position, blockNumber, vertexNumber, float(pixelOffsetX), double(pixelOffsetY));
  mapVertex(blockNumber, vertexNumber, tileCol, tileRow, tileX, tileY, tileElevation,
            " tree MapTile Out of Bounds ");
  if (appearance == nullptr) return 1;  // FIX (A): no appearance: the original called through 0
  appearance->field08 = 1;
  appearance->update();
  appearance->recalcBounds(eye);
  const double dx = double(appearance->upperLeftX) - appearance->lowerRightX;
  const double dy = double(appearance->upperLeftY) - appearance->lowerRightY;
  const float extent = float(std::sqrt(dx * dx + dy * dy) / worldUnitsPerMeter);
  if (!(double(CollisionSystem::gridRadius) >= extent))
    Fatal(uint32_t(crt_ftol(std::floor(double(extent)))), " Object extent radius TOO large ");
  objectType->extentRadius = extent;
  field24 = 1;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0069d140 ?handleEvent@Tree@@UAEJPAVObjectEvent@@@Z (Tree::handleEvent)
int32_t Tree::handleEvent(ObjectEvent* event) {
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

// MCX.EXE 2.99.7.2601 @ 0x0069d1a0 ?lightOnFire@Tree@@QAEXM@Z (Tree::lightOnFire)
void Tree::lightOnFire(float time) {
  _WeaponShotInfo shot;
  shot.init(nullptr, -1, 25.0f, 0, 0.0f);
  if (!multiplayer()) {
    handleWeaponHit(&shot, 0);
  } else if (multiplayerServer()) {
    handleWeaponHit(&shot, 1);
  }
  if (fire != nullptr) {
    if (Fire* f = asFire(fire)) f->addTimeLeftToBurn(time);
    onFire = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0069d220 ?render@Tree@@UAEXXZ (Tree::render)
void Tree::render() {
  if (justCreated != 0) return;
  if (fire == nullptr) onFire = 0;
  if (appearance != nullptr) {
    appearance->field08 = isVisible(eye);
    if (appearance->update() == 0 && falling != 0) {
      falling = 0;
      field24 = 0;
      fallen = 1;
      if (appearance->state == 1) {
        appearance->setTypeId(2, 0xff);
      } else if (appearance->state == 4) {
        appearance->setTypeId(5, 0xff);
      }
      appearance->update();
    }
  }
  if (windowsVisible != events.turn) return;
  const int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  if (vbs == 0 || bms == 0) return;  // FIX (A): no terrain: the original divided by 0
  const int32_t col = (blockNumber % bms) * vbs + vertexNumber % vbs;
  const int32_t row = (blockNumber / bms) * vbs + vertexNumber / vbs;
  const int32_t corners = seenCorners(row, col);
  uint8_t* haze = cornerHaze(corners);
  if (appearance == nullptr) return;  // FIX (A): no appearance: the original wrote through 0
  appearance->table = haze;
  auto* type = static_cast<TreeType*>(objectType);
  if (corners != 0) {
    appearance->render(appearance->state != 0 ? crt_ftol(screenPos.y) : 0);
    if (ElementList != nullptr) {  // FIX (A): no element list
      uint8_t* shadow = appearance->state != 0 ? type->destroyedShadow : type->normalShadow;
      if (shadow != nullptr) {
        ElementList->openGroup(appearance->state != 0 ? crt_ftol(screenPos.y) : crt_ftol(-screenPos.y), 1);
        ElementList->add(new VFXElement(shadow, screenPos.x, screenPos.y, 0, 0, haze, 0, 0));
      }
    }
  }
  if (drawExtents == 0 || eye == nullptr) return;  // FIX (A): no camera
  float radius = type->extentRadius;
  if (eye->cameraScale == 1) radius = float(radius * 0.5f);
  drawExtentEllipse(position, vector_2d{radius, radius});
}

// MCX.EXE 2.99.7.2601 @ 0x0069d650 ?destroy@Tree@@UAEXXZ (Tree::destroy)
void Tree::destroy() {
  delete appearance;
  appearance = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0069d670 ?init@Tree@@UAEJPAVObjectType@@@Z (Tree::init)
int32_t Tree::init(ObjectType* type) {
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
  objectClass = 0x15;
  hit = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0069d770 ?handleWeaponHit@Tree@@UAEJPAU_WeaponShotInfo@@H@Z (Tree::handleWeaponHit)
int32_t Tree::handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) {
  if (shot == nullptr) return 0;
  if (addMultiplayChunk != 0) sendWeaponHitChunk(this, shot, 0);
  setDamage(float(double(getDamage()) + 1.0));
  hit = 1;
  if (falling == 0 && appearance != nullptr) {  // FIX (A): no appearance: the original read through 0
    if (appearance->state == 0) {
      appearance->setTypeId(3, 0xff);
    } else if (appearance->state == 2) {
      appearance->setTypeId(5, 0xff);
    }
  }
  status = 2;
  if (onFire == 0) {
    if (objectType->explosionObject != -1) {
      GameObject* made = createObject(objectType->explosionObject);
      if (made != nullptr) {
        if (Fire* f = asFire(made)) f->owner = this;
        made->setTonnage(40.0f);
        made->setPosition(position);
        made->update();
        fire = made;
      }
    }
    onFire = 1;
  } else if (fire != nullptr) {
    if (Fire* f = asFire(fire)) f->addTimeLeftToBurn(2.0f);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0069d880 ?isRevealed@Tree@@UAEHXZ (Tree::isRevealed)
int32_t Tree::isRevealed() {
  const int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  if (vbs == 0 || bms == 0) return 0;  // FIX (A): no terrain: the original divided by 0
  const int32_t col = (blockNumber % bms) * vbs + vertexNumber % vbs;
  const int32_t row = (blockNumber / bms) * vbs + vertexNumber / vbs;
  return seenCorners(row, col) != 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0069c7b0 ?destroy@TreeType@@UAEXXZ (TreeType::destroy)
void TreeType::destroy() {
  freeTypeShape(normalShadow);
  freeTypeShape(destroyedShadow);
}

// MCX.EXE 2.99.7.2601 @ 0x0069c7f0 ?init@TreeType@@UAEJPAVFile@@K@Z (TreeType::init)
int32_t TreeType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("TreeData")) != 0) return result;
  if ((result = fit.readIdULong("DmgLevel", dmgLevel)) != 0) return result;
  if (fit.readIdFloat("ExplosionRadius", explosionRadius) != 0) explosionRadius = 0.0f;
  if (fit.readIdFloat("ExplosionDamage", explosionDamage) != 0) explosionDamage = 0.0f;
  char shadow[80];
  if (fit.readIdString("NormalShadow", shadow, 79) == 0) {
    if ((result = readTypeShape(shadow, normalShadow)) != 0) return result;
  }
  char destroyed[80];
  if (fit.readIdString("DestroyedShadow", destroyed, 79) == 0) {
    if ((result = readTypeShape(destroyed, destroyedShadow)) != 0) return result;
  }
  return ObjectType::init(&fit);
}
