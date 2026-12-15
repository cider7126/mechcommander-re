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
#include <utility>
#include <vector>

#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/Inifile.h"
#include "check.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/atimer.h"
#include "gui/display.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/logsession.h"
#include "main.h"
#include "upgrades/widescreen/widescreen.h"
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
    for (const char* pic : {"dbox_top", "dbox_bottom"}) picture(std::string(pic) + ".tga", 200, 30);
    picture("dbox_middle.tga", 200, 14);
    for (const char* pic : {"bh_okay", "bg_okay", "bh_cancl", "bg_cancl"}) picture(std::string(pic) + ".tga", 0x3f, 0xe);
    picture("logart/lsbdw04.tga", 184, 26);
    for (const char* pic : {"lsbdw05", "lsbdw06", "lsbdw07"}) picture(std::string(pic) + ".tga", 12, 26);
    for (int32_t i = 0; i <= 6; ++i) picture("logart/lsc_p" + std::to_string(i) + ".tga", 12, 12);
    for (const char* pic : {"lsc_pn", "lsc_pg", "lsc_pg1", "lsc_ph"}) picture(std::string("logart/") + pic + ".tga", 12, 12);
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
    guiFonts.medBlackFont = guiFonts.medRedFont = guiFonts.medBlueFont = guiFonts.whiteFont = &blank;
    for (auto& row : guiFonts.fonts)
      for (aFont*& f : row) f = &blank;
    auto* base = new lObject;
    base->init(0, 0, 0x280, 0x1e0, nullptr, nullptr);
    events.screenWindow = base;
    logMultiHooks.sendToGroup = [](void*, uint32_t, void*, uint32_t) {};
    logGenHooks.cancel = []() {};
    sessionScreenHooks = SessionScreenHooks{};
    logFields.reusableDialog = new ReusableDialog;
    logFields.reusableDialog->init(0, 0, 0, 0, nullptr);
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
    if (madeApp != nullptr) application = nullptr;
  }
};

