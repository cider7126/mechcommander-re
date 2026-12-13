#include "gui/awindow.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "Camera/camera.h"
#include "Engine/font.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Lib/cvmath.h"
#include "Smacker/smacker.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/canvas.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "crt/ftol.h"
#include "crt/rand.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "sprite/mactor.h"

aObject* smackWindowPointer = nullptr;

namespace {
// FIX (A): docs/fixes.md (window).
void wipeScreen() {
  const WINDOW* w = screenPort->frame()->window;
  std::memset(w->buffer, 0, size_t(w->x_max + 1) * size_t(w->y_max + 1));
}

// FIX (A): docs/fixes.md (aSmackerWindow).
bool directDraw(const aSmackerWindow* w) { return w->fullScreen != 0; }
}

int32_t aSmackerWindow::init(const GuiRect* r, const GuiPoint* at) {
  int32_t left = r->left, top = r->top;
  if (at) {
    left += at->x;
    top += at->y;
  }
  return aObject::init(left, top, r->right, r->bottom, nullptr);
}

int32_t aSmackerWindow::startSmackerMovie(Smack* movie, int32_t full) {
  fullScreen = full;
  smack = movie;
  shell.movieOver = 0;
  if (!directDraw(this)) {
    auto* pane = guiHeapNew<PANE>();
    moviePane = pane;
    if (!pane) return -0x2b2c0000;
    *pane = *frame();
    auto* window = guiHeapNew<WINDOW>();
    pane->window = window;
    if (!window) return -0x2b2c0000;
    if (pane->x1 < 0 || pane->y1 < 0) {
      window->buffer = nullptr;
    } else {
      window->x_max = pane->x1;
      window->y_max = pane->y1;
      window->stencil = nullptr;
      window->shadow = nullptr;
      window->buffer = static_cast<uint8_t*>(guiHeap->malloc(uint32_t((window->y_max + 1) * (window->x_max + 1))));
      if (!window->buffer) return -0x2b2c0000;
    }
  }
  if (!directDraw(this)) {
    uint8_t colors[768];
    std::memcpy(colors, application->palette, 768);
    SmackColorRemap(smack, colors, 0x100, 0);
  } else {
    // FIX (A): docs/fixes.md (aSmackerWindow::startSmackerMovie).
    application->field4c8 = 0;
    surfaceType = 0;
  }
  return 0;
}

void aSmackerWindow::destroy() {
  SmackClose(smack);
  smack = nullptr;
  if (!directDraw(this)) {
    PANE* pane = moviePane;
    if (pane && pane->window) {
      guiHeap->free(pane->window->buffer);
      guiHeapDelete(pane->window);
    }
    guiHeapDelete(pane);
    moviePane = nullptr;
  }
  aObject::destroy();
  events.screenWindow->removeChild(this);
}

void aSmackerWindow::endSmackerMovie() {
  SmackClose(smack);
  smack = nullptr;
  shell.movieOver = 1;
  destroy();
}

// FIX (A): docs/fixes.md (aSmackerWindow::checkSmackerPalette).
void aSmackerWindow::checkSmackerPalette() {
  if (smack->NewPalette == 0) return;
  if (fullScreen == 0) {
    uint8_t colors[768];
    std::memcpy(colors, application->palette, 768);
    SmackColorRemap(smack, colors, 0x100, 0);
  } else if (!directDraw(this)) {
    application->activateSmackerPalette(smack->Palette);
  }
}

void aSmackerWindow::display() {
  if (showing == 0) return;
  if (IsHidden() != 0 && slide == 0) return;
  Smack* s = smack;
  if (!s) {
    if (fullScreen != 0) {
      wipeScreen();  // FIX (A): docs/fixes.md (aSmackerWindow::display).
      return;
    }
    VFX_pane_wipe(moviePane, 0);
    return;
  }
  if (uint32_t(width()) < s->Width || uint32_t(height()) < s->Height)
    Fatal(0, "Movie is too big for its window", nullptr);
  uint8_t* buffer;
  uint32_t left, top, pitch, flags = 0;
  if (!directDraw(this)) {
    PANE* pane = moviePane;
    buffer = pane->window->buffer;
    pitch = uint32_t(pane->window->x_max + 1);
    top = uint32_t(pane->y0);
    left = uint32_t(pane->x0);
  } else {
    flags = uint32_t(surfaceType);
    buffer = frame()->window->buffer;
    pitch = uint32_t(frame()->window->x_max + 1);
    top = uint32_t(frame()->y0);
    left = uint32_t(frame()->x0);
  }
  SmackToBuffer(s, left, top, pitch, s->Height, buffer, flags);
  if (firstFrame != 0) {
    if (fullScreen == 0)
      VFX_pane_wipe(moviePane, 0);
    else
      wipeScreen();  // FIX (A): docs/fixes.md (aSmackerWindow::display).
    firstFrame = 0;
  }
  if (SmackWait(smack) == 0) {
    // FIX (A): docs/fixes.md (aSmackerWindow::display).
    if (directDraw(this) && smack->NewPalette) application->activateSmackerPalette(smack->Palette);
    if (doAdvance() == 0) shell.movieOver = 1;
  }
  if (!directDraw(this) && moviePane) VFX_pane_copy(moviePane, 0, 0, frame(), 0, 0, -1);
}

void aSmackerWindow::draw() {
  if (smack) aObject::draw();
}

int32_t aSmackerWindow::doAdvance() {
  Smack* s = smack;
  SmackDoFrame(s);
  SmackToBufferRect(s, 0);
  if (s->FrameNum == s->Frames - 1) return 0;
  SmackNextFrame(s);
  return 1;
}

void endMovie(aSmackerWindow*& movie) {
  movie->endSmackerMovie();
  movie->destroy();
  delete movie;
  movie = nullptr;
}


namespace {
template <typename T>
void dropChild(T*& slot) {
  if (T* o = slot) {
    o->destroy();
    delete o;
    slot = nullptr;
  }
}

void keepTitleOnScreen(aTitleBar* bar, const GuiRect& r) {
  aObject* w = bar->parent;
  if (bar->frame()->x0 > r.right) w->moveTo(r.right, w->frame()->y0, 0);
  if (bar->frame()->x0 + bar->width() < r.left) w->moveTo(r.left - bar->width(), w->frame()->y0, 0);
  if (bar->frame()->y0 > r.bottom) w->moveTo(bar->frame()->x0, r.bottom + 0xd, 0);
  if (bar->frame()->y0 + bar->height() < r.top) w->moveTo(bar->frame()->x0, r.top, 0);
}

GuiRect scrollRect() {
  return GuiRect{application->scrollLeft, application->scrollTop, application->scrollRight,
                 application->scrollBottom};
}
}

