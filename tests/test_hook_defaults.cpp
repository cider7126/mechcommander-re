// The hooks that were empty in the game (MC1-344): each now defaults to the original's function. docs/fixes.md.
#include <cstdint>
#include <cstring>
#include <vector>

#include "Camera/camera.h"
#include "LinkUp/dpmessage.h"
#include "Lib/Heap.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "check.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/atextbox.h"
#include "gui/atimer.h"
#include "gui/events.h"
#include "logistics/logdlg.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "netplayer.h"
#include "netsession.h"
#include "network/multplyr.h"

namespace {
struct Env {
  UserHeap* savedGui = guiHeap;
  UserHeap* savedLog = logisticsHeap;
  aSystem* savedApp = application;
  aSystem* madeApp = nullptr;
  std::vector<uint8_t> screen = std::vector<uint8_t>(64 * 48, 0);
  Env() {
    guiHeap = new UserHeap;
    guiHeap->init(0x100000, "GuiHeap");
    logisticsHeap = new UserHeap;
    logisticsHeap->init(0x100000, "LogisticsHeap");
    if (application == nullptr) application = madeApp = new aSystem;
    application->screenWidth = 64;
    application->screenHeight = 48;
    screenPort = new aPort;
    screenPort->init(64, 48);
    screenPort->bitmap()->buffer = screen.data();
    application->timerManager = new aTimerManager;
    application->timerManager->Init();
  }
  ~Env() {
    screenPort->bitmap()->buffer = nullptr;
    screenPort->destroy();
    delete screenPort;
    screenPort = nullptr;
    application->timerManager->destroy();
    aTimerManager::operator delete(application->timerManager);
    application->timerManager = nullptr;
    delete guiHeap;
    delete logisticsHeap;
    guiHeap = savedGui;
    logisticsHeap = savedLog;
    delete madeApp;
    application = savedApp;
  }
};
}  // namespace

// GameHooks.logisticsUp: UpdateDisplay wipes the screen pane while globalLogPtr (0x00808634) is set.
TEST(hook_default_logistics_up_follows_the_logistics_pointer) {
  void* const saved = globalLogPtr;
  EXPECT(gameHooks.logisticsUp != nullptr);
  globalLogPtr = nullptr;
  EXPECT(!gameHooks.logisticsUp());
  int32_t marker = 0;
  globalLogPtr = &marker;
  EXPECT(gameHooks.logisticsUp());
  globalLogPtr = saved;
}

// LogDlgHooks.darken: Logistics::darken on the dialog's backdrop with g_logistic_dlgfade, not the card fade table.
TEST(hook_default_dialog_darken_uses_the_dialog_fade_table) {
  Env env;
  void* const saved = globalLogPtr;
  int32_t marker = 0;
  globalLogPtr = &marker;
  const uint8_t savedDialog = AlphaTable[0x10100 + 5], savedCard = AlphaTable[0x10000 + 5];
  AlphaTable[0x10100 + 5] = 77;
  AlphaTable[0x10000 + 5] = 33;
  lPort* port = new lPort;
  EXPECT(port->init(8, 4, 1) == 0);
  VFX_pane_wipe(port->frame(), 5);
  EXPECT(logDlgHooks.darken != nullptr);
  logDlgHooks.darken(port);
  EXPECT(port->frame()->window->buffer[0] == 77);
  delete port;
  AlphaTable[0x10100 + 5] = savedDialog;
  AlphaTable[0x10000 + 5] = savedCard;
  globalLogPtr = saved;
}

namespace {
int blocksDestroyed = 0;
struct CountedBlock : aObject {
  ~CountedBlock() override { ++blocksDestroyed; }
};
}  // namespace

// LogMechHooks.destroyBlock: a LogMech's repair and inventory blocks are deleted through their destructor.
TEST(hook_default_logmech_destroy_block_deletes_the_block) {
  Env env;
  EXPECT(logMechHooks.destroyBlock != nullptr);
  blocksDestroyed = 0;
  logMechHooks.destroyBlock(new CountedBlock);
  EXPECT(blocksDestroyed == 1);
}

