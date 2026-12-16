// The tactical map's probe (tests/differential/test_tacmap.py, MC1-182 part 1): one TacticalMap whose children are spies
// (each logs the virtuals the map calls: delete, destroy, draw, handleEvent, ShowGUIWindow), its fields set from the
// test's numbers, and its part-1 functions run. The original's side stands for the same virtuals through a vtable of
// stubs; the timers and samples are observed through the application's timer table and TacticalMapHooks::sample.
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

#include "Camera/camera.h"
#include "Engine/font.h"
#include "Lib/Heap.h"
#include "Lib/ffile.h"
#include "Object/gameobj.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/warrior.h"
#include "Sound/radio.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "gui/abutton.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/atextbox.h"
#include "gui/afont.h"
#include "gui/atimer.h"
#include "gui/display.h"
#include "gui/events.h"
#include "ai/move.h"
#include "Vfx/vfx.h"
#include "tacmap_text.h"
#include "iface/iface.h"
#include "Camera/viewwin.h"
#include "Object/comndr.h"
#include <cstdlib>
#include "main.h"
#include "mission/scenario.h"

#ifdef _WIN32
#define PROBE extern "C" __declspec(dllexport)
#else
#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif
#endif

namespace {
std::vector<int32_t> tmLog;  // records of four: code, id, a, b
bool tmStopClears = false;  // the movie's stop leaves the radio's movie word 0 (MC1-412)
void record(int32_t code, int32_t id, int32_t a = 0, int32_t b = 0) {
  tmLog.insert(tmLog.end(), {code, id, a, b});
}

struct Script {
  int32_t id = -1, gx = 0, gy = 0, w = 0, h = 0;
};

template <class B>
struct Spy : B {
  Script s;
  ~Spy() override { record(0, s.id); }
  void destroy() override { record(8, s.id); }
  void draw() override { record(0x40, s.id); }
  void moveTo(int32_t x, int32_t y, int32_t) override { record(0x1c, s.id, x, y); }
  void resize(int32_t w, int32_t h) override { record(0x20, s.id, w, h); }
  void handleEvent(aEvent* event) override { record(0x54, s.id, event->type, event->key); }
  void ShowGUIWindow(int32_t show) override {
    record(0xfc, s.id, show);
    B::showing = show;
  }
  int32_t globalX() override { return s.gx; }
  int32_t globalY() override { return s.gy; }
  int32_t width() override { return s.w; }
  int32_t height() override { return s.h; }
};

struct SpyPort : aPort {
  int32_t id = -1;
  ~SpyPort() override {
    record(0, id);
    frameValue = nullptr;  // (the pane is the test's, not the heap's)
  }
  void destroy() override { record(4, id); }
};

uint8_t tmMapFramePixels[64 * 64];
WINDOW tmMapFrameWindow;
PANE tmMapFramePane;

// The map: its own globalX, globalY and width scripted (HideMe reads them); draw is the hook.
struct TmMap : TacticalMap {
  Script s;
  PANE* frame() override {
    tmMapFrameWindow = WINDOW{};
    tmMapFrameWindow.buffer = tmMapFramePixels;
    tmMapFrameWindow.x_max = 63, tmMapFrameWindow.y_max = 63;
    tmMapFramePane = PANE{&tmMapFrameWindow, 0, 0, 63, 63};
    return &tmMapFramePane;
  }
  int32_t globalX() override { return s.gx; }
  int32_t globalY() override { return s.gy; }
  int32_t width() override { return s.w; }
};

alignas(TmMap) uint8_t tmMapStorage[sizeof(TmMap)];
TmMap* tmMap = nullptr;
TacticalMap* tmMapInit = nullptr;  // the map Terrain::init made, put back for Terrain::destroy
alignas(8) uint8_t tmInterface[0x100];  // (MPlayer's stand-in)
InterfaceObject tmIface;
PANE tmPane;
WINDOW tmWindow;
BigGameObject tmObject;
_ObjectPosition tmPosition;
Camera tmEye;
Font tmFont;
SoundSystem tmSound;
RadioData tmRadio;
std::vector<int32_t> tmSamples;

// The pilot the video window shows and the vehicle it drives: setSelected (vtable +0xfc) is logged (id 60).
struct StarMover : Mover {
  vector_3d where{};
  void setSelected(int32_t on) override { record(0xfc, 60, on); }
  vector_3d getPosition() override { return where; }
};
alignas(StarMover) uint8_t tmStarMoverStorage[sizeof(StarMover)];
alignas(MechWarrior) uint8_t tmStarPilotStorage[sizeof(MechWarrior)];
StarMover* tmStarMover = nullptr;
MechWarrior* tmStarPilot = nullptr;
char tmCallsign[] = "";
// The mech bar whose pressed id the video window writes (theInterface +0x30), and a unit that can jump (part 0x2fe)
// for JumperSelected.
aMechBar& tmBar = *::new aMechBar;
constexpr int32_t kSentinel = 0x7a7a7a7a, kJumperId = 0x2fe;
struct JumpMover : Mover {
  int32_t canJump() override { return 1; }
};
alignas(JumpMover) uint8_t tmJumperStorage[sizeof(JumpMover)];
alignas(ObjectQueue) uint8_t tmQueueStorage[sizeof(ObjectQueue)];

constexpr int32_t kObjects = 35, kPorts = 10;
Script* tmScripts[kObjects] = {};

// The object slots, by id (the test's table names the same ones): where each lives in the map.
aObject** objectSlot(TacticalMap* m, int32_t id) {
  static aObject* chat;
  (void)chat;
  if (id < 4) return reinterpret_cast<aObject**>(&m->artilleryButtons[id]);
  if (id < 12) return &m->palButtons[id - 4];
  if (id < 16) return reinterpret_cast<aObject**>(&m->scrollButtons[id - 12]);
  switch (id) {
    case 16: return reinterpret_cast<aObject**>(&m->zoomInButton);
    case 17: return reinterpret_cast<aObject**>(&m->zoomOutButton);
    case 18: return &m->object7b4;
    case 19: return &m->object7b8;
    case 20: return reinterpret_cast<aObject**>(&m->videoWindow);
    case 21: return reinterpret_cast<aObject**>(&m->chatWindow);
    case 22: return reinterpret_cast<aObject**>(&m->text);
    case 23: return &m->object740;
    case 24: return &m->object75c;
    case 25: return &m->object798;
    case 26: return &m->object79c;
    case 27: case 28: case 29: return &m->objects7a0[id - 27];
    case 30: return &m->object7ac;
    case 31: return &m->object7b0;
    case 32: return &m->object584;
    case 33: return &m->object588;
    default: return &m->object58c;
  }
}
aPort** portSlot(TacticalMap* m, int32_t k) {
  switch (k) {
    case 0: return &m->port55c;
    case 1: return &m->mapPort;
    case 2: return &m->port564;
    case 3: return &m->port568;
    case 4: return &m->port56c;
    case 5: return &m->port570;
    default: return &m->ports574[k - 6];
  }
}

aObject* makeObject(int32_t id) {
  Script* script = nullptr;
  aObject* made;
  if (id < 4) {
    auto* o = new Spy<ArtilleryButton>;
    script = &o->s, made = o;
  } else if (id < 12) {
    auto* o = new Spy<ToolPalButton>;
    script = &o->s, made = o;
  } else if ((id >= 27 && id <= 29) || id == 24) {
    auto* o = new Spy<aToolButton>;
    script = &o->s, made = o;
  } else if (id < 18) {
    auto* o = new Spy<aButton>;
    script = &o->s, made = o;
  } else if (id == 20) {
    auto* o = new Spy<VideoWindow>;
    script = &o->s, made = o;
  } else if (id == 21) {
    auto* o = new Spy<aChatWindow>;
    script = &o->s, made = o;
  } else if (id == 22) {
    auto* o = new Spy<aScrollTextObject>;
    script = &o->s, made = o;
  } else {
    auto* o = new Spy<aObject>;
    script = &o->s, made = o;
  }
  script->id = id;
  tmScripts[id] = script;
  return made;
}
}  // namespace

