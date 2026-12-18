#include "Terrain/terrain.h"
#include "frontend/sdl/app.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <chrono>
#include <typeinfo>
#include <vector>

#include "HonorB.h"
#include "Lib/win32file.h"
#include "Lib/writefolder.h"
#include "build_info.h"
#include "frontend/sdl/audio_sdl.h"
#include "frontend/sdl/display_sdl.h"
#include "frontend/sdl/kit_menu.h"
#include "frontend/sdl/net_enet.h"
#include "LinkUp/dpobject.h"
#include "LinkUp/sessionmanager.h"
#include "gui/asystem.h"
#include "fixes/fixes.h"
#include "upgrades/cursor/cursor.h"
#include "upgrades/filter/filter.h"
#include "upgrades/fullcolor/fullcolor.h"
#include "upgrades/sharp/sharp.h"
#include "upgrades/screen/screen.h"
#include "Lib/Heap.h"
#include "sprite/sprtmgr.h"
#include "Sound/soundsys.h"
#include "upgrades/widescreen/widescreen.h"
#include "gui/debugstart.h"
#include "Engine/Writegif.h"
#include "gui/display.h"
#include "gui/events.h"
#include "main.h"
#include "network/multplyr.h"
#include "Camera/viewwin.h"
#include "crt/strcmpi.h"
#include "gui/winput.h"
#include "gui/atextbox.h"
#include "logistics/loggen.h"
#include "logistics/logbri.h"
#include "logistics/logpur.h"
#include "iface/iface.h"
#include "iface/parser.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "Object/mover.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Object/contact.h"
#include "Object/debris.h"
#include "Object/explode.h"
#include "Object/light.h"
#include "Object/smoke.h"
#include "Object/objque.h"
#include "Object/warrior.h"
#include "crt/rand.h"
#include "gui/mouse.h"