// FIX (A): docs/fixes.md (handleResizeButtonEvent).
void handleResizeButtonEvent(aObject* button, aEvent* e) {
  if (!button->parent) return;
  aObject* window = button->parent->parent;
  if (!window) return;
  switch (e->type) {
    case EVENT_LEFT_DOWN:
      application->grab(button);
      break;
    case EVENT_LEFT_UP:
      application->release();
      window->draw();
      break;
    case EVENT_MOUSE_MOVE:
      if (application->grabbedObject() == button) {
        const int32_t h = e->y - window->globalY();
        window->resize(e->x - window->globalX(), h);
        window->draw();
      }
      break;
    default:
      break;
  }
}

void handleSwoopyButtonEvent(aObject* button, aEvent* e) {
  if (e->type == EVENT_LEFT_DOWN) {
    application->grab(button);
    button->draw();
    return;
  }
  if (e->type != EVENT_LEFT_UP || application->grabbedObject() != button) return;
  if (!button->parent) return;
  aObject* window = button->parent->parent;
  if (!window || !window->GetCamera()) return;
  window->GetCamera()->swoopy ^= 1;
  application->release();
  button->draw();
}

void titleBarPaint(aObject* o) {
  VFX_pane_wipe(o->port()->frame(), 0x1b);
  VFX_line_draw(o->port()->frame(), 0, 6, o->width() - 1, 6, 0, 0x10);
  VFX_line_draw(o->port()->frame(), 0, 7, o->width() - 1, 7, 0, 0x10);
}

void cameraBottomBarPaint(aObject* o) {
  VFX_pane_wipe(o->port()->frame(), 0x10);
  VFX_line_draw(o->port()->frame(), 0, 0, 0, 1, 0, 0x15);
  VFX_line_draw(o->port()->frame(), 1, 0, 1, 1, 0, 0x10);
}

void cameraLeftBarPaint(aObject* o) {
  VFX_line_draw(o->port()->frame(), 0, 0, 0, o->height(), 0, 0x15);
  VFX_line_draw(o->port()->frame(), 1, 0, 1, o->height(), 0, 0x10);
}

void cameraRightBarPaint(aObject* o) { VFX_pane_wipe(o->port()->frame(), 0x10); }

void bottomBarPaint(aObject* o) {
  o->SetBit(0, 0, 0xe);
  o->SetBit(o->width(), 0, 0xe);
  VFX_line_draw(o->port()->frame(), 1, 0, o->width(), 0, 0, 3);
  VFX_line_draw(o->port()->frame(), 0, 1, o->width(), 1, 0, 0xe);
}

void leftBarPaint(aObject* o) {
  o->SetBit(o->width(), o->height(), 0xe);
  VFX_line_draw(o->port()->frame(), 0, 0, 0, o->height(), 0, 0xe);
  VFX_line_draw(o->port()->frame(), 1, 0, 1, o->height() - 1, 0, 3);
}

void rightBarPaint(aObject* o) {
  o->SetBit(0, o->height(), 0xe);
  VFX_pane_wipe(o->port()->frame(), 8);
  VFX_line_draw(o->port()->frame(), 0, 0, 0, o->height() - 2, 0, 3);
  VFX_line_draw(o->port()->frame(), 1, 0, 1, o->height() - 1, 0, 0xe);
}

int32_t aTitleBar::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  int32_t error = aObject::init(atX, atY, w, h, name);
  if (error != 0) return error;
  setBackColor(8);
  font = guiFonts.blackFont;
  setTitle(name ? name : " ");

  auto* close = new aCloseButton;
  closeButton = close;
  if ((error = close->init(0, 0, 4, 4, nullptr)) != 0) return error;
  close->setUpPicture(0x12);
  close->setDownPicture(0x13);
  addChild(close);
  close->moveTo(widthValue - closeButton->width(), 0, 0);

  auto* zoom1 = new aButton;
  zoomButton1 = zoom1;
  if ((error = zoom1->init(0, 0, 4, 4, nullptr)) != 0) return error;
  zoom1->setUpPicture(0x14);
  zoom1->setDownPicture(0x15);
  addChild(zoom1);
  zoomButton1->moveTo(0, 0, 0);

  auto* zoom2 = new aButton;
  zoomButton2 = zoom2;
  if ((error = zoom2->init(0, 0, 4, 4, nullptr)) != 0) return error;
  zoom2->setUpPicture(0x16);
  zoom2->setDownPicture(0x17);
  addChild(zoom2);
  zoomButton2->moveTo(zoomButton1->x() + zoomButton1->width(), 0, 0);
  showZoomButtons(0);

  auto* swoopy = new aTitleButton;
  swoopyButton = swoopy;
  if ((error = swoopy->init(0, 0, 4, 4, nullptr)) != 0) return error;
  swoopy->setUpPicture(0x18);
  swoopy->setDownPicture(0x19);
  addChild(swoopy);
  swoopy->moveTo(widthValue - closeButton->width() - swoopy->width(), 0, 0);
  swoopy->setEventRoutine(handleSwoopyButtonEvent);
  showSwoopyButton(0);
  return 0;
}

void aTitleBar::destroy() {
  dropChild(closeButton);
  dropChild(zoomButton1);
  dropChild(zoomButton2);
  dropChild(swoopyButton);
  aObject::destroy();
}

void aTitleBar::SetZoomCallbacks() {
  if (aObject* window = parent) {
    zoomButton1->callback()->setMessage(window, 0x1a);
    zoomButton2->callback()->setMessage(window, 0x1b);
  }
}

// FIX (A): docs/fixes.md (aTitleBar::setTitle).
void aTitleBar::setTitle(const char* text) {
  std::strncpy(title, text, sizeof(title) - 1);
  title[sizeof(title) - 1] = '\0';
}

void aTitleBar::showCloseButton(int32_t show) {
  if (!closeButton) return;
  closeButton->ShowGUIWindow(show);
  if (show != 0) closeButton->callback()->setMessage(parent, 0xd);
}

