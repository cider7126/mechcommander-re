#include "Camera/camlist.h"

#include <cctype>
#include <cstdio>
#include <cstring>

#include "Camera/camera.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Terrain/terrain.h"
#include "Vfx/canvas.h"

CameraList* cameraList = nullptr;
char cameraPath[80];

namespace {
constexpr int32_t CAMERA_NOT_FOUND = int32_t(0xcabb0001);
constexpr int32_t CAMERA_GONE = int32_t(0xcabb0002);
constexpr int32_t CAMERA_NO_BLOCK = int32_t(0xcabb0003);
constexpr int32_t CAMERA_NO_HEAP = int32_t(0xcabb0004);
constexpr int32_t CAMERA_TOO_MANY = int32_t(0xcabb0005);

bool sameName(const char* name, const uint8_t* cameraName) {
  for (int i = 0; i < 8; i++) {
    if (uint8_t(name[i]) != cameraName[i]) return false;
    if (name[i] == 0) return true;
  }
  return true;
}

// FIX (A): docs/fixes.md (CameraList::find).
void upperName(uint8_t* name) {
  for (int i = 0; i < 8 && name[i] != 0; i++) name[i] = uint8_t(name[i] >= 'a' && name[i] <= 'z' ? name[i] - 0x20 : name[i]);
}

Camera* cameraOf(Link* l) { return static_cast<CameraNode*>(l)->camera; }
}

void* CameraList::operator new(size_t size) noexcept { return heapObjectNew(systemHeap, size, 0x28); }
void CameraList::operator delete(void* p) { heapObjectDelete(systemHeap, p); }

CameraList::~CameraList() {
  destroy();
  Kill();
}

void CameraList::destroy() {
  destroying = 1;
  removeAll();
  ::operator delete(field18);
  field18 = nullptr;
  if (heap != nullptr) delete heap;
  heap = nullptr;
  cameraHeap = nullptr;
  currentClass = -1;
  current = nullptr;
  lastCamera = nullptr;
  scaleTable = nullptr;
  // FIX (A): docs/fixes.md (CameraList::destroy).
  if (pauseShape != nullptr) sprites::forgetTable(pauseShape);
  if (askedShape != nullptr) sprites::forgetTable(askedShape);
  pauseShape = nullptr;
  askedShape = nullptr;
  if (cameraHooks.destroyMainHolder) cameraHooks.destroyMainHolder();
}

namespace {
void leftFromBlock(Camera* c) {
  const uint8_t* b = cameraHeap->at(heapObjectAddress(cameraHeap, c));
  auto f = [b](uint32_t off) {
    float v;
    std::memcpy(&v, b + off, 4);
    return v;
  };
  auto i = [b](uint32_t off) {
    int32_t v;
    std::memcpy(&v, b + off, 4);
    return v;
  };
  c->lastScreen100 = {f(0x34), f(0x38)};
  c->lastScreen50 = {f(0x3c), f(0x40)};
  c->mainWindow = i(0x58);
  c->partNumber = i(0x60);
  c->objectClassId = i(0x64);
  std::memcpy(c->field6c, b + 0x6c, sizeof c->field6c);
  c->scrollFrom = {f(0x90), f(0x94), f(0x98)};
  c->id = i(0xd0);
}
}

int32_t CameraList::init(const char* fitName, uint32_t heapSize) {
  heap = new UserHeap;
  cameraHeap = heap;
  if (heap == nullptr) return CAMERA_NO_HEAP;
  int32_t result = heap->init(heapSize, nullptr);
  if (result != 0) return result;
  FullPathFileName name;
  name.init(cameraPath, fitName, ".fit");
  FitIniFile fit;
  result = fit.open(name, READ, 50);
  if (result != 0 || (result = fit.seekBlock("CameraInfo")) != 0) return result;
  if ((result = fit.readIdULong("NumCameras", numCameras)) != 0) return result;
  if (numCameras > 4) return CAMERA_TOO_MANY;
  int32_t n = 0;
  if (int32_t(numCameras) > 0) {
    do {
      char block[28];
      std::snprintf(block, sizeof block, "Camera%d", n);
      Camera* camera = nullptr;
      int32_t hasTarget;
      if (fit.seekBlock(block) == 0 && (camera = new Camera) != nullptr) {
        hasTarget = 0;
      } else {
        std::snprintf(block, sizeof block, "ObjectCamera%d", n);
        if (fit.seekBlock(block) != 0) return CAMERA_NO_BLOCK;
        camera = new Camera;
        hasTarget = 1;
        if (camera == nullptr) return CAMERA_NO_BLOCK;
      }
      camera->Camera::init();
      leftFromBlock(camera);
      n++;
      if ((result = camera->init(&fit, hasTarget, n)) != 0) return result;
      add(camera);
    } while (n < int32_t(numCameras));
  }
  return 0;
}