static UserHeap* tmHeap = nullptr;
static UserHeap* tmSharedHeap = nullptr;

// The map, made fresh: v[0..8] scale's bits, field510, baseScale's bits, zoom, scrollX, scrollY, field530, mapWidth,
// mapHeight; v[9..12] hidden, slide, savedX, savedY; v[13, 14] field7c0, field7c4; v[15..17] the map's globalX, globalY,
// width; v[18] the turn, v[19] MPlayer (0 none). present[0..34] which objects exist, ports[0..9] which ports (each a spy); the interface's step and edge wait
// are step and edge. withEye: the eye's position (eye[0..2]'s bits) or none; sound: 0 none, 1 a sound system.
// A window whose text calls count (tests/tacmap_text.h): a real aScrollTextObject on a dot font and a small screen, as
// the missionres bounds test builds one, so ResetPortSize and PositionScrollTab (not virtual) run on real ports.
namespace {
std::vector<uint8_t> dotFontData() {
  constexpr uint32_t count = 256, glyph = 4 + 2, tableEnd = 0x10 + count * 4;
  std::vector<uint8_t> f(tableEnd + count * glyph, 0);
  auto put = [&](uint32_t at, uint32_t v) { std::memcpy(f.data() + at, &v, 4); };
  put(0, 0x2e31);
  put(4, count);
  put(8, 2);
  for (uint32_t k = 0; k < count; ++k) {
    const uint32_t at = tableEnd + k * glyph;
    put(0x10 + k * 4, at);
    put(at, 1);
    f[at + 4] = f[at + 5] = 0x77;
  }
  return f;
}

struct CountingText : aScrollTextObject {
  TextCounts* counts = nullptr;
  void Print(const char* line, uint8_t color) override {
    if (color == 0xb && !counts->inRefresh) ++counts->headers;
    counts->prints.emplace_back(color, line ? line : "");
  }
  void Clear() override {
    ++counts->clears;
    counts->inRefresh = true;
  }
  void draw() override {
    if (counts->inRefresh)
      counts->inRefresh = false;
    else
      ++counts->draws;
  }
};
}  // namespace

// Every font the text window reads is the dot font (put back before each use: other probes set their own).
void useCountingFonts() {
  static std::vector<uint8_t> fontData = dotFontData();
  static aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  aFont** f = &guiFonts.systemFont;
  for (int k = 0; k < 27; ++k) f[k] = &dots;
  for (auto& row : guiFonts.fonts)
    for (aFont*& font : row) font = &dots;
}

static UserHeap* countingHeap() {
  static UserHeap* heap = [] {
    auto* h = new UserHeap;
    h->init(0x400000, "TextHeap");
    return h;
  }();
  return heap;
}
TextHeapScope::TextHeapScope() : saved(guiHeap) { guiHeap = countingHeap(); }
TextHeapScope::~TextHeapScope() { guiHeap = saved; }

aScrollTextObject* makeCountingText(TextCounts* counts) {
  useCountingFonts();
  static std::vector<uint8_t> pixels(64 * 48, 0);
  if (guiHeap == nullptr) {
    guiHeap = new UserHeap;
    guiHeap->init(0x4000000, "GuiHeap");
  }
  if (application == nullptr) application = new aSystem;
  application->screenWidth = 64;
  application->screenHeight = 48;
  if (screenPort == nullptr) {
    screenPort = new aPort;
    screenPort->init(64, 48);
    screenPort->bitmap()->buffer = pixels.data();
  }
  if (events.screenWindow == nullptr) {
    auto* screen = new aObject;
    screen->init(0, 0, 64, 48, nullptr);
    events.screenWindow = screen;
  }
  auto* text = new CountingText;
  text->counts = counts;
  text->init(0, 0, 40, 30, nullptr);
  return text;
}

