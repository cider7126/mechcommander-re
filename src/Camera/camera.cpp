#include "Camera/camera.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/sessionmanager.h"
#include "network/multplyr.h"

#include <cmath>
#include <cstdio>

#include "crt/x87cmp.h"
#include "Camera/camlist.h"
#include "Camera/viewwin.h"
#include "Color/Color.h"
#include "Engine/ceglist.h"
#include "Engine/crater.h"
#include "Engine/celement.h"
#include "Engine/font.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/gameobj.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "mission/scenario.h"
#include "Terrain/vertex.h"
#include "Vfx/canvas.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "Vfx/vfx3d.h"
#include "crt/ftol.h"
#include "gui/afont.h"
#include "gui/asystem.h"
#include "gui/awindow.h"
#include "gui/aport.h"
#include "gui/events.h"
#include "iface/iface.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"

CameraHooks cameraHooks;

Camera* eye = nullptr;
uint8_t* scaleTable = nullptr;
int32_t leaveSwoopyOff = 0;
int32_t scaleEntry[7] = {9, 4, 3, 2, 1, -2, -4};
UserHeap* cameraHeap = nullptr;
int32_t drawCameraCircle = 0;
uint8_t* pauseShape = nullptr;
uint8_t* askedShape = nullptr;
float currentScaleFactor = 0;
int32_t lastZoom = 0;

namespace {
constexpr double DEGREES_TO_RADIANS = 0.0174532925199;
constexpr double RADIANS_TO_DEGREES = 57.2957795132;
constexpr double SIXTY_DEGREES = 1.047197551194;

void darkenScreen() {
  const uint8_t* table = gamePalette->getHazePalette(-7);
  SCRNVERTEX corners[4] = {};
  corners[1].vx = uint32_t(application->width() - 1);
  corners[2].vx = uint32_t(application->width() - 1);
  corners[2].vy = uint32_t(application->height() - 1);
  corners[3].vy = uint32_t(application->height() - 1);
  VFX_translate_polygon(screenPort->frame(), 4, corners, table);
}
uint8_t* loadShape(uint8_t*& shape, const char* name, const char* error) {
  if (shape == nullptr) {
    FullPathFileName path;
    path.init(artPath, name, ".shp");
    File file;
    const int32_t result = file.open(path, READ, 50);
    Assert(result == 0, uint32_t(result), error);
    const uint32_t size = file.fileSize();
    shape = static_cast<uint8_t*>(objectCache->malloc(size));
    file.read(shape, int32_t(size));
    file.close();
    // FIX (A): docs/fixes.md (loadShape).
    sprites::registerTable(shape, size);
  }
  return shape;
}
}

// MCX.EXE 2.99.7.2601 @ 0x0063df30 ?getScaleFactor@Camera@@QAEMXZ (Camera::getScaleFactor, emitted in Mactor.obj)
float Camera::getScaleFactor() { return cameraScale != 1 ? 1.0f : 0.5f; }

// MCX.EXE 2.99.7.2601 @ 0x006ad4b0 ?getPosition@Camera@@QAE?AVvector_3d@@XZ (Camera::getPosition)
vector_3d Camera::getPosition() { return position; }

// MCX.EXE 2.99.7.2601 @ 0x006adeb0 ??2Camera@@SAPAXI@Z (Camera::operator_new)
void* Camera::operator new(size_t size) noexcept { return heapObjectNew(cameraHeap, size, 0x100); }

