#include "sprite/gvactor.h"

#include <cmath>
#include <cstdio>

#include "crt/x87cmp.h"
#include "Camera/camera.h"
#include "Color/Color.h"
#include "Engine/ceglist.h"
#include "Engine/cepoly.h"
#include "Engine/elements.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Object/artlry.h"
#include "Object/objstandin.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "Vfx/vfx.h"
#include "ai/move.h"
#include "crt/acos.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "sprite/sprtmgr.h"
#include "sprite/vfxshape.h"
#include "crt/x87trig.h"

// MCX.EXE 2.99.7.2601 @ 0x0063b200 ?init@GVAppearanceType@@UAEJPAVFile@@KJ@Z (GVAppearanceType::init)
int32_t GVAppearanceType::init(PacketFile* file, uint32_t size, int32_t keepIt) {
  const int32_t result = loadIniFile(file, size);
  if (result != 0) return result;
  keep = keepIt;
  numShapes = uint32_t(spriteManager->getShapePackets(appearanceNum & 0xffffff));
  if (!shapes.make(spriteManager->dataHeap, numShapes * 4)) return -0x1525fff4;
  for (uint32_t i = 0; i < (numShapes & 0x3fffffff); ++i) shapes.words[i] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0063b280 ?removeShape@GVAppearanceType@@UAEXPAVShape@@@Z (GVAppearanceType::removeShape)
void GVAppearanceType::removeShape(Shape* shape) {
  for (int32_t i = 0; i < int32_t(numShapes); ++i) {
    if (shapes[i] == shape) shapes.set(i, nullptr);
  }
  for (AppearanceUser* u = usersHead; u != nullptr; u = u->next) {
    auto* a = static_cast<GVAppearance*>(u->appearance);
    if (a->partShapes[0] == shape) a->partShapes[0] = nullptr;
    if (a->partShapes[1] == shape) a->partShapes[1] = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0063b2d0 ?loadIniFile@GVAppearanceType@@QAEJPAVFile@@K@Z (GVAppearanceType::loadIniFile)
int32_t GVAppearanceType::loadIniFile(PacketFile* file, uint32_t size) {
  FitIniFile fit;
  int32_t result = fit.open(file, size, 50);
  if (result != 0) return result;
  result = fit.seekBlock("Main Info");
  if (result == 0) result = fit.readIdULong("NumParts", numParts);
  if (result == 0) result = fit.readIdFloat("TurretOffset", turretOffset);
  if (result != 0) return result;
  states = static_cast<GVActorData*>(spriteManager->mallocDataRAM(0x50));
  if (states == nullptr) return -0x1525fff4;
  result = fit.seekBlock("States");
  if (result != 0) return result;
  uint8_t count = 0;
  result = fit.readIdUChar("NumStates", count);
  if (result != 0) return result;
  if (count == 4) {
    fourStates = 1;
  } else {
    if (count != 3) return -0x1525fff2;
    fourStates = 0;
  }
  for (int32_t i = 0; i < count; ++i) {
    GVActorData& s = states[i];
    char name[20];
    std::snprintf(name, sizeof(name), "State%d", i);
    uint8_t value = 0;
    result = fit.seekBlock(name);
    if (result == 0) result = fit.readIdUChar("State", value);
    if (result != 0) return result;
    s.state = value;
    result = fit.readIdULong("NumFrames", s.numFrames);
    if (result == 0) result = fit.readIdFloat("FrameRate", s.frameRate);
    if (result == 0) result = fit.readIdULong("BasePacketNumber", s.basePacket);
    if (result == 0) result = fit.readIdUChar("NumRotations", s.numRotations);
    if (result != 0) return result;
  }
  fit.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0063b540 ?getShape@GVAppearanceType@@QAEPAVShape@@W4GVActorState@@JJAAM@Z (GVAppearanceType::getShape)
Shape* GVAppearanceType::getShape(int32_t state, int32_t rotation, int32_t part, float& frameRate) {
  if (part >= int32_t(numParts)) return nullptr;
  GVActorData& d = states[state];
  if (d.numFrames == 0) return nullptr;
  if (rotation > 180) rotation -= int32_t((uint32_t(rotation) + 179) / 360) * 360;
  if (rotation < -180) rotation += int32_t((179 - uint32_t(rotation)) / 360) * 360;
  if (rotation < 0) rotation += 360;
  const uint32_t rotations = d.numRotations;
  frameRate = d.frameRate;
  const int32_t steps = int32_t(rotations * uint32_t(rotation));
  const int32_t frame = int16_t(crt_ftol(std::floor(double(steps) * (1.0 / 360.0))));
  int32_t packet = int32_t(d.basePacket);
  if (part > 0) packet += int32_t(rotations * uint32_t(part));
  packet += frame;
  if (packet >= int32_t(numShapes)) return nullptr;
  Shape* shape = shapes[packet];
  if (shape != nullptr) {
    shape->lastTurnUsed = uint32_t(events.turn);
    return shape;
  }
  dynamicFrameTiming = 0;
  shape = spriteManager->getShapeData(appearanceNum & 0xffffff, uint32_t(packet), events.turn, this, 1);
  shapes.set(packet, shape);
  return shape;
}

// MCX.EXE 2.99.7.2601 @ 0x0063b690 ?destroy@GVAppearanceType@@UAEXXZ (GVAppearanceType::destroy)
void GVAppearanceType::destroy() {
  for (int32_t i = 0; i < int32_t(numShapes); ++i) {
    spriteManager->clearOwnerAt(shapes.words[i]);
  }
  spriteManager->freeDataRAM(shapes.words);
  shapes.words = nullptr;
  shapes.forget();
  spriteManager->freeDataRAM(states);
  states = nullptr;
}


namespace {

enum class DotOrder { zxy, zyx };

double facingDegrees(GameObject* obj, DotOrder order) {
  const frame_of_ref f = obj->getFrame();
  const vector_3d& i = f.i;
  const double sum = order == DotOrder::zxy
                         ? (double(UnitX.z) * i.z + double(UnitX.x) * i.x) + double(UnitX.y) * i.y
                         : (double(UnitX.z) * i.z + double(UnitX.y) * i.y) + double(UnitX.x) * i.x;
  float dot = float(sum);
  if (!(sum >= -1.0)) dot = -1.0f;
  if (dot > 1.0) dot = 1.0f;
  double degrees = crt_acos(dot) * 57.2957795132;
  if (!(i.y >= 0.0)) degrees = -degrees;
  return degrees;
}


}

int32_t GVAppearance::init(AppearanceType* t, GameObject* obj) {
  appearanceClass = 0x70000000;
  field08 = 0;
  object = static_cast<ObjectStandIn*>(obj);
  type = static_cast<GVAppearanceType*>(t);
  if (t != nullptr) {
    numParts = type->numParts;
    turretOffset = type->turretOffset;
    t->addUsers(this);
  }
  for (int32_t i = 0; i < 2; ++i) {
    partShapes[i] = nullptr;
    partFrames[i] = -1;
    field4c[i] = 0;
  }
  field08 = 0;
  shapeTop = shapeLeft = -25.0f;
  field64 = 0;
  time = 0;
  frameCount = 0;
  state = 0;
  boundsSet = 0;
  bodyFacing = 0;
  shapeHeight = shapeWidth = 50.0f;
  frameRate = 15.0f;
  paletteIndex = -1;
  return 0;
}

int32_t GVAppearance::recalcBounds(Camera* camera) {
  if (camera == nullptr) return 0;
  ObjectStandIn* obj = object;
  const vector_2d pos = obj->getScreenPos(camera->id - 1);
  float x = pos.x;
  float y = pos.y;
  const double cameraScale = camera->cameraScale == 1 ? 0.5 : 1.0;
  if (obj->objectClass == 0x1e) {
    int32_t offsetX, offsetY;
    turretDrawOffset(obj, offsetX, offsetY);
    x = float(double(offsetX) * cameraScale + x);
    y = float(double(offsetY) * cameraScale + y);
  }
  upperLeftX = x;
  upperLeftY = y;
  lowerRightY = y;
  lowerRightX = x;
  Shape* body = partShapes[0];
  if (body != nullptr && body->frameList != nullptr) {
    const uint8_t* frames = body->frameList;
    const int32_t count = VFX_shape_count(frames);
    int32_t frame = partFrames[0];
    if (frame < 0) frame = 0;
    if (count <= frame) frame = count - 1;
    const int32_t minxy = int32_t(VFX_shape_minxy(frames, frame));
    if (x87Below(minxy >> 16, shapeLeft)) shapeLeft = float(minxy >> 16);  // 0x0063b85f
    if (x87Below(int16_t(minxy), shapeTop)) shapeTop = float(int16_t(minxy));  // 0x0063b87f
    const int32_t res = int32_t(VFX_shape_resolution(frames, frame));
    if (double(res >> 16) > shapeWidth) shapeWidth = float(res >> 16);
    if (double(int16_t(res)) > shapeHeight) shapeHeight = float(int16_t(res));
    boundsSet = 1;
  }
  const double scale = eye->cameraScale == 1 ? 0.5 : 1.0;
  const double left = scale * shapeLeft + x;
  upperLeftX = float(left);
  const float top = float(scale * shapeTop + y);
  upperLeftY = top;
  const float right = float(scale * shapeWidth + left);
  lowerRightX = right;
  const double bottom = scale * shapeHeight + top;
  lowerRightY = float(bottom);
  if (!(right >= 0.0f) || !(bottom >= 0.0)) return 0;
  if (left > camera->width) return 0;
  if (!(camera->height >= top)) return 0;
  return 1;
}

int32_t GVAppearance::render(int32_t depth) {
  ObjectStandIn* obj = object;
  screenPos = obj->getScreenPos(eye->id - 1);
  const int32_t objectClass = obj->objectClass;
  const double scale = eye->cameraScale == 1 ? 0.5 : 1.0;
  if (objectClass == 0x1e) {
    int32_t offsetX, offsetY;
    turretDrawOffset(obj, offsetX, offsetY);
    screenPos.x = float(double(offsetX) * scale + screenPos.x);
    screenPos.y = float(double(offsetY) * scale + screenPos.y);
  }
  if (objectClass == 3) {
    const double body = facingDegrees(obj, DotOrder::zxy) + 5.0;
    bodyFacing = float(body);
    turretFacing = float(body + turretRotationOf(obj));
  } else if (objectClass == 0x1e) {
    turretFacing = turretFacingOf(obj);
    bodyFacing = turretFacing;
  } else if (objectClass == 0x1d) {
    bodyFacing = float(facingDegrees(obj, DotOrder::zxy) + 10.0);
    turretFacing = 0;
  } else if (objectClass == 0x1c) {
    const double body = facingDegrees(obj, DotOrder::zyx);
    turretFacing = 0;
    int32_t degrees = crt_ftol(body);
    if (degrees == 45)
      degrees = -135;
    else if (degrees == -134)
      degrees = 45;
    bodyFacing = float(degrees);
  }
  while (turretFacing > 180.0f) turretFacing = turretFacing - 360.0f;
  // FIX (bug): docs/fixes.md (GVAppearance::render).
  while (turretFacing < -180.0f) turretFacing = turretFacing + 360.0f;
  if (turretFacing < 0.0f) turretFacing = turretFacing + 360.0f;

  const int32_t st = state;
  const double rotations = double(int32_t(type->states[st].numRotations) + 1);
  const int32_t step = int16_t(crt_ftol(std::floor(rotations * bodyFacing * (1.0 / 360.0))));
  const double stepped = (360.0 / rotations) * step;
  bodyFacing = float(stepped);
  partShapes[0] = type->getShape(st, crt_ftol(stepped), 0, frameRate);
  if (numParts < 2 || state == 2)
    partShapes[1] = nullptr;
  else
    partShapes[1] = type->getShape(state, crt_ftol(turretFacing), 1, frameRate);

  ElementList->openGroup(crt_ftol(double(depth) - screenPos.y), 0);
  partOrder[0] = 0;
  partOrder[1] = 1;
  for (uint32_t k = 0; k < numParts; ++k) {
    const int32_t part = partOrder[k];
    float dx = 0;
    float dy = 0;
    Shape* shape = partShapes[part];
    if (shape == nullptr || shape->frameList == nullptr) continue;
    if (part == 1) {
      const double reach = scale * turretOffset * worldUnitsPerMeter;
      const double angle = double(bodyFacing) * 0.0174532925199;
      dx = float(crtSin(angle) * reach);
      dy = float(crtCos(angle) * reach * 0.5);
    }
    uint8_t* table = nullptr;
    if (paletteIndex != -1 && paletteIndex >= 0)
      table = gamePalette->fadeTables + (paletteIndex + gamePalette->numBitmapHazeLevels * 2) * 0x100;
    auto* e = new VFXElement(shape->frameList, float(double(screenPos.x) - dx), float(double(screenPos.y) - dy),
                             partFrames[part], 0, table, 0, 0);
    std::strcpy(e->name, "gvactor");
    ElementList->add(e);
  }

  const int32_t selected = object->selected;
  if (selected == -1 || selected == 1) {
    recalcBounds(eye);
    drawBars();
  } else {
    if (selected == 2) {
      recalcBounds(eye);
      obj = object;
      const int32_t side = obj->getAlignment();
      int32_t color = -1;
      if (side == -1)
        color = 0xfd;
      else if (side == 0)
        color = 0xfe;
      else if (side == 1)
        color = obj->getAlignment() == homeTeam->alignment ? 0xfc : 0xfb;
      if (color != -1) drawSelectBrackets(uint8_t(color));
    }
    if (object->getNumAttackers() > 0) {
      recalcBounds(eye);
      drawBars();
    }
  }
  if (events.drawTerrainGrid != 0) {
    recalcBounds(eye);
    drawSelectBox(0xfd);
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

int32_t GVAppearance::update() {
  for (int32_t i = 0; i < int32_t(numParts); ++i) {
    if (partFrames[i] == -1) partFrames[i] = 0;
  }
  if (field08 != 0 && object->isCaptured() && flashed == 0 && flashing == 0) {
    flashing = 1;
    flashTime = 3.0f;
  }
  const double t = double(shell.frameLength) + time;
  time = float(t);
  const int32_t whole = crt_ftol(std::floor(t * frameRate));
  if (whole > frameCount) {
    const int32_t advanced = whole - frameCount;
    frameCount = whole;
    if (advanced != 0) {
      const uint32_t frame = uint32_t(partFrames[0]) + uint32_t(advanced);
      partFrames[0] = int32_t(frame);
      const uint32_t frames = type->states[state].numFrames;
      if (frame >= frames) {
        partFrames[0] = int32_t(frame % frames);
        return 0;
      }
      partFrames[1] = int32_t(frame);
    }
  }
  return 1;
}

void GVAppearance::destroy() {
  type->removeUsers(this);
  appearanceTypeList->removeAppearance(type);
}

int32_t GVAppearance::stateExists(int32_t s) {
  if (s < (type->fourStates != 0) + 3 && s > -1) return int32_t(type->states[s].numFrames);
  return 0;
}

void GVAppearance::setTypeId(int32_t s) {
  if (stateExists(s) != 0) state = s;
}

void GVAppearance::drawBars() {
  const double zoom = eye->cameraScale == 1 ? 0.5 : 1.0;
  const double gap = zoom * 6.0;
  const float width = float(zoom * 38.0);
  const float height = float(zoom * 4.0);
  const float barY = float((double(upperLeftY) - gap) - height);
  const float barX = float(std::floor(double(screenPos.x) - double(width) * 0.5));
  ObjectStandIn* obj = object;
  const int32_t objectClass = obj->objectClass;
  // FIX (A): docs/fixes.md (GVAppearance::drawBars).
  float share = 0;
  if (objectClass == 2 || objectClass == 3 || objectClass == 4 || objectClass == 8) {
    share = totalEffectivenessOf(obj);
    if (obj->objectClass == 3 && canRefitOf(obj) != 0) {
      const float full = float(refitFullOf(obj));
      share = float(double(obj->getRefitPoints()) / full * share);
    }
  } else if (objectClass == 0x1e) {
    int32_t damage = crt_ftol(obj->getDamage());
    const int32_t full = damageLevelOf(obj);
    if (damage > full) damage = full;
    share = float(1.0 - double(damage) / full);
  } else if (objectClass == 0x1d) {
    int32_t damage = crt_ftol(obj->getDamage());
    const int32_t full = trainCarFullOf(obj);
    if (damage > full) damage = full;
    share = float(double(damage) / full);
  } else if (objectClass == 0x1c) {
    auto* drone = dynamic_cast<CameraDrone*>(static_cast<GameObject*>(obj));
    share = (drone != nullptr ? drone->health : obj->field94) > 0 ? 1.0f : 0.0f;
  }
  uint32_t color;
  if (share >= 0.5)
    color = 0x101;
  else if (share > 0.2)
    color = 0x102;
  else
    color = 0x103;
  ElementList->openGroup(-50000, 1);
  PolyElementData data{};  // FIX (A): docs/fixes.md (GVAppearance::drawBars).
  data.statusBar = 1;
  data.statusBarColor = color;
  data.vertices[0].vx = uint32_t(crt_ftol(double(barX) - 1.0));
  data.vertices[0].vy = uint32_t(crt_ftol(double(barY) - 1.0));
  data.vertices[1].vx = uint32_t(crt_ftol(double(barX) + width + 1.0));
  data.vertices[1].vy = uint32_t(crt_ftol(double(barY) + height + 1.0));
  double fill = double(share) * width;
  if (!(fill >= 1.0) && share > 0.001) fill = 1.0;
  data.statusBarFill = crt_ftol(fill);
  if (data.statusBarFill > 0) ElementList->add(new PolygonElement(&data, -50000));
}
