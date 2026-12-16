#include "Terrain/terrmap.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Camera/camera.h"
#include "Engine/bitflag.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Lib/File.h"
#include "Object/bldng.h"
#include "Object/cmponent.h"
#include "Object/gameobj.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/tbldng.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Lib/aError.h"
#include "Sound/radio.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "Engine/font.h"
#include "iface/iface.h"
#include "gui/atextbox.h"
#include "sprite/mactor.h"
#include "Vfx/vfx.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "Camera/viewwin.h"
#include "Object/comndr.h"
#include "gui/afont.h"
#include "main.h"
#include "mission/scenario.h"
#include <vector>
#include "Object/artlry.h"
#include "Object/contact.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx3d.h"
#include "crt/ftol.h"
#include "crt/qsort.h"
#include "Color/Color.h"
#include "crt/x87cmp.h"
#include "gui/display.h"

TacticalMapHooks tacticalMapHooks;
int32_t realSalvageCount = 0;  // 0x0080a3f0
char* statusString[4] = {};    // 0x0080a3b8
char* typeString[5] = {};      // 0x0080a3c8
char callingText[0x40] = {};   // 0x0080a378
vector_3d tacMapCenter = {};   // 0x0080a3e0
float tacFrameLength = 0.0f;   // 0x0080a3f4
int32_t onNow = 0;             // 0x0080a3f8