namespace sdlfe {

namespace {
// FIX (A): docs/fixes.md (AppOptions::frames): the real start's end after --frames frames, for the tests.
int32_t framesToRun = 0;
std::function<void(int)> frameHook;  // MC1-322: docs/setup-menu.md
int32_t framesRun = 0;
bool stateLines = false;  // MC1-415: docs/testing.md
int32_t slowFrames = 0;   // MC1-415: docs/testing.md
int32_t shotFrame = 0, shotEvery = 0;  // FIX (A): docs/fixes.md (AppOptions::mission): screenshots of a real start
std::string startMission;
aCallback* frameLimit = nullptr;

// FIX (A): docs/fixes.md (AppOptions::script): the commands of --script, run at their step.
struct ScriptStep {
  int32_t frame;
  std::string command;
  int32_t a, b, c, d;
  std::string what;
};
std::vector<ScriptStep> script;
int32_t scriptHeld = 0;
int64_t startSeed = -1;
int32_t outputShots = 0;
int32_t scriptWaited = 0;
int32_t scriptReport[4] = {-1, -1, -1, -1};
std::string lastChatLine;  // MC1-350: the last line either chat window drew, its color codes taken out
bool chatOpens = false;

void noteChatLine(const char* line) {
  lastChatLine.clear();
  for (const char* c = line; *c != 0; ++c) {
    if (c[0] == '%' && c[1] == 'f' && c[2] == 'c') {
      c += 3;
      while (c[0] >= '0' && c[0] <= '9') ++c;
      --c;
    } else {
      lastChatLine += *c;
    }
  }
}

// FIX (A): docs/testing.md (the script's wait): ours, not the original's; a wait's states: the mission's flow
// (Mission +0x00), logistics' screen (screenState), and the session manager's sessions (+0x14) and players (+0x24).
int32_t scriptState(const std::string& what) {
  if (what == "mission") return events.mission != nullptr ? events.mission->state : -1;
  if (what == "screen") return logFields.screenState;
  if (what == "players" || what == "games") {
    auto* mp = static_cast<MultiPlayer*>(events.MPlayer);
    auto* manager = mp != nullptr ? static_cast<SessionManager*>(mp->sessionManager) : nullptr;
    if (manager == nullptr) return 0;
    return what == "players" ? manager->players.Size() : manager->sessions.Size();
  }
  return -1;
}

void reportScriptStates(int32_t frame) {
  const int32_t now[4] = {scriptState("mission"), scriptState("screen"), scriptState("games"), scriptState("players")};
  if (std::memcmp(now, scriptReport, sizeof now) == 0) return;
  std::memcpy(scriptReport, now, sizeof now);
  std::fprintf(stderr, "mcg script: step %d (frame %d): mission %d, screen %d, games %d, players %d\n",
               frame - scriptHeld, frame, now[0], now[1], now[2], now[3]);
}

// FIX (A): docs/testing.md (the script's wait): 'STEP wait WHAT N' holds the script's steps until the state WHAT is N,
// up to 3600 frames; past that the run quits with the line "mcg script: wait timed out".
bool scriptWaiting(int32_t step) {
  for (const ScriptStep& s : script) {
    if (s.command != "wait" || s.frame != step || scriptState(s.what) == s.a) continue;
    if (++scriptWaited > 3600) {
      std::fprintf(stderr, "mcg script: wait timed out at step %d: %s is %d, not %d\n", step, s.what.c_str(),
                   scriptState(s.what), s.a);
      ::display.postQuit();
    }
    return true;
  }
  scriptWaited = 0;
  return false;
}

// MC1-345: the rectangle of the screen and of each object under it, in screen coordinates (the script's `rects`).
void dumpRects(aObject* object, int32_t depth) {
  if (object == nullptr) return;
  std::fprintf(stderr, "rect %*s%s %d %d %d %d\n", depth * 2, "", typeid(*object).name(), int(object->globalX()), int(object->globalY()),
               int(object->width()), int(object->height()));
  for (int32_t i = 0; i < object->numberOfChildren(); ++i) dumpRects(object->childList[i], depth + 1);
}

// MC1-312, MC1-415: docs/testing.md (world, states)
uint64_t objectsHash(bool print, int32_t* count) {
  uint64_t hash = 1469598103934665603ull;
  const auto mix = [&](const void* p, size_t n) {
    for (size_t i = 0; i < n; i++) hash = (hash ^ static_cast<const uint8_t*>(p)[i]) * 1099511628211ull;
  };
  int32_t objects = 0;
  for (ObjectQueueNode* list = objectList != nullptr ? objectList->head : nullptr; list != nullptr; list = list->next)
    for (BaseObject* at = list->head; at != nullptr; at = at->queueNext) {
      auto* o = dynamic_cast<GameObject*>(at);
      if (o == nullptr || dynamic_cast<Smoke*>(at) || dynamic_cast<Debris*>(at) || dynamic_cast<Light*>(at) ||
          dynamic_cast<Explosion*>(at))
        continue;
      ++objects;
      const vector_3d p = o->getPosition();
      const float damage = o->getDamage();
      mix(&o->partId, sizeof o->partId), mix(&p, sizeof p), mix(&o->status, sizeof o->status), mix(&damage, sizeof damage);
      if (auto* m = dynamic_cast<Mover*>(o)) {
        const int32_t order = m->pilot != nullptr ? m->pilot->curTacOrder.code : -1;
        mix(&order, sizeof order);
        const int32_t seen = m->sensor != nullptr ? m->sensor->numContacts : -1;
        const int32_t found = m->sensor != nullptr ? m->sensor->totalContacts : -1;
        mix(&seen, sizeof seen), mix(&found, sizeof found);
        if (seen > 0) mix(m->sensor->contacts, size_t(seen) * sizeof m->sensor->contacts[0]);
        if (print)
          std::fprintf(stderr, "  mover %d class %d at %.3f %.3f %.3f status %d damage %.3f order %d contacts %d found %d\n",
                       int(o->partId), int(o->objectClass), double(p.x), double(p.y), double(p.z), int(o->status),
                       double(damage), int(order), int(seen), int(found));
      }
    }
  *count = objects;
  return hash;
}

void runScript(int32_t frame) {
  reportScriptStates(frame);
  if (scriptWaiting(frame - scriptHeld)) {
    ++scriptHeld;
    return;
  }
  frame -= scriptHeld;
  for (const ScriptStep& s : script) {
    if (s.command == "click" && s.frame == frame) {
      winput::mouseMove(s.a, s.b);
    } else if (s.command == "click" && s.frame + 2 == frame) {
      winput::mouseButton(MouseButton::left, true, 1);
    } else if (s.command == "click" && s.frame + 4 == frame) {
      winput::mouseButton(MouseButton::left, false, 1);
    } else if (s.command == "rclick" && s.frame == frame) {
      winput::mouseMove(s.a, s.b);
    } else if (s.command == "rclick" && s.frame + 2 == frame) {
      winput::mouseButton(MouseButton::right, true, 1);
    } else if (s.command == "rclick" && s.frame + 4 == frame) {
      winput::mouseButton(MouseButton::right, false, 1);
    } else if (s.command == "key" && s.frame == frame) {
      winput::key(uint8_t(s.a), uint8_t(s.b), false, true);
    } else if (s.command == "key" && s.frame + 2 == frame) {
      winput::key(uint8_t(s.a), uint8_t(s.b), false, false);
    } else if (s.command == "chat" && s.frame == frame) {  // MC1-350: docs/testing.md
      chatOpens = application->textObject() == nullptr;
      if (chatOpens) winput::key(0x0d, 0x1c, false, true);
    } else if (s.command == "chat" && s.frame + 2 == frame) {
      if (chatOpens) winput::key(0x0d, 0x1c, false, false);
    } else if (s.command == "chat" && s.frame + 4 == frame) {
      winput::text(s.what.c_str());
    } else if (s.command == "chat" && s.frame + 6 == frame) {
      winput::key(0x0d, 0x1c, false, true);
    } else if (s.command == "chat" && s.frame + 8 == frame) {
      winput::key(0x0d, 0x1c, false, false);
    } else if (s.command == "drag" && s.frame == frame) {
      winput::mouseMove(s.a, s.b);
    } else if (s.command == "drag" && s.frame + 2 == frame) {
      winput::mouseButton(MouseButton::left, true, 1);
    } else if (s.command == "drag" && (s.frame + 4 == frame || s.frame + 6 == frame)) {
      winput::mouseMove(s.c, s.d);
    } else if (s.command == "drag" && s.frame + 8 == frame) {
      winput::mouseButton(MouseButton::left, false, 1);
    } else if (s.frame != frame) {
      continue;
    } else if (s.command == "shot") {
      shell.takeScreenShot = 1;
      if (upgrades::widescreen::enabled()) {  // UPGRADE (widescreen): docs/widescreen.md
        char name[16];
        std::snprintf(name, sizeof name, "out%04d.bmp", ++outputShots);
        requestOutputShot(inWriteFolder(name));
      }
    } else if (s.command == "win") {
      events.scenarioResult = uint32_t(s.a);
    } else if (s.command == "state") {
      std::fprintf(stderr, "state %d: turn %d time %.2f actual %.2f paused %d result %u movers %d lmb %d rmb %d mouse %d %d\n",
                   frame, events.turn, double(events.scenarioTime), double(events.actualTime), events.gamePaused,
                   events.scenarioResult, Mover::numMovers, events.leftMouseButtonDown, events.rightMouseButtonDown,
                   int(::mouse.AG_mouseX.load()), int(::mouse.AG_mouseY.load()));
      if (events.theInterface != nullptr) {
        InterfaceObject* const in = events.theInterface;
        std::fprintf(stderr, "  selected %d lances %d\n", int(in->numSelected), int(in->numSelectedLances));
        for (int i = 0; objectList != nullptr && i < in->numSelected && i < 12; i++)
          if (auto* o = static_cast<GameObject*>(objectList->findObjectFromPart(in->selected[i]))) {
            const vector_3d p = o->getPosition();
            std::fprintf(stderr, "  part %d at %.1f %.1f %.1f\n", int(in->selected[i]), double(p.x), double(p.y), double(p.z));
          }
      }
    } else if ((s.command == "move" || s.command == "attack") && events.theInterface != nullptr && events.theInterface->parser != nullptr) {
      // MC1-350 / MC1-299: docs/testing.md: the order a click on the ground (case 7) or on an enemy (case 1) sends, for one unit
      InterfaceObject* const in = events.theInterface;
      auto* const unit = static_cast<GameObject*>(objectList != nullptr ? objectList->findObjectFromPart(s.a) : nullptr);
      auto* const target = s.command == "attack" && objectList != nullptr ? static_cast<GameObject*>(objectList->findObjectFromPart(s.b)) : nullptr;
      if (unit != nullptr && (s.command == "move" || target != nullptr)) {
        in->ClearMechSelection();
        in->DeselectEnemy();
        in->parser->ClearSubjects();
        in->SelectMech(unit->partId);
        in->parser->AddSubject(unit->partId, 0);
        TacticalOrder o;
        LocationNode node;
        if (s.command == "move") {
          node.pos = vector_3d{float(s.b), float(s.c), 0.0f};
          node.runFlag = 0;
          node.nextNode = nullptr;
          o.init(0, 2, 0);
          o.initWayPath(&node);
          o.fieldec = 0;
          o.fieldd8 = 0;
        } else {
          o.init(0, 0x10, 0);
          o.target = target;
          o.fieldf8 = 1;
          o.attackKind = 0;
          o.attackRange = -4;
          o.field108 = 1;
          o.fieldec = 0;
          o.fieldd8 = 0;
        }
        in->parser->SendTacOrder(o, 1);
      }
    } else if (s.command == "damage") {  // MC1-299: docs/testing.md
      for (ObjectQueueNode* list = objectList != nullptr ? objectList->head : nullptr; list != nullptr; list = list->next)
        for (BaseObject* at = list->head; at != nullptr; at = at->queueNext)
          if (auto* m = dynamic_cast<Mover*>(at)) {
            float armorLost = 0, structureLost = 0;
            const auto* armors = static_cast<const MoverArmorLocation*>(m->armor);
            for (int32_t i = 0; armors != nullptr && i < int8_t(m->numArmorLocations); ++i) armorLost += float(armors[i].max) - armors[i].cur;
            for (int32_t i = 0; i < m->numBodyLocations; ++i) structureLost += float(m->body[i].maxStructure) - m->body[i].curStructure;
            std::fprintf(stderr, "damage %d: part %d armor lost %.1f structure lost %.1f status %d\n", frame, int(m->partId),
                         double(armorLost), double(structureLost), int(m->status));
          }
      std::fprintf(stderr, "damage %d: result %u\n", frame, unsigned(events.scenarioResult));
    } else if (s.command == "lobbygame") {  // MC1-350: docs/testing.md
      isMPlayerGame = 1;
    } else if (s.command == "chatlog") {  // MC1-350: docs/testing.md
      std::fprintf(stderr, "chatlog %d: %s\n", frame, lastChatLine.c_str());
    } else if (s.command == "rects") {  // MC1-345: docs/testing.md
      dumpRects(logFields.currentScreen, 0);
    } else if (s.command == "steady") {  // MC1-312: docs/testing.md
      scenarioHooks.timeGetTime = [] { return uint32_t(events.turn) * 100u / 3u; };
      ::display.tickCount = [] { return uint32_t(framesRun) * 100u / 3u; };
    } else if (s.command == "lockstep") {  // MC1-415: docs/testing.md
      static uint64_t base = 0, calls = 0;
      base = ::display.counter() - uint64_t(framesRun) * (::display.frequency() / 30);
      ::display.counter = [] { return base + uint64_t(framesRun) * (::display.frequency() / 30) + ++calls; };
    } else if (s.command == "seed") {  // MC1-312: docs/testing.md
      crt_srand(uint32_t(s.a));
    } else if (s.command == "states") {  // MC1-415: docs/testing.md
      stateLines = true;
    } else if (s.command == "slow") {  // MC1-415: docs/testing.md
      slowFrames = s.a;
    } else if (s.command == "world") {  // MC1-312: docs/testing.md
      int32_t objects = 0;
      const uint64_t hash = objectsHash(true, &objects);
      if (Camera* eye = cameraList != nullptr ? cameraList->findCameraFromIDNumber(1) : nullptr)
        std::fprintf(stderr, "  camera at %.3f %.3f %.3f\n", double(eye->position.x), double(eye->position.y),
                     double(eye->position.z));
      std::fprintf(stderr, "world %d: turn %d rand %u objects %d hash %016llx\n", frame, events.turn,
                   unsigned(crt::randSeed()), int(objects), static_cast<unsigned long long>(hash));
      const upgrades::sharp::Counts& sharp = upgrades::sharp::counts();  // MC1-415: docs/testing.md
      std::fprintf(stderr, "sharp %d: hooks %d %d replays %d squares %d sprites %d enlarged %d ms %.2f %.2f\n", frame,
                   cameraHooks.afterList != nullptr, shapeReadHook != nullptr, sharp.replays, sharp.squares,
                   sharp.sprites, sharp.enlarged, sharp.replays ? sharp.replayMs / sharp.replays : 0.0,
                   sharp.shows ? sharp.showMs / sharp.shows : 0.0);
    } else if (s.command == "quit") {
      ::display.postQuit();
    }
  }
}

// MC1-415: docs/testing.md (states)
void printState() {
  int32_t objects = 0;
  const uint64_t hash = objectsHash(false, &objects);
  char head[160];
  std::snprintf(head, sizeof head, "state %d: turn %d rand %u objects %d hash %016llx sounds %u heaps", framesRun,
                events.turn, unsigned(crt::randSeed()), int(objects), static_cast<unsigned long long>(hash),
                unsigned(SoundSystem::samplesAsked));
  std::string line = head;
  std::vector<uint8_t> kept;
  for (HeapManager* h : HeapManager::all()) {
    const uint8_t* p = h->getHeapPtr();
    const size_t n = p ? h->committedSize : 0;
    kept.assign(p, p + n);
    for (size_t i = 0; i + 8 <= n; i += 8) {
      uint64_t word;
      std::memcpy(&word, p + i, 8);
      if (word >= (1ull << 32) && word < (1ull << 47)) std::memset(kept.data() + i, 0, 8);
    }
    uint64_t one = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i) one = (one ^ kept[i]) * 1099511628211ull;
    char text[16];
    std::snprintf(text, sizeof text, " %08x", unsigned(one ^ one >> 32));
    line += text;
  }
  std::fprintf(stderr, "%s\n", line.c_str());
}

void countFrame() {
  ++framesRun;
  if (stateLines) printState();
  if (slowFrames > 0) std::this_thread::sleep_for(std::chrono::milliseconds(slowFrames));  // MC1-415: docs/testing.md
  if (!script.empty()) runScript(framesRun);
  if (frameHook) frameHook(framesRun);
  if ((shotFrame != 0 && framesRun == shotFrame) || (shotEvery != 0 && framesRun % shotEvery == 0))
    shell.takeScreenShot = 1;
  if (framesToRun > 0 && framesRun >= framesToRun) ::display.postQuit();
}

// MC1-303: docs/testing.md (skipmovies)
bool (*moviePeek)(DisplayMessage*) = nullptr;
const void* movieEscaped = nullptr;
bool peekPastMovies(DisplayMessage* m) {
  const void* const movie = application->smackerMovie != nullptr ? static_cast<const void*>(application->smackerMovie)
                                                                  : static_cast<const void*>(application->smackerWindow);
  if (movie != nullptr && movie != movieEscaped) {
    movieEscaped = movie;
    winput::key(0x1b, 0, false, true);
    winput::key(0x1b, 0, false, false);
  }
  return moviePeek(m);
}

// UPGRADE (widescreen): docs/widescreen.md
bool panelScreen(const aObject* screen) {
  return screen != nullptr && (screen == static_cast<const aObject*>(logFields.briefingScreen) ||
                               screen == static_cast<const aObject*>(logFields.purchaseScreen) ||
                               screen == static_cast<const aObject*>(logFields.labScreen) || screen == logFields.sessionScreen);
}

// UPGRADE (widescreen): docs/widescreen-screens.md (MC1-339): the nine menu screens (main menu, preferences, load, save, the
// multiplayer and network menus, the ready room).
bool menuScreen(const aObject* screen) {
  if (screen == nullptr) return false;
  for (const aObject* menu : {logFields.mainScreen, logFields.splashA, logFields.splashB, logFields.fileScreenA, logFields.fileScreenB,
                              logFields.fileScreenC, logFields.screen4bc, logFields.screen4c4, logFields.screen4d0})
    if (screen == menu) return true;
  return false;
}

// UPGRADE (widescreen): docs/widescreen.md (MC1-425): what UpdateDisplay last drew (its screen's kind, or a scenario's load);
// until it has drawn, the current screen.
struct DrawnScreen {
  bool once = false, panel = false, menu = false, loading = false;
};
DrawnScreen drawn;
void noteScreenDrawn(bool loading) {
  drawn = {true, panelScreen(logFields.currentScreen), menuScreen(logFields.currentScreen), loading};
}

bool widePanelScreen() { return drawn.once ? drawn.panel : panelScreen(logFields.currentScreen); }

bool menuPaintingScreen() {
  if (application == nullptr || application->smackerMovie != nullptr || application->smackerWindow != nullptr) return false;
  return drawn.once ? drawn.menu : menuScreen(logFields.currentScreen);
}

// UPGRADE (widescreen): docs/widescreen.md
bool wideMissionView() {
  return events.mission == nullptr || (events.mission->state == 7 && events.scenario != nullptr) || drawn.loading;  // MC1-425: a load's noise
}

// UPGRADE (widescreen): docs/widescreen.md
bool wideMovieView(upgrades::widescreen::Shown* movie) {
  aSmackerWindow* const w = application != nullptr ? application->smackerWindow : nullptr;
  if (w == nullptr || w->smack == nullptr || w->frame() == nullptr) return false;
  *movie = {w->frame()->x0, w->frame()->y0, w->width(), w->height()};
  return true;
}

// UPGRADE (widescreen): docs/widescreen-missions.md
void wideTerrainSizes(int32_t* vertices, uint32_t* tileHeap) {
  const int32_t w = shell.displayWidth, h = shell.displayHeight;
  if (upgrades::widescreen::settings().rows <= 480 || h <= 480) return;
  const double scale = std::max(double(w) / 854.0, double(h) / 480.0);
  *vertices = std::max(*vertices, int32_t(std::ceil(*vertices * scale)) & ~1);
  *tileHeap = uint32_t(double(*tileHeap) * std::max(1.0, double(w) * h / (854.0 * 480.0)));
}

// UPGRADE (widescreen): docs/widescreen.md
void wideSystemInit() {
  systemInit();
  upgrades::widescreen::frameSize(upgrades::widescreen::settings(), &shell.displayWidth, &shell.displayHeight);
  // UPGRADE (widescreen): docs/widescreen-missions.md
  const int64_t more = int64_t(shell.displayWidth) * shell.displayHeight - 640 * 480;
  if (upgrades::widescreen::settings().rows > 480 && more > 0) guiHeapSize += uint32_t(more * 3);
}

// FIX (A): docs/fixes.md (AppOptions::mission): the game's own segment start (-mission N: init reads missionName's
// GameSegmentN, state 0xb) with the scenario chosen by name as logistics' launch does (0x6dcd88: Mission +0x20 is
// the index into the scenarios +0x24, StartScenario(scenarios[index])).
int32_t userInitLimited() {
  if (!startMission.empty() && shell.globalGameSegment == 0) shell.globalGameSegment = 1;
  const int32_t result = userInit();
  if (result == 0 && !startMission.empty()) {
    Mission* m = events.mission;
    int32_t index = -1;
    for (uint32_t k = 0; m != nullptr && m->scenarios != nullptr && k < m->numScenarios; ++k)
      if (crt_strcmpi(m->scenarios[k], startMission.c_str()) == 0) index = int32_t(k);
    if (index < 0) {
      SDL_Log("mcg: no mission %s in %s", startMission.c_str(), missionName);
      return -1;
    }
    m->scenarioId = index;
    if (upgrades::widescreen::enabled())  // UPGRADE (widescreen): docs/widescreen.md
      winput::mouseMove(shell.displayWidth / 2, shell.displayHeight / 2);
    else
      winput::mouseMove(320, 240);  // FIX (A): docs/fixes.md (AppOptions::mission): the cursor starts in the screen's middle, not its corner (ScrollScreen scrolls the view away from a cursor outside the scroll rectangle)
  }
  if (result == 0 && (framesToRun > 0 || shotFrame != 0 || shotEvery != 0 || !script.empty())) {
    framesRun = 0;
    stateLines = false;
    slowFrames = 0;
    frameLimit = new aCallback;
    frameLimit->setExec(countFrame);
    application->addCallback(frameLimit);
  }
  return result;
}

void userDestroyLimited() {
  if (frameLimit != nullptr) {
    application->removeCallback(frameLimit);
    freeCallback(frameLimit);
    frameLimit = nullptr;
  }
  userDestroy();
}

// FIX (A): docs/fixes.md (CrashHooks): the report's machine details from SDL.
std::string executablePath;
const char* sdlExePath() { return executablePath.c_str(); }
const char* sdlOperatingSystem() { return SDL_GetPlatform(); }
void sdlMemoryStatus(CrashMemory* memory) {
  const uint64_t bytes = uint64_t(SDL_GetSystemRAM()) * 0x100000;
  memory->totalPhys = uint32_t(bytes > 0x7fffffff ? 0x7fffffff : bytes);
}

// FIX (A): docs/fixes.md (LogNetHooks): DoExitToZone1's MessageBoxA and ConnectScreen's memory test from SDL.
void sdlMessageBox(const char* text, const char* title) {
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, nullptr);
}
uint32_t sdlTotalPhysical() {
  const uint64_t bytes = uint64_t(SDL_GetSystemRAM()) * 0x100000;
  return uint32_t(bytes > 0xffffffffu ? 0xffffffffu : bytes);
}
}  // namespace