int32_t CameraList::add(Camera* camera) {
  auto* node = new CameraNode;
  node->camera = camera;
  AddToTail(node);
  return 0;
}

int32_t CameraList::remove(Camera* camera) {
  if (destroying != 0) return 0;
  Link* l = nullptr;
  Link* prev = nullptr;
  int32_t more = Traverse(l);
  while (true) {
    if (more == 0) return CAMERA_NOT_FOUND;
    if (cameraOf(l) == camera) break;
    prev = l;
    more = Traverse(l);
  }
  Destroy(l, prev);
  return 0;
}

Camera* CameraList::find(const char* name) {
  Link* l = nullptr;
  int32_t more = Traverse(l);
  while (more != 0) {
    Camera* camera = cameraOf(l);
    upperName(camera->fieldC8);
    char wanted[8];
    std::strncpy(wanted, name, 7);
    wanted[7] = 0;
    for (char& c : wanted) c = char(c >= 'a' && c <= 'z' ? c - 0x20 : c);
    if (sameName(wanted, camera->fieldC8)) return camera;
    more = Traverse(l);
  }
  return nullptr;
}

Camera* CameraList::find(int32_t cameraClass, const char* name) {
  Link* l = nullptr;
  int32_t more = Traverse(l);
  while (more != 0) {
    Camera* camera = cameraOf(l);
    if (camera->mode == cameraClass && (name == nullptr || sameName(name, camera->fieldC8))) return camera;
    more = Traverse(l);
  }
  return nullptr;
}

Camera* CameraList::findNext(Camera* camera, int32_t cameraClass) {
  Link* l = nullptr;
  int32_t more = Traverse(l);
  Link* at = l;
  while (more != 0 && cameraOf(at) != camera) {
    more = Traverse(l);
    at = l;
  }
  l = at;
  more = Traverse(l);
  while (more != 0) {
    if (cameraOf(l)->mode == cameraClass) return cameraOf(l);
    more = Traverse(l);
  }
  l = nullptr;
  more = Traverse(l);
  while (more != 0 && l != at) {
    if (cameraOf(l)->mode == cameraClass) return cameraOf(l);
    more = Traverse(l);
  }
  return nullptr;
}

void CameraList::removeAll() {
  Link* l = nullptr;
  int32_t more = Traverse(l);
  while (more != 0) {
    Camera* camera = cameraOf(l);
    if (camera != nullptr) {
      if (camera->window != nullptr) {
        if (cameraHooks.destroyWindow) cameraHooks.destroyWindow(camera);
        camera->window = nullptr;
      }
      camera->partNumber = 0;
      camera->objectClassId = -1;
      delete camera;
    }
    Destroy(l, nullptr);
    l = nullptr;
    more = Traverse(l);
  }
  current = nullptr;
}

Camera* CameraList::activateAllReady() {
  current = nullptr;
  Link* l = nullptr;
  int32_t more = Traverse(l);
  while (more != 0) {
    Camera* camera = cameraOf(l);
    if (camera->ready != 0 && camera->activate() == 0 && current == nullptr) current = camera;
    more = Traverse(l);
  }
  return current;
}

Camera* CameraList::activate(const char* name) {
  Link* l = nullptr;
  int32_t more = Traverse(l);
  while (more != 0) {
    Camera* camera = cameraOf(l);
    if (sameName(name, camera->fieldC8)) {
      if (camera->active == 0 && camera->activate() == 0 && current == nullptr) current = camera;
      return camera;
    }
    more = Traverse(l);
  }
  return nullptr;
}

