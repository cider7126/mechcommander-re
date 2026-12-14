#include "logistics/lport.h"
#include "upgrades/widescreen/widescreen.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Vfx/vfx.h"
#include "gui/aanim.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/winput.h"

UserHeap* logisticsHeap = nullptr;

void* logisticsHeapNewBlock(size_t size) { return heapObjectNew(logisticsHeap, size, 0x14); }
void logisticsHeapDelete(void* p) { heapObjectDelete(logisticsHeap, p); }

namespace {
template <typename T>
T* logisticsHeapNew() {
  return static_cast<T*>(logisticsHeapNewBlock(sizeof(T)));
}
}

void* lPort::operator new(size_t size) noexcept { return heapObjectNew(logisticsHeap, size, 0x14); }
void lPort::operator delete(void* p) { heapObjectDelete(logisticsHeap, p); }

int32_t lPort::init(int32_t w, int32_t h, int32_t withPixels) {
  if (WINDOW* old = bitmapValue) {
    if (old->buffer) logisticsHeap->free(old->buffer);
    logisticsHeapDelete(old);
  }
  WINDOW* window = logisticsHeapNew<WINDOW>();
  bitmapValue = window;
  if (!window) return 3;
  window->x_max = w - 1;
  window->y_max = h - 1;
  window->stencil = nullptr;
  window->shadow = nullptr;
  if (withPixels != 0 && this != screenPort) {
    window->buffer = static_cast<uint8_t*>(logisticsHeap->malloc(uint32_t(w * h)));
    if (!window->buffer) return 3;
  }
  if (frameValue) logisticsHeapDelete(frameValue);
  frameValue = logisticsHeapNew<PANE>();
  if (!frameValue) return 3;
  frameValue->window = window;
  frameValue->x0 = 0;
  frameValue->y0 = 0;
  widthValue = w;
  frameValue->x1 = w - 1;
  heightValue = h;
  frameValue->y1 = h - 1;
  return 0;
}

int32_t lPort::init(const char* fileName) {
  File file;
  char path[252];
  // FIX (A): docs/fixes.md (lPort::init).
  std::snprintf(path, sizeof path, "%s%s", artPath, fileName);
  if (file.open(path, READ, 50) != 0) {
    std::snprintf(path, sizeof path, "%s", fileName);
    if (file.open(path, READ, 50) != 0) {
      char message[256];
      std::snprintf(message, sizeof message, "Error reading '%s'", fileName);  // FIX (A): docs/fixes.md (lPort::init).
      GeneralMsg(message);
      return -2;
    }
  }
  const uint32_t size = file.fileSize();
  if (size == 0) {
    char message[256];
    std::snprintf(message, sizeof message, "Error reading '%s'", fileName);
    GeneralMsg(message);
    return -2;
  }
  uint8_t* data = static_cast<uint8_t*>(logisticsHeap->malloc(size));
  if (!data) return 3;
  file.read(data, int32_t(size));
  file.close();
  // FIX (A): docs/fixes.md (lPort::init).
  int16_t w = 0, h = 0;
  if (size >= 0x10) {
    std::memcpy(&w, data + 0xc, 2);
    std::memcpy(&h, data + 0xe, 2);
  }
  std::vector<uint8_t> widened;  // UPGRADE (widescreen): docs/widescreen-screens.md (MC1-345)
  const uint8_t* pixels = data + 0x312;
  if (size >= 0x312 + uint32_t(int32_t(h) * int32_t(w)) &&
      upgrades::widescreen::widenPanel(fileName, pixels, w, h, upgrades::widescreen::panelExtra(), widened)) {
    w = int16_t(w + upgrades::widescreen::panelExtra());
    pixels = widened.data();
  }
  if (size >= 0x312 + uint32_t(int32_t(h) * int32_t(w)))  // UPGRADE (widescreen): docs/widescreen-screens.md (MC1-339)
    upgrades::widescreen::menuPaintingFrom(fileName, data + 0x312, data + 0x12, w, h);
  if (const int32_t error = init(int32_t(w), int32_t(h), -1)) return error;
  uint32_t count = uint32_t(int32_t(h) * int32_t(w));
  const uint32_t has = widened.empty() ? (size > 0x312 ? size - 0x312 : 0) : count;
  if (count > has) count = has;
  std::memcpy(frameValue->window->buffer, pixels, count);
  logisticsHeap->free(data);
  return 0;
}

