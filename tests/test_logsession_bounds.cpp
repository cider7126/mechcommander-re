// MC1-286: the lobby screen's guards (logistics/logsession.cpp, docs/fixes.md SessionScreen): where the original reads or
// writes past the six name objects, the ids table or MPlayer's check-in table, or calls through an MPlayer, a manager or a
// local player that is not there. Under the address sanitizer, a read or write past our memory fails the run. The
// differential test (tests/differential/test_logistics_session.py) has the same functions against the original.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Lib/Heap.h"
#include "check.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/atimer.h"
#include "gui/display.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/logsession.h"
#include "main.h"
#include "netplayer.h"
#include "netsession.h"
#include "network/multplyr.h"

namespace {
namespace fs = std::filesystem;
int32_t asserts = 0, assigns = 0;

// An 8-bit picture as lPort::init(name) reads it: its size at +0xc, its pixels at +0x312.
void picture(const std::string& path, int16_t w, int16_t h) {
  std::vector<uint8_t> d(0x312 + size_t(w) * size_t(h), 0x21);
  std::fill(d.begin(), d.begin() + 0x312, uint8_t(0));
  std::memcpy(&d[0xc], &w, 2);
  std::memcpy(&d[0xe], &h, 2);
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
}

struct World {
  fs::path before = fs::current_path();
  const AssertHooks assertsSaved = assertHooks;
  const LogMultiHooks multi = logMultiHooks;
  const LogGenHooks gen = logGenHooks;
  const SessionScreenHooks session = sessionScreenHooks;
  void* player = events.MPlayer;
  UserHeap* heap = logisticsHeap;
  const LogisticsFields fields = logFields;
  aObject* window = events.screenWindow;
  aPort* screen = screenPort;
  UserHeap* gui = guiHeap;
  aSystem* madeApp = nullptr;
  aTimerManager* timers = nullptr;
  uint32_t (*tick)() = display.tickCount;
  std::vector<uint8_t> pixels = std::vector<uint8_t>(0x280 * 0x1e0);
  aFont blank;
  const GuiFonts fonts = guiFonts;
  char art[80];
  int32_t sent = 0, cancelled = 0;
  explicit World(const char* name) {
    const fs::path root = fs::path(MCG_TEST_TMP) / name;
    fs::remove_all(root);
    fs::create_directories(root / "logart");
    fs::current_path(root);
    std::memcpy(art, artPath, sizeof art);
    artPath[0] = 0;
    for (const char* pic : {"bn_session", "bg_session", "bh_session", "bn_exit", "bg_exit", "bh_exit"}) picture(std::string(pic) + ".tga", 0xcf, 0x12);
    for (const char* pic : {"ses_bn_map", "ses_bg_map", "ses_bh_map", "ses_bn_begin", "ses_bg_begin", "ses_bh_begin"})
      picture(std::string(pic) + ".tga", 0x5e, 0x13);
    for (const char* pic : {"Ses_bn_rpup", "Ses_bg_rpup", "Ses_bh_rpup", "Ses_bn_rpdn", "Ses_bg_rpdn", "Ses_bh_rpdn"})
      picture(std::string(pic) + ".tga", 9, 7);
    for (const char* pic : {"ses_bh_is", "ses_bg_is", "ses_bh_clan", "ses_bg_clan"}) picture(std::string(pic) + ".tga", 0x27, 0xe);
    for (int32_t i = 1; i <= 6; ++i) picture("ses_p" + std::to_string(i) + ".tga", 0x90, 0xe);
    picture("ses_bk00.tga", 0x280, 0x1e0);
    picture("logart/lsbdw04.tga", 184, 26);
    for (int32_t i = 0; i <= 6; ++i) picture("logart/lsc_p" + std::to_string(i) + ".tga", 12, 12);
    for (const char* pic : {"lsc_pn", "lsc_pg", "lsc_pg1"}) picture(std::string("logart/") + pic + ".tga", 12, 12);
    asserts = 0;
    assertHooks.showDialog = [](const char*, uint32_t) {
      ++asserts;
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    guiHeap = new UserHeap;
    guiHeap->init(0x100000, "GuiHeap");
    if (application == nullptr) application = madeApp = new aSystem;
    application->screenWidth = 0x280;
    application->screenHeight = 0x1e0;
    timers = application->timerManager;
    application->timerManager = new aTimerManager;
    application->timerManager->Init();
    display.tickCount = [] { return uint32_t(5); };
    screenPort = new aPort;
    screenPort->init(0x280, 0x1e0);
    screenPort->bitmap()->buffer = pixels.data();
    logisticsHeap = new UserHeap;
    logisticsHeap->init(0x800000, "LogisticsHeap");
    logFields = LogisticsFields{};
    guiFonts.lgWhiteFont = guiFonts.lgBlackFont = guiFonts.medWhiteFont = &blank;
    for (auto& row : guiFonts.fonts)
      for (aFont*& f : row) f = &blank;
    auto* base = new lObject;
    base->init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
    events.screenWindow = base;
    logMultiHooks.sendToGroup = [](void*, uint32_t, void*, uint32_t) {};
    logGenHooks.cancel = []() {};
    sessionScreenHooks = SessionScreenHooks{};
    linkUpHooks.milliseconds = []() -> uint32_t { return 5; };
  }
  ~World() {
    fs::current_path(before);
    std::memcpy(artPath, art, sizeof art);
    assertHooks = assertsSaved, logMultiHooks = multi, logGenHooks = gen, sessionScreenHooks = session;
    events.MPlayer = player;
    events.screenWindow = window;
    screenPort->bitmap()->buffer = nullptr;
    screenPort = screen;
    application->timerManager->destroy();
    aTimerManager::operator delete(application->timerManager);
    application->timerManager = timers;
    application->numCallbacks = 0;
    display.tickCount = tick;
    guiHeap = gui;
    logFields = fields;
    logisticsHeap = heap;
    guiFonts = fonts;
    testSessionClear();
  }
};

SessionScreen* makeScreen() {
  auto* screen = new SessionScreen;
  screen->init(0, 0, 0x280, 0x1e0, nullptr);
  logFields.sessionScreen = screen;
  return screen;
}

// A session of `n` players, ids 0x10 up, the local one first with number `local` (0 for none); one group each.
MultiPlayer& session(int32_t n, int32_t local, bool localPlayer = true) {
  SessionManager& m = testSessionClear();
  for (int32_t i = 0; i < n; ++i) {
    char name[16];
    std::snprintf(name, sizeof name, "P%d", i);
    testSessionAdd(uint32_t(0x10 + i), i == 0 ? local : i, name, i == 0 && localPlayer);
  }
  m.localId = 1;
  testSessionGroup(0x31, n);
  MultiPlayer& mp = testMultiPlayer();
  mp.sessionManager = &m;
  mp.innerSphereGroup = 0x31, mp.clanGroup = 0x32;
  mp.isHost = 0;
  std::memset(mp.sessionCheckedIn, 0x55, sizeof mp.sessionCheckedIn);
  events.MPlayer = &mp;
  return mp;
}
}  // namespace

// 0x0070e100: -1, 0 or 1 the way the original's sbb gives them.
TEST(logsession_bounds_compare_long) {
  const uint32_t a = 5, b = 9, c = 5;
  EXPECT(compareLong(&a, &b) == -1);
  EXPECT(compareLong(&b, &a) == 1);
  EXPECT(compareLong(&a, &c) == 0);
}

// 0x0070e120: no MPlayer or no manager in it: the screen is left as it was.
TEST(logsession_bounds_activate_without_a_network) {
  World world("logsession_nonet");
  SessionScreen* screen = makeScreen();
  events.MPlayer = nullptr;
  screen->activate(0);
  MultiPlayer& mp = testMultiPlayer();
  mp.sessionManager = nullptr;
  events.MPlayer = &mp;
  screen->activate(1);
  EXPECT(screen->numPlayers == 0);
  delete screen;
  logFields.sessionScreen = nullptr;
}

// 0x0070e120: more players than the six names (the original stores each id past its six-id table).
TEST(logsession_bounds_activate_with_many_players) {
  World world("logsession_many");
  SessionScreen* screen = makeScreen();
  for (int32_t joined = 0; joined < 2; ++joined) {
    session(9, 2);
    screen->activate(joined);
  }
  EXPECT(screen->numPlayers == 9);
  logFields.networkWindow = nullptr;
  delete screen;
  logFields.sessionScreen = nullptr;
}

// 0x0070e120: joined with no local player, or a number past MPlayer's six check-in marks.
TEST(logsession_bounds_activate_with_no_local_player) {
  World world("logsession_nolocal");
  SessionScreen* screen = makeScreen();
  MultiPlayer& mp = session(3, 0, false);
  int32_t* table = mp.sessionCheckedIn;
  const int32_t around[4] = {-1, 6, 7, 0x40};
  auto snapshot = [&] {
    std::vector<int32_t> v;
    for (int32_t at : around) v.push_back(table[at]);
    return v;
  };
  for (int32_t number : {-1, 6, 0x40}) {
    session(3, number);
    const std::vector<int32_t> before = snapshot();
    screen->activate(1);
    EXPECT(snapshot() == before);
  }
  session(3, 0, false);
  screen->activate(1);
  for (int32_t mark : mp.sessionCheckedIn) EXPECT(mark == 0x55555555);
  logFields.networkWindow = nullptr;
  delete screen;
  logFields.sessionScreen = nullptr;
}

// 0x0070ddd0: a drop of something that is not a name object (the original reads +0x4c8 of whatever it is).
TEST(logsession_bounds_drop_of_another_object) {
  World world("logsession_drop");
  SessionScreen* screen = makeScreen();
  session(3, 1);
  assigns = 0;
  sessionScreenHooks.assignPlayer = [](SessionScreen*, uint32_t, char, char, int32_t) { ++assigns; };
  aObject other;
  aEvent event;
  event.type = 0x1d;
  event.object = &other;
  screen->handleEvent(&event);
  event.object = nullptr;
  screen->handleEvent(&event);
  event.object = screen->playerNames[0];
  screen->handleEvent(&event);
  EXPECT(assigns == 1);
  delete screen;
  logFields.sessionScreen = nullptr;
}

// 0x0070dbe0, 0x0070ddd0: the screen drawn and its timer fired with no MPlayer, no manager, no session and no team's group
// (the original reads each through 0).
TEST(logsession_bounds_draw_and_timer_without_a_manager_or_group) {
  World world("logsession_draw");
  SessionScreen* screen = makeScreen();
  aEvent tick;
  tick.type = 0x13;
  tick.wParam = 0;
  events.MPlayer = nullptr;
  screen->draw();
  MultiPlayer& mp = testMultiPlayer();
  mp.sessionManager = nullptr;
  events.MPlayer = &mp;
  screen->draw();
  sessionPinging = -1;
  sessionPingUntil = 0xffffffffu;
  screen->handleEvent(&tick);
  sessionPinging = 0;
  sessionPingUntil = 0;
  static FIDPSession current;
  session(3, 1);
  testSessionManager().currentSession = &current;
  testSessionGroup(0, 0);
  screen->draw();
  screen->handleEvent(&tick);
  testSessionManager().currentSession = nullptr;
  screen->draw();
  delete screen;
  logFields.sessionScreen = nullptr;
}
