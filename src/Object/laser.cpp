// The original's L:\mcx\Object\Laser.cpp: a laser beam or PPC bolt and its type. docs/shots.md.
#include "Object/laser.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "Camera/camera.h"
#include "Engine/ceglist.h"
#include "Engine/cepoly.h"
#include "Engine/crater.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Object/bullet.h"
#include "Object/object.h"
#include "Object/objque.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/canvas.h"
#include "Vfx/sprites.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "crt/x87trig.h"

uint8_t* laserEffectBuffer = nullptr;
uint8_t* laserPane = nullptr;
uint8_t* laserWindow = nullptr;


// MCX.EXE 2.99.7.2601 @ 0x00672f70 ?createInstance@LaserType@@UAEPAVBaseObject@@XZ (LaserType::createInstance)
GameObject* LaserType::createInstance() {
  auto* laser = new (0xd4) Laser;
  if (laser == nullptr) return nullptr;
  laser->BaseObject::init();
  laser->GameObject::init();
  laser->BigGameObject::init();
  laser->owner.object = nullptr;
  laser->target.object = nullptr;
  laser->GameObject::init();
  laser->stage = 0xff;
  laser->timer = 0;
  laser->cool = 0;
  laser->hot = 0;
  laser->owner.setWatcher(nullptr);
  laser->target.setWatcher(nullptr);
  laser->shot.masterId = -1;
  laser->shot.hitLocation = -1;
  laser->shot.damage = 0;
  laser->fieldA0 = 0;
  laser->ownerHotSpot = 0;
  laser->targetPosition = nullptr;
  laser->effectMade = 0;
  laser->justCreated = 1;
  laser->hitDealt = 0;
  if (laser->init(this) != 0) return nullptr;
  laser->field08 = int32_t(NextIdNumber++);
  return laser;
}

