#include "gui/aanim.h"

#include <cstdio>

#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "crt/clock.h"
#include "crt/x87cmp.h"
#include "gui/asystem.h"

aAnimation::~aAnimation() {
  frameRateValue = 15.0f;
  frame = 0;
  frames = 0;
  shapes = nullptr;
  widthValue = 0;
  heightValue = 0;
}

int32_t aAnimation::init(const char* shapeName) {
  frame = 0;
  frames = 0;
  widthValue = 0;
  heightValue = 0;
  frameRateValue = 15.0f;
  if (shapes) {
    guiHeap->free(shapes);
    shapes = nullptr;
  }
  if (shapeName) return loadShape(shapeName);
  return 0;
}

void aAnimation::destroy() {
  frame = 0;
  frames = 0;
  frameRateValue = 15.0f;
  widthValue = 0;
  heightValue = 0;
  if (shapes) {
    guiHeap->free(shapes);
    shapes = nullptr;
  }
}

int32_t aAnimation::loadShape(const char* shapeName) {
  if (shapes) {
    guiHeap->free(shapes);
    shapes = nullptr;
  }
  File file;
  char path[128];
  std::snprintf(path, sizeof path, "%s%s", artPath, shapeName);
  if (fileExists(path) == 0) {
    char message[256];
    std::snprintf(message, sizeof message, "Unable to find '%s'", path);
    GeneralMsg(message);
    return -1;
  }
  file.open(path, READ, 50);
  const uint32_t size = file.fileSize();
  if (size == 0) return -2;
  shapes = static_cast<uint8_t*>(guiHeap->malloc(size));
  if (!shapes) return 3;
  file.read(shapes, int32_t(size));
  file.close();
  frames = VFX_shape_count(shapes);
  frame = 0;
  if (frames != 0) {
    const uint32_t bounds = VFX_shape_bounds(shapes, 0);
    widthValue = int32_t(bounds) >> 16;
    heightValue = int32_t(bounds & 0xffff);
  }
  lastTime = crt_clock();
  return 0;
}

void aAnimation::drawFrame(int32_t which, PANE* pane, int32_t x, int32_t y) { AG_shape_draw(pane, shapes, which, x, y); }

void aAnimation::draw(PANE* pane, int32_t x, int32_t y) {
  AG_shape_draw(pane, shapes, frame, x, y);
  now = crt_clock();
  if (x87Below(1.0 / double(frameRateValue), double(now - lastTime) * double(0.001f))) {  // 0x00609723: C0 (NaN too)
    setFrame(nextFrame());
    lastTime = now;
  }
}

int32_t aAnimation::nextFrame() {
  const int32_t next = frame + 1;
  return next >= frames ? 0 : next;
}
