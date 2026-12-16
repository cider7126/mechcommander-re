// HonorB.cpp (docs/startup.md, MC1-191): systemInit's reading of system.cfg and prefs.cfg, the CD check, killTheGame,
// and where a long or short path would run past its buffer (FIX (A), docs/fixes.md). Under the address sanitizer, a
// read or write past our memory fails the run.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "HonorB.h"
#include "Vfx/sprites.h"
#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Lib/ffile.h"
#include "Camera/camlist.h"
#include "Color/Color.h"
#include "abl/ablgen.h"
#include "Lib/writefolder.h"
#include "Object/objtype.h"
#include "Sound/soundsys.h"
#include "Terrain/terrtxm.h"
#include "check.h"
#include "gui/asystem.h"
#include "gui/display.h"
#include "gui/events.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"
#include "network/multplyr.h"

namespace fs = std::filesystem;

namespace {

struct PathBuffer {
  const char* name;
  char* buffer;
};

PathBuffer buffers[] = {{"savePath", savePath},      {"terrainPath", terrainPath}, {"palettePath", palettePath},
                        {"artPath", artPath},        {"fontPath", fontPath},       {"soundPath", soundPath},
                        {"spritePath", spritePath},  {"shapesPath", shapesPath},   {"objectPath", objectPath},
                        {"missionPath", missionPath}, {"warriorPath", warriorPath}, {"profilePath", profilePath},
                        {"cameraPath", cameraPath},  {"tilePath", tilePath},       {"tile90Path", tile90Path},
                        {"interfacePath", interfacePath}, {"moviePath", moviePath}, {"missionName", missionName},
                        {"CDsoundPath", CDsoundPath}, {"CDspritePath", CDspritePath}, {"CDmoviePath", CDmoviePath}};

// The application and every global systemInit writes, put back at the end.
struct Saved {
  aSystem* app = application;
  aSystem* made = nullptr;
  AssertHooks asserts = assertHooks;
  HonorBHooks honor = honorBHooks;
  int32_t gFullScreen = shell.gFullScreen, mode = shell.displayMode, width = shell.displayWidth,
          height = shell.displayHeight;
  int32_t sound = useSound, music = useMusic, language = languageOffset, difficulty = GameDifficulty;
  int32_t musicVolume = MusicVolume, radio = RadioVolume, sfx = SFXVolume;
  int32_t use90 = use90PixelSprite, only45 = only45Pixel, f32 = force32MB, f16 = force16MB;
  char paths[22][80], temp[80];
  FastFile** files = fastFiles;
  int32_t numFiles = numFastFiles, maxFiles = maxFastFiles;
  Saved() {
    if (application == nullptr) application = made = new aSystem;
    for (int i = 0; i < 21; ++i) std::memcpy(paths[i], buffers[i].buffer, 80);
    std::memcpy(temp, saveTempPath, 80);
  }
  ~Saved() {
    delete made;
    application = app;
    assertHooks = asserts;
    honorBHooks = honor;
    shell.gFullScreen = gFullScreen;
    shell.displayMode = mode;
    shell.displayWidth = width;
    shell.displayHeight = height;
    useSound = sound;
    useMusic = music;
    languageOffset = language;
    GameDifficulty = difficulty;
    MusicVolume = musicVolume;
    RadioVolume = radio;
    SFXVolume = sfx;
    use90PixelSprite = use90;
    only45Pixel = only45;
    force32MB = f32;
    force16MB = f16;
    for (int i = 0; i < 21; ++i) std::memcpy(buffers[i].buffer, paths[i], 80);
    std::memcpy(saveTempPath, temp, 80);
    fastFiles = files;
    numFastFiles = numFiles;
    maxFastFiles = maxFiles;
    setWriteFolder("");
  }
};

std::vector<std::string> reports;  // each Fatal's text
int exits = 0;                     // exitGame's calls
std::vector<std::string> boxes;    // each message box's text
int boxAnswer = 2;
int boxCalls = 0;

void catchReports() {
  reports.clear();
  boxes.clear();
  boxCalls = 0;
  boxAnswer = 2;
  exits = 0;
  assertHooks.stopMovies = [] {};
  assertHooks.symbolFromAddress = [](uint32_t) { return ""; };
  assertHooks.locationFromAddress = [](uint32_t) { return ""; };
  assertHooks.captureAddress = []() -> uint32_t { return 0; };
  assertHooks.initStackWalk = [] {};
  assertHooks.walkStack = []() -> uint32_t { return 0; };
  assertHooks.processorDetails = [](FixedLengthString&) {};
  assertHooks.machineDetails = [](FixedLengthString&) {};
  assertHooks.gameDetails = [](FixedLengthString&) {};
  assertHooks.showDialog = [](const char* report, uint32_t) {
    reports.push_back(report);
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
  assertHooks.hideCursor = [] {};
  assertHooks.exitGame = [](int) { exits++; };
  assertHooks.debugBreak = [] {};
  honorBHooks.messageBox = [](const char* text, const char*, uint32_t) -> int32_t {
    boxes.push_back(text);
    boxCalls++;
    return boxAnswer;
  };
}

void write(const fs::path& file, const std::string& text) {
  fs::create_directories(file.parent_path());
  std::string crlf;
  for (char c : text) {
    if (c == '\n') crlf += '\r';
    crlf += c;
  }
  std::ofstream(file, std::ios::binary) << crlf;
}

std::string systemCfg(const std::string& paths, const std::string& extra = "") {
  return "FITini\n\n[UseSound]\n\n[UseMusic]\n\n[ABL]\nul SymbolTableHeapSize = 1023999\nul StackHeapSize = 511999\n"
         "ul CodeHeapSize = 307199\nul RunTimeStackSize = 20479\nul MaxCodeBlockSize = 51199\n"
         "ul MaxRegisteredModules = 201\nul MaxStaticVariables = 1001\nl MaxWatchesPerModule = 21\n"
         "l MaxBreakPointsPerModule = 22\nul DebuggerEnabled = 0\nul IncludeDebugInfo = 1\n\n"
         "[systemHeap]\nul systemHeapSize=4095999\nul guiHeapSize=3095999\nul logisticsHeapSize=16777215\n\n"
         "[systemPaths]\n" + paths + "\n" + extra + "FITend\n";
}

const char* const kNames[] = {"savePath",    "terrainPath", "palettePath", "artPath",     "fontPath",
                              "soundPath",   "spritePath",  "shapesPath",  "objectPath",  "missionPath",
                              "warriorPath", "profilePath", "cameraPath",  "tilePath",    "tile90Path",
                              "interfacePath", "moviePath", "missionName", "CDsoundPath", "CDspritePath",
                              "CDmoviePath"};

std::string pathLines(const std::string& value) {
  std::string text;
  for (const char* n : kNames) text += std::string("st ") + n + " = \"" + value + "\"\n";
  return text;
}

// A folder with the two configs, the working folder, and a write folder beside it.
struct Folder {
  fs::path before = fs::current_path();
  fs::path dir;
  Folder(const char* name, const std::string& system, const std::string& prefs) {
    dir = fs::path(MCG_TEST_TMP) / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    write(dir / "system.cfg", system);
    write(dir / "prefs.cfg", prefs);
    fs::current_path(dir);
    setWriteFolder((dir / "write").string());
    fs::create_directories(dir / "write");
  }
  ~Folder() {
    fs::current_path(before);
    setWriteFolder("");
  }
};

}  // namespace

// The settings systemInit reads (0x007590d0): every path, heap size, ABL setting, the sounds' switches and each
// preference, in a folder of its own, with what the original does for a key the file lacks.
TEST(honorb_system_init_reads_the_settings) {
  Saved saved;
  catchReports();
  Folder f("honorb_settings", systemCfg(pathLines("data\\x\\")),
           "FITini\n\n[MechCommander]\nb PaletteCycle = T\nb DirectDraw = T\nb Use90Pixel = t\nb Force45Pixel = f\n"
           "l Resolution = 2\nl Language = 3\nl Difficulty = 2\nl Gamma = 5\nl Brightness = 7\nl MusicVolume = 11\n"
           "l RadioVolume = 12\nl SFXVolume = 13\nb Force32Mb = t\nb Force16Mb = f\n\nFITend\n");
  systemInit();
  EXPECT(reports.empty());
  EXPECT(systemHeapSize == 4095999);
  EXPECT(guiHeapSize == 3095999);
  EXPECT(LogisticsHeapSize == 16777215);
  EXPECT(AblSymbolTableHeapSize == 1023999);
  EXPECT(AblStackHeapSize == 511999);
  EXPECT(AblCodeHeapSize == 307199);
  EXPECT(AblRunTimeStackSize == 20479);
  EXPECT(AblMaxCodeBlockSize == 51199);
  EXPECT(AblMaxRegisteredModules == 201);
  EXPECT(AblMaxStaticVariables == 1001);
  EXPECT(MaxWatchesPerModule == 21);
  EXPECT(MaxBreakPointsPerModule == 22);
  EXPECT(AblDebuggerEnabled == 0);
  EXPECT(AblIncludeDebugInfo == 1);
  EXPECT(useSound == 1 && useMusic == 1);
  EXPECT(std::strcmp(savePath, "data\\x\\") == 0);
  EXPECT(std::strcmp(saveTempPath, "data\\x\\temp\\") == 0);
  EXPECT(std::strcmp(terrainPath, "data\\x\\") == 0);
  EXPECT(std::strcmp(CDmoviePath, "data\\x\\") == 0);
  EXPECT(application->field4c8 != 0);
  EXPECT(application->gamma == 7);  // Brightness reads last
  EXPECT(shell.gFullScreen == 1);
  EXPECT(shell.displayMode == 2 && shell.displayWidth == 0x400 && shell.displayHeight == 0x300);
  EXPECT(languageOffset == 3);
  EXPECT(GameDifficulty == 2);
  EXPECT(MusicVolume == 11 && RadioVolume == 12 && SFXVolume == 13);
  EXPECT(force32MB != 0 && force16MB == 0);
  EXPECT(use90PixelSprite != 0 && only45Pixel == 0);
  // FIX (A): the temp folder is made in the write folder (docs/fixes.md: systemInit).
  EXPECT(fs::exists(f.dir / "write" / "data" / "x" / "temp"));
  EXPECT(numFastFiles == 0 && maxFastFiles == 0);
}

// The keys prefs.cfg lacks take the original's defaults (0x00759a5b to 0x00759af6).
TEST(honorb_system_init_defaults) {
  Saved saved;
  catchReports();
  languageOffset = 9;
  GameDifficulty = 9;
  MusicVolume = RadioVolume = SFXVolume = 9;
  application->gamma = 9;
  use90PixelSprite = 1;
  only45Pixel = 1;
  force32MB = force16MB = 1;
  Folder f("honorb_defaults", systemCfg(pathLines("data\\x\\")), "FITini\n\n[MechCommander]\n\nFITend\n");
  systemInit();
  EXPECT(reports.empty());
  EXPECT(languageOffset == 0);
  EXPECT(GameDifficulty == 1);
  EXPECT(MusicVolume == 0x40 && RadioVolume == 0x40 && SFXVolume == 0x60);
  EXPECT(application->gamma == 0);
  EXPECT(application->field4c8 == 0);
  EXPECT(shell.gFullScreen == 0);
  // No Use90Pixel and no Force45Pixel: neither sprite size is chosen, so the 45-pixel one is.
  EXPECT(use90PixelSprite == 0 && only45Pixel == 1);
  EXPECT(force32MB == 0 && force16MB == 0);
}

// 90-pixel and 45-pixel sprites both asked for: 45 wins; 32 MB and 16 MB both: 16 wins (0x00759935, 0x00759989).
TEST(honorb_system_init_the_conflicting_switches) {
  Saved saved;
  catchReports();
  Folder f("honorb_switches", systemCfg(pathLines("data\\x\\")),
           "FITini\n\n[MechCommander]\nb Use90Pixel = t\nb Force45Pixel = t\nb Force32Mb = t\nb Force16Mb = t\n\nFITend\n");
  systemInit();
  EXPECT(use90PixelSprite == 0 && only45Pixel != 0);
  EXPECT(force16MB != 0 && force32MB == 0);
}

// Without prefs.cfg, the MechCommander block, or system.cfg's blocks: Fatal's text each time, and the settings kept.
TEST(honorb_system_init_missing_pieces) {
  Saved saved;
  catchReports();
  {
    Folder f("honorb_noprefs", systemCfg(pathLines("data\\x\\")), "");
    fs::remove(f.dir / "prefs.cfg");
    systemInit();
    EXPECT(!reports.empty() && reports.back().find("Could not open prefs.cfg.") != std::string::npos);
  }
  reports.clear();
  {
    Folder f("honorb_noblock", systemCfg(pathLines("data\\x\\")), "FITini\n\n[Other]\n\nFITend\n");
    systemInit();
    EXPECT(reports.size() == 1 && reports[0].find("Could not find MechCommander Prefs.") != std::string::npos);
  }
  reports.clear();
  {
    // No ABL, systemHeap or systemPaths blocks at all.
    Folder f("honorb_nosystem", "FITini\n\nFITend\n", "FITini\n\n[MechCommander]\n\nFITend\n");
    systemInit();
    int found = 0;
    for (const auto& r : reports) {
      if (r.find("Unable to find ABL settings.") != std::string::npos) found++;
      if (r.find("Could not find systemHeap.  Using Defaults.") != std::string::npos) found++;
      if (r.find("Could not find systemPaths.  Using Defaults.") != std::string::npos) found++;
    }
    EXPECT(found == 3);
  }
  reports.clear();
  {
    // A key missing from systemPaths: its own message, the others read.
    std::string paths = pathLines("data\\x\\");
    paths.erase(paths.find("st tilePath = "), std::string("st tilePath = \"data\\x\\\"\n").size());
    Folder f("honorb_nokey", systemCfg(paths), "FITini\n\n[MechCommander]\n\nFITend\n");
    systemInit();
    bool found = false;
    for (const auto& r : reports) found |= r.find("Could not find tile path") != std::string::npos;
    EXPECT(found);
    EXPECT(std::strcmp(tile90Path, "data\\x\\") == 0);
  }
}

// FIX (A): every path is kept to its 80 bytes: a savePath of 79 characters, and a drive with nothing after it, which
// the original's sprintf and its drive letters write past (docs/fixes.md: systemInit, checkForCDInDrive).
TEST(honorb_system_init_long_paths) {
  Saved saved;
  catchReports();
  std::string longPath(79, 'a');
  Folder f("honorb_long", systemCfg(pathLines(longPath)), "FITini\n\n[MechCommander]\n\nFITend\n");
  systemInit();
  EXPECT(std::strlen(savePath) == 79);
  EXPECT(std::strlen(saveTempPath) <= 79);
  EXPECT(std::strncmp(saveTempPath, longPath.c_str(), 79) == 0);
  for (const auto& b : buffers) EXPECT(std::strlen(b.buffer) <= 79);
}

// The CD check (0x00758da0): none for 0, the player's game folder for the disc.
TEST(honorb_cd_check) {
  Saved saved;
  catchReports();
  Folder f("honorb_cd", systemCfg(pathLines("D:\\data\\x\\")), "FITini\n\n[MechCommander]\n\nFITend\n");
  EXPECT(checkForCDInDrive(0, false));
  EXPECT(boxCalls == 0);
  // No gtiles90.pak: the dialog; Cancel with no exit allowed is false.
  boxCalls = 0;
  boxes.clear();
  boxAnswer = 2;
  EXPECT(!checkForCDInDrive(1, false));
  EXPECT(boxCalls == 1);
  EXPECT(exits == 0);
  // Cancel with the exit allowed ends the program.
  EXPECT(!checkForCDInDrive(1, true));
  EXPECT(exits == 1);
  // With the file, the paths that name a drive name the folder instead.
  write(f.dir / "data" / "tiles" / "gtiles90.pak", "x");
  systemInit();
  boxCalls = 0;
  EXPECT(checkForCDInDrive(1, false));
  EXPECT(boxCalls == 0);
  EXPECT(std::strcmp(CDmoviePath, "data\\x\\") == 0);
  EXPECT(std::strcmp(CDspritePath, "data\\x\\") == 0);
  EXPECT(std::strcmp(CDsoundPath, "data\\x\\") == 0);
  // Retry, then found.
  boxAnswer = 4;
  boxCalls = 0;
  fs::remove(f.dir / "data" / "tiles" / "gtiles90.pak");
  struct Later {
    static int32_t box(const char*, const char*, uint32_t) {
      write(fs::current_path() / "data" / "tiles" / "gtiles90.pak", "x");
      boxCalls++;
      return 4;
    }
  };
  honorBHooks.messageBox = Later::box;
  EXPECT(checkForCDInDrive(1, false));
  EXPECT(boxCalls == 1);
}

// A drive and nothing else in a path (the original writes the drive letter over its first byte; ours cuts it to an
// empty path), and the paths without one stay.
TEST(honorb_cd_check_short_drive_paths) {
  Saved saved;
  catchReports();
  Folder f("honorb_cdshort", systemCfg(pathLines("D:")), "FITini\n\n[MechCommander]\n\nFITend\n");
  write(f.dir / "data" / "tiles" / "gtiles90.pak", "x");
  systemInit();
  for (const auto& b : buffers)  // missionName is no path: the original's list lacks it
    EXPECT(std::strcmp(b.buffer, std::strcmp(b.name, "missionName") == 0 ? "D:" : "") == 0);
  EXPECT(std::strcmp(saveTempPath, "temp\\") == 0);
  std::strcpy(CDmoviePath, "D");
  std::strcpy(CDsoundPath, "X:\\data\\");
  EXPECT(checkForCDInDrive(1, false));
  EXPECT(std::strcmp(CDmoviePath, "D") == 0);
  EXPECT(std::strcmp(CDsoundPath, "data\\") == 0);
}

// killTheGame (0x00758d50): through the exit hook, MPlayer deleted through its seam.
TEST(honorb_kill_the_game) {
  Saved saved;
  catchReports();
  static int deleted = 0;
  static void* seen = nullptr;
  deleted = 0;
  const MultiPlayerHooks savedHooks = multiPlayerHooks;
  multiPlayerHooks.deleteMultiPlayer = [](MultiPlayer* net) {
    deleted++;
    seen = net;
  };
  MultiPlayer marker;
  events.MPlayer = &marker;
  killTheGame();
  EXPECT(deleted == 1 && seen == &marker);
  EXPECT(events.MPlayer == nullptr);
  EXPECT(exits == 1);
  deleted = 0;
  killTheGame();
  EXPECT(deleted == 0 && exits == 2);
  multiPlayerHooks = savedHooks;
}

// cycleColors 0x006b3f54: the cycle runs when cycleLength * 1000 is below the time since the last one, or unordered
// (C0), so a NaN cycleLength cycles every call. A cycle reads the clock a second time (0x006b3f61).
TEST(honorb_cycle_colors_nan_length_cycles) {
  Saved saved;
  static uint32_t now = 0;
  static int32_t reads = 0;
  const auto clock = display.tickCount;
  display.tickCount = [] {
    reads++;
    return now;
  };
  Scenario scenario;
  Scenario* const scenarioBefore = events.scenario;
  events.scenario = &scenario;
  const int32_t field = application->field4c8;
  application->field4c8 = 0;
  now = 5000;
  scenario.cycleLength = -1.0f;
  cycleColors();  // -1000 below any elapsed time: the last cycle at 5000
  const auto cycled = [](float length, uint32_t at) {
    reads = 0;
    now = at;
    events.scenario->cycleLength = length;
    cycleColors();
    return reads == 2;
  };
  EXPECT(!cycled(0.5f, 5400));          // 500 not below 400
  EXPECT(!cycled(0.5f, 5500));          // 500 not below 500
  EXPECT(cycled(0.5f, 5501));           // 500 below 501: the last cycle at 5501
  EXPECT(!cycled(0.5f, 5501));          // 500 not below 0
  EXPECT(cycled(std::nanf(""), 5501));  // unordered
  EXPECT(cycled(std::nanf(""), 5501));
  application->field4c8 = field;
  events.scenario = scenarioBefore;
  display.tickCount = clock;
}

// InitAlphaLookup 0x006b534f, 0x006b5363, 0x006b5436, 0x006b5445: the source and destination tests against zero are
// C3 only, so NaN ones count as zero: a 255 color is refused, and the row blends as 255 / (255 - color).
TEST(alpha_lookup_nan_factors_count_as_zero) {
  Saved saved;
  catchReports();
  const std::vector<uint8_t> table(AlphaTable, AlphaTable + sizeof AlphaTable),
      special(SpecialColor, SpecialColor + sizeof SpecialColor);
  const fs::path dir = fs::temp_directory_path() / "mcg_alpha_nan";
  fs::create_directories(dir);
  { std::ofstream(dir / "AlphaPal.ini") << "1 255 0 0 nan nan\n"; }
  const fs::path back = fs::current_path();
  fs::current_path(dir);
  VFX_RGB palette[256];
  for (int i = 0; i < 256; ++i) palette[i] = {uint8_t(i / 4), uint8_t(63 - i / 4), uint8_t((i * 7) & 63)};
  InitAlphaLookup(palette);
  fs::current_path(back);
  fs::remove_all(dir);
  bool refused = false;
  for (const std::string& r : reports) refused |= r.find("Source color cannot be 255") != std::string::npos;
  EXPECT(refused);
  EXPECT(SpecialColor[1] == 1);
  for (int j = 10; j < 0xf6; ++j) {
    const VFX_RGB& c = palette[j];
    EXPECT(AlphaTable[0x100 + j] == FindClosest(palette, 0, c.g, c.b));
  }
  std::memcpy(AlphaTable, table.data(), table.size());
  std::memcpy(SpecialColor, special.data(), special.size());
}