// MCX.EXE 2.99.7.2601 @ 0x006731e0 ?destroy@LaserType@@UAEXXZ (LaserType::destroy)
void LaserType::destroy() {
  if (effectShape != nullptr) sprites::forgetTable(effectShape);
  if (typeHeapRunning()) {
    typeHeapFree(stageDuration);
    stageDuration = nullptr;
    typeHeapFree(stageCool);
    stageCool = nullptr;
    typeHeapFree(stageHot);
    stageHot = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00673240 ?init@LaserType@@UAEJPAVFile@@K@Z (LaserType::init)
int32_t LaserType::init(File* objFile, uint32_t fileSize) {
  constexpr int32_t kNoRam = int32_t(0xdcdc0001);
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("LaserData")) != 0) return result;
  if ((result = fit.readIdUChar("PixelWidth", pixelWidth)) != 0) return result;
  if ((result = fit.readIdUChar("NumStages", numStages)) != 0) return result;
  if ((result = fit.readIdULong("DmgLevel", dmgLevel)) != 0) return result;
  if ((result = fit.readIdULong("SoundEffectId", soundEffectId)) != 0) return result;
  if ((result = fit.readIdULong("LaserHitEffect", hitEffect)) != 0) return result;
  if ((result = fit.readIdULong("LaserMissEffect", missEffect)) != 0) return result;
  char shapeName[80];
  if (fit.readIdString("LaserEffectShape", shapeName, 79) == 0) {
    FullPathFileName name;
    name.init(spritePath, shapeName, ".shp");
    File file;
    if ((result = file.open(name.fullName, READ, 50)) != 0) return result;
    const uint32_t size = file.fileSize();
    effectShape = typeHeapMalloc(size);
    if (effectShape == nullptr) return kNoRam;
    file.read(effectShape, int32_t(size));
    sprites::registerTable(effectShape, size);  // FIX (A): its frames read inside its data (docs/sprites.md)
    file.close();
    if ((result = fit.seekBlock("PPCData")) != 0) return result;
    if ((result = fit.readIdULong("numPPCFrames", numPPCFrames)) != 0) return result;
    if ((result = fit.readIdULong("tPPC", tPPC)) != 0) return result;
    if ((result = fit.readIdULong("lPPC", lPPC)) != 0) return result;
    if ((result = fit.readIdULong("bPPC", bPPC)) != 0) return result;
    if ((result = fit.readIdULong("rPPC", rPPC)) != 0) return result;
    if ((result = fit.readIdULong("hitPPC", hitPPC)) != 0) return result;
    if ((result = fit.readIdFloat("lengthPPC", lengthPPC)) != 0) return result;
    if ((result = fit.readIdFloat("animPPC", animPPC)) != 0) return result;
  } else {
    effectShape = nullptr;
  }
  const int32_t stages = numStages;
  if (typeHeapRunning()) {
    stageDuration = reinterpret_cast<float*>(typeHeapMalloc(uint32_t(stages) * 8));
    if (stageDuration == nullptr) return kNoRam;
    stageCool = typeHeapMalloc(uint32_t(stages) * 2);
    if (stageCool == nullptr) return kNoRam;
    stageHot = typeHeapMalloc(uint32_t(stages) * 2);
    if (stageHot == nullptr) return kNoRam;
  } else if (stages != 0 && stageDuration == nullptr) {
    // FIX (A): without the types' heap the original writes its stages through null pointers (it can't happen in
    return kNoRam;
  }
  char block[20];
  for (int32_t i = 0; i < stages; i++) {
    std::snprintf(block, sizeof block, "FLaser%d", i);
    if ((result = fit.seekBlock(block)) != 0) return result;
    if ((result = fit.readIdFloat("StageDuration", stageDuration[i])) != 0) return result;
    if ((result = fit.readIdUChar("StageCool", stageCool[i])) != 0) return result;
    if ((result = fit.readIdUChar("StageHot", stageHot[i])) != 0) return result;
  }
  for (int32_t i = 0; i < stages; i++) {
    std::snprintf(block, sizeof block, "ELaser%d", i);
    if ((result = fit.seekBlock(block)) != 0) return result;
    if ((result = fit.readIdFloat("StageDuration", stageDuration[stages + i])) != 0) return result;
    if ((result = fit.readIdUChar("StageCool", stageCool[stages + i])) != 0) return result;
    if ((result = fit.readIdUChar("StageHot", stageHot[stages + i])) != 0) return result;
  }
  result = ObjectType::init(&fit);
  objectTypeManager->load(int32_t(hitEffect), 1);
  objectTypeManager->load(int32_t(missEffect), 1);
  return result;
}


