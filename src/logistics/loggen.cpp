#include "logistics/loggen.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "network/multplyr.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "Color/Color.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/win32file.h"
#include "Lib/aError.h"
#include "Sound/soundsys.h"
#include "Vfx/vfx.h"
#include "crt/ftol.h"
#include "fixes/fixes.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/winput.h"
#include "logistics/lport.h"
#include "mission/mission.h"
#include "mission/scenario.h"

int32_t logPlaySample(uint32_t bite) { return soundSystem->playDigitalSample(bite, 1, nullptr, 0, 0); }
int32_t logUpdateDisplay() { return UpdateDisplay(0, 0, 0, 0, 0); }
void logActivatePalette(const uint8_t* rgb, int32_t first, int32_t count) { application->activatePalette(rgb, first, count); }
void logActivateGamePalette(int32_t a, int32_t b) { gamePalette->activate(a, b); }

LogGenHooks logGenHooks;

// FIX (B): docs/fixes.md (ConnectScreen)
LogHoverTip logHoverTip;
void logHoverTipShow(lButton* button, int32_t show) {
  if (button == nullptr || button != logHoverTip.button) return;
  for (lTextObject* line : logHoverTip.lines) {
    if (line == nullptr) continue;
    line->ShowGUIWindow(show);
    if (show != 0) line->draw();
  }
}
LogisticsFields logFields;
GenericScreenCallbacks genericScreenCallbacks;
SplashHooks splashHooks;
lPort* MCSplashScreen::genericPort = nullptr;
char MCSplashScreen::genericPortFileName[0x100] = {};
int32_t MCSplashScreen::instanceCount = 0;
int32_t LoadingSolo = 0;
const char* EmptyFile = "";
uint32_t deletedSessions[64][4] = {};
int32_t nextDeletedSession = 0;

