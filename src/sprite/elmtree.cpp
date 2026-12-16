#include "sprite/elmtree.h"

#include <cmath>
#include <cstdio>

#include "crt/x87cmp.h"
#include "Camera/camera.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "crt/ftol.h"
#include "gui/events.h"
#include "sprite/lactor.h"
#include "sprite/sprtmgr.h"
#include "sprite/vfxshape.h"

// MCX.EXE 2.99.7.2601 @ 0x0063ac00 ?init@ElementalTree@@UAEJPAVFile@@KJ@Z (ElementalTree::init)
int32_t ElementalTree::init(PacketFile* file, uint32_t size, int32_t keepIt) {
  const int32_t result = loadIniFile(file, size);
  if (result != 0) return result;
  keep = keepIt;
  numShapes = uint32_t(spriteManager->getShapePackets(appearanceNum & 0xffffff));
  if (!shapes.make(spriteManager->dataHeap, numShapes * 4)) return -0x4110fff6;
  for (uint32_t i = 0; i < (numShapes & 0x3fffffff); ++i) shapes.words[i] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0063ac80 ?removeShape@ElementalTree@@UAEXPAVShape@@@Z (ElementalTree::removeShape)
void ElementalTree::removeShape(Shape* shape) {
  for (int32_t i = 0; i < int32_t(numShapes); ++i) {
    if (shapes[i] == shape) {
      shapes.set(i, nullptr);
      return;
    }
  }
  for (AppearanceUser* u = usersHead; u != nullptr; u = u->next) {
    auto* a = static_cast<ElementalActor*>(u->appearance);
    if (a->currentShapeBlock == heapObjectAddress(spriteManager->dataHeap, shape)) a->currentShapeBlock = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0063ace0 ?preloadGestures@ElementalTree@@QAEXJM@Z (ElementalTree::preloadGestures)
void ElementalTree::preloadGestures(int32_t, float) {}

// MCX.EXE 2.99.7.2601 @ 0x0063acf0 ?loadIniFile@ElementalTree@@QAEJPAVFile@@K@Z (ElementalTree::loadIniFile)
int32_t ElementalTree::loadIniFile(PacketFile* file, uint32_t size) {
  FitIniFile fit;
  int32_t result = fit.open(file, size, 50);
  if (result != 0) return result;
  jumpMaxDistance = static_cast<float*>(spriteManager->mallocDataRAM(4));
  if (jumpMaxDistance == nullptr) return -0x1522fff7;
  result = fit.seekBlock("SpecialInfo");
  if (result == 0) result = fit.readIdFloat("jumpMaxDistance", *jumpMaxDistance);
  if (result == 0) result = fit.seekBlock("Gestures");
  if (result == 0) result = fit.readIdULong("NumGestures", numGestures);
  if (result != 0) return result;
  const uint32_t count = numGestures;
  gestures = static_cast<ElementalGesture*>(spriteManager->mallocDataRAM(count * 0x12));
  if (gestures == nullptr) return -0x4110fff6;
  for (int32_t i = 0; i < int32_t(count); ++i) {
    char block[20];
    std::snprintf(block, sizeof(block), "Gestures%d", i);
    result = fit.seekBlock(block);
    if (result != 0) return result;
    ElementalGesture& g = gestures[i];
    result = fit.readIdUChar("State", g.state);
    if (result == 0) result = fit.readIdULong("NumFrames", g.numFrames);
    if (result == 0) result = fit.readIdFloat("FrameRate", g.frameRate);
    if (result == 0) result = fit.readIdULong("BasePacketNumber", g.basePacket);
    if (result == 0) result = fit.readIdUChar("NumRotations", g.numRotations);
    if (result == 0) result = fit.readIdFloat("Velocity", g.velocity);
    if (result != 0) return result;
  }
  fit.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0063af50 ?setGesture@ElementalTree@@QAEXJMAAM@Z (ElementalTree::setGesture)
void ElementalTree::setGesture(int32_t gesture, float, float& frameRate) {
  frameRate = 0.0f;
  if (gesture < 0 || gesture >= int32_t(numGestures)) return;
  const ElementalGesture& g = gestures[gesture];
  if (g.numFrames == 0) return;
  frameRate = g.frameRate;
  if (x87Below(g.frameRate, 0.0)) frameRate = -g.frameRate;  // 0x0063afd3
}

// MCX.EXE 2.99.7.2601 @ 0x0063b010 ?getGesture@ElementalTree@@QAEPAVShape@@JMAAMH@Z (ElementalTree::getGesture)
Shape* ElementalTree::getGesture(int32_t gesture, float rotation, float& frameRate, int32_t) {
  frameRate = 0.0f;
  if (gesture < 0 || gesture >= int32_t(numGestures)) return nullptr;
  const ElementalGesture& g = gestures[gesture];
  if (g.numFrames == 0) return nullptr;
  double r = rotation;
  if (r > 180.0) {
    r = r - 180.0 - 180.0;
  } else if (x87Below(r, -180.0)) {  // 0x0063b066
    r = r + 180.0 + 180.0;
  }
  if (x87Below(r, 0.0)) r += 360.0;  // 0x0063b07f
  frameRate = g.frameRate;
  if (x87Below(g.frameRate, 0.0)) frameRate = -g.frameRate;  // 0x0063b095
  const int32_t rotations = g.numRotations;
  int32_t frame = int16_t(crt_ftol(std::floor(r * double(rotations + 1) * (1.0 / 360.0))));
  if (frame >= rotations) frame = rotations - 1;
  float scale = 1.0f;
  if (eye != nullptr) scale = eye->cameraScale == 1 ? 0.5f : 1.0f;
  uint32_t packet = g.basePacket + uint32_t(frame * 2);
  if (scale != 1.0f) packet += 1;
  if (packet >= numShapes) return nullptr;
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

// MCX.EXE 2.99.7.2601 @ 0x0063b1a0 ?destroy@ElementalTree@@UAEXXZ (ElementalTree::destroy)
void ElementalTree::destroy() {
  for (int32_t i = 0; i < int32_t(numShapes); ++i) {
    spriteManager->clearOwnerAt(shapes.words[i]);
  }
  spriteManager->freeDataRAM(shapes.words);
  shapes.words = nullptr;
  shapes.forget();
  spriteManager->freeDataRAM(jumpMaxDistance);
  jumpMaxDistance = nullptr;
  spriteManager->freeDataRAM(gestures);
  gestures = nullptr;
}