int32_t lPort::resize(int32_t w, int32_t h) {
  if (this != screenPort) {
    WINDOW* window = bitmapValue;
    if (window->buffer) logisticsHeap->free(window->buffer);
    window->buffer = static_cast<uint8_t*>(logisticsHeap->malloc(uint32_t(w * h)));
  }
  heightValue = h;
  frameValue->window = bitmapValue;
  frameValue->x1 = w - 1;
  frameValue->y1 = h - 1;
  bitmapValue->x_max = w - 1;
  bitmapValue->y_max = h - 1;
  widthValue = w;
  return 0;
}

void lPort::destroy() {
  if (WINDOW* window = bitmapValue) {
    if (window->buffer) logisticsHeap->free(window->buffer);
    logisticsHeapDelete(window);
    bitmapValue = nullptr;
  }
  if (frameValue) {
    logisticsHeapDelete(frameValue);
    frameValue = nullptr;
  }
}

void* lObject::newBlock(size_t size, uint32_t originalSize) noexcept {
  return heapObjectNew(logisticsHeap, size, originalSize);
}
void lObject::operator delete(void* p) { heapObjectDelete(logisticsHeap, p); }

int32_t lObject::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char*, lPort* given) {
  xValue = atX;
  maxX = atX;
  normalX = atX;
  iconX = atX;
  savedX = atX;
  widthValue = w;
  lportValue = nullptr;
  displayPort = nullptr;
  heightValue = h;
  yValue = atY;
  maxW = w;
  maxH = h;
  maxY = atY;
  normalW = w;
  normalH = h;
  normalY = atY;
  iconW = w;
  iconH = h;
  iconY = atY;
  slide = 0;
  savedY = atY;
  stateValue = 0;
  showing = -1;
  draggingValue = 0;
  transparent = 0;
  backColorValue = 0xff;
  field4b8 = 0;
  if (!given) {
    lportValue = new lPort;
    // FIX (A): docs/fixes.md (lObject::init).
    if (!lportValue) return 3;
    if (const int32_t error = lportValue->init(w, h, -1)) return error;
  } else {
    displayPort = given;
  }
  if (frameValue) {
    // FIX (A): docs/fixes.md (lObject::init).
    logisticsHeapDelete(frameValue);
    frameValue = nullptr;
  }
  frameValue = logisticsHeapNew<PANE>();
  if (!frameValue) return 3;
  frameValue->window = screenPort->bitmap();
  frameValue->x0 = atX;
  frameValue->y0 = atY;
  frameValue->x1 = atX + w;
  hidden = 0;
  frameValue->y1 = atY + h;
  hideDirection = 3;
  if (paintRoutine) paintRoutine = nullptr;
  if (eventRoutine) eventRoutine = nullptr;
  numChildren = 0;
  parent = nullptr;
  depthValue = 0;
  animationValue = nullptr;
  animating = 0;
  iconValue = nullptr;
  backgroundPort = nullptr;
  lbackground = nullptr;
  field58 = -1;
  return 0;
}