void aTitleBar::showZoomButton(int32_t show) {
  if (zoomButton1) zoomButton1->ShowGUIWindow(show);
}

void aTitleBar::showZoomButtons(int32_t show) {
  if (zoomButton1) zoomButton1->ShowGUIWindow(show);
  if (zoomButton2) zoomButton2->ShowGUIWindow(show);
}

void aTitleBar::showSwoopyButton(int32_t show) {
  if (swoopyButton) swoopyButton->ShowGUIWindow(show);
}

void aTitleBar::resize(int32_t w, int32_t h) {
  aObject::resize(w, h);
  closeButton->moveTo(widthValue - closeButton->width(), 0, 0);
  swoopyButton->moveTo(widthValue - closeButton->width() - swoopyButton->width(), 0, 0);
}

int32_t aTitleBar::ResizeOK(int32_t w) {
  int32_t need = 4;
  if (closeButton && closeButton->IsShowing()) need = closeButton->width() + 5;
  if (zoomButton1 && zoomButton1->IsShowing()) need += zoomButton1->width() + 1;
  if (zoomButton2 && zoomButton2->IsShowing()) need += zoomButton2->width() + 1;
  return w >= need;
}

void aTitleBar::draw() {
  VFX_pane_wipe(portValue->frame(), backColor());
  VFX_line_draw(portValue->frame(), 0, 0, width(), 0, 0, 0xe);
  VFX_line_draw(portValue->frame(), 0, 0, 0, 0xd, 0, 0xe);
  if (aObject* window = parent) {
    const int32_t y1 = height() - 1;
    const int32_t x1 = window->width() + 2;
    VFX_line_draw(portValue->frame(), 1, height() - 1, x1, y1, 0, 3);
  }
  int32_t textX = 3;
  if (zoomButton1 && zoomButton1->IsShowing())
    textX = zoomButton1->x() + zoomButton1->width() + zoomButton2->width() + 3;
  aFont::writeString(font, portValue->frame(), textX, 3, reinterpret_cast<uint8_t*>(title), -1);
  aObject::draw();
}

void aTitleBar::handleEvent(aEvent* e) {
  aObject* window = parent;
  // FIX (A): docs/fixes.md (aTitleBar::handleEvent).
  if (!window && e->type != EVENT_PAINT) return;
  switch (e->type) {
    case EVENT_LEFT_DOWN: {
      objectDrag.lastX = e->x - window->x();
      objectDrag.lastY = e->y - window->y();
      if (window && window->parent && window->parent->foremostChild(window->depth()) != window) {
        window->bringToFront(0);
        aRedrawScreen();
      }
      application->grab(this);
      window->startDrag(window->x(), window->y());
      window->draw();
      break;
    }
    case EVENT_LEFT_UP: {
      if (application->grabbedObject() != this) break;
      const GuiRect r = scrollRect();
      window->stopDrag();
      int16_t i = 9;
      if (window->numberOfChildren() > 9) {
        do {
          window->child(i)->ShowGUIWindow(1);
          i = int16_t(i + 1);
        } while (i < window->numberOfChildren());
      }
      window->moveTo(e->x - objectDrag.lastX, e->y - objectDrag.lastY, 0);
      if (rectIntersect(r) == 0) keepTitleOnScreen(this, r);
      window->draw();
      application->release();
      if (aObject* under = events.screenWindow->findObject(e->x, e->y)) under->enter();
      break;
    }
    case EVENT_MOUSE_MOVE: {
      if (application->grabbedObject() != this) break;
      const GuiRect r = scrollRect();
      aObject* under = events.screenWindow->findObject(e->x, e->y);
      if (under && under->depth() == 100) break;
      window->moveTo(e->x - objectDrag.lastX, e->y - objectDrag.lastY, 0);
      if (rectIntersect(r) == 0) keepTitleOnScreen(this, r);
      break;
    }
    case EVENT_PAINT:
      draw();
      break;
    default:
      break;
  }
}

int32_t aTitleWindow::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  int32_t error = aObject::init(atX, atY, w, h, name);
  if (error != 0) return error;
  SetTransparent(0);

  auto* bar = new aTitleBar;
  titleBar = bar;
  if (!bar) Fatal(0, "Not enough memory to allocate titlebar", nullptr);
  if ((error = bar->init(0, 0, w + 0xc, 0xd, name)) != 0) return error;
  addChild(bar);
  titleBar->showCloseButton(1);
  titleBar->moveTo(-2, -0xd, 0);
  titleBar->SetZoomCallbacks();

  aObject* left = new aObject;
  leftBar = left;
  if (!left) Fatal(0, "Not enough memory to allocate left bar", nullptr);
  left->init(0, 0, 2, h, nullptr);
  left->setPaintRoutine(leftBarPaint);
  addChild(left);
  leftBar->moveTo(-2, 0, 0);

  aObject* bottom = new aObject;
  bottomBar = bottom;
  if (!bottom) Fatal(0, "Not enough memory to allocate bottom bar", nullptr);
  if ((error = bottom->init(0, 0, w + 4, 2, nullptr)) != 0) return error;
  bottom->setPaintRoutine(bottomBarPaint);
  addChild(bottom);
  bottomBar->moveTo(-2, h, 0);

  aObject* right = new aObject;
  rightBar = right;
  if (!right) Fatal(0, "Not enough memory to allocate right bar", nullptr);
  if ((error = right->init(0, 0, 10, h + 2, nullptr)) != 0) return error;
  right->setPaintRoutine(rightBarPaint);
  addChild(right);
  right = rightBar;
  right->moveTo(w, 0, 0);

  aObject* corner = new aObject;
  resizeButton = corner;
  if (!corner) Fatal(0, "Not enough memory to allocate resize area", nullptr);
  if ((error = corner->init(0, 0, 8, 8, nullptr)) != 0) return error;
  corner->setBackground(0x29);
  corner->draw();
  right->addChild(corner);
  const int32_t rightH = right->height();
  corner->moveTo(2, rightH - corner->height(), 0);
  corner->setEventRoutine(handleResizeButtonEvent);
  moveTo(atX, atY + 0xd, 0);
  return 0;
}