PROBE void probe_tmap_setup(const int32_t* v, const int32_t* present, const int32_t* ports, int32_t step, int32_t edge,
                            const int32_t* eye, int32_t withSound, int32_t movie) {
  // Each map's children come from a heap of its own, made fresh (2500 maps of 35 windows would fill the shared 64 MB one);
  // probe_tmap_release puts the shared one back, which holds the map Terrain::init made.
  if (tmSharedHeap == nullptr) tmSharedHeap = guiHeap;
  delete tmHeap;
  tmHeap = new UserHeap;
  tmHeap->init(0x400000, "GuiHeap");
  guiHeap = tmHeap;
  if (!application) application = new aSystem;
  if (application->timerManager) {
    application->timerManager->destroy();
    aTimerManager::operator delete(application->timerManager);
  }
  application->timerManager = new aTimerManager;
  application->timerManager->Init();
  display.tickCount = [] { return 0u; };
  tmLog.clear();
  tmSamples.clear();
  tmMap = ::new (tmMapStorage) TmMap;
  float f;
  std::memcpy(&f, &v[0], 4), tmMap->scale = f;
  tmMap->field510 = v[1];
  std::memcpy(&f, &v[2], 4), tmMap->baseScale = f;
  tmMap->zoom = v[3];
  tmMap->scrollX = v[4];
  tmMap->scrollY = v[5];
  tmMap->field530 = v[6];
  tmMap->mapWidth = v[7];
  tmMap->mapHeight = v[8];
  tmMap->hidden = v[9];
  tmMap->slide = v[10];
  tmMap->savedX = v[11];
  tmMap->savedY = v[12];
  tmMap->field7c0 = v[13];
  tmMap->field7c4 = v[14];
  tmMap->s.gx = v[15], tmMap->s.gy = v[16], tmMap->s.w = v[17];
  for (int32_t id = 0; id < kObjects; ++id) *objectSlot(tmMap, id) = present[id] ? makeObject(id) : nullptr;
  for (int32_t k = 0; k < kPorts; ++k) {
    aPort** slot = portSlot(tmMap, k);
    if (!ports[k]) continue;
    auto* p = new SpyPort;
    p->id = 40 + k;
    *slot = p;
    if (k == 1) {
      tmWindow = WINDOW{};
      tmWindow.buffer = reinterpret_cast<uint8_t*>(&tmWindow);
      tmPane = PANE{&tmWindow, 0, 0, 1, 1};
      p->frameValue = &tmPane;
    }
  }
  if (Terrain::terrainTacticalMap != tmMap) tmMapInit = Terrain::terrainTacticalMap;
  Terrain::terrainTacticalMap = tmMap;
  std::memset(tmInterface, 0, sizeof tmInterface);
  tmIface = InterfaceObject{};
  tmIface.order = 0, tmIface.field18 = 0;
  tmIface.tacScrollSpeed = int16_t(step);
  tmIface.scrollStart = int16_t(edge);
  tmIface.tacMap = reinterpret_cast<TacticalMap*>(uintptr_t(0x5a5a5a5a));
  tmIface.mechBar = &tmBar;
  tmBar.pressedId = kSentinel;
  events.theInterface = &tmIface;
  if (eye) {
    std::memcpy(&tmEye.position.x, &eye[0], 4);
    std::memcpy(&tmEye.position.y, &eye[1], 4);
    std::memcpy(&tmEye.position.z, &eye[2], 4);
    ::eye = &tmEye;
  } else {
    ::eye = nullptr;
  }
  tmSound = SoundSystem{};
  tmRadio = RadioData{};
  tmRadio.movie = (movie & 1) ? &tmRadio : nullptr;
  tmRadio.smack = (movie & 1) ? &tmRadio : nullptr;
  tmStarMover = ::new (tmStarMoverStorage) StarMover;
  tmStarPilot = ::new (tmStarPilotStorage) MechWarrior;
  tmStarMover->partId = 0x1234;
  tmStarPilot->vehicle = tmStarMover;
  tmStarPilot->callsign = tmCallsign;
  if (tmMap->videoWindow) tmMap->videoWindow->star = (movie & 2) ? tmStarPilot : nullptr;
  tmSound.currentMessage = &tmRadio;
  soundSystem = withSound ? &tmSound : nullptr;
  tacticalMapHooks = TacticalMapHooks{};
  tacticalMapHooks.draw = [](TacticalMap*) { record(0x40, 99); };
  tacticalMapHooks.sound = [](uint32_t sample) { tmSamples.push_back(int32_t(sample)); };
  soundGame.stopMessageMovie = [](void*) {
    record(0x134, 98);
    if (tmStopClears) tmRadio.movie = nullptr;
  };
  soundGame.deleteMessageMovie = [](void*) { record(0, 98); };
  events.turn = v[18];
  events.MPlayer = v[19] ? tmInterface : nullptr;
}

// The interface's words (+0xa0, +0x18); its selection set so IsSelected(the star), AnySelected(0) and JumperSelected
// answer as the test's stubs of the original do (a lance chosen for "any", the jumping unit for "jumper"); the star's
// part id and the time (tmStarMover must exist: after setup).
PROBE void probe_tmap_iface(int32_t at, int32_t value) { (at == 0xa0 ? tmIface.order : tmIface.field18) = value; }
PROBE void probe_tmap_answers(int32_t selected, int32_t any, int32_t jumper, int32_t partId, float time) {
  tmIface.numSelected = 0;
  tmIface.numSelectedLances = 0;
  if (selected != 0) tmIface.selected[tmIface.numSelected++] = partId;
  if (any != 0 && jumper == 0) tmIface.numSelectedLances = 1;
  if (jumper != 0) {
    auto* j = ::new (tmJumperStorage) JumpMover;
    j->objectClass = 2;
    j->partId = kJumperId;
    MoverRoster[kJumperId - 0x200] = j;
    if (objectList == nullptr) objectList = reinterpret_cast<ObjectQueue*>(tmQueueStorage);
    tmIface.selected[tmIface.numSelected++] = kJumperId;
  } else if (MoverRoster[kJumperId - 0x200] == reinterpret_cast<BaseObject*>(tmJumperStorage)) {
    MoverRoster[kJumperId - 0x200] = nullptr;
  }
  tmStarMover->partId = partId;
  events.scenarioTime = time;
}

// A palette button's disabled and pushed words and its order (ids 4..11), a ToolPalButton's fields.
PROBE void probe_tmap_btn(int32_t id, int32_t disabled, int32_t pushed, int32_t order) {
  aObject* o = *objectSlot(tmMap, id);
  if (!o) return;
  static_cast<aButton*>(o)->disabled = disabled;
  static_cast<aToolButton*>(o)->pushed = pushed;
  if (id >= 4 && id < 12) static_cast<ToolPalButton*>(o)->order = order;
}