SessionScreen* makeScreen(int32_t extra = 0) {
  auto* screen = new SessionScreen;
  screen->init(0, 0, 0x280 + extra, 0x1e0, nullptr);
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
  logMultiHooks.sendToGroup = [](void*, uint32_t, void*, uint32_t) { ++assigns; };
  aObject other;
  aEvent event;
  event.type = 0x1d;
  event.object = &other;
  screen->handleEvent(&event);
  event.object = nullptr;
  screen->handleEvent(&event);
  event.object = screen->playerNames[0];
  screen->handleEvent(&event);
  EXPECT(assigns == 0);  // no lights: assignPlayer returns (FIX (A))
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

// MC1-287: the functions the lobby screen's buttons and the network's messages reach (assignPlayer, fileReport, loadMission, the
// callbacks, the chat input). The original reads each through a null MPlayer, manager, local player, lights or name object, past
// the three slots, the six names and the 1024-byte message buffers.
namespace {
SessionScreen* activeScreen(int32_t players, int32_t local) {
  SessionScreen* screen = makeScreen();
  session(players, local);
  screen->activate(0);
  return screen;
}

void leave(SessionScreen* screen) {
  logFields.networkWindow = nullptr;
  delete screen;
  logFields.sessionScreen = nullptr;
}
}  // namespace

// 0x0070e6b0: no MPlayer, no manager, and the defaults multiPlayerHooks holds with no session screen.
TEST(logsession_bounds_assign_without_a_network) {
  World world("logsession_assign_nonet");
  SessionScreen* screen = makeScreen();
  events.MPlayer = nullptr;
  screen->assignPlayer(0x10, 0, 0, 0);
  screen->assignPlayer(0x10, 1, 0, 0);
  MultiPlayer& mp = testMultiPlayer();
  mp.sessionManager = nullptr;
  events.MPlayer = &mp;
  screen->assignPlayer(0x10, 1, 1, 0);
  session(3, 1);
  logAssignPlayer(nullptr, 0x10, 1, 1, 0);
  logSetTeam1RP(nullptr, 5);
  logSetTeam2RP(nullptr, 5);
  logSetTeamTechBase(nullptr, 1, 1);
  logFileReport(nullptr, 0x10, 1);
  logLoadMission(nullptr, "none");
  leave(screen);
}

// 0x0070e6b0: a team, a slot or an id the screen has no place for: the original indexes its slot tables and its names by them.
TEST(logsession_bounds_assign_slot_team_and_id_outside) {
  World world("logsession_assign_outside");
  SessionScreen* screen = activeScreen(3, 1);
  const int8_t teams[] = {0, 1, 2, 3, -1, 0x7f, -128};
  const int8_t slots[] = {-1, 0, 1, 2, 3, 0x40, 0x7f, -128};
  const uint32_t ids[] = {0x10, 0x11, 0x12, 0x999, 0xffffffffu, 0};
  for (int8_t team : teams)
    for (int8_t slot : slots)
      for (uint32_t id : ids)
        for (int32_t flag : {0, -1}) screen->assignPlayer(id, team, slot, flag);
  leave(screen);
}

// 0x0070e6b0: no lights, no local player, and a seventh player the six names cannot hold.
TEST(logsession_bounds_assign_without_lights_or_local_player_or_a_seventh_player) {
  World world("logsession_assign_lights");
  SessionScreen* screen = activeScreen(9, 1);
  for (uint32_t id = 0x10; id < 0x19; ++id)
    for (int8_t team : {1, 2, 0}) screen->assignPlayer(id, team, 0, 0);
  logFields.networkWindow = nullptr;
  for (uint32_t id = 0x10; id < 0x19; ++id) screen->assignPlayer(id, 1, 1, 0);
  testSessionManager().localPlayer = nullptr;
  for (uint32_t id = 0x10; id < 0x19; ++id) screen->assignPlayer(id, 2, 2, -1);
  leave(screen);
}

// 0x0070f040: names the original reads through 0 and a report whose text outgrows the 1024-byte buffer.
TEST(logsession_bounds_file_report_without_names_and_with_long_ones) {
  World world("logsession_report");
  SessionScreen* screen = activeScreen(6, 1);
  for (PlayerNameObject* object : screen->playerNames) object->fileState = 0;
  for (PlayerNameObject* object : screen->playerNames) screen->fileReport(object->playerId, 0);
  for (PlayerNameObject* object : screen->playerNames) object->fileState = 1;
  screen->fileReport(0xdeadbeef, 0);
  const std::string longName(600, 'N');
  for (PlayerNameObject* object : screen->playerNames) {
    object->setPlayerName(longName.c_str());
    object->fileState = 1;
  }
  screen->fileReport(screen->playerNames[0]->playerId, 0);
  for (PlayerNameObject* object : screen->playerNames) {
    object->fileState = 1;
    if (object->name != nullptr) logisticsHeap->free(object->name);
    object->name = nullptr;
  }
  screen->fileReport(screen->playerNames[0]->playerId, 0);
  leave(screen);
}

// 0x0070f290: no MPlayer, no manager, a file that is not there (host and not), and a name that outgrows the message buffers.
TEST(logsession_bounds_load_mission_without_a_network_or_a_file) {
  World world("logsession_load");
  EXPECT(loadStringResources((std::string(MCG_GAME_DIR) + "/install/MCX.EXE").c_str()));
  SessionScreen* screen = makeScreen();
  events.MPlayer = nullptr;
  screen->loadMission("nothing");
  MultiPlayer& mp = session(3, 1);
  for (int32_t host : {0, 1}) {
    mp.isHost = host;
    screen->loadMission("nothing");
    screen->loadMission("");
    screen->loadMission(std::string(3000, 'x').c_str());
  }
  mp.sessionManager = nullptr;
  screen->loadMission("nothing");
  languageOffset = 0x8000;  // the table's ids are not there: cLoadString answers empty, as in the tests that load nothing
  leave(screen);
}

// 0x0070f290: the mission time divided unsigned (div at 0x0070f4b7): 2^31 seconds and more read as the original's, within the
// 12 bytes from +0x4e8.
TEST(logsession_load_mission_time_is_unsigned) {
  World world("logsession_load_time");
  picture(std::string(terrainPath) + "f.log.tga", 8, 8);
  SessionScreen* screen = makeScreen();
  MultiPlayer& mp = session(3, 1);
  mp.isHost = 0;
  const std::pair<uint32_t, const char*> times[] = {{0, "0:00"}, {125, "2:05"}, {0x80000000u, "35791394:08"},
                                                    {0xffffffffu, "71582788:15"}};
  for (const auto& [seconds, shown] : times) {
    FitIniFile fit;
    EXPECT(fit.create("t.fit") == 0);
    fit.writeBlock("Multiplayer");
    fit.writeIdString("LongMissionName", "m");
    fit.writeIdString("LongMapName", "n");
    fit.writeIdString("MapFileName", "f");
    fit.writeIdULong("MissionTime", seconds);
    fit.close();
    std::ifstream in("t.fit", std::ios::binary);
    std::vector<uint8_t> body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const uint8_t line[] = {'d', '\r', '\n'};
    PacketFile pack;
    EXPECT(pack.create("t.mpk") == 0);
    pack.reserve(2, 1);
    pack.writePacket(0, body.data(), int32_t(body.size()), STORAGE_RAW);
    pack.writePacket(1, line, 3, STORAGE_RAW);
    pack.close();
    std::memset(screen->mapName, 0x55, sizeof screen->mapName);
    lToolButton* const tech = screen->techButton[0];
    screen->loadMission("t.mpk");
    if (std::strcmp(screen->mapName, shown) != 0) std::printf("  %u: \"%.12s\", want \"%s\"\n", seconds, screen->mapName, shown);
    EXPECT(std::strcmp(screen->mapName, shown) == 0);
    EXPECT(screen->techButton[0] == tech);
  }
  leave(screen);
}

// 0x0070c5f0, 0x0070c7d0, 0x0070c900, 0x007102c0, 0x0070ef90, 0x0070fb70, 0x0070fac0, 0x0070cac0: with no mission file, MPlayer,
// manager or local player.
TEST(logsession_bounds_callbacks_and_helpers_without_a_mission_or_network) {
  World world("logsession_callbacks");
  SessionScreen* screen = makeScreen();
  events.MPlayer = nullptr;
  StartMissionCallback();
  screen->someoneCheckedIn();
  screen->checkGoodToGo();
  screen->controlsOn();
  screen->controlsOff();
  screen->lockControls(1);
  screen->lockControls(0);
  uint32_t ids[6];
  int32_t count = 0;
  screen->fillDPIDArray(ids, &count, 0);
  EXPECT(count >= 0 && count <= 3);
  screen->fillDPIDArray(ids, &count, 1);
  EXPECT(count >= 0 && count <= 3);
  SessionScreenDrawRoutine(screen);
  logFields.sessionScreen = nullptr;
  SessionScreenDrawRoutine(screen);
  logFields.sessionScreen = screen;
  screen->missionFile = static_cast<char*>(logisticsHeap->malloc(8));
  std::memcpy(screen->missionFile, "mission", 8);
  screen->rowsFilled = 0;
  screen->checkGoodToGo();
  MultiPlayer& mp = testMultiPlayer();
  mp.sessionManager = nullptr;
  events.MPlayer = &mp;
  StartMissionCallback();
  screen->someoneCheckedIn();
  screen->checkGoodToGo();
  screen->controlsOn();
  screen->controlsOff();
  screen->lockControls(1);
  screen->fillDPIDArray(ids, &count, 0);
  const MultiPlayerHooks hooks = multiPlayerHooks;
  multiPlayerHooks.removeTimer = [](aObject*, int16_t) {};
  multiPlayerHooks.playBettySample = [](uint32_t) -> int32_t { return 0; };
  multiPlayerHooks.initializeMultiplayer = []() {};
  multiPlayerHooks.loadCampaign = [](const char*, const char*, int32_t, int32_t) -> int32_t { return 0; };
  multiPlayerHooks.setUpBriefingScreen = [](int32_t) -> int32_t { return 0; };
  session(3, 1, false);
  testSessionGroup(0, 0);
  screen->checkGoodToGo();
  testSessionGroup(0x31, 2);
  screen->checkGoodToGo();
  StartMissionCallback();
  screen->someoneCheckedIn();
  screen->fillDPIDArray(ids, &count, 0);
  screen->fillDPIDArray(ids, &count, 1);
  logisticsHeap->free(screen->missionFile);
  screen->missionFile = nullptr;
  multiPlayerHooks = hooks;
  leave(screen);
}

// 0x0070c900: a techbase button pressed with no MPlayer or manager (the original reads the manager through 0).
TEST(logsession_bounds_tech_tab_without_a_network) {
  World world("logsession_tech");
  SessionScreen* screen = makeScreen();
  aEvent down;
  down.type = 1;
  events.MPlayer = nullptr;
  for (lToolButton* button : screen->techButton) techTabRoutine(button, &down);
  MultiPlayer& mp = testMultiPlayer();
  mp.sessionManager = nullptr;
  mp.isHost = 1;
  events.MPlayer = &mp;
  for (lToolButton* button : screen->techButton) techTabRoutine(button, &down);
  down.type = 2;
  techTabRoutine(screen->techButton[0], &down);
  leave(screen);
}

// 0x0070bee0: a chat line sent with no MPlayer, no manager or no local player, and typed past the 255 bytes of its buffer.
TEST(logsession_bounds_chat_input_send_and_overtype) {
  World world("logsession_chat");
  auto* chat = new LogChatWindow;
  chat->init(7, 0x44, 0xbf, 0x101, 100000);
  lChatInput* input = chat->input;
  application->setText(input);
  aEvent key;
  key.type = 10;
  auto type = [&](uint8_t code, int32_t times) {
    key.key = code;
    for (int32_t i = 0; i < times; ++i) input->handleEvent(&key);
  };
  type('a', 400);
  EXPECT(input->length == 0xff);
  events.MPlayer = nullptr;
  type(0xd, 1);
  type('b', 3);
  MultiPlayer& mp = testMultiPlayer();
  mp.sessionManager = nullptr;
  events.MPlayer = &mp;
  type(0xd, 1);
  session(2, 1, false);
  type('c', 3);
  type(0xd, 1);
  type(8, 5);
  EXPECT(input->length == 0);
  type(0xd, 1);
  delete chat;
}

// MC1-348: at 16:9 (extra 214) team 2's box, the ready button, the time-limit text and the description widen with the
// panel: every control right of the art's cuts is 214 further right, the description is 214 wider, team 1 and the left
// pane do not move, and the drop targets and the dropped names follow team 2; at 4:3 (extra 0) all are the original's.
TEST(logsession_widescreen_places) {
  namespace ws = upgrades::widescreen;
  for (const int32_t e : {214, 128, 0}) {
    World world("logsession_wide");
    ws::setPanelExtra(e);
    SessionScreen* screen = makeScreen(e);
    EXPECT(screen->width() == 0x280 + e);
    EXPECT(screen->team1Points->globalX() == 0x10f && screen->team2Points->globalX() == 0x1d1 + e);
    EXPECT(screen->beginButton->globalX() == 0x1de + e && screen->loadButton->globalX() == 0x107);
    EXPECT(screen->description->globalX() == 0x17f && screen->description->width() == 0xdc + e);
    EXPECT(screen->team1Up->globalX() == 0x102 && screen->team2Up->globalX() == 0x1c4 + e);
    EXPECT(screen->team1Down->globalX() == 0x102 && screen->team2Down->globalX() == 0x1c4 + e);
    EXPECT(screen->techButton[0]->globalX() == 0x153 && screen->techButton[1]->globalX() == 0x179);
    EXPECT(screen->techButton[2]->globalX() == 0x215 + e && screen->techButton[3]->globalX() == 0x23b + e);
    EXPECT(screen->dropTargets[0].left == 0xf7 && screen->dropTargets[2].right == 0x199);
    EXPECT(screen->dropTargets[3].left == 0x1b9 + e && screen->dropTargets[3].right == 0x25b + e);
    EXPECT(screen->dropTargets[5].left == 0x1b9 + e && screen->dropTargets[5].right == 0x25a + e);
    session(3, 1);
    screen->activate(0);
    screen->assignPlayer(0x10, 2, 0, 0);
    screen->assignPlayer(0x11, 1, 0, 0);
    int32_t team2 = 0, team1 = 0;
    for (PlayerNameObject* object : screen->playerNames) {
      if (object->globalX() == 0x1ba + e && object->globalY() == 0x133) ++team2;
      if (object->globalX() == 0xf8 && object->globalY() == 0x133) ++team1;
    }
    EXPECT(team2 == 1 && team1 == 1);
    leave(screen);
    ws::setPanelExtra(-1);
  }
}