void aTitleWindow::destroy() {
  dropChild(titleBar);
  dropChild(leftBar);
  dropChild(resizeButton);
  dropChild(rightBar);
  dropChild(bottomBar);
  aObject::destroy();
}

void aTitleWindow::draw() {
  VFX_pane_wipe(portValue->frame(), backColor());
  if (dragging() == 0 || stateValue == 2) {
    aObject::draw();
    return;
  }
  titleBar->draw();
  leftBar->draw();
  rightBar->draw();
  rightBar->draw();
  bottomBar->draw();
  if (resizeButton) resizeButton->draw();
}

void aTitleWindow::resize(int32_t w, int32_t h) {
  if (w < 0 || h < 0 || titleBar->ResizeOK(w) == 0) return;
  if (gridSnap != 0) {
    if (w % 0x28 > 0x13) w += 0x28;
    w -= w % 0x28;
    if (w == 0) w = 0x28;
    if (h % 0x28 > 0x13) h += 0x28;
    h -= h % 0x28;
  }
  aObject::resize(w, h);
  titleBar->resize(w + 0xc, titleBar->height());
  leftBar->resize(leftBar->width(), h);
  rightBar->resize(rightBar->width(), h);
  rightBar->moveTo(w, 0, 0);
  bottomBar->resize(w + 4, bottomBar->height());
  bottomBar->moveTo(-2, h, 0);
  const int32_t cornerH = resizeButton->height();
  resizeButton->moveTo(2, rightBar->height() - cornerH, 0);
}

void aTitleWindow::setTitle(const char* text) {
  if (titleBar) titleBar->setTitle(text);
}


namespace {
const char kSeparator[] = "::::";

void copyItem(char* slot, char* text) {
  if (std::strlen(text) >= 0x28) text[0x27] = '\0';
  std::strcpy(slot, text);
}

int32_t compareNoCase(const char* a, const char* b) {
  for (;; ++a, ++b) {
    int32_t ca = static_cast<unsigned char>(*a), cb = static_cast<unsigned char>(*b);
    if (ca >= 'A' && ca <= 'Z') ca += 0x20;
    if (cb >= 'A' && cb <= 'Z') cb += 0x20;
    if (ca != cb || ca == 0) return ca - cb;
  }
}
}

int32_t aMenu::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  font = nullptr;
  count = 0;
  selected = -1;
  items = nullptr;
  int32_t error = aObject::init(atX, atY, w, h, name);
  if (error != 0) return error;
  font = guiFonts.whiteFont;
  items = static_cast<char*>(guiHeap->malloc(1000));
  if (!items) return -0x4522ffff;
  for (int32_t i = 0; i < 25; ++i) {
    callbacks[i] = nullptr;
    itemData[i] = -1;
    letters[i] = 0;
  }
  std::memset(items, 0, 1000);
  setBackColor(0);
  moveTo(atX, atY, 0);
  const int32_t fontH = font->height();
  hasLetters = 0;
  itemHeight = fontH + 8;
  rightAlign = 0;
  return 0;
}

void aMenu::destroy() {
  if (items) {
    guiHeap->free(items);
    items = nullptr;
  }
  for (int16_t i = 0; i < count; i = int16_t(i + 1)) {
    if (callbacks[i]) {
      freeCallback(callbacks[i]);
      callbacks[i] = nullptr;
    }
  }
  count = 0;
  selected = -1;
  aObject::destroy();
}

void aMenu::handleEvent(aEvent* e) {
  if (e->type == EVENT_LEFT_UP) {
    const int32_t atY = e->y;
    selected = (atY - globalY()) / itemHeight;
    if (pointInside(e->x, atY) != 0 && selected > -1 && selected < count && callbacks[selected])
      callbacks[selected]->exec();
    ShowGUIWindow(0);
    application->release();
  } else if (e->type == EVENT_MOUSE_MOVE) {
    const int32_t item = (e->y - globalY()) / itemHeight;
    if (item != selected) {
      selected = item;
      draw();
    }
  }
  aObject::handleEvent(e);
}

void aMenu::draw() {
  const int32_t half = itemHeight / 2;
  int32_t top = 0;
  char* text = items;
  VFX_pane_wipe(portValue->frame(), backColorValue);
  aObject::draw();
  if (dragging() != 0) return;
  VFX_line_draw(portValue->frame(), 0, 0, width() - 1, 0, 0, 0xf);
  {
    const int32_t y1 = height() - 1;
    const int32_t x1 = width() - 1;
    VFX_line_draw(portValue->frame(), width() - 1, 0, x1, y1, 0, 0xf);
  }
  {
    const int32_t y1 = height() - 1;
    const int32_t x1 = width() - 1;
    VFX_line_draw(portValue->frame(), 0, height() - 1, x1, y1, 0, 0xf);
  }
  VFX_line_draw(portValue->frame(), 0, 0, 0, height() - 1, 0, 0xf);
  for (int16_t i = 0; i < count; i = int16_t(i + 1)) {
    if (std::strcmp(text, kSeparator) == 0) {
      const int32_t mid = half + top;
      VFX_line_draw(portValue->frame(), 4, mid, width() - 8, mid, 0, 9);
    } else {
      if (i == selected) FillBox(1, int16_t(top + 1), int16_t(width() - 1), int16_t(top + itemHeight), 0xb);
      int32_t textX = 2;
      if (rightAlign != 0) {
        const int32_t textW = font->width(reinterpret_cast<uint8_t*>(text));
        textX = width() + (-6 - textW);
      }
      aFont::writeString(font, portValue->frame(), textX, top + 4, reinterpret_cast<uint8_t*>(text), -1);
      if (letters[i] != 0) {
        const int32_t letterW = font->width(uint8_t(letters[i]));
        const int32_t letterX = width() + (-3 - letterW);
        aFont::writeChar(font, portValue->frame(), letterX, top + 4, uint8_t(letters[i]));
      }
    }
    VFX_line_draw(portValue->frame(), 1, top, width() - 2, top, 0, 0xf);
    text += 0x28;
    top += itemHeight;
  }
}

void aMenu::ResizeMenu() {
  const int32_t h = (font->height() + 8) * count;
  int32_t w = 0;
  uint8_t* text = reinterpret_cast<uint8_t*>(items);
  for (int16_t i = 0; i < count; i = int16_t(i + 1)) {
    if (double(w) < double(font->width(text) + 4) * 1.25) w = crt_ftol(double(font->width(text) + 4) * 1.25);
    text += 0x28;
  }
  if (hasLetters != 0) w = w + font->width(reinterpret_cast<const uint8_t*>("W")) + 6;
  if (width() == w && height() == h) return;
  resize(w, h);
}