// MCX.EXE 2.99.7.2601 @ 0x006aded0 ??3Camera@@SAXPAX@Z (Camera::operator_delete)
void Camera::operator delete(void* p) { heapObjectDelete(cameraHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x006adef0 ?buildScaleTable@Camera@@QAEJXZ (Camera::buildScaleTable)
int32_t Camera::buildScaleTable() {
  auto* table = static_cast<uint8_t*>(cameraHeap->malloc(0x700));
  scaleTable = table;
  if (table == nullptr) return 0x12120001;
  for (int32_t entry : scaleEntry)
    for (int32_t j = 0; j < 0x100; j++) *table++ = uint8_t(j / (entry + 1));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006adf50 ?init@Camera@@UAEJPAVFitIniFile@@HJ@Z (Camera::init)
int32_t Camera::init(FitIniFile* file, int32_t hasTarget, int32_t cameraId) {
  int32_t result;
  if (scaleTable == nullptr && (result = buildScaleTable()) != 0) return result;
  if ((result = file->readIdFloat("PixelScalar", pixelScalar)) != 0) return result;
  if ((result = file->readIdFloat("ProjectionAngle", projectionAngle)) != 0) return result;
  if ((result = file->readIdFloat("PositionX", position.x)) != 0) return result;
  if ((result = file->readIdFloat("PositionY", position.y)) != 0) return result;
  if ((result = file->readIdFloat("PositionZ", position.z)) != 0) return result;
  if ((result = file->readIdUChar("BackgroundColor", backgroundColor)) != 0) return result;
  if ((result = file->readIdUChar("Ready", ready)) != 0) return result;
  if ((result = file->readIdLong("HazeLevel", hazeLevel)) != 0) return result;
  if ((result = file->readIdLong("HazeInc", hazeInc)) != 0) return result;
  if ((result = file->readIdLong("CameraScale", cameraScale)) != 0) return result;
  uint32_t left, top, right, bottom;
  if (file->readIdULong("WindowLeft", left) == 0) {
    if ((result = file->readIdULong("WindowTop", top)) != 0) return result;
    if ((result = file->readIdULong("WindowRight", right)) != 0) return result;
    if ((result = file->readIdULong("WindowBottom", bottom)) != 0) return result;
    int32_t main;
    mainWindow = file->readIdLong("MainWindow", main) == 0 ? main : 0;
    if (cameraHooks.makeWindow && (result = cameraHooks.makeWindow(this, left, top, right, bottom, cameraId)) != 0)
      return result;
    id = cameraId;
    width = float(double(right - left));
    height = float(double(bottom - top));
    projSin = float(std::sin(double(projectionAngle) * DEGREES_TO_RADIANS));
    projCos = float(std::cos(double(projectionAngle) * DEGREES_TO_RADIANS));
    halfWidth = float(double(right - left) * 0.5);
    halfHeight = float(double(height) * 0.5);
  } else {
    window = nullptr;
    const float w = float(int32_t(globalPane->x1 - globalPane->x0));
    const float h = float(int32_t(globalPane->y1 - globalPane->y0));
    width = w;
    height = h;
    projSin = float(std::sin(double(projectionAngle) * DEGREES_TO_RADIANS));
    projCos = float(std::cos(double(projectionAngle) * DEGREES_TO_RADIANS));
    halfWidth = float(double(w) * 0.5);
    halfHeight = float(double(h) * 0.5);
  }
  if (hasTarget == 0) {
    mode = 0;
    settled = 0;
    return 0;
  }
  if ((result = file->readIdLong("ObjectClassId", objectClassId)) != 0) return result;
  if ((result = file->readIdLong("partNumber", partNumber)) != 0) return result;
  if (file->readIdLong("SwoopyCamOff", leaveSwoopyOff) != 0) leaveSwoopyOff = 0;
  if (file->readIdLong("ScrollyCam", scrollyCam) != 0) scrollyCam = 0;
  if (file->readIdFloat("DistanceThreshold", distanceThreshold) != 0) distanceThreshold = 10.0f;
  if (file->readIdFloat("MinScrollSpeed", minScrollSpeed) != 0) distanceThreshold = 90.0f;
  if (file->readIdFloat("SpeedFactor", speedFactor) != 0) speedFactor = 50.0f;
  if (file->readIdFloat("CamDistance", camDistance) != 0) camDistance = 50.0f;
  if (file->readIdFloat("DistanceFactor", distanceFactor) != 0) distanceFactor = 25.0f;
  if (file->readIdFloat("CamSpeed", camSpeed) != 0) camSpeed = 50.0f;
  if (file->readIdFloat("JumpThreshold", jumpThreshold) != 0) jumpThreshold = 250.0f;
  mode = 1;
  settled = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ae7c0 ?prepareBackground@Camera@@QAEXXZ (Camera::prepareBackground)
void Camera::prepareBackground() {}

// MCX.EXE 2.99.7.2601 @ 0x006ae7d0 ?inverseProject@Camera@@QAEKAAVvector_2d@@AAVvector_3d@@@Z (Camera::inverseProject)
uint32_t Camera::inverseProject(vector_2d& screen, vector_3d& world) {
  if (cameraHooks.inverseProject) return cameraHooks.inverseProject(this, screen, world);  // FIX (A): docs/fixes.md (CameraHooks::inverseProject)
  TerrainWindow* w = terrainWindow;
  VertexManager* vm = Terrain::vertexManager;
  const int32_t sx = int16_t(crt_ftol(std::floor(double(screen.x))));
  const int32_t sy = int16_t(crt_ftol(std::floor(double(screen.y))));
  uint32_t nearest = 0;
  int32_t index = 0;
  int32_t best = 0x40000000;
  for (int32_t i = 0; i < w->numVertices; i++) {
    const Vertex& v = w->vertices[i];
    const int32_t dx = sx - v.px, dy = sy - v.py;
    const int32_t d = int32_t(uint32_t(dy) * uint32_t(dy) + uint32_t(dx) * uint32_t(dx));
    if (d < best) {
      best = d;
      nearest = vm->addressOf(&v);
      index = i;
    }
  }
  float angle = 0.0f;
  float dist = 1e7f;
  TerrainBlock* found = nullptr;
  auto* tiles = static_cast<TerrainBlock*>(w->tiles);
  for (int32_t t = 0; t < w->numTiles; t++) {
    TerrainBlock& b = tiles[t];
    if (b.vertices[0] != nearest && b.vertices[1] != nearest && b.vertices[2] != nearest &&
        b.vertices[3] != nearest)
      continue;
    float a[4];
    for (int32_t k = 0; k < 4; k++) {
      const Vertex* v = b.vertex(k);
      float dx = float(double(screen.x) - double(v->px));
      float dy = float(double(screen.y) - double(v->py));
      float dz = 0.0f;
      const double m = std::sqrt((double(dx) * dx + double(dz) * dz) + double(dy) * dy);
      if (!x87Equal(m, 0.0)) {  // 0x006ae90f: C3 (NaN too)
        dx = float(dx / m);
        dy = float(dy / m);
        dz = float(dz / m);
      }
      const double deg = std::acos(double(dx)) * RADIANS_TO_DEGREES;
      a[k] = float(deg);
      if (!(dy >= 0.0f)) a[k] = float(360.0 - deg);
    }
    double d1 = double(a[1]) - double(a[0]);
    if (x87Below(d1, 0.0)) d1 += 360.0;  // 0x006ae978
    const double s2 = double(a[2]) - double(a[1]);
    float d2 = float(s2);
    if (x87Below(s2, 0.0)) d2 = float(double(d2) + 360.0);  // 0x006ae994: st0 unrounded
    const double s3 = double(a[3]) - double(a[2]);
    float d3 = float(s3);
    if (x87Below(s3, 0.0)) d3 = float(double(d3) + 360.0);  // 0x006ae9b6: st0 unrounded
    const double s4 = double(a[0]) - double(a[3]);
    float d4 = float(s4);
    if (x87Below(s4, 0.0)) d4 = float(double(d4) + 360.0);  // 0x006ae9d8: st0 unrounded
    auto within = [](double d) { return !(d > 180.0); };
    if (!within(d1) || !within(d2) || !within(d3) || !within(d4)) continue;
    found = &b;
    const Vertex* v0 = b.vertex(0);
    double dx = double(screen.x) - double(v0->px);
    double dy = double(screen.y) - double(v0->py);
    index = int32_t((intptr_t(v0) - intptr_t(w->vertices)) / intptr_t(sizeof(Vertex)));
    if (cameraScale == 1) {
      dx += dx;
      dy += dy;
    }
    angle = dy != 0.0 ? float(std::atan(dx / dy) * RADIANS_TO_DEGREES) : 90.0f;
    dist = float(std::sqrt(dy * dy + dx * dx));
    break;
  }
  const double mpv = Terrain::metersPerVertex;
  const double r = (60.0 - double(angle)) * DEGREES_TO_RADIANS;
  const int32_t col = index % Terrain::visibleVerticesPerSide;
  const int32_t row = index / Terrain::visibleVerticesPerSide;
  const float along = float(std::sin(r) * dist / std::sin(SIXTY_DEGREES));
  world.x = float(((std::cos(r) * dist + std::cos(SIXTY_DEGREES) * along) + double(col) * mpv) + double(w->topLeft.x));
  world.y = float((double(w->topLeft.y) - double(row) * mpv) - double(along));
  if (found == nullptr) {
    world.z = 0.0f;
    return 0;
  }
  world.z = float(double(found->vertex(0)->precomp()->elevation) * double(Terrain::metersPerElevLevel));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aeb80 ?update@Camera@@UAEJXZ (Camera::update)
int32_t Camera::update() {
  vector_3d pos = position;
  if (mode != 0) {
    if (mode != 1) return -1;
    if (target != nullptr && cameraHooks.followTarget && cameraHooks.followTarget(this, pos) != 0) return 0;
  }
  lastScreen100 = screen100;
  lastScreen50 = screen50;
  setPosition(pos);
  if (terrainWindow != nullptr && (changed != 0 || fieldB0 != 0 || events.gamePaused != 0)) terrainWindow->update(1);
  if (land != nullptr) land->projectTerrain(position, screen100, screen50);
  changed = 0;
  fieldB0 = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006af420 ?render@Camera@@UAEXXZ (Camera::render)
void Camera::render() {
  MaxObjectsDrawn = 0;
  PANE* savedPane = globalPane;
  WINDOW* savedWindow = globalWindow;
  if (window != nullptr && cameraHooks.windowPane) {
    globalPane = cameraHooks.windowPane(this);
    globalWindow = cameraHooks.windowPane(this)->window;
  }
  prepareBackground();
  const float paneWidth = float(int32_t(globalPane->x1 - globalPane->x0));
  if (!x87Equal(paneWidth, width) || !x87Equal(float(int32_t(globalPane->y1 - globalPane->y0)), height)) {
    width = paneWidth;
    height = float(int32_t(globalPane->y1 - globalPane->y0));
    const double angle = double(projectionAngle) * DEGREES_TO_RADIANS;
    projSin = float(std::sin(angle));
    projCos = float(std::cos(angle));
    halfWidth = float(double(width) * 0.5);
    halfHeight = float(double(height) * 0.5);
  }
  const int32_t zoom = cameraScale != 1;
  if (zoom != lastZoom) spriteManager->dumpALL();
  lastZoom = zoom;
  ElementPool::reset();
  ElementList->reset();
  terrainWindow->render(hazeLevel, 1);
  if (events.drawTerrainGrid != 0) land->drawLines();
  if (cameraHooks.renderCraters) cameraHooks.renderCraters();
  if (cameraHooks.renderObjects) cameraHooks.renderObjects();
  if (gRestartRender != 0) {
    gRestartRender = 0;
    ElementPool::reset();
    ElementList->reset();
    if (cameraHooks.renderCraters) cameraHooks.renderCraters();
    if (cameraHooks.renderObjects) cameraHooks.renderObjects();
  }
  ElementList->sort();
  ElementList->draw();
  if (cameraHooks.afterList) cameraHooks.afterList(this);  // UPGRADE (sharp ground): docs/sharp-terrain.md
  if (drawCameraCircle != 0) {
    vector_2d point{0, 0};
    int32_t px, py;
    if (cameraHooks.circlePoint && cameraHooks.circlePoint(this, px, py) != 0) {
      point.x = float(px);
      point.y = float(py);
    }
    vector_3d world{};
    inverseProject(point, world);
    const double scale = cameraScale == 1 ? 0.5 : 1.0;
    const double dx = double(float(world.x - position.x)) * scale;
    const double dy = double(float(world.y - position.y)) * scale;
    const double dz = double(float(world.z - position.z)) * scale;
    const float sx = float(dy * projCos + dx * projCos + halfWidth);
    const float sy = float(dx * projSin + halfHeight - dy * projSin - dz);
    AG_ellipse_fill(globalPane, int16_t(crt_ftol(std::floor(double(sx)))), int16_t(crt_ftol(std::floor(double(sy)))),
                    3, 3, 0xfe);
  }
  if (events.gamePaused != 0) {
    darkenScreen();
    loadShape(pauseShape, "pause", " Could not find Pause Shape ");
    AG_shape_draw(globalPane, pauseShape, 0, crt_ftol(halfWidth), 0x3c);
  }
  if (events.gameAsked != 0) {
    darkenScreen();
    loadShape(askedShape, "asked", " Could not find Asked Shape ");
    AG_shape_draw(globalPane, askedShape, 0, crt_ftol(halfWidth), crt_ftol(halfHeight));
  }
  if (window != nullptr) {
    globalPane = savedPane;
    globalWindow = savedWindow;
  }
  currentScaleFactor = cameraScale == 1 ? 0.5f : 1.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x006afa70 ?activate@Camera@@UAEJXZ (Camera::activate)
int32_t Camera::activate() {
  if (ready != 0) {
    if (active != 0) return 0;
    active = 1;
  }
  if (cameraHooks.showWindow) cameraHooks.showWindow(this);
  if (land != nullptr && terrainWindow == nullptr) {
    terrainWindow = land->newWindow(this);
    if (terrainWindow == nullptr) return -1;
    terrainWindow->update(0);
  }
  if (active != 0 && mode == 1) changeTarget(partNumber, objectClassId, 1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006afb20 ?deactivate@Camera@@UAEXXZ (Camera::deactivate)
void Camera::deactivate() {
  active = 0;
  target = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006afb30 ?changeTarget@Camera@@UAEJPAVBaseObject@@H@Z (Camera::changeTarget)
int32_t Camera::changeTarget(void* object, int32_t jump) {
  target = object;
  if (object == nullptr) object = fallbackTarget;
  mode = object != nullptr ? 1 : 0;
  changed = 1;
  Terrain::forceRedraw = 1;
  if (jump == 0) {
    update();
  } else if (object != nullptr && cameraHooks.objectPosition) {
    position = cameraHooks.objectPosition(object);
  }
  if (terrainWindow != nullptr) terrainWindow->update(1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006afbc0 ?changeTarget@Camera@@UAEJJJH@Z (Camera::changeTarget)
int32_t Camera::changeTarget(int32_t part, int32_t objectId, int32_t jump) {
  if (part == 0) {
    if (objectId != -1) target = cameraHooks.findObject ? cameraHooks.findObject(0, objectId) : nullptr;
  } else if (events.scenario != nullptr) {
    target = cameraHooks.findObject ? cameraHooks.findObject(part, 0) : nullptr;
  }
  void* object = target;
  mode = object != nullptr ? 1 : 0;
  changed = 1;
  Terrain::forceRedraw = 1;
  if (jump == 0) {
    update();
  } else if (object != nullptr && cameraHooks.objectPosition) {
    position = cameraHooks.objectPosition(object);
  }
  if (terrainWindow != nullptr) terrainWindow->update(1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006afc80 ?vertexProject@Camera@@QAEHJJAAVvector_2d@@@Z (Camera::vertexProject)
int32_t Camera::vertexProject(int32_t block, int32_t vertex, vector_2d& screen) {
  if (block < 0) block = 0;
  if (block >= Terrain::totalBlocks) block = Terrain::totalBlocks - 1;
  if (vertex < 0) vertex = 0;
  if (vertex >= Terrain::totalVertices) vertex = Terrain::totalVertices - 1;
  const int32_t i = Terrain::blockOffsets[block] + vertex;
  if (Terrain::screenPosX[i] == 0x11111111) {
    screen.x = 10000.0f;
    screen.y = 10000.0f;
    return 0;
  }
  screen.x = float(Terrain::screenPosX[i]);
  screen.y = float(Terrain::screenPosY[i]);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006afd10 ?scrollCamera@Camera@@QAEXJJ@Z (Camera::scrollCamera)
void Camera::scrollCamera(int32_t dx, int32_t dy) {
  const vector_3d from = position;
  if (target != nullptr) changeTarget(nullptr, 0);
  const float right = float(double(dx) + double(from.x));
  setPosition({float(double(right) + double(dy)), float((double(dx) + double(from.y)) - double(float(dy))), from.z});
}

// MCX.EXE 2.99.7.2601 @ 0x006afd90 ?setPosition@Camera@@QAEXVvector_3d@@@Z (Camera::setPosition)
void Camera::setPosition(vector_3d pos) {
  position = pos;
  const double half = double(Terrain::verticesBlockSide * Terrain::blocksMapSide) * double(Terrain::metersPerVertex) * 0.5;
  const float negHalf = float(-half);
  const double x = pos.x, y = pos.y, z = pos.z;
  auto sq = [](double v) { return v * v; };
  const float d1 = float(std::sqrt((sq(z) + sq(y)) + sq(double(float(x - half)))));
  const float d2 = float(std::sqrt((sq(z) + sq(y - half)) + sq(x)));
  const float d3 = float(std::sqrt((sq(z) + sq(y)) + sq(double(float(x - double(negHalf))))));
  const float d4 = float(std::sqrt((sq(z) + sq(y + half)) + sq(x)));
  double inset;
  if (cameraScale != 1) {
    double v = 375.0;
    for (float d : {d1, d2, d3, d4})
      if (!(d >= 1675.0f)) {
        v = double(d) - 1300.0;
        break;
      }
    inset = v > 0.0 ? 1300.0 - v * double(2.4666667f) : 1300.0;
  } else {
    double v = 550.0;
    for (float d : {d1, d2, d3, d4})
      if (!(d >= 1850.0f)) {
        v = double(d) - 1300.0;
        break;
      }
    inset = float(v > 0.0 ? 1300.0 - v * double(1.3636364f) : 1300.0);
  }
  const double edge = half - inset;
  const double yMinusX = y - x;
  const float sum = float(x + y);
  const float negEdge = float(-edge);
  const bool a = edge < yMinusX;
  const bool b = !(yMinusX >= double(negEdge));
  const bool c = edge < double(sum);
  const bool d = !(double(sum) >= double(negEdge));
  if (a) {
    if (d) {
      position.x = negEdge;
      position.y = 0.0f;
    } else if (c) {
      position.y = float(edge);
      position.x = 0.0f;
    } else {
      const double u = (double(sum) - edge) * 0.5;
      position.x = float(u);
      position.y = float(u + edge);
    }
  } else if (b) {
    if (d) {
      position.y = negEdge;
      position.x = 0.0f;
    } else if (c) {
      position.x = float(edge);
      position.y = 0.0f;
    } else {
      const double u = (double(sum) + edge) * 0.5;
      position.x = float(u);
      position.y = float(u - edge);
    }
  } else if (c) {
    const double u = ((x - y) + edge) * 0.5;
    position.x = float(u);
    position.y = float(edge - u);
  } else if (d) {
    const double u = ((x - y) - edge) * 0.5;
    position.x = float(u);
    position.y = float(-u - edge);
  } else if (land != nullptr) {
    position.z = land->getTerrainElevation(position);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006b0840 ?init@Camera@@UAEXXZ (Camera::init, emitted in Camlist.obj)
void Camera::init() {
  pixelScalar = 1.0f;
  width = 400.0f;
  height = 400.0f;
  position = {};
  projectionAngle = 30.0f;
  screen100 = {};
  camSpeed = 50.0f;
  camDistance = 50.0f;
  screen50 = {};
  lastFacing = {};
  active = 0;
  ready = 0;
  mode = -1;
  field54 = 0;
  hazeLevel = 4;
  hazeInc = -2;
  window = nullptr;
  cameraScale = 100;
  target = nullptr;
  fallbackTarget = nullptr;
  field84 = {};
  changed = 1;
  distanceFactor = 25.0f;
  terrainWindow = nullptr;
  swoopy = 0;
  settled = 0;
  scrollyCam = 0;
  scrolling = 0;
  speedFactor = 10.0f;
  distanceThreshold = 10.0f;
  minScrollSpeed = 90.0f;
  fieldB0 = 0;
  scrollDone = 0;
  jumpThreshold = 250.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x006b01c0 ?init@TerrainCamera@@UAEXXZ (TerrainCamera::init)
void TerrainCamera::init() { Camera::init(); }

// MCX.EXE 2.99.7.2601 @ 0x006b02d0 ?init@TerrainCamera@@UAEJPAVFitIniFile@@@Z (TerrainCamera::init)
int32_t TerrainCamera::init(FitIniFile* file) { return Camera::init(file, 0, 0); }


// MCX.EXE 2.99.7.2601 @ 0x006ae550 ?init@Camera@@UAEJPAUCamData@@H@Z (Camera::init)
int32_t Camera::init(CamData* data, int32_t hasTarget) {
  int32_t result;
  if (scaleTable == nullptr && (result = buildScaleTable()) != 0) return result;
  pixelScalar = data->pixelScalar;
  position.y = data->position.y;
  ready = data->ready;
  projectionAngle = data->projectionAngle;
  position.x = data->position.x;
  backgroundColor = data->backgroundColor;
  position.z = data->position.z;
  hazeLevel = data->hazeLevel;
  cameraScale = data->cameraScale;
  const int32_t bottom = crt_ftol(double(data->top) + double(data->height));
  const int32_t right = crt_ftol(double(data->left) + double(data->width));
  auto* view = new viewWindow;
  window = view;
  // FIX (A): docs/fixes.md (Camera::init).
  if (view == nullptr) return -0x303fffe;
  const uint32_t w = uint32_t(right - int32_t(data->left));
  const uint32_t h = uint32_t(bottom - int32_t(data->top));
  if ((result = view->init(int32_t(data->left), int32_t(data->top), int32_t(w), int32_t(h), nullptr)) != 0)
    return result;
  view->setWindowCamera(this);
  if (leaveSwoopyOff == 0) swoopy = view->width() < 150 || view->height() < 150 ? 0 : 1;
  width = float(double(w));
  height = float(double(h));
  projSin = float(std::sin(double(projectionAngle) * DEGREES_TO_RADIANS));
  projCos = float(std::cos(double(projectionAngle) * DEGREES_TO_RADIANS));
  halfWidth = float(double(w) * 0.5);
  halfHeight = float(double(height) * 0.5);
  // FIX (A): docs/fixes.md (Camera::init).
  terrainWindow = land != nullptr ? land->newWindow(this) : nullptr;
  if (terrainWindow != nullptr) {
    if (hasTarget == 0) {
      mode = 0;
    } else {
      partNumber = data->partNumber;
      objectClassId = data->objectClassId;
      mode = 1;
      // FIX (A): docs/fixes.md (Camera::init, the home team and mech list).
      ObjectQueueNode* list = nullptr;
      if (homeTeam != nullptr) list = homeTeam->alignment == 1 ? innerSphereMechList : clanMechList;
      for (BaseObject* obj = list != nullptr ? list->head : nullptr; obj != nullptr; obj = obj->queueNext) {
        const int32_t kind = obj->objectClass;
        if ((kind == 2 || kind == 3 || kind == 4 || kind == 8) && static_cast<Mover*>(obj)->localMoverId != -1)
          partNumber = obj->partId;
      }
    }
    settled = 0;
  }
  return 0;
}

aMainWindow* mainHolder = nullptr;
ViewBoxDrawn viewBoxDrawn;

// MCX.EXE 2.99.7.2601 @ 0x006ad150 ?init@viewWindow@@UAEJJJJJPAD@Z (viewWindow::init)
int32_t viewWindow::init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name) {
  const int32_t result = aObject::init(x, y, w, h, name);
  if (result != 0) return result;
  boxFrom.y = 0;
  boxFrom.x = 0;
  inMainHolder = 0;
  field58 = 5;
  camera = nullptr;
  boxTo.y = 0;
  boxTo.x = 0;
  lastEvent.object = nullptr;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ad1b0 ?destroy@viewWindow@@UAEXXZ (viewWindow::destroy)
void viewWindow::destroy() {
  // FIX (A): docs/fixes.md (viewWindow::destroy).
  if (GetCamera() != nullptr && cameraList != nullptr) cameraList->remove(GetCamera());
  aObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006ad1e0 ?handleEvent@viewWindow@@UAEXPAVaEvent@@@Z (viewWindow::handleEvent)
void viewWindow::handleEvent(aEvent* event) {
  lastEvent = *event;
  const int32_t type = event->type;
  switch (type) {
    case 0xd:
      if (GetCamera() != nullptr) GetCamera()->deactivate();
      events.screenWindow->removeChild(this);
      return;
    case 0x12:
      globalPane = screenPort->frame();
      globalWindow = screenPort->frame()->window;
      break;
    case 0x1a:
      if (GetCamera() != nullptr) {
        Camera* cam = GetCamera();
        if (only45Pixel == 0 && events.gamePaused == 0 && events.gameAsked == 0 && events.MPlayer == nullptr) {
          cam->fieldB0 = 1;
          Terrain::forceRedraw = 1;
          cam->cameraScale = cam->cameraScale != 100 ? 100 : 1;
        } else {
          cam->cameraScale = 1;
          cam->fieldB0 = 1;
          Terrain::forceRedraw = 1;
        }
      }
      break;
    case 0x1c:
      if (GetCamera() != nullptr) GetCamera()->changeTarget(nullptr, 0);
      break;
    default:
      break;
  }
  if (inMainHolder != 0 && events.theInterface != nullptr && type != 9 && type != 8) {
    interfaceHandleEvent(event);  // 0x6cc4c0
    aObject::handleEvent(event);
    return;
  }
  // FIX (A): docs/fixes.md (viewWindow::handleEvent).
  if (type == 1 && mainHolder != nullptr && mainHolder->GetActivePane() != nullptr) {
    Camera* active = mainHolder->GetActivePane()->GetCamera();
    Camera* mine = GetCamera();
    if (active != nullptr && mine != nullptr) {
      void* saved = active->target;
      vector_3d savedPosition{};
      if (saved == nullptr) savedPosition = active->position;
      if (mine->target == nullptr) {
        active->changeTarget(nullptr, 0);
        active->setPosition(mine->getPosition());
      } else {
        active->changeTarget(mine->target, 0);
      }
      if (saved != nullptr) {
        mine->changeTarget(saved, 0);
        aObject::handleEvent(event);
        return;
      }
      mine->changeTarget(nullptr, 0);
      mine->setPosition(savedPosition);
    }
  }
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x006ad4e0 ?resize@viewWindow@@UAEXJJ@Z (viewWindow::resize)
void viewWindow::resize(int32_t w, int32_t h) {
  if (gridSnap != 0) {
    w -= w % 40;
    if (w == 0) w = 40;
    h -= h % 40;
    if (h == 0) h = 40;
  }
  aObject::resize(w, h);
  if (GetCamera() == nullptr) return;
  if (leaveSwoopyOff == 0) GetCamera()->swoopy = width() < 250 || height() < 250 ? 0 : 1;
  Camera* cam = camera;
  Terrain::forceRedraw = 1;
  cam->width = float(w);
  const double angle = double(cam->projectionAngle) * DEGREES_TO_RADIANS;
  cam->height = float(h);
  cam->projSin = float(std::sin(angle));
  cam->projCos = float(std::cos(angle));
  cam->halfWidth = float(double(cam->width) * 0.5);
  cam->halfHeight = float(double(cam->height) * 0.5);
}

void* cameraSession() { return static_cast<MultiPlayer*>(events.MPlayer)->sessionManager; }

// MCX.EXE 2.99.7.2601 @ 0x006ad5f0 ?display@viewWindow@@UAEXXZ (viewWindow::display)
void viewWindow::display() {
  if (showing == 0) return;
  if (IsHidden() != 0 && slide == 0) return;
  if (events.scenario != nullptr &&
      (events.scenarioEndTurn == -1 || events.turn < events.scenarioEndTurn)) {
    if (cameraHooks.scenarioRender) cameraHooks.scenarioRender(this);
    // FIX (A): docs/fixes.md (viewWindow::display).
    Camera* cam = GetCamera();
    void* session = events.MPlayer != nullptr && cameraHooks.session ? cameraHooks.session() : nullptr;
    if (cam != nullptr && cam->id == 1 && session != nullptr && events.displayProfileData == 2) {
      char text[256];
      if (static_cast<SessionManager*>(session)->GetStats(text) == 0) {
        lineFont->scaled = 0;
        lineFont->scale = 1.0f;
        lineFont->print(0xb4, 0x48, text, 0xfe, globalPane);
      }
    }
  }
  if (stateValue != 2) {
    const int32_t count = numChildren;
    for (int32_t i = 0; i < count; i++) childList[i]->display();
  }
  if (x87Equal(double(boxTo.x), 0.0) && x87Equal(double(boxTo.y), 0.0)) {
    if (viewBoxDrawn.drawn != 0) {
      viewBoxDrawn.drawn = 0;
      const ViewBoxDrawn& b = viewBoxDrawn;
      AG_StatusBar(globalPane, b.x0, b.y0, b.x1, b.y1, 0x10a, b.x1 - b.x0);
    }
  } else {
    const int32_t y1 = crt_ftol(double(boxTo.y));
    const int32_t x1 = crt_ftol(double(boxTo.x));
    const int32_t y0 = crt_ftol(double(boxFrom.y));
    const int32_t x0 = crt_ftol(double(boxFrom.x));
    const int32_t fill = crt_ftol(double(boxTo.x) - double(boxFrom.x));
    AG_StatusBar(globalPane, x0, y0, x1, y1, 0x109, fill);
    viewBoxDrawn.x0 = x0;
    viewBoxDrawn.y0 = y0;
    viewBoxDrawn.drawn = 1;
    viewBoxDrawn.y1 = y1;
    viewBoxDrawn.x1 = x1;
  }
  drawBox(0x10, -1, -1, -1, -1);
}

// MCX.EXE 2.99.7.2601 @ 0x006ad800 ?leave@viewWindow@@UAEXXZ (viewWindow::leave)
void viewWindow::leave() {
  interfaceHideTags();  // 0x6d2ba0
  application->SetCurrentCursor(0);
}

// MCX.EXE 2.99.7.2601 @ 0x006ad820 ?setWindowCamera@viewWindow@@QAEXPAVCamera@@@Z (viewWindow::setWindowCamera)
void viewWindow::setWindowCamera(Camera* cam) {
  camera = cam;
  if (cam == nullptr) return;
  if (cam->id == 1)
    setBackColor(0xef);
  else if (cam->id == 2)
    setBackColor(0xf8);
}

// MCX.EXE 2.99.7.2601 @ 0x006ad860 ?drawBox@viewWindow@@UAEXEJJJJ@Z (viewWindow::drawBox)
void viewWindow::drawBox(uint8_t color, int32_t left, int32_t top, int32_t right, int32_t bottom) {
  if (left == -1) left = 0;
  if (top == -1) top = 0;
  if (right == -1) right = width() - 1;
  if (bottom == -1) bottom = height() - 1;
  VFX_line_draw(frame(), left, top, right, top, 0, color);
  VFX_line_draw(frame(), left, top, left, bottom, 0, color);
  VFX_line_draw(frame(), left, bottom, right, bottom, 0, color);
  VFX_line_draw(frame(), right, top, right, bottom, 0, color);
}

// MCX.EXE 2.99.7.2601 @ 0x006ad930 ?ToggleZoom@@YAXXZ (ToggleZoom)
void ToggleZoom() {
  // FIX (A): docs/fixes.md (ToggleZoom).
  if (mainHolder != nullptr) mainHolder->ZoomActivePane();
}

// MCX.EXE 2.99.7.2601 @ 0x006ad940 ?init@aMainWindow@@QAEJXZ (aMainWindow::init)
int32_t aMainWindow::init() {
  clockTime = -1.0f;
  const int32_t h = application->height();
  const int32_t w = application->width();
  return init(0, 0, w, h, nullptr);
}

// MCX.EXE 2.99.7.2601 @ 0x006ad980 ?init@aMainWindow@@UAEJJJJJPAD@Z (aMainWindow::init)
int32_t aMainWindow::init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name) {
  const int32_t result = aHolderObject::init(x, y, w, h, name);
  if (result != 0) return result;
  clock = new aObject;
  if (clock == nullptr) Fatal(0, "Not enough memory to allocate clock.", nullptr);
  Font* font = lineFont;
  font->scale = 1.5f;
  font->scaled = 1;
  int32_t high;
  if (guiFonts.whiteFont == nullptr) {
    high = 0x18;
  } else {
    uint8_t letter = font->height;
    if (font->scaled != 0) letter = uint8_t(crt_ftol(std::floor(double(letter) * double(font->scale))));
    high = letter + 4;
  }
  clock->init(0, 0, 0x28, high, nullptr);
  clock->setBackColor(0x10);
  Retile();
  setDepth(-50);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ada70 ?destroy@aMainWindow@@UAEXXZ (aMainWindow::destroy)
void aMainWindow::destroy() {
  if (clock != nullptr) {
    clock->destroy();
    delete clock;
    clock = nullptr;
  }
  aHolderObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006adab0 ?handleEvent@aMainWindow@@UAEXPAVaEvent@@@Z (aMainWindow::handleEvent)
void aMainWindow::handleEvent(aEvent* event) {
  if (event->type == 0x12) {
    const int32_t h = application->height();
    const int32_t w = application->width();
    resize(w, h);
  }
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x006adaf0 ?display@aMainWindow@@UAEXXZ (aMainWindow::display)
void aMainWindow::display() {
  if (showing == 0) return;
  if (IsHidden() != 0 && slide == 0) return;
  aHolderObject::display();
  // FIX (A): docs/fixes.md (aMainWindow::display).
  if (events.scenario == nullptr || events.scenario->timeLimit == 0) return;
  if (x87Equal(double(clockTime), double(events.actualTime))) return;
  clockTime = events.actualTime;
  aObject* c = clock;
  VFX_pane_wipe(c->port()->frame(), c->backColor());
  c->drawBox(0x1f, -1, -1, -1, -1);
  Font* font = lineFont;
  uint32_t letter = font->height;
  font->scaled = 1;
  font->scale = 1.5f;
  if (font->scaled != 0)
    letter = uint32_t(int32_t(int16_t(crt_ftol(std::floor(double(int32_t(letter)) * double(font->scale))))));
  const int32_t high = c->height();
  const double left = double(events.scenario->timeLimit) - double(events.actualTime);
  char text[32];  // FIX (A): docs/fixes.md (aMainWindow::display).
  int32_t color;
  int32_t room;
  PANE* pane;
  if (!(left >= 0.0)) {
    std::snprintf(text, sizeof text, "00:00");
    room = c->width() - font->printWidth(text, 0);
    pane = c->port()->frame();
    color = 0xef;
  } else {
    const int16_t minutes = int16_t(crt_ftol(std::floor(left * double(0.016666668f))));
    const int16_t seconds = int16_t(crt_ftol(std::floor(std::fmod(left, 60.0))));
    std::snprintf(text, sizeof text, "%02i:%02i", int32_t(minutes), int32_t(seconds));
    room = lineFont->printWidth(text, 0);
    room = c->width() - room;
    pane = c->port()->frame();
    color = 0x1f;
  }
  lineFont->print(room / 2 + 1, (high - int32_t(letter & 0xff)) / 2 + 2, text, color, pane);
}

// MCX.EXE 2.99.7.2601 @ 0x006add10 ?Retile@aMainWindow@@UAEXXZ (aMainWindow::Retile)
void aMainWindow::Retile() {
  aHolderObject::Retile();
  aObject* pane = GetActivePane();
  if (pane != nullptr) clock->moveTo((-2 - clock->width()) + pane->right(), 2, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006add70 ?SetVertical@aMainWindow@@UAEXH@Z (aMainWindow::SetVertical)
void aMainWindow::SetVertical(int32_t on) {
  vertical = on;
  Retile();
}

// MCX.EXE 2.99.7.2601 @ 0x006add90 ?SetTiled@aMainWindow@@UAEXH@Z (aMainWindow::SetTiled)
void aMainWindow::SetTiled(int32_t on) {
  // FIX (A): docs/fixes.md (aMainWindow::SetTiled).
  if (on != 0 && GetInactivePane() != nullptr) {
    if (Camera* cam = GetInactivePane()->GetCamera()) cam->activate();
  }
  aHolderObject::SetTiled(on);
  if (on == 0 && GetInactivePane() != nullptr) {
    if (Camera* cam = GetInactivePane()->GetCamera()) cam->deactivate();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006ade00 ?ZoomActivePane@aMainWindow@@QAEXXZ (aMainWindow::ZoomActivePane)
void aMainWindow::ZoomActivePane() {
  if (activePane < 0) return;
  // FIX (A): docs/fixes.md (aMainWindow::ZoomActivePane).
  if (activePane > 1 || panes[activePane] == nullptr) return;
  Camera* cam = panes[activePane]->GetCamera();
  if (cam == nullptr) return;
  if (only45Pixel == 0 && events.gamePaused == 0 && events.gameAsked == 0 && events.MPlayer == nullptr) {
    cam->cameraScale = cam->cameraScale != 100 ? 100 : 1;
    cam->fieldB0 = 1;
    Terrain::forceRedraw = 1;
    return;
  }
  cam->cameraScale = 1;
  cam->fieldB0 = 1;
  Terrain::forceRedraw = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006ade90 ?SetActivePane@aMainWindow@@UAEXPAVaObject@@@Z (aMainWindow::SetActivePane)
void aMainWindow::SetActivePane(aObject* pane) {
  aHolderObject::SetActivePane(pane);
  GetActivePane();
}

namespace {
int32_t makeViewWindow(Camera* camera, uint32_t left, uint32_t top, uint32_t right, uint32_t bottom,
                       int32_t cameraId) {
  auto* view = new viewWindow;
  camera->window = view;
  if (view == nullptr) return -0x303fffe;
  const int32_t x = int32_t(left), y = int32_t(top), w = int32_t(right - left), h = int32_t(bottom - top);
  aEmptyTitleWindow* own = nullptr;
  if (camera->mainWindow == 0) {
    own = new aEmptyTitleWindow;
    if (own == nullptr) return -0x303fffe;
    const int32_t result = own->init(x, y, w, h, nullptr);
    if (result != 0) return result;
    if (own->titleBar != nullptr) own->titleBar->showZoomButton(1);
    if (own->resizeArea != nullptr) own->resizeArea->ShowGUIWindow(1);
    if (own->titleBar != nullptr) own->titleBar->showCloseButton(1);
  } else if (mainHolder == nullptr) {
    auto* holder = new aMainWindow;
    mainHolder = holder;
    if (holder == nullptr) return -0x303fffe;
    const int32_t result = holder->init();
    if (result != 0) return result;
  }
  const int32_t result = view->init(x, y, w, h, nullptr);
  if (result != 0) return result;
  view->field58 = 4;
  if (camera->mainWindow == 0) {
    own->AddPane(view);
    view->moveTo(0, 0, 0);
  } else {
    if (camera->ready != 0) mainHolder->AddPane(view);
    view->inMainHolder = 1;
    view->field58 = 4;
  }
  camera->id = cameraId;
  view->setWindowCamera(camera);
  return 0;
}

viewWindow* viewOf(Camera* camera) { return static_cast<viewWindow*>(static_cast<aObject*>(camera->window)); }
}

// MCX.EXE 2.99.7.2601 @ 0x006afa9a (Camera::activate: the window's parent added to the screen, then its draw)
// FIX (A): docs/fixes.md (CameraHooks).
void cameraShowWindow(Camera* camera) {
  viewWindow* view = viewOf(camera);
  if (view == nullptr) return;
  if (view->parent != nullptr && events.screenWindow != nullptr) events.screenWindow->addChild(view->parent);
  view->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006afbe0 (Camera::changeTarget)
// FIX (A): docs/fixes.md (CameraHooks).
void* cameraFindObject(int32_t part, int32_t objectId) {
  if (objectList == nullptr) return nullptr;
  return part != 0 ? static_cast<void*>(objectList->findObjectFromPart(part)) : static_cast<void*>(objectList->findObjectId(objectId));
}

// MCX.EXE 2.99.7.2601 @ 0x006af55a (Camera::render)
// FIX (A): docs/fixes.md (CameraHooks).
void cameraRenderCraters() {
  if (craterManager != nullptr) craterManager->render();
}

// MCX.EXE 2.99.7.2601 @ 0x006af565 (Camera::render)
// FIX (A): docs/fixes.md (CameraHooks).
void cameraRenderObjects() {
  if (objectList != nullptr) objectList->render();
}

// MCX.EXE 2.99.7.2601 @ 0x006afb30 (Camera::changeTarget): the position it jumps to.
vector_3d cameraObjectPosition(void* object) { return static_cast<GameObject*>(object)->getPosition(); }

namespace {
// The sums of squares in the order the original adds them (x87, extended: kept in double), then fsqrt.
double root(double a, double b, double c) { return std::sqrt(a * a + b * b + c * c); }
// fcomp's "equal" (C3): equal or unordered.
bool x87Same(float a, float b) { return !(a < b || a > b); }
// A direction scaled as 0x6aedf7.. and 0x6af004..: x and y divided by the length and stored, z kept unrounded.
void directionOf(vector_3d& d, double length, double& z) {
  if (!x87Equal(length, 0.0)) {  // 0x006aeda6, 0x006aefdd, 0x006af119: C3 (NaN too)
    d.x = float(double(d.x) / length);
    d.y = float(double(d.y) / length);
    z = double(d.z) / length;
  } else {
    z = double(d.z);
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006aebc3 to 0x006af339 (Camera::update): following its target; nonzero when update returns
// at once (0x006aec41, the target not revealed: no target). cur is the camera's position as the update builds it.
// FIX (A): docs/fixes.md (cameraFollowTarget): the scroll's direction when the camera has no distance threshold
// (0x006af0f6) is zero (the original reads unwritten stack).
int32_t cameraFollowTarget(Camera* c, vector_3d& cur) {
  GameObject* o = static_cast<GameObject*>(c->target);
  const vector_3d t = o->getPosition();                    // +0x6c
  frame_of_ref frame = o->getFrame();                      // +0xac
  const vector_3d vel = o->getVelocity();                  // +0xa0
  if (o->isRevealed() == 0) {                              // +0x190
    c->changeTarget(static_cast<void*>(nullptr), 0);
    return 1;
  }
  const float turn = o->objectClass == 2 ? static_cast<BattleMech*>(o)->torsoRotation : 0.0f;  // +0x8e0
  const double angle = (double(turn) + 45.0) * DEGREES_TO_RADIANS;
  const float sine = float(std::sin(angle));
  float cosine = float(std::cos(angle));
  const vector_3d xOld = frame.i;
  const vector_3d byCos = frame.i * cosine, bySin = frame.j * sine;
  frame.i = byCos + bySin;
  const vector_3d yCos = frame.j * cosine, xSin = xOld * sine;
  frame.j = yCos - xSin;
  const int32_t changed = c->changed;
  const float frameLength = shell.frameLength;  // 0x794730
  auto finish = [&] {  // 0x6af304 to 0x6af333
    cur = t;
    if (c->terrainWindow != nullptr && (changed != 0 || c->fieldB0 != 0)) c->terrainWindow->update(1);
    c->changed = 0;
    return 0;
  };
  if (changed != 0) {
    if (c->scrollyCam == 0) return finish();
    // 0x6aed38: scrolling starts, toward the target at the camera's speed.
    vector_3d d{t.x - cur.x, t.y - cur.y, t.z - cur.z};
    c->scrollFrom = cur;
    c->scrollDone = 0;
    const double length = magnitude(d);
    double z;
    directionOf(d, length, z);
    c->scrolling = 1;
    const double speed = double(c->camSpeed);
    const double xs = double(d.x) * speed;
    const float ys = float(double(d.y) * speed);
    const float zs = float(z * speed);
    cur.x = float(xs * double(frameLength) + double(cur.x));
    cur.y = float(double(float(double(ys) * double(frameLength))) + double(cur.y));
    cur.z = float(double(float(double(zs) * double(frameLength))) + double(cur.z));
    c->changed = 0;
    return 0;
  }
  if (c->fieldB0 != 0) return finish();
  if (c->swoopy == 0 && (c->scrollyCam == 0 || c->scrolling == 0)) return finish();
  if (c->scrollyCam != 0 && c->scrolling != 0) {
    if (c->scrollDone == 0) {  // 0x6aee8c
      const vector_3d a{c->scrollFrom.x - cur.x, c->scrollFrom.y - cur.y, c->scrollFrom.z - cur.z};
      const float distance = float(root(a.x, a.y, a.z));
      vector_3d b{t.x - cur.x, t.y - cur.y, t.z - cur.z};
      if (!(distance <= c->jumpThreshold) && !(std::isnan(distance) || std::isnan(c->jumpThreshold))) {
        if (root(b.x, b.z, b.y) > double(distance)) {
          cur = vector_3d{a.x + t.x, a.y + t.y, a.z + t.z};
        } else {
          cur = t;
        }
        c->scrollDone = 1;
        return 0;
      }
      const float step = float((double(distance) / double(c->jumpThreshold)) * double(c->speedFactor) +
                               double(c->camSpeed));
      double z;
      directionOf(b, magnitude(b), z);
      const double sp = double(step);
      vector_3d s;
      s.x = float((double(b.x) * sp) * double(frameLength));
      s.y = float(double(float(double(b.y) * sp)) * double(frameLength));
      s.z = float(double(float(z * sp)) * double(frameLength));
      const vector_3d rest{t.x - cur.x, t.y - cur.y, t.z - cur.z};
      if (!(root(rest.x, rest.z, rest.y) >= root(s.x, s.y, s.z))) {  // fcompp: unordered too
        cur = t;
      } else {
        cur = vector_3d{s.x + cur.x, s.y + cur.y, s.z + cur.z};
      }
      return 0;
    }
    // 0x6af0c6
    if (!(0.0f >= c->distanceThreshold)) {  // fcomp: unordered too
      c->scrolling = 0;
      cur = t;
      return 0;
    }
    const float step = float((0.0 / double(c->jumpThreshold)) * double(c->speedFactor) + double(c->camSpeed));
    vector_3d s{0.0f, 0.0f, 0.0f};  // FIX (A): 0x6af0f6 reads unwritten stack
    double z;
    directionOf(s, magnitude(s), z);
    const double sp = double(step);
    s.x = float((double(s.x) * sp) * double(frameLength));
    s.y = float(double(float(double(s.y) * sp)) * double(frameLength));
    s.z = float(double(float(z * sp)) * double(frameLength));
    cur = vector_3d{s.x + cur.x, s.y + cur.y, s.z + cur.z};
    return 0;
  }
  // 0x6af17a: the swoopy camera follows at its distance.
  const bool moving = c->swoopy != 0 && root(vel.x, vel.z, vel.y) != 0.0 && !std::isnan(root(vel.x, vel.z, vel.y));
  if (!moving && c->settled != 0) return 0;
  if (!(x87Same(c->lastFacing.x, frame.j.x) && x87Same(c->lastFacing.y, frame.j.y) &&
        x87Same(c->lastFacing.z, frame.j.z)))
    c->lastFacing = frame.j;
  const float back = -c->camDistance;
  const vector_3d behind{back * c->lastFacing.x, back * c->lastFacing.y, back * c->lastFacing.z};
  const vector_3d want = t + behind;
  vector_3d e = want - cur;
  const float scale = float(magnitude(e) / double(c->distanceFactor));
  normalize(e);
  e = vector_3d{e.x * c->camSpeed, e.y * c->camSpeed, e.z * c->camSpeed};
  e = vector_3d{e.x * scale, e.y * scale, e.z * scale};
  e = vector_3d{e.x * frameLength, e.y * frameLength, e.z * frameLength};
  cur = vector_3d{e.x + cur.x, e.y + cur.y, e.z + cur.z};
  if (!(magnitude(e) >= 0.5)) c->settled = 1;  // fcomp: unordered too
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ad646 (viewWindow::display)
void cameraScenarioRender(aObject* window) { events.scenario->render(window); }

void useViewWindows() {
  cameraHooks.makeWindow = makeViewWindow;
  cameraHooks.windowPane = [](Camera* camera) { return viewOf(camera)->frame(); };
  cameraHooks.circlePoint = [](Camera* camera, int32_t& x, int32_t& y) {
    viewWindow* view = viewOf(camera);
    aObject* object = view->lastEvent.object;
    if (object == nullptr) return int32_t(0);
    y = view->lastEvent.y - object->globalY();
    x = view->lastEvent.x - object->globalX();
    return int32_t(1);
  };
  // camera list's destroyWindow 0x006b0a80
  cameraHooks.destroyWindow = [](Camera* camera) {
    viewWindow* view = viewOf(camera);
    view->destroy();
    delete view;
  };
  cameraHooks.destroyMainHolder = [] {
    if (mainHolder == nullptr) return;
    mainHolder->destroy();
    delete mainHolder;
    mainHolder = nullptr;
  };
  scrollHooks.mainCamera = []() -> Camera* {
    if (mainHolder == nullptr || mainHolder->GetActivePane() == nullptr) return nullptr;
    return mainHolder->GetActivePane()->GetCamera();
  };
  scrollHooks.viewPoint = [](Camera* camera) -> vector_2d* {
    return camera->window != nullptr ? &viewOf(camera)->boxFrom : nullptr;
  };
}