Camera* CameraList::activate(int32_t cameraClass, const char* name) {
  Link* l = nullptr;
  int32_t more = Traverse(l);
  while (true) {
    if (more == 0) return nullptr;
    Camera* camera = cameraOf(l);
    if (camera->mode == cameraClass && (name == nullptr || sameName(name, camera->fieldC8))) break;
    more = Traverse(l);
  }
  Camera* camera = cameraOf(l);
  if (camera->active == 0) {
    if (camera->activate() != 0) return nullptr;
    if (current == nullptr) current = camera;
  }
  return camera;
}

void CameraList::deactivateAll() {
  Link* l = nullptr;
  int32_t more = Traverse(l);
  while (more != 0) {
    if (cameraOf(l)->active != 0) cameraOf(l)->deactivate();
    more = Traverse(l);
  }
  current = nullptr;
}

void CameraList::deactivate(const char* name) {
  Link* l = nullptr;
  int32_t more = Traverse(l);
  while (more != 0) {
    Camera* camera = cameraOf(l);
    if (sameName(name, camera->fieldC8) && camera->active != 0) {
      camera->deactivate();
      if (camera == current) current = nullptr;
    }
    more = Traverse(l);
  }
}

int32_t CameraList::changeCamera(int32_t cameraClass, const char* name) {
  if (currentClass != cameraClass) {
    Camera* camera = find(cameraClass, name);
    if (camera != nullptr) return changeCamera(camera);
  }
  return 0;
}

int32_t CameraList::changeCamera(Camera* camera) {
  int32_t result = 0;
  Camera* old = current;
  if (old != camera && camera != nullptr) {
    if (old != nullptr) old->deactivate();
    result = camera->activate();
    if (result == 0) {
      lastCamera = old;
      current = camera;
      currentClass = camera->mode;
    }
  }
  return result;
}

void CameraList::renderView(void* window) {
  clearMoverList();
  clearList();
  Link* l = nullptr;
  int32_t more = Traverse(l);
  Camera* saved = eye;
  while (more != 0) {
    eye = cameraOf(l);
    if (eye->active != 0 && eye->window == window) eye->render();
    eye = saved;
    more = Traverse(l);
  }
  eye = saved;
}

int32_t CameraList::update() {
  int32_t result = 0;
  Link* l = nullptr;
  int32_t more = Traverse(l);
  if (more == 0) return 0;
  do {
    Camera* camera = cameraOf(l);
    if (camera->active != 0 && (result = camera->update()) == CAMERA_GONE) {
      camera->deactivate();
      if (camera == current && lastCamera != nullptr && (result = lastCamera->activate()) == 0) {
        current = lastCamera;
        lastCamera = nullptr;
      }
    }
    more = Traverse(l);
  } while (more != 0);
  return result;
}

Camera* CameraList::findCameraFromIDNumber(int32_t id) {
  Link* l = nullptr;
  for (int32_t more = Traverse(l); more != 0; more = Traverse(l))
    if (cameraOf(l)->id == id) return cameraOf(l);
  return nullptr;
}

Camera* CameraList::findCameraFromObject(void* object) {
  if (object == nullptr) return nullptr;
  Link* l = nullptr;
  for (int32_t more = Traverse(l); more != 0; more = Traverse(l))
    if (cameraOf(l)->target == object) return cameraOf(l);
  return nullptr;
}

Camera* CameraList::findNextAvailable() {
  Link* l = nullptr;
  for (int32_t more = Traverse(l); more != 0; more = Traverse(l))
    if (cameraOf(l)->active == 0) return cameraOf(l);
  return nullptr;
}

// FIX (A): docs/fixes.md (CameraList::findTopCameraWindow).
Camera* CameraList::findTopCameraWindow() {
  Link* l = nullptr;
  int32_t more = Traverse(l);
  if (more == 0) return nullptr;
  Camera* top;
  do {
    top = nullptr;
    Camera* camera = cameraOf(l);
    if (camera->ready != 0 && camera->active != 0) return nullptr;
    more = Traverse(l);
  } while (more != 0);
  return top;
}