int32_t aMenu::AddItem(char* text) {
  width();
  const int32_t n = count;
  if (n >= 25) return -0x1111ffff;
  auto* c = new aCallback;
  if (!c) return -0x1111fffe;
  callbacks[n] = c;
  itemData[count] = 0;
  copyItem(items + count * 0x28, text);
  ++count;
  ResizeMenu();
  return count - 1;
}

int32_t aMenu::RemoveItem(const char* text) {
  int16_t i = 0;
  while (i < count && compareNoCase(items + i * 0x28, text) != 0) i = int16_t(i + 1);
  return RemoveItem(i);
}

int32_t aMenu::RemoveItem(int16_t index) {
  const int32_t at = index;
  if (at >= count) return 0;
  if (at < 0) return 0;  // FIX (A): docs/fixes.md (aMenu).
  if (callbacks[at]) freeCallback(callbacks[at]);
  int16_t j = index;
  while (j < count - 1) {
    callbacks[j] = callbacks[j + 1];
    itemData[j] = itemData[j + 1];
    j = int16_t(j + 1);
  }
  callbacks[j] = nullptr;
  itemData[j] = 0;
  char* slot = items + at * 0x28;
  std::memmove(slot, slot + 0x28, size_t(int16_t((0x18 - index) * 0x28)));
  --count;
  ResizeMenu();
  return 1;
}

int32_t aMenu::AddSeparator() {
  const int32_t n = count;
  if (n >= 25) return -0x1111ffff;
  std::strcpy(items + n * 0x28, kSeparator);
  count = n + 1;
  return n + 1;
}

// FIX (A): docs/fixes.md (aMenu::SetCallback).
void aMenu::SetCallback(int16_t index, void (*routine)()) {
  if (index < count && index >= 0 && callbacks[index]) callbacks[index]->setExec(routine);
}

void aMenu::SetMessage(int16_t index, aObject* target, int32_t type) {
  if (index < count && index >= 0 && callbacks[index]) callbacks[index]->setMessage(target, type);
}

int32_t aMenu::ChangeItemString(int16_t index, char* text) {
  if (index >= count || index < 0) return -0x1111fffd;  // FIX (A): docs/fixes.md (index).
  copyItem(items + index * 0x28, text);
  ResizeMenu();
  return 0;
}

void aMenu::KeepOnScreen() {
  const int32_t l = application->scrollLeft, t = application->scrollTop;
  const int32_t r = application->scrollRight, b = application->scrollBottom;
  if (x() < l) moveTo(l, y(), 0);
  if (y() < t) moveTo(x(), t, 0);
  if (x() + width() > r) {
    const int32_t atY = y();
    moveTo(r - width() - 10, atY, 0);
  }
  if (y() + height() > b) {
    const int32_t atY = b - height() - 10;
    moveTo(x(), atY, 0);
  }
}

// FIX (A): docs/fixes.md (aMenu).
void aMenu::SetItemData(int16_t index, int32_t data) {
  if (index < count && index >= 0) itemData[index] = data;
}

int32_t aMenu::GetItemData(int16_t index) { return index >= count || index < 0 ? -0x1111fffd : itemData[index]; }

void aMenu::SetItemLetter(int16_t index, char letter) {
  if (index < count && index >= 0) {
    letters[index] = letter;
    hasLetters = 1;
    ResizeMenu();
  }
}

char aMenu::GetItemLetter(int16_t index) { return index >= count || index < 0 ? '\x03' : letters[index]; }


namespace {
template <typename Button>
void placeButtons(aObject* bar, int16_t maxLength, int32_t count, Button* const* buttons, int32_t horizontal,
                  int32_t buttonW, int32_t buttonH) {
  const int32_t perLine = maxLength;
  if (perLine == 0) return;  // FIX (A): docs/fixes.md (placeButtons).
  const int32_t along = perLine < count ? perLine : count;
  int16_t lines = int16_t(count / perLine);
  if (count % perLine != 0) lines = int16_t(lines + 1);
  if (horizontal != 0)
    bar->resize(int16_t(along) * buttonW, lines * buttonH);
  else
    bar->resize(lines * buttonW, int16_t(along) * buttonH);
  int16_t col = 0, row = 0;
  for (int16_t i = 0; i < count; i = int16_t(i + 1)) {
    buttons[i]->moveTo(col * buttonW, row * buttonH, 0);
    if (horizontal != 0) {
      col = int16_t(col + 1);
      if (col == maxLength) {
        col = 0;
        row = int16_t(row + 1);
      }
    } else {
      row = int16_t(row + 1);
      if (row == maxLength) {
        row = 0;
        col = int16_t(col + 1);
      }
    }
  }
}
}

int32_t aToolBar::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  const int32_t error = aTitleWindow::init(atX, atY, w, h, name);
  setBackColor(0);
  if (titleBar) titleBar->showCloseButton(0);
  maxLength = 8;
  return error;
}

void aToolBar::destroy() {
  for (int16_t i = 0; i < count; i = int16_t(i + 1)) dropChild(buttons[i]);
  aTitleWindow::destroy();
}

int32_t aToolBar::AddButton(aToolButton* button) {
  if (count >= 25) return -0x1111ffff;
  buttons[count] = button;
  ++count;
  addChild(button);
  PlaceButtons();
  return 0;
}

int32_t aToolBar::RemoveButton(int32_t index) {
  if (index >= count || index < 0) return -0x1111fffd;  // FIX (A): docs/fixes.md (aToolBar::RemoveButton).
  removeChild(GetButton(index));
  for (int32_t i = index; i < count - 1; ++i) buttons[i] = buttons[i + 1];
  if (count < 25)
    buttons[count] = nullptr;
  else
    horizontal = 0;
  --count;
  PlaceButtons();
  return 0;
}

aToolButton* aToolBar::GetButton(int32_t index) { return index > 0x18 || index < 0 ? nullptr : buttons[index]; }

int32_t aToolBar::IsPushed(int32_t index) { return GetButton(index) ? GetButton(index)->pushed : 0; }

