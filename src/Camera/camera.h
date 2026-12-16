#pragma once
#include <cstddef>
#include <cstdint>

#include "Lib/cvmath.h"

class FitIniFile;
struct PANE;
class TerrainWindow;
class UserHeap;
class aObject;

struct CamData {
  float pixelScalar = 0;        // +0x00
  float projectionAngle = 0;    // +0x04
  int32_t cameraScale = 0;      // +0x08
  float height = 0;             // +0x0c
  float width = 0;              // +0x10
  uint32_t left = 0;            // +0x14
  uint32_t top = 0;             // +0x18
  int32_t field1c = 0;          // +0x1c
  uint8_t backgroundColor = 0;  // +0x20
  int32_t hazeLevel = 0;        // +0x24
  uint8_t ready = 0;            // +0x28
  vector_3d position{};         // +0x2c
  int32_t partNumber = 0;       // +0x38
  int32_t objectClassId = 0;    // +0x3c
};
static_assert(sizeof(CamData) == 0x40 && offsetof(CamData, position) == 0x2c, "CamData's layout");

class Camera {
 public:
  float pixelScalar = 0;           // +0x04
  float projectionAngle = 0;       // +0x08
  float projSin = 0;               // +0x0c
  float projCos = 0;               // +0x10
  float width = 0;                 // +0x14
  float height = 0;                // +0x18
  float halfWidth = 0;             // +0x1c
  float halfHeight = 0;            // +0x20
  vector_2d screen100{};           // +0x24
  vector_2d screen50{};            // +0x2c
  vector_2d lastScreen100{};       // +0x34
  vector_2d lastScreen50{};        // +0x3c
  int32_t mode = 0;                // +0x44
  uint8_t backgroundColor = 0;     // +0x48
  int32_t hazeLevel = 0;           // +0x4c
  int32_t hazeInc = 0;             // +0x50
  int32_t field54 = 0;             // +0x54
  int32_t mainWindow = 0;          // +0x58
  void* target = nullptr;          // +0x5c
  int32_t partNumber = 0;          // +0x60
  int32_t objectClassId = 0;       // +0x64
  void* fallbackTarget = nullptr;  // +0x68
  uint8_t field6c[0xc] = {};       // +0x6c
  vector_3d lastFacing{};          // +0x78
  vector_3d field84{};             // +0x84
  vector_3d scrollFrom{};          // +0x90
  int32_t scrollDone = 0;          // +0x9c
  float jumpThreshold = 0;         // +0xa0
  float camSpeed = 0;              // +0xa4
  float camDistance = 0;           // +0xa8
  int32_t changed = 0;             // +0xac
  int32_t fieldB0 = 0;             // +0xb0
  float distanceFactor = 0;        // +0xb4
  TerrainWindow* terrainWindow = nullptr;  // +0xb8
  vector_3d position{};            // +0xbc
  uint8_t fieldC8[8] = {};         // +0xc8
  int32_t id = 0;                  // +0xd0
  uint8_t ready = 0;               // +0xd4
  int32_t active = 0;              // +0xd8
  void* window = nullptr;          // +0xdc
  int32_t cameraScale = 0;         // +0xe0
  int32_t swoopy = 0;              // +0xe4
  int32_t settled = 0;             // +0xe8
  int32_t scrollyCam = 0;          // +0xec
  int32_t scrolling = 0;           // +0xf0
  float speedFactor = 0;           // +0xf4
  float distanceThreshold = 0;     // +0xf8
  float minScrollSpeed = 0;        // +0xfc

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);

  // vtable 0x0078069c
  virtual ~Camera() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006ae550 ?init@Camera@@UAEJPAUCamData@@H@Z (Camera::init)
  virtual int32_t init(CamData* data, int32_t hasTarget);
  virtual int32_t init(FitIniFile* file, int32_t hasTarget, int32_t cameraId);
  virtual void init();
  virtual int32_t update();
  // MCX.EXE 2.99.7.2601 @ 0x006af420 ?render@Camera@@UAEXXZ (Camera::render)
  virtual void render();
  virtual int32_t activate();
  virtual void deactivate();
  virtual int32_t changeTarget(int32_t part, int32_t objectId, int32_t jump);
  virtual int32_t changeTarget(void* object, int32_t jump);

  float getScaleFactor();
  vector_3d getPosition();
  int32_t buildScaleTable();
  void prepareBackground();
  uint32_t inverseProject(vector_2d& screen, vector_3d& world);
  int32_t vertexProject(int32_t block, int32_t vertex, vector_2d& screen);
  void scrollCamera(int32_t dx, int32_t dy);
  void setPosition(vector_3d pos);
};

