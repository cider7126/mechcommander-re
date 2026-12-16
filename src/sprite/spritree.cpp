#include "sprite/spritree.h"

#include "sprite/mactor.h"

#include <cmath>
#include <cstdio>

#include "crt/x87cmp.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "crt/ftol.h"
#include "gui/events.h"
#include "sprite/sprtmgr.h"
#include "sprite/vfxshape.h"

// MCX.EXE 2.99.7.2601 @ 0x0078db9c ?packetFinderArray@@3PAKA
const uint32_t packetFinderArray[28] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  4,  5,  9,  10, 11,
                                        12, 13, 14, 15, 16, 17, 18, 19, 20, 13, 12, 0,  21, 22};

namespace {
constexpr int32_t kLegBase = 0, kTorsoBase = 0xcf, kRightArmBase = 0x3af, kLeftArmBase = 0x68f;
}

// MCX.EXE 2.99.7.2601 @ 0x00641660 ?init@SpriteTree@@UAEJPAVFile@@KJ@Z (SpriteTree::init)
int32_t SpriteTree::init(PacketFile* file, uint32_t size, int32_t) {
  preloaded = 0;
  const int32_t result = loadIniFile(file, size);
  numShapes = 0x96f;
  if (!shapes.make(spriteManager->dataHeap, 0x25bc)) return -1;
  for (int32_t i = 0; i < 0x96f; ++i) shapes.words[i] = 0;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006416c0 ?removeShape@SpriteTree@@UAEXPAVShape@@@Z (SpriteTree::removeShape)
void SpriteTree::removeShape(Shape* shape) {
  for (int32_t i = 0; i < numShapes; ++i) {
    if (shapes[i] == shape) shapes.set(i, nullptr);
  }
  for (AppearanceUser* u = usersHead; u != nullptr; u = u->next) {
    auto* a = static_cast<MechActor*>(u->appearance);
    for (Shape*& part : a->shapes) {
      if (part == shape) part = nullptr;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00641720 ?preloadGestures@SpriteTree@@QAEXJM@Z (SpriteTree::preloadGestures)
void SpriteTree::preloadGestures(int32_t, float) {
  if (preloaded != 0) return;
  static const int32_t kGestures[3] = {2, 4, 7};
  int32_t stride = 9;
  uint32_t symmetric = 0;
  auto part = [&](uint32_t fileNum, int32_t partNum, int32_t base, int32_t gesture, int32_t count) {
    for (int32_t i = 0; i < count; ++i) {
      if (fileNum == 0xffffffff || spriteManager == nullptr) continue;
      const uint32_t packet = packetFinderArray[gesture] * uint32_t(stride) + uint32_t(i);
      const uint32_t left = spriteManager->shapeHeap->totalCoreLeft();
      const int32_t percent =
          crt_ftol(double(int32_t(left)) / double(int32_t(spriteManager->shapeHeapSize)) * 100.0);
      if (percent > 50) {
        shapes.set(base + int32_t(packet),
                   spriteManager->getMechShapeData(fileNum, packet, partNum, 1, this, 0));
      } else {
        spriteManager->touchMechShapeData(fileNum, packet, partNum);
      }
    }
  };
  for (const int32_t gesture : kGestures) {
    part(legFile, 0, kLegBase, gesture, 9);
    const SpriteTreeGesture& g = gestures[gesture];
    if (g.symmetrical != 0) symmetric = 1;
    stride = symmetric != 0 ? 0x11 : 0x20;
    part(torsoFile, 1, kTorsoBase, gesture, stride);
    symmetric = g.armSymmetrical != 0 ? 1 : 0;
    stride = symmetric != 0 ? 0x11 : 0x20;
    part(rightArmFile, 2, kRightArmBase, gesture, stride);
    stride = symmetric != 0 ? 0x11 : 0x20;
    part(leftArmFile, 3, kLeftArmBase, gesture, stride);
  }
  preloaded = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00641a90 ?loadIniFile@SpriteTree@@QAEJPAVFile@@K@Z (SpriteTree::loadIniFile)
int32_t SpriteTree::loadIniFile(PacketFile* file, uint32_t size) {
  FitIniFile fit;
  int32_t result = fit.open(file, size, 50);
  if (result != 0) return result;
  result = fit.seekBlock("Main Info");
  if (result != 0) return result;
  char name[52];
  result = fit.readIdString("Name", name, 0x31);
  if (result != 0) return result;
  info = static_cast<SpriteTreeInfo*>(spriteManager->mallocDataRAM(3));
  if (info == nullptr) return -0x4110fff9;
  special = static_cast<SpriteTreeSpecial*>(spriteManager->mallocDataRAM(0x58));
  if (special == nullptr) return -0x4110fff9;
  result = fit.readIdULong("legFileNumber", legFile);
  if (result == 0) result = fit.readIdULong("torsoFileNumber", torsoFile);
  if (result == 0) result = fit.readIdULong("rightArmFileNumber", rightArmFile);
  if (result == 0) result = fit.readIdULong("leftArmFileNumber", leftArmFile);
  if (result == 0) result = fit.seekBlock("Parts");
  if (result == 0) result = fit.readIdUChar("NumParts", info->numParts);
  if (result == 0) result = fit.seekBlock("SpecialInfo");
  if (result != 0) return result;
  SpriteTreeSpecial& s = *special;
  result = fit.readIdFloat("fb_d_xlat", s.fbXlat);
  if (result == 0) result = fit.readIdULong("jumpAirborne", s.jumpAirborne);
  if (result == 0) result = fit.readIdULong("jumpHold", s.jumpHold);
  if (result == 0) result = fit.readIdFloat("jumpStartLandTime", s.jumpStartLandTime);
  if (result == 0) result = fit.readIdFloat("jumpMaxDistance", s.jumpMaxDistance);
  if (result == 0) result = fit.readIdFloat("jumpGravity", s.jumpGravity);
  if (result == 0) result = fit.readIdFloat("jumpStartVel", s.jumpStartVel);
  if (result == 0) result = fit.readIdULong("r_fb_w_fb_frame", s.rfbWfbFrame);
  if (result == 0) result = fit.readIdULong("r_ff_w_ff_frame", s.rffWffFrame);
  if (result == 0) result = fit.readIdULong("s_fb_w_fb_frame", s.sfbWfbFrame);
  if (result == 0) result = fit.readIdULong("s_ff_w_ff_frame", s.sffWffFrame);
  if (result == 0) result = fit.readIdULong("walk_to_w_r_frame", s.walkToWRFrame);
  if (result == 0) result = fit.readIdULong("run_to_r_w_frame", s.runToRWFrame);
  if (result != 0) return result;
  if (fit.readIdULong("walk_to_w_s_frame", s.walkToWSFrame) != 0) s.walkToWSFrame = 0xffffffff;
  if (fit.readIdULong("s_w_to_walk_frame", s.sWToWalkFrame) != 0) s.sWToWalkFrame = 0xffffffff;
  auto flag = [&](const char* id) {
    uint32_t v = 0;
    fit.readIdULong(id, v);
    return v;
  };
  s.stupidJamieReverseFlag = flag("stupidJamieReverseFlag");
  s.otherJamieReverseFlag = flag("OtherJamieReverseFlag");
  s.reallyStupidJamieReverseFlag = flag("reallyStupidJamieReverseFlag");
  s.specialDuaneFlag = flag("specialDuaneFlag");
  s.standToGunPose = flag("standToGunPose");
  s.walkToGunPose = flag("walkToGunPose");
  s.runToGunPose = flag("runToGunPose");
  if (fit.seekBlock("TransitionTable") == 0) {
    transitions = static_cast<char*>(spriteManager->mallocDataRAM(0x32a));
    if (transitions == nullptr) return -0x4110fff6;
    result = fit.readIdCharArray("TransitionArray", transitions, 0x32a);
    if (result != 0) return result;
  } else {
    transitions = nullptr;
  }
  result = fit.seekBlock("Gestures");
  if (result == 0) result = fit.readIdUChar("NumGestures", info->numGestures);
  if (result != 0) return result;
  const uint32_t count = info->numGestures;
  gestures = static_cast<SpriteTreeGesture*>(spriteManager->mallocDataRAM(count * 0x1d));
  if (gestures == nullptr) return -0x4110fff6;
  for (int32_t i = 0; i < int32_t(count); ++i) {
    char block[20];
    std::snprintf(block, sizeof(block), "Gestures%d", i);
    result = fit.seekBlock(block);
    if (result != 0) return result;
    SpriteTreeGesture& g = gestures[i];
    result = fit.readIdUChar("State", g.state);
    if (result == 0) result = fit.readIdULong("NumFrames", g.numFrames);
    if (result == 0) result = fit.readIdFloat("FrameRate", g.frameRate);
    if (result == 0) result = fit.readIdULong("BasePacketNumber", g.basePacket);
    if (result == 0) result = fit.readIdUCharArray("NumRotations", g.numRotations, info->numParts);
    if (result == 0) result = fit.readIdUChar("Symmetrical", g.symmetrical);
    if (result != 0) return result;
    if (fit.readIdUChar("ArmSymmetrical", g.armSymmetrical) != 0) g.armSymmetrical = 1;
    result = fit.readIdUChar("ForwardResult", g.forwardResult);
    if (result == 0) result = fit.readIdUChar("ReverseResult", g.reverseResult);
    if (result == 0) result = fit.readIdFloat("StartVelocity", g.startVelocity);
    if (result == 0) result = fit.readIdFloat("EndVelocity", g.endVelocity);
    if (result != 0) return result;
  }
  fit.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00642230 ?setGesture@SpriteTree@@QAEXJJMMAAHAAM@Z (SpriteTree::setGesture)
void SpriteTree::setGesture(int32_t gesture, int32_t part, float rotation, float, int32_t& flip, float& frameRate) {
  flip = 0;
  frameRate = 0.0f;
  const SpriteTreeGesture& g = gestures[gesture];
  if (g.numFrames == 0) return;
  double r = rotation;
  if (r > 180.0) {
    r = r - 180.0 - 180.0;
  } else if (x87Below(r, -180.0)) {  // 0x00642281
    r = r + 180.0 + 180.0;
  }
  const bool symmetric = (g.symmetrical != 0 && part == 1) || part == 0 || (g.armSymmetrical != 0 && part > 1);
  int32_t mirrored = 0;
  if (x87Below(r, 0.0) && symmetric) {  // 0x006422be
    mirrored = 1;
  }
  frameRate = g.frameRate;
  flip = mirrored;
  if (x87Below(g.frameRate, 0.0)) frameRate = -g.frameRate;  // 0x006422f2
}

// MCX.EXE 2.99.7.2601 @ 0x00642340 ?getGesture@SpriteTree@@QAEPAVShape@@JJMMAAHAAMHH@Z (SpriteTree::getGesture)
Shape* SpriteTree::getGesture(int32_t gesture, int32_t part, float rotation, float, int32_t& flip, float& frameRate,
                              int32_t, int32_t use90) {
  flip = 0;
  frameRate = 0.0f;
  const SpriteTreeGesture& g = gestures[gesture];
  if (g.numFrames == 0) return nullptr;
  if (double(rotation) > 180.0) {
    rotation = float(double(rotation) - 180.0 - 180.0);
  } else if (x87Below(rotation, -180.0)) {  // 0x0064239a
    rotation = float(double(rotation) + 180.0 + 180.0);
  }
  const bool symmetric = (g.symmetrical != 0 && part == 1) || part == 0 || (g.armSymmetrical != 0 && part > 1);
  int32_t mirrored = 0;
  if (x87Below(rotation, 0.0) && symmetric) {  // 0x006423e4
    rotation = -rotation;
    mirrored = 1;
  } else if (x87Below(rotation, 0.0) && !symmetric) {  // 0x00642407
    rotation = float(double(rotation) + 360.0);
  }
  flip = mirrored;
  frameRate = g.frameRate;
  if (x87Below(g.frameRate, 0.0)) frameRate = -g.frameRate;  // 0x00642433
  const uint32_t rotations = g.numRotations[part];
  int32_t frame = int16_t(crt_ftol(std::floor(double(rotations + 1) * double(rotation) * (1.0 / 360.0))));
  if (frame >= 32 && double(rotation) > 180.0 && !symmetric) {
    frame = 31;
    if (uint32_t(frame) == rotations >> 1) flip = 0;
  } else if (frame == 0) {
    flip = 0;
  } else if (uint32_t(frame) == rotations >> 1) {
    flip = 0;
  }
  int32_t step = frame;
  if ((gesture > 13 && gesture < 20) || (gesture > 20 && gesture < 25)) {
    if (frame < 2) step = 0;
    else if (frame < 6) step = 4;
    else if (frame < 10) step = 8;
    else if (frame < 14) step = 12;
    else if (frame < 18) step = 16;
    else if (frame < 22) step = 20;
    else step = frame > 25 ? 28 : 24;
  }
  // FIX (A): docs/fixes.md (SpriteTree::getGesture).
  if (gesture < 0 || gesture >= 28) return nullptr;
  const uint32_t finder = packetFinderArray[gesture];
  uint32_t fileNum = 0;
  int32_t partNum = 0, base = 0;
  uint32_t packet = 0;
  const uint32_t stride = symmetric ? 0x11 : 0x20;
  switch (part) {
    case 0:
      fileNum = legFile, partNum = 0, base = kLegBase, packet = uint32_t(step) + finder * 9;
      break;
    case 1:
      fileNum = torsoFile, partNum = 1, base = kTorsoBase, packet = finder * stride + uint32_t(step);
      break;
    case 2:
      fileNum = leftArmFile, partNum = 3, base = kLeftArmBase, packet = finder * stride + uint32_t(step);
      break;
    case 3:
      fileNum = rightArmFile, partNum = 2, base = kRightArmBase, packet = finder * stride + uint32_t(step);
      break;
    default:
      return nullptr;
  }
  if (fileNum == 0xffffffff || spriteManager == nullptr) return nullptr;
  const int32_t index = base + int32_t(packet);
  // FIX (A): docs/fixes.md (SpriteTree::getGesture).
  if (index < 0 || index >= numShapes) return nullptr;
  Shape* shape = shapes[index];
  if (shape != nullptr) {
    shape->lastTurnUsed = uint32_t(events.turn);
    return shape;
  }
  shape = spriteManager->getMechShapeData(fileNum, packet, partNum, events.turn, this, use90);
  shapes.set(index, shape);
  return shape;
}

// MCX.EXE 2.99.7.2601 @ 0x00642740 ?destroy@SpriteTree@@UAEXXZ (SpriteTree::destroy)
void SpriteTree::destroy() {
  for (int32_t i = 0; i < numShapes; ++i) {
    spriteManager->clearOwnerAt(shapes.words[i]);
  }
  if (shapes.words != nullptr) {
    spriteManager->freeDataRAM(shapes.words);
    shapes.words = nullptr;
    shapes.forget();
  }
  if (gestures != nullptr) {
    spriteManager->freeDataRAM(gestures);
    gestures = nullptr;
  }
  if (special != nullptr) {
    spriteManager->freeDataRAM(special);
    special = nullptr;
  }
  if (info != nullptr) {
    spriteManager->freeDataRAM(info);
    info = nullptr;
  }
  if (transitions != nullptr) {
    spriteManager->freeDataRAM(transitions);
    transitions = nullptr;
  }
}