void aToolBar::SetHorizontal(int32_t on) {
  horizontal = on;
  PlaceButtons();
}

void aToolBar::SetMaxLength(int16_t length) {
  maxLength = length;
  PlaceButtons();
}

void aToolBar::PlaceButtons() { placeButtons(this, maxLength, count, buttons, horizontal, buttonW, buttonH); }

int32_t aWindowBar::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  const int32_t error = aObject::init(atX, atY, w, h, name);
  setBackColor(0);
  maxLength = 8;
  return error;
}

void aWindowBar::destroy() {
  for (int16_t i = 0; i < count; i = int16_t(i + 1)) dropChild(buttons[i]);
  aObject::destroy();
}

int32_t aWindowBar::InsertButton(aButton* button, int32_t index) {
  if (count >= 25 || index > count || index < 0) return -0x1111ffff;  // FIX (A): docs/fixes.md (aWindowBar::InsertButton).
  for (int32_t i = count; i > index; --i) buttons[i] = buttons[i - 1];
  buttons[index] = button;
  ++count;
  addChild(button);
  PlaceButtons();
  return 0;
}

int32_t aWindowBar::AddButton(aButton* button) {
  if (count >= 25) return -0x1111ffff;
  buttons[count] = button;
  ++count;
  addChild(button);
  PlaceButtons();
  return 0;
}

int32_t aWindowBar::RemoveButton(int32_t index) {
  if (index >= count || index < 0) return -0x1111fffd;  // FIX (A): docs/fixes.md (aWindowBar::RemoveButton).
  removeChild(GetButton(index));
  for (int32_t i = index; i < count - 1; ++i) buttons[i] = buttons[i + 1];
  if (count < 25)
    buttons[count] = nullptr;
  else
    horizontal = 0;
  --count;
  PlaceButtons();
  return 0;
}

void aWindowBar::SetHorizontal(int32_t on) {
  horizontal = on;
  PlaceButtons();
}

void aWindowBar::SetMaxLength(int16_t length) {
  maxLength = length;
  PlaceButtons();
}

void aWindowBar::PlaceButtons() { placeButtons(this, maxLength, count, buttons, horizontal, buttonW, buttonH); }

// MCX.EXE 2.99.7.2601 @ 0x0061b920 (the file's static initializer, Awindow.cpp line 1552), which jumps to
// MCX.EXE 2.99.7.2601 @ 0x0061b930 (FUN_0061b930): a bare ret, a file-scope object with nothing to construct.


int32_t satPos[12][2];
int32_t noiseSample = 0;

aStartupWindow::aStartupWindow() {
  bunkerShapes = nullptr;
  step = 0;
  static const int32_t points[12][2] = {{0x12f, 0x196}, {0x14e, 0x17f}, {0x17e, 0x150}, {0x1eb, 0x71},
                                        {0x14e, 0x17f}, {0x17e, 0x150}, {0x193, 0x138}, {0x1a3, 0x125},
                                        {0x1ec, 0x8a},  {0x1e6, 0xa9},  {0x1ec, 0x8a},  {0x1eb, 0x71}};
  std::memcpy(satPos, points, sizeof satPos);
}

void aStartupWindow::destroy() {
  for (uint8_t* table : {bunkerShapes, uplinkShapes, staticShapes})
    if (table) sprites::forgetTable(table);
  std::free(bunkerShapes);
  bunkerShapes = nullptr;
  std::free(uplinkShapes);
  uplinkShapes = nullptr;
  std::free(staticShapes);
  staticShapes = nullptr;
  aObject::destroy();
  if (events.screenWindow) events.screenWindow->removeChild(this);  // FIX (A): docs/fixes.md (aStartupWindow::destroy).
}

namespace {
int32_t readArtPacket(File& file, int32_t packet, uint8_t*& into) {
  int32_t result = artFile->seekPacket(packet);
  if (result != 0) return result;
  result = file.open(artFile, artFile->getPacketSize(), 0x32);
  if (result != 0) return result;
  into = static_cast<uint8_t*>(std::malloc(file.fileSize()));
  if (!into) return -1;
  file.read(into, file.fileSize());
  sprites::registerTable(into, file.fileSize());
  file.close();
  return 0;
}
}

int32_t aStartupWindow::setup() {
  File file;
  int32_t result = readArtPacket(file, 0x2d, bunkerShapes);
  if (result != 0) return result;
  if ((result = readArtPacket(file, 0x2e, uplinkShapes)) != 0) return result;
  if ((result = readArtPacket(file, 0x2f, staticShapes)) != 0) return result;
  field4bc = 0;
  satellite = RandomNumber(12);
  return 0;
}

void aStartupWindow::doStatic() {
  for (int32_t row = 0; row < height(); ++row) {
    if (RollDice(0x1e) != 0) {
      for (int32_t x = 0; x < width(); ++x) {
        const uint32_t color = uint32_t(crt_rand()) & 0x1f;
        AG_pixel_write(frame(), x, row, color);
      }
    } else if (RollDice(0x32) != 0) {
      WINDOW* window = frame()->window;
      uint8_t* to = window->buffer + width() * row;
      const int32_t from = RandomNumber(height());
      const int32_t w = width();
      // FIX (A): docs/fixes.md (aStartupWindow::doStatic).
      const int64_t size = int64_t(window->x_max + 1) * (window->y_max + 1);
      if (int64_t(w) * (std::max(row, from) + 1) <= size) std::memmove(to, window->buffer + from * w, size_t(w));
    }
  }
}

void aStartupWindow::endStatic() { VFX_pane_wipe(frame(), 0); }