class TerrainCamera : public Camera {
 public:
  using Camera::init;
  void init() override;
  int32_t init(FitIniFile* file);
};

// The real calls the hooks below default to. FIX (A): docs/fixes.md (CameraHooks).
void* cameraFindObject(int32_t part, int32_t objectId);  // ObjectQueue::findObjectFromPart 0x0068e720, findObjectId 0x0068e6c0
void cameraShowWindow(Camera* camera);                   // 0x006afa9a to 0x006afabe
void cameraRenderCraters();                              // CraterManager::render 0x006b4580
void cameraRenderObjects();                              // ObjectQueue::render 0x0068e520
void cameraScenarioRender(aObject* window);              // Scenario::render 0x0072fc30
vector_3d cameraObjectPosition(void* object);          // Camera::changeTarget 0x006afb30's jump
int32_t cameraFollowTarget(Camera* camera, vector_3d& pos);  // Camera::update 0x006aebc3 to 0x006af339

void* cameraSession();                                   // MultiPlayer +0x4, the SessionManager (inline in 0x006ad680)

struct CameraHooks {
  vector_3d (*objectPosition)(void* object) = cameraObjectPosition;  // inline in 0x006afb30 (Camera::changeTarget)
  void* (*findObject)(int32_t part, int32_t objectId) = cameraFindObject;  // stands for ObjectQueue::findObjectFromPart 0x0068e720, findObjectId 0x0068e6c0
  // update following its target, 0x006aebc0 to 0x006af339
  int32_t (*followTarget)(Camera* camera, vector_3d& pos) = cameraFollowTarget;
  int32_t (*makeWindow)(Camera* camera, uint32_t left, uint32_t top, uint32_t right, uint32_t bottom,
                        int32_t cameraId) = nullptr;  // inline in 0x006ae154 to 0x006ae311 (Camera::init's window, last viewWindow::setWindowCamera 0x006ad820)
  void (*showWindow)(Camera* camera) = cameraShowWindow;  // stands for Terrain::newWindow 0x0073bfa0, TerrainWindow::update 0x0073c940
  PANE* (*windowPane)(Camera* camera) = nullptr;  // inline in 0x006af420 (Camera::render)
  void (*renderCraters)() = cameraRenderCraters;  // stands for CraterManager::render 0x006b4580
  void (*renderObjects)() = cameraRenderObjects;  // stands for ObjectQueue::render 0x0068e520
  int32_t (*circlePoint)(Camera* camera, int32_t& x, int32_t& y) = nullptr;  // inline in 0x006af62f to 0x006af72c (the circle at the target)
  void (*destroyWindow)(Camera* camera) = nullptr;  // inline in 0x006b0cc0 (CameraList::removeAll)
  void (*destroyMainHolder)() = nullptr;  // inline in 0x006b0330 (CameraList::destroy)
  void (*scenarioRender)(aObject* window) = cameraScenarioRender;  // stands for Scenario::render 0x0072fc30
  void* (*session)() = cameraSession;  // inline in 0x006ad680 (viewWindow::display)
  uint32_t (*inverseProject)(Camera* camera, vector_2d& screen, vector_3d& world) = nullptr;  // stands for Camera::inverseProject 0x006ae7d0 (the callers' tests)
  void (*afterList)(Camera* camera) = nullptr;  // UPGRADE (sharp ground): docs/sharp-terrain.md
};
extern CameraHooks cameraHooks;

extern Camera* eye;               // 0x007f0918
extern uint8_t* scaleTable;       // 0x007f091c
extern int32_t leaveSwoopyOff;    // 0x007f0928
extern int32_t scaleEntry[7];     // 0x00793edc
extern UserHeap* cameraHeap;
extern int32_t drawCameraCircle;    // 0x007f092c
extern uint8_t* pauseShape;         // 0x007f0930
extern uint8_t* askedShape;         // 0x007f0934
extern float currentScaleFactor;    // 0x007f093c
extern int32_t lastZoom;            // 0x007f0940
