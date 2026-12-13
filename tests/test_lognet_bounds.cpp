// MC1-288: the network menus' guards (logistics/logmain.cpp, docs/fixes.md M1b menus, LogNetHooks, DoExitToZone1): where the
// original reads through an MPlayer, a session manager, a screen or an element that is not there, or scans the registry's
// text past its buffer, these return. Under the address sanitizer, a read or write past our memory fails the run. The
// differential test (tests/differential/test_logistics_netmenu.py) has the same functions against the original.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "check.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/logsession.h"
#include "main.h"
#include "network/multplyr.h"

namespace {
struct World {
  const LogisticsFields fields = logFields;
  const LogMainHooks main = logMainHooks;
  const LogNetHooks net = logNetHooks;
  const LogNetCalls calls = logNetCalls;
  void* player = events.MPlayer;
  aSystem* app = application;
  int32_t kills = 0;
  World() {
    if (application == nullptr) application = new aSystem;
    logFields = LogisticsFields{};
    events.MPlayer = nullptr;
    logMainHooks.killTheGame = [] { ++killed; };
    logMainHooks.leaveSession = [] {};
    killed = 0;
  }
  ~World() {
    logFields = fields, logMainHooks = main, logNetHooks = net, logNetCalls = calls;
    events.MPlayer = player;
    application = app;
  }
  static inline int32_t killed = 0;
};

std::vector<std::string> launched;
}  // namespace

// 0x00704070 with no registry (the hooks unset: no Zone client): nothing is launched, no box, the game is left.
TEST(lognet_bounds_zone_exit_with_no_registry) {
  World world;
  logNetHooks = LogNetHooks();
  logNetHooks.initWindowMode = [] {};
  DoExitToZone1();
  EXPECT(World::killed == 1);
}

// 0x00704070: a browser command with no quote and no dot, as long as its buffer, is scanned to its end and no further.
TEST(lognet_bounds_zone_exit_with_a_long_browser_command) {
  World world;
  launched.clear();
  logNetHooks = LogNetHooks();
  logNetHooks.initWindowMode = [] {};
  logNetHooks.registryKeyExists = [](const char*) { return 1; };
  logNetHooks.registryEnumValue = [](const char*, uint32_t, char* name, uint32_t* nameSize, uint32_t* type, uint8_t* data,
                                     uint32_t* dataSize) {
    std::memset(data, 'a', 98);
    data[98] = 0;
    name[0] = 0;
    *nameSize = 0;
    *dataSize = 99;
    *type = 1;
    return 0;
  };
  logNetHooks.createProcess = [](const char* application, const char* command, uint32_t* error) {
    launched.push_back(std::string(application) + "|" + command);
    *error = 2;
    return 0;
  };
  logNetHooks.messageBox = [](const char* text, const char*) { launched.push_back(text); };
  DoExitToZone1();
  EXPECT(World::killed == 1);
  EXPECT(launched.size() == 2);
  EXPECT(launched[0].size() > 98);
  EXPECT(launched[1] == "Unable to run Browser:  Error 2");
}

// 0x00704070: quotes and spaces all through the value, and a percent sign at its very end.
TEST(lognet_bounds_zone_exit_with_odd_browser_commands) {
  World world;
  for (const char* value : {"\"", "\"\"", "   ", ".", " . %", "x.exe %", "x.exe %1", "x.exe \"", "\"x\" \"y\" %1 z", "%"}) {
    launched.clear();
    static const char* current;
    current = value;
    logNetHooks = LogNetHooks();
    logNetHooks.initWindowMode = [] {};
    logNetHooks.registryKeyExists = [](const char*) { return 1; };
    logNetHooks.registryEnumValue = [](const char*, uint32_t, char* name, uint32_t* nameSize, uint32_t* type, uint8_t* data,
                                       uint32_t* dataSize) {
      std::strcpy(reinterpret_cast<char*>(data), current);
      name[0] = 0;
      *nameSize = 0;
      *dataSize = uint32_t(std::strlen(current) + 1);
      *type = 1;
      return 0;
    };
    logNetHooks.createProcess = [](const char* application, const char* command, uint32_t*) {
      launched.push_back(std::string(application) + "|" + command);
      return 1;
    };
    logNetHooks.messageBox = [](const char*, const char*) {};
    World::killed = 0;
    DoExitToZone1();
    EXPECT(World::killed == 1);
    EXPECT(launched.size() == 1);
  }
}

// 0x00704070: the game's key holds no value named P: the original asks for the next value for ever; this stops.
TEST(lognet_bounds_zone_exit_with_no_game_path) {
  World world;
  logNetHooks = LogNetHooks();
  logNetHooks.initWindowMode = [] {};
  logNetHooks.registryKeyExists = [](const char*) { return 0; };
  logNetHooks.registryEnumValue = [](const char* key, uint32_t, char* name, uint32_t*, uint32_t*, uint8_t*, uint32_t*) {
    if (std::strstr(key, "CLASSES") != nullptr) return 6;
    std::strcpy(name, "Language");
    return 0;
  };
  logNetHooks.registryEnumValue = [](const char* key, uint32_t index, char* name, uint32_t*, uint32_t*, uint8_t*, uint32_t*) {
    if (std::strstr(key, "CLASSES") != nullptr) return 6;
    if (index > 3) return 259;
    std::strcpy(name, "Language");
    return 0;
  };
  DoExitToZone1();
  EXPECT(World::killed == 1);
}

// 0x00704810: the launch of mplaynow.exe answers yes: the game is left; no for the dialog is the differential test's.
TEST(lognet_bounds_mplay_launch) {
  World world;
  logNetHooks.launchMPlayNow = []() -> int32_t { return 1; };
  DoExitToMplayer();
  EXPECT(World::killed == 1);
}

// 0x00703b30 to 0x00703c90, 0x00703690, 0x00703810: no MPlayer, no session manager, no screens.
TEST(lognet_bounds_connect_calls_without_a_network) {
  World world;
  logNetCalls.connectIPX = [](SessionManager*) { EXPECT(false); };
  logNetCalls.connectTCP = [](SessionManager*, const char*) { EXPECT(false); };
  CallDoTheIPXThang(0);
  CallDoTheTCPThang(0);
  EXPECT(World::killed == 0);
}

// 0x00705be0, 0x00705ae0, 0x00705a70, 0x00705d30, 0x00705f00, 0x00705fb0, 0x00706020: the event routines on screens without
// elements, with no MPlayer.
TEST(lognet_bounds_handlers_without_elements) {
  World world;
  alignas(16) static char block[sizeof(GenericScreen)];
  std::memset(block, 0, sizeof block);
  aObject* screen = reinterpret_cast<aObject*>(block);
  aEvent event;
  for (int32_t type : {0x13, 0x1e, 10, 1}) {
    event.type = type;
    for (uint32_t w = 0; w < 9; ++w) {
      event.wParam = w;
      LanScreenHandleEvent(screen, &event);
      SerialScreenHandleEvent(screen, &event);
      ModemScreenHandleEvent(screen, &event);
    }
  }
  EXPECT(true);
}