void aStartupWindow::display() {
  if (showing == 0) return;
  if (IsHidden() != 0 && slide == 0) return;
  const int32_t now = step++;
  SoundSystem* sounds = soundSystem;
  Font* font = lineFont;
  if (!sounds) return;
  int32_t sample = 0x10;
  auto plain = [&] {
    font->scale = 1.0f;
    font->scaled = 0;
  };
  auto big = [&] {
    font->scale = 1.6f;
    font->scaled = 1;
  };
  const int32_t satX = satPos[satellite][0], satY = satPos[satellite][1];
  auto first = [&](int32_t x, int32_t y, const char* text) {
    plain();
    font->print(x, y, text, 0xfd, frame());
    pen = font->printWidth(text, 0);
  };
  auto next = [&](int32_t x, int32_t y, const char* text, const char* measured) {
    plain();
    const int32_t at = pen;
    font->print(at + x, y, text, 0xfd, frame());
    pen = font->printWidth(measured, 0) + at;
  };
  auto last = [&](int32_t x, int32_t y, const char* text) {
    plain();
    font->print(pen + x, y, text, 0xfd, frame());
  };
  auto bunker = [&] {
    AG_shape_draw(frame(), bunkerShapes, 0, 0x140, 0xf0);
    AG_ellipse_fill(frame(), 0x10a, 0xe5, 3, 3, 0xfd);
    VFX_line_draw(frame(), 0x10a, 0xe5, 0x1c1, 400, 0, 0xfd);
    plain();
    font->print(0x1c2, 0x18b, "Forward Command Bunker", 0xfd, frame());
    big();
    font->print(0x1c2, 0x19f, "Uplinking...", 0xfc, frame());
    VFX_line_draw(frame(), 0x10a, 0xe5, satX, satY, 0, 0xfe);
    VFX_line_draw(frame(), satX, satY, 10, satY, 0, 0xfd);
  };
  if (now + 1 >= 0xab) {
    if (RollDice(10) != 0) {
      doStatic();
      AG_shape_draw(frame(), staticShapes, 0, 0x140, 0xf0);
    } else if (RollDice(0x1e) != 0) {
      sounds->update();
      doStatic();
      AG_shape_draw(frame(), staticShapes, 1, 0x140, 0xf0);
    }
    return;
  }
  switch (now) {
    case 0x00:
      AG_shape_draw(frame(), bunkerShapes, 0, 0x140, 0xf0);
      sample = 0x11;
      break;
    case 0x09:
      AG_ellipse_fill(frame(), 0x10a, 0xe5, 3, 3, 0xfd);
      sample = 0x0f;
      break;
    case 0x13: VFX_line_draw(frame(), 0x10a, 0xe5, 0x1c1, 400, 0, 0xfd); break;
    case 0x1d:
      pen = 0;
      first(0x1c7, 0x18b, "Fo");
      break;
    case 0x1e: next(0x1c7, 0x18b, "rw", "rw"); break;
    case 0x1f: next(0x1c7, 0x18b, "ar", "ar"); break;
    case 0x20:
    case 0x24: next(0x1c7, 0x18b, "d ", "d "); break;
    case 0x21: next(0x1c7, 0x18b, "Co", "Co"); break;
    case 0x22: next(0x1c7, 0x18b, "mm", "mm"); break;
    case 0x23: next(0x1c7, 0x18b, "an", "an"); break;
    case 0x25: next(0x1c7, 0x18b, "Bu", "Bu"); break;
    case 0x26: last(0x1c7, 0x18b, "nker"); break;
    case 0x27:
      big();
      font->print(0x1c2, 0x19f, "Uplinking...", 0xfc, frame());
      break;
    case 0x31: VFX_line_draw(frame(), 0x10a, 0xe5, satX, satY, 0, 0xfe); break;
    case 0x3b:
      sounds->playDigitalSample(0x20, 1, nullptr, 0, 0);
      sounds->update();
      doStatic();
      return;
    case 0x3c:
    case 0x3d:
    case 0x3e:
    case 0x3f:
    case 0x40:
    case 0x41:
    case 0x42:
    case 0x43:
    case 0x44:
      VFX_pane_wipe(frame(), 0);
      bunker();
      sounds->update();
      doStatic();
      AG_shape_draw(frame(), uplinkShapes, 0, 0x140, 0xf0);
      return;
    case 0x45:
      endStatic();
      bunker();
      sounds->playDigitalSample(0x10, 1, nullptr, 0, 0);
      sounds->update();
      AG_ellipse_fill(frame(), satX, satY, 2, 2, 0xfc);
      return;
    case 0x4f: first(10, satY + 10, "Co"); break;
    case 0x50: next(10, satY + 10, "mS", "Ms"); break;
    case 0x51: next(10, satY + 10, "at", "at"); break;
    case 0x52: next(10, satY + 10, " C", " C"); break;
    case 0x53: next(10, satY + 10, "SM", "SM"); break;
    case 0x54: next(10, satY + 10, "-4", "-4"); break;
    case 0x55: next(10, satY + 10, "3a", "3a"); break;
    case 0x59: first(10, satY + 0x19, "Es"); break;
    case 0x5a: next(10, satY + 0x19, "ta", "ta"); break;
    case 0x5b: next(10, satY + 0x19, "bl", "bl"); break;
    case 0x5c: next(10, satY + 0x19, "is", "is"); break;
    case 0x5d: next(10, satY + 0x19, "hi", "hi"); break;
    case 0x5e: next(10, satY + 0x19, "ng", "ng"); break;
    case 0x5f: next(10, satY + 0x19, " P", " P"); break;
    case 0x60: next(10, satY + 0x19, "ro", "ro"); break;
    case 0x61: next(10, satY + 0x19, "to", "to"); break;
    case 0x62: last(10, satY + 0x19, "cols"); break;
    case 0x63:
      sounds->playDigitalSample(0x10, 1, nullptr, 0, 0);
      sounds->update();
      return;
    case 0x6d: first(10, satY + 0x2d, "Es"); break;
    case 0x6e: next(10, satY + 0x2d, "ta", "ta"); break;
    case 0x6f: next(10, satY + 0x2d, "bl", "bl"); break;
    case 0x70: next(10, satY + 0x2d, "is", "is"); break;
    case 0x71: next(10, satY + 0x2d, "hi", "hi"); break;
    case 0x72: next(10, satY + 0x2d, "ng", "ng"); break;
    case 0x73: next(10, satY + 0x2d, " D", " D"); break;
    case 0x74: next(10, satY + 0x2d, "ow", "ow"); break;
    case 0x75: next(10, satY + 0x2d, "nl", "nl"); break;
    case 0x76: last(10, satY + 0x2d, "ink"); break;
    case 0x77: VFX_line_draw(frame(), satX, satY, 0xf3, 0x101, 0, 0xfd); break;
    case 0x81:
      AG_ellipse_fill(frame(), 0xf3, 0x101, 5, 5, 0xfb);
      sample = 0x0f;
      break;
    case 0x8b: VFX_line_draw(frame(), 0xf3, 0x101, 0x1b, 0x101, 0, 0xfd); break;
    case 0x95: first(0x1b, 0x104, "Fi"); break;
    case 0x96: next(0x1b, 0x104, "el", "el"); break;
    case 0x97: next(0x1b, 0x104, "d ", "d "); break;
    case 0x98: next(0x1b, 0x104, "Si", "Si"); break;
    case 0x99: next(0x1b, 0x104, "te", "te"); break;
    case 0x9a: next(0x1b, 0x104, " L", " L"); break;
    case 0x9b: next(0x1b, 0x104, "in", "in"); break;
    case 0x9c: next(0x1b, 0x104, "ki", "ki"); break;
    case 0x9d: next(0x1b, 0x104, "ng", "ng"); break;
    case 0x9e: last(0x1b, 0x104, "..."); break;
    case 0x9f:
      big();
      font->print(0x1b, 0x113, "GO", 0xfd, frame());
      sample = 0x11;
      break;
    case 0xa9:
      noiseSample = sounds->playDigitalSample(0x21, 0, nullptr, 0, 0);
      sounds->update();
      doStatic();
      AG_shape_draw(frame(), staticShapes, 0, 0x140, 0xf0);
      return;
    default: return;
  }
  soundSystem->playDigitalSample(uint32_t(sample), 1, nullptr, 0, 0);
  soundSystem->update();
}