namespace {
// A VFX font of every character 1 by 2 pixels (character 0 ends a string), as test_gui.cpp's.
std::vector<uint8_t> dotFont() {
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
}  // namespace

// ChatHooks.smutiProcess is application->smuti.process (0x00728ed0): a line's height as called directly.
TEST(hook_default_smuti_process_runs_the_applications_smuti) {
  Env env;
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  dots.data = fontData.data();
  for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
  const GuiFonts savedFonts = guiFonts;
  for (aFont** f = &guiFonts.systemFont; f < reinterpret_cast<aFont**>(&guiFonts + 1); ++f) *f = &dots;
  EXPECT(chatHooks.smutiProcess != nullptr);
  uint8_t text[16] = "hello world";
  uint8_t direct[16] = "hello world";
  const int32_t viaHook = chatHooks.smutiProcess(text, nullptr, 40, 0);
  const int32_t viaSmuti = application->smuti.process(direct, nullptr, 40, 0);
  EXPECT(viaHook == viaSmuti && viaHook > 0);
  guiFonts = savedFonts;
}

namespace {
int linesSeen = 0;
char lastLine[256];
}  // namespace

// ChatHooks.scenarioChat: a chat message in a mission (type 0xd through the application callback) reaches the tactical
// map's chat window, which hands its line to the text engine; with no tactical map it is dropped.
TEST(hook_default_scenario_chat_reaches_the_tactical_maps_chat_window) {
  Env env;
  const ChatHooks savedChat = chatHooks;
  TacticalMap* const savedMap = Terrain::terrainTacticalMap;
  void* const savedMPlayer = events.MPlayer;
  linesSeen = 0;
  chatHooks.smutiProcess = [](uint8_t* text, aPort*, int32_t, int32_t) {
    ++linesSeen;
    std::strncpy(lastLine, reinterpret_cast<char*>(text), sizeof lastLine - 1);
    return 8;
  };
  uint8_t body[64] = {0x0d, 0, 0, 0, 0, 0, 0, 0, 0};
  std::strcpy(reinterpret_cast<char*>(body + 9), "hello");
  if (linkUpHeap == nullptr) InitLinkUpHeap();
  FIDPMessage message(1, sizeof body);
  message.fromId = 0;
  std::memcpy(message.buffer, body, sizeof body);
  setTestNetwork(1, 0);
  testMultiPlayer().chatCallback = ScenarioChatCallback;
  Terrain::terrainTacticalMap = nullptr;
  MultiPlayerApplicationCallback(&message, 0);
  EXPECT(linesSeen == 0);
  auto* map = new TacticalMap;
  map->chatWindow = new aChatWindow;
  EXPECT(map->chatWindow->aObject::init(0, 0, 40, 20, nullptr) == 0);
  Terrain::terrainTacticalMap = map;
  MultiPlayerApplicationCallback(&message, 0);
  EXPECT(linesSeen == 2 && std::strstr(lastLine, "hello") != nullptr);
  Terrain::terrainTacticalMap = savedMap;
  events.MPlayer = savedMPlayer;
  testMultiPlayer().chatCallback = nullptr;
  chatHooks = savedChat;
}

// MissionHooks.killTheGame (0x00758d50), called at a network mission's end, is the real killTheGame.
TEST(hook_default_kill_the_game_is_the_real_one) { EXPECT(missionHooks.killTheGame == &killTheGame); }

// CameraHooks.session: the SessionManager at MPlayer +0x4, for the stats line shown when displayProfileData is 2.
TEST(hook_default_camera_session_is_the_players_session_manager) {
  void* const savedMPlayer = events.MPlayer;
  EXPECT(cameraHooks.session != nullptr);
  setTestNetwork(1, 0);
  int32_t manager = 0;
  testMultiPlayer().sessionManager = &manager;
  EXPECT(cameraHooks.session() == &manager);
  testMultiPlayer().sessionManager = nullptr;
  events.MPlayer = savedMPlayer;
}
