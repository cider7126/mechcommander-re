#include "sprite/actor.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "Camera/camera.h"
#include "crt/x87cmp.h"
#include "Engine/ceglist.h"
#include "Engine/cepoly.h"
#include "Engine/elements.h"
#include "Lib/aError.h"
#include "Object/objstandin.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "Vfx/vfx.h"
#include "crt/acos.h"
#include "gui/asystem.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/Routines.h"
#include "crt/ftol.h"
#include "gui/events.h"
#include "sprite/sprtmgr.h"
#include "sprite/vfxshape.h"

// MCX.EXE 2.99.7.2601 @ 0x00637fa0 ?init@VFXAppearanceType@@UAEJPAVFile@@KJ@Z (VFXAppearanceType::init)
int32_t VFXAppearanceType::init(PacketFile* file, uint32_t size, int32_t keepIt) {
  int32_t result = loadIniFile(file, size);
  if (result != 0) return result;
  const uint32_t id = appearanceNum;
  numShapes = int16_t(spriteManager->getShapePackets(id & 0xffffff));
  const uint32_t bytes = uint32_t(int32_t(numShapes) << 2);
  if (!shapes.make(spriteManager->dataHeap, bytes)) return -0x4152fffe;
  memclear(shapes.words, int(bytes));
  keep = keepIt;
  if (keepIt != 0) {
    const int32_t first = scaled != 0 ? 1 : 0;
    shapes.set(first, spriteManager->getShapeData(id & 0xffffff, uint32_t(first), 1, this, 0));
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00638040 ?removeShape@VFXAppearanceType@@UAEXPAVShape@@@Z (VFXAppearanceType::removeShape)
void VFXAppearanceType::removeShape(Shape* shape) {
  for (int32_t i = 0; i < numShapes; ++i) {
    if (shapes[i] == shape) shapes.set(i, nullptr);
  }
  for (AppearanceUser* u = usersHead; u != nullptr; u = u->next) {
    auto* a = static_cast<VFXAppearance*>(u->appearance);
    if (a->currentShape == shape) a->currentShape = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00638090 ?loadIniFile@VFXAppearanceType@@QAEJPAVFile@@K@Z (VFXAppearanceType::loadIniFile)
int32_t VFXAppearanceType::loadIniFile(PacketFile* file, uint32_t size) {
  FitIniFile fit;
  int32_t result = fit.open(file, size, 50);
  if (result != 0) return result;
  result = fit.seekBlock("Main Info");
  if (result != 0) return result;
  int32_t d = 0;
  if (fit.readIdLong("delta", d) != 0) d = 0;
  delta = d;
  result = fit.seekBlock("States");
  if (result != 0) return result;
  result = fit.readIdUChar("NumStates", numStates);
  if (result != 0) return result;
  if (fit.readIdUChar("Scaled", scaled) != 0) scaled = 0;
  states = static_cast<ActorData*>(spriteManager->mallocDataRAM(0x78));
  if (states == nullptr) return -0x4152fffe;
  memclear(states, 0x78);
  const int32_t count = numStates;
  for (int32_t i = 0; i < count; ++i) {
    ActorData& s = states[i];
    char name[20];
    std::snprintf(name, sizeof(name), "State%d", i);
    uint8_t value = 0;
    result = fit.seekBlock(name);
    if (result == 0) result = fit.readIdUChar("State", value);
    if (result != 0) return result;
    s.state = value;
    uint8_t subCount = 0;
    if (fit.readIdUChar("SubStates", subCount) != 0) subCount = 0;
    result = fit.readIdULong("NumFrames", s.numFrames);
    if (result == 0) result = fit.readIdFloat("FrameRate", s.frameRate);
    if (result == 0) result = fit.readIdULong("BasePacketNumber", s.basePacket);
    if (result == 0) result = fit.readIdUChar("NumRotations", s.numRotations);
    if (result == 0) result = fit.readIdUChar("Symmetrical", s.symmetrical);
    if (result != 0) return result;
    if (subCount != 0 && subStates == nullptr) {
      subStates = static_cast<ActorData*>(spriteManager->mallocDataRAM(uint32_t(subCount) * 0x14));
      if (subStates == nullptr) return -0x4152fffe;
      memclear(subStates, int(subCount) * 0x14);
      for (int32_t k = 0; k < subCount; ++k) {
        ActorData& sub = subStates[k];
        std::snprintf(name, sizeof(name), "Sub%dState%d", k, i);
        result = fit.seekBlock(name);
        if (result == 0) result = fit.readIdUChar("State", value);
        if (result != 0) return result;
        sub.state = value;
        result = fit.readIdUChar("Sub", sub.subState);
        if (result == 0) result = fit.readIdULong("NumFrames", sub.numFrames);
        if (result == 0) result = fit.readIdFloat("FrameRate", sub.frameRate);
        if (result == 0) result = fit.readIdULong("BasePacketNumber", sub.basePacket);
        if (result == 0) result = fit.readIdUChar("NumRotations", sub.numRotations);
        if (result == 0) result = fit.readIdUChar("Symmetrical", sub.symmetrical);
        if (result == 0) result = fit.readIdUChar("Loop", sub.loop);
        if (result != 0) return result;
      }
    }
  }
  fit.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006384e0 ?getShape@VFXAppearanceType@@QAEPAVShape@@W4ActorState@@EJJAAMAAH@Z (VFXAppearanceType::getShape)
Shape* VFXAppearanceType::getShape(int32_t state, uint8_t subState, int32_t rotation, int32_t, float& frameRate,
                                   int32_t& flip) {
  ActorData& d = states[state];
  flip = 0;
  if (d.numFrames == 0) return nullptr;
  int32_t mirrored = 0;
  if (double(rotation) < 0.0 && d.symmetrical != 0) {
    mirrored = 1;
    rotation = -rotation;
  } else if (double(rotation) < 0.0 && d.symmetrical == 0) {
    rotation += 360;
  }
  flip = mirrored;
  frameRate = d.frameRate;
  const int32_t steps = int32_t(uint32_t(d.numRotations) * uint32_t(rotation));
  const int32_t frame = int16_t(crt_ftol(std::floor(double(steps) * (1.0 / 360.0))));
  uint32_t packet = d.basePacket;
  if (subState != 0xff && subStates != nullptr) {
    packet = subStates[subState].basePacket;
    frameRate = subStates[subState].frameRate;
  }
  float scale = 1.0f;
  if (eye != nullptr) scale = eye->cameraScale == 1 ? 0.5f : 1.0f;
  packet += uint32_t(scaled != 0 ? frame << 1 : frame);
  if (scale != 1.0f && scaled != 0) packet += 1;
  if (int32_t(packet) >= numShapes) return nullptr;
  // FIX (A): docs/fixes.md (VFXAppearanceType::getShape).
  if (int32_t(packet) < 0) return nullptr;
  Shape* shape = shapes[int32_t(packet)];
  if (shape != nullptr) {
    shape->lastTurnUsed = uint32_t(events.turn);
    return shape;
  }
  dynamicFrameTiming = 0;
  shape = spriteManager->getShapeData(appearanceNum & 0xffffff, packet, events.turn, this, scale != 1.0f ? 1 : 0);
  shapes.set(int32_t(packet), shape);
  return shape;
}

// MCX.EXE 2.99.7.2601 @ 0x00638670 ?destroy@VFXAppearanceType@@UAEXXZ (VFXAppearanceType::destroy)
void VFXAppearanceType::destroy() {
  for (int32_t i = 0; i < numShapes; ++i) {
    spriteManager->clearOwnerAt(shapes.words[i]);
  }
  heapObjectDelete(spriteManager->dataHeap, usersHead);
  usersHead = nullptr;
  spriteManager->freeDataRAM(shapes.words);
  shapes.words = nullptr;
  shapes.forget();
  spriteManager->freeDataRAM(states);
  states = nullptr;
}


int32_t VFXAppearance::init(AppearanceType* t, GameObject* obj) {
  appearanceClass = 0x70000000;
  field08 = 0;
  object = static_cast<ObjectStandIn*>(obj);
  type = static_cast<VFXAppearanceType*>(t);
  if (t != nullptr) t->addUsers(this);
  currentShape = nullptr;
  currentFrame = -1;
  loopEnd = -1;
  loopStart = -1;
  shapeTop = shapeLeft = -15.0f;
  field44 = 0;
  field08 = 0;
  field48 = 0;
  time = 0;
  frameCount = 0;
  table = nullptr;
  state = 0;
  boundsSet = 0;
  subState = 0xff;
  shapeHeight = shapeWidth = 15.0f;
  changed = 1;
  return 0;
}

const ActorData& VFXAppearance::animation() const {
  return subState != 0xff ? type->subStates[subState] : type->states[state];
}

int32_t VFXAppearance::recalcBounds(Camera* camera) {
  int32_t result = 0;
  if (currentShape != nullptr && currentShape->frameList != nullptr) {
    const uint32_t minxy = VFX_shape_minxy(currentShape->frameList, 0);
    shapeLeft = float(int32_t(minxy) >> 16);
    shapeTop = float(int16_t(minxy));
    const uint32_t res = VFX_shape_resolution(currentShape->frameList, 0);
    result = int32_t(res);
    shapeWidth = float(int32_t(res) >> 16);
    boundsSet = 1;
    shapeHeight = float(int16_t(res));
  }
  if (camera == nullptr) return result;
  ObjectStandIn* obj = object;
  const vector_2d pos = obj->getScreenPos(camera->id - 1);
  double x = pos.x;
  float y = pos.y;
  float scale = camera->cameraScale == 1 ? 0.5f : 1.0f;
  int32_t offsetX = 0, offsetY = 0;
  if (drawOffsetOf(obj, offsetX, offsetY)) {
    x = double(offsetX) * scale + x;
    y = float(double(offsetY) * scale + y);
    if (obj->objectClass == 0x15 || obj->objectClass == 0x1b) scale = 1.0f;
  }
  const float left = float(double(scale) * shapeLeft + x);
  const float top = float(double(scale) * shapeTop + y);
  upperLeftX = left;
  upperLeftY = top;
  const double rightSum = double(scale) * shapeWidth + left;
  const float right = float(rightSum);
  lowerRightX = right;
  const float bottom = float(double(scale) * shapeHeight + top);
  lowerRightY = bottom;
  if (x87Below(rightSum, 0.0) || x87Below(bottom, 0.0)) return result;  // 0x006388f9: st0 unrounded, C0
  if (x87Below(int16_t(crt_ftol(std::floor(double(camera->width)))), left)) return result;  // 0x00638935
  if (x87Below(int16_t(crt_ftol(std::floor(double(camera->height)))), top)) return result;  // 0x0063895e
  return 1;
}

int32_t VFXAppearance::render(int32_t depth) {
  ObjectStandIn* obj = object;
  screenPos = obj->getScreenPos(eye->id - 1);
  const frame_of_ref f = obj->getFrame();
  const double sum = double(UnitX.z) * f.i.z + double(UnitX.y) * f.i.y + double(UnitX.x) * f.i.x;
  float dot = float(sum);
  if (x87Below(sum, -1.0)) dot = -1.0f;  // 0x006389e6: st0 unrounded, C0
  if (!x87BelowOrEqual(dot, 1.0)) dot = 1.0f;  // 0x006389fd
  double degrees = crt_acos(dot) * 57.2957795132;
  if (x87Below(f.i.y, 0.0)) degrees = -degrees;  // 0x00638a22
  float rate = 0;
  int32_t flip = 0;
  const uint8_t sub = subState;
  Shape* shape = type->getShape(state, sub, crt_ftol(degrees), currentFrame, rate, flip);
  currentShape = shape;
  if (obj->isCaptured() && flashed == 0 && flashing == 0) {
    flashing = 1;
    flashTime = 3.0f;
  }
  const double scale = eye->cameraScale == 1 ? 0.5 : 1.0;
  int32_t offsetX = 0, offsetY = 0;
  if (drawOffsetOf(obj, offsetX, offsetY)) {
    screenPos.x = float(double(offsetX) * scale + screenPos.x);
    screenPos.y = float(double(offsetY) * scale + screenPos.y);
  }
  const int32_t frames = int32_t(sub != 0xff ? type->subStates[sub].numFrames : type->states[state].numFrames);
  Element* element = nullptr;
  if (type->delta != 0 && frames >= 2) {
    if (shape != nullptr && shape->frameList != nullptr && type->scaled != 0) {
      ElementList->openGroup(crt_ftol(double(depth) - screenPos.y), 1);
      element = new DeltaElement(shape->frameList, crt_ftol(screenPos.x), crt_ftol(screenPos.y), currentFrame, 0,
                                 table, 1, 0);
      ElementList->add(element);
    }
  } else if (shape != nullptr && shape->frameList != nullptr) {
    ElementList->openGroup(crt_ftol(double(depth) - screenPos.y), 1);
    auto* e = new VFXElement(shape->frameList, screenPos.x, screenPos.y, currentFrame, 0, table,
                             type->scaled != 0 ? 1 : 0, 0);
    std::strcpy(e->name, type->scaled != 0 ? "actor1" : "actor2");
    ElementList->add(e);
  }
  if (object->selected == 1 || object->getNumAttackers() > 0) drawBars();
  if (flashing != 0) {
    if (x87BelowOrEqual(flashTime, 0.0)) {  // 0x00638d10
      flashed = 1;
    } else {
      flashTime = float(double(flashTime) - shell.frameLength);
      drawSelectBox(0xfc);
    }
  }
  obj = object;
  if (obj->selected != 0) {
    const int32_t home = homeTeam->alignment;
    if (obj->getAlignment() == home || obj->getAlignment() == 0 || uint8_t(obj->status) == 2)
      drawSelectBox(0xe1);
    else
      drawSelectBrackets(0xcf);
  }
  if (events.drawTerrainGrid != 0) {
    recalcBounds(eye);
    drawSelectBox(0xe1);
  }
  return 0;
}

void VFXAppearance::setDamageLvl(uint32_t damage) {
  damageSet = 1;
  if (damage == 0) {
    setTypeId(0, 0xff);
    return;
  }
  const uint32_t damaged = type->states[1].numFrames;
  if (type->states[3].numFrames + damaged <= damage) {
    setTypeId(4, 0xff);
  } else if (damaged <= damage) {
    setTypeId(3, 0xff);
    currentFrame = int32_t(damage - damaged);
  } else {
    setTypeId(1, 0xff);
    currentFrame = int32_t(damage);
  }
}

int32_t VFXAppearance::update() {
  int32_t first = 0;
  if (currentFrame == -1) {
    currentFrame = 0;
    first = 1;
  }
  const ActorData& st = type->states[state];
  framesAdvanced = 0;
  const uint32_t frames = animation().numFrames;
  if (frames <= 1) return 1;
  const double t = double(shell.frameLength) + time;
  time = float(t);
  const float steps = float(t * st.frameRate);
  const int32_t count = frameCount;
  if (float(count) > steps) Fatal(uint32_t(count), " Frame Count wrong", nullptr);
  const double whole = std::floor(double(steps));
  if (crt_ftol(whole) > count) {
    framesAdvanced = float(crt_ftol(whole) - count);
    frameCount = crt_ftol(whole);
  }
  if (x87Equal(framesAdvanced, 0.0)) return 1;  // 0x00638f3b
  currentFrame = crt_ftol(double(uint32_t(currentFrame)) + framesAdvanced);
  if (first != 0 && type->delta != 0) currentFrame = 0;
  const ActorData& a = animation();
  const uint32_t n = a.numFrames;
  const bool loops = subState != 0xff ? a.loop != 0 : true;
  if (uint32_t(currentFrame) >= n) {
    if (loops && loopEnd == -1) {
      currentFrame = int32_t(uint32_t(currentFrame) % n);
      return 0;
    }
    if (!loops) {
      currentFrame = int32_t(n - 1);
      return 1;
    }
  }
  if (uint32_t(currentFrame) < uint32_t(loopEnd)) return 1;
  currentFrame = loopStart;
  return 0;
}

void VFXAppearance::destroy() {
  type->removeUsers(this);
  appearanceTypeList->removeAppearance(type);
}

int32_t VFXAppearance::stateExists(int32_t which) {
  if (which < int32_t(type->numStates) && which > -1) return int32_t(type->states[which].numFrames);
  return 0;
}

void VFXAppearance::drawBars() {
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
  if (obj->objectClass != 0x1b || obj == nullptr) return;
  ElementList->openGroup(-50000, 1);
  PolyElementData data{};  // FIX (A): docs/fixes.md (VFXAppearance::drawBars).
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
  if (x87Below(remaining, 0.0)) health = 0.0f;  // 0x0063923c: st0 unrounded, C0
  const double quotient = double(health) / level;
  const float ratio = float(quotient);
  double fill = quotient * width;
  if (x87Below(fill, 1.0) && ratio > 0.001) fill = 1.0;  // 0x00639263
  data.statusBarFill = crt_ftol(fill);
  if (data.statusBarFill > 0) ElementList->add(new PolygonElement(&data, -50000));
}

void VFXAppearance::setTypeId(int32_t newState, uint8_t newSubState) {
  if (newState < int32_t(type->numStates) && newState >= 0) {
    state = newState;
    currentFrame = -1;
    time = 0;
    frameCount = 0;
    subState = 0xff;
    if (newState != 0) {
      changed = 1;
      return;
    }
  }
  if (newSubState != 0xff && newState == 0 && type->subStates != nullptr) subState = newSubState;
  changed = 1;
}