// MCX.EXE 2.99.7.2601 @ 0x00673070 ?init@Laser@@UAEXXZ (Laser::init)
void Laser::init() {
  GameObject::init();
  stage = 0xff;
  timer = 0;
  cool = 0;
  hot = 0;
  owner.setWatcher(nullptr);
  target.setWatcher(nullptr);
  shot.damage = 0;
  fieldA0 = 0;
  ownerHotSpot = 0;
  targetPosition = nullptr;
  effectMade = 0;
  hitDealt = 0;
  shot.masterId = -1;
  shot.hitLocation = -1;
  justCreated = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00674580 ?init@Laser@@UAEJPAVObjectType@@@Z (Laser::init)
int32_t Laser::init(ObjectType* type) {
  init();
  GameObject::init(type);
  stage = 0xff;
  objectClass = 0xe;
  justCreated = 1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00673120 ?destroy@Laser@@UAEXXZ (Laser::destroy)
void Laser::destroy() {
  delete targetPosition;
  targetPosition = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006745c0 ?setTargetPosition@Laser@@QAEXVvector_3d@@@Z (Laser::setTargetPosition)
void Laser::setTargetPosition(vector_3d newPosition) {
  if (targetPosition == nullptr) targetPosition = new vector_3d;
  *targetPosition = newPosition;
}

// MCX.EXE 2.99.7.2601 @ 0x0065f5e0 ?connect@Laser@@QAEXPAVGameObject@@Vvector_3d@@PAU_WeaponShotInfo@@J@Z (Laser::connect)
void Laser::connect(GameObject* newOwner, vector_3d position, _WeaponShotInfo* info, int32_t hotSpot) {
  owner.setWatcher(newOwner);
  ownerHotSpot = uint32_t(hotSpot);
  setTargetPosition(position);
  if (info != nullptr) {
    const _WeaponShotInfo given = *info;
    shot.init(given.attacker, given.masterId, given.damage, given.hitLocation, given.entryAngle);
  }
}

void Laser::startStage(int32_t base, uint32_t at) {
  auto* type = static_cast<LaserType*>(objectType);
  const bool inTable = at < type->numStages;
  const uint32_t i = uint32_t(base) + at;
  timer = inTable ? type->stageDuration[i] : -1.0f;
  hot = inTable ? type->stageHot[i] : 0;
  cool = inTable ? type->stageCool[i] : 0;
}

void Laser::dealHit() {
  auto* struck = static_cast<GameObject*>(target.object);
  if (struck == nullptr || hitDealt != 0) return;
  shots::hit(struck, &shot, 1);
  hitDealt = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00673770 ?update@Laser@@UAEJXZ (Laser::update)
int32_t Laser::update() {
  auto* type = static_cast<LaserType*>(objectType);
  if (type->effectShape != nullptr) {
    if (justCreated != 0) {
      frame = 0;
      hitDealt = 0;
      frameTimer = type->lengthPPC;
      animTimer = type->animPPC;
      // FIX (A): no sound system (a world with no mission): the original called through the null one.
      if (soundSystem != nullptr) soundSystem->playDigitalSample(type->soundEffectId, 1, this, 0, 0);
    } else {
      double left = double(animTimer) - shell.frameLength;
      animTimer = float(left);
      if (!(left >= 0.0)) animTimer = type->animPPC;
      left = double(frameTimer) - shell.frameLength;
      frameTimer = float(left);
      if (!(left >= 0.0)) {
        frameTimer = type->lengthPPC;
        frame++;
        if (uint32_t(frame) == type->hitPPC) dealHit();
        if (uint32_t(frame) == type->numPPCFrames) return 0;
      }
    }
    justCreated = 0;
    return 1;
  }
  auto* shooter = static_cast<GameObject*>(owner.object);
  auto stages = [&] { return shooter != nullptr && shooter->getAlignment() == 1 ? 0 : int32_t(type->numStages); };
  if (stage == 0xff) {
    stage = 0;
    startStage(stages(), 0);
  } else if (timer >= 0.0f) {
    timer = float(double(timer) - shell.frameLength);
  } else {
    stage++;
    if (stage >= type->numStages) {
      dealHit();
      return 0;
    }
    startStage(stages(), stage);
  }
  justCreated = 0;
  return 1;
}

namespace {

void putInt(uint8_t* block, int32_t offset, uint32_t value) { std::memcpy(block + offset, &value, 4); }
int32_t intAt(const uint8_t* block, int32_t offset) {
  int32_t value;
  std::memcpy(&value, block + offset, 4);
  return value;
}

void setVertex(SCRNVERTEX& v, double x, double y, uint32_t color) {
  v.vx = uint32_t(crt_ftol(x));
  v.vy = uint32_t(crt_ftol(y));
  v.vc = color;
}

}

// MCX.EXE 2.99.7.2601 @ 0x00673b90 ?render@Laser@@UAEXXZ (Laser::render)
void Laser::render() {
  if (justCreated != 0) return;
  auto* shooter = static_cast<GameObject*>(owner.object);
  if (shooter == nullptr) return;
  const vector_3d from = shooter->getPositionFromHS(ownerHotSpot);
  auto* struck = static_cast<GameObject*>(target.object);
  if (struck != nullptr)
    setTargetPosition(struck->getPositionFromHS(struck->objectClass == 0x1e ? uint32_t(-1) : ownerHotSpot));
  auto* type = static_cast<LaserType*>(objectType);
  const bool ppc = type->effectShape != nullptr;

  if ((ppc ? frame == 0 : stage == 0) && struck != nullptr && targetPosition != nullptr) {
    vector_3d& to = *targetPosition;
    const double dx = double(to.x) - from.x;
    const float dxf = float(dx);
    const float dyf = float(double(to.y) - from.y);
    const float dzf = float(double(to.z) - from.z);
    const double length = std::sqrt((double(dzf) * dzf + double(dyf) * dyf) + double(dxf) * dxf);
    const float lengthf = float(length);
    double ux = dx;
    float uy = dyf, uz = dzf;
    if (length > 0.0 || length < 0.0) {
      ux = double(dxf) / lengthf;
      uy = float(double(dyf) / lengthf);
      uz = float(double(dzf) / lengthf);
    }
    double reach;
    if (ppc)
      reach = double(type->lengthPPC) - frameTimer;
    else
      reach = double(type->numStages > 0 ? type->stageDuration[type->numStages] : -1.0f) - timer;
    const float scale = float(reach * lengthf);
    const double x = ux * scale + from.x;
    const float y = float(double(from.y) + float(double(uy) * scale));
    const float z = float(double(from.z) + float(double(uz) * scale));
    to.x = float(x);
    to.y = y;
    to.z = z;
  }

  if (effectMade == 0 && (ppc ? uint32_t(frame) == type->hitPPC : stage != 0)) {
    effectMade = 1;
    GameObject* effect = createObject(int32_t(struck != nullptr ? type->hitEffect : type->missEffect));
    if (effect != nullptr) {
      if (targetPosition != nullptr) effect->setPosition(*targetPosition);
      // FIX (A): no object list (a world with no mission): the original reads through the null one.
      if (objectList != nullptr && objectList->head != nullptr) objectList->head->addNode(effect);
      // FIX (A): no crater manager, likewise.
      if (struck == nullptr && targetPosition != nullptr && craterManager != nullptr)
        craterManager->addCrater(7, *targetPosition, 1);
    }
  }

  // FIX (A): no target position (never connected), no camera or no element list: the original reads through the
  if (targetPosition == nullptr || eye == nullptr || ElementList == nullptr) return;
  vector_3d start = from, end = *targetPosition;
  // FIX (A): with no terrain the original used uninitialized stack vectors; 0 here.
  vector_2d start100{}, start50{}, end100{}, end50{};
  if (land != nullptr) {
    land->projectTerrain(start, start100, start50);
    land->projectTerrain(end, end100, end50);
  }
  float x1, y1, x2, y2;
  if (eye->cameraScale == 1) {
    x1 = float(double(start50.x) - eye->screen50.x + eye->halfWidth);
    y1 = float(double(start50.y) - eye->screen50.y + eye->halfHeight);
    x2 = float(double(end50.x) - eye->screen50.x + eye->halfWidth);
    y2 = float(double(end50.y) - eye->screen50.y + eye->halfHeight);
  } else {
    x1 = float(double(start100.x) - eye->screen100.x + eye->halfWidth);
    y1 = float(double(start100.y) - eye->screen100.y + eye->halfHeight);
    x2 = float(double(end100.x) - eye->screen100.x + eye->halfWidth);
    y2 = float(double(end100.y) - eye->screen100.y + eye->halfHeight);
  }

  PolyElementData data{};
  data.numVertices = 4;
  if (!ppc) {
    const float width = float(int32_t(type->pixelWidth));
    const float across = float(crtCos(double(shooter->relViewFacingTo(*targetPosition)) * 57.2957795132) * width);
    const float down = float(crtSin(double(shooter->relViewFacingTo(*targetPosition)) * 57.2957795132) * width);
    ElementList->openGroup(crt_ftol(y1), 1);
    const int32_t depth = crt_ftol((double(y2) + y1) * 0.5f);
    const uint32_t color = cool << 16;
    setVertex(data.vertices[0], double(across) + x1, double(y1) + down, color);
    setVertex(data.vertices[1], double(across) + x2, double(y2) + down, color);
    setVertex(data.vertices[2], double(x2) - across, double(y2) - down, color);
    setVertex(data.vertices[3], double(x1) - across, double(y1) - down, color);
    ElementList->add(new PolygonElement(&data, depth));
    if (hot == cool) return;
    const double halfAcross = double(across) * 0.5;
    const float halfDown = float(double(down) * 0.5);
    setVertex(data.vertices[0], halfAcross + x1, double(y1) + halfDown, color);
    setVertex(data.vertices[3], double(x1) - halfAcross, double(y1) - halfDown, color);
    setVertex(data.vertices[2], double(x2) - halfAcross, double(y2) - halfDown, color);
    setVertex(data.vertices[1], halfAcross + x2, double(y2) + halfDown, color);
    ElementList->add(new PolygonElement(&data, depth));
    return;
  }

  if (laserEffectBuffer == nullptr) {
    // FIX (A): no system heap: the original calls through the null one.
    if (systemHeap == nullptr) return;
    laserEffectBuffer = static_cast<uint8_t*>(systemHeap->malloc(0x10000));
    laserPane = static_cast<uint8_t*>(systemHeap->malloc(0x14));
    laserWindow = static_cast<uint8_t*>(systemHeap->malloc(0x14));
    // FIX (A): a block not given (the heap full): the original writes through the null one.
    if (laserPane == nullptr || laserWindow == nullptr) return;
    const int32_t right = int32_t(type->rPPC - type->lPPC), bottom = int32_t(type->bPPC - type->tPPC);
    putInt(laserPane, 4, 0);
    putInt(laserPane, 8, 0);
    putInt(laserPane, 0xc, uint32_t(right));
    putInt(laserPane, 0x10, uint32_t(bottom));
    putInt(laserWindow, 0, laserEffectBuffer != nullptr ? systemHeap->addressOf(laserEffectBuffer) : 0);
    putInt(laserWindow, 4, uint32_t(right + 1));
    putInt(laserWindow, 8, uint32_t(bottom + 1));
    putInt(laserWindow, 0xc, 0);
    putInt(laserPane, 0, systemHeap->addressOf(laserWindow));
    putInt(laserWindow, 0x10, 0);
  }
  // FIX (A): no buffer or blocks (the heap full when they were made): the original draws through the null ones.
  if (laserEffectBuffer == nullptr || laserPane == nullptr || laserWindow == nullptr) return;
  WINDOW window{laserEffectBuffer, intAt(laserWindow, 4), intAt(laserWindow, 8), nullptr, nullptr};
  PANE pane{&window, intAt(laserPane, 4), intAt(laserPane, 8), intAt(laserPane, 0xc), intAt(laserPane, 0x10)};
  // FIX (A): a window larger than its buffer of 0x10000 bytes (LPPC..BPPC over about 255 x 255 pixels): the
  const int64_t windowWidth = int64_t(window.x_max) + 1, windowHeight = int64_t(window.y_max) + 1;
  if (windowWidth > 0 && windowHeight > 0 && windowWidth * windowHeight > 0x10000) return;
  AG_shape_draw(&pane, type->effectShape, frame, 0, 0);
  const int32_t width = type->pixelWidth;
  const int32_t top = crt_ftol(y1);
  ElementList->openGroup(top, 1);
  data.vertices[0] = {uint32_t(crt_ftol(x1)), uint32_t(top), 0, uint32_t(pane.x0) << 16, uint32_t(pane.y0) << 16, 0};
  data.vertices[3] = {uint32_t(crt_ftol(x1)), uint32_t(crt_ftol(double(y1) - width)), 0, uint32_t(pane.x0) << 16,
                      uint32_t(pane.y1) << 16, 0};
  data.vertices[2] = {uint32_t(crt_ftol(x2)), uint32_t(crt_ftol(double(y2) - width)), 0, uint32_t(pane.x1) << 16,
                      uint32_t(pane.y1) << 16, 0};
  data.vertices[1] = {uint32_t(crt_ftol(x2)), uint32_t(crt_ftol(y2)), 0, uint32_t(pane.x1) << 16,
                      uint32_t(pane.y0) << 16, 0};
  data.texture = laserEffectBuffer;
  data.textureWidth = window.x_max;
  data.textureHeight = window.y_max;
  data.table = nullptr;
  ElementList->add(new PolygonElement(&data, crt_ftol((double(y2) + y1) * 0.5f)));
}