namespace {
constexpr float kRoot = 0.70710677f;  // 0x0077f0cc; 0x0077f0c4 is its negative
constexpr float kMapRight = 130.0f;   // 0x007849fc
constexpr float kMapMid = 65.0f;      // 0x007849f8
constexpr float kOffsetX = 71.0f;     // 0x0078426c
constexpr float kOffsetY = 99.0f;     // 0x00784268
constexpr float kTop = 34.0f;         // 0x0078427c
constexpr float kLeft = 6.0f;         // 0x0077a538
constexpr float kScale = 0.0038461538f;     // 0x00784274
constexpr float kViewScale = 0.0076923077f;  // 0x00784270

// SoundSystem::playDigitalSample (0x73a6f0) with the sample's usual arguments.
void playSample(uint32_t sample) {
  if (tacticalMapHooks.sound) tacticalMapHooks.sound(sample);
  soundSystem->playDigitalSample(sample, 1, nullptr, 0, 0);
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00745b00 ?AddSalvage@TacticalMap@@QAEHPAVGameObject@@@Z (TacticalMap::AddSalvage)
// FIX (A): docs/fixes.md (TacticalMap::AddSalvage).
int32_t TacticalMap::AddSalvage(GameObject* object) {
  const int32_t n = numSalvage;
  if (n >= MAX_SALVAGE) {
    numSalvage = MAX_SALVAGE - 1;
    return 0;
  }
  const int32_t kind = object->objectClass;
  if (kind != 2 && kind != 3 && object->isBuilding() == 0) return 0;
  if (uint8_t(object->status) == 2 && kind == 2) return 0;
  for (int32_t i = 0; i < n; ++i)
    if (salvage[i] == object) return -1;
  if (events.MPlayer == nullptr && object->isBuilding() != 0 && soundSystem != nullptr) soundSystem->playBettySample(2);
  salvage[n] = object;
  ++numSalvage;
  realSalvageCount = numSalvage;
  AddSalvageString(object);  // 0x745830
  if (text != nullptr) text->draw();  // vtable +0x40; FIX (A): docs/fixes.md (TacticalMap::AddSalvage)
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x00745be0 ?RemoveSalvage@TacticalMap@@QAEHPAVGameObject@@H@Z (TacticalMap::RemoveSalvage)
// FIX (A): docs/fixes.md (TacticalMap::RemoveSalvage).
int32_t TacticalMap::RemoveSalvage(GameObject* object, int32_t refresh) {
  int32_t n = numSalvage;
  int32_t i = 0;
  while (i < n && i < MAX_SALVAGE && salvage[i] != object) ++i;
  if (i >= MAX_SALVAGE || salvage[i] != object) return 0;
  --n;
  numSalvage = n;
  realSalvageCount = n;
  for (; i < n; ++i) salvage[i] = salvage[i + 1];
  if (refresh != 0) RefreshSalvage();  // 0x745cd0
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x007405f0 ?setRevealedBitmap@TacticalMap@@QAEXPAD@Z (TacticalMap::setRevealedBitmap)
void TacticalMap::setRevealedBitmap(const char* name) {
  File file;
  FullPathFileName path;
  path.init(terrainPath, name, ".gif");
  if (!fileExists(path)) return;
  file.open(path, READ, 0x32);
  const uint32_t size = file.fileSize();
  if (size == 0) return;
  auto* const gif = static_cast<uint8_t*>(std::malloc(size));
  if (gif == nullptr) return;
  file.read(gif, int32_t(size));
  file.close();
  VFX_GIF_resolution(gif, size);
  auto* const work = static_cast<uint8_t*>(std::malloc(0x502e));
  if (work != nullptr) VFX_GIF_draw(mapPort->frame(), gif, work, size);  // FIX (A): docs/fixes.md (TacticalMap::setRevealedBitmap).
  std::free(gif);
  std::free(work);
}

// MCX.EXE 2.99.7.2601 @ 0x007404d0 ??0TacticalMap@@QAE@XZ (TacticalMap::TacticalMap)
TacticalMap::TacticalMap() {
  field7f8 = -1;  // 0x7404d0 .. 0x7405c0: the rest of the fields start zero
  field558 = -1;
}

// MCX.EXE 2.99.7.2601 @ 0x007405c0 ??_ETacticalMap@@UAEPAXI@Z (TacticalMap::`vector deleting destructor')
TacticalMap::~TacticalMap() { watcher7e8.free(); }

// MCX.EXE 2.99.7.2601 @ 0x00740590 ?resize@TacticalMap@@UAEXJJ@Z (TacticalMap::resize)
void TacticalMap::resize(int32_t, int32_t) {}

// MCX.EXE 2.99.7.2601 @ 0x007405a0 ?enter@TacticalMap@@UAEXXZ (TacticalMap::enter)
void TacticalMap::enter() { inside = -1; }

// MCX.EXE 2.99.7.2601 @ 0x007405b0 ?leave@TacticalMap@@UAEXXZ (TacticalMap::leave)
void TacticalMap::leave() { inside = 0; }

namespace {
void destroyPort(aPort*& port) {
  if (aPort* p = port) {
    p->destroy();
    delete p;
    port = nullptr;
  }
}
void destroyObject(aObject*& object) {
  if (aObject* o = object) {
    o->destroy();
    delete o;
    object = nullptr;
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00742120 ?destroy@TacticalMap@@UAEXXZ (TacticalMap::destroy)
// FIX (A): docs/fixes.md (TacticalMap::destroy).
void TacticalMap::destroy() {
  destroyPort(port55c);
  if (aPort* p = mapPort) {  // 0x742156
    p->frame()->window->buffer = nullptr;  // 0x742165: the map's bitmap is not freed with the port
    p->destroy();
    delete p;
    mapPort = nullptr;
  }
  if (events.theInterface != nullptr)  // FIX (A): the original writes theInterface +0x9c without a check.
    events.theInterface->tacMap = nullptr;  // +0x9c
  for (ArtilleryButton*& b : artilleryButtons) {  // 0x74219b
    aObject* o = b;
    destroyObject(o);
    b = nullptr;
  }
  for (aButton*& b : scrollButtons) {  // 0x7421d7
    aObject* o = b;
    destroyObject(o);
    b = nullptr;
  }
  for (aButton** b : {&zoomInButton, &zoomOutButton}) {  // 0x780[4] and [5]
    aObject* o = *b;
    destroyObject(o);
    *b = nullptr;
  }
  for (aObject*& o : palButtons) destroyObject(o);  // 0x74220f
  for (aObject*& o : objects7a0) destroyObject(o);  // 0x742247
  destroyObject(object75c);
  destroyObject(object79c);
  destroyObject(object798);
  {
    aObject* o = text;
    destroyObject(o);
    text = nullptr;
  }
  destroyObject(object740);
  {
    aObject* o = videoWindow;
    destroyObject(o);
    videoWindow = nullptr;
  }
  for (aPort*& p : ports574) destroyPort(p);  // 0x742369
  destroyPort(port564);
  destroyPort(port568);
  if (aPort* p = port56c) {  // 0x742407
    p->destroy();
    delete p;
    port56c = nullptr;
    if (events.MPlayer == nullptr) port570 = nullptr;  // 0x74243d: dropped, not freed
  }
  destroyPort(port570);
  destroyObject(object588);
  destroyObject(object584);
  destroyObject(object58c);
  destroyObject(object7ac);
  destroyObject(object7b0);
  {
    aObject* o = chatWindow;
    destroyObject(o);
    chatWindow = nullptr;
  }
  destroyObject(object7b8);
  destroyObject(object7b4);
  guiHeap->free(heapBlock7cc);  // 0x74258a
  heapBlock7cc = nullptr;
  inside = 0;
  aObject::destroy();
  for (char** s = typeString; s < typeString + 5; ++s) {  // 0x80a3c8
    systemHeap->free(*s);
    *s = nullptr;
  }
  for (char** s = statusString; s < statusString + 4; ++s) {  // 0x80a3b8
    systemHeap->free(*s);
    *s = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007436d0 ?worldToTacMap@TacticalMap@@QAEXAAVvector_3d@@H@Z (TacticalMap::worldToTacMap)
void TacticalMap::worldToTacMap(vector_3d& v, int32_t keepScale) {
  const double xk = double(v.x) * kRoot;
  const double yk = double(v.y) * kRoot;
  v.x = float(xk + yk);
  const float t = float(yk - xk);
  v.y = t;
  if (keepScale != 0) {  // 0x743708
    const double divisor = double(scale);
    const double tx = double(v.x) / divisor;
    v.x = float(tx);
    const double ty = double(t) / divisor;
    v.y = float(ty);
    v.z = float(double(v.z) / divisor);
    const double z = double(zoom);
    v.x = float((tx + double(kOffsetX)) - double(kMapRight) / double(mapWidth) * z * double(scrollX));
    v.y = float((double(kMapMid) - ty + double(kTop)) - double(kMapRight) / double(mapHeight) * z * double(scrollY));
    return;
  }
  const double divisor = double(zoom) * double(scale);  // 0x743781
  const float tx = float(double(v.x) / divisor);
  v.x = tx;
  const float ty = float(double(t) / divisor);
  v.y = ty;
  v.z = float(double(v.z) / divisor);
  v.x = float(double(tx) + double(kMapMid));
  v.y = float(double(kMapMid) - double(ty));
}

// MCX.EXE 2.99.7.2601 @ 0x007437d0 ?tacMapToWorld@TacticalMap@@QAEXAAVvector_3d@@H@Z (TacticalMap::tacMapToWorld)
void TacticalMap::tacMapToWorld(vector_3d& v, int32_t keepScale) {
  v.z = 0.0f;
  if (keepScale != 0) {  // 0x7437e3
    const double z = double(zoom);
    v.x = float(double(kMapRight) / double(mapWidth) * z * double(scrollX) + double(v.x) - double(kLeft));
    v.y = float(double(kMapRight) / double(mapHeight) * z * double(scrollY) + double(v.y) - double(kTop));
  }
  const double x = double(v.x) - double(kMapMid);  // 0x743829
  v.x = float(x);
  const float y = float(double(kMapMid) - double(v.y));
  v.y = y;
  if (keepScale != 0) {
    v.x = float(x * double(scale));
    v.y = float(double(y) * double(scale));
  } else {  // 0x743861
    const double divisor = double(zoom) * double(scale);
    v.x = float(x * divisor);
    v.y = float(double(y) * divisor);
  }
  const double a = double(v.x);  // 0x74387d
  const double b = double(v.y);
  v.x = float(a * kRoot + b * -kRoot);
  v.y = float(b * kRoot - a * -kRoot);
  v.z = 0.0f;
  v.z = land->getTerrainElevation(v);
}

// MCX.EXE 2.99.7.2601 @ 0x00747600 ?positionOnMap@TacticalMap@@QAE?AVvector_3d@@V2@@Z (TacticalMap::positionOnMap)
vector_3d TacticalMap::positionOnMap(vector_3d position) {
  vector_3d t = position;
  worldToTacMap(t, 0);
  int32_t clamped = 0;
  if (!(t.x >= 0.0)) {  // 0x747638 (C0)
    t.x = 0.0f;
    clamped = -1;
  } else if (t.x > kMapRight) {
    t.x = kMapRight;
    clamped = -1;
  }
  if (!(t.y >= 0.0)) {  // 0x747667 (C0)
    t.y = 0.0f;
  } else if (t.y > kMapRight) {
    t.y = kMapRight;
  } else if (clamped == 0) {
    return vector_3d{0.0f, 0.0f, 0.0f};  // 0x7476c1
  }
  tacMapToWorld(t, 0);
  return vector_3d{float(double(position.x) - double(t.x)), float(double(position.y) - double(t.y)), 0.0f};
}

// MCX.EXE 2.99.7.2601 @ 0x007454c0 ?centerOnObject@TacticalMap@@QAEXPAVGameObject@@@Z (TacticalMap::centerOnObject)
void TacticalMap::centerOnObject(GameObject* object) {
  const _ObjectPosition* at = object->getObjPosition();  // vtable +0x16c
  scrollX = at->col - field510;
  scrollY = at->row - field510;
}

// MCX.EXE 2.99.7.2601 @ 0x00745500 ?scrollMap@TacticalMap@@QAEXJJ@Z (TacticalMap::scrollMap)
void TacticalMap::scrollMap(int32_t dx, int32_t dy) {
  const int32_t oldX = scrollX;
  const int32_t oldY = scrollY;
  const int32_t newX = oldX + dx;
  scrollX = newX;
  const int32_t newY = oldY + dy;
  scrollY = newY;
  const int32_t halfW = mapWidth >> 1;
  const int32_t quarterW = halfW / zoom;
  const int32_t halfH = mapHeight >> 1;
  const int32_t left = newX - quarterW + halfW;
  const int32_t quarterH = halfH / zoom;
  const int32_t top = newY - quarterH + halfH;
  const int32_t right = quarterW - halfW + mapWidth + newX;
  const int32_t bottom = quarterH - halfH + mapHeight + newY;
  if (!(left >= 0 && left <= mapWidth - 1 && right >= 0 && right <= mapWidth - 1)) scrollX = oldX;  // 0x7455b3
  if (!(top >= 0 && top <= mapHeight - 1 && bottom >= 0 && bottom <= mapHeight - 1)) scrollY = oldY;  // 0x7455e0
}

// MCX.EXE 2.99.7.2601 @ 0x00745600 ?setScrollMapPosition@TacticalMap@@QAEXJJ@Z (TacticalMap::setScrollMapPosition)
void TacticalMap::setScrollMapPosition(int32_t x, int32_t y) {
  int32_t xDone = 0;
  int32_t yDone = 0;
  const int32_t oldX = scrollX;
  const int32_t oldY = scrollY;
  scrollY = y;
  const int32_t step = events.theInterface->tacScrollSpeed;
  scrollX = x;
  const int32_t stepX = x > oldX ? -step : step;
  const int32_t stepY = y > oldY ? -step : step;
  while (xDone == 0 || yDone == 0) {  // 0x74565b
    const int32_t halfW = mapWidth >> 1;
    const int32_t quarterW = halfW / zoom;
    const int32_t halfH = mapHeight >> 1;
    const int32_t left = scrollX - quarterW + halfW;
    const int32_t quarterH = halfH / zoom;
    const int32_t top = scrollY - quarterH + halfH;
    const int32_t right = quarterW - halfW + mapWidth + scrollX;
    const int32_t bottom = quarterH - halfH + mapHeight + scrollY;
    if (left >= 0 && left <= mapWidth - 1 && right >= 0 && right <= mapWidth - 1)
      xDone = -1;
    else
      scrollX += stepX;  // 0x74570a
    if (top >= 0 && top <= mapHeight - 1 && bottom >= 0 && bottom <= mapHeight - 1)
      yDone = -1;
    else
      scrollY += stepY;  // 0x745748
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007475e0 ?toggleZoom@TacticalMap@@QAEXXZ (TacticalMap::toggleZoom)
void TacticalMap::toggleZoom() {
  aToolButton* const button = static_cast<aToolButton*>(palButtons[7]);  // +0x77c
  button->pushed = button->pushed == 0 ? 1 : 0;
  button->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x00745770 ?GetVideoRect@TacticalMap@@QAE?AUtagRECT@@XZ (TacticalMap::GetVideoRect)
GuiRect TacticalMap::GetVideoRect() {
  Font* const font = lineFont;
  const int32_t height = font->height;
  font->scaled = 0;  // 0x745786
  font->scale = 1.0f;
  const int32_t pad = height + 4;
  font->scale = 2.0f;
  font->scaled = 1;
  VideoWindow* const window = videoWindow;
  const int32_t left = window->globalX();
  const int32_t top = window->globalY() + pad;
  const int32_t right = window->width();
  const int32_t bottom = window->height() - pad;
  return GuiRect{left, top, right, bottom};
}

// MCX.EXE 2.99.7.2601 @ 0x00745d50 ?HideMe@TacticalMap@@UAEXH@Z (TacticalMap::HideMe)
// FIX (A): docs/fixes.md (TacticalMap::HideMe).
void TacticalMap::HideMe(int32_t hide) {
  if (slide != 0) return;
  if (hide != 0) {
    if (videoWindow->star != nullptr && soundSystem->currentMessage != nullptr) {  // FIX (A): no current message
      RadioData* const message = soundSystem->currentMessage;
      if (soundGame.stopMessageMovie) soundGame.stopMessageMovie(message->movie);  // vtable +0x134
      if (void* const movie = message->movie) {
        if (soundGame.deleteMessageMovie) soundGame.deleteMessageMovie(movie);  // delete, vtable +0
      }
      message->movie = nullptr;
      message->smack = nullptr;
      videoWindow->SetStar(nullptr);  // 0x7403f0
    }
  } else {  // 0x745ddb
    application->RemoveTimer(this, 1);
    if (object7b4 != nullptr) object7b4->ShowGUIWindow(0);
    if (object7b8 != nullptr) object7b8->ShowGUIWindow(0);
  }
  if (hidden == hide) return;
  if (events.turn > 1) playSample(0x3b);
  if (hide != 0) {  // 0x745e48
    savedX = globalX();
    savedY = globalY();
    slide = 2 - globalX() - width();
    hidden = hide;
    return;
  }
  if (savedX != globalX()) {  // 0x745e7e
    hidden = hide;
    slide = savedX - globalX();
    return;
  }
  hidden = hide;  // 0x745ea1
  slide = savedY - globalY();
}

// MCX.EXE 2.99.7.2601 @ 0x007476e0 ?handleChatMessage@TacticalMap@@QAEXKPBX@Z (TacticalMap::handleChatMessage)
void TacticalMap::handleChatMessage(uint32_t from, const void* message) {
  chatWindow->handleNetworkMessage(from, message);
  if (IsHidden() != 0 || field7c4 != 3) {  // 0x747703
    field7c0 = -1;
    application->AddTimer(this, 1, 500, 0, 0, 0);
    if (field7c4 == 3) {
      if (object7b4 != nullptr) object7b4->ShowGUIWindow(-1);
    } else if (object7b8 != nullptr) {
      object7b8->ShowGUIWindow(-1);
    }
  }
  if (soundSystem != nullptr) playSample(0x11);
}

// MCX.EXE 2.99.7.2601 @ 0x00747790 ?activateArtillery@TacticalMap@@QAEXJH@Z (TacticalMap::activateArtillery)
void TacticalMap::activateArtillery(int32_t index, int32_t on) {
  if (index < 0 || index > 3) return;
  ArtilleryButton* const button = artilleryButtons[index];
  aEvent event;
  if (on != 0) {
    if (button->armed != 0) return;
    button->armed = -1;
    event.clear();
    event.type = 1;
    button->handleEvent(&event);  // vtable +0x54
    event.type = 4;
  } else {  // 0x7477e8
    button->armed = 0;
    event.clear();
    event.type = 8;
    event.key = 0x1b;
  }
  button->handleEvent(&event);
}

namespace {
// The four scroll buttons' callbacks share one body: 0x73edf0, 0x73eed0, 0x73efb0 and 0x73f090.
void tacticalScrollButton(aObject* object, aEvent* event, int32_t dx, int32_t dy) {
  const int32_t edgeWait = events.theInterface->scrollStart;
  switch (event->type) {
    case 1:  // EVENT_LEFT_DOWN
      application->AddTimer(object, 4, edgeWait, 0, 0, 0);
      Terrain::terrainTacticalMap->scrollMap(dx, dy);
      break;
    case 4:  // EVENT_LEFT_UP
      application->RemoveTimer(object, 4);
      application->RemoveTimer(object, 5);
      break;
    case 0x13:  // EVENT_TIMER
      Terrain::terrainTacticalMap->scrollMap(dx, dy);
      if (event->wParam == 4) {
        application->RemoveTimer(object, 4);
        application->AddTimer(object, 5, int32_t(events.theInterface->scrollStart) / 5, 0, 0, 0);
      }
      break;
    default:
      break;
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0073edf0 ?TMCUp@@YAXPAVaObject@@PAVaEvent@@@Z (TMCUp)
void TMCUp(aObject* object, aEvent* event) { tacticalScrollButton(object, event, 0, -events.theInterface->tacScrollSpeed); }
// MCX.EXE 2.99.7.2601 @ 0x0073eed0 ?TMCLeft@@YAXPAVaObject@@PAVaEvent@@@Z (TMCLeft)
void TMCLeft(aObject* object, aEvent* event) { tacticalScrollButton(object, event, events.theInterface->tacScrollSpeed, 0); }
// MCX.EXE 2.99.7.2601 @ 0x0073efb0 ?TMCDown@@YAXPAVaObject@@PAVaEvent@@@Z (TMCDown)
void TMCDown(aObject* object, aEvent* event) { tacticalScrollButton(object, event, 0, events.theInterface->tacScrollSpeed); }
// MCX.EXE 2.99.7.2601 @ 0x0073f090 ?TMCRight@@YAXPAVaObject@@PAVaEvent@@@Z (TMCRight)
void TMCRight(aObject* object, aEvent* event) { tacticalScrollButton(object, event, -events.theInterface->tacScrollSpeed, 0); }

namespace {
// The eye's position on the map after a zoom (TMCZoomIn 0x73f1ef, TMCZoomOut 0x73f443).
void zoomCenterOnEye(TacticalMap* map) {
  vector_3d v = eye->position;
  map->scrollY = 0;
  map->scrollX = 0;
  const float sx = float(double(map->mapWidth) * double(kViewScale) / double(map->zoom));
  const float sy = float(double(map->mapHeight) * double(kViewScale) / double(map->zoom));
  if (map->zoom == 1) return;
  map->worldToTacMap(v, -1);
  const float y = float(double(v.y) - double(kOffsetY));
  const float x = float((double(v.x) - double(kOffsetX)) * double(sx));
  const int32_t scrollToY = crt_ftol(double(y) * double(sy));  // 0x73f286
  const int32_t scrollToX = crt_ftol(double(x));  // 0x73f28f
  map->setScrollMapPosition(scrollToX, scrollToY);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0073f170 ?TMCZoomIn@@YAXXZ (TMCZoomIn)
void TMCZoomIn() {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  const int32_t doubled = map->zoom * 2;
  map->zoom = doubled;
  const int32_t half = map->field510 >> 1;
  if (doubled > 8) {
    map->zoom = 8;
  } else {
    playSample(0x44);
    map->field530 += half / map->zoom;
  }
  map->scale = float(double(map->baseScale) * double(kScale) / double(map->zoom));
  if (eye != nullptr) zoomCenterOnEye(map);
  if (map->zoom == 8) {  // 0x73f2b4
    map->zoomInButton->disabled = -1;
    map->zoomInButton->draw();
  }
  map->zoomOutButton->disabled = 0;
  map->zoomOutButton->draw();
  for (aButton* b : map->scrollButtons) {  // 0x73f2e9
    b->disabled = 0;
    b->draw();
  }
  map->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0073f340 ?TMCZoomOut@@YAXXZ (TMCZoomOut)
void TMCZoomOut() {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  map->field530 -= (map->field510 >> 1) / map->zoom;
  if (map->field530 < 0) map->field530 = 0;
  map->zoom >>= 1;
  if (map->zoom == 0)
    map->zoom = 1;
  else
    playSample(0x45);
  if (map->zoom == 1) {  // 0x73f3ab
    map->zoomOutButton->disabled = -1;
    map->zoomOutButton->draw();
    for (aButton* b : map->scrollButtons) {
      b->disabled = -1;
      b->draw();
    }
  }
  map->zoomInButton->disabled = 0;  // 0x73f40d
  map->zoomInButton->draw();
  map->scale = float(double(map->baseScale) * double(kScale) / double(map->zoom));
  if (eye != nullptr) zoomCenterOnEye(map);
  map->draw();
}

namespace {

void setPilotIcon(int32_t partId) {  // theInterface +0x30, its aBaseBar +0xc (0x7401c4)
  events.theInterface->mechBar->pressedId = partId;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00740140 ?init@VideoWindow@@UAEJJJJJPAD@Z (VideoWindow::init)
int32_t VideoWindow::init(int32_t x, int32_t y, int32_t w, int32_t h, const char* name) {
  std::memcpy(&pilotX, guiHeap->at(heapObjectAddress(guiHeap, this)) + 0x4b0, 16);  // +0x4b0..+0x4bc not written: docs/tacmap.md
  star = nullptr;
  return aObject::init(x, y, w, h, name);
}

// MCX.EXE 2.99.7.2601 @ 0x00740170 ?draw@VideoWindow@@UAEXXZ (VideoWindow::draw)
void VideoWindow::draw() {
  if (star == nullptr) {  // 0x740363
    if (backgroundPort != nullptr) backgroundPort->copyTo(portValue->frame(), 0, 0, -1);
    return;
  }
  if (!(double(shownAt) + 0.5 >= double(events.scenarioTime))) {  // 0x7401a3 (C0)
    if (blink == 0) {  // 0x7401d1
      blink = -1;
      setPilotIcon(star->vehicle->partId);
    } else {
      blink = 0;
      setPilotIcon(-1);
    }
  }
  lineFont->scaled = 0;
  lineFont->scale = 1.0f;
  FillBox(1, 1, int16_t(width() - 2), 0xb, 0x10);
  MechWarrior* const pilot = star;
  lineFont->print(3, 3, pilot->callsign, 0xe3, portValue->frame());
  lineFont->scale = 2.0f;
  lineFont->scaled = 1;
  vector_3d position = pilot->vehicle->getPosition();  // vtable +0x6c
  TacticalMap* const map = Terrain::terrainTacticalMap;
  map->worldToTacMap(position, -1);
  pilotX = float(double(map->globalX()) + double(position.x));  // 0x7402aa
  const float y = float(double(map->globalY()) + double(position.y));  // 0x7402bd
  pilotY = y;
  if (!(pilotX >= 6.0f) || pilotX > 136.0f || !(y >= 34.0f) || y > 164.0f) {  // 0x7402da, 0x7402fd (C0)
    pilotX = anchorX;
    pilotY = anchorY;
  }
  anchorX = float(width() / 2 + globalX());  // 0x740348
  anchorY = float(globalY());  // 0x740358
}

// MCX.EXE 2.99.7.2601 @ 0x00740390 ?display@VideoWindow@@UAEXXZ (VideoWindow::display)
void VideoWindow::display() {
  if (star != nullptr) {
    const int32_t y = crt_ftol(pilotY);  // 0x7403a7..0x7403cb
    const int32_t x = crt_ftol(pilotX);
    const int32_t baseY = crt_ftol(anchorY);
    const int32_t baseX = crt_ftol(anchorX);
    VFX_line_draw(Terrain::terrainTacticalMap->frame(), baseX, baseY, x, y, 0, 0x1f);  // vtable +0x24
  }
  aObject::display();
}

// MCX.EXE 2.99.7.2601 @ 0x007403f0 ?SetStar@VideoWindow@@QAEXPAVMechWarrior@@@Z (VideoWindow::SetStar)
void VideoWindow::SetStar(MechWarrior* pilot) {
  if (pilot != nullptr) {
    shownAt = float(double(events.scenarioTime) - 0.5);  // 0x740413
    blink = 0;
    star = pilot;
    setPilotIcon(pilot->vehicle->partId);
    draw();  // vtable +0x40
    return;
  }
  if (star != nullptr) {  // 0x74044d
    setPilotIcon(-1);
    Mover* const vehicle = star->vehicle;
    const int32_t selected = events.theInterface->IsSelected(vehicle->partId);
    vehicle->setSelected(selected != 0 ? 1 : 0);  // vtable +0xfc
  }
  star = nullptr;  // 0x7404b0
  draw();
}

// MCX.EXE 2.99.7.2601 @ 0x00745830 ?AddSalvageString@TacticalMap@@IAEXPAVGameObject@@@Z (TacticalMap::AddSalvageString)
// FIX (A): docs/fixes.md (TacticalMap::AddSalvageString).
void TacticalMap::AddSalvageString(GameObject* object) {
  if (text == nullptr) return;
  char line[64];
  const int32_t kind = object->objectClass;
  auto printItems = [&](const MoverInventoryItem* first, int32_t count) {
    for (int32_t k = 0; k < count; ++k) {
      const MoverInventoryItem& item = first[k];
      const MasterComponent& master = MasterComponentList[item.masterId];
      if (int32_t(item.health) == int32_t(master.health)) {
        std::snprintf(line, sizeof line, "    %s", master.abbreviation);  // 0x7a3ac4
        text->Print(line, 0xc);  // vtable +0x134
      }
    }
  };
  if (kind == 2) {
    Mover* const mover = static_cast<Mover*>(object);
    std::snprintf(line, sizeof line, "%s", mover->getIfaceName());  // vtable +0x368, 0x78ab94
    text->Print(line, 0xb);
    printItems(mover->inventory + mover->numOther, mover->numWeapons);
    if (mover->field134[3] != 0xff) {  // FIX (A): docs/fixes.md (TacticalMap::AddSalvageString), 0x00745909
      const MoverInventoryItem& sensor = mover->inventory[mover->field134[3]];  // +0x137
      const MasterComponent& master = MasterComponentList[sensor.masterId];
      if (int32_t(sensor.health) == int32_t(master.health)) {
        std::snprintf(line, sizeof line, "    %s", master.abbreviation);
        text->Print(line, 0x1f);
      }
    }
    text->Print(nullptr, 0x1f);
  } else if (kind == 3) {
    std::snprintf(line, sizeof line, "%s", static_cast<Mover*>(object)->getIfaceName());
    text->Print(line, 0xb);
    for (SalvageItem* item = object->getSalvage(); item != nullptr; item = item->next) {  // vtable +0x188
      std::snprintf(line, sizeof line, "    %i %s", int32_t(item->field01), MasterComponentList[item->field00].abbreviation);  // 0x7a3ab8
      text->Print(line, 0x1f);
    }
    text->Print(nullptr, 0x1f);
  } else {
    if (object->isBuilding() == 0) {  // vtable +0x114, 0x745a2b
      text->ResetPortSize();
      return;
    }
    SalvageItem* item = object->getSalvage();
    line[0] = 0;  // FIX (A): the original prints whatever its buffer held for any class but 0x10 and 0x1b
    if (kind == 0x10) std::snprintf(line, sizeof line, "%s", static_cast<Building*>(object)->name);  // +0xec
    else if (kind == 0x1b) std::snprintf(line, sizeof line, "%s", static_cast<TreeBuilding*>(object)->name);  // +0x118
    text->Print(line, 0xb);
    for (; item != nullptr; item = item->next) {
      std::snprintf(line, sizeof line, "    %i %s", int32_t(item->field01), MasterComponentList[item->field00].abbreviation);
      text->Print(line, 0x1f);
    }
    text->Print(nullptr, 0x1f);
  }
  text->ResetPortSize();  // 0x617550
}

// MCX.EXE 2.99.7.2601 @ 0x00745c60 ?UpdateSalvage@TacticalMap@@QAEXXZ (TacticalMap::UpdateSalvage)
void TacticalMap::UpdateSalvage() {
  for (int32_t i = 0; i < numSalvage; ++i) {
    GameObject* const object = salvage[i];
    if (object == nullptr) continue;
    const int32_t kind = object->objectClass;
    if ((kind == 2 || kind == 3 || kind == 4 || kind == 8) && object->isDestroyed() != 0) {  // vtable +0xbc
      RemoveSalvage(object, -1);  // 0x745be0
      i = -1;
    }
  }
  RefreshSalvage();
}

// MCX.EXE 2.99.7.2601 @ 0x00745cd0 ?RefreshSalvage@TacticalMap@@QAEXXZ (TacticalMap::RefreshSalvage)
// FIX (A): docs/fixes.md (TacticalMap::AddSalvageString).
void TacticalMap::RefreshSalvage() {
  if (text == nullptr) return;
  const int32_t firstPixel = text->firstPixel;  // +0x4ac
  text->Clear();  // vtable +0x13c
  for (int32_t i = 0; i < numSalvage; ++i) AddSalvageString(salvage[i]);
  text->firstPixel = firstPixel;
  text->ResetPortSize();
  text->PositionScrollTab();
  text->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x00747570 ?SetDataDisplayMode@TacticalMap@@QAEXDH@Z (TacticalMap::SetDataDisplayMode)
void TacticalMap::SetDataDisplayMode(int8_t mode, int32_t quiet) {
  if (dataDisplayMode == mode) return;
  dataDisplayMode = mode;
  field804 = -1;
  for (int32_t i = 0; i < 3; ++i) static_cast<aToolButton*>(objects7a0[i])->pushed = mode == i ? 1 : 0;  // +0x4c8
  if (quiet == 0) playSample(0x47);  // 0x73a6f0
}

// MCX.EXE 2.99.7.2601 @ 0x00747410 ?updateOrderPalette@TacticalMap@@QAEXXZ (TacticalMap::updateOrderPalette)
// FIX (A): docs/fixes.md (TacticalMap::updateOrderPalette).
void TacticalMap::updateOrderPalette() {
  if (events.theInterface == nullptr) return;
  auto button = [&](int32_t i) { return static_cast<ToolPalButton*>(palButtons[i]); };
  const int32_t picked = events.theInterface->order;
  if (picked != 0) {
    for (int32_t i = 0; i < 8; ++i) {
      ToolPalButton* const b = button(i);
      if (b->order == picked) {
        if (b->pushed == 0) {
          b->pushed = -1;
          b->draw();  // vtable +0x40
        }
      } else if (b->pushed != 0) {
        b->pushed = 0;
        b->draw();
      }
    }
    return;
  }
  const int32_t any = events.theInterface->AnySelected(0);
  if (any == 0) {
    for (int32_t i = 0; i < 7; ++i) {
      ToolPalButton* const b = button(i);
      if (b->pushed != 0) {
        b->pushed = 0;
        events.theInterface->order = 0;
        events.theInterface->field18 = 0;
      }
      if (b->disabled == 0) {
        b->disabled = -1;
        b->draw();
        b->draw();
      }
    }
    return;
  }
  for (int32_t i = 0; i < 7; ++i) {  // 0x7474a6
    ToolPalButton* const b = button(i);
    if (b->pushed != 0) {
      b->pushed = 0;
      b->draw();
    }
    if (b->order == 0x11) {
      const int32_t jumper = events.theInterface->JumperSelected();
      const int32_t want = jumper == 0 ? 1 : 0;
      if (b->disabled != want) {
        b->disabled = want;
        b->draw();
        b->draw();
      }
    } else if (b->disabled != 0) {
      b->disabled = 0;
      b->draw();
      b->draw();
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007465e0 ?SetID@TacticalMap@@QAEXJ@Z (TacticalMap::SetID)
// FIX (A): docs/fixes.md (TacticalMap::SetID).
void TacticalMap::SetID(int32_t partId) {
  BaseObject* const object = objectList != nullptr ? objectList->findObjectFromPart(partId) : nullptr;
  if (field7c4 != 1) {  // 0x746605
    shown = object;
    return;
  }
  field804 = -1;
  for (aPort* port : ports574)
    if (port != nullptr) port->destroy();  // vtable +4
  if (object == nullptr) return;
  const int32_t kind = object->objectClass;
  if (kind != 2 && kind != 3 && kind != 4 && kind != 8) return;
  File file;
  FullPathFileName path;
  char name[20] = {};  // FIX (A): classes 4 and 8 name an uninitialized buffer in the original
  port568->copyTo(portValue->frame(), 0, 0, -1);
  field7f8 = -1;
  auto* const first = static_cast<aButton*>(objects7a0[0]);
  if (kind == 2) {
    first->setUpPicture("mfddbh01.tga");  // 0x7a3754
    first->setDownPicture("mfddbg01.tga");
    first->setGrayPicture("mfddbn01.tga");
    first->moveTo(0xf, 0xcc, 0);  // vtable +0x1c
    objects7a0[2]->moveTo(0x56, 0xcc, 0);
    objects7a0[1]->ShowGUIWindow(-1);  // vtable +0xfc
    std::snprintf(name, sizeof name, "mechrep%02i", object->getObjectType()->iconNumber);  // vtable +0x10, 0x7a3b0c
    ports574[0]->init(static_cast<GameObject*>(object)->getPilot()->picture);  // vtable +0x110
  } else if (kind == 3) {
    first->setUpPicture("mfddbh00.tga");
    first->setDownPicture("mfddbg00.tga");
    first->setGrayPicture("mfddbn00.tga");
    first->moveTo(0x21, 0xcc, 0);
    objects7a0[2]->moveTo(0x4b, 0xcc, 0);
    objects7a0[1]->ShowGUIWindow(0);
    if (dataDisplayMode == 1) SetDataDisplayMode(0, 0);
    auto* const vehicle = static_cast<GroundVehicle*>(object);
    for (int32_t k = 0; k < vehicle->seats; ++k)  // +0x924
      if (vehicle->seatPilots[k] != nullptr) ports574[k]->init(vehicle->seatPilots[k]->picture);  // +0x914
    if (object->getObjectType()->iconNumber == 0)
      std::snprintf(name, sizeof name, "vr106");
    else
      std::snprintf(name, sizeof name, "vr%i", object->getObjectType()->iconNumber);
  }
  path.init(artPath, name, ".shp");  // 0x78e540
  if (file.open(path, READ, 0x32) != 0) Fatal(0, "Unable to open damage display shape file", nullptr);
  if (heapBlock7cc != nullptr) guiHeap->free(heapBlock7cc);
  heapBlock7cc = guiHeap->malloc(file.getLength());
  if (heapBlock7cc == nullptr) {
    file.close();
    Fatal(0, "Not enough memory for damage display shape file", nullptr);
  }
  file.read(static_cast<uint8_t*>(heapBlock7cc), int32_t(file.getLength()));
  file.close();
  shown = object;  // 0x7468e9
  draw();  // vtable +0x40
}

namespace {

// 0x73fc7f, 0x73fd2f, 0x73fddf, and SetDisplayType's 0x744e8c
void releaseVideoStar(VideoWindow* const window) {
  if (window->star == nullptr) return;
  RadioData* const message = soundSystem->currentMessage;  // +0x264
  if (message != nullptr && message->movie != nullptr) {   // FIX (A): no current message
    if (soundGame.stopMessageMovie) soundGame.stopMessageMovie(message->movie);  // vtable +0x134
    if (message->movie != nullptr && soundGame.deleteMessageMovie) soundGame.deleteMessageMovie(message->movie);  // delete, vtable +0; 0x73fcc0
    message->movie = nullptr;
    message->smack = nullptr;
  }
  window->SetStar(nullptr);  // 0x7403f0
}

void switchTo(int32_t type) {
  Terrain::terrainTacticalMap->HideMe(0);  // vtable +0x108
  if (Terrain::terrainTacticalMap->field7c4 == type) return;
  Terrain::terrainTacticalMap->SetDisplayType(type);  // 0x744e10
  if (type != 0) releaseVideoStar(Terrain::terrainTacticalMap->videoWindow);
}

// 0x73f8d6
void clearCalling() {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  map->calling = 0;
  map->field7f8 = -1;
  map->helpText = nullptr;
  application->fieldae0 = 0;  // +0xae0
  application->SetCurrentCursor(0);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0073ec90 ?TogglePalette@@YAXXZ (TogglePalette)
void TogglePalette() {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  if (map->IsShowing() == 0) return;  // vtable +0x104
  map->object798->ShowGUIWindow(map->object798->IsShowing() == 0 ? 1 : 0);  // vtable +0xfc
  if (map->object798->IsShowing() != 0) {  // 0x73ece5
    InterfaceObject* const iface = events.theInterface;
    for (int32_t i = 0; i < 7; ++i) {
      aToolButton* const button = static_cast<aToolButton*>(map->palButtons[i]);
      if (button->pushed != 0) {  // +0x4c8
        button->pushed = 0;
        iface->order = 0;  // +0xa0
        iface->field18 = 0;
      }
    }
    playSample(0x40);
  } else {
    playSample(0x41);  // 0x73ed4d
  }
  static_cast<aToolButton*>(map->object75c)->pushed = map->object798->IsShowing();
  map->object75c->draw();  // vtable +0x40
}

namespace {
GuiRect rectAt(const void* at) {
  GuiRect r;
  std::memcpy(&r, at, sizeof r);
  return r;
}

void setRect(void* at, int32_t left, int32_t top, int32_t right, int32_t bottom) {
  const GuiRect r{left, top, right, bottom};
  std::memcpy(at, &r, sizeof r);
}

// Windows' PtInRect 0x77a2ac: right and bottom outside.
bool inRect(const GuiRect& r, int32_t x, int32_t y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

constexpr size_t kRect4dc = 0x10;  // the three scroll rectangles at +0x4dc, +0x4ec, +0x4fc
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00744e10 ?SetDisplayType@TacticalMap@@QAEXW4TacmapDisplayTypes@@@Z (TacticalMap::SetDisplayType)
void TacticalMap::SetDisplayType(int32_t type) {
  if (tacticalMapHooks.setDisplayType) return tacticalMapHooks.setDisplayType(this, type);  // FIX (A): test seam only
  field7f8 = -1;
  field804 = -1;
  field7c4 = type;
  text->ShowGUIWindow(0);  // vtable +0xfc
  if (events.MPlayer != nullptr) {
    chatWindow->ShowGUIWindow(0);
    if (application->textObject() == chatWindow->input) application->releaseText();  // 0x744e5f
  }
  auto* const briefing = static_cast<aScrollTextObject*>(object740);
  briefing->ShowGUIWindow(0);
  briefing->Clear();  // vtable +0x13c
  aObject* const scrollers[6] = {scrollButtons[0], scrollButtons[1], scrollButtons[2],
                                 scrollButtons[3], zoomInButton,     zoomOutButton};
  for (aObject* object : scrollers) object->ShowGUIWindow(0);
  videoWindow->ShowGUIWindow(0);
  releaseVideoStar(videoWindow);  // 0x744eb0
  for (aObject* object : objects7a0) object->ShowGUIWindow(0);
  const bool single = events.MPlayer == nullptr;
  auto setPictures = [&](const char* tab, const char* second, const char* third) {
    if (field590 != 0) object58c->port()->init(tab);
    object584->port()->init(single ? second : third);
  };
  auto setScrollers = [&](int32_t upTop, int32_t downTop) {
    object7ac->moveTo(0x7d, upTop, 0);
    setRect(unused4dc, 0x7d, upTop, 0x88, upTop + 0xb);
    object7b0->moveTo(0x7d, downTop, 0);
    setRect(unused4dc + kRect4dc, 0x7d, downTop, 0x88, downTop + 0xb);
  };
  switch (type) {
    case 0:
      setPictures("mfdmts02.tga", "mfdmts01.tga", "mfdmts03.tga");
      field590 = 0;
      port564->copyTo(portValue->frame(), 0, 0, -1);
      for (aObject* object : scrollers) object->ShowGUIWindow(-1);
      videoWindow->ShowGUIWindow(-1);
      break;
    case 1:
      for (aObject* object : objects7a0) object->ShowGUIWindow(-1);
      setPictures("mfddts02.tga", "mfddts01.tga", "mfddts03.tga");
      field590 = 0;
      if (shown == nullptr) {
        PANE* const pane = portValue->frame();
        VFX_pane_wipe(pane, 0x10);
        port568->copyTo(portValue->frame(), 0, 0, -1);
      } else {
        port568->copyTo(portValue->frame(), 0, 0, -1);
        SetID(shown->partId);  // +0xc
      }
      briefing->moveTo(7, 0x5e, 0);  // vtable +0x1c
      briefing->resize(0x74, 0x69);  // vtable +0x20
      briefing->ShowGUIWindow(-1);
      object7ac->moveTo(0x7d, 0x5d, 0);
      setRect(unused4dc, 0x7d, 0x5d, 0x88, 0x68);
      object7b0->moveTo(0x7d, 0xbe, 0);
      setRect(unused4dc + kRect4dc, 0x7d, 0xbe, 0x88, 0xc9);
      setRect(unused4dc + 2 * kRect4dc, 0x7d, 0x68, 0x88, 0xbe);
      briefing->firstPixel = 0;  // +0x4ac
      draw();  // vtable +0x40
      return;
    case 2:
      setPictures("mfdbts02.tga", "mfdbts01.tga", "mfdbts03.tga");
      field590 = 0;
      port56c->copyTo(portValue->frame(), 0, 0, -1);
      briefing->moveTo(5, 0x22, 0);
      briefing->resize(0x76, 0xb8);
      briefing->ShowGUIWindow(-1);
      setScrollers(0x22, 0xcf);
      setRect(unused4dc + 2 * kRect4dc, 0x7d, 0x2d, 0x88, 0xce);
      draw();
      return;
    case 3:
      object58c->port()->init("mfdsts02.tga");
      object584->port()->init(single ? "mfdsts01.tga" : "mfdsts03.tga");
      field590 = -1;
      port570->copyTo(portValue->frame(), 0, 0, -1);
      if (single) {
        text->ShowGUIWindow(-1);
        RefreshSalvage();  // 0x745cd0
        setScrollers(0x22, 0xcf);
        setRect(unused4dc + 2 * kRect4dc, 0x7d, 0x2d, 0x88, 0xce);
        draw();
        return;
      }
      application->RemoveTimer(this, 1);
      if (object7b4 != nullptr) object7b4->ShowGUIWindow(0);
      if (object7b8 != nullptr) object7b8->ShowGUIWindow(0);
      chatWindow->ShowGUIWindow(-1);
      break;
    default:
      break;
  }
  draw();
}

// MCX.EXE 2.99.7.2601 @ 0x00742600 ?handleEvent@TacticalMap@@UAEXPAVaEvent@@@Z (TacticalMap::handleEvent)
// The order local (TacticalOrder::init 0x6c54e0, destroy 0x6c7a30) is never used.
void TacticalMap::handleEvent(aEvent* event) {
  const int32_t eventX = event->x;
  const int32_t eventY = event->y;
  const int32_t x = eventX - globalX();  // vtable +0x38
  const int32_t y = eventY - globalY();  // vtable +0x3c
  if (field7c4 == 0) {
    if (inRect(rectAt(&field4ac[0]), x, y)) {
      zoomInButton->handleEvent(event);  // vtable +0x54
      return;
    }
    if (inRect(rectAt(&field4ac[4]), x, y)) {
      zoomOutButton->handleEvent(event);
      return;
    }
  }
  auto* const briefing = static_cast<aScrollTextObject*>(object740);
  switch (event->type) {
    case EVENT_LEFT_DOWN:
      if (field7c4 == 0 && inRect(mapRect, x, y)) field80c = -1;
      if (y >= 0xe1) {
        TogglePalette();  // 0x742be9
        break;
      }
      if (field7c4 > 0 && field7c4 <= 3) {
        aScrollTextObject* const list = field7c4 == 3 ? text : briefing;
        const GuiRect up = rectAt(unused4dc), down = rectAt(unused4dc + kRect4dc);
        const GuiRect bar = rectAt(unused4dc + 2 * kRect4dc);
        if (inRect(up, x, y)) {
          application->grab(this);
          object7ac->ShowGUIWindow(-1);
          application->AddTimer(this, 4, events.theInterface->scrollStart, 0, 0, 0);
          list->ReceiveClick(-1, 0);
        } else if (inRect(down, x, y)) {
          application->grab(this);
          object7b0->ShowGUIWindow(-1);
          application->AddTimer(this, 4, events.theInterface->scrollStart, 0, 0, 0);
          list->ReceiveClick(1, 0);
        } else if (inRect(bar, x, y)) {
          list->ReceiveClick(0, field7c4 == 3 ? y - bar.top : y - briefing->globalY());
        }
      }
      break;
    case EVENT_LEFT_UP:
      if (field7c4 == 0 && field80c != 0) {
        field80c = 0;
        if (inRect(mapRect, x, y)) {
          vector_3d at{float(x), float(y), 0.0f};
          tacMapToWorld(at, -1);
          mainHolder->GetActivePane()->GetCamera()->changeTarget(nullptr, 0);  // vtable +0x20
          mainHolder->GetActivePane()->GetCamera()->setPosition(at);
        }
      }
      application->RemoveTimer(this, 4);
      application->RemoveTimer(this, 5);
      if (application->grabbedObject() == this) {
        const int32_t upX = eventX - globalX();
        const int32_t upY = eventY - globalY();
        if (upX > 0x8c && upY < 0x1c) HideMe(Terrain::terrainTacticalMap->IsHidden() == 0 ? 1 : 0);  // vtable +0x108, +0x10c
      }
      application->release();
      object7ac->ShowGUIWindow(0);
      object7b0->ShowGUIWindow(0);
      break;
    case EVENT_TIMER: {
      const int32_t which = int32_t(event->wParam);
      if (which == 1) {
        if (field7c0 == 0) {
          if (field7c4 == 3) {
            if (object7b4 != nullptr) object7b4->ShowGUIWindow(-1);
          } else if (object7b8 != nullptr) {
            object7b8->ShowGUIWindow(-1);
            field7c0 = -1;
            break;
          }
          field7c0 = -1;
        } else {
          if (object7b8 != nullptr) object7b8->ShowGUIWindow(0);
          if (object7b4 != nullptr) object7b4->ShowGUIWindow(0);
          field7c0 = 0;
        }
        break;
      }
      if (which == 4) {
        application->RemoveTimer(this, 4);
        application->AddTimer(this, 5, events.theInterface->scrollStart / 5, 0, 0, 0);
      } else if (which != 5) {
        break;
      }
      if (field7c4 > 0 && field7c4 <= 3) {
        aScrollTextObject* const list = field7c4 == 3 ? text : briefing;
        const int32_t timerX = eventX - globalX();
        const int32_t timerY = eventY - globalY();
        if (inRect(rectAt(unused4dc), timerX, timerY)) {
          list->ReceiveClick(-1, 0);
        } else if (inRect(rectAt(unused4dc + kRect4dc), timerX, timerY)) {
          list->ReceiveClick(1, 0);
        }
      }
      break;
    }
    case 0x1a:
      TMCZoomIn();
      break;
    case 0x1b:
      TMCZoomOut();
      break;
    default:
      break;
  }
  aObject::handleEvent(event);
}

namespace {
// The pane the objects are drawn into: the window at +0x594 and its four edges at +0x598 to +0x5a4.
PANE tacPane(const TacticalMap* map) { return PANE{map->window594, map->field598, map->field59c, map->field5a0, map->field5a4}; }
bool isMoverClass(int32_t kind) { return kind == 2 || kind == 3 || kind == 4 || kind == 8; }
// The pilot's +0x34 is 2 once it has withdrawn; FIX (A): docs/fixes.md (TacticalMap::drawObjects).
bool pilotWithdrew(GameObject* object) {
  MechWarrior* const pilot = object->getPilot();  // vtable +0x110
  return pilot != nullptr && pilot->field34 == 2;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00742ca0 ?display@TacticalMap@@UAEXXZ (TacticalMap::display)
// FIX (A): docs/fixes.md (TacticalMap::display).
void TacticalMap::display() {
  if (IsShowing() == 0) return;  // vtable +0x104
  if (IsHidden() != 0 && slide == 0) {  // vtable +0x10c; 0x742cd3
    if (portValue != nullptr) portValue->copyTo(frame(), 0, 0, 0);  // vtable +0x24
    for (int32_t i = 0; i < numChildren; ++i) childList[i]->display();  // vtable +0xc8
    return;
  }
  if (slide != 0) {  // 0x742d26
    moveTo(x() + slide, y(), -1);  // vtable +0x1c
    if (hidden != 0) {
      if (rectIntersect(GuiRect{2, 0, application->width(), application->height()}) == 0) slide = 0;  // vtable +0x4c; 0x742d8b
    } else {
      bool settled = false;
      if (slide < 0 && !(savedX < globalX()) && savedY >= globalY()) settled = true;  // 0x742d94
      if (!settled && slide > 0 && !(savedX > globalX()) && !(savedY > globalY())) settled = true;  // 0x742db8
      if (settled) {  // 0x742dd7
        aObject* const bar = parent;  // +0x474
        const int32_t barY = bar != nullptr ? bar->globalY() : 0;  // FIX (A): no parent, the original read through 0
        const int32_t barX = bar != nullptr ? bar->globalX() : 0;
        moveTo(savedX - barX, savedY - barY, -1);
        slide = 0;
      }
    }
  }
  if (!(IsHidden() != 0 && slide == 0)) {  // 0x742e07
    char text[0x100];
    switch (field7c4) {
      case 0: {
        if (events.scenario == nullptr) break;  // FIX (A): no scenario, the original read its time limit through 0
        const int32_t timeLimit = events.scenario->timeLimit;  // +0x290
        if (timeLimit < 0) {  // 0x742f42
          cLoadString(thisInstance, 0xbc, text, 0xfe);
          aFont::writeString(guiFonts.whiteFont, port()->frame(), 0x3c, 0xab, reinterpret_cast<uint8_t*>(text), -1);
        } else if (x87Below(double(field7f0) + 1.0, double(events.actualTime))) {  // 0x742e55
          field7f0 = events.actualTime;
          FillBox(0x37, 0xaa, 0x88, 0xb2, 0x12);
          const float left = float(double(timeLimit) - double(events.actualTime));
          if (!x87Below(double(left), 0.0)) {  // 0x742ea1
            const int32_t seconds = crt_ftol(std::fmod(double(left), 60.0));  // 0x742eb7
            const int32_t minutes = crt_ftol(double(left) * double(0.016666668f));
            std::snprintf(text, sizeof text, "%02i:%02i", minutes, seconds);
            aFont::writeString(guiFonts.whiteFont, port()->frame(), 0x3c, 0xab, reinterpret_cast<uint8_t*>(text), -1);
          } else {
            std::snprintf(text, sizeof text, "00:00");
            aFont::writeString(guiFonts.redFont, port()->frame(), 0x3c, 0xab, reinterpret_cast<uint8_t*>(text), -1);
          }
        }
        // FIX (A): docs/fixes.md (TacticalMap::display): no port or picture frame, or no zoom (the original divides by it).
        if (portValue == nullptr || port55c == nullptr || mapPort == nullptr || portValue->frame() == nullptr ||
            port55c->frame() == nullptr || mapPort->frame() == nullptr || zoom == 0) {
          drawObjects();
          break;
        }
        const int32_t halfWidth = mapWidth >> 1;
        const int32_t halfHeight = mapHeight >> 1;
        const int32_t viewWidth = halfWidth / zoom;
        const int32_t viewHeight = halfHeight / zoom;
        const uint32_t uLeft = uint32_t((scrollX - viewWidth) + halfWidth) << 16;  // 0x742fcd
        const uint32_t uRight = uint32_t(((scrollX - halfWidth) + viewWidth) + mapWidth) << 16;
        const uint32_t vTop = uint32_t((scrollY - viewHeight) + halfHeight) << 16;
        const uint32_t vBottom = uint32_t(((scrollY - halfHeight) + viewHeight) + mapHeight) << 16;
        SCRNVERTEX corners[4] = {{6, 0x22, 0, uLeft, vTop, 0}, {0x88, 0x22, 0, uRight, vTop, 0},
                                 {0x88, 0xa4, 0, uRight, vBottom, 0}, {6, 0xa4, 0, uLeft, vBottom, 0}};
        VFX_map_polygon(portValue->frame(), 4, corners, port55c->frame()->window, 2);
        if (drawRevealedTacMap == 0) {  // 0x7431b7
          vector_3d at[4] = {{6.0f, 34.0f, 0.0f}, {136.0f, 34.0f, 0.0f}, {136.0f, 164.0f, 0.0f}, {6.0f, 164.0f, 0.0f}};
          tacMapToWorld(at[0], -1);
          tacMapToWorld(at[1], -1);
          tacMapToWorld(at[3], -1);
          tacMapToWorld(at[2], -1);
          int32_t u[4], v[4];
          for (int32_t k = 0; k < 4; ++k) {
            const double across = (double(at[k].x) - double(Terrain::mapTopLeft3d100.x)) * double(Terrain::OneOvermetersPerVertex);
            const float down = float(double(Terrain::mapTopLeft3d100.y) - double(at[k].y));
            const float downScaled = float(double(down) * double(Terrain::OneOvermetersPerVertex));
            u[k] = crt_ftol(across * 65536.0 + 0.5);
            v[k] = crt_ftol(double(downScaled) * 65536.0 + 0.5);
          }
          corners[0].u = uint32_t(u[0] + 0x20000), corners[0].v = uint32_t(v[0] + 0x10000);
          corners[1].u = uint32_t(u[1] - 0x10000), corners[1].v = uint32_t(v[1] + 0x10000);
          corners[2].u = uint32_t(u[2] - 0x10000), corners[2].v = uint32_t(v[2] - 0x10000);
          corners[3].u = uint32_t(u[3] + 0x10000), corners[3].v = uint32_t(v[3] - 0x20000);
          VFX_map_polygon(portValue->frame(), 4, corners, mapPort->frame()->window, 2);
        }
        PANE pane = tacPane(this);
        for (int32_t window = 0; window < 4; ++window) {  // 0x743366
          TerrainWindow* const terrainWindow = land->getTerrainWindow(window);
          if (terrainWindow == nullptr || terrainWindow->camera == nullptr || terrainWindow->camera->active == 0) continue;
          Camera* const camera = terrainWindow->camera;
          aObject* const view = static_cast<aObject*>(camera->window);  // +0xdc
          vector_2d topLeft{0.0f, 0.0f};
          vector_2d bottomRight{float(view->width()), float(view->height())};  // vtable +0xc, +0x10
          vector_3d first{}, second{};
          camera->inverseProject(topLeft, first);
          camera->inverseProject(bottomRight, second);
          worldToTacMap(first, -1);
          worldToTacMap(second, -1);
          uint8_t color = 0x1f;
          switch (camera->id) {
            case 1: color = 0xef; break;
            case 2: color = 0x0b; break;
            case 3: color = 0xf2; break;
            case 4: color = 0x0c; break;
            default: break;
          }
          first.x = float(double(first.x) - double(field598));  // 0x7433f1
          second.x = float(double(second.x) - double(field598));
          first.y = float(double(first.y) - double(field59c));
          second.y = float(double(second.y) - double(field59c));
          const int32_t y2 = crt_ftol(double(second.y));
          const int32_t x2 = crt_ftol(double(second.x));
          const int32_t x1 = crt_ftol(double(first.x));
          const int32_t y1 = crt_ftol(double(first.y));
          VFX_line_draw(&pane, x1, y2, x2, y2, 0, color);
          VFX_line_draw(&pane, x2, y1, x2, y2, 0, color);
          VFX_line_draw(&pane, x2, y1, x1, y1, 0, color);
          VFX_line_draw(&pane, x1, y1, x1, y2, 0, color);
        }
        drawObjects();  // 0x744010
        break;
      }
      case 1:
      case 2: {
        const uint32_t now = ::display.tickCount != nullptr ? ::display.tickCount() : 0;  // GetTickCount
        if (now > uint32_t(field7ec) + 500u) {  // 0x743558
          field7ec = int32_t(::display.tickCount != nullptr ? ::display.tickCount() : 0);
          draw();  // vtable +0x40
        }
        break;
      }
      case 3: {
        const uint32_t now = ::display.tickCount != nullptr ? ::display.tickCount() : 0;
        if (events.MPlayer == nullptr && now > uint32_t(field7ec) + 500u) {  // 0x743582
          field7ec = int32_t(::display.tickCount != nullptr ? ::display.tickCount() : 0);
          UpdateSalvage();  // 0x745c60
        }
        break;
      }
      default:
        break;
    }
    if (field7f8 != 0) {  // 0x7435a4
      FillBox(0x15, 0xe2, 0x87, 0xe8, 0x10);
      const char* label = helpText;  // +0x7f4
      char line[0x100];
      if (label == nullptr) {
        cLoadString(thisInstance, 0x97, line, 0xfe);  // 0x7435ec: ebp-0x1c8
        label = line;
      }
      aFont::writeString(guiFonts.blueFont, port()->frame(), 0x15, 0xe2, reinterpret_cast<uint8_t*>(const_cast<char*>(label)), -1);
      field7f8 = 0;
    }
    if (portValue != nullptr) portValue->copyTo(frame(), 0, 0, 0);  // 0x743642
  }
  if (inside != 0) application->SetCurrentCursor(0);  // 0x743666
  if (stateValue != 2) {  // 0x743680
    for (int32_t i = 0; i < numChildren; ++i) childList[i]->display();  // vtable +0xc8
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00744010 ?drawObjects@TacticalMap@@QAEXXZ (TacticalMap::drawObjects)
// FIX (A): docs/fixes.md (TacticalMap::drawObjects).
void TacticalMap::drawObjects() {
  tacFrameLength = float(double(shell.frameLength) + double(tacFrameLength));  // 0x74401f
  if (double(tacFrameLength) > 0.2) {
    tacFrameLength = 0.0f;
    onNow = ~onNow;
  }
  Scenario* const scene = events.scenario;
  if (scene == nullptr || homeTeam == nullptr) return;  // FIX (A): no scenario or no home team
  PANE pane = tacPane(this);
  // 0x744010: worldToTacMap, less +0x598 and +0x59c
  auto place = [&](float x, float y, int32_t& sx, int32_t& sy) {
    vector_3d at{x, y, 0.0f};
    worldToTacMap(at, -1);
    sx = crt_ftol(std::floor(double(at.x))) - field598;
    sy = crt_ftol(std::floor(double(at.y))) - field59c;
  };
  // 0x744010: getSkilledRange * worldUnitsPerMeter / scale (the contacts' loops)
  auto contactRange = [&](SensorSystem* sensor) {
    float range = -1.0f;
    if (sensor != nullptr && sensor->enabled() != 0)
      range = float(double(sensor->getSkilledRange()) * double(worldUnitsPerMeter) / double(scale));
    return range;
  };
  // 0x744010: getSkilledRange / scale * worldUnitsPerMeter (the sensor loops)
  auto sensorRange = [&](SensorSystem* sensor) {
    return float(double(sensor->getSkilledRange()) / double(scale) * double(worldUnitsPerMeter));
  };
  const int32_t home = homeTeam->alignment;  // +0x8
  auto ring = [&](GameObject* object, SensorSystem* sensor, float range, int32_t sx, int32_t sy) {
    int8_t color = -0x11;
    if (object->getAlignment() == home) color = 0x1f;  // vtable +0x174
    if (x87Below(double(sensor->multiplier), 1.0)) color = -0xe;
    const int32_t r = crt_ftol(double(range));
    AG_ellipse_draw(&pane, sx, sy, r, r, color);
  };

  const int32_t objectives = homeTeam->field18;  // +0x18
  if (objectives > 0) {  // 0x744060
    int32_t offset = homeTeam->field14 * 0x70;  // +0x14
    for (int32_t i = 0; i < objectives; ++i, offset += 0x70) {
      const ScenarioObjective& goal = *reinterpret_cast<ScenarioObjective*>(reinterpret_cast<uint8_t*>(scene->objectives) + offset);
      if (x87Equal(double(goal.x), -99.0) || x87Equal(double(goal.y), -99.0) || x87Equal(double(goal.z), -99.0)) continue;
      if (goal.status != 0) continue;
      if (onNow != 0) {  // 0x7440e1
        int32_t sx, sy;
        place(goal.x, goal.y, sx, sy);
        AG_ellipse_fill(&pane, sx, sy, 2, 2, 0x1f);
        uint8_t color;
        switch (goal.status) {
          case 0: color = 0xf2; break;
          case 1: color = 0x0b; break;
          case 2: color = 0xef; break;
          default: color = 0; break;
        }
        char number[16];
        std::snprintf(number, sizeof number, "%d", i + 1);
        lineFont->print(sx, sy, number, color, &pane);
      }
      if (field810 == 0) {  // 0x7441e8
        int32_t at = homeTeam->field14 * 0x70;
        for (int32_t k = 0; k < objectives; ++k, at += 0x70) {
          const ScenarioObjective& area = *reinterpret_cast<ScenarioObjective*>(reinterpret_cast<uint8_t*>(scene->objectives) + at);
          if (!(double(area.radius) > 0.0)) continue;
          const double across = (double(area.x) - double(Terrain::mapTopLeft3d100.x));
          const float down = float(double(Terrain::mapTopLeft3d100.y) - double(area.y));
          const float fx = float(std::floor(double(Terrain::OneOvermetersPerVertex) * across));
          const float fy = float(std::floor(double(Terrain::OneOvermetersPerVertex) * double(down)));
          const int32_t cx = crt_ftol(std::floor(double(fx)));
          const int32_t cy = crt_ftol(std::floor(double(fy)));
          const int32_t r = crt_ftol(double(area.radius) / double(scale) * double(worldUnitsPerMeter));
          VFX_ellipse_fill(mapPort->frame(), cx, cy, r, r, 0x14);
        }
        field810 = -1;
      }
    }
  }

  static GameObject* contacts[MAX_TEAM_CONTACTS];  // 0x809f78
  const int32_t homeId = homeTeam->id;  // +0x4
  const int32_t sensorCount = homeTeam->getSensorContacts(contacts);
  for (int32_t i = 0; i < sensorCount; ++i) {  // 0x74433e
    GameObject* const object = contacts[i];
    if (object == nullptr) continue;  // FIX (A): a let-go contact
    int32_t tagged = 0;
    object->getContactType(homeId, tagged);  // vtable +0x9c
    if (object->getAwake() == 0 || object->isDisabled() != 0 || object->inTransport() != 0) continue;
    const int32_t kind = object->objectClass;
    if (isMoverClass(kind) ? pilotWithdrew(object) : false) continue;
    const float x = object->getPosition().x;  // vtable +0x6c
    const float y = object->getPosition().y;
    int32_t sx, sy;
    place(x, y, sx, sy);
    AG_ellipse_fill(&pane, sx, sy, 2, 2, tagged == 0 ? 10 : 0xcf);
    if (field558 != 0 && isMoverClass(kind)) {  // 0x7444a5
      SensorSystem* const sensor = static_cast<Mover*>(object)->sensor;  // +0x128
      const float range = contactRange(sensor);
      if (double(range) > 0.0) ring(object, sensor, range, sx, sy);
    }
  }

  const int32_t sightCount = homeTeam->getLOSContacts(contacts);
  for (int32_t i = 0; i < sightCount; ++i) {  // 0x744589
    GameObject* const object = contacts[i];
    if (object == nullptr) continue;  // FIX (A): a let-go contact
    const int32_t kind = object->objectClass;
    if (!(kind > 1 && kind < 4)) continue;
    if (object->getAwake() == 0 || object->isDisabled() != 0 || object->inTransport() != 0 || pilotWithdrew(object)) continue;
    const vector_3d position = object->getPosition();
    int32_t sx, sy;
    place(position.x, position.y, sx, sy);
    AG_ellipse_fill(&pane, sx, sy, 2, 2, 0xcf);
    if (field558 != 0) {  // 0x7446a1
      SensorSystem* const sensor = static_cast<Mover*>(object)->sensor;
      const float range = contactRange(sensor);
      if (double(range) > 0.0) ring(object, sensor, range, sx, sy);
    }
  }

  if (field558 != 0) {  // 0x744567
    for (int32_t i = 0; i < homeTeam->numSensors; ++i) {  // 0x74476e
      SensorSystem* const sensor = homeTeam->sensors[i];
      if (sensor->enabled() == 0 || sensor->owner->objectClass == 7) continue;
      const float range = sensorRange(sensor);
      if (!(double(range) > 0.0)) continue;
      const vector_3d position = sensor->owner->getPosition();
      int8_t color = 0x1f;
      if (x87Below(double(sensor->multiplier), 1.0)) color = -0x14;
      int32_t sx, sy;
      place(position.x, position.y, sx, sy);
      const int32_t r = crt_ftol(double(range));
      AG_ellipse_draw(&pane, sx, sy, r, r, color);
    }
    Team* const other = homeTeam == innerSphereTeam ? clanTeam : innerSphereTeam;
    for (int32_t i = 0; i < other->numSensors; ++i) {  // 0x7448a3
      SensorSystem* const sensor = other->sensors[i];
      GameObject* const owner = sensor->owner;
      if (owner->isBuilding() == 0 || sensor->enabled() == 0 || owner->isRevealed() == 0) continue;
      const float range = sensorRange(sensor);
      if (!(double(range) > 0.0)) continue;
      const vector_3d position = owner->getPosition();
      int32_t sx, sy;
      place(position.x, position.y, sx, sy);
      int8_t color = -0x11;
      if (x87Below(double(sensor->multiplier), 1.0)) color = -0xe;
      const int32_t r = crt_ftol(double(range));
      AG_ellipse_draw(&pane, sx, sy, r, r, color);
    }
  }

  ObjectQueueNode* const mechs = homeTeam == innerSphereTeam ? innerSphereMechList : clanMechList;  // 0x7449d7
  std::vector<std::pair<int32_t, int32_t>> selected;  // FIX (A): docs/fixes.md (TacticalMap::drawObjects)
  if (mechs != nullptr) {  // FIX (A): no list
    for (BaseObject* walk = mechs->head; walk != nullptr; walk = walk->queueNext) {
      GameObject* const object = static_cast<GameObject*>(walk);
      if (object->getAwake() == 0 || object->isDisabled() != 0) continue;
      const float x = object->getPosition().x;
      const float y = object->getPosition().y;
      int32_t sx, sy;
      place(x, y, sx, sy);
      if (events.theInterface->IsSelected(object->partId) == 0) {  // 0x6d0790
        AG_ellipse_fill(&pane, sx, sy, 2, 2, 0xf);
      } else {
        selected.emplace_back(sx, sy);
      }
    }
  }
  for (const auto& dot : selected) AG_ellipse_fill(&pane, dot.first, dot.second, 2, 2, 0xb);

  ObjectQueueNode* const list = objectList != nullptr ? objectList->findList(DEFAULT_LIST_ID) : nullptr;  // 0x744b47
  if (list == nullptr) return;
  for (BaseObject* walk = list->head; walk != nullptr; walk = walk->queueNext) {  // 0x744bda
    if (walk->objectClass != 7) continue;
    Artillery* const shot = static_cast<Artillery*>(walk);
    if (shot->getAlignment() != home && !x87Below(double(shot->timeToImpact), 4.0)) continue;  // vtable +0x174; +0xa4
    const vector_3d position = shot->getPosition();
    int32_t sx, sy;
    place(position.x, position.y, sx, sy);
    int32_t range = 0;
    int32_t radius = crt_ftol(double(crt_ftol(double(static_cast<ArtilleryType*>(shot->getObjectType())->nominalMinorRange)) * 2) / double(scale));  // vtable +0x10, +0x54
    if (radius == 0) {  // 0x744cb6
      radius = 2;
      if (x87Below(double(shot->timeToImpact), 0.0)) {
        int32_t sensed = 0;
        if (shot->sensor != nullptr) sensed = crt_ftol(double(shot->sensor->getSkilledRange()));  // +0xb4
        sensed = crt_ftol(double(sensed) / double(scale));
        range = crt_ftol(double(sensed) * double(worldUnitsPerMeter));
      }
    }
    if (onNow != 0) continue;  // 0x744d0e
    int32_t fill;
    if (shot->getAlignment() == home) {
      if (range > 0) AG_ellipse_draw(&pane, sx, sy, range, range, x87Below(double(shot->sensor->multiplier), 1.0) ? 0xec : 0x1f);
      fill = 0xf;
    } else {
      if (range > 0) AG_ellipse_draw(&pane, sx, sy, range, range, x87Below(double(shot->sensor->multiplier), 1.0) ? 0xf2 : 0xef);
      fill = 0xcf;
    }
    AG_ellipse_fill(&pane, sx, sy, radius, radius, fill);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00746c90 ?CompareWeapons@@YAHPBX0@Z (CompareWeapons)
int CompareWeapons(const void* a, const void* b) {
  const int32_t x = reinterpret_cast<const WeaponRecord*>(a)->key;  // +0x2
  const int32_t y = reinterpret_cast<const WeaponRecord*>(b)->key;
  if (x == y) return 0;
  return x < y ? -1 : 1;
}

namespace {
// 0x7460f7, 0x745ff8: the jump tables on the part's color.
uint8_t* partsLookaside(uint8_t color, int32_t field814[64]) {
  Palette* const palette = gamePalette;
  switch (color) {
    case 0x19: return reinterpret_cast<uint8_t*>(field814);  // 0x746007
    case 0x0b: return palette->fadeTables + (size_t(palette->numBitmapHazeLevels + 0xa) << 9);  // 0x746010
    case 0xeb: return palette->fadeTables + (size_t(palette->numBitmapHazeLevels) << 9) + 0x1500;  // 0x74601e
    case 0xf2: return palette->fadeTables + (size_t(palette->numBitmapHazeLevels + 0xb) << 9);  // 0x746038
    case 0xef: return palette->fadeTables + (size_t(palette->numBitmapHazeLevels) << 9) + 0x1700;  // 0x746046
    default: return palette->fadeTables + (size_t(palette->numBitmapHazeLevels + 0xc) << 9);  // 0x746060
  }
}

// 0x746419, 0x7464fd.
int8_t partColor(double left, double most) {
  const int32_t percent = int16_t(crt_ftol(std::floor(left / most * 100.0)));
  if (percent > 0x4b) return 0xb;
  if (percent > 0x32) return -0xe;
  if (percent > 0x19) return -0x15;
  return -0x11;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x007463e0 ?GetColors@TacticalMap@@IAEXXZ (TacticalMap::GetColors)
void TacticalMap::GetColors() {
  Mover* const mover = static_cast<Mover*>(shown);
  if (mover == nullptr) return;
  const int32_t numBody = mover->numBodyLocations;  // +0xfc
  for (int32_t i = 0; i < numBody && 0xb + i < 0x18; ++i) {  // 0x746419; FIX (A): docs/fixes.md (TacticalMap::GetColors): the colors' bytes end at +0x7e8
    const MoverBodyLocation& part = mover->body[i];  // +0xf8, from +0xc
    if (part.state == 2) {  // +0x12
      partColors[0xb + i] = 0x19;
      continue;
    }
    partColors[0xb + i] = uint8_t(partColor(double(part.curStructure), double(part.maxStructure)));  // +0xc, +0x11
  }
  const int32_t numArmor = mover->numArmorLocations;  // +0x110
  const auto* const armorLocations = static_cast<const MoverArmorLocation*>(mover->armor);  // +0x10c
  for (int32_t i = 0; i < numArmor && i < 0x18; ++i) {  // 0x7464fd
    const MoverArmorLocation& armorPart = armorLocations[i];
    if (x87Equal(double(armorPart.cur), 0.0)) {  // 0x74650a (C3)
      partColors[i] = 0x19;
      continue;
    }
    partColors[i] = uint8_t(partColor(double(armorPart.cur), double(armorPart.max)));  // +0x0, +0x4
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00745f50 ?DrawParts@TacticalMap@@IAEXXZ (TacticalMap::DrawParts)
void TacticalMap::DrawParts() {
  Mover* const mover = static_cast<Mover*>(shown);
  if (mover == nullptr) return;
  int16_t first = 0;
  int16_t last;
  if (dataDisplayMode == 1) {  // 0x745f86
    AG_shape_draw(port()->frame(), heapBlock7cc, int8_t(mover->numBodyLocations) + int8_t(mover->numArmorLocations), 0x22, 0x65);  // +0xfc, +0x110
    first = 8;
    last = int8_t(mover->numArmorLocations);
  } else if (mover->objectClass == 2) {  // 0x745f7d
    last = 8;
  } else {
    last = int8_t(mover->numArmorLocations);
  }
  if (first < last) {  // 0x745fc9
    for (int32_t i = first; i < last; ++i) {  // 0x745fe7
      AG_shape_lookaside(partsLookaside(partColors[i], field814));
      AG_shape_translate_draw(port()->frame(), heapBlock7cc, i, 0x22, 0x65);
    }
  }
  if (mover->objectClass != 2 || dataDisplayMode != 0) return;  // 0x7460bb
  for (int32_t i = 0; i < mover->numBodyLocations && 0xb + i < 0x18; ++i) {  // 0x7460e8
    const int16_t shape = int16_t(int8_t(mover->numArmorLocations) + i);
    AG_shape_lookaside(partsLookaside(partColors[0xb + i], field814));
    AG_shape_translate_draw(port()->frame(), heapBlock7cc, shape, 0x22, 0x65);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00745ec0 ?DrawBar@TacticalMap@@IAEXXZ (TacticalMap::DrawBar)
void TacticalMap::DrawBar() {
  Mover* const mover = static_cast<Mover*>(shown);
  if (mover == nullptr) return;
  const float left = mover->getTotalEffectiveness();  // vtable +0x274
  int8_t color = 0xb;
  if (x87Below(double(left), 0.5)) {  // 0x745ee6
    color = -0xe;
    if (x87BelowOrEqual(double(left), 0.2)) color = -0x11;
  }
  FillBox(0x22, 0x5f, 0x6d, 0x61, 0x10);
  const int32_t width = crt_ftol(double(left) * 75.0);  // 0x745f1d
  if (width != 0) FillBox(0x22, 0x5f, int16_t(width + 0x22), 0x61, uint8_t(color));
}

// MCX.EXE 2.99.7.2601 @ 0x00746910 ?drawPilot@TacticalMap@@IAEXPAVMechWarrior@@@Z (TacticalMap::drawPilot)
void TacticalMap::drawPilot(MechWarrior* pilot) {
  static const int32_t skillOrder[4] = {3, 0, 1, 2};  // 0x746926
  FillBox(0xa, 0x2e, 0x21, 0x4c, 0x10);
  if (pilot->vehicle->localMoverId >= 0)  // +0x64, +0x1d8
    VFX_pane_copy(ports574[0]->frame(), 0, 0, portValue->frame(), 0xa, 0x2e, 0xfff);
  int32_t x = 0x2f;
  for (int32_t k = 0; k < 4; ++k, x += 8) {  // 0x746998
    const double skill = double(int32_t(pilot->skills[skillOrder[k]]));  // +0x21
    const int32_t v = crt_ftol((skill - double(MinPilotSkill)) * 55.0 / (double(MaxPilotSkill) - double(MinPilotSkill)));
    const int32_t y1 = x + 1;
    PANE* pane = port()->frame();
    VFX_line_draw(pane, 0x4e, x, 0x4e, y1, 0, 0xe3);
    VFX_line_draw(port()->frame(), 0x4f, x - 1, v + 0x4c, x - 1, 0, 0xe3);
    AG_pixel_write(port()->frame(), v + 0x4d, x - 1, 0x10);
    VFX_line_draw(port()->frame(), v + 0x4e, x - 1, v + 0x4e, x + 2, 0, 0x10);
    AG_pixel_write(port()->frame(), v + 0x4d, x + 2, 0x10);
    VFX_line_draw(port()->frame(), v + 0x4d, x, v + 0x4d, y1, 0, 0xe3);
    VFX_line_draw(port()->frame(), 0x4f, x + 2, v + 0x4c, x + 2, 0, 0xe5);
    VFX_line_draw(port()->frame(), 0x4f, x, v + 0x4c, x, 0, 0xe4);
    VFX_line_draw(port()->frame(), 0x4f, y1, v + 0x4c, y1, 0, 0xe4);
  }
  int32_t at = 0x1b;
  for (int32_t k = 0; k < 6; ++k, at -= 3) {  // 0x746b6e
    if (!(double(pilot->wounds) > double(k))) break;  // +0x2c; 0x746b7e (C0|C3)
    FillBox(int16_t(at), 0x2b, int16_t(at + 1), 0x2c, 0x10);
  }
  aFont::writeString(guiFonts.whiteFont, port()->frame(), 0xa, 0x23, reinterpret_cast<uint8_t*>(pilot->callsign), -1);  // +0x4
  char rank[0x100] = {};  // FIX (A): docs/fixes.md (TacticalMap::drawPilot): a rank past 3 shows an empty line (the original's buffer is unwritten)
  const int32_t kind = pilot->rank;  // +0x20
  if (uint32_t(kind) <= 3) cLoadString(thisInstance, 0x86 + uint32_t(kind), rank, 0xfe);  // 0x746bd3
  aFont::writeString(guiFonts.whiteFont, port()->frame(), 0x33, 0x23, reinterpret_cast<uint8_t*>(rank), -1);
}

// MCX.EXE 2.99.7.2601 @ 0x00746ce0 ?drawWeapons@TacticalMap@@IAEXXZ (TacticalMap::drawWeapons)
void TacticalMap::drawWeapons() {
  auto* const list = static_cast<aScrollTextObject*>(object740);
  const int32_t savedPixel = list->firstPixel;  // +0x4ac
  list->Clear();  // vtable +0x13c
  Mover* const mover = static_cast<Mover*>(shown);
  if (mover == nullptr) return;  // FIX (A): no unit shown (the original reads its class)
  const int32_t kind = mover->objectClass;
  if (kind != 2 && kind != 3 && kind != 4 && kind != 8) return;
  const int32_t numOther = mover->numOther;  // +0x118
  const int32_t numWeapons = mover->numWeapons;  // +0x119
  std::vector<WeaponRecord> weapons;
  weapons.resize(size_t(numWeapons));
  static const int16_t reach[3] = {0x4b, 0x96, 0xe1};  // 0x746d65
  for (int32_t index = numOther; index < numOther + numWeapons; ++index) {  // 0x746d95
    const MoverInventoryItem& item = mover->inventory[index];  // +0x114, 0x1c an item
    WeaponRecord& record = weapons[size_t(index - numOther)];
    record.id = item.masterId;
    const MasterComponent& master = MasterComponentList[item.masterId];  // 0x84 an entry
    const float range = master.weapon.range[3];  // +0x74
    int16_t key;
    if (double(range) > 150.0) key = 0x4e20;  // 0x746dd3
    else if (double(range) > 75.0) key = 0x2710;
    else key = 0;
    record.key = int16_t(crt_ftol(double(master.weapon.damage) + double(key)));  // +0x58
    if (int32_t(item.health) < int32_t(master.health)) {  // +0x1, +0x41
      record.state = -1;
    } else {
      record.state = mover->getWeaponShots(index) == 0 ? 0 : 1;  // vtable +0x2a4
    }
  }
  crt_qsort(weapons.data(), size_t(numWeapons), sizeof(WeaponRecord), CompareWeapons);  // 0x746eaa
  int32_t counts[4] = {};
  int32_t next = 0;
  for (int32_t column = 0; column < 3; ++column) {  // 0x746ebc
    counts[column] = 0;
    char line[0x100];
    const uint32_t label = column == 0 ? 0x55 : column == 1 ? 0x50 : 0x6d;  // 0x746eff, 0x746ee8, 0x746ed2
    cLoadString(thisInstance, label, line, 0xfe);
    list->Print(line, 0x1f);  // vtable +0x134
    const float limit = float(int32_t(reach[column]));
    for (; next < numWeapons; ++next) {  // 0x746f56
      const WeaponRecord& record = weapons[size_t(next)];
      const MasterComponent& master = MasterComponentList[record.id];
      if (double(master.weapon.range[3]) > double(limit) && column != 2) break;  // 0x746f71: past the column's reach
      int8_t color = 0;
      if (record.state == -1) color = -0x11;
      else if (record.state == 0) color = -0xe;
      else if (record.state == 1) color = 0xc;
      char text[0x100];
      if (column == 0) {
        std::snprintf(text, sizeof text, "{    %s", master.abbreviation);  // 0x7a3b20; +0x2a
        if (master.techBase == 1) text[0] = 0x1d;  // +0x4c
      } else if (column == 1) {
        std::snprintf(text, sizeof text, "|    %s", master.abbreviation);  // 0x7a3b28
        if (master.techBase == 1) text[0] = 0x1e;
      } else {
        std::snprintf(text, sizeof text, "}    %s", master.abbreviation);  // 0x7a3b30
        if (master.techBase == 1) text[0] = 0x1f;
      }
      list->Print(text, uint8_t(color));
      ++counts[column];
    }
  }
  char line[0x100];
  cLoadString(thisInstance, 0x37e, line, 0xfe);  // 0x7470bd
  list->Print(line, 0x1f);
  const uint8_t slots[4] = {mover->field134[3], mover->ecmItem, mover->jammerItem, mover->field139};  // +0x137, +0x138, +0x13a, +0x139
  for (uint8_t slot : slots) {  // 0x7470f0
    if (slot == 0xff) continue;
    const MoverInventoryItem& item = mover->inventory[slot];
    int8_t color = -0x11;
    if (item.broken == 0 && item.health != 0) color = 0xc;  // +0x4, +0x1
    char text[0x100];
    std::snprintf(text, sizeof text, "    %s", MasterComponentList[item.masterId].abbreviation);  // 0x7a3ac4
    list->Print(text, uint8_t(color));
  }
  const int32_t numAmmoTypes = mover->numAmmoTypes;  // +0x120
  const int32_t* ammo = mover->ammoTypeTotals;  // +0x11c
  for (int32_t k = 0; k < numAmmoTypes && ammo != nullptr; ++k, ammo += 3) {  // 0x7472e8
    const int32_t left = ammo[1];
    if (left == 0x270f) continue;
    int8_t color;
    if (left == 0) color = -0x11;
    else color = left >= ammo[2] / 2 ? 0xc : -0xe;  // 0x74730a
    char text[0x100];
    std::snprintf(text, sizeof text, "  %s", MasterComponentList[ammo[0]].abbreviation);  // 0x7a3b18
    list->Print(text, uint8_t(color));
    cLoadString(thisInstance, 0x380, line, 0xfe);
    std::snprintf(text, sizeof text, line, left);  // 0x747380
    list->Print(text, uint8_t(color));
  }
  int32_t sum = 0;
  static const uint8_t rangeColors[4] = {14, 0xe5, 0xee, 20};  // 0x7a34c4 (RangeColorArray)
  for (int32_t k = 0; k < 4; ++k) {  // 0x7473c6
    list->highlightLine[k] = sum;  // +0x4b4
    sum += counts[k] + 1;
    list->highlightColor[k] = rangeColors[k];  // +0x4b0
  }
  list->firstPixel = savedPixel;
  list->ResetPortSize();
  list->PositionScrollTab();
}

// MCX.EXE 2.99.7.2601 @ 0x007438d0 ?draw@TacticalMap@@UAEXXZ (TacticalMap::draw)
void TacticalMap::draw() {
  if (tacticalMapHooks.draw) {  // FIX (A): docs/fixes.md (TacticalMapHooks::draw): the callers' tests only
    tacticalMapHooks.draw(this);
    return;
  }
  if (IsShowing() == 0) return;  // vtable +0x104
  if (field7c4 == 2) {  // 0x743902
    auto* const briefing = static_cast<aScrollTextObject*>(object740);
    const int32_t savedPixel = briefing->firstPixel;  // +0x4ac
    briefing->Clear();  // vtable +0x13c
    if (events.turn > 1 && homeTeam != nullptr && events.scenario != nullptr) {  // 0x743928
      const int32_t first = homeTeam->field14;
      const int32_t count = homeTeam->field18;
      for (int32_t i = 0; i < count; ++i) {  // 0x743954
        const ScenarioObjective& goal = events.scenario->objectives[first + i];
        int8_t color;
        switch (goal.status) {  // +0x58
          case 0: color = -0xe; break;
          case 1: color = 0xb; break;
          case 2: color = -0x11; break;
          default: color = 0; break;
        }
        char line[0x178];
        std::snprintf(line, sizeof line, "%d--%s", i + 1, goal.name);  // 0x7a3a20
        briefing->PrintWrapped(line, uint8_t(color), -1);  // vtable +0x138
        int32_t kind = int32_t(goal.type) + 1;  // +0x50
        if (kind > 3) kind = 4;
        if (kind < 0) kind = 0;  // FIX (A): docs/fixes.md (TacticalMap::draw): a negative type indexes typeString before its start
        std::snprintf(line, sizeof line, "      %s", typeString[kind] != nullptr ? typeString[kind] : "(null)");  // 0x7a3a14, 0x80a3c8
        briefing->PrintWrapped(line, uint8_t(color), -1);
        const float timer = events.scenario->checkObjectiveTimer(first + i);  // 0x737e20
        if (double(timer) > 0.0) {  // 0x743a1c
          const int32_t seconds = crt_ftol(std::floor(std::fmod(double(timer), 60.0)));  // 0x743a32
          const int32_t minutes = crt_ftol(double(timer) * (1.0 / 60.0));  // 0x743a47
          std::snprintf(line, sizeof line, "%02d:%02d", minutes, seconds);  // 0x7a3a08
        } else {
          int32_t status = int32_t(goal.status);  // 0x743a6d
          if (status > 2) status = 3;
          if (status < 0) status = 0;  // FIX (A): docs/fixes.md (TacticalMap::draw)
          std::snprintf(line, sizeof line, "      %s", statusString[status] != nullptr ? statusString[status] : "(null)");  // 0x80a3b8
        }
        briefing->PrintWrapped(line, uint8_t(color), -1);
        briefing->Print(nullptr, 0x1f);  // vtable +0x134
      }
    }
    briefing->firstPixel = savedPixel;
    briefing->ResetPortSize();
    briefing->PositionScrollTab();
    aObject::draw();  // 0x60f6f0
    return;
  }
  if (field7c4 != 1) {  // 0x743902: types 0 and 3 only draw their children
    aObject::draw();
    return;
  }
  auto* const briefing = static_cast<aScrollTextObject*>(object740);  // 0x743b0d
  GameObject* const unit = static_cast<GameObject*>(shown);  // +0x748
  const int32_t savedPixel = briefing->firstPixel;
  const int32_t kind = unit != nullptr ? unit->objectClass : 0;
  if (unit == nullptr || (kind != 2 && kind != 3 && kind != 4 && kind != 8)) {  // 0x743fdf
    FillBox(0xe, 0x2a, 0x2c, 0x4c, 0x10);
    briefing->ShowGUIWindow(0);  // vtable +0xfc
    aObject::draw();
    return;
  }
  Mover* const mover = static_cast<Mover*>(unit);
  MechWarrior* const pilot = unit->getPilot();  // vtable +0x110
  const int32_t mine = mover->localMoverId >= 0 ? 1 : 0;  // +0x1d8
  aPort backdrop;
  if (dataDisplayMode != 2) {  // 0x743b6a
    GetColors();
    if (field804 != 0) {  // 0x743b86
      field804 = 0;
      const char* const name = unit->getTeam() == homeTeam ? "mfddwn01.tga" : "mfddwn03.tga";  // vtable +0x68; 0x7a39f8, 0x7a39e8
      if (backdrop.init(name) == 0) VFX_pane_copy(backdrop.frame(), 0, 0, portValue->frame(), 6, 0x5d, -1);
      backdrop.destroy();
      int32_t shape = int8_t(mover->numBodyLocations);  // +0xfc
      if (kind == 2) shape += int8_t(mover->numArmorLocations) + 1;  // +0x110
      AG_shape_draw(port()->frame(), heapBlock7cc, shape, 0x22, 0x65);  // vtable +0xe8
    }
    briefing->ShowGUIWindow(0);
    DrawParts();
  } else {  // 0x743c47
    if (field804 != 0) {
      field804 = 0;
      if (backdrop.init("mfddwn02.tga") == 0) VFX_pane_copy(backdrop.frame(), 0, 0, portValue->frame(), 6, 0x5d, -1);  // 0x7a39d8
      backdrop.destroy();
    }
    briefing->ShowGUIWindow(-1);
    drawWeapons();
  }
  DrawBar();  // 0x743cb0
  if (kind == 2) {  // 0x743e6c
    if (mine != 0) drawPilot(pilot);
    else FillBox(6, 0x2a, 0x88, 0x4c, 0x10);
    briefing->firstPixel = savedPixel;
    briefing->PositionScrollTab();
    briefing->draw();  // vtable +0x40
    const int32_t tonnage = crt_ftol(double(unit->getTonnage()));  // vtable +0x14c
    char weightClass[0x178];
    cLoadString(thisInstance, tonnage < 0x28 ? 0x82 : tonnage < 0x3c ? 0x83 : tonnage < 0x50 ? 0x84 : 0x85, weightClass, 0xfe);
    char shortClass[10];
    std::strncpy(shortClass, weightClass, 9);  // 0x743f3d
    shortClass[9] = 0;
    char format[0x178];
    cLoadString(thisInstance, 0x81, format, 0xfe);
    char title[0x40];
    std::snprintf(title, sizeof title, format, mover->getIfaceName(), shortClass, tonnage);  // vtable +0x368; 0x743f80
    const int32_t x = 0x47 - guiFonts.blueFont->width(reinterpret_cast<uint8_t*>(title)) / 2;  // 0x743f92
    aFont::writeString(guiFonts.blueFont, port()->frame(), x, 0x54, reinterpret_cast<uint8_t*>(title), -1);
  } else if (kind == 3) {  // 0x743cca
    FillBox(6, 0x2a, 0x88, 0x4c, 0x10);
    if (dataDisplayMode == 1) SetDataDisplayMode(0, 0);  // 0x743cde
    char title[0x40];
    std::snprintf(title, sizeof title, "%s", mover->getIfaceName());  // 0x78ab94
    const int32_t x = 0x47 - guiFonts.greenFont->width(reinterpret_cast<uint8_t*>(title)) / 2;  // 0x743d16
    aFont::writeString(guiFonts.blueFont, port()->frame(), x, 0x54, reinterpret_cast<uint8_t*>(title), -1);
    briefing->firstPixel = savedPixel;
    briefing->PositionScrollTab();
    briefing->draw();
    auto* const vehicle = static_cast<GroundVehicle*>(unit);
    int32_t y = 0xa;
    int32_t drawn = 0;
    int32_t portIndex = 0;
    for (int32_t seat = 0; seat < vehicle->seats; ++seat) {  // 0x743da4
      MechWarrior* const rider = vehicle->seatPilots[seat];  // +0x914
      if (rider == nullptr) continue;
      VFX_pane_copy(ports574[portIndex]->frame(), 0, 0, portValue->frame(), y, 0xc4, 0xfff);
      const int32_t row = 0xa6 - (guiFonts.greenFont->height() + 2) * drawn;  // 0x743de8
      aFont::writeString(guiFonts.greenFont, port()->frame(), y, row, reinterpret_cast<uint8_t*>(rider->name), -1);  // +0x0
      ++drawn;
      ++portIndex;
      y += 0x23;
    }
  }
  aObject::draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0073eda0 ?BlinkerHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (BlinkerHandleEvent)
// FIX (A): docs/fixes.md (BlinkerHandleEvent).
void BlinkerHandleEvent(aObject* object, aEvent* event) {
  object->ShowGUIWindow(0);  // vtable +0xfc
  aObject* const under = events.screenWindow->findObject(event->x, event->y);  // vtable +0x44
  object->ShowGUIWindow(-1);
  if (under != nullptr) under->handleEvent(event);  // vtable +0x54; FIX (A): nothing under the cursor
}

// MCX.EXE 2.99.7.2601 @ 0x0073f520 ?ArmorFrontButton@@YAXXZ (ArmorFrontButton)
void ArmorFrontButton() { Terrain::terrainTacticalMap->SetDataDisplayMode(0, 0); }
// MCX.EXE 2.99.7.2601 @ 0x0073f530 ?PayloadButton@@YAXXZ (PayloadButton)
void PayloadButton() { Terrain::terrainTacticalMap->SetDataDisplayMode(2, 0); }
// MCX.EXE 2.99.7.2601 @ 0x0073f540 ?RearButton@@YAXXZ (RearButton)
void RearButton() { Terrain::terrainTacticalMap->SetDataDisplayMode(1, 0); }

// MCX.EXE 2.99.7.2601 @ 0x0073f550 ?enter@ToolPalButton@@UAEXXZ (ToolPalButton::enter)
void ToolPalButton::enter() {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  if (map->calling != 0) return;
  map->field7f8 = -1;
  map->helpText = name;  // +0x4dc
}

// MCX.EXE 2.99.7.2601 @ 0x0073f580 ?leave@ToolPalButton@@UAEXXZ (ToolPalButton::leave)
void ToolPalButton::leave() {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  if (map->calling != 0) return;
  map->field7f8 = -1;
  map->helpText = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0073fbc0 ?enter@ArtilleryButton@@UAEXXZ (ArtilleryButton::enter)
void ArtilleryButton::enter() {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  if (map->calling != 0) return;
  map->field7f8 = -1;
  map->helpText = text();  // +0x4cc
}

// MCX.EXE 2.99.7.2601 @ 0x0073fbf0 ?leave@ArtilleryButton@@UAEXXZ (ArtilleryButton::leave)
void ArtilleryButton::leave() {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  if (map->calling != 0) return;
  map->field7f8 = -1;
  map->helpText = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0073f5b0 ?init@ArtilleryButton@@UAEJJJJJPAD@Z (ArtilleryButton::init)
int32_t ArtilleryButton::init(int32_t x, int32_t y, int32_t w, int32_t h, const char* buttonName) {
  const int32_t result = aButton::init(x, y, w, h, buttonName);
  grabbed = 0;  // +0x504
  armed = 0;    // +0x500
  disabled = 0;  // +0x4c0
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x0073f5f0 ?draw@ArtilleryButton@@UAEXXZ (ArtilleryButton::draw)
// FIX (A): docs/fixes.md (ArtilleryButton::draw).
void ArtilleryButton::draw() {
  auto strikesLeft = [&](int32_t& count) {
    switch (pushed) {
      case 0xf8: count = HomeCommander->numLargeStrikes; return true;   // +0x90
      case 0xf9: count = HomeCommander->numSmallStrikes; return true;   // +0x8c
      case 0xfa: count = HomeCommander->numSensorStrikes; return true;  // +0x94
      case 0x204: count = HomeCommander->numCameraDrones; return true;  // +0x98
      default: return false;
    }
  };
  int32_t count = 0;
  if (strikesLeft(count)) disabled = count > 0 ? 0 : -1;  // 0x73f674
  aButton::draw();
  char digits[16];
  digits[0] = '\0';  // FIX (A): the original prints the stack's leftovers for a kind it does not know
  if (strikesLeft(count)) std::snprintf(digits, sizeof digits, "%02i", count);  // 0x7a3b68
  aFont* font = guiFonts.blueFont;
  if (disabled != 0) {
    font = guiFonts.greyFont;
  } else if (application->grabbedObject() == this && application->currentObject() == this) {
    font = guiFonts.whiteFont;
  }
  aFont::writeString(font, portValue->frame(), 0x13, 9, reinterpret_cast<uint8_t*>(digits), -1);
}

// MCX.EXE 2.99.7.2601 @ 0x0073f790 ?handleEvent@ArtilleryButton@@UAEXPAVaEvent@@@Z (ArtilleryButton::handleEvent)
// FIX (A): docs/fixes.md (ArtilleryButton::handleEvent).
void ArtilleryButton::handleEvent(aEvent* event) {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  if (disabled != 0) {  // 0x73f79d
    if (application->grabbedObject() == this) application->release();
    if (event->type == 1) playSample(0x46);
    return;
  }
  switch (event->type) {
    case 1:
      if (grabbed == 0) {
        application->grab(this);
        draw();  // vtable +0x40
      }
      return;
    case 4: {
      if (grabbed == 0) {
        char format[256];
        cLoadString(thisInstance, 0x98, format, 0xfe);
        std::snprintf(callingText, sizeof callingText, format, text());  // FIX (A): callingText is 0x40 bytes
        if (map->calling == 0) {
          map->field7f8 = -1;
          map->helpText = callingText;
        }
        map->calling = -1;
        grabbed = -1;
        application->SetCurrentCursor(9);
        application->fieldae0 = -1;
        draw();
        return;
      }
      const int32_t x = event->x;
      const int32_t y = event->y;
      const int32_t mapX = x - map->globalX();  // vtable +0x38
      const int32_t mapY = y - map->globalY();  // vtable +0x3c
      grabbed = 0;
      application->release();
      draw();
      const bool onMap = mapX >= map->mapRect.left && mapX < map->mapRect.right && mapY >= map->mapRect.top &&
                         mapY < map->mapRect.bottom;  // PtInRect
      if (onMap && map->field7c4 == 0) {  // 0x73f8c5
        vector_3d position{};
        position.x = float(x - map->globalX());
        position.y = float(y - map->globalY());
        map->tacMapToWorld(position, -1);
        interfaceCallStrike(pushed, &position, nullptr, -1, 0, -1.0f);  // 0x6d2990
        clearCalling();
        return;
      }
      aObject* const under = events.screenWindow->findObject(x, y);  // vtable +0x44
      if (under != mainHolder->GetActivePane() && under != events.theInterface->mechBar) {  // +0x154, +0x30
        grabbed = 0;
        application->release();
        clearCalling();
        draw();
        return;
      }
      aObject* const active = mainHolder->GetActivePane();
      aObject* const pane = active != nullptr && active->pointInside(x, y) != 0 ? active : mainHolder->GetInactivePane();  // vtable +0x48; FIX (A): no active pane
      if (pane == nullptr) return;
      Camera* const camera = pane->GetCamera();  // vtable +0x100
      if (camera == nullptr) return;
      vector_2d screen{float(x - pane->globalX()), float(y - pane->globalY())};
      vector_3d position{};
      camera->inverseProject(screen, position);
      interfaceCallStrike(pushed, &position, nullptr, -1, 0, -1.0f);  // 0x6d2990
      clearCalling();
      return;
    }
    case 8:
      if (event->key == 8 || event->key == 0x1b) {
        application->release();
        grabbed = 0;
        clearCalling();
        draw();
      }
      return;
    default: {
      aObject* const under = events.screenWindow->findObject(event->x, event->y);  // vtable +0x44
      if (under != this && under != nullptr) {
        event->object = under;
        under->handleEvent(event);  // vtable +0x54
      }
      return;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0073fc20 ?MapSwitch@@YAXXZ (MapSwitch)
void MapSwitch() { switchTo(0); }
// MCX.EXE 2.99.7.2601 @ 0x0073fc50 ?SalvageSwitch@@YAXXZ (SalvageSwitch)
void SalvageSwitch() { switchTo(3); }
// MCX.EXE 2.99.7.2601 @ 0x0073fd00 ?InfoSwitch@@YAXXZ (InfoSwitch)
void InfoSwitch() { switchTo(1); }
// MCX.EXE 2.99.7.2601 @ 0x0073fdb0 ?MissionSwitch@@YAXXZ (MissionSwitch)
void MissionSwitch() { switchTo(2); }

// MCX.EXE 2.99.7.2601 @ 0x0073fe60 ?ToolPaletteButtonEvent@@YAXPAVaObject@@PAVaEvent@@@Z (ToolPaletteButtonEvent)
void ToolPaletteButtonEvent(aObject* object, aEvent* event) {
  if (event->type != 0x14) return;
  ToolPalButton* const button = static_cast<ToolPalButton*>(object);
  const int32_t order = button->order;  // +0x4d8
  if (order == 0x35) {
    playSample(0x2f);
    ToggleZoom();  // 0x6ad930
    return;
  }
  InterfaceObject* const iface = events.theInterface;
  if (button->pushed != 0) {  // +0x4c8
    playSample(0x35);
    for (int32_t i = 0; i < 7; ++i) {
      aToolButton* const other = static_cast<aToolButton*>(Terrain::terrainTacticalMap->palButtons[i]);
      if (other != button && other->pushed != 0) {
        other->pushed = 0;
        other->draw();  // vtable +0x40
      }
    }
    iface->order = order;  // +0xa0
    iface->field18 = -1;
    return;
  }
  playSample(0x34);
  iface->order = 0;
  iface->field18 = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0073ff50 ?TabStripEvent@@YAXPAVaObject@@PAVaEvent@@@Z (TabStripEvent)
void TabStripEvent(aObject* object, aEvent* event) {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  if (event->type == 1) {
    const int32_t y = event->y - object->globalY();  // vtable +0x3c
    if (y > 0x1b) {
      int32_t type;
      void (*pick)();
      if (y < 0x4c) {
        type = 0, pick = MapSwitch;
      } else if (y < 0x74) {
        type = 1, pick = InfoSwitch;
      } else if (y < 0xae) {
        type = 2, pick = MissionSwitch;
      } else if (y <= 0xe2) {
        type = 3, pick = SalvageSwitch;
      } else {
        return;
      }
      if (map->field7c4 == type && map->IsHidden() == 0) return;  // vtable +0x10c
      pick();
      playSample(0x36);
      return;
    }
    application->grab(object);
    map->HideMe(map->IsHidden() == 0 ? 1 : 0);  // vtable +0x108, +0x10c
  } else if (event->type == 4) {
    application->release();
  } else if (event->type == 7) {
    application->SetCurrentCursor(0);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007400a0 ?TabTopEvent@@YAXPAVaObject@@PAVaEvent@@@Z (TabTopEvent)
void TabTopEvent(aObject*, aEvent* event) {
  TacticalMap* const map = Terrain::terrainTacticalMap;
  if (event->type == 1) {
    map->HideMe(map->IsHidden() == 0 ? 1 : 0);  // vtable +0x108, +0x10c
  } else if (event->type == 7) {
    application->SetCurrentCursor(0);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007400f0 ?TabBottomEvent@@YAXPAVaObject@@PAVaEvent@@@Z (TabBottomEvent)
void TabBottomEvent(aObject*, aEvent* event) {
  if (event->type == 1) {
    if (Terrain::terrainTacticalMap->field7c4 != 3) {
      playSample(0x36);
      SalvageSwitch();
    }
  } else if (event->type == 7) {
    application->SetCurrentCursor(0);
  }
}

namespace {
// 0x007a34a4
constexpr int32_t buttonActions[8] = {0xf, 0xe, 0xd, 0xc, 0x13, 0x11, 0x3, 0x35};

void loadText(uint32_t id, char (&buffer)[256]) { cLoadString(thisInstance, id, buffer, 0xfe); }

// 0x740e14 .. 0x741018, 0x741855 .. 0x7418d0: the text is cut at 0x31 characters and ended at +0x31
void setText(char* field, const char* text) {
  std::strncpy(field, text, 0x31);
  field[0x31] = 0;
}

char* copyOfText(const char* text) {
  const size_t size = std::strlen(text) + 1;
  char* const copy = static_cast<char*>(systemHeap->malloc(uint32_t(size)));
  std::memcpy(copy, text, size);
  return copy;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x007406c0 ?init@TacticalMap@@QAEJJJ@Z (TacticalMap::init)
int32_t TacticalMap::init(int32_t atX, int32_t atY) {
  char line[256];
  field544 = -1;
  field540 = -1;
  field548 = -1;
  const int32_t blockVertices = Terrain::verticesBlockSide * Terrain::blocksMapSide;
  zoom = 1;
  shown = nullptr;
  field530 = 0;
  field810 = 0;
  heapBlock7cc = nullptr;
  tacMapCenter.z = 0.0f;
  tacMapCenter.y = 0.0f;
  tacMapCenter.x = 0.0f;
  field510 = blockVertices;
  field554 = 0;
  field550 = 0;
  aPort* port = new aPort;
  port55c = port;
  if (port == nullptr) Fatal(0xffffffff, " No RAM for TacMap ", nullptr);
  FullPathFileName path;
  path.init(terrainPath, Terrain::terrainName, ".tga");
  int32_t result = port->init(path.fullName);
  Assert(result == 0, uint32_t(result), " could not start tacticalMap ", nullptr);
  // 0x7407af; FIX (A): docs/fixes.md (TacticalMap::init)
  const PANE* const pane = port->frame();
  mapWidth = pane != nullptr ? pane->window->x_max : 0;
  mapHeight = pane != nullptr ? pane->window->y_max : 0;
  aPort* const picture = new aPort;
  mapPort = picture;
  if (port == nullptr) Fatal(0xffffffff, " No RAM for TacMap ", nullptr);  // 0x7407f4: tests the first port
  picture->init(field510, field510);  // vtable +0
  if (result != 0) Fatal(uint32_t(result), " Unable to create Port for TacMap ", nullptr);  // 0x740814
  guiHeap->free(picture->frame()->window->buffer);
  if (homeTeam->alignment == -1) picture->frame()->window->buffer = Terrain::ClanVisibleBits->flagHeap->getHeapPtr();
  else picture->frame()->window->buffer = Terrain::terrainVisibleBits->flagHeap->getHeapPtr();
  const double side = double(field510);
  const double diagonal = std::sqrt(side * side + side * side) * double(Terrain::metersPerVertex);  // 0x740882
  baseScale = float(diagonal);
  scale = float(diagonal * double(kScale) / double(zoom));

  port564 = new aPort;
  uint32_t loaded = uint32_t(port564->init("mfdmwn00.tga"));
  Assert(loaded == 0, loaded, "Error reading tacmap MFD background", nullptr);
  port568 = new aPort;
  loaded = uint32_t(port568->init("mfddwn00.tga"));
  Assert(loaded == 0, loaded, "Error reading info MFD background", nullptr);
  port56c = new aPort;
  loaded = uint32_t(port56c->init("mfdbwn00.tga"));
  Assert(loaded == 0, loaded, "Error reading mission MFD background", nullptr);
  result = aObject::init(atX, atY, 0x8c, 0xef, nullptr);  // 0x60e520
  if (result != 0) return result;

  if (events.MPlayer != nullptr) {  // 0x7409a8
    port570 = new aPort;
    loaded = uint32_t(port570->init("mfdswn01.tga"));
    Assert(loaded == 0, loaded, "Error reading salvage MFD background", nullptr);
    auto* const chat = new aChatWindow;
    chatWindow = chat;
    result = chat->init(6, 0x22, 0x82, 0x99, nullptr);
    addChild(chat);  // vtable +0x28
    Assert(result == 0, uint32_t(result), "Error initing chat object", nullptr);
  } else {
    port570 = port56c;  // 0x740a5d
    result = 0;
  }
  field7c0 = 0;
  aObject* tab = new aObject;
  object588 = tab;
  tab->init(width(), 0, 0xc, 4, nullptr);  // 0x740aa5: the width() call leaves its pushed arguments
  tab->port()->init("mfdmts00.tga");  // vtable +0xe8
  tab->setEventRoutine(TabTopEvent);  // vtable +0xd0
  tab->SetTransparent(-1);  // vtable +0x114
  addChild(tab);
  tab = new aObject;
  object584 = tab;
  tab->init(width(), 4, 0xc, 0xe7, nullptr);  // 0x740b1c
  int32_t blinkerY = 0;
  if (events.MPlayer != nullptr) {
    blinkerY = tab->bottom() - 0x3a;  // vtable +0x124
    tab->port()->init("mfdmts03.tga");
    aObject* blinker = new aObject;
    object7b8 = blinker;
    const int32_t blinkerResult = blinker->init(width() + 2, blinkerY, 0xa, 0x3a, nullptr);  // 0x740b8e
    Assert(blinkerResult == 0, uint32_t(blinkerResult), "Error initing chat blinker object", nullptr);
    blinker->port()->init("mfdsts05.tga");
    blinker->setDepth(10);  // vtable +0x78
    addChild(blinker);
    object7b8->ShowGUIWindow(0);  // vtable +0xfc
    object7b8->setEventRoutine(BlinkerHandleEvent);
    blinker = new aObject;
    object7b4 = blinker;
    result = blinker->init(width(), blinkerY, 0xa, 0x3a, nullptr);  // 0x740c31
    Assert(result == 0, uint32_t(result), "Error initing chat blinker object", nullptr);
    blinker->port()->init("mfdsts04.tga");
    blinker->setDepth(10);
    addChild(blinker);
    object7b4->ShowGUIWindow(0);
    object7b4->setEventRoutine(BlinkerHandleEvent);
  } else {
    tab->port()->init("mfdmts01.tga");  // 0x740c9f
  }
  object584->setEventRoutine(TabStripEvent);
  addChild(object584);
  tab = new aObject;
  object58c = tab;
  tab->init(width(), 0xeb, 0xc, 4, nullptr);  // 0x740d07
  tab->port()->init("mfdmts02.tga");
  tab->setEventRoutine(TabBottomEvent);
  tab->SetTransparent(-1);
  addChild(tab);
  field58 = 6;
  ShowGUIWindow(0);
  setBackColor(0x10);  // vtable +0xb0
  SetHideDirection(0);  // vtable +0x110

  struct ArtilleryPlan {
    int32_t x, kind, text;
    const char *up, *down, *gray;
  };
  const ArtilleryPlan artillery[4] = {{6, 0xf9, 0x93, "mfdtbh00.tga", "mfdtbg00.tga", "mfdtbn00.tga"},
                                      {0x26, 0xf8, 0x94, "mfdtbh01.tga", "mfdtbg01.tga", "mfdtbn01.tga"},
                                      {0x47, 0xfa, 0x95, "mfdtbh02.tga", "mfdtbg02.tga", "mfdtbn02.tga"},
                                      {0x68, 0x204, 0x96, "mfdtbh03.tga", "mfdtbg03.tga", "mfdtbn03.tga"}};
  for (int32_t i = 0; i < 4; ++i) {  // 0x740d73
    auto* const button = new ArtilleryButton;
    artilleryButtons[i] = button;
    button->init(artillery[i].x, 6, 0x1f, 0x16, nullptr);
    button->setUpPicture(artillery[i].up);
    button->setDownPicture(artillery[i].down);
    button->setGrayPicture(artillery[i].gray);
    button->pushed = artillery[i].kind;
    loadText(uint32_t(artillery[i].text), line);
    setText(button->text(), line);
    addChild(button);
  }

  struct ToolPlan {
    int32_t slot;
    int32_t x;
    const char *up, *down, *gray;
    void (*action)();
  };
  const ToolPlan tools[3] = {
      {0, 0xf, "mfddbh01.tga", "mfddbg01.tga", "mfddbn01.tga", ArmorFrontButton},
      {2, 0x56, "mfddbh02.tga", "mfddbg02.tga", "mfddbn02.tga", PayloadButton},
      {1, 0x35, "mfddbh03.tga", "mfddbg03.tga", "mfddbn03.tga", RearButton}};
  for (const ToolPlan& plan : tools) {  // 0x741040
    auto* const button = new aToolButton;
    objects7a0[plan.slot] = button;
    button->init(plan.x, 0xcc, 0x20, 0xc, nullptr);
    button->setUpPicture(plan.up);
    button->setDownPicture(plan.down);
    button->setGrayPicture(plan.gray);
    button->framed = 0;
    button->draw();
    button->callback()->setExec(plan.action);  // vtable +0x140
    addChild(button);
  }

  struct ScrollPlan {
    aButton** field;
    int32_t x, y, w, h;
    const char *up, *down, *gray;
    void (*event)(aObject*, aEvent*);
  };
  const ScrollPlan scrolls[4] = {
      {&scrollButtons[0], 0x4b, 0xb5, 0xd, 0xb, "mfdmbh00.tga", "mfdmbg00.tga", "mfdmbn00.tga", TMCUp},
      {&scrollButtons[1], 0x59, 0xc0, 0xd, 0xb, "mfdmbh01.tga", "mfdmbg01.tga", "mfdmbn01.tga", TMCLeft},
      {&scrollButtons[2], 0x4b, 0xcd, 0xd, 0xb, "mfdmbh02.tga", "mfdmbg02.tga", "mfdmbn02.tga", TMCDown},
      {&scrollButtons[3], 0x3f, 0xc0, 0xd, 0xb, "mfdmbh03.tga", "mfdmbg03.tga", "mfdmbn03.tga", TMCRight}};
  for (const ScrollPlan& plan : scrolls) {  // 0x7411c0
    auto* const button = new aButton;
    *plan.field = button;
    button->init(plan.x, plan.y, plan.w, plan.h, nullptr);
    button->setUpPicture(plan.up);
    button->setDownPicture(plan.down);
    button->setGrayPicture(plan.gray);
    button->setEventRoutine(plan.event);
    addChild(button);
  }
  auto* zoomOut = new aButton;
  zoomOutButton = zoomOut;
  zoomOut->init(0x74, 0xca, 0xd, 0xd, nullptr);
  zoomOut->setUpPicture("mfdmbh04.tga");
  zoomOut->setDownPicture("mfdmbg04.tga");
  zoomOut->setGrayPicture("mfdmbn04.tga");
  zoomOut->callback()->setExec(TMCZoomOut);
  zoomOut->disabled = -1;
  zoomOut->draw();
  addChild(zoomOut);
  auto* zoomIn = new aButton;
  zoomInButton = zoomIn;
  zoomIn->init(0x74, 0xb6, 0xd, 0xd, nullptr);
  zoomIn->setUpPicture("mfdmbh05.tga");
  zoomIn->setDownPicture("mfdmbg05.tga");
  zoomIn->setGrayPicture("mfdmbn05.tga");
  zoomIn->callback()->setExec(TMCZoomIn);
  addChild(zoomIn);
  for (int32_t i = 0; i < 4; ++i) {  // 0x7414b7
    aButton* const button = Terrain::terrainTacticalMap->scrollButtons[i];
    button->disabled = -1;
    button->draw();
  }

  aObject* palette = new aObject;
  object798 = palette;
  palette->init(0, 0xe9, 0x8c, 0x35, nullptr);
  palette->setDepth(10);
  palette->port()->init("mfdcwn00.tga");
  addChild(palette);
  object798->ShowGUIWindow(0);
  aObject* const paletteBack = new aObject;
  object79c = paletteBack;
  paletteBack->init(palette->width(), 0, 2, 0x35, nullptr);  // 0x74159c: object798's width()
  paletteBack->port()->init("mfdcwn01.tga");
  paletteBack->SetTransparent(-1);
  object798->addChild(paletteBack);
  auto* const toggle = new aToolButton;
  object75c = toggle;
  toggle->init(6, 0xe0, 9, 9, nullptr);
  toggle->setUpPicture("mfdcwn02.tga");
  toggle->setDownPicture("mfdcwn03.tga");
  toggle->framed = 0;
  toggle->draw();
  toggle->callback()->setExec(TogglePalette);
  addChild(toggle);
  object7ac = new aObject;
  object7ac->init(0, 0, 0xb, 0xb, nullptr);
  object7ac->port()->init("mfddbg04.tga");
  object7ac->ShowGUIWindow(0);
  addChild(object7ac);
  object7b0 = new aObject;
  object7b0->init(0, 0, 0xb, 0xb, nullptr);
  object7b0->port()->init("mfddbg05.tga");
  object7b0->ShowGUIWindow(0);
  addChild(object7b0);
  field7f0 = -999.0f;  // 0x74170e
  int32_t buttonX = 6;
  int32_t buttonY = 2;
  for (int32_t i = 0; i < 8; ++i) {  // 0x741729
    auto* const button = new ToolPalButton;
    palButtons[i] = button;
    button->init(buttonX, buttonY, 0x1f, 0x16, nullptr);
    button->callback()->setMessage(button, 0x14);
    button->setEventRoutine(ToolPaletteButtonEvent);
    char name[16];
    std::snprintf(name, sizeof name, i == 7 ? "mfdcbn%02i.tga" : "mfdcbh%02i.tga", i);
    button->setUpPicture(name);
    std::snprintf(name, sizeof name, i == 7 ? "mfdcbh%02i.tga" : "mfdcbg%02i.tga", i);
    button->setDownPicture(name);
    std::snprintf(name, sizeof name, "mfdcbn%02i.tga", i);
    button->setGrayPicture(name);
    button->framed = 0;
    button->draw();
    if (i == 7) {
      if (only45Pixel == 0 && events.MPlayer == nullptr) {
        button->order = 0x35;
        loadText(0x91, line);
      } else {
        button->setGrayPicture("mfdcbn07a.tga");
        button->disabled = -1;
        button->draw();
        loadText(0x92, line);
      }
      setText(button->name, line);
    } else {
      button->order = buttonActions[i];
      loadText(uint32_t(0x8a + i), line);
      setText(button->name, line);
    }
    object798->addChild(button);
    buttonX += 1 + button->width();
    if (i == 3) {
      buttonX = 6;
      buttonY = 0x19;
    }
  }

  auto* const video = new VideoWindow;
  videoWindow = video;
  video->init(6, 0xaa, 0x30, 0x30, nullptr);
  video->setBackground("mfdmwn01.tga");  // vtable +0x5c
  addChild(video);
  videoWindow->draw();
  auto* const briefing = new aScrollTextObject;
  object740 = briefing;
  Assert(briefing != nullptr ? 1 : 0, 0, "Not enough memory for text view.", nullptr);
  briefing->init(5, 0x22, 0x76, 0xb8, nullptr);
  addChild(briefing);
  object740->ShowGUIWindow(0);
  auto* const salvageView = new aScrollTextObject;
  this->text = salvageView;
  Assert(salvageView != nullptr ? 1 : 0, 0, "Not enough memory for salvage view.", nullptr);
  salvageView->init(5, 0x22, 0x76, 0xb8, nullptr);
  addChild(salvageView);
  this->text->ShowGUIWindow(0);

  numSalvage = 0;
  scrollX = 0;
  scrollY = 0;
  field528[0] = 0;
  field528[1] = 0;
  SetDisplayType(0);  // 0x744e10
  window594 = portValue->frame()->window;
  mapRect.left = 6;
  field598 = 6;
  mapRect.top = 0x22;
  field59c = 0x22;
  field4ac[0] = 0x70;
  mapRect.right = 0x87;
  field5a0 = 0x87;
  field4ac[1] = 0xb2;
  mapRect.bottom = 0xa3;
  field5a4 = 0xa3;
  field4ac[2] = 0x89;
  field4ac[3] = 199;
  field4ac[4] = 0x70;
  field4ac[5] = 199;
  field4ac[6] = 0xb2;
  field4ac[7] = 0xdb;
  for (aPort*& spare : ports574) spare = new aPort;
  SetDataDisplayMode(0, -1);
  field7ec = 0;
  draw();  // vtable +0x40

  for (int32_t i = 0; i < 5; ++i) {  // 0x741ca6
    loadText(uint32_t(0x7c + i), line);
    typeString[i] = copyOfText(line);
  }
  for (int32_t i = 0; i < 4; ++i) {
    loadText(uint32_t(0x78 + i), line);
    statusString[i] = copyOfText(line);
  }
  for (int32_t& word : field814) word = -1;
  reinterpret_cast<uint8_t*>(field814)[0x8fa - 0x814] = 0x13;
  reinterpret_cast<uint8_t*>(field814)[0x8fc - 0x814] = 0x13;
  for (GameObject*& entry : salvage) entry = nullptr;
  return result;
}