namespace {
aFont* fontAt(int32_t i) { return (&guiFonts.fonts[0][0])[i]; }

int32_t lineColor(uint8_t c) {
  switch (c) {
    case 0x0b: return 3;
    case 0x0c: return 4;
    case 0x10: return 0;
    case 0x19: return 5;
    case 0x1f: return 6;
    case 0xef: return 1;
    case 0xf2: return 2;
    default: return 7;
  }
}

void freeLPort(lPort*& slot) {
  if (lPort* p = slot) {
    p->destroy();
    delete p;
    slot = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e4600 (lButton::setUpPicture; the same in 0x006e46f0, 0x006e47b0, 0x006e4870)
int32_t loadPicture(lPort*& slot, const char* fileName) {
  freeLPort(slot);
  lPort* port = new lPort;
  slot = port;
  const int32_t error = port ? port->init(fileName) : 3;
  if (error != 0 && port) {
    port->lPort::destroy();
    delete port;
    slot = nullptr;
  }
  return error;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006e4b30 lCallback::operator_new
void* lCallback::operator new(size_t size) noexcept { return heapObjectNew(logisticsHeap, size, 0x10); }
// MCX.EXE 2.99.7.2601 @ 0x006e4b50 lCallback::operator_delete
void lCallback::operator delete(void* block) { heapObjectDelete(logisticsHeap, block); }

// ---------------------------------------------------------------- lButton
// MCX.EXE 2.99.7.2601 @ 0x006e4420 lButton::init
int32_t lButton::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  const int32_t error = lObject::init(atX, atY, w, h, name, nullptr);
  if (error != 0) return error;
  callbackValue = new lCallback;
  upPicture = nullptr;
  downPicture = nullptr;
  grayPicture = nullptr;
  overPicture = nullptr;
  disabled = 0;
  over = 0;
  pressed = 0;
  backColorValue = 0;
  clickSound = 0xf;
  enterSound = 0xffffffff;
  VFX_pane_wipe(lportValue->frame(), 0);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e44e0 lButton::destroy
void lButton::destroy() {
  freeLPort(upPicture);
  freeLPort(downPicture);
  freeLPort(grayPicture);
  freeLPort(overPicture);
  if (lCallback* c = callbackValue) {
    c->destroy();
    c->~lCallback();
    lCallback::operator delete(c);
    callbackValue = nullptr;
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006e4600 lButton::setUpPicture
int32_t lButton::setUpPicture(const char* fileName) {
  const int32_t error = loadPicture(upPicture, fileName);
  if (error != 0) return error;
  backColorValue = 0xff;
  resize(upPicture->width(), upPicture->height());
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e46f0 lButton::setOverPicture
int32_t lButton::setOverPicture(const char* fileName) { return loadPicture(overPicture, fileName); }
// MCX.EXE 2.99.7.2601 @ 0x006e47b0 lButton::setGrayPicture
int32_t lButton::setGrayPicture(const char* fileName) { return loadPicture(grayPicture, fileName); }
// MCX.EXE 2.99.7.2601 @ 0x006e4870 lButton::setDownPicture
int32_t lButton::setDownPicture(const char* fileName) { return loadPicture(downPicture, fileName); }

// MCX.EXE 2.99.7.2601 @ 0x006e4930 lButton::handleEvent
void lButton::handleEvent(aEvent* event) {
  if (event->type == 1) {
    if (disabled == 0) {
      pressed = -1;
      logGenHooks.playSample(clickSound);
      draw();
      logGenHooks.updateDisplay();
      callbackValue->exec();
    } else {
      logGenHooks.playSample(0x33);
    }
  }
  if (disabled == 0 && eventRoutine != nullptr) eventRoutine(this, event);
}

// MCX.EXE 2.99.7.2601 @ 0x006e49d0 lButton::draw
void lButton::draw() {
  lPort* picture;
  if (disabled == 0) {
    if (pressed == 0 && (application->grabbedObject() != this || application->currentObject() != this)) {
      picture = over == 0 ? upPicture : overPicture;
    } else {
      picture = downPicture;
      pressed = 0;
    }
  } else {
    picture = grayPicture;
  }
  if (picture != nullptr) {
    picture->copyTo(lportValue->frame(), 0, 0, 0);
  } else {
    VFX_pane_wipe(lportValue->frame(), backColorValue);
  }
  lObject::draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006e4af0 lButton::enter
void lButton::enter() {
  if (disabled == 0) {
    over = -1;
    logGenHooks.playSample(enterSound);
    draw();
  } else {
    logHoverTipShow(this, 1);  // FIX (B): docs/fixes.md (ConnectScreen)
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e0690 lButton::leave
void lButton::leave() {
  logHoverTipShow(this, 0);  // FIX (B): docs/fixes.md (ConnectScreen)
  if (over != 0) {
    over = 0;
    draw();
  }
}

// ---------------------------------------------------------------- lTextObject
// MCX.EXE 2.99.7.2601 @ 0x006e1400 lTextObject::destroy
void lTextObject::destroy() {
  lObject::destroy();
  bufferSize = 0;
  logisticsHeap->free(buffer);
  buffer = nullptr;
  logisticsHeap->free(original);
  original = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006e1460 lTextObject::draw
void lTextObject::draw() {
  aPort* p = lportValue;
  VFX_pane_wipe(p->frame(), backColorValue);
  blink = -1;
  aFont::writeString(font, p->frame(), 1, 1, reinterpret_cast<uint8_t*>(buffer), -1);
}

// MCX.EXE 2.99.7.2601 @ 0x006e14b0 lTextObject::display
void lTextObject::display() {
  if (cursor >= 0 && cursor < bufferSize) {
    VFX_line_draw(lportValue->frame(), cursorX, 0, cursorX, height(), 0, blink != 0 ? 0x10 : 0x1f);
  }
  lObject::display();
}

// MCX.EXE 2.99.7.2601 @ 0x006e1520 lTextObject::setCursorPos
void lTextObject::setCursorPos(int32_t position) {
  cursor = position;
  const char saved = buffer[position];
  buffer[position] = '\0';
  const int32_t w = font->width(reinterpret_cast<uint8_t*>(buffer));
  buffer[position] = saved;
  cursorX = w + 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006e1570 lTextObject::isValid
int32_t lTextObject::isValid(char c) {
  switch (type) {
    case 0:
      if (c < ' ') return 0;
      if (c > '~') return 0;
      return -1;
    case 2: return -1;
    case 1:
      if (c > '/' && c < ':') return -1;
      return 0;
    case 3:
      if (c > '1' && c < '7') return -1;
      return 0;
    default: return 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e15e0 lTextObject::handleEvent
void lTextObject::handleEvent(aEvent* event) {
  switch (event->type) {
    case 1:
      application->setText(this);
      aObject::handleEvent(event);
      return;
    case 10:
      if (type != -1) {
        const uint8_t key = event->key;
        if (key == 0x8) {
          if (length != 0) {
            int32_t at;
            if (std::strcmp(buffer, original) == 0) {
              at = 0;
              // FIX (A): docs/fixes.md (lTextObject::handleEvent): initBuffer leaves length, so it can pass the buffer.
              std::memset(buffer, 0, size_t(std::min(length, bufferSize)));
              length = 0;
            } else {
              // FIX (A): docs/fixes.md (lTextObject::handleEvent).
              if (length - 1 < bufferSize) buffer[length - 1] = 0;
              at = cursor - 1;
              length--;
            }
            setCursorPos(at);
            draw();
          }
        } else {
          if (key == 0xd) {
            aEvent sent;
            sent.clear();
            sent.type = 0x1e;
            sent.wParam = 5;
            parent->handleEvent(&sent);
            aObject::handleEvent(event);
            return;
          }
          if (key == 0x1b) {
            if (logGenHooks.cancel) logGenHooks.cancel();
            aObject::handleEvent(event);
            return;
          }
          if (length + 1 < bufferSize && isValid(char(key)) != 0) {
            buffer[length] = char(key);
            length++;
            setCursorPos(cursor + 1);
            draw();
            aObject::handleEvent(event);
            return;
          }
        }
      }
      break;
    case 0x10: {
      aEvent sent;
      sent.clear();
      sent.type = 0x1e;
      sent.wParam = 5;
      parent->handleEvent(&sent);
      aObject::handleEvent(event);
      return;
    }
    case 0x13:
      if (event->wParam == 0) {
        blink = blink == 0 ? 1 : 0;
        aObject::handleEvent(event);
        return;
      }
      break;
    case 0x1e:
      if (event->wParam == 7) {
        application->AddTimer(this, 0, int32_t(logGenHooks.caretBlinkTime ? logGenHooks.caretBlinkTime() : 530), 0, 0,
                              0);
        if (clearOnFocus != 0 && std::strcmp(buffer, EmptyFile) == 0) {
          std::memset(buffer, 0, size_t(uint32_t(length)));
          length = 0;
          setCursorPos(0);
          draw();
          aObject::handleEvent(event);
          return;
        }
      } else if (event->wParam == 8) {
        application->RemoveTimer(this, 0);
        blink = -1;
        aObject::handleEvent(event);
        return;
      }
      break;
    default: break;
  }
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x006e1930 lTextObject::initBuffer
void lTextObject::initBuffer(int32_t size, int32_t newType) {
  if (bufferSize != 0) {
    logisticsHeap->free(buffer);
    buffer = nullptr;
    logisticsHeap->free(original);
    original = nullptr;
    bufferSize = 0;
  }
  if (size != 0) {
    bufferSize = size;
    buffer = static_cast<char*>(logisticsHeap->malloc(uint32_t(size)));
    original = static_cast<char*>(logisticsHeap->malloc(uint32_t(size)));
  }
  if (buffer) std::memset(buffer, 0, size_t(uint32_t(bufferSize)));
  if (original) std::memset(original, 0, size_t(uint32_t(bufferSize)));
  type = newType;
}

// MCX.EXE 2.99.7.2601 @ 0x006e1a20 lTextObject::setStringBuffer
int32_t lTextObject::setStringBuffer(const char* text) {
  const int32_t len = int32_t(std::strlen(text));
  int32_t result;
  int32_t at;
  if (len < bufferSize) {
    std::memcpy(buffer, text, size_t(len) + 1);
    std::memcpy(original, text, size_t(len) + 1);
    length = len;
    at = len;
    result = 0;
  } else {
    std::strncpy(buffer, text, size_t(bufferSize - 1));
    std::strncpy(original, text, size_t(bufferSize - 1));
    at = bufferSize - 1;
    result = -1;
  }
  setCursorPos(at);
  draw();
  return result;
}

// ---------------------------------------------------------------- lScrollTextObject
// MCX.EXE 2.99.7.2601 @ 0x006e6260 LogPaintScrollTab
void LogPaintScrollTab(aObject* tab) {
  const int32_t w = tab->width();
  const int32_t h = tab->height();
  PANE* p = static_cast<lObject*>(tab)->lport()->frame();
  VFX_pane_wipe(p, 0x1a);
  VFX_line_draw(p, 0, 0, w - 2, 0, 0, 0x1f);
  VFX_line_draw(p, 0, 0, 0, h - 2, 0, 0x1f);
  VFX_line_draw(p, w - 1, 0, w - 1, h - 1, 0, 0x16);
  VFX_line_draw(p, 0, h - 1, w - 1, h - 1, 0, 0x16);
}

// MCX.EXE 2.99.7.2601 @ 0x006e62f0 LogScrollTabEventHandler
void LogScrollTabEventHandler(aObject* tab, aEvent* e) {
  switch (e->type) {
    case EVENT_LEFT_DOWN:
      application->grab(tab);
      tab->startDrag(0, e->y - tab->globalY());
      break;
    case EVENT_LEFT_UP:
      application->release();
      tab->stopDrag();
      break;
    case EVENT_MOUSE_MOVE: {
      if (!application->grabbedObject()) break;
      // FIX (A) and FIX (bug) (the switch): docs/fixes.md (LogScrollTabEventHandler).
      if (!mcfix::bugFixes()) break;
      auto* box = dynamic_cast<lScrollTextObject*>(tab->parent);
      if (!box) break;
      const int32_t y = e->y - box->y() - tab->dragStartY();
      tab->moveTo(tab->x(), y, 0);
      if (tab->y() < 0xf) tab->moveTo(tab->x(), 0xf, 0);
      if (tab->y() > -0x10 - box->tab->height() + box->height()) {
        tab->moveTo(tab->x(), -0x10 - box->tab->height() + box->height(), 0);
      }
      box->CalcFirstPixel(tab->y() - 0xf);
      break;
    }
    default: break;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e6440 lScrollTextObject::init
int32_t lScrollTextObject::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  const int32_t error = lObject::init(atX, atY, w, h, nullptr, nullptr);
  if (error != 0) return error;
  lObject* bar = new lObject;
  tab = bar;
  if (bar == nullptr) Fatal(0, "Not enough memory for scrollbar tab.", nullptr);
  const int32_t barError = bar->init(0, 0, 9, h - 0x1e, nullptr, nullptr);
  if (barError != 0) return barError;
  bar->moveTo(width() + 2, 0xf, 0);
  bar->setDepth(100);
  addChild(bar);
  bar->ShowGUIWindow(-1);
  bar->setEventRoutine(LogScrollTabEventHandler);
  bar->setPaintRoutine(LogPaintScrollTab);
  bar->setDepth(1);
  textBuffer = static_cast<char*>(logisticsHeap->malloc(0x1001));
  if (textBuffer == nullptr) Fatal(0, "Not enough memory for text.", nullptr);
  std::memset(textBuffer, 0, 0x1000);
  fontSize = 0;
  lines = 0;
  textLength = 0;
  firstPixel = 0;
  tab->ShowGUIWindow(-1);
  scrolling = -1;
  for (int32_t i = 0; i < 4; ++i) {
    highlightLine[i] = -1;
    highlightColor[i] = 0xff;
  }
  if (name == nullptr) {
    scrolling = 0;
  } else {
    Print(name, 0x1f);
  }
  tabColumn = -1;
  PositionScrollTab();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e65f0 lScrollTextObject::destroy
void lScrollTextObject::destroy() {
  if (lObject* bar = tab) {
    bar->destroy();
    delete bar;
    tab = nullptr;
  }
  if (textBuffer != nullptr) {
    logisticsHeap->free(textBuffer);
    textBuffer = nullptr;
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006e6650 lScrollTextObject::draw
void lScrollTextObject::draw() {
  int32_t y = 2;
  auto* s = reinterpret_cast<uint8_t*>(textBuffer);
  const int32_t lineHeight = fontAt(fontSize)->height() + 4;
  VFX_pane_wipe(lportValue->frame(), 0x10);
  for (int32_t i = 0; i < 4; ++i) {
    const int32_t line = highlightLine[i];
    if (line != -1 && line < line + 1) {
      PANE box = *lportValue->frame();
      box.x0 = 0;
      box.y0 = line * lineHeight;
      box.x1 = width();
      box.y1 = (line + 1) * lineHeight;
      VFX_pane_wipe(&box, highlightColor[i]);
    }
  }
  while (s && *s) {
    const uint8_t c = *s;
    int32_t parts = 0;
    s++;
    int32_t x = 2;
    if (auto* t = reinterpret_cast<uint8_t*>(std::strchr(reinterpret_cast<char*>(s), 9))) {
      if (tabColumn < 0) {
        *t = ' ';
      } else {
        *t = '\n';
        parts = 1;
      }
    }
    const int32_t color = lineColor(c);
    do {
      aFont::writeStringToNewline(fontAt(color * 3 + fontSize), lportValue->frame(), x, y, s);
      s = reinterpret_cast<uint8_t*>(std::strchr(reinterpret_cast<char*>(s), '\n'));
      if (parts > 0) {
        if (s) *s = 9;
        x = tabColumn;
      }
      parts--;
      if (s) s++;
    } while (parts >= 0 && s);
    y += lineHeight;
  }
  for (int32_t i = 0; i < numChildren; i++) childList[i]->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006e6990 lScrollTextObject::display
void lScrollTextObject::display() {
  if (showing == 0) return;
  if (IsHidden() != 0 && slide == 0) return;
  if (lportValue != nullptr) {
    VFX_pane_copy(lportValue->frame(), 0, 0, frameValue, 0, scrolling == 0 ? 0 : -firstPixel, -1);
  }
  for (int32_t i = 0; i < numChildren; i++) childList[i]->display();
}

// MCX.EXE 2.99.7.2601 @ 0x006e6a20 lScrollTextObject::resize
void lScrollTextObject::resize(int32_t w, int32_t h) {
  const int32_t fontHeight = fontAt(fontSize)->height();
  if (w <= 0 || h <= 0 || (w == widthValue && h == heightValue)) return;
  widthValue = w;
  heightValue = h;
  frameValue->x1 = frameValue->x0 - 1 + w;
  frameValue->y1 = frameValue->y0 - 1 + h;
  int32_t portHeight = h;
  if (scrolling != 0) {
    const int32_t content = int32_t(lines) * (fontHeight + 4);
    if (content > h) portHeight = content;
  }
  lportValue->resize(w, portHeight);
  tab->moveTo(w + 2, tab->y(), 0);
  PositionScrollTab();
}

// MCX.EXE 2.99.7.2601 @ 0x006e6ad0 lScrollTextObject::ResetPortSize
void lScrollTextObject::ResetPortSize() {
  if (scrolling == 0) return;
  int32_t portHeight = (fontAt(fontSize)->height() + 4) * int32_t(lines);
  if (portHeight <= lportValue->height()) portHeight = lportValue->height();
  lportValue->resize(lportValue->width(), portHeight);
}

// MCX.EXE 2.99.7.2601 @ 0x006e6b60 lScrollTextObject::Print
void lScrollTextObject::Print(const char* line, uint8_t color) {
  const int32_t at = textLength;
  char* buffer = textBuffer;
  const int32_t fontHeight = fontAt(fontSize)->height();
  if (0x1000 - at <= 2) return;
  buffer[at] = char(color);
  char* dest = buffer + at + 1;
  const int32_t next = at + 1;
  textLength = next;
  if (!line && 0x1000 - next > 2) {
    lines++;
    textLength = at + 2;
    textBuffer[at + 1] = '\n';
    return;
  }
  // FIX (A): docs/fixes.md (aScrollTextObject::Print): a null line with no room left takes the length of nothing.
  if (!line) return;
  if (int32_t(std::strlen(line)) + next < 0x1001) {
    std::snprintf(dest, size_t(0x1002 - next), "%s\n", line);
    textLength = int32_t(std::strlen(line)) + 1 + next;
  } else {
    std::strncpy(dest, line, size_t(0x1000 - next));
    textBuffer[0x1000] = 0;
  }
  lines++;
  const int32_t contentHeight = int32_t(lines) * (fontHeight + 4);
  if (scrolling != 0) {
    const int32_t portHeight = lportValue->height();
    if (contentHeight - portHeight != 0 && portHeight <= contentHeight) {
      lportValue->resize(lportValue->width(), contentHeight);
    }
  }
  PositionScrollTab();
}

// MCX.EXE 2.99.7.2601 @ 0x006e6cb0 lScrollTextObject::PrintWrapped
void lScrollTextObject::PrintWrapped(char* s, uint8_t color, int32_t maxWidth) {
  if (maxWidth == -1) maxWidth = width();
  while (s) {
    aFont* f = fontAt(fontSize);
    char* cut = nullptr;
    if (f->width(reinterpret_cast<uint8_t*>(s)) > maxWidth - 6 && (cut = std::strrchr(s, ' ')) != nullptr) {
      *cut = 0;
      char* last = cut;
      while (f->width(reinterpret_cast<uint8_t*>(s)) > maxWidth - 6) {
        cut = std::strrchr(s, ' ');
        *last = ' ';
        if (!cut) break;
        *cut = 0;
        last = cut;
      }
      if (cut) cut = last;
    }
    Print(s, color);
    if (!cut) return;
    s = cut + 1;
    *cut = ' ';
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e6d80 lScrollTextObject::Clear
void lScrollTextObject::Clear() {
  firstPixel = 0;
  textLength = 0;
  lines = 0;
  std::memset(textBuffer, 0, 0x1000);
  for (int32_t& line : highlightLine) line = -1;
  draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006e6dd0 lScrollTextObject::CalcFirstPixel
void lScrollTextObject::CalcFirstPixel(int32_t tabY) {
  const int32_t track = (-0x1e - tab->height()) + height();
  const int32_t portHeight = lportValue->height();
  const int32_t extra = portHeight - height();
  if (scrolling != 0 && track > 0 && extra > 0) {
    firstPixel = extra * tabY / track;
    return;
  }
  firstPixel = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e6e50 lScrollTextObject::PositionScrollTab
void lScrollTextObject::PositionScrollTab() {
  if (application->grabbedObject() == tab) return;
  const int32_t track = height() - 0x1e;
  const int32_t extra = lportValue->height() - height();
  if (extra == 0) {
    tab->ShowGUIWindow(0);
    return;
  }
  const float boxHeight = float(height());
  int32_t tabHeight = crt_ftol(double(boxHeight) / double(lportValue->height()) * double(track));
  if (tabHeight < 3) tabHeight = 3;
  tab->ShowGUIWindow(-1);
  tab->resize(tab->width(), tabHeight);
  tab->moveTo(tab->x(), (track - tabHeight) * firstPixel / extra + 0xf, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006e6f70 lScrollTextObject::ReceiveClick
void lScrollTextObject::ReceiveClick(int32_t which, int32_t atY) {
  if (height() == lportValue->height()) return;
  int32_t step = fontAt(fontSize)->height() + 4;
  if (which == -1) {
    firstPixel -= step;
    if (firstPixel < 0) firstPixel = 0;
  } else {
    if (which == 0) {
      if (atY < tab->y()) {
        firstPixel -= height();
        if (firstPixel < 0) firstPixel = 0;
        PositionScrollTab();
        draw();
        return;
      }
      if (atY <= tab->bottom()) {
        PositionScrollTab();
        draw();
        return;
      }
      step = height();
    } else if (which != 1) {
      PositionScrollTab();
      draw();
      return;
    }
    firstPixel += step;
    if (lportValue->height() - height() < firstPixel) firstPixel = lportValue->height() - height();
  }
  PositionScrollTab();
  draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006e7090 lScrollTextObject::getTextLine
int32_t lScrollTextObject::getTextLine(int32_t line, char* out, int32_t size) {
  char* p = textBuffer;
  if (line > -1) {
    while (p != nullptr) {
      line--;
      if (*p == '\0' || line < 1) {
        if (*p == '\0') return 0;
        if (out != nullptr && size > 0) {
          std::strncpy(out, p + 1, size_t(size - 1));
          if (char* newline = std::strchr(out, '\n')) *newline = '\0';
          out[size - 1] = '\0';
        }
        return -1;
      }
      p = std::strchr(p + 1, '\n');
      if (p != nullptr) p++;
    }
  }
  return 0;
}

// ---------------------------------------------------------------- GameList
// MCX.EXE 2.99.7.2601 @ 0x006e7110 GameList::init
int32_t GameList::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  numGames = -1;
  selected = -1;
  const int32_t result = lScrollTextObject::init(atX, atY, w, h, name);
  tabColumn = 0x73;
  highlightColor[0] = 0x14;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006e7270 IsSessionDeleted
bool IsSessionDeleted(const uint32_t guid[4]) {
  for (int32_t i = 0; i < nextDeletedSession; ++i) {
    if (std::memcmp(guid, deletedSessions[i], 16) == 0) return true;
  }
  return false;
}

// MCX.EXE 2.99.7.2601 @ 0x006e7160 GameList::draw
void GameList::draw() {
  firstPixel = 0;
  textLength = 0;
  lines = 0;
  for (int32_t& line : highlightLine) line = -1;
  std::memset(textBuffer, 0, 0x1000);
  SessionManager* manager = networkSessionManager();  // FIX (A): docs/fixes.md (networkSessionManager).
  if (manager != nullptr) {
    for (int32_t i = 0; i < numGames; ++i) {
      FIDPSession* session = manager->FindMatchingSession(reinterpret_cast<const LinkUpGuid*>(guids[i]));
      if (session == nullptr) continue;
      char text[256];
      const int32_t free = int32_t(session->desc.dwMaxPlayers - session->desc.dwCurrentPlayers);
      if (free == 0) {
        std::snprintf(text, sizeof text, "%s\tFULL", session->desc.lpszSessionNameA);
      } else {
        std::snprintf(text, sizeof text, "%s\t%d", session->desc.lpszSessionNameA, free);
      }
      if (i == selected) {
        Print(text, 0x1f);
        highlightLine[0] = i;
      } else {
        Print(text, 0xc);
      }
    }
  }
  lScrollTextObject::draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006e72c0 GameList::handleEvent
void GameList::handleEvent(aEvent* event) {
  if (event->type == 1) {
    const int32_t fontHeight = fontAt(fontSize)->height();
    const int32_t atX = event->x - globalX();
    const int32_t gy = globalY();
    const int32_t atY = firstPixel + event->y - gy;
    int32_t row = 0;
    int32_t top = 0;
    for (;; ++row, top += fontHeight + 4) {
      if (numGames <= row) return;
      if (atX >= 1 && atX < width() - 0xd && atY >= top && atY < top + fontHeight + 4) break;
    }
    if (row < numGames) {
      selected = row;
      std::memcpy(selectedGuid, guids[row], 16);
    }
    draw();
    aEvent sent;
    sent.type = 0x1e;
    sent.wParam = 3;
    sent.lParam = row;
    parent->handleEvent(&sent);
  } else if (event->type == 0x13) {
    numGames = 0;
    SessionManager* manager = networkSessionManager();
    if (manager != nullptr) {
      FLinkedList<FIDPSession>* sessions = manager->GetSessions();
      for (FLink<FIDPSession>* link = sessions->head; link != nullptr && link->data != nullptr; link = link->next) {
        FIDPSession* session = link->data;
        const auto* guid = reinterpret_cast<const uint32_t*>(&session->desc.guidInstance);
        if (IsSessionDeleted(guid)) break;
        if (manager->GetPlayers(session)->count < 1) {
          // FIX (A): docs/fixes.md (GameList::handleEvent): the 64 entries the lists hold.
          if (nextDeletedSession < 64) std::memcpy(deletedSessions[nextDeletedSession++], guid, 16);
        } else if (numGames < 64) {
          std::memcpy(guids[numGames++], guid, 16);
        }
        Assert(1, 0, nullptr);
      }
      int32_t i = 0;
      for (; i < numGames; ++i) {
        if (std::memcmp(guids[i], selectedGuid, 16) == 0) {
          selected = i;
          break;
        }
      }
      if (i == numGames) {
        aEvent sent;
        sent.type = 0x1e;
        sent.wParam = 4;
        sent.lParam = -1;
        parent->handleEvent(&sent);
        selected = -1;
      }
    }
    draw();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e7570 GameList::getSelectedGame
uint32_t* GameList::getSelectedGame() {
  if (numGames <= selected) {
    selected = -1;
    aEvent changed;
    changed.clear();
    changed.type = 0x13;
    handleEvent(&changed);
    return nullptr;
  }
  return &guids[0][0] + selected * 4;
}

// ---------------------------------------------------------------- lSlider
// MCX.EXE 2.99.7.2601 @ 0x006e75d0 lSlider::lSlider
lSlider::lSlider() {
  currentValue = 0;
  maxValue = 0;
  minValue = 0;
  thumb = new lPort;
  char path[256];
  std::snprintf(path, sizeof path, "%sprefs_02.tga", artPath);
  thumb->init(path);
}

// MCX.EXE 2.99.7.2601 @ 0x006e76a0 lSlider::init
int32_t lSlider::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  const int32_t result = lObject::init(atX, atY, w, h, name, nullptr);
  SetTransparent(-1);
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006e76e0 lSlider::destroy
void lSlider::destroy() {
  if (lPort* p = thumb) {
    p->lPort::destroy();
    delete p;
  }
  thumb = nullptr;
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006e7720 lSlider::draw
void lSlider::draw() {
  VFX_pane_wipe(lportValue->frame(), 0xff);
  const int32_t room = width() - thumb->width();
  const int32_t x = crt_ftol(double(room) * (double(currentValue - minValue) / double(maxValue - minValue)));
  thumb->copyTo(lportValue->frame(), x, 0, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006e77b0 lSlider::setCurrentValue
void lSlider::setCurrentValue(int32_t value) {
  int32_t at = minValue;
  if (value >= minValue) {
    if (value <= maxValue) {
      currentValue = value;
      draw();
      return;
    }
    if (value >= minValue) at = maxValue;
  }
  currentValue = at;
  draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006e7800 lSlider::handleEvent
void lSlider::handleEvent(aEvent* event) {
  if (event->type == 1 || event->type == 4 || event->type == 7) {
    bool compute = true;
    if (event->type == 1) {
      application->grab(this);
    }
    if (event->type == 4) {
      application->release();
    } else if (application->grabbedObject() == nullptr) {
      compute = false;
    }
    if (compute) {
      const float offset = float(event->x - x());
      const int32_t room = width() - thumb->width();
      const int32_t value = crt_ftol(double(offset) / double(room) * double(maxValue - minValue));
      setCurrentValue(value + minValue);
    }
  }
  if (eventRoutine != nullptr) eventRoutine(this, event);
}

namespace {
// FIX (A): docs/fixes.md (FileScrollPane::getAllFiles): _findfirst and _findnext are the folder's entries ending in the extension.
std::vector<std::string> findFiles(const char* directory, const char* extension) {
  namespace fs = std::filesystem;
  std::error_code ec;
  std::vector<std::string> names;
  const size_t extLength = std::strlen(extension);
  for (const std::string& name : win32::listDirectory(directory)) {
    if (name.size() < extLength) continue;
    std::string tail = name.substr(name.size() - extLength);
    for (char& c : tail)
      if (c >= 'A' && c <= 'Z') c = char(c + 0x20);
    std::string wanted = extension;
    for (char& c : wanted)
      if (c >= 'A' && c <= 'Z') c = char(c + 0x20);
    if (tail == wanted) names.push_back(name);
  }
  // FIX (A): docs/fixes.md (findFiles).
  std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
    std::string x = a, y = b;
    for (char& c : x)
      if (c >= 'a' && c <= 'z') c = char(c - 0x20);
    for (char& c : y)
      if (c >= 'a' && c <= 'z') c = char(c - 0x20);
    return x < y;
  });
  return names;
}

bool anyFile(const char* directory, const char* extension) { return !findFiles(directory, extension).empty(); }

void freeHeap(void* p) { logisticsHeap->free(p); }

char* heapCopy(const char* s) {
  const size_t n = std::strlen(s) + 1;
  char* out = static_cast<char*>(logisticsHeap->malloc(uint32_t(n)));
  std::memcpy(out, s, n);
  return out;
}

void copyPort(lPort* from, PANE* to, int32_t atX, int32_t atY) { from->copyTo(to, atX, atY, -1); }

lObject* newHeader(int32_t atX) {
  lObject* header = new lObject;
  header->init(atX, 0xa5, atX == 0x90 ? 0x60 : 0x37, 0xe, nullptr, nullptr);
  return header;
}
}  // namespace

FileScrollPane::FileScrollPane() {
  directory = nullptr;
  names = nullptr;
  operations = nullptr;
  missions = nullptr;
  points = nullptr;
  count = 0;
  selected = -1;
  nameEdit = nullptr;
  header1 = nullptr;
  header2 = nullptr;
  header3 = nullptr;
  multiplayer = 0;
  ScrollPane::init();
}

// MCX.EXE 2.99.7.2601 @ 0x006e1ae0 FileScrollPane::init
void FileScrollPane::init(int32_t atX, int32_t atY, int32_t w, int32_t h) {
  if (guiFonts.lgWhiteFont != nullptr) lineHeight = guiFonts.lgWhiteFont->height() + 1;
  ScrollPane::init(w, h, atX, atY, static_cast<const char*>(nullptr));
  char path[256];
  std::snprintf(path, sizeof path, "%slogart\\splashscroll.tga", artPath);
  lPort* tile = new lPort;
  tile->init(path);
  const int32_t rows = h / tile->height() - 1;
  for (int32_t i = 0; i < rows; ++i) copyPort(tile, barPort->frame(), 0, tile->height() * i + 1);
  tile->destroy();
  delete tile;
  topArrow = new lPort;
  bottomArrow = new lPort;
  std::snprintf(path, sizeof path, "%slogart\\splashsupbup.tga", artPath);
  topArrow->init(path);
  lPort* bar = barPort;
  copyPort(topArrow, bar->frame(), 0, 0);
  std::snprintf(path, sizeof path, "%slogart\\splashsdnbup.tga", artPath);
  bottomArrow->init(path);
  copyPort(bottomArrow, bar->frame(), 0, h - 0xf);
  header1 = newHeader(0);
  addChild(header1);
  removeChild(header1);
  header2 = newHeader(0x49);
  addChild(header2);
  removeChild(header2);
  header3 = newHeader(0x90);
  addChild(header3);
  removeChild(header3);
  std::memcpy(barPixels, bar->frame()->window->buffer, size_t(h) * 0xd);
}

// MCX.EXE 2.99.7.2601 @ 0x006e1e10 FileScrollPane::destroy
void FileScrollPane::destroy() {
  freeHeap(directory);
  directory = nullptr;
  for (int32_t i = 0; i < count; ++i) {
    freeHeap(names[i]);
    names[i] = nullptr;
  }
  freeHeap(namesBlock);
  namesBlock = nullptr;
  std::free(names);
  names = nullptr;
  count = 0;
  if (nameEdit != nullptr) {
    nameEdit->destroy();
    delete nameEdit;
    nameEdit = nullptr;
  }
  if (header1 != nullptr) {
    delete header1;
    header1 = nullptr;
  }
  if (header2 != nullptr) {
    delete header2;
    header2 = nullptr;
  }
  if (header3 != nullptr) {
    delete header3;
    header3 = nullptr;
  }
  if (operations != nullptr) {
    freeHeap(operations);
    operations = nullptr;
  }
  if (missions != nullptr) {
    freeHeap(missions);
    missions = nullptr;
  }
  if (points != nullptr) {
    freeHeap(points);
    points = nullptr;
  }
  if (lPort* p = topArrow) {
    p->destroy();
    delete p;
    topArrow = nullptr;
  }
  if (lPort* p = bottomArrow) {
    p->destroy();
    delete p;
    bottomArrow = nullptr;
  }
  ScrollPane::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006e1fe0 FileScrollPane::draw
void FileScrollPane::draw() {
  if (IsShowing() == 0) return;
  if (parent != nullptr) {
    int32_t operation, mission, resourcePoints;
    if (savePane != 0 && selected >= 0 && logFields.missionNumber >= 0 && multiplayer == 0) {
      operation = operations[selected];
      mission = missions[selected];
      resourcePoints = points[selected];
    } else if (selected < 0 || multiplayer != 0) {
      operation = -1;
      mission = -1;
      resourcePoints = -1;
    } else {
      operation = operations[selected];
      mission = missions[selected];
      resourcePoints = points[selected];
    }
    lObject* one = header1;
    VFX_pane_wipe(one->lport()->frame(), 0x10);
    VFX_pane_wipe(header2->lport()->frame(), 0x10);
    VFX_pane_wipe(header3->lport()->frame(), 0x10);
    if (operation > 0 && multiplayer == 0) {
      char text[16];
      std::snprintf(text, sizeof text, "%i", operation);
      aFont::writeString(guiFonts.lgWhiteFont, one->lport()->frame(), 2, 2, reinterpret_cast<uint8_t*>(text), -1);
      std::snprintf(text, sizeof text, "%i", mission);
      aFont::writeString(guiFonts.lgWhiteFont, header2->lport()->frame(), 2, 2, reinterpret_cast<uint8_t*>(text), -1);
      std::snprintf(text, sizeof text, "%i", resourcePoints);
      aFont::writeString(guiFonts.lgWhiteFont, header3->lport()->frame(), 2, 2, reinterpret_cast<uint8_t*>(text), -1);
    }
  }
  drawFiles();
  copyPort(topArrow, barPort->frame(), 0, 0);
  copyPort(bottomArrow, barPort->frame(), 0, height() - 0xf);
  ScrollPane::draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006e2220 FileScrollPane::display
void FileScrollPane::display() {
  if (IsShowing() != 0) {
    if (backPort != nullptr) backPort->copyTo(frameValue, 0, 0, -1);
    PANE* pane = frameValue;
    fullPort->copyTo(pane, 0, crt_ftol(-(double(scrollPos) * double(scale))), -1);
    barPort->copyTo(pane, widthValue - 0xd, 0, -1);
  }
  for (lObject* header : {header1, header2, header3}) header->lport()->copyTo(header->frame(), 0, 0, 0);
  for (int32_t i = 0; i < numChildren; ++i) childList[i]->display();
}

// MCX.EXE 2.99.7.2601 @ 0x006e2310 FileScrollPane::handleEvent
void FileScrollPane::handleEvent(aEvent* event) {
  ScrollPane::handleEvent(event);
  switch (event->type) {
    case 1: {
      copyPort(topArrow, barPort->frame(), 0, 0);
      copyPort(bottomArrow, barPort->frame(), 0, height() - 0xf);
      if (nameEdit != nullptr && nameEdit->parent == this) nameEdit->destroy();
      const int32_t localY = event->y - globalY();
      const int32_t localX = event->x - globalX();
      int32_t index = getFileAtPosition(localX, localY);
      if (index < 0) return;
      if (index != selected) setSelectedFile(index);
      draw();
      if (savePane == 0) return;
      if (nameEdit == nullptr) {
        nameEdit = new lTextObject;
      } else {
        if (nameEdit->parent != nullptr) return;
        nameEdit->destroy();
      }
      const int32_t offset = getScrollOffset();
      int32_t top = (lineHeight * index - offset) - 1;
      const int32_t w = width();
      int32_t h = lineHeight;
      if (top < 0) {
        top = 0;
        h = h - 1;
      }
      lTextObject* edit = nameEdit;
      edit->lObject::init(1, top, w - 0x12, h, nullptr, nullptr);
      edit->cursor = 0;
      edit->cursorX = 0;
      edit->backColorValue = 0x1f;
      edit->font = guiFonts.lgBlackFont;
      VFX_pane_wipe(edit->lportValue->frame(), 0x1f);
      edit->clearOnFocus = -1;
      edit->initBuffer(0x20, 2);
      edit->setStringBuffer(names[selected]);
      application->setText(edit);
      addChild(edit);
      break;
    }
    case 0x10: {
      const int32_t localY = event->y - globalY();
      const int32_t localX = event->x - globalX();
      const int32_t index = getFileAtPosition(localX, localY);
      if (index > -1 && index == selected) {
        GenericScreen* screen = static_cast<GenericScreen*>(parent);
        logGenHooks.playSample(screen->actionButton->clickSound);
        screen->actionButton->callback()->exec();
        return;
      }
      break;
    }
    case 0x13:
      copyPort(topArrow, barPort->frame(), 0, 0);
      copyPort(bottomArrow, barPort->frame(), 0, height() - 0xf);
      return;
    case 0x1e:
      parent->handleEvent(event);
      return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e2680 FileScrollPane::setUpSlider
void FileScrollPane::setUpSlider() {
  lPort* port = fullPort;
  const int32_t h = heightValue;
  if (port->height() <= h) {
    sliderHeight = 0;
    return;
  }
  if (sliderPixels != nullptr) freeHeap(sliderPixels);
  sliderHeight = crt_ftol(double(float(h)) / double(port->height()) * double(h - 32));
  sliderTop = 0x10;
  if (sliderHeight < 3) sliderHeight = 3;
  const int32_t rows = sliderHeight;
  sliderBytes = uint32_t(rows) * 0xd;
  uint8_t* pixels = static_cast<uint8_t*>(logisticsHeap->malloc(sliderBytes));
  sliderPixels = pixels;
  if (rows > 0) {
    static const uint8_t first[0xd] = {0xc0, 0x10, 0x1c, 0x1a, 0x1a, 0x1a, 0x1a, 0x1a, 0x1a, 0x1a, 0x17, 0x10, 0xc0};
    std::memcpy(pixels, first, 0xd);
    for (int32_t i = 0xd; i < rows * 0xd; ++i) pixels[i] = pixels[i - 0xd];
  }
  std::memset(pixels + 3, 0x1c, 8);
  std::memset(pixels + (sliderBytes - 0xb), 0x17, 9);
}

// MCX.EXE 2.99.7.2601 @ 0x006e27d0 FileScrollPane::getFileAtPosition
int32_t FileScrollPane::getFileAtPosition(int32_t atX, int32_t atY) {
  const int32_t y = getScrollOffset() + atY;
  for (int32_t i = 0; i < count; ++i) {
    const int32_t top = lineHeight * i;
    const int32_t right = width() - 0xd;
    const int32_t bottom = (i + 1) * lineHeight;
    if (atX >= 1 && atX < right && y >= top && y < bottom) return i;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006e2860 FileScrollPane::setStartDirectory
void FileScrollPane::setStartDirectory(const char* start) {
  directory = heapCopy(start);
  if (multiplayer != 0) {
    getAllFiles(".mpk", true);
    return;
  }
  getAllFiles(".sav", true);
}

// MCX.EXE 2.99.7.2601 @ 0x006e3510 FileScrollPane::setMultiplayer
void FileScrollPane::setMultiplayer(int32_t on) {
  multiplayer = on;
  if (on != 0) {
    getAllFiles(".mpk", true);
    return;
  }
  getAllFiles(".sav", true);
}

// MCX.EXE 2.99.7.2601 @ 0x006e28d0 FileScrollPane::drawFiles
void FileScrollPane::drawFiles() {
  int32_t fullHeight = count * lineHeight;
  if (fullHeight < height()) fullHeight = height();
  if (fullPort->height() != fullHeight) {
    lPort* port = fullPort;
    port->resize(width() - 0x12, fullHeight);
    ScrollPane::setDisplayPort(port, 0, -1);
  }
  lPort* page = fullPort;
  VFX_pane_wipe(page->frame(), 0x10);
  for (int32_t i = 0; i < count; ++i) {
    if (i == selected) {
      PANE box = *lportValue->frame();
      box.x0 = 1;
      box.x1 = width() - 0x12;
      const int32_t top = lineHeight * i;
      box.y0 = top - 1;
      box.y1 = (i + 1) * lineHeight - 2;
      VFX_pane_wipe(&box, 0x14);
      aFont::writeString(guiFonts.lgWhiteFont, page->frame(), 1, top, reinterpret_cast<uint8_t*>(names[i]), -1);
    } else {
      aFont::writeString(guiFonts.lgGreyFont, page->frame(), 1, i * lineHeight, reinterpret_cast<uint8_t*>(names[i]), -1);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006e33a0 FileScrollPane::setSelectedFile
void FileScrollPane::setSelectedFile(int32_t index) {
  if (nameEdit != nullptr) nameEdit->destroy();
  aEvent event;
  event.clear();
  if (index < 0 || count <= index) {
    selected = -1;
    drawFiles();
    if (parent != nullptr) {
      event.type = 0x1e;
      event.wParam = 2;
      event.lParam = index;
      parent->handleEvent(&event);
    }
    return;
  }
  int32_t top = lineHeight * index - getScrollOffset();
  while (top < 0 && 0.0 < scrollPos) {
    ScrollPane::setScrollPos(float(double(scrollPos) - 0.5));
    top = lineHeight * index - getScrollOffset();
  }
  int32_t offset = getScrollOffset();
  int32_t step = lineHeight;
  if (height() < (step + 1) * index - offset) {
    do {
      if (maxScroll <= scrollPos) break;
      ScrollPane::setScrollPos(float(double(scrollPos) + 0.5));
      offset = getScrollOffset();
      step = lineHeight;
    } while (height() < (step + 1) * index - offset);
  }
  selected = index;
  drawFiles();
  event.type = 0x1e;
  event.wParam = 1;
  event.lParam = index;
  parent->handleEvent(&event);
}

// MCX.EXE 2.99.7.2601 @ 0x006e2a50 FileScrollPane::getAllFiles
void FileScrollPane::getAllFiles(const char* extension, bool sort) {
  FitIniFile portArthur;  // local_138
  FitIniFile cermak;      // local_198
  FullPathFileName pattern;
  FullPathFileName path;
  int32_t slot = 0;
  pattern.init(directory, "*", extension);
  const std::vector<std::string> found = findFiles(directory, extension);
  if (count != 0 && names != nullptr) {
    for (int32_t i = 0; i < count; ++i)
      if (names[i] != nullptr) freeHeap(names[i]);
    freeHeap(namesBlock);
    namesBlock = nullptr;
    std::free(names);
    names = nullptr;
  }
  if (operations != nullptr) {
    freeHeap(operations);
    operations = nullptr;
  }
  if (missions != nullptr) {
    freeHeap(missions);
    missions = nullptr;
  }
  if (points != nullptr) {
    freeHeap(points);
    points = nullptr;
  }
  count = int32_t(found.size());
  if (savePane != 0 && logFields.missionNumber > -1) count = count + 1;
  if (count == 0) {
    setSelectedFile(-1);
  } else {
    // FIX (A): docs/fixes.md (FileScrollPane::getAllFiles): the names are pointers, 8 bytes here: they live beside the block.
    namesBlock = logisticsHeap->malloc(uint32_t(count) << 2);
    names = static_cast<char**>(std::calloc(size_t(count), sizeof(char*)));
    if (multiplayer == 0) {
      const uint32_t bytes = uint32_t(count) << 2;
      operations = static_cast<int32_t*>(logisticsHeap->malloc(bytes));
      missions = static_cast<int32_t*>(logisticsHeap->malloc(bytes));
      points = static_cast<int32_t*>(logisticsHeap->malloc(bytes));
    }
  }
  if (multiplayer == 0) {
    char block[80];
    int32_t value = 0;
    path.init(missionPath, "mechcmdr1", ".fit");
    int32_t result = portArthur.open(path.fullName, READ, 0x32);
    Assert(result == 0, 0, " could not open Port Arthur master mission file ", nullptr);
    result = portArthur.seekBlock("OpInfo");
    Assert(result == 0, 0, " could not find operation information in Port Arthur master mission file ", nullptr);
    path.init(missionPath, "xmechcmdr1", ".fit");
    result = cermak.open(path.fullName, READ, 0x32);
    Assert(result == 0, 0, " could not open Cermak master mission file ", nullptr);
    result = cermak.seekBlock("OpInfo");
    Assert(result == 0, 0, " could not find operation information in Cermak master mission file ", nullptr);
    if (savePane != 0 && logFields.missionNumber > -1) {
      FitIniFile* master = events.CurPlanet == 0 ? &portArthur : &cermak;
      // FIX (A): docs/fixes.md (FileScrollPane::getAllFiles): the original copies EmptyFile's strlen + 1 bytes into this 16-byte block.
      names[0] = static_cast<char*>(logisticsHeap->malloc(0x10));
      std::snprintf(names[0], 0x10, "%s", EmptyFile);
      std::snprintf(block, sizeof block, "Scenario%iOperation", logFields.missionNumber);
      result = master->readIdLong(block, value);
      Assert(result == 0, 0, " could not find operation number in master mission file ", nullptr);
      const int32_t operation = value;
      std::snprintf(block, sizeof block, "Scenario%iMission", logFields.missionNumber);
      result = master->readIdLong(block, value);
      Assert(result == 0, 0, " could not find mission number in master mission file ", nullptr);
      operations[0] = operation;
      missions[0] = value;
      points[0] = ResourcePoints;
      slot = 1;
    }
  }
  for (const std::string& fileName : found) {
    PacketFile packets;
    FitIniFile save;
    const size_t dot = fileName.rfind('.');
    const std::string base = dot == std::string::npos ? fileName : fileName.substr(0, dot);
    names[slot] = heapCopy(base.c_str());
    path.init(directory, base.c_str(), extension);
    if (multiplayer == 0) {
      char block[80];
      int32_t setting = 0;
      int32_t missionNo = 0;
      int32_t value = 0;
      uint32_t resourcePoints = 0;
      uint32_t opened = uint32_t(packets.open(path.fullName, READ, 0x32));
      Assert(opened == 0, opened, " Could not find save game file ", nullptr);
      int32_t result = packets.seekPacket(0);
      Assert(result == 0, 0, " could not find packet 0 in save game file ", nullptr);
      const uint32_t packetSize = uint32_t(packets.getPacketSize());
      result = save.open(&packets, packetSize, 0x32);
      Assert(result == 0, 0, " could not open save game file ", nullptr);
      result = save.seekBlock("Planet");
      if (result == 0) save.readIdLong("Setting", setting);
      result = save.seekBlock("General");
      Assert(result == 0, 0, " could not find General Block in save game file ", nullptr);
      result = save.readIdLong("MissionNumber", missionNo);
      Assert(result == 0, 0, " Could not find MissionNumber in save game file ", nullptr);
      result = save.seekBlock("ResourcePoints");
      Assert(result == 0, 0, " could not find ResourcePoints Block in save game file ", nullptr);
      result = save.readIdULong("numPoints", resourcePoints);
      Assert(result == 0, 0, " Could not find numPoints in save game file ", nullptr);
      points[slot] = int32_t(resourcePoints);
      save.close();
      packets.close();
      // FIX (A): docs/fixes.md (FileScrollPane::getAllFiles): the original indexes its two masters by the save's planet.
      FitIniFile* master = setting == 0 ? &portArthur : &cermak;
      std::snprintf(block, sizeof block, "Scenario%iOperation", missionNo);
      result = master->readIdLong(block, value);
      Assert(result == 0, 0, " could not find operation number in master mission file ", nullptr);
      const int32_t operation = value;
      std::snprintf(block, sizeof block, "Scenario%iMission", missionNo);
      result = master->readIdLong(block, value);
      Assert(result == 0, 0, " could not find mission number in master mission file ", nullptr);
      operations[slot] = operation;
      missions[slot] = value;
    }
    ++slot;
  }
  portArthur.close();
  cermak.close();
  // FIX (A): docs/fixes.md (FileScrollPane::getAllFiles): the original reads a null name here (the extra slot of a save pane in multiplayer).
  for (int32_t i = 0; i < count; ++i)
    if (names[i] == nullptr) names[i] = heapCopy("");
  if (count <= selected) selected = -1;
  if (sort) {
    char kept[1024];
    kept[0] = 0;
    if (selected != -1) std::strcpy(kept, names[selected]);
    const int32_t total = count;
    for (int32_t i = 0; i < total; ++i) {
      for (int32_t j = i; j < total; ++j) {
        if (std::strcmp(names[i], names[j]) > 0) {
          std::swap(names[i], names[j]);
          if (multiplayer == 0) {
            std::swap(operations[i], operations[j]);
            std::swap(missions[i], missions[j]);
            std::swap(points[i], points[j]);
          }
        }
      }
    }
    if (selected != -1) {
      for (int32_t i = 0; i < total; ++i) {
        if (std::strcmp(names[i], kept) == 0) {
          selected = i;
          break;
        }
      }
    }
  }
  drawFiles();
}

// MCX.EXE 2.99.7.2601 @ 0x006e3540 GenericScreen::ShowGUIWindow
void GenericScreen::ShowGUIWindow(int32_t show) {
  if (show == 0) {
    if (filePane != nullptr && filePane->nameEdit != nullptr) {
      filePane->nameEdit->destroy();
      showing = 0;
      return;
    }
    showing = show;
    return;
  }
  aObject* const self = this;
  if (self == logFields.mainScreen) {
    const int32_t mission = logFields.missionNumber;
    lButton** button = reinterpret_cast<lButton**>(elements);
    lButton* b = button[2];
    if (Solo == 0) {
      b->disabled = mission < 0 ? 1 : 0;
    } else {
      b->disabled = -1;
    }
    b->draw();
    b = button[7];
    b->disabled = mission < 0 ? 1 : 0;
    b->draw();
    b = button[3];
    b->disabled = anyFile(savePath, ".sav") ? 0 : -1;
    b->draw();
    b = button[10];
    b->disabled = anyFile(savePath, ".sol") ? 0 : -1;
    b->draw();
    if (memoryTotalPhys < 30000000) {
      b = button[5];
      b->disabled = -1;
      b->draw();
    }
    bool drawn = false;
    if (InDemo != 0) {
      b = button[4];
      b->disabled = -1;
      b->draw();
      b = button[5];
      b->disabled = -1;
      b->draw();
      std::error_code ec;
      char movie[256];
      std::snprintf(movie, sizeof movie, "%sopening.smk", CDmoviePath);
      b = button[6];
      if (std::filesystem::exists(win32::diskPath(movie), ec)) {
        b->disabled = 0;
        b->draw();
        draw();
        drawn = true;
      } else {
        b->disabled = -1;
        b->draw();
      }
    }
    if (!drawn) draw();
  } else if (self != logFields.fileScreenB && self != logFields.fileScreenA) {
    draw();
  } else {
    FileScrollPane* list = filePane;
    if (list->multiplayer == 0) {
      if (LoadingSolo == 0) {
        list->getAllFiles(".sav", true);
      } else {
        list->getAllFiles(".sol", true);
      }
    } else {
      list->getAllFiles(".mpk", true);
    }
    draw();
  }
  aObject* const current = logFields.currentScreen;
  if (((current != logFields.fileScreenB && current != logFields.fileScreenA) ||
       static_cast<GenericScreen*>(logFields.fileScreenA)->filePane->multiplayer != 0) &&
      current != logFields.fileScreenC) {
    if (palette != nullptr) {
      logGenHooks.activatePalette(palette, 0, 0x100);
      draw();
      showing = show;
      return;
    }
    logGenHooks.activateGamePalette(0, 0);
  }
  showing = show;
}

// MCX.EXE 2.99.7.2601 @ 0x006e3840 GenericScreen::getPaletteFromArt
uint8_t* GenericScreen::getPaletteFromArt(const char* name) {
  File file;
  char path[256];
  char message[256];
  std::snprintf(path, sizeof path, "%s%s", artPath, name);
  if (file.open(path, READ, 0x32) != 0) {
    std::snprintf(path, sizeof path, "%s", name);
    if (file.open(path, READ, 0x32) != 0) {
      std::snprintf(message, sizeof message, "Error reading '%s'", path);
      GeneralMsg(message);
      return nullptr;
    }
  }
  const uint32_t size = file.fileSize();
  if (size == 0) {
    std::snprintf(message, sizeof message, "Error reading '%s'", path);
    GeneralMsg(message);
    return nullptr;
  }
  uint8_t* block = static_cast<uint8_t*>(logisticsHeap->malloc(size));
  if (block == nullptr) return nullptr;
  // FIX (A): docs/fixes.md (GenericScreen::getPaletteFromArt): the bytes past a file shorter than 0x312 are zeros.
  std::vector<uint8_t> data(size < 0x312 ? 0x312 : size, 0);
  file.read(block, int32_t(size));
  std::memcpy(data.data(), block, size);
  file.close();
  uint8_t* colors = static_cast<uint8_t*>(logisticsHeap->malloc(0x300));
  palette = colors;
  for (int32_t i = 0; i < 0x100; ++i) {
    colors[3 * i] = uint8_t(data[0x14 + 3 * i] >> 2);
    colors[3 * i + 1] = uint8_t(data[0x13 + 3 * i] >> 2);
    colors[3 * i + 2] = uint8_t(data[0x12 + 3 * i] >> 2);
  }
  freeHeap(block);
  return colors;
}

namespace {
bool sameNoCase(const char* a, const char* b) {
  for (;; ++a, ++b) {
    const int ca = (*a >= 'A' && *a <= 'Z') ? *a + 0x20 : *a;
    const int cb = (*b >= 'A' && *b <= 'Z') ? *b + 0x20 : *b;
    if (ca != cb) return false;
    if (ca == 0) return true;
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006e3a10 GenericScreen::init
int32_t GenericScreen::init(FitIniFile* fit) {
  char art[0xf9];
  char block[12];
  uint32_t result = uint32_t(fit->seekBlock("Elements"));
  Assert(result == 0, result, " Could not Find Elements block in Generic Screen ", nullptr);
  result = uint32_t(fit->readIdLong("NumElements", numElements));
  Assert(result == 0, result, " Could not Find Elements number in Generic Screen ", nullptr);
  const int32_t total = numElements;
  // FIX (A): docs/fixes.md (MCSplashScreen::init): the element pointers are 8 bytes: the array lives beside the block.
  elementsBlock = logisticsHeap->malloc(uint32_t(total) << 2);
  elements = static_cast<aObject**>(std::calloc(size_t(total > 0 ? total : 1), sizeof(aObject*)));
  Assert(elementsBlock != nullptr, 0, " No RAM for Generic Screen Elements ", nullptr);
  for (int32_t i = 0; i < total; ++i) {
    int32_t type = -1;
    int32_t left, top, w, h;
    std::snprintf(block, sizeof block, "Element%d", i);
    result = uint32_t(fit->seekBlock(block));
    Assert(result == 0, result, " Could not Find Element block in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("ElementType", type));
    Assert(result == 0, result, " Could not Find Element Type in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("Left", left));
    Assert(result == 0, result, " Could not Find Element Coord in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("Top", top));
    Assert(result == 0, result, " Could not Find Element Coord in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("Width", w));
    Assert(result == 0, result, " Could not Find Element Coord in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("Height", h));
    Assert(result == 0, result, " Could not Find Element Coord in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdString("NormalArt", art, 0xf9));
    Assert(result == 0, result, " Could not Find Element Art in Generic Screen ", nullptr);
    switch (type) {
      case 0: {
        Assert(i == 0, uint32_t(i), " Background MUST be first element ", nullptr);
        int32_t usePalette = 0;
        result = uint32_t(fit->readIdBoolean("UseBackPalette", usePalette));
        Assert(result == 0, result, " Could not find UseBackPalette for background Generic Screen init ", nullptr);
        if (usePalette != 0) palette = getPaletteFromArt(art);
        result = uint32_t(lObject::init(left, top, w, h, nullptr, nullptr));
        Assert(result == 0, result, " Could not start background Generic Screen ", nullptr);
        result = uint32_t(lport()->init(art));
        Assert(result == 0, result, " Could not find background Art in Generic Screen ", nullptr);
        elements[i] = this;
        break;
      }
      case 1: {
        lButton* button = new lButton;
        result = uint32_t(button->init(left, top, w, h, nullptr));
        Assert(result == 0, result, " Couldn't init new button ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setUpPicture(art));
          Assert(result == 0, result, " Couldn't locate button upPicture image ", nullptr);
        }
        result = uint32_t(fit->readIdString("GreyArt", art, 0xf9));
        Assert(result == 0, result, " Could not Find gray button art in Generic Screen ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setGrayPicture(art));
          Assert(result == 0, result, " Couldn't locate button grayPicture image ", nullptr);
        }
        result = uint32_t(fit->readIdString("PressArt", art, 0xf9));
        Assert(result == 0, result, " Could not Find down button art in Generic Screen ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setDownPicture(art));
          Assert(result == 0, result, " Couldn't locate button downPicture image ", nullptr);
        }
        result = uint32_t(fit->readIdString("OverArt", art, 0xf9));
        Assert(result == 0, result, " Could not Find button rollover art in Generic Screen ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setOverPicture(art));
          Assert(result == 0, result, " Couldn't locate button downPicture image ", nullptr);
        }
        int32_t sound = 0;
        result = uint32_t(fit->readIdLong("OverSFX", sound));
        Assert(result == 0, result, " Could not Find Element Sound in Generic Screen ", nullptr);
        button->enterSound = uint32_t(sound);
        result = uint32_t(fit->readIdLong("PressSFX", sound));
        Assert(result == 0, result, " Could not Find Element Sound in Generic Screen ", nullptr);
        button->clickSound = uint32_t(sound);
        int32_t which = 0;
        if (fit->readIdLong("Callback", which) == 0) {
          GenericScreenCallbacks& hooks = genericScreenCallbacks;
          switch (which) {
            case 0: button->callback()->setExec(hooks.newCampaign); break;
            case 1: button->callback()->setExec(hooks.saveScreen); break;
            case 2: button->callback()->setExec(hooks.loadScreen); break;
            case 3: button->callback()->setExec(hooks.showPreferences); break;
            case 4: button->callback()->setExec(hooks.connectScreen); break;
            case 5: button->callback()->setExec(hooks.replayCinema); break;
            case 6: button->callback()->setExec(hooks.returnToGame); break;
            case 7: button->callback()->setExec(hooks.gameOverMan); break;
            case 8:
            case 9:
              button->callback()->setExec(which == 8 ? hooks.loadGame : hooks.saveGame);
              actionButton = button;
              button->disabled = -1;
              button->draw();
              break;
            case 10:
              button->callback()->setExec(hooks.deleteGame);
              deleteButton = button;
              button->disabled = -1;
              button->draw();
              break;
            case 0xb:
              button->callback()->setExec(logGenHooks.cancel);
              cancelButton = button;
              break;
            default: Fatal(uint32_t(which), " Illegal callback value", nullptr);
          }
        }
        elements[i] = button;
        addChild(button);
        break;
      }
      case 4: {
        lTextObject* edit = new lTextObject;
        elements[i] = edit;
        edit->lObject::init(left, top, w, h, nullptr, nullptr);
        edit->cursor = 0;
        edit->cursorX = 0;
        edit->backColorValue = 0x1f;
        edit->font = guiFonts.lgBlackFont;
        VFX_pane_wipe(edit->lportValue->frame(), 0x1f);
        addChild(elements[i]);
        break;
      }
      case 5: {
        FileScrollPane* list = new FileScrollPane;
        list->init(left, top, w, h);
        if (fit->readIdBoolean("SavePane", list->savePane) != 0) list->savePane = 0;
        list->setStartDirectory(savePath);
        list->ShowGUIWindow(-1);
        elements[i] = list;
        addChild(list);
        filePane = list;
        break;
      }
    }
  }
  events.screenWindow->addChild(this);
  ShowGUIWindow(0);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e4310 GenericScreen::destroy
void GenericScreen::destroy() {
  events.screenWindow->removeChild(this);
  for (int32_t i = 1; i < numElements; ++i) {
    removeChild(elements[i]);
    aObject* element = elements[i];
    element->destroy();
    delete element;
    elements[i] = nullptr;
  }
  freeHeap(elementsBlock);
  elementsBlock = nullptr;
  std::free(elements);
  elements = nullptr;
  freeHeap(palette);
  palette = nullptr;
  numElements = 0;
  field4c4 = -1;
  numChildren = 0;
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006e43e0 GenericScreen::handleEvent
void GenericScreen::handleEvent(aEvent* event) {
  if (event->type == 9 && event->key == 0x1b && logGenHooks.cancel != nullptr) logGenHooks.cancel();
  if (eventRoutine != nullptr) eventRoutine(this, event);
}

// MCX.EXE 2.99.7.2601 @ 0x006e4b70 MCSplashScreen::MCSplashScreen
MCSplashScreen::MCSplashScreen() {
  const bool first = instanceCount == 0;
  if (first && genericPort == nullptr) {
    genericPort = new lPort;
    std::strcpy(genericPortFileName, "None");
  }
  blocks = nullptr;
  blockCount = -1;
  ++instanceCount;
}

// MCX.EXE 2.99.7.2601 @ 0x006e4c80 MCSplashScreen::~MCSplashScreen
MCSplashScreen::~MCSplashScreen() {
  --instanceCount;
  lportValue = nullptr;
  if (instanceCount == 0 && genericPort != nullptr) {
    genericPort->destroy();
    delete genericPort;
    genericPort = nullptr;
  }
  if (blocks != nullptr) {
    for (int32_t i = 0; i < blockCount; ++i) {
      if (blocks[i] != nullptr) {
        freeHeap(blocks[i]);
        blocks[i] = nullptr;
      }
    }
    freeHeap(blocksBlock);
    blocksBlock = nullptr;
    std::free(blocks);
    blocks = nullptr;
  }
}

namespace {
// 0x006e4d90 (init): the "Callback" switch, 0 to 0xb as GenericScreen's, 0xc to 0x29 from SplashHooks::menu.
void (*buttonRoutine(int32_t which, bool& known))() {
  known = true;
  GenericScreenCallbacks& hooks = genericScreenCallbacks;
  switch (which) {
    case 0: return hooks.newCampaign;
    case 1: return hooks.saveScreen;
    case 2: return hooks.loadScreen;
    case 3: return hooks.showPreferences;
    case 4: return hooks.connectScreen;
    case 5: return hooks.replayCinema;
    case 6: return hooks.returnToGame;
    case 7: return hooks.gameOverMan;
    case 8: return hooks.loadGame;
    case 9: return hooks.saveGame;
    case 10: return hooks.deleteGame;
    case 0xb: return logGenHooks.cancel;
    case 0xc: case 0xd: case 0xe: case 0xf: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15:
    case 0x16: case 0x17: case 0x18: case 0x19: case 0x23: case 0x24: case 0x25: case 0x26: case 0x28: case 0x29:
      return splashHooks.menu[which];
    default: known = false; return nullptr;
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006e4d90 MCSplashScreen::init
int32_t MCSplashScreen::init(FitIniFile* fit) {
  char art[0xf9];
  char block[12];
  uint32_t result = uint32_t(fit->seekBlock("Elements"));
  Assert(result == 0, result, " Could not Find Elements block in Generic Screen ", nullptr);
  result = uint32_t(fit->readIdLong("NumElements", numElements));
  Assert(result == 0, result, " Could not Find Elements number in Generic Screen ", nullptr);
  // FIX (A): docs/fixes.md (MCSplashScreen::init): the element pointers are 8 bytes: the array lives beside the block.
  elementsBlock = logisticsHeap->malloc(uint32_t(numElements) << 2);
  elements = static_cast<aObject**>(std::calloc(size_t(numElements > 0 ? numElements : 1), sizeof(aObject*)));
  Assert(elementsBlock != nullptr, 0, " No RAM for Generic Screen Elements ", nullptr);
  if (fit->seekBlock("Blocks") == 0) {
    result = uint32_t(fit->readIdLong("Block Count", blockCount));
    Assert(result == 0, result, " Could not find block count in Generic Screen ", nullptr);
    const int32_t count = blockCount;
    // FIX (A): docs/fixes.md (MCSplashScreen::init): the block pointers are 8 bytes: the array lives beside the block.
    blocksBlock = logisticsHeap->malloc(uint32_t(count) << 2);
    blocks = static_cast<uint8_t**>(std::calloc(size_t(count > 0 ? count : 1), sizeof(uint8_t*)));
    Assert(blocksBlock != nullptr, 0, " No RAM for Generic Screen Block Array ", nullptr);
    const uint32_t size = uint32_t(numElements);
    for (int32_t i = 0; i < count; ++i) {
      uint8_t* bytes = static_cast<uint8_t*>(logisticsHeap->malloc(size));
      blocks[i] = bytes;
      std::snprintf(block, sizeof block, "Block%d", i);
      fit->readIdUCharArray(block, bytes, size);
    }
  }
  for (int32_t i = 0; i < numElements; ++i) {
    int32_t type = -1;
    int32_t left, top, w, h;
    std::snprintf(block, sizeof block, "Element%d", i);
    result = uint32_t(fit->seekBlock(block));
    Assert(result == 0, result, " Could not Find Element block in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("ElementType", type));
    Assert(result == 0, result, " Could not Find Element Type in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("Left", left));
    Assert(result == 0, result, " Could not Find Element Coord in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("Top", top));
    Assert(result == 0, result, " Could not Find Element Coord in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("Width", w));
    Assert(result == 0, result, " Could not Find Element Coord in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdLong("Height", h));
    Assert(result == 0, result, " Could not Find Element Coord in Generic Screen ", nullptr);
    result = uint32_t(fit->readIdString("NormalArt", art, 0xf9));
    Assert(result == 0, result, " Could not Find Element Art in Generic Screen ", nullptr);
    switch (type) {
      case 0: {
        Assert(i == 0, uint32_t(i), " If there's a background it MUST be the first element ", nullptr);
        if (!sameNoCase(genericPortFileName, art)) {
          std::strcpy(genericPortFileName, art);
          result = uint32_t(genericPort->init(art));
          Assert(result == 0, result, " Could not find background Art in Generic Screen ", nullptr);
        }
        int32_t usePalette = 0;
        result = uint32_t(fit->readIdBoolean("UseBackPalette", usePalette));
        Assert(result == 0, result, " Could not find UseBackPalette for background Generic Screen init ", nullptr);
        if (usePalette != 0) palette = getPaletteFromArt(art);
        result = uint32_t(lObject::init(left, top, w, h, nullptr, genericPort));
        Assert(result == 0, result, " Could not start background Generic Screen ", nullptr);
        displayPort = nullptr;
        lportValue = genericPort;
        elements[i] = this;
        break;
      }
      case 1: {
        lButton* button = new lButton;
        result = uint32_t(button->init(left, top, w, h, nullptr));
        button->SetTransparent(-1);
        Assert(result == 0, result, " Couldn't init new button ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setUpPicture(art));
          Assert(result == 0, result, " Couldn't locate button upPicture image ", nullptr);
        }
        result = uint32_t(fit->readIdString("GreyArt", art, 0xf9));
        Assert(result == 0, result, " Could not Find gray button art in Generic Screen ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setGrayPicture(art));
          Assert(result == 0, result, " Couldn't locate button grayPicture image ", nullptr);
        }
        result = uint32_t(fit->readIdString("PressArt", art, 0xf9));
        Assert(result == 0, result, " Could not Find down button art in Generic Screen ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setDownPicture(art));
          Assert(result == 0, result, " Couldn't locate button downPicture image ", nullptr);
        }
        result = uint32_t(fit->readIdString("OverArt", art, 0xf9));
        Assert(result == 0, result, " Could not Find button rollover art in Generic Screen ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setOverPicture(art));
          Assert(result == 0, result, " Couldn't locate button downPicture image ", nullptr);
        }
        int32_t sound = 0;
        result = uint32_t(fit->readIdLong("OverSFX", sound));
        Assert(result == 0, result, " Could not Find Element Sound in Generic Screen ", nullptr);
        button->enterSound = uint32_t(sound);
        result = uint32_t(fit->readIdLong("PressSFX", sound));
        Assert(result == 0, result, " Could not Find Element Sound in Generic Screen ", nullptr);
        button->clickSound = uint32_t(sound);
        int32_t which = 0;
        if (fit->readIdLong("Callback", which) == 0) {
          bool known = false;
          void (*routine)() = buttonRoutine(which, known);
          if (!known) {
            Fatal(uint32_t(which), " Illegal callback value", nullptr);
          } else {
            button->callback()->setExec(routine);
            if (which == 8 || which == 9) {
              actionButton = button;
              button->disabled = -1;
              button->draw();
            } else if (which == 10) {
              deleteButton = button;
              button->disabled = -1;
              button->draw();
            } else if (which == 0xb) {
              cancelButton = button;
            }
          }
        }
        elements[i] = button;
        addChild(button);
        break;
      }
      case 4: {
        lTextObject* edit = new lTextObject;
        elements[i] = edit;
        edit->lObject::init(left, top, w, h, nullptr, nullptr);
        edit->cursor = 0;
        edit->cursorX = 0;
        edit->backColorValue = 0x1f;
        edit->font = guiFonts.lgBlackFont;
        VFX_pane_wipe(edit->lportValue->frame(), 0x1f);
        elements[i]->ShowGUIWindow(-1);
        addChild(elements[i]);
        break;
      }
      case 5: {
        FileScrollPane* list = new FileScrollPane;
        list->init(left, top, w, h);
        if (fit->readIdBoolean("SavePane", list->savePane) != 0) list->savePane = 0;
        list->setStartDirectory(savePath);
        filePane = list;
        list->ShowGUIWindow(-1);
        addChild(list);
        elements[i] = list;
        break;
      }
      case 6: {
        lObject* image = new lObject;
        elements[i] = image;
        image->lObject::init(left, top, w, h, nullptr, nullptr);
        image->lport()->init(art);
        addChild(image);
        elements[i]->setDepth(i == 6 ? -11 : -10);
        elements[i]->setEventRoutine(splashHooks.imageEvent);
        break;
      }
      case 7: {
        lScrollTextObject* text = new lScrollTextObject;
        text->init(left, top, w, h, nullptr);
        int32_t scrolling = 0;
        result = uint32_t(fit->readIdBoolean("Scrolling", scrolling));
        Assert(result == 0, result, " Couldn't locate Scrolling in textscrollpane ", nullptr);
        text->tab->ShowGUIWindow(scrolling);
        text->scrolling = scrolling;
        text->ShowGUIWindow(-1);
        addChild(text);
        elements[i] = text;
        break;
      }
      case 8: {
        GameList* list = new GameList;
        elements[i] = list;
        list->init(left, top, w, h, nullptr);
        elements[i]->ShowGUIWindow(-1);
        addChild(elements[i]);
        break;
      }
      case 9: {
        lSlider* slider = new lSlider;
        elements[i] = slider;
        slider->init(left, top, w, h, nullptr);
        int32_t value = 0;
        result = uint32_t(fit->readIdLong("MinValue", value));
        Assert(result == 0, result, " Couldn't locate min slider value", nullptr);
        slider->minValue = value;
        result = uint32_t(fit->readIdLong("MaxValue", value));
        Assert(result == 0, result, " Couldn't locate max slider value", nullptr);
        slider->maxValue = value;
        int32_t which = 0;
        result = uint32_t(fit->readIdLong("Callback", which));
        Assert(result == 0, result, " Couldn't locate callback value", nullptr);
        if (which >= 0x1a && which <= 0x1d) slider->setEventRoutine(splashHooks.slideEvent[which - 0x1a]);
        elements[i]->ShowGUIWindow(-1);
        addChild(elements[i]);
        break;
      }
      case 10: {
        lToolButton* button = new lToolButton;
        elements[i] = button;
        button->init(left, top, w, h, nullptr);
        button->SetTransparent(-1);
        if (sameNoCase(art, "NONE")) {
          button->setBackColor(0xff);
        } else {
          result = uint32_t(button->setUpPicture(art));
          Assert(result == 0, result, " Couldn't locate button upPicture image ", nullptr);
        }
        result = uint32_t(fit->readIdString("GreyArt", art, 0xf9));
        Assert(result == 0, result, " Could not Find gray button art in Generic Screen ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setGrayPicture(art));
          Assert(result == 0, result, " Couldn't locate button grayPicture image ", nullptr);
        }
        result = uint32_t(fit->readIdString("PressArt", art, 0xf9));
        Assert(result == 0, result, " Could not Find down button art in Generic Screen ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setDownPicture(art));
          Assert(result == 0, result, " Couldn't locate button downPicture image ", nullptr);
        }
        result = uint32_t(fit->readIdString("OverArt", art, 0xf9));
        Assert(result == 0, result, " Could not Find button rollover art in Generic Screen ", nullptr);
        if (!sameNoCase(art, "NONE")) {
          result = uint32_t(button->setOverPicture(art));
          Assert(result == 0, result, " Couldn't locate button downPicture image ", nullptr);
        }
        int32_t sound = 0;
        result = uint32_t(fit->readIdLong("OverSFX", sound));
        Assert(result == 0, result, " Could not Find Element Sound in Generic Screen ", nullptr);
        button->enterSound = uint32_t(sound);
        result = uint32_t(fit->readIdLong("PressSFX", sound));
        Assert(result == 0, result, " Could not Find Element Sound in Generic Screen ", nullptr);
        button->clickSound = uint32_t(sound);
        int32_t which = 0;
        if (fit->readIdLong("Callback", which) == 0) {
          if (which == 0x29) {
            button->callback()->setExec(splashHooks.easyToggle);
          } else if (which == 0x2a) {
            button->callback()->setExec(splashHooks.regularToggle);
          } else if (which == 0x2b) {
            button->callback()->setExec(splashHooks.hardToggle);
          } else {
            Fatal(uint32_t(which), " Illegal callback value", nullptr);
          }
        }
        elements[i]->ShowGUIWindow(-1);
        addChild(elements[i]);
        break;
      }
      default: break;
    }
  }
  events.screenWindow->addChild(this);
  ShowGUIWindow(0);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006e60a0 MCSplashScreen::destroy
void MCSplashScreen::destroy() {
  if (blocks != nullptr) {
    for (int32_t i = 0; i < blockCount; ++i) {
      if (blocks[i] != nullptr) {
        freeHeap(blocks[i]);
        blocks[i] = nullptr;
      }
    }
    freeHeap(blocksBlock);
    blocksBlock = nullptr;
    std::free(blocks);
    blocks = nullptr;
  }
  GenericScreen::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006e6120 MCSplashScreen::ShowGUIWindow
void MCSplashScreen::ShowGUIWindow(int32_t show) {
  aObject* timed = nullptr;
  if (this == logFields.splashA) {
    // FIX (A): docs/fixes.md (MCSplashScreen::ShowGUIWindow): the fourth element (0x006e6130) is read as it is: a screen with fewer has none.
    timed = numElements > 3 ? elements[3] : nullptr;
  } else if (this == logFields.splashB) {
    timed = this;
  } else {
    GenericScreen::ShowGUIWindow(show);
    return;
  }
  if (show != 0) {
    application->AddTimer(timed, 0, 2000, 0, 0, 0);
    GenericScreen::ShowGUIWindow(show);
    return;
  }
  application->RemoveTimer(timed, 0);
  GenericScreen::ShowGUIWindow(show);
}

// MCX.EXE 2.99.7.2601 @ 0x006e61d0 MCSplashScreen::showBlock
void MCSplashScreen::showBlock(int32_t index) {
  // FIX (A): docs/fixes.md (MCSplashScreen::showBlock): a negative index reads before the table (0x006e61e0).
  if (index < blockCount && index >= 0) {
    const uint8_t* shown = blocks[index];
    for (int32_t i = 1; i < numElements; ++i) elements[i]->ShowGUIWindow(0);
    for (int32_t i = 1; i < numElements; ++i) {
      if (shown[i] != 0) elements[shown[i]]->ShowGUIWindow(-1);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0070aed0 LogChatWindow::init
void LogChatWindow::init(int32_t atX, int32_t atY, int32_t w, int32_t h, int32_t back) {
  lObject::init(atX, atY, w, h, nullptr, nullptr);
  VFX_pane_wipe(lport()->frame(), 0xff);
  SetTransparent(-1);
  scrollback = back;
  field4c8 = 0;
  strip = new lPort;
  char path[0x100];
  std::snprintf(path, sizeof path, "%slogart\\lsbdw04.tga", artPath);
  strip->init(path);
  strip->copyTo(lportValue->frame(), 0, h - strip->height(), -1);
  scroll = new ScrollPane;
  Assert(scroll != nullptr, 0, "Not enough memory for chat scroll", nullptr);
  scroll->init(0xb8, (h - strip->height()) - 7, 6, 6, static_cast<const char*>(nullptr));
  addChild(scroll);
  ScrollPane* pane = scroll;
  pane->ShowGUIWindow(-1);
  lPort* shown = new lPort;
  const int32_t paneWidth = pane->lport()->width();
  shown->init(paneWidth, back / paneWidth, -1);
  VFX_pane_wipe(shown->frame(), 0x10);
  pane->setDisplayPort(shown, -1, -1);
  pane->setScrollPos(100.0f);
  lChatInput* line = new lChatInput;
  input = line;
  line->init(6, h - 0x21, 0xb8, 0x1a, nullptr);
  addChild(line);
  input->ShowGUIWindow(-1);
  input->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070b1b0 LogChatWindow::~LogChatWindow
LogChatWindow::~LogChatWindow() {
  LogChatWindow::destroy();
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x0070b1e0 LogChatWindow::ShowGUIWindow
void LogChatWindow::ShowGUIWindow(int32_t show) { showing = show; }

// MCX.EXE 2.99.7.2601 @ 0x0070b1f0 LogChatWindow::destroy
void LogChatWindow::destroy() {
  if (scroll != nullptr) delete scroll;
  scroll = nullptr;
  if (input != nullptr) delete input;
  lPort* shown = strip;
  input = nullptr;
  if (shown != nullptr) {
    shown->destroy();
    delete shown;
  }
  strip = nullptr;
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x0070b270 LogChatWindow::handleNetworkMessage
void LogChatWindow::handleNetworkMessage(uint32_t from, const void* message) {
  const auto* m = static_cast<const uint8_t*>(message);
  processChatString(from, reinterpret_cast<const char*>(m + 9), m[8] != 0 ? 6 : 4);
}

// MCX.EXE 2.99.7.2601 @ 0x0070b2a0 LogChatWindow::processChatString
void LogChatWindow::processChatString(uint32_t from, const char* text, int32_t kind) {
  const char* name = "?";
  FIDPPlayer* player = networkPlayer(from);  // FIX (A): docs/fixes.md (networkSessionManager).
  if (from != 0 && player) name = player->shortName;
  if (kind == -1) kind = 6;
  int32_t colorIndex = player ? player->playerNumber : 0;
  char line[2048];
  // FIX (A): docs/fixes.md (LogChatWindow::processChatString): the color index is kept inside chatColor.
  if (colorIndex < 0 || colorIndex >= 8) colorIndex = 0;
  std::snprintf(line, sizeof line, "%%fc%d%s: %%fc%d%s", logFields.chatColor[colorIndex], name, kind, text);
  ScrollPane* pane = scroll;
  if (logGenHooks.chatLineShown) logGenHooks.chatLineShown(line);  // FIX (A) MC1-350: docs/fixes.md
  const int32_t paneWidth = pane->lport()->width();
  const int32_t rows = application->smuti.process(reinterpret_cast<uint8_t*>(line), nullptr, paneWidth, 0);
  uint8_t* pixels = pane->lport()->bitmap()->buffer;
  const int32_t fullHeight = pane->lport()->height();
  // FIX (A): docs/fixes.md (LogChatWindow::processChatString): 0x0070b2a0 moves (height - rows) * width bytes, negative for a line taller than the pane.
  if (rows < fullHeight) std::memmove(pixels, pixels + paneWidth * rows, size_t(fullHeight - rows) * size_t(paneWidth));
  PANE box = *pane->lport()->frame();
  box.x0 = 0;
  box.y0 = (fullHeight - rows) - 1;
  box.x1 = paneWidth - 1;
  box.y1 = fullHeight - 1;
  VFX_pane_wipe(&box, 0x10);
  application->smuti.process(reinterpret_cast<uint8_t*>(line), pane->lport(), 0, (fullHeight - rows) - 1);
}

// MCX.EXE 2.99.7.2601 @ 0x0070b460 LogChatWindow::handleEvent
void LogChatWindow::handleEvent(aEvent* event) {
  x();
  y();
  if (event->type == 9 && parent != nullptr) parent->handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x0070b490 LogChatWindow::resize
void LogChatWindow::resize(int32_t h) {
  lObject::resize(width(), h);
  VFX_pane_wipe(lport()->frame(), 0xff);
  strip->copyTo(lportValue->frame(), 0, h - strip->height(), -1);
  input->moveTo(6, h - 0x21, 0);
  lPort* shown = new lPort;
  lPort* old = scroll->lport();
  shown->init(old->width(), old->height(), -1);
  old->copyTo(shown->frame(), 0, 0, -1);
  if (scroll != nullptr) delete scroll;
  scroll = new ScrollPane;
  Assert(scroll != nullptr, 0, "Not enough memory for chat scroll", nullptr);
  scroll->init(0xb8, (h - strip->height()) - 7, 6, 6, static_cast<const char*>(nullptr));
  scroll->setDisplayPort(shown, -1, -1);
  addChild(scroll);
  scroll->setScrollPos(100.0f);
  scroll->ShowGUIWindow(-1);
}

// MCX.EXE 2.99.7.2601 @ 0x0070b640 LogChatWindow::reset
void LogChatWindow::reset() {
  lPort* shown = new lPort;
  ScrollPane* pane = scroll;
  lPort* old = pane->lport();
  shown->init(old->width(), old->height(), -1);
  VFX_pane_wipe(shown->frame(), 0x10);
  pane->setDisplayPort(shown, -1, -1);
  input->text[0] = 0;
}

// ---------------------------------------------------------------- lToolButton
// MCX.EXE 2.99.7.2601 @ 0x0070b6e0 lToolButtonEventHandler
void lToolButtonEventHandler(aObject* object, aEvent* event) {
  auto* button = static_cast<lToolButton*>(object);
  if (event->type == 1) {
    if (button->disabled == 0) {
      button->toggled = button->toggled == 0 ? 1 : 0;
      button->draw();
      button->callback()->exec();
    }
  } else if (event->type == 4) {
    if (application->grabbedObject() != nullptr) application->release();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0070b750 ChatTeamButtonEventHandler
void ChatTeamButtonEventHandler(aObject* object, aEvent* event) {
  lToolButtonEventHandler(object, event);
  object->parent->handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x0070b780 lScreenSwitchEventHandler
void lScreenSwitchEventHandler(aObject* object, aEvent* event) {
  auto* button = static_cast<lToolButton*>(object);
  if (event->type == 1 && button->disabled == 0 && button->toggled == 0) {
    button->toggled = -1;
    button->draw();
    button->callback()->exec();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0070b7d0 lToolButton::init
int32_t lToolButton::init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name) {
  toggled = 0;
  const int32_t result = lButton::init(x, y, w, h, name);
  if (result == 0) setEventRoutine(lToolButtonEventHandler);
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x0070b820 lToolButton::handleEvent
void lToolButton::handleEvent(aEvent* event) {
  if (event->type == 1) {
    logGenHooks.playSample(eventRoutine == nullptr ? 0x33 : clickSound);  // the original tests +0x4a0, not disabled
  } else if (event->type != 4) {
    lButton::handleEvent(event);
    return;
  }
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x0070b880 lToolButton::draw
void lToolButton::draw() {
  lPort* picture;
  if (disabled != 0) {
    picture = grayPicture;
  } else if (toggled == 0) {
    if (over == 0) {
      int32_t cx, cy;
      winput::cursorPos(&cx, &cy);  // FIX (A): docs/fixes.md (aObject): GetCursorPos
      cx -= globalX();
      cy -= globalY();
      picture = cx <= width() && cy <= height() ? overPicture : upPicture;
    } else {
      picture = overPicture;
    }
  } else {
    picture = downPicture;
  }
  if (picture != nullptr)
    picture->copyTo(lportValue->frame(), 0, 0, 0);
  else
    VFX_pane_wipe(lportValue->frame(), backColorValue);
  lObject::draw();
}

// ---------------------------------------------------------------- lChatInput
// MCX.EXE 2.99.7.2601 @ 0x0070bbb0 lChatInput::init
int32_t lChatInput::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  uint32_t result = uint32_t(lObject::init(atX, atY, w, h, nullptr, nullptr));
  Assert(result == 0, result, " Couldn't init chatsend window", nullptr);
  teamButton = new lToolButton;
  result = uint32_t(teamButton->init(1, 1, 0xc, 0x1a, nullptr));
  Assert(result == 0, result, " Couldn't init team button for chatsend window", nullptr);
  result = uint32_t(teamButton->setOverPicture("lsbdw06.tga"));
  const bool loaded = result == 0;
  Assert(loaded, result, " Couldn't load upstate team button for chatsend window", nullptr);
  teamButton->setDownPicture("lsbdw07.tga");
  Assert(loaded, result, " Couldn't load downstate team button for chatsend window", nullptr);
  teamButton->setUpPicture("lsbdw05.tga");
  Assert(loaded, result, " Couldn't load graystate team button for chatsend window", nullptr);
  teamButton->toggled = 0;
  teamButton->setEventRoutine(ChatTeamButtonEventHandler);
  addChild(teamButton);
  cursorX = 0x15;
  if (name != nullptr) std::strncpy(text, name, 0xff);
  font = guiFonts.whiteFont;
  backColorValue = 0x10;
  draw();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0070bd20 lChatInput::destroy
void lChatInput::destroy() {
  if (teamButton != nullptr) {
    delete teamButton;
    teamButton = nullptr;
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x0070bd50 lChatInput::draw
void lChatInput::draw() {
  VFX_pane_wipe(lportValue->frame(), backColorValue);
  blink = -1;
  int32_t y = 1;
  char* line = text;
  if (text[0] != 0) {
    int32_t fits = font->charactersToWidth(reinterpret_cast<uint8_t*>(line), width() - 0x18, 0);
    while (fits > 0 && fits < int32_t(std::strlen(line))) {
      char* rest = line + fits;
      const char saved = *rest;
      *rest = 0;
      aFont::writeString(font, lportValue->frame(), 0x14, y, reinterpret_cast<uint8_t*>(line), -1);
      *rest = saved;
      line = rest;
      fits = font->charactersToWidth(reinterpret_cast<uint8_t*>(line), width() - 0x14, -1);
      y += 3 + font->height();
    }
    aFont::writeString(font, lportValue->frame(), 0x14, y, reinterpret_cast<uint8_t*>(line), -1);
  }
  lObject::draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070be80 lChatInput::display
void lChatInput::display() {
  const int32_t bottom = font->height() + 3 + cursorY;
  const int32_t color = int8_t(((blink != 0 ? 0xf1 : 0) & 0xff) + 0x1f);
  VFX_line_draw(lportValue->frame(), cursorX, cursorY, cursorX, bottom, 0, color);
  lObject::display();
}

// MCX.EXE 2.99.7.2601 @ 0x0070bee0 lChatInput::handleEvent
void lChatInput::handleEvent(aEvent* event) {
  switch (event->type) {
    case 1:
      application->setText(this);
      aObject::handleEvent(event);
      return;
    case 10:
      if (application->textObject() == this) {
        const uint8_t key = event->key;
        if (key == 8) {
          if (length != 0) {
            text[length - 1] = 0;
            --length;
            setCursorPos(length);
            draw();
          }
        } else if (key == 0xd) {
          auto* mp = static_cast<MultiPlayer*>(events.MPlayer);
          if (mp != nullptr && length != 0) {
            auto* chat = static_cast<LogChatWindow*>(parent);
            auto* manager = static_cast<SessionManager*>(mp->sessionManager);
            // FIX (A): docs/fixes.md (lChatInput::handleEvent): the original reads the manager's local player through 0.
            if (manager != nullptr && manager->localPlayer != nullptr) {
              int32_t kind;
              if (teamButton->toggled == 0) {
                multiPlayerHooks.sendChat(mp, 0, text);
                kind = 6;
              } else {
                multiPlayerHooks.sendChat(mp, uint32_t(mp->teamTarget), text);
                kind = 4;
              }
              chat->processChatString(manager->localPlayer->id, text, kind);
            }
          }
          std::memset(text, 0, 0xff);
          length = 0;
          setCursorPos(0);
          draw();
          aObject::handleEvent(event);
          return;
        } else if (length < 0xff && ((key > 0x1f && key < 0x7f) || (key > 0xbe && key < 0xfe)) && key != 0x25) {
          text[length] = char(key);
          ++length;
          setCursorPos(length);
          draw();
          aObject::handleEvent(event);
          return;
        }
      }
      break;
    case 0x13:
      if (event->wParam == 0) {
        blink = blink == 0 ? 1 : 0;
        aObject::handleEvent(event);
        return;
      }
      break;
    case 0x1e:
      if (event->wParam == 7) {
        application->AddTimer(this, 0, int32_t(logGenHooks.caretBlinkTime ? logGenHooks.caretBlinkTime() : 530), 0, 0, 0);
        aObject::handleEvent(event);
        return;
      }
      if (event->wParam == 8) {
        application->RemoveTimer(this, 0);
        aObject::handleEvent(event);
        return;
      }
      break;
  }
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x0070c160 lChatInput::setCursorPos
void lChatInput::setCursorPos(int32_t position) {
  char saved = 0;
  if (position < length) {
    saved = text[position];
    text[position] = 0;
  }
  char* line = text;
  cursorX = 0x14;
  cursorY = 0;
  if (text[0] != 0) {
    int32_t fits = font->charactersToWidth(reinterpret_cast<uint8_t*>(line), width() - 0x18, 0);
    while (fits > 0 && fits < int32_t(std::strlen(line))) {
      line += fits;
      fits = font->charactersToWidth(reinterpret_cast<uint8_t*>(line), width() - 0x14, 0);
      cursorY += font->height() + 3;
    }
    cursorX = font->width(reinterpret_cast<uint8_t*>(line)) + 0x15;
  }
  if (saved != 0) text[position] = saved;
}