// A VideoWindow that is not a spy: its own draw and display run on a 32 by 32 canvas, the star, the line font (a table
// of the test's, in the font's own format) and the map's 64 by 64 frame (what display draws its line on), its geometry
// scripted. probe_tmap_video_setup: v = star, shownAt bits, blink, anchorX bits, anchorY bits, pilotX bits, pilotY bits,
// gx, gy, width, background (1 or 0), position x, y, z bits, font scale bits, font scaled, font color, font x, font y;
// then the canvas, the background, the map's frame (their bytes), the font table and its length, the callsign.
// probe_tmap_video(0 draw, 1 display); probe_tmap_video_out: the state words, then the canvas and the map's frame.
namespace {
struct TmVideo : VideoWindow {
  Script s;
  int32_t globalX() override { return s.gx; }
  int32_t globalY() override { return s.gy; }
  int32_t width() override { return s.w; }
};
alignas(TmVideo) uint8_t tmVideoStorage[sizeof(TmVideo)];
TmVideo* tmVideo = nullptr;
uint8_t tmVideoPixels[32 * 32], tmVideoBackground[32 * 32], tmVideoFontData[0x2000];
Font tmVideoFont;
char tmVideoCallsign[16];
aPort* tmVideoBackgroundPort = nullptr;
}  // namespace
PROBE void probe_tmap_video_setup(const int32_t* v, const uint8_t* canvas, const uint8_t* background,
                                  const uint8_t* mapFrame, const uint8_t* font, int32_t fontLength, const char* callsign) {
  tmBar.pressedId = kSentinel;
  if (!tmVideo) {
    tmVideo = ::new (tmVideoStorage) TmVideo;
    tmVideo->portValue = new aPort;
    tmVideo->portValue->init(32, 32);
    tmVideo->portValue->bitmap()->buffer = tmVideoPixels;
    tmVideoBackgroundPort = new aPort;
    tmVideoBackgroundPort->init(32, 32);
    tmVideoBackgroundPort->bitmap()->buffer = tmVideoBackground;
  }
  tmVideo->star = v[0] ? tmStarPilot : nullptr;
  std::memcpy(&tmVideo->shownAt, &v[1], 4);
  tmVideo->blink = v[2];
  std::memcpy(&tmVideo->anchorX, &v[3], 4);
  std::memcpy(&tmVideo->anchorY, &v[4], 4);
  std::memcpy(&tmVideo->pilotX, &v[5], 4);
  std::memcpy(&tmVideo->pilotY, &v[6], 4);
  tmVideo->s.gx = v[7], tmVideo->s.gy = v[8], tmVideo->s.w = v[9];
  tmVideo->backgroundPort = v[10] ? tmVideoBackgroundPort : nullptr;
  std::memcpy(&tmStarMover->where.x, &v[11], 4);
  std::memcpy(&tmStarMover->where.y, &v[12], 4);
  std::memcpy(&tmStarMover->where.z, &v[13], 4);
  std::memcpy(tmVideoPixels, canvas, sizeof tmVideoPixels);
  std::memcpy(tmVideoBackground, background, sizeof tmVideoBackground);
  std::memcpy(tmMapFramePixels, mapFrame, sizeof tmMapFramePixels);
  std::memcpy(tmVideoFontData, font, size_t(fontLength));
  tmVideoFont = Font{};
  tmVideoFont.data = tmVideoFontData;
  for (const uint8_t*& l : tmVideoFont.letters) l = Font::NOT_LOOKED_UP;
  std::memcpy(&tmVideoFont.scale, &v[14], 4);
  tmVideoFont.scaled = v[15];
  tmVideoFont.color = uint32_t(v[16]);
  tmVideoFont.x = v[17], tmVideoFont.y = v[18];
  lineFont = &tmVideoFont;
  std::strncpy(tmVideoCallsign, callsign, sizeof tmVideoCallsign - 1);
  tmStarPilot->callsign = tmVideoCallsign;
}
PROBE void probe_tmap_video(int32_t fn) {
  if (fn == 0) tmVideo->draw();
  if (fn == 1) tmVideo->display();
}
PROBE void probe_tmap_video_out(int32_t* out, uint8_t* canvas, uint8_t* mapFrame) {
  int32_t n = 0;
  out[n++] = tmVideo->star != nullptr;
  std::memcpy(&out[n++], &tmVideo->pilotX, 4);
  std::memcpy(&out[n++], &tmVideo->pilotY, 4);
  std::memcpy(&out[n++], &tmVideo->anchorX, 4);
  std::memcpy(&out[n++], &tmVideo->anchorY, 4);
  std::memcpy(&out[n++], &tmVideo->shownAt, 4);
  out[n++] = tmVideo->blink;
  out[n++] = tmVideoFont.x, out[n++] = tmVideoFont.y, out[n++] = int32_t(tmVideoFont.color), out[n++] = tmVideoFont.scaled;
  std::memcpy(&out[n++], &tmVideoFont.scale, 4);
  std::memcpy(canvas, tmVideoPixels, sizeof tmVideoPixels);
  std::memcpy(mapFrame, tmMapFramePixels, sizeof tmMapFramePixels);
}

