#include "logistics/logdlg.h"

#include <cstdio>
#include <cstring>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Vfx/vfx.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "logistics/logistics.h"

LogDlgHooks logDlgHooks;

void logDialogDarken(lPort* port) { static_cast<Logistics*>(globalLogPtr)->darken(0, logisticDialogFadeTable, port); }
int32_t purchaseUp = 0;

namespace {
const char* const kReusableError = "Error initializing reusable dialog";

// The art file's name through artPath, as the original's sprintf of "%slogart\<name>".
void loadLogArt(lPort* port, const char* name) {
  char path[256];
  std::snprintf(path, sizeof path, "%slogart\\%s", artPath, name);
  port->init(path);
}

lPort* newLogArt(const char* name) {
  lPort* port = new lPort;
  loadLogArt(port, name);
  return port;
}

void freePort(lPort*& slot) {
  if (lPort* p = slot) {
    p->destroy();
    delete p;
    slot = nullptr;
  }
}

void freePortKeep(lPort* p) {
  p->destroy();
  delete p;
}

char* copyToHeap(const char* s) {
  const size_t n = std::strlen(s) + 1;
  char* out = static_cast<char*>(logisticsHeap->malloc(uint32_t(n)));
  std::memcpy(out, s, n);
  return out;
}

void drawChildren(aObject* o) {
  for (int32_t i = 0; i < o->numChildren; ++i) o->childList[i]->draw();
}

uint8_t* u8(char* s) { return reinterpret_cast<uint8_t*>(s); }
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006df240 LogDialogBox::init
void LogDialogBox::init(int32_t atX, int32_t atY, int32_t w, int32_t h) {
  twoButton = -1;
  spinner = -1;
  callbackRoutine = nullptr;
  overlay = nullptr;
  lPort* port = newLogArt("lspcb00.tga");
  lObject::init(atX, atY, w, h, nullptr, port);
  lPort* shown = displayPort;
  port->copyTo(shown->frame(), 0, 0, -1);
  lportValue = shown;
  SetTransparent(-1);
  ShowGUIWindow(0);
  backdrop = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006df330 LogDialogBox::destroy
void LogDialogBox::destroy() {
  freePort(backdrop);
  freePort(overlay);
  callbackRoutine = nullptr;
  lObject::destroy();
  freePort(lportValue);
}

// MCX.EXE 2.99.7.2601 @ 0x006df3d0 LogDialogBox::drawBackground
void LogDialogBox::drawBackground() {
  if (redraw != 0) {
    if (backdrop == nullptr) {
      lPort* shot = new lPort;
      backdrop = shot;
      lPort* shown = lportValue;
      shot->init(shown->width(), shown->height(), -1);
      VFX_pane_copy(events.screenWindow->frame(), x(), y(), shot->frame(), 0, 0, -1);
      if (logDlgHooks.darken) logDlgHooks.darken(backdrop);
      VFX_pane_wipe(backdrop->frame(), 0x10);
    }
    application->showCursor(0);
    logGenHooks.updateDisplay();
    application->showCursor(-1);
    redraw = 0;
  }
  lPort* shown = lportValue;
  // FIX (A): docs/fixes.md (LogDialogBox::drawBackground).
  if (backdrop) backdrop->copyTo(shown->frame(), 0, 0, -1);
  lPort* art = newLogArt("lspcb00.tga");
  art->copyTo(shown->frame(), 0, 0, -1);
  if (spinner == 0) {
    art->destroy();
    art->init(0xb, 0x11, -1);
    VFX_pane_wipe(art->frame(), 0xff);
    art->copyTo(shown->frame(), 0x91, 0x52, -1);
  } else {
    art->destroy();
    loadLogArt(art, "lspcb05.tga");
    VFX_pane_copy(art->frame(), 0, 0, shown->frame(), 0x92, 0x53, -1);
    art->destroy();
    loadLogArt(art, "lspcb06.tga");
    VFX_pane_copy(art->frame(), 0, 0, shown->frame(), 0x92, 0x5b, -1);
  }
  art->destroy();
  loadLogArt(art, "lspcb01.tga");
  art->copyTo(shown->frame(), 0x3f, 0x82, -1);
  if (twoButton != 0) {
    art->destroy();
    loadLogArt(art, "lspcb02.tga");
    art->copyTo(shown->frame(), 0x76, 0x82, -1);
  }
  if (overlay) overlay->copyTo(shown->frame(), 10, 0x1b, -1);
  freePortKeep(art);
}

// MCX.EXE 2.99.7.2601 @ 0x006df750 LogDialogBox::activate
void LogDialogBox::activate() {
  redraw = -1;
  freePort(backdrop);
  application->grab(this);
  bringToFront(0);
  drawBackground();
  ShowGUIWindow(-1);
}

// MCX.EXE 2.99.7.2601 @ 0x006df7c0 LogDialogBox::deactivate
void LogDialogBox::deactivate(int32_t result) {
  application->release();
  ShowGUIWindow(0);
  if (callbackRoutine) callbackRoutine(result);
}

// MCX.EXE 2.99.7.2601 @ 0x006df800 PurchaseDlg::init
void PurchaseDlg::init(int32_t kind, int32_t unitPrice, int32_t max, const char* titleText, const char* bodyText,
                       lPort* port) {
  if (max < 0) max = 199;
  amount = 1;
  type = kind;
  price = unitPrice;
  if (titleText == nullptr) {
    title = nullptr;
  } else {
    const size_t n = std::strlen(titleText) + 1;
    title = static_cast<char*>(::operator new(n));
    std::memcpy(title, titleText, n);
  }
  if (bodyText == nullptr) {
    text = nullptr;
  } else {
    const size_t n = std::strlen(bodyText) + 1;
    text = static_cast<char*>(::operator new(n));
    std::memcpy(text, bodyText, n);
  }
  if (overlay) freePortKeep(overlay);
  if (port == nullptr) {
    overlay = nullptr;
  } else {
    lPort* copy = new lPort;
    overlay = copy;
    copy->init(port->width(), port->height(), -1);
    VFX_pane_copy(port->frame(), 0, 0, copy->frame(), 0, 0, -1);
  }
  maxAmount = max;
  spinner = -(max != 1 ? 1 : 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006df9a0 PurchaseDlg::destroy
void PurchaseDlg::destroy() {
  if (text) {
    ::operator delete(text);
    text = nullptr;
  }
  if (title) {
    ::operator delete(title);
    title = nullptr;
  }
  LogDialogBox::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006df9f0 PurchaseDlg::handleEvent
void PurchaseDlg::handleEvent(aEvent* event) {
  const int32_t mx = event->x - globalX();
  const int32_t my = event->y - globalY();
  lPort* port = new lPort;
  auto place = [&](const char* name, int32_t atX, int32_t atY) {
    loadLogArt(port, name);
    port->copyTo(lportValue->frame(), atX, atY, -1);
  };
  switch (event->type) {
    case EVENT_LEFT_DOWN:
      if (mx < 0x40 || mx > 0x6e || my < 0x83 || my > 0x8e) {
        if (mx < 0x77 || mx > 0xa5 || my < 0x83 || my > 0x8e) {
          if (spinner == 0) break;
          if (mx < 0x92 || mx > 0x9a || my < 0x53 || my > 0x59) {
            if (spinner == 0 || mx < 0x92 || mx > 0x9a || my < 0x5b || my > 0x61 ||
                ((type & 1) != 0 && type != 5))
              break;
            drawBackground();
            place("lspcb09.tga", 0x92, 0x5b);
            purchaseUp = 0;
            application->AddTimer(this, 6, 200, 0, 0, 0);
            application->grab(this);
            const int32_t now = amount;
            if (now != 0) {
              logGenHooks.playSample(0xf);
              amount = now - 1;
              break;
            }
          } else {
            if ((type & 1) != 0 && type != 5) break;
            drawBackground();
            place("lspcb07.tga", 0x92, 0x53);
            purchaseUp = 1;
            application->AddTimer(this, 6, 200, 0, 0, 0);
            application->grab(this);
            if (amount < maxAmount) {
              const int32_t next = amount + 1;
              const int32_t cost = price * next;
              if (cost - ResourcePoints == 0 || cost < ResourcePoints) {
                logGenHooks.playSample(0xf);
                amount = next;
                break;
              }
            }
          }
          logGenHooks.playSample(0x33);
          break;
        }
        logGenHooks.playSample(0xf);
        place("lspcb04.tga", 0x76, 0x82);
        logGenHooks.updateDisplay();
        deactivate(0);
        break;
      }
      logGenHooks.playSample(0xf);
      place("lspcb03.tga", 0x3f, 0x82);
      logGenHooks.updateDisplay();
      deactivate(-1);
      break;
    case EVENT_LEFT_UP:
      drawBackground();
      application->RemoveTimer(this, 6);
      break;
    case EVENT_KEY_DOWN:
      if (event->key == 0xd) {
        if (twoButton != 0) {
          deactivate(-1);
          break;
        }
      } else if (event->key != 0x1b) {
        break;
      }
      deactivate(0);
      break;
    case EVENT_TIMER: {
      const int32_t now = amount;
      if (purchaseUp == 0) {
        if (now != 0) amount = now - 1;
        drawBackground();
        place("lspcb09.tga", 0x92, 0x5b);
      } else {
        if (now < maxAmount && now < 200) {
          const int32_t cost = price * (now + 1);
          if (cost - ResourcePoints == 0 || cost < ResourcePoints) amount = now + 1;
        }
        drawBackground();
        place("lspcb07.tga", 0x92, 0x53);
      }
      break;
    }
    default:
      break;
  }
  if (port) freePortKeep(port);
}

// MCX.EXE 2.99.7.2601 @ 0x006dfef0 PurchaseDlg::drawBackground
void PurchaseDlg::drawBackground() {
  LogDialogBox::drawBackground();
  uint8_t buffer[256];
  char* const text256 = reinterpret_cast<char*>(buffer);
  lPort* shown = lportValue;
  auto write = [&](aFont* font, int32_t atX, int32_t atY, uint8_t* s) {
    aFont::writeString(font, shown->frame(), atX, atY, s, -1);
  };
  cLoadString(thisInstance, 0x48, text256, 0xfe);
  write(guiFonts.medWhiteFont, 0x15, 0x47, buffer);
  cLoadString(thisInstance, 0x4b, text256, 0xfe);
  write(guiFonts.medWhiteFont, 0x91, 0x47, buffer);
  cLoadString(thisInstance, 0x49, text256, 0xfe);
  write(guiFonts.medWhiteFont, 0x15, 0x57, buffer);
  cLoadString(thisInstance, 0x4a, text256, 0xfe);
  write(guiFonts.medWhiteFont, 0x16, 0x6c, buffer);
  cLoadString(thisInstance, 0x4b, text256, 0xfe);
  write(guiFonts.medWhiteFont, 0x91, 0x6c, buffer);
  if (title) write(guiFonts.medWhiteFont, 0x2a, 0x20, u8(title));
  if (text) write(type == 3 ? guiFonts.medRedFont : guiFonts.medWhiteFont, 0x2a, 0x2e, u8(text));
  int32_t value = price;
  if (value < 0) value = -value;
  std::snprintf(text256, sizeof buffer, "%d", value);
  int32_t w = guiFonts.medBlackFont->width(buffer);
  write(guiFonts.medWhiteFont, 0x8e - w, 0x47, buffer);
  std::snprintf(text256, sizeof buffer, "%d", ResourcePoints - amount * price);
  w = guiFonts.medBlackFont->width(buffer);
  write(guiFonts.medWhiteFont, 0x8e - w, 0x6c, buffer);
  std::snprintf(text256, sizeof buffer, "%d", amount);
  w = guiFonts.medBlackFont->width(buffer);
  write(guiFonts.medWhiteFont, (0x11 - w) / 2 + 0x7e, 0x55, buffer);
  const char* file = nullptr;
  switch (type) {
    case 0: file = "lspcbm00.tga"; break;
    case 1: file = "lspcbm01.tga"; break;
    case 2: file = "lspcbp00.tga"; break;
    case 3: file = "lspcbp01.tga"; break;
    case 4: file = "lspcbc00.tga"; break;
    case 5: file = "lspcbc01.tga"; break;
    case 6: file = "lspcbv00.tga"; break;
    case 7: file = "lspcbv01.tga"; break;
    default: break;
  }
  if (file) std::snprintf(text256, sizeof buffer, "%slogart\\%s", artPath, file);
  lPort* art = new lPort;
  art->init(text256);
  art->copyTo(shown->frame(), 3, 3, -1);
  lportValue->copyTo(displayPort->frame(), x(), y(), -1);
  freePortKeep(art);
}

// MCX.EXE 2.99.7.2601 @ 0x006e0330 PurchaseDlg::activate
void PurchaseDlg::activate() {
  redraw = -1;
  freePort(backdrop);
  application->grab(this);
  bringToFront(0);
  drawBackground();
  ShowGUIWindow(-1);
}

// MCX.EXE 2.99.7.2601 @ 0x006e03a0 PurchaseDlg::deactivate
void PurchaseDlg::deactivate(int32_t result) {
  application->RemoveTimer(this, 6);
  application->release();
  ShowGUIWindow(0);
  if (purchaseCallback) purchaseCallback(result, amount);
}

// MCX.EXE 2.99.7.2601 @ 0x006e0420 ReusableDialog::init
int32_t ReusableDialog::init(int32_t, int32_t, int32_t, int32_t, const char*) {
  lPort* topPort = new lPort;
  top = topPort;
  uint32_t err = uint32_t(topPort->init("dbox_top.tga"));
  Assert(err == 0, err, kReusableError, nullptr);
  lPort* middlePort = new lPort;
  middle = middlePort;
  err = uint32_t(middlePort->init("dbox_middle.tga"));
  Assert(err == 0, err, kReusableError, nullptr);
  lPort* bottomPort = new lPort;
  bottom = bottomPort;
  err = uint32_t(bottomPort->init("dbox_bottom.tga"));
  Assert(err == 0, err, kReusableError, nullptr);
  const int32_t topW = topPort->width();
  const int32_t bottomH = bottomPort->height();
  const int32_t middleH = middlePort->height();
  const int32_t topH = topPort->height();
  const int32_t appW = application->width();
  err = uint32_t(lObject::init(appW / 2 - topW / 2, 200, topW, bottomH + middleH + topH, nullptr, nullptr));
  Assert(err == 0, err, kReusableError, nullptr);
  lDialogButton* first = new lDialogButton;
  button1 = first;
  err = uint32_t(first->init(0, 0, 0x3f, 0xe, nullptr));
  Assert(err == 0, err, kReusableError, nullptr);
  addChild(first);
  lDialogButton* second = new lDialogButton;
  button2 = second;
  err = uint32_t(second->init(0, 0, 0x3f, 0xe, nullptr));
  Assert(err == 0, err, kReusableError, nullptr);
  addChild(second);
  setTwoButton(0);
  ShowGUIWindow(0);
  setDepth(100);
  timeoutResult = 0;
  keepCallback = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e0790 ReusableDialog::destroy
void ReusableDialog::destroy() {
  freePort(top);
  freePort(middle);
  freePort(bottom);
  if (button1) {
    delete button1;
    button1 = nullptr;
  }
  if (button2) {
    delete button2;
    button2 = nullptr;
  }
  if (text) {
    logisticsHeap->free(text);
    text = nullptr;
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006e0880 ReusableDialog::draw
void ReusableDialog::draw() {
  int32_t y = 0;
  if (lPort* t = top) {
    t->copyTo(lport()->frame(), 0, 0, -1);
    y = t->height();
  }
  if (middleRows > 0) {
    lPort* m = middle;
    for (int32_t i = 0; i < middleRows; ++i) {
      if (m != nullptr) {
        m = middle;
        m->copyTo(lport()->frame(), 0, y, -1);
        y += m->height();
      }
    }
  }
  if (bottom) bottom->copyTo(lport()->frame(), 0, y, -1);
  int32_t lineY = top->height() + 2;
  if (text) {
    int32_t len = int32_t(std::strlen(text));
    uint8_t* p = u8(text);
    int32_t fit = guiFonts.medBlueFont->charactersToWidth(p, width() - 0x14, -1);
    if (fit == len) {
      aFont::writeString(guiFonts.medBlueFont, lportValue->frame(), 0xc, lineY, p, -1);
    } else {
      while (fit > 0 && fit <= len) {
        const uint8_t saved = p[fit];
        uint8_t* cut = p + fit;
        *cut = 0;
        aFont::writeString(guiFonts.medBlueFont, lportValue->frame(), 0xc, lineY, p, -1);
        *cut = saved;
        if (saved != 0) ++cut;
        len = int32_t(std::strlen(reinterpret_cast<char*>(cut)));
        fit = guiFonts.medBlueFont->charactersToWidth(cut, width() - 0x14, -1);
        lineY += 3 + guiFonts.medBlueFont->height();
        p = cut;
      }
    }
  }
  drawChildren(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006e0a70 ReusableDialog::handleEvent
void ReusableDialog::handleEvent(aEvent* event) {
  bool deactivateNow = false;
  int32_t result = 0;
  if (event->type == EVENT_KEY_DOWN) {
    if (event->key == 0xd) {
      button1->callback()->exec();
      deactivateNow = true;
      result = twoButton != 0 ? -1 : 0;
    } else if (event->key == 0x1b) {
      button1->callback()->exec();
      deactivateNow = true;
      result = 0;
    }
  } else if (event->type == EVENT_TIMER) {
    deactivateNow = true;
    result = timeoutResult;
  }
  if (deactivateNow) deactivate(result);
  if (application->grabbedObject() == this) {
    aObject* found = findObject(event->x, event->y);
    if (found != nullptr && found != this) {
      found->handleEvent(event);
      return;
    }
  }
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x006e0b20 ReusableDialog::activate
void ReusableDialog::activate() {
  application->grab(this);
  draw();
  const int32_t h = height();
  const int32_t w = width();
  moveTo(0x140 - w / 2, 0xf0 - h / 2, 0);
  ShowGUIWindow(-1);
  if (timeout > 0) application->AddTimer(this, 0, timeout, 0, 0, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006e0ba0 ReusableDialog::deactivate
void ReusableDialog::deactivate(int32_t result) {
  application->release();
  ShowGUIWindow(0);
  // FIX (A): docs/fixes.md (ReusableDialog::deactivate).
  if (callbackRoutine) callbackRoutine(result);
  if (keepCallback != 0) {
    keepCallback = 0;
    return;
  }
  callbackRoutine = nullptr;
  button1->callback()->setExec(nullptr);
  button2->callback()->setExec(nullptr);
  application->RemoveTimer(this, 0);
  timeout = 0;
  timeoutResult = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e0c50 ReusableDialog::setText
void ReusableDialog::setText(const char* newText) {
  if (text) logisticsHeap->free(text);
  int32_t size = int32_t(std::strlen(newText) + 1);
  text = copyToHeap(newText);
  uint8_t* p = u8(text);
  int32_t fit = guiFonts.medBlueFont->charactersToWidth(p, width() - 0x14, -1);
  int32_t rows = 1;
  while (fit >= 1 && size - 1 > fit) {
    p = p + fit + 1;
    ++rows;
    size = int32_t(std::strlen(reinterpret_cast<char*>(p)) + 1);
    fit = guiFonts.medBlueFont->charactersToWidth(p, width() - 0x14, -1);
  }
  middleRows = (rows + 1) / 2;
  const int32_t middleH = middle->height();
  const int32_t bottomH = bottom->height();
  const int32_t topH = top->height();
  resize(width(), middleH * ((rows + 1) / 2) + bottomH + topH);
  setTwoButton(twoButton);
}

// MCX.EXE 2.99.7.2601 @ 0x006e0d90 ReusableDialog::setTwoButton
void ReusableDialog::setTwoButton(int32_t on) {
  twoButton = on;
  const int32_t atY = height() - 0x17;
  if (twoButton != 0) {
    lDialogButton* second = button2;
    second->ShowGUIWindow(-1);
    second->moveTo(0x68, atY, 0);
    button1->moveTo(0x23, atY, 0);
    return;
  }
  button2->ShowGUIWindow(0);
  button1->moveTo(0x68, atY, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006e0e20 lDialogButton::init
int32_t lDialogButton::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  held = 0;
  result = 0;
  return lButton::init(atX, atY, w, h, name);
}

// MCX.EXE 2.99.7.2601 @ 0x006e0e50 lDialogButton::draw
void lDialogButton::draw() {
  lPort* picture = nullptr;
  if (disabled == 0) {
    picture = held == 0 ? upPicture : downPicture;
  } else {
    picture = grayPicture;
  }
  if (picture) {
    picture->copyTo(lportValue->frame(), 0, 0, -1);
    lObject::draw();
    return;
  }
  VFX_pane_wipe(lportValue->frame(), backColorValue);
  lObject::draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006e0f30 lDialogButton::handleEvent
void lDialogButton::handleEvent(aEvent* event) {
  if (disabled != 0) return;
  if (event->type == EVENT_LEFT_DOWN) {
    held = -1;
    draw();
    held = 0;
    logGenHooks.updateDisplay();
    logGenHooks.playSample(0x34);
    callback()->exec();
    static_cast<ReusableDialog*>(parent)->deactivate(result);
  }
  if (eventRoutine) eventRoutine(this, event);
}

// MCX.EXE 2.99.7.2601 @ 0x006e0fd0 RefitDialog::setText
void RefitDialog::setText(const char* newText) {
  if (text) logisticsHeap->free(text);
  text = copyToHeap(newText);
  int32_t count = 7;
  lineCount = 0;
  while (char* comma = std::strchr(text, ',')) {
    ++count;
    *comma = '.';
  }
  middleRows = count / 2;
  lineCount = count - 6;
  std::memcpy(text, newText, std::strlen(newText) + 1);
  const int32_t middleH = middle->height();
  const int32_t rows = middleRows;
  const int32_t bottomH = bottom->height();
  const int32_t topH = top->height();
  resize(width(), middleH * rows + bottomH + topH);
  ReusableDialog::setTwoButton(twoButton);
  drawn = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e1100 RefitDialog::draw
void RefitDialog::draw() {
  if (drawn != 0) return;
  lPort* t = top;
  int32_t y = 0;
  if (t) {
    t->copyTo(lport()->frame(), 0, 0, -1);
    y = t->height();
  }
  if (middleRows > 0) {
    lPort* m = middle;
    for (int32_t i = 0; i < middleRows; ++i) {
      if (m != nullptr) {
        m = middle;
        m->copyTo(lport()->frame(), 0, y, -1);
        y += m->height();
      }
    }
  }
  if (bottom) bottom->copyTo(lport()->frame(), 0, y, -1);
  char line[256];
  y = top->height();
  cLoadString(thisInstance, 0x54, line, 0xfe);
  y = wrapText(line, y + 2);
  int32_t lineY = y + 3 + guiFonts.medBlueFont->height();
  if (text) {
    drawn = -1;
    int32_t n = lineCount;
    char* p = text;
    if (n > 0) {
      do {
        char* comma = std::strchr(p, ',');
        if (comma) *comma = '\0';
        aFont::writeString(guiFonts.medBlueFont, lportValue->frame(), 0x14, lineY, u8(p), -1);
        lineY += 3 + guiFonts.medBlueFont->height();
        if (comma) p = comma + 1;
      } while (--n != 0);
    }
  }
  const int32_t fh = guiFonts.medBlueFont->height();
  cLoadString(thisInstance, 0x62, line, 0xfe);
  wrapText(line, lineY + 3 + fh);
  drawChildren(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006e12f0 RefitDialog::wrapText
int32_t RefitDialog::wrapText(char* line, int32_t y) {
  const int32_t len = int32_t(std::strlen(line));
  int32_t fit = guiFonts.medBlueFont->charactersToWidth(u8(line), width() - 0x14, -1);
  if (fit == len) {
    aFont::writeString(guiFonts.medBlueFont, lportValue->frame(), 0xc, y, u8(line), -1);
    return y;
  }
  while (fit > 0) {
    char* cut = line + fit;
    const char saved = *cut;
    *cut = '\0';
    aFont::writeString(guiFonts.medBlueFont, lportValue->frame(), 0xc, y, u8(line), -1);
    // FIX (A): docs/fixes.md (RefitDialog::wrapText).
    if (saved == '\0') {
      y += 3 + guiFonts.medBlueFont->height();
      break;
    }
    *cut = ' ';
    line = cut + 1;
    fit = guiFonts.medBlueFont->charactersToWidth(u8(line), width() - 0x14, -1);
    y += 3 + guiFonts.medBlueFont->height();
  }
  return y;
}

// MCX.EXE 2.99.7.2601 @ 0x006e13d0 RefitDialog::init
int32_t RefitDialog::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  drawn = 0;
  return ReusableDialog::init(atX, atY, w, h, name);
}

// MCX.EXE 2.99.7.2601 @ 0x0072a310 (Mission::init's dialog, to 0x0072a3c7)
void logLobbyFailedDialog(ReusableDialog* dialog, const char* text) {
  dialog->setText(text);
  dialog->setTwoButton(0);
  dialog->button1->callback()->setExec(CancelToMPlayer);
  dialog->button1->setUpPicture("bh_okay.tga");
  dialog->button1->setDownPicture("bg_okay.tga");
  dialog->button1->disabled = 0;
  dialog->button1->draw();
  dialog->activate();
}