int32_t aEmptyTitleWindow::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  int32_t error = aHolderObject::init(atX, atY, w, h, name);
  if (error != 0) return error;
  auto* bar = new aTitleBar;
  titleBar = bar;
  if (bar == nullptr) Fatal(0, "Not enough memory to allocate titlebar");
  if ((error = bar->init(0, 0, w + 4, 8, name)) != 0) return error;
  addChild(bar);
  titleBar->setDepth(1);
  titleBar->showCloseButton(0);
  titleBar->moveTo(-2, -8, 0);
  titleBar->SetZoomCallbacks();
  aObject* left = new aObject;
  leftBar = left;
  if (left == nullptr) Fatal(0, "Not enough memory to allocate left bar");
  left->init(0, 0, 2, h, nullptr);
  left->setPaintRoutine(cameraLeftBarPaint);
  addChild(left);
  leftBar->moveTo(-2, 0, 0);
  aObject* bottom = new aObject;
  bottomBar = bottom;
  if (bottom == nullptr) Fatal(0, "Not enough memory to allocate bottom bar");
  if ((error = bottom->init(0, 0, w + 4, 2, nullptr)) != 0) return error;
  bottom->setPaintRoutine(cameraBottomBarPaint);
  addChild(bottom);
  bottomBar->moveTo(-2, h, 0);
  aObject* right = new aObject;
  rightBar = right;
  if (right == nullptr) Fatal(0, "Not enough memory to allocate right bar");
  if ((error = right->init(0, 0, 2, h, nullptr)) != 0) return error;
  right->setPaintRoutine(cameraRightBarPaint);
  addChild(right);
  rightBar->moveTo(w, 0, 0);
  aObject* corner = new aObject;
  resizeArea = corner;
  if (corner == nullptr) Fatal(0, "Not enough memory to allocate resize area");
  if ((error = corner->init(0, 0, 8, 8, nullptr)) != 0) return error;
  corner->setBackground(0x29);
  corner->draw();
  addChild(corner);
  aObject* r = resizeArea;
  r->moveTo(2 - r->width() + width(), 2 - r->height() + height(), 0);
  r->setEventRoutine(handleResizeButtonEvent);
  r->setDepth(1);
  moveTo(atX, atY + 8, 0);
  return 0;
}

void aEmptyTitleWindow::destroy() {
  aObject** parts[] = {reinterpret_cast<aObject**>(&titleBar), &leftBar, &rightBar, &bottomBar, &resizeArea};
  for (aObject** part : parts) {
    if (aObject* o = *part) {
      o->destroy();
      delete o;
      *part = nullptr;
    }
  }
  aHolderObject::destroy();
}

void aEmptyTitleWindow::resize(int32_t w, int32_t h) {
  if (w < 0 || h < 0) return;
  if (titleBar->ResizeOK(w) == 0) return;
  if (gridSnap != 0) {
    if (w % 0x28 > 0x13) w += 0x28;
    w -= w % 0x28;
    if (w == 0) w = 0x28;
    if (h % 0x28 > 0x13) h += 0x28;
    h -= h % 0x28;
  }
  aHolderObject::resize(w, h);
  titleBar->resize(w + 4, titleBar->height());
  leftBar->resize(leftBar->width(), h);
  rightBar->resize(rightBar->width(), h);
  rightBar->moveTo(w, 0, 0);
  bottomBar->resize(w + 4, bottomBar->height());
  bottomBar->moveTo(-2, h, 0);
  aObject* r = resizeArea;
  r->moveTo(2 - r->width() + width(), 2 - r->height() + height(), 0);
}

void aEmptyTitleWindow::handleEvent(aEvent* e) {
  if (aObject* pane = panes[0]) {
    if (e->type == 0xd) {
      if (pane->GetCamera() != nullptr) pane->GetCamera()->deactivate();
      events.screenWindow->removeChild(this);
      return;
    }
    if (e->type == 0x1a) {
      if (Camera* camera = pane->GetCamera()) {
        if (only45Pixel == 0 && events.gamePaused == 0 && events.gameAsked == 0 && events.MPlayer == nullptr)
          camera->cameraScale = camera->cameraScale != 100 ? 100 : 1;
        else
          camera->cameraScale = 1;
        camera->fieldB0 = 1;
        Terrain::forceRedraw = 1;
      }
    } else if (e->type == 0x1c) {
      if (Camera* camera = pane->GetCamera()) camera->changeTarget(static_cast<void*>(nullptr), 0);
    }
  }
  aObject::handleEvent(e);
}

void aEmptyTitleWindow::setTitle(const char* text) {
  if (titleBar != nullptr) titleBar->setTitle(text);
}

void aEmptyTitleWindow::setBackColor(int32_t color) {
  if (titleBar != nullptr) titleBar->setBackColor(color);
}

void aMessageBox::handleEvent(aEvent* e) {
  if (pointInside(e->x, e->y) != 0) button->handleEvent(e);
}