// SetID's world (docs/tacmap.md): one object (class 2 a mech with a pilot, class 3 a ground vehicle with its seats' pilots,
// by the part id in MoverRoster) whose type has an icon number, the pilots' picture file names, and two real ports (the
// map's own, and port568) to copy from: probe_tmap_setid_world(kind, icon, seats, partId, pictures (4 of 16 bytes), the
// map's canvas, port568's canvas; all 32 by 32). probe_tmap_artpath sets artPath. probe_tmap_setid_out: for each of the
// four pilot ports and the three pictures of the first button, width, height and a checksum of the bitmap; then the
// canvas, the length given of the damage shape, its bytes.
namespace {
struct IdMover : Mover {
  ObjectType* type = nullptr;
  MechWarrior* pilotValue = nullptr;
  ObjectType* getObjectType() override { return type; }
  MechWarrior* getPilot() override { return pilotValue; }
};
struct IdVehicle : GroundVehicle {
  ObjectType* type = nullptr;
  ObjectType* getObjectType() override { return type; }
};
alignas(IdMover) uint8_t idMoverStorage[sizeof(IdMover)];
alignas(IdVehicle) uint8_t idVehicleStorage[sizeof(IdVehicle)];
alignas(MechWarrior) uint8_t idPilotStorage[4][sizeof(MechWarrior)];
alignas(ObjectQueue) uint8_t idQueueStorage[sizeof(ObjectQueue)];
ObjectType idType;
char idPictures[4][16];
uint8_t idMapCanvas[32 * 32], id568Canvas[32 * 32];
aPort* idMapPort = nullptr;
WINDOW idMapWindow, id568Window;
PANE id568Pane;
ObjectQueue* idSavedQueue = nullptr;
int32_t idPartId = 0;
uint32_t checksum(const uint8_t* p, int32_t n) {
  uint32_t h = 2166136261u;
  for (int32_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
  return h;
}
}  // namespace
PROBE void probe_tmap_artpath(const char* path) { std::strncpy(artPath, path, sizeof artPath - 1); }
// ART.FST in a slot beside the terrain's (the way the camera test adds it), artPath "data\\art\\".
PROBE int32_t probe_tmap_art_fast(const char* artFst) {
  FastFile** grown = static_cast<FastFile**>(std::calloc(size_t(maxFastFiles + 1), sizeof(FastFile*)));
  for (int32_t i = 0; i < maxFastFiles; i++) grown[i] = fastFiles[i];
  fastFiles = grown;
  maxFastFiles++;
  std::snprintf(artPath, sizeof artPath, "%s", "data\\art\\");
  return FastFileInit(artFst);
}
PROBE void probe_tmap_setid_world(int32_t kind, int32_t icon, int32_t seats, int32_t partId, const char* pictures,
                                  const uint8_t* mapCanvas, const uint8_t* canvas568) {
  idType.iconNumber = icon;
  std::memcpy(idPictures, pictures, sizeof idPictures);
  idPartId = partId;
  for (int k = 0; k < 4; ++k) {
    auto* pilot = ::new (idPilotStorage[k]) MechWarrior;
    pilot->picture = idPictures[k];
  }
  if (kind == 2) {
    auto* m = ::new (idMoverStorage) IdMover;
    m->objectClass = 2;
    m->type = &idType;
    m->pilotValue = reinterpret_cast<MechWarrior*>(idPilotStorage[0]);
    MoverRoster[partId - 0x200] = m;
  } else {
    auto* v = ::new (idVehicleStorage) IdVehicle;
    v->objectClass = kind;
    v->type = &idType;
    v->seats = uint8_t(seats);
    for (int k = 0; k < 4; ++k) v->seatPilots[k] = k < seats ? reinterpret_cast<MechWarrior*>(idPilotStorage[k]) : nullptr;
    MoverRoster[partId - 0x200] = v;
  }
  idSavedQueue = objectList;
  objectList = reinterpret_cast<ObjectQueue*>(idQueueStorage);
  std::memcpy(idMapCanvas, mapCanvas, sizeof idMapCanvas);
  std::memcpy(id568Canvas, canvas568, sizeof id568Canvas);
  if (!idMapPort) {
    idMapPort = new aPort;
    idMapPort->init(32, 32);
    idMapPort->bitmap()->buffer = idMapCanvas;
  }
  tmMap->portValue = idMapPort;
  id568Window = WINDOW{};
  id568Window.buffer = id568Canvas;
  id568Window.x_max = 31, id568Window.y_max = 31;
  id568Pane = PANE{&id568Window, 0, 0, 31, 31};
  if (tmMap->port568) tmMap->port568->frameValue = &id568Pane;
  tmMap->field7c4 = 1;
}
PROBE void probe_tmap_setid_call(int32_t partId) { tmMap->SetID(partId); }
PROBE void probe_tmap_setid_out(int32_t* out, int32_t shapeLength, uint8_t* canvas, uint8_t* shape) {
  int32_t n = 0;
  auto picture = [&](aPort* port) {
    if (port == nullptr || port->bitmap() == nullptr) {
      out[n++] = -1, out[n++] = -1, out[n++] = 0;
      return;
    }
    out[n++] = port->width(), out[n++] = port->height();
    out[n++] = int32_t(checksum(port->bitmap()->buffer, port->width() * port->height()));
  };
  for (int k = 0; k < 4; ++k) picture(tmMap->ports574[k]);
  auto* button = static_cast<aButton*>(tmMap->objects7a0[0]);
  picture(button->upPort), picture(button->downPort), picture(button->grayPort);
  std::memcpy(canvas, idMapCanvas, sizeof idMapCanvas);
  if (tmMap->heapBlock7cc) std::memcpy(shape, tmMap->heapBlock7cc, size_t(shapeLength));
}
PROBE void probe_tmap_setid_release() {
  tmMap->portValue = nullptr;
  if (tmMap->port568) tmMap->port568->frameValue = nullptr;
  MoverRoster[idPartId - 0x200] = nullptr;
  objectList = idSavedQueue;
}

PROBE void probe_tmap_script(int32_t id, int32_t gx, int32_t gy, int32_t w, int32_t h) {
  if (id < 0 || id >= kObjects || !tmScripts[id]) return;
  tmScripts[id]->gx = gx, tmScripts[id]->gy = gy, tmScripts[id]->w = w, tmScripts[id]->h = h;
}

// The fields, by the setup's numbers (v[0..14]) then each artillery button's armed and the disabled and pushed
// words of the buttons (ids 0..17), the map's inside, the typeString and statusString tables' non-null bits, the
// interface's +0x9c word and the mapPort's pane's window, and what is left of each slot (1 present).
PROBE int32_t probe_tmap_state(int32_t* out) {
  int32_t n = 0;
  float f;
  f = tmMap->scale, std::memcpy(&out[n++], &f, 4);
  out[n++] = tmMap->field510;
  f = tmMap->baseScale, std::memcpy(&out[n++], &f, 4);
  out[n++] = tmMap->zoom;
  out[n++] = tmMap->scrollX;
  out[n++] = tmMap->scrollY;
  out[n++] = tmMap->field530;
  out[n++] = tmMap->mapWidth;
  out[n++] = tmMap->mapHeight;
  out[n++] = tmMap->hidden;
  out[n++] = tmMap->slide;
  out[n++] = tmMap->savedX;
  out[n++] = tmMap->savedY;
  out[n++] = tmMap->field7c0;
  out[n++] = tmMap->field7c4;
  for (int32_t id = 0; id < 4; ++id) out[n++] = tmMap->artilleryButtons[id] ? tmMap->artilleryButtons[id]->armed : -7;
  for (int32_t id = 0; id < 18; ++id) {
    aObject* o = *objectSlot(tmMap, id);
    if (!o) {
      out[n++] = -7, out[n++] = -7;
    } else if (id < 12) {
      out[n++] = static_cast<aButton*>(o)->disabled, out[n++] = static_cast<aToolButton*>(o)->pushed;
    } else {
      out[n++] = static_cast<aButton*>(o)->disabled, out[n++] = 0;
    }
  }
  out[n++] = tmMap->inside;
  for (int32_t i = 0; i < 5; ++i) out[n++] = typeString[i] != nullptr;
  for (int32_t i = 0; i < 4; ++i) out[n++] = statusString[i] != nullptr;
  out[n++] = int32_t(uint32_t(reinterpret_cast<uintptr_t>(tmIface.tacMap)));
  out[n++] = tmMap->mapPort && tmMap->mapPort->frameValue ? tmMap->mapPort->frameValue->window->buffer != nullptr : -7;
  for (int32_t id = 0; id < kObjects; ++id) out[n++] = *objectSlot(tmMap, id) != nullptr;
  for (int32_t k = 0; k < kPorts; ++k) out[n++] = *portSlot(tmMap, k) != nullptr;
  out[n++] = tmMap->heapBlock7cc != nullptr;
  out[n++] = tmRadio.movie != nullptr;
  out[n++] = tmRadio.smack != nullptr;
  for (int32_t id = 27; id < 30; ++id) {
    aObject* o = *objectSlot(tmMap, id);
    out[n++] = o ? static_cast<aToolButton*>(o)->pushed : -7;
  }
  out[n++] = tmMap->dataDisplayMode;
  out[n++] = tmMap->field804;
  out[n++] = tmMap->videoWindow ? tmMap->videoWindow->star != nullptr : -7;
  out[n++] = tmMap->videoWindow ? int32_t(tmMap->videoWindow->blink) : -7;
  out[n++] = tmIface.order;
  out[n++] = tmIface.field18;
  out[n++] = tmMap->shown != nullptr;
  if (tmMap->videoWindow)
    std::memcpy(&out[n++], &tmMap->videoWindow->shownAt, 4);
  else
    out[n++] = -7;
  return n;
}

// The tables the destroy frees, filled with blocks (from the heap the exe's address 0 stands for: systemHeap).
PROBE void probe_tmap_strings(int32_t on) {
  for (char*& s : typeString) s = on ? static_cast<char*>(systemHeap->malloc(8)) : nullptr;
  for (char*& s : statusString) s = on ? static_cast<char*>(systemHeap->malloc(8)) : nullptr;
  tmMap->heapBlock7cc = on ? guiHeap->malloc(8) : nullptr;
}

PROBE int32_t probe_tmap_pilot_icon() { return tmBar.pressedId; }
PROBE int32_t probe_tmap_log(int32_t* out) {
  const int32_t n = int32_t(tmLog.size());
  std::memcpy(out, tmLog.data(), size_t(n) * 4);
  return n;
}

// The application's timers: count, then each one's object (the map 1, else 0), id, interval, event type, param,
// scenario-timed.
PROBE int32_t probe_tmap_timers(int32_t* out) {
  aTimerManager* m = application->timerManager;
  int32_t n = 0;
  out[n++] = m->count;
  for (int32_t i = 0; i < m->count; ++i) {
    aTimer* t = m->slot(i);
    out[n++] = t->object == tmMap ? 1 : 0;
    out[n++] = uint16_t(t->id);
    out[n++] = int32_t(t->interval);
    out[n++] = t->eventType;
    out[n++] = t->param;
    out[n++] = t->scenarioTimed;
  }
  return n;
}

PROBE void probe_tmap_clear_timers() { application->timerManager->RemoveTimers(tmMap); }

// fn 1 worldToTacMap(x, y, z bits, keep), 2 tacMapToWorld, 3 positionOnMap(x, y, z): out the vector's bits.
PROBE void probe_tmap_vector(int32_t fn, const int32_t* a, int32_t* out) {
  vector_3d v;
  std::memcpy(&v.x, &a[0], 4);
  std::memcpy(&v.y, &a[1], 4);
  std::memcpy(&v.z, &a[2], 4);
  if (fn == 1) tmMap->worldToTacMap(v, a[3]);
  if (fn == 2) tmMap->tacMapToWorld(v, a[3]);
  if (fn == 3) v = tmMap->positionOnMap(v);
  std::memcpy(&out[0], &v.x, 4);
  std::memcpy(&out[1], &v.y, 4);
  std::memcpy(&out[2], &v.z, 4);
}

// fn 4 scrollMap(a0, a1), 5 setScrollMapPosition(a0, a1), 6 centerOnObject (row a0, col a1), 7 toggleZoom,
// 8 GetVideoRect (out four ints), 9 activateArtillery(a0, a1), 10..13 TMCUp, TMCLeft, TMCDown, TMCRight (event type
// a0, wParam a1; object: the map), 14 TMCZoomIn, 15 TMCZoomOut, 16 HideMe(a0), 17 handleChatMessage, 18 destroy,
// 19 the destructor's fields (none), 20 resize, 21 enter, 22 leave.
PROBE void probe_tmap_call(int32_t fn, int32_t a0, int32_t a1, int32_t* out) {
  switch (fn) {
    case 4: tmMap->scrollMap(a0, a1); break;
    case 5: tmMap->setScrollMapPosition(a0, a1); break;
    case 6:
      tmPosition.row = a0, tmPosition.col = a1;
      tmObject.objPosition = &tmPosition;
      tmMap->centerOnObject(&tmObject);
      break;
    case 7: tmMap->toggleZoom(); break;
    case 8: {
      GuiRect r = tmMap->GetVideoRect();
      out[0] = r.left, out[1] = r.top, out[2] = r.right, out[3] = r.bottom;
      break;
    }
    case 9: tmMap->activateArtillery(a0, a1); break;
    case 10: case 11: case 12: case 13: {
      aEvent e;
      e.clear();
      e.type = a0;
      e.wParam = uint32_t(a1);
      void (*handlers[4])(aObject*, aEvent*) = {TMCUp, TMCLeft, TMCDown, TMCRight};
      handlers[fn - 10](tmMap, &e);
      break;
    }
    case 14: TMCZoomIn(); break;
    case 15: TMCZoomOut(); break;
    case 16: tmMap->HideMe(a0); break;
    case 17: {
      // as the original's handleNetworkMessage, stubbed (CHAT_HANDLE 0x00618700): no line drawn
      uint8_t message[16] = {};
      const ChatHooks saved = chatHooks;
      chatHooks.smutiProcess = nullptr;
      tmMap->handleChatMessage(uint32_t(a0), message);
      chatHooks = saved;
      break;
    }
    case 18: tmMap->destroy(); break;
    case 23: tmMap->videoWindow->SetStar(a0 ? tmStarPilot : nullptr); break;
    case 24: tmMap->SetDataDisplayMode(int8_t(a0), a1); break;
    case 25: tmMap->updateOrderPalette(); break;
    case 26: tmMap->dataDisplayMode = int8_t(a0); break;  // (the mode byte the test set)
    case 20: tmMap->resize(a0, a1); break;
    case 21: tmMap->enter(); break;
    case 22: tmMap->leave(); break;
    default: break;
  }
}

// The font the video rect reads (lineFont): its height, scale's bits and scaled flag, in; out [0..2] after.
PROBE void probe_tmap_font(int32_t height, int32_t scaleBits, int32_t scaled, int32_t* out) {
  if (height >= 0) {
    tmFont.height = uint8_t(height);
    std::memcpy(&tmFont.scale, &scaleBits, 4);
    tmFont.scaled = scaled;
    lineFont = &tmFont;
  } else {
    out[0] = tmFont.height;
    std::memcpy(&out[1], &tmFont.scale, 4);
    out[2] = tmFont.scaled;
  }
}

PROBE int32_t probe_tmap_samples(int32_t* out) {
  const int32_t n = int32_t(tmSamples.size());
  std::memcpy(out, tmSamples.data(), size_t(n) * 4);
  return n;
}

// The map Terrain::init made put back (Terrain::destroy deletes it), and the events' globals this probe set cleared.
PROBE void probe_tmap_release() {
  guiHeap = tmSharedHeap;
  tmSharedHeap = nullptr;
  delete tmHeap;
  tmHeap = nullptr;
  if (tmMapInit) Terrain::terrainTacticalMap = tmMapInit;
  tmMapInit = nullptr;
  events.theInterface = nullptr;
  events.MPlayer = nullptr;
  soundSystem = nullptr;
  ::eye = nullptr;
  tacticalMapHooks = TacticalMapHooks{};
}

// A map made by its constructor, over storage of 0xcc bytes: out[0..] what the constructor sets (0x7404d0): the
// fields listed in the test, as the bits of the pointers (non-null 1) and the words.
PROBE int32_t probe_tmap_ctor(int32_t* out) {
  if (!application) application = new aSystem;
  std::memset(tmMapStorage, 0xcc, sizeof tmMapStorage);
  auto* m = ::new (tmMapStorage) TmMap;
  int32_t n = 0;
  out[n++] = m->field558;
  for (aPort* p : {m->port55c, m->mapPort, m->port564, m->port568, m->port56c, m->port570}) out[n++] = p != nullptr;
  out[n++] = m->videoWindow != nullptr;
  out[n++] = m->object798 != nullptr;
  out[n++] = m->object79c != nullptr;
  for (aObject* o : m->palButtons) out[n++] = o != nullptr;
  for (aButton* o : m->scrollButtons) out[n++] = o != nullptr;
  out[n++] = m->zoomInButton != nullptr;
  out[n++] = m->zoomOutButton != nullptr;
  out[n++] = m->watcher7e8.object != nullptr;
  out[n++] = m->text != nullptr;
  out[n++] = m->object740 != nullptr;
  out[n++] = m->helpText != nullptr;
  out[n++] = m->object7ac != nullptr;
  out[n++] = m->object7b0 != nullptr;
  out[n++] = m->calling;
  out[n++] = m->inside;
  out[n++] = m->field80c;
  out[n++] = m->object7b4 != nullptr;
  out[n++] = m->object7b8 != nullptr;
  out[n++] = m->chatWindow != nullptr;
  out[n++] = m->field7f8;
  m->~TmMap();
  tmMap = nullptr;
  return n;
}

PROBE void probe_tmap_stop_clears(int32_t on) { tmStopClears = on != 0; }
PROBE void probe_tmap_arm(int32_t index, int32_t armed) {
  if (tmMap->artilleryButtons[index]) tmMap->artilleryButtons[index]->armed = armed;
}

// ---- MC1-206: the palette, artillery buttons and tab strip
namespace {
bool tmCameraOn = false;
alignas(16) uint8_t tmCameraStorage[16];
// An object the test puts under the cursor, in the main holder's panes or the screen: its virtuals log (ids 100..102).
struct TmPane : aObject {
  int32_t id = 0, gx = 0, gy = 0, inside = 0;
  void handleEvent(aEvent* event) override { record(0x54, id, event->type, event->key); }
  int32_t globalX() override { return gx; }
  int32_t globalY() override { return gy; }
  int32_t pointInside(int32_t x, int32_t y) override {
    record(0x48, id, x, y);
    return inside;
  }
  Camera* GetCamera() override {
    record(0x100, id);
    return tmCameraOn ? reinterpret_cast<Camera*>(tmCameraStorage) : nullptr;  // (never read: inverseProject is hooked)
  }
};
struct TmHolder : aMainWindow {
  aObject* active = nullptr;
  aObject* inactive = nullptr;
  aObject* GetActivePane() override { return active; }
  aObject* GetInactivePane() override { return inactive; }
};
struct TmScreen : aObject {
  aObject* answer = nullptr;
  aObject* findObject(int32_t x, int32_t y) override {
    record(0x44, 97, x, y);
    return answer;
  }
};
alignas(TmHolder) uint8_t tmHolderStorage[sizeof(TmHolder)];
alignas(TmScreen) uint8_t tmScreenStorage[sizeof(TmScreen)];
alignas(TmPane) uint8_t tmPaneStorage[3][sizeof(TmPane)];
TmHolder* tmHolder = nullptr;
TmScreen* tmScreen = nullptr;
TmPane* tmPanes[3] = {};
aObject* savedScreen = nullptr;
aMainWindow* savedHolder = nullptr;
Commander* tmCommander = nullptr;
alignas(Commander) uint8_t tmCommanderStorage[sizeof(Commander)];
aFont tmFonts[3];
std::vector<uint8_t> tmFontData;
// The canvas the artillery button draws on (a 32 by 12 port), its pane and window.
uint8_t tmButtonPixels[32 * 12];
WINDOW tmButtonWindow;
PANE tmButtonPane;
aPort tmButtonPort;

// Which object the test knows by id: 0..34 the map's children, 100..102 the panes, 99 the map.
aObject* byId(int32_t id) {
  if (id == 99) return tmMap;
  if (id >= 100) return tmPanes[id - 100];
  if (id == 96) return tmIface.mechBar;
  return *objectSlot(tmMap, id);
}
int32_t idOf(aObject* o) {
  if (o == nullptr) return -1;
  if (o == tmIface.mechBar) return 96;
  if (o == tmMap) return 99;
  for (int32_t i = 0; i < 3; ++i)
    if (o == tmPanes[i]) return 100 + i;
  for (int32_t i = 0; i < kObjects; ++i)
    if (*objectSlot(tmMap, i) == o) return i;
  if (o == tmIface.mechBar) return 96;
  return -2;
}
}  // namespace

// The stand-ins for the buttons' world (after probe_tmap_setup): the holder with its panes, the screen, the strikes left,
// the three fonts, the setDisplayType and strike seams, string 0x98's text, and the button's canvas. fontData in: the
// dot font's bytes out (so the original's fonts are the same); the fonts' colors are 0, 0x40, 0x80 plus the index.
PROBE int32_t probe_tmap_buttons_setup(uint8_t* fontData) {
  tmHolder = ::new (tmHolderStorage) TmHolder;
  tmScreen = ::new (tmScreenStorage) TmScreen;
  for (int32_t i = 0; i < 3; ++i) {
    tmPanes[i] = ::new (tmPaneStorage[i]) TmPane;
    tmPanes[i]->id = 100 + i;
  }
  tmHolder->active = tmPanes[0];
  tmHolder->inactive = tmPanes[1];
  if (savedHolder == nullptr) savedHolder = mainHolder;
  mainHolder = tmHolder;
  if (savedScreen == nullptr) savedScreen = events.screenWindow;
  events.screenWindow = tmScreen;
  tmCommander = ::new (tmCommanderStorage) Commander;
  HomeCommander = tmCommander;
  if (tmFontData.empty()) tmFontData = dotFontData();
  std::memcpy(fontData, tmFontData.data(), tmFontData.size());
  for (int32_t k = 0; k < 3; ++k) {
    tmFonts[k].data = tmFontData.data();
    for (int32_t i = 0; i < 256; ++i) tmFonts[k].colors[i] = uint8_t(k * 0x40 + i);
  }
  guiFonts.greyFont = &tmFonts[0];
  guiFonts.whiteFont = &tmFonts[1];
  guiFonts.blueFont = &tmFonts[2];
  tacticalMapHooks.setDisplayType = [](TacticalMap*, int32_t type) { record(0x744e10, 99, type); };
  interfaceHooks.strikeCalled = [](int32_t type, vector_3d* where, GameObject*, int32_t commanderStrike, int32_t clanStrike,
                                   float time) {
    int32_t x, y, z, t;
    std::memcpy(&x, &where->x, 4), std::memcpy(&y, &where->y, 4), std::memcpy(&z, &where->z, 4), std::memcpy(&t, &time, 4);
    record(0x6d2990, 98, type, commanderStrike), record(0x6d2991, 98, clanStrike, t), record(0x6d2992, 98, x, y);
    record(0x6d2993, 98, z, 0);
  };
  if (const char* exe = std::getenv("MCG_EXE")) loadStringResources(exe);
  tmButtonWindow = WINDOW{};
  tmButtonWindow.buffer = tmButtonPixels;
  tmButtonWindow.x_max = 31, tmButtonWindow.y_max = 11;
  tmButtonPane = PANE{&tmButtonWindow, 0, 0, 31, 11};
  tmButtonPort.frameValue = &tmButtonPane;
  return int32_t(tmFontData.size());
}

// String 0x98 as the port reads it (cLoadString), for the original's stand-in to give.
PROBE void probe_tmap_string(char* out) {
  cLoadString(thisInstance, 0x98, out, 0xfe);
}

PROBE void probe_tmap_buttons_release() {
  if (savedHolder) mainHolder = savedHolder;
  savedHolder = nullptr;
  if (savedScreen) events.screenWindow = savedScreen;
  savedScreen = nullptr;
  HomeCommander = nullptr;
  interfaceHooks = InterfaceHooks{};
  tmButtonPort.frameValue = nullptr;
}

// The world of one round: the screen's answer (an id; -1 none), the active and inactive panes (ids; -1 none), each pane's
// globalX, globalY and pointInside answer, the strikes left (small, large, sensor, drones), the canvas bytes.
PROBE void probe_tmap_buttons_world(int32_t screen, int32_t active, int32_t inactive, const int32_t* paneWords,
                                    const int32_t* strikes, const uint8_t* canvas) {
  tmScreen->answer = screen >= 0 ? byId(screen) : nullptr;
  tmHolder->active = active >= 0 ? byId(active) : nullptr;
  tmHolder->inactive = inactive >= 0 ? byId(inactive) : nullptr;
  for (int32_t i = 0; i < 3; ++i)
    tmPanes[i]->gx = paneWords[3 * i], tmPanes[i]->gy = paneWords[3 * i + 1], tmPanes[i]->inside = paneWords[3 * i + 2];
  tmCommander->numSmallStrikes = strikes[0], tmCommander->numLargeStrikes = strikes[1];
  tmCommander->numSensorStrikes = strikes[2], tmCommander->numCameraDrones = strikes[3];
  std::memcpy(tmButtonPixels, canvas, sizeof tmButtonPixels);
}

// An object's showing word (id 99 the map).
PROBE void probe_tmap_showing(int32_t id, int32_t v) { byId(id)->showing = v; }

// The application's grab (an id; -1 none), its +0xae0 and cursor type.
PROBE void probe_tmap_app(int32_t grabbed, int32_t ae0, int32_t cursor) {
  application->grabbedObjectValue = grabbed >= 0 ? byId(grabbed) : nullptr;
  application->fieldae0 = ae0;
  application->cursorType = cursor;
  application->currentObjectValue = nullptr;
}
PROBE void probe_tmap_app_current(int32_t id) { application->currentObjectValue = id >= 0 ? byId(id) : nullptr; }
PROBE void probe_tmap_app_out(int32_t* out) {
  out[0] = idOf(application->grabbedObject());
  out[1] = application->fieldae0;
  out[2] = application->cursorType;
}

// An artillery button's words: kind (+0x4c8), disabled, armed, grabbed, and its help text.
PROBE void probe_tmap_art_set(int32_t id, int32_t kind, int32_t disabled, int32_t grabbed, const char* text) {
  auto* a = static_cast<ArtilleryButton*>(byId(id));
  a->pushed = kind, a->disabled = disabled, a->grabbed = grabbed;
  std::strncpy(a->text(), text, 0x33);
  a->text()[0x33] = 0;
}
PROBE void probe_tmap_art_out(int32_t id, int32_t* out) {
  auto* a = static_cast<ArtilleryButton*>(byId(id));
  out[0] = a->pushed, out[1] = a->disabled, out[2] = a->armed, out[3] = a->grabbed;
}
PROBE void probe_tmap_pal_text(int32_t id, int32_t order, const char* text) {
  auto* b = static_cast<ToolPalButton*>(byId(id));
  b->order = order;
  std::strncpy(b->name, text, sizeof b->name - 1);
}
// The map's help line words after a call: nonzero helpText (0 none, 1 the button's text, 2 callingText), field7f8,
// calling, the text it holds.
PROBE void probe_tmap_help_out(int32_t id, int32_t* out, char* text) {
  const char* h = tmMap->helpText;
  out[0] = h == nullptr ? 0 : h == callingText ? 2 : 1;
  out[1] = tmMap->field7f8, out[2] = tmMap->calling;
  if (h) std::strncpy(text, h, 0x3f), text[0x3f] = 0;
  else text[0] = 0;
  (void)id;
}
PROBE void probe_tmap_help_set(int32_t calling, int32_t f7f8, int32_t help) {
  std::memset(callingText, 0, sizeof callingText);
  tmMap->calling = calling, tmMap->field7f8 = f7f8, tmMap->helpText = help ? callingText : nullptr;
}

// ArtilleryButton::draw on the canvas (its pane), and the canvas out.
PROBE void probe_tmap_art_draw(int32_t id) {
  auto* a = static_cast<ArtilleryButton*>(byId(id));
  a->portValue = &tmButtonPort;
  a->ArtilleryButton::draw();
}
PROBE void probe_tmap_canvas_out(uint8_t* out) { std::memcpy(out, tmButtonPixels, sizeof tmButtonPixels); }

// The calls (a, b, c: the event's type, key, x; y in d), one per function; the object is an id.
PROBE void probe_tmap_btn_call(int32_t fn, int32_t id, int32_t type, int32_t key, int32_t x, int32_t y) {
  aEvent e;
  e.clear();
  e.type = type;
  e.key = uint8_t(key);
  e.x = x, e.y = y;
  aObject* o = id >= 0 ? byId(id) : nullptr;
  switch (fn) {
    case 0: TogglePalette(); break;
    case 1: BlinkerHandleEvent(o, &e); break;
    case 2: ArmorFrontButton(); break;
    case 3: PayloadButton(); break;
    case 4: RearButton(); break;
    case 5: MapSwitch(); break;
    case 6: SalvageSwitch(); break;
    case 7: InfoSwitch(); break;
    case 8: MissionSwitch(); break;
    case 9: ToolPaletteButtonEvent(o, &e); break;
    case 10: TabStripEvent(o, &e); break;
    case 11: TabTopEvent(o, &e); break;
    case 12: TabBottomEvent(o, &e); break;
    case 13: static_cast<ToolPalButton*>(o)->ToolPalButton::enter(); break;
    case 14: static_cast<ToolPalButton*>(o)->ToolPalButton::leave(); break;
    case 15: static_cast<ArtilleryButton*>(o)->ArtilleryButton::enter(); break;
    case 16: static_cast<ArtilleryButton*>(o)->ArtilleryButton::leave(); break;
    case 17: static_cast<ArtilleryButton*>(o)->ArtilleryButton::handleEvent(&e); break;
    default: break;
  }
}

PROBE int32_t probe_tmap_pushed(int32_t id) { return static_cast<aToolButton*>(byId(id))->pushed; }
PROBE void probe_tmap_maprect(int32_t l, int32_t t, int32_t r, int32_t b) { tmMap->mapRect = GuiRect{l, t, r, b}; }
PROBE void probe_tmap_holder(int32_t on) { mainHolder = on ? tmHolder : nullptr; }
// The panes' camera (a block nothing reads): on, Camera::inverseProject is stood in for, logging the screen point and
// answering a point of its own (x * 2 + 1, y * 2 - 3, 7); MC1-412.
PROBE void probe_tmap_camera(int32_t on) {
  tmCameraOn = on != 0;
  cameraHooks.inverseProject = on ? +[](Camera*, vector_2d& screen, vector_3d& world) -> uint32_t {
    int32_t a, b;
    std::memcpy(&a, &screen.x, 4);
    std::memcpy(&b, &screen.y, 4);
    record(0x101, 0, a, b);
    world.x = screen.x * 2.0f + 1.0f;
    world.y = screen.y * 2.0f - 3.0f;
    world.z = 7.0f;
    return 1;
  } : nullptr;
}
PROBE void probe_tmap_type(int32_t v) { tmMap->field7c4 = v; }