void lObject::destroy() {
  application->RemoveTimers(this);
  if (lPort* p = lportValue) {
    p->destroy();
    delete p;
    lportValue = nullptr;
  }
  if (frameValue) {
    logisticsHeapDelete(frameValue);
    frameValue = nullptr;
  }
  if (aPort* p = backgroundPort) {
    p->destroy();
    delete p;
    backgroundPort = nullptr;
  }
  if (lPort* p = lbackground) {
    p->destroy();
    delete p;
    lbackground = nullptr;
  }
  if (aAnimation* a = iconValue) {
    a->destroy();
    delete a;
    iconValue = nullptr;
  }
  if (aAnimation* a = animationValue) {
    a->destroy();
    delete a;
    animationValue = nullptr;
  }
  if (numChildren > 0) {
    aObject* c = childList[0];
    do {
      removeChild(c);
      c = childList[0];
      if (c) delete c;
    } while (numChildren > 0);
  }
  if (parent) parent->removeChild(this);
  parent = nullptr;
  animating = 0;
  if (application->grabbedObject() == this) application->release();
  if (application->textObject() == this) application->releaseText();
  if (application->modalObject() == this) application->clearModal();
  if (application->currentObject() == this) {
    int32_t cx, cy;
    winput::cursorPos(&cx, &cy);  // FIX (A): docs/fixes.md (lObject::destroy).
    application->setCurrentObject(events.screenWindow->findObject(cx, cy));
  }
}

void lObject::draw() {
  const int32_t st = stateValue;
  // FIX (A): docs/fixes.md (lObject::draw).
  PANE* pane = lportValue ? lportValue->frame() : nullptr;
  aAnimation* a;
  if (st == 2) {
    a = iconValue;
  } else {
    if (lbackground && pane) lbackground->copyTo(pane, 0, 0, -1);
    a = animationValue;
    if (animating == 0) a = nullptr;
  }
  // FIX (A): docs/fixes.md (lObject::draw).
  if (a && pane) a->draw(pane, 0, 0);
  if (st != 2) {
    paint();
    for (int32_t i = 0, n = numChildren; i < n; ++i) childList[i]->draw();
  }
}

void lObject::display() {
  if (showing == 0) return;
  if (IsHidden() != 0 && slide == 0) return;
  if (stateValue == 2) {
    if (iconValue) draw();
  } else if (aAnimation* a = animationValue) {
    if (lportValue) a->draw(lportValue->frame(), 0, 0);  // FIX (A): docs/fixes.md (lObject::display).
    draw();
  }
  if (slide != 0) {
    if (hideDirection == 0 || hideDirection == 2)
      moveTo(x() + slide, y(), -1);
    else
      moveTo(x(), y() + slide, -1);
    bool done = false;
    if (hidden != 0) {
      done = rectIntersect(0, 0, application->width(), application->height()) == 0;
    } else {
      bool back = false;
      if (slide < 0)
        back = savedX >= globalX() && savedY >= globalY();
      else
        back = savedX <= globalX() && savedY <= globalY();
      if (back) {
        moveTo(savedX - parent->globalX(), savedY - parent->globalY(), -1);
        done = true;
      }
    }
    if (done) slide = 0;
  }
  if (lportValue) lportValue->copyTo(frameValue, 0, 0, transparent);
  if (stateValue != 2)
    for (int32_t i = 0, n = numChildren; i < n; ++i) childList[i]->display();
}

void lObject::resize(int32_t w, int32_t h) {
  if (w <= 0 || h <= 0 || (w == widthValue && h == heightValue)) return;
  if (lportValue) lportValue->resize(w, h);
  widthValue = w;
  heightValue = h;
  frameValue->x1 = frameValue->x0 - 1 + w;
  frameValue->y1 = frameValue->y0 - 1 + h;
}

void lObject::FillBox(int16_t l, int16_t t, int16_t r, int16_t b, uint8_t color) {
  if (!lportValue) return;  // FIX (A): docs/fixes.md (lObject::FillBox).
  PANE pane = *lportValue->frame();
  pane.x0 = l;
  pane.y0 = t;
  pane.x1 = r;
  pane.y1 = b;
  VFX_pane_wipe(&pane, color);
}

int32_t lObject::setBackground(const char* fileName) {
  if (lPort* p = lbackground) {
    p->destroy();
    delete p;
    lbackground = nullptr;
  }
  lbackground = new lPort;
  if (!lbackground) Fatal(0, "Not enough memory to create background port", nullptr);
  return lbackground->init(fileName);
}
