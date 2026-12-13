// MC1-266: the solo menus' guards (logistics/logmain.cpp, docs/fixes.md LogMainHooks): where the original reads past the
// preferences screen's elements or calls through a screen, slider, dialog or mission that is not there. Under the address
// sanitizer, a read or write past our memory fails the run. The differential test (tests/differential/test_logistics_menu.py)
// has the same functions against the original.
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <new>

#include "check.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "Sound/soundsys.h"

namespace {
namespace fs = std::filesystem;

struct World {
  fs::path before = fs::current_path();
  const LogisticsFields fields = logFields;
  const LogMainHooks main = logMainHooks;
  const LogStartHooks start = logStartHooks;
  const BriefingScreenHooks brief = briefingScreenHooks;
  Mission* mission = events.mission;
  aSystem* app = application;
  SoundSystem* sound = soundSystem;
  const int32_t difficulty = GameDifficulty;
  int32_t calls = 0;
  explicit World(const char* name) {
    const fs::path root = fs::path(MCG_TEST_TMP) / name;
    fs::remove_all(root);
    fs::create_directories(root / "data" / "tiles");
    std::FILE* pak = std::fopen((root / "data" / "tiles" / "gtiles90.pak").string().c_str(), "wb");
    std::fclose(pak);
    fs::current_path(root);
    if (application == nullptr) application = new aSystem;
    if (soundSystem == nullptr) soundSystem = new SoundSystem;
    logFields = LogisticsFields{};
    logMainHooks.stopDigitalMusic = []() {};
    logMainHooks.playDigitalMusic = [](int32_t, bool) {};
    logMainHooks.playPilotSpeech = [](const char*, int32_t) {};
    logMainHooks.gammaCorrect = [](int32_t) {};
    logStartHooks.checkRegistryVersion = []() { return true; };
    briefingScreenHooks.setUpMainScreen = [](int32_t) {};
    briefingScreenHooks.setUpPurchaseScreen = [](int32_t) {};
    briefingScreenHooks.setUpRepairScreen = [](int32_t) {};
    briefingScreenHooks.setUpBriefingScreen = [](int32_t) {};
  }
  ~World() {
    fs::current_path(before);
    logFields = fields, logMainHooks = main, logStartHooks = start, briefingScreenHooks = brief;
    events.mission = mission;
    application = app, soundSystem = sound;
    GameDifficulty = difficulty;
  }
};
}  // namespace

// 0x007021f0: the screen's sliders and difficulty buttons are elements 3 to 6 and 8 to 10 of its array.
TEST(logmain_bounds_preferences_without_their_elements) {
  World world("logmain_prefs");
  ShowPreferences();
  EXPECT(logFields.screenState == 9);
  alignas(GenericScreen) static char block[sizeof(GenericScreen)];
  GenericScreen& screen = *::new (block) GenericScreen;
  logFields.fileScreenC = &screen;
  ShowPreferences();
  aObject* few[5] = {};
  screen.elements = few;
  screen.numElements = 5;
  for (int32_t difficulty = 0; difficulty < 3; ++difficulty) {
    GameDifficulty = difficulty;
    ShowPreferences();
  }
  EasyToggle();
  EXPECT(GameDifficulty == 0);
  RegularToggle();
  EXPECT(GameDifficulty == 1);
  HardToggle();
  EXPECT(GameDifficulty == 2);
  screen.elements = nullptr;
  screen.numElements = 0;
  logFields.fileScreenC = nullptr;
}

// 0x00706090 to 0x00706130: a slider's event with no slider.
TEST(logmain_bounds_sliders_without_a_slider) {
  World world("logmain_sliders");
  aEvent event;
  event.type = EVENT_LEFT_UP;
  SlideScreenBrightness(nullptr, &event);
  SlideMusicVolume(nullptr, &event);
  SlideRadioVolume(nullptr, &event);
  SlideFXVolume(nullptr, &event);
  SlideMusicVolume(nullptr, nullptr);
  EXPECT(true);
}

// 0x00702890, 0x00702bd0, 0x007062d0: the cinema's replay with no mission or main screen; the exit's dialog with none.
TEST(logmain_bounds_cinema_and_exit_without_their_objects) {
  World world("logmain_cinema");
  events.mission = nullptr;
  ReplayCinema();
  logFields.missionNumber = 0;
  ReturnToGame();
  CheckExit();
  EXPECT(nextGameState == 10);
}

// MC1-267: the save and load screens' callbacks (0x00702c50 to 0x007034c0): where the original reads a file list's names at a
// selection that is not there (no screen, no pane, nothing selected, a selection past the count), these return.
TEST(logmain_bounds_file_callbacks_without_a_list) {
  World world("logmain_files_none");
  logFields.fileScreenA = nullptr;
  logFields.fileScreenB = nullptr;
  logFields.currentScreen = nullptr;
  LoadGame();
  LoadMPGame();
  SaveGameCallback();
  ClearForSaveGameCallback();
  SaveGame();
  DeleteCallbackTrue();
  DeleteCallbackFalse();
  DeleteGame();
  EXPECT(true);
}

TEST(logmain_bounds_file_callbacks_with_nothing_chosen) {
  World world("logmain_files_unchosen");
  alignas(GenericScreen) static char screenBlocks[2][sizeof(GenericScreen)];
  alignas(FileScrollPane) static char paneBlocks[2][sizeof(FileScrollPane)];
  GenericScreen* screens[2];
  FileScrollPane* panes[2];
  char one[] = "one";
  char two[] = "two";
  char* names[2] = {one, two};
  for (int32_t k = 0; k < 2; ++k) {
    screens[k] = ::new (screenBlocks[k]) GenericScreen;
    panes[k] = ::new (paneBlocks[k]) FileScrollPane;
    screens[k]->filePane = panes[k];
    panes[k]->names = names;
    panes[k]->nameEdit = nullptr;
    panes[k]->directory = nullptr;
  }
  logFields.fileScreenA = screens[0];
  logFields.fileScreenB = screens[1];
  const int32_t cases[][2] = {{-1, 2}, {2, 2}, {5, 2}, {0, 0}, {-7, 0}};
  for (const auto& c : cases) {
    for (int32_t k = 0; k < 2; ++k) {
      panes[k]->selected = c[0];
      panes[k]->count = c[1];
    }
    for (aObject* shown : {static_cast<aObject*>(screens[0]), static_cast<aObject*>(screens[1])}) {
      logFields.currentScreen = shown;
      LoadGame();
      LoadMPGame();
      ClearForSaveGameCallback();
      SaveGame();
      DeleteCallbackTrue();
      DeleteCallbackFalse();
      DeleteGame();
    }
  }
  aEvent event;
  event.type = 0x1d;
  LoadSaveScreenHandleEvent(screens[0], &event);
  event.type = 0x1e;
  event.wParam = 9;
  LoadSaveScreenHandleEvent(screens[0], &event);
  event.wParam = 5;
  LoadSaveScreenHandleEvent(screens[0], &event);
  EXPECT(true);
  logFields.fileScreenA = nullptr;
  logFields.fileScreenB = nullptr;
  logFields.currentScreen = nullptr;
}