int netTestPort = 0;  // FIX (A): docs/fixes.md (AppOptions::netPort)

void useNetDirectPlay(int port) {
  netTestPort = port;
  sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* {
    return new DirectPlay3([](bool hosting) {
      sdlfe::NetOptions o;
      if (hosting) o.port = netTestPort != 0 ? uint16_t(netTestPort) : sdlfe::kDefaultPort;
      if (netTestPort != 0) o.discovery_port = netTestPort + 1;
      auto* transport = new sdlfe::EnetTransport(o);
      if (netTestPort != 0) transport->search_port = uint16_t(netTestPort + 1);
      return std::unique_ptr<net::Transport>(transport);
    });
  };
}

int run_app(const AppOptions& options) {
  // FIX (A): docs/fixes.md (the game's folder, --game).
  std::error_code ec;
  const std::filesystem::path before = std::filesystem::current_path(ec);
  if (!options.gameDir.empty()) {
    std::filesystem::current_path(options.gameDir, ec);
    if (ec) {
      SDL_Log("mcg: no game folder %s", options.gameDir.c_str());
      return 1;
    }
  }
  std::string writeDir = options.writeDir;
  if (writeDir.empty()) {
    if (char* pref = SDL_GetPrefPath(nullptr, mcg::program_name())) {
      writeDir = pref;
      SDL_free(pref);
    }
  }
  if (!writeDir.empty()) std::filesystem::create_directories(writeDir, ec);
  setWriteFolder(writeDir);
  win32::setWriteRedirect(writeDir);  // FIX (B): docs/fixes.md (win32 file layer)
  upgrades::widescreen::settings() = {};  // UPGRADE (widescreen): docs/widescreen.md
  // UPGRADE (hardware cursor): docs/hardware-cursor.md
  upgrades::cursor::hardware() = upgrades::cursor::defaultFor(
      !options.videoDriver.empty() ? options.videoDriver.c_str() : SDL_GetHint(SDL_HINT_VIDEO_DRIVER));
  upgrades::filter::kind() = upgrades::filter::kDefault;  // UPGRADE (pixel filter): docs/pixel-filter.md
  upgrades::fullcolor::on = true;  // UPGRADE (full color): docs/full-color.md
  upgrades::sharp::enabled() = false;  // UPGRADE (sharp ground): docs/sharp-terrain.md
  upgrades::sharp::reset();
  upgrades::screen::saved() = {};  // UPGRADE (screen): docs/screen.md
  upgrades::screen::configPath() = writeDir.empty() ? std::string() : (std::filesystem::path(writeDir) / "mcg.cfg").string();
  if (!writeDir.empty() && !mcfix::readSettings((std::filesystem::path(writeDir) / "mcg.cfg").string()))
    SDL_Log("mcg: mcg.cfg in the write folder couldn't be read");
  if (options.original) mcfix::options().bugFixes = false;
  // UPGRADE (pixel filter): docs/pixel-filter.md
  if (!options.pixelFilter.empty() && upgrades::filter::parse(options.pixelFilter, &upgrades::filter::kind()) &&
      !writeDir.empty() && !upgrades::filter::save((std::filesystem::path(writeDir) / "mcg.cfg").string(), upgrades::filter::kind()))
    SDL_Log("mcg: mcg.cfg in the write folder couldn't be written");
  // UPGRADE (full color): docs/full-color.md
  if (options.fullColor == "on" || options.fullColor == "off") {
    upgrades::fullcolor::on = options.fullColor == "on";
    if (!writeDir.empty() && !upgrades::fullcolor::save((std::filesystem::path(writeDir) / "mcg.cfg").string(), upgrades::fullcolor::on))
      SDL_Log("mcg: mcg.cfg in the write folder couldn't be written");
  }
  // UPGRADE (sharp ground): docs/sharp-terrain.md
  if (!options.sharpGround.empty() && upgrades::sharp::parse(options.sharpGround, &upgrades::sharp::enabled()) &&
      !writeDir.empty() && !upgrades::sharp::save((std::filesystem::path(writeDir) / "mcg.cfg").string(), upgrades::sharp::enabled()))
    SDL_Log("mcg: mcg.cfg in the write folder couldn't be written");
  cameraHooks.afterList = upgrades::sharp::enabled() ? upgrades::sharp::afterList : nullptr;
  upgrades::sharp::reset();
  // UPGRADE (widescreen): docs/widescreen.md
  if (!options.resolution.empty() && upgrades::widescreen::parse(options.resolution, upgrades::widescreen::settings()) &&
      !writeDir.empty() && !upgrades::widescreen::save((std::filesystem::path(writeDir) / "mcg.cfg").string()))
    SDL_Log("mcg: mcg.cfg in the write folder couldn't be written");
  if (!upgrades::widescreen::enabled() && !upgrades::widescreen::settings().off) {  // UPGRADE (widescreen): docs/widescreen.md
    upgrades::widescreen::Settings desktop;
    if (!options.desktop.empty()) {
      upgrades::widescreen::parse(options.desktop, desktop);
    } else if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
      if (const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay())) desktop = {mode->w, mode->h, false};
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    upgrades::widescreen::fromDesktop(desktop.width, desktop.height, upgrades::widescreen::settings());
  }
  upgrades::widescreen::settings().rows = options.frameRows;  // UPGRADE (widescreen): docs/widescreen-missions.md
  if (!loadStringResources(win32::diskPath("MCX.EXE").c_str()))
    SDL_Log("mcg: no MCX.EXE in the game folder: the game's own text is missing");
  {  // UPGRADE (pixel filter): docs/pixel-filter.md
    int w = 0, h = 0;
    if (!options.outputSize.empty() && std::sscanf(options.outputSize.c_str(), "%dx%d", &w, &h) == 2) requestOutputSurface(w, h);
  }
  useSdlDisplay();
  useSdlAudio();
  useNetDirectPlay(options.netPort);
  const CrashHooks savedCrashHooks = crashHooks;
  const LogNetHooks savedNetHooks = logNetHooks;
  const MultiPlayerHooks savedMultiPlayerHooks = multiPlayerHooks;
  logNetHooks.messageBox = sdlMessageBox;
  logNetHooks.totalPhysical = sdlTotalPhysical;
  multiPlayerHooks.asyncKeyState = sdlfe::asyncKeyState;
  if (const char* base = SDL_GetBasePath()) executablePath = std::string(base) + mcg::program_name();
  crashHooks.exePath = sdlExePath;
  crashHooks.operatingSystem = sdlOperatingSystem;
  crashHooks.memoryStatus = sdlMemoryStatus;
  DebugStart debug;
  debug.gif = options.showGif;
  debug.frames = options.frames;
  debug.screenshotFrame = options.screenshotFrame;
  debug.logEvents = options.logEvents;
  debug.window = options.showWindow;
  debug.sound = options.sound;
  debug.sample = options.sample;
  debug.music = options.music;
  debug.movie = options.playMovie;
  debug.movieInWindow = options.movieInWindow;
  debug.map = options.showMap;
  debug.mapGrid = options.mapGrid;
  debug.mapZoomedOut = options.mapZoomedOut;
  debug.units = options.mapUnits;
  const bool debugStart = !options.showGif.empty() || (options.screenshotFrame != 0 && options.mission.empty()) || options.logEvents ||
                          options.showWindow || options.sound || options.sample >= 0 || options.music >= 0 ||
                          !options.playMovie.empty() || options.movieInWindow || !options.showMap.empty() ||
                          options.mapGrid || options.mapUnits || options.mapZoomedOut;
  if (debugStart) {
    installDebugStart(debug);
  } else {
    // FIX (A): docs/fixes.md (installHonorB).
    installHonorB();
    if (upgrades::widescreen::enabled()) {  // UPGRADE (widescreen): docs/widescreen.md
      gameHooks.systemInit = wideSystemInit;
      upgrades::widescreen::wholeFrameView() = wideMissionView;
      upgrades::widescreen::panelScreenView() = widePanelScreen;
      upgrades::widescreen::menuScreenView() = menuPaintingScreen;
      upgrades::widescreen::screenDrawnView() = noteScreenDrawn;
      drawn = {};
      upgrades::widescreen::movieView() = wideMovieView;
      terrainHooks.sizes = wideTerrainSizes;  // UPGRADE (widescreen): docs/widescreen-missions.md
      terrainHooks.anySizeWindow = upgrades::widescreen::settings().rows > 480;
    }
    framesToRun = options.frames;
    frameHook = options.eachFrame;
    startMission = options.mission;
    startWindowed = !startMission.empty();  // FIX (A): docs/fixes.md (AppOptions::mission): a mission run opens in a window
    useViewWindows();  // FIX (A): docs/fixes.md (AppOptions::mission): the camera's windows are the real ones, for a campaign as for a mission
    shotFrame = options.mission.empty() ? 0 : options.screenshotFrame;
    shotEvery = options.screenshotEvery;
    if (!options.script.empty()) {
      shotScreenColors = shell.paletteEntries;
      chatHooks.lineShown = noteChatLine;  // MC1-350: docs/testing.md
      logGenHooks.chatLineShown = noteChatLine;
    }
    script.clear();
    lastChatLine.clear();
    scriptHeld = scriptWaited = outputShots = 0;
    if (!options.script.empty()) {
      std::ifstream in(options.script);
      std::string text;
      while (std::getline(in, text)) {
        std::istringstream words(text);
        ScriptStep step{0, "", 0, 0, 0, 0, ""};
        if (words >> step.frame >> step.command && step.command[0] != '#') {
          if (step.command == "wait") words >> step.what;
          if (step.command == "chat") {
            std::getline(words >> std::ws, step.what);
            words.clear();
          }
          words >> step.a >> step.b >> step.c >> step.d;
          script.push_back(step);
        }
      }
    }
    if (std::any_of(script.begin(), script.end(), [](const ScriptStep& st) { return st.command == "skipmovies"; })) {
      moviePeek = ::display.peekMessage, movieEscaped = nullptr;  // MC1-303: docs/testing.md (skipmovies)
      ::display.peekMessage = peekPastMovies;
    }
    startSeed = -1;
    for (const ScriptStep& s : script)
      if (s.frame == 0 && s.command == "seed") startSeed = int64_t(uint32_t(s.a));  // MC1-418: docs/testing.md
    if (startSeed >= 0) gameHooks.startSeed = [] { return uint32_t(startSeed); };
    if (framesToRun > 0 || !startMission.empty() || !script.empty()) {
      gameHooks.userInit = userInitLimited;
      gameHooks.userDestroy = userDestroyLimited;
    }
  }
  kitmenu::prepare({writeDir, std::filesystem::current_path(ec).string()});  // MC1-322: docs/setup-menu.md
  std::vector<char> line(options.commandLine.begin(), options.commandLine.end());
  line.push_back('\0');
  const int code = WinMain(line.data());
  kitmenu::clear();
  frameHook = nullptr;
  display = headlessDisplay();
  gameHooks = GameHooks{};
  upgrades::widescreen::wholeFrameView() = nullptr;
  upgrades::widescreen::panelScreenView() = nullptr;
  upgrades::widescreen::menuScreenView() = nullptr;
  upgrades::widescreen::screenDrawnView() = nullptr;
  chatHooks.lineShown = nullptr;
  logGenHooks.chatLineShown = nullptr;
  upgrades::widescreen::movieView() = nullptr;
  terrainHooks.sizes = nullptr;
  terrainHooks.anySizeWindow = false;
  scenarioHooks.timeGetTime = nullptr;
  crashHooks = savedCrashHooks;
  logNetHooks = savedNetHooks;
  multiPlayerHooks = savedMultiPlayerHooks;
  setWriteFolder("");
  win32::setWriteRedirect("");
  if (!options.gameDir.empty()) std::filesystem::current_path(before, ec);
  SDL_Quit();
  return code;
}

}
