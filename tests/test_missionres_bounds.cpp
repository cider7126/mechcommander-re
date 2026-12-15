// The mission results screen (docs/missionres.md) where the original reads or writes through address 0 or past its
// memory: the port's guards (FIX (A), docs/fixes.md), which the differential test keeps clear of. Each runs a case the
// original would take out of bounds; under the address sanitizer, a read or write past our memory fails the run.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

#include "iface/iface.h"
#include "Camera/viewwin.h"
#include "Color/Color.h"
#include "Engine/font.h"
#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "Object/mover.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "network/multplyr.h"
#include "Object/warrior.h"
#include "Object/objque.h"
#include "Sound/soundsys.h"
#include "check.h"
#include "crt/ftol.h"
#include "gui/afont.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/atimer.h"
#include "gui/events.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"

namespace {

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

// The GUI heap, the art file, the application and the screen window, every font a dot font, and every global the screen
// reads set to none.
struct World {
  std::vector<uint8_t> pixels = std::vector<uint8_t>(64 * 48, 0);
  std::vector<uint8_t> fontData = dotFont();
  aFont dots;
  GuiFonts savedFonts = guiFonts;
  aSystem* madeApp = nullptr;
  UserHeap* savedHeap = guiHeap;
  PacketFile* savedArt = artFile;
  aObject* screen = nullptr;
  Scenario* savedScenario = events.scenario;
  Team* savedHome = homeTeam;
  InterfaceObject* savedInterface = events.theInterface;
  void* savedMPlayer = events.MPlayer;
  TacticalMap* savedMap = Terrain::terrainTacticalMap;
  MultiPlayer network;
  Mission* savedMission = events.mission;
  AssertHooks savedAsserts = assertHooks;
  MissionResultsHooks savedHooks = missionResultsHooks;
  std::string dir;
  Mission mission;
  alignas(16) uint8_t paletteStorage[sizeof(Palette)] = {};  // (no constructor: it takes memory from the heaps)
  std::vector<uint8_t> haze = std::vector<uint8_t>(0x2000, 0x40);
  Palette* savedPalette = gamePalette;
  UserHeap cache, sys;
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;

  World() {
    dir = std::string(MCG_TEST_TMP) + "/missionres_bounds";
    std::filesystem::create_directories(dir);
    setWriteFolder(dir);
    assertHooks.stopMovies = [] {};
    assertHooks.symbolFromAddress = [](uint32_t) { return ""; };
    assertHooks.locationFromAddress = [](uint32_t) { return ""; };
    assertHooks.captureAddress = []() -> uint32_t { return 0; };
    assertHooks.initStackWalk = [] {};
    assertHooks.walkStack = []() -> uint32_t { return 0; };
    assertHooks.processorDetails = [](FixedLengthString&) {};
    assertHooks.machineDetails = [](FixedLengthString&) {};
    assertHooks.gameDetails = [](FixedLengthString&) {};
    assertHooks.hideCursor = [] {};
    assertHooks.showDialog = [](const char*, uint32_t) { assertState.errorReturn = ERROR_RETURN_IGNORE; };
    missionResultsHooks = MissionResultsHooks{};
    EXPECT(cache.init(0x40000, "missionres objects") == 0);
    EXPECT(sys.init(0x40000, "missionres system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    guiHeap = new UserHeap;
    guiHeap->init(0x100000, "GuiHeap");
    artFile = new PacketFile;
    EXPECT(artFile->open((std::string(MCG_GAME_DIR) + "/install/data/art/ART.PAK").c_str()) == 0);
    if (application == nullptr) application = madeApp = new aSystem;
    application->screenWidth = 64;
    application->screenHeight = 48;
    screenPort = new aPort;
    screenPort->init(64, 48);
    screenPort->bitmap()->buffer = pixels.data();
    application->timerManager = new aTimerManager;
    application->timerManager->Init();
    screen = new aObject;
    EXPECT(screen->init(0, 0, 64, 48, nullptr) == 0);
    events.screenWindow = screen;
    dots.data = fontData.data();
    for (int i = 0; i < 256; ++i) dots.colors[i] = uint8_t(i);
    aFont** f = &guiFonts.systemFont;
    for (int k = 0; k < 27; ++k) f[k] = &dots;
    events.scenario = nullptr, homeTeam = nullptr, events.theInterface = nullptr, events.MPlayer = nullptr;
    Terrain::terrainTacticalMap = nullptr;
    events.mission = &mission;
    Palette* palette = reinterpret_cast<Palette*>(paletteStorage);
    palette->numBitmapHazeLevels = 6, palette->hazePaletteOffset = 0x300, palette->fadeTables = haze.data();
    gamePalette = palette;
  }
  ~World() {
    events.mission = savedMission;
    gamePalette = savedPalette;
    events.scenario = savedScenario, homeTeam = savedHome, events.theInterface = savedInterface;
    events.MPlayer = savedMPlayer;
    Terrain::terrainTacticalMap = savedMap;
    guiFonts = savedFonts;
    missionResultsHooks = savedHooks;
    assertHooks = savedAsserts;
    events.screenWindow = nullptr;
    application->timerManager->destroy();
    aTimerManager::operator delete(application->timerManager);
    application->timerManager = nullptr;
    application->numCallbacks = 0;
    screenPort->bitmap()->buffer = nullptr;
    screenPort->destroy();
    delete screenPort;
    screenPort = nullptr;
    artFile->close();
    delete artFile;
    artFile = savedArt;
    guiHeap->destroy();
    delete guiHeap;
    guiHeap = savedHeap;
    objectCache = savedCache, systemHeap = savedSystem;
    cache.destroy();
    sys.destroy();
    if (madeApp != nullptr) {
      delete madeApp;
      application = nullptr;
    }
  }
};

MissionResultsScreen* newScreen(World& w) {
  auto* s = new MissionResultsScreen;
  EXPECT(s->aObject::init(0x28, 0xf, 0x230, 0x1bc, nullptr) == 0);
  w.screen->addChild(s);
  w.mission.resultsScreen = s;
  s->skip = 1;
  return s;
}
void freeScreen(World& w, MissionResultsScreen* s) {
  s->ended = 1;
  s->text = nullptr;
  s->donePort = s->failedPort = s->port4c4 = nullptr;
  s->moveOn = nullptr;
  s->pilotSwitch = nullptr;
  w.screen->removeChild(s);
  s->destroy();
  delete s;
  w.mission.resultsScreen = nullptr;
}
// Every stage's draw, run until the stage counter is past the end (or a bound), as display would.
void runDraws(MissionResultsScreen* s) {
  for (int k = 0; k < 200 && s->stage < 8; ++k) {
    s->nextTick = 0;
    s->display();
  }
}

}  // namespace

// No scenario, no home team, no interface, no pilot table, no ports: every draw (the original reads through each).
TEST(missionres_nothing_set) {
  World w;
  for (int mp = 0; mp < 2; ++mp) {
    for (int solo = 0; solo < 2; ++solo) {
      for (int result = 0; result < 7; ++result) {
        events.MPlayer = mp ? &w.network : nullptr;
        Solo = solo;
        events.scenarioResult = uint32_t(result);
        auto* s = newScreen(w);
        s->pilots = nullptr, s->pilotCount = 3, s->skip = result & 1;
        runDraws(s);
        s->stage = 3, s->index = 0, s->drawObjectives();
        s->stage = 4, s->index = 0, s->drawPilots();
        s->stage = 4, s->index = 2, s->drawMPPilots(1);
        s->drawMPObjectives();
        s->drawRPs();
        s->drawStats();
        freeScreen(w, s);
      }
    }
  }
  events.MPlayer = nullptr;
  Solo = 0;
}

// An objective table of a count the scenario doesn't hold (index past the end), names with no end, every status and
// type, and a resource count that wants a long line.
TEST(missionres_objectives_long_and_counted_wrong) {
  World w;
  Scenario scenario;
  ScenarioObjective table[4];
  std::memset(table, 'A', sizeof table);
  for (int k = 0; k < 4; ++k) {
    table[k].type = uint32_t(1 + k % 3);
    table[k].status = uint32_t(k);
    table[k].resource = 2000000000;
    table[k].timer = 0.0f;
  }
  scenario.numObjectives = 9;  // five more than the table
  scenario.objectives = table;
  events.scenario = &scenario;
  for (int mp = 0; mp < 2; ++mp) {
    events.MPlayer = mp ? &w.network : nullptr;
    for (int result = 0; result < 7; ++result) {
      events.scenarioResult = uint32_t(result);
      auto* s = newScreen(w);
      s->donePort = new aPort;
      s->failedPort = new aPort;
      s->donePort->init(8, 8);
      s->failedPort->init(8, 8);
      for (int stage = 0; stage < 6; ++stage) {
        s->stage = stage, s->index = 0, s->objectiveHeader = 0, s->cursorY = 0x92;
        for (int k = 0; k < 12; ++k) s->drawObjectives();
        s->drawMPObjectives();
      }
      s->donePort->destroy(), s->failedPort->destroy();
      delete s->donePort, delete s->failedPort;
      s->donePort = s->failedPort = nullptr;
      freeScreen(w, s);
    }
  }
  events.MPlayer = nullptr;
  events.scenario = nullptr;
}

// A pilot table that counts more pilots than it holds, a pilot with no callsign, and a callsign with no end.
TEST(missionres_pilots_counted_wrong_and_long) {
  World w;
  auto* s = newScreen(w);
  std::vector<PilotRecord> records(3);
  std::memset(records.data(), 0, records.size() * sizeof(PilotRecord));
  auto* pilot = ::new MechWarrior;
  pilot->init();
  std::string longName(0x400, 'W');
  pilot->callsign = longName.data();
  pilot->rank = 9;  // past the ranks
  records[1].warrior = pilot;
  s->pilots = records.data();
  s->pilotCount = 3;
  for (int mp = 0; mp < 2; ++mp) {
    events.MPlayer = mp ? &w.network : nullptr;
    for (int k = 0; k < 4; ++k) {
      s->stage = 4, s->index = k, s->drawPilots();
      s->drawMPPilots(k & 1);
    }
  }
  events.MPlayer = nullptr;
  s->pilots = nullptr;
  s->pilotCount = 0;
  pilot->callsign = nullptr;
  freeScreen(w, s);
}

// The screen let go with its sound system, interface and mission all gone, and its keys and clicks with no text.
TEST(missionres_events_and_destroy_with_nothing) {
  World w;
  auto* s = newScreen(w);
  aEvent event{};
  event.type = EVENT_CHAR, event.key = 0x1b;
  s->handleEvent(&event);
  EXPECT(s->skip == 1);
  event.type = EVENT_TIMER, event.wParam = 4;
  s->handleEvent(&event);
  event.wParam = 10;
  events.mission = nullptr;
  s->handleEvent(&event);
  EXPECT(s->ended == 0);
  events.mission = &w.mission;
  freeScreen(w, s);
}

namespace {
// The pictures init and activate read by name: small TGAs (an 18-byte header, the palette, the pixels), in a folder that
// is the current one for as long as this lives, with artPath empty.
struct ArtFiles {
  std::filesystem::path saved = std::filesystem::current_path();
  explicit ArtFiles(const std::string& dir) {
    std::filesystem::create_directories(dir + "/art");
    std::filesystem::current_path(dir + "/art");
    for (const char* name : {"mr_bkgd.tga", "mrm_bkgd.tga", "mr_ms00.tga", "mr_ms01.tga", "mr_ms02.tga", "mr_mf00.tga",
                             "mr_mf01.tga", "mr_mf02.tga", "mrm_ms00.tga", "mrm_bkgd00.tga", "mrm_bkgd01.tga",
                             "guimr08.tga", "guimr07.tga", "mfddbg04.tga", "mfddbg05.tga"}) {
      const uint16_t w = 40, h = 20;
      std::vector<uint8_t> data(18 + 768 + size_t(w) * h, 0x21);
      std::fill(data.begin(), data.begin() + 18, uint8_t(0));
      data[1] = data[2] = 1, data[16] = 8;
      std::memcpy(&data[0xc], &w, 2);
      std::memcpy(&data[0xe], &h, 2);
      FILE* f = std::fopen(name, "wb");
      EXPECT(f != nullptr);
      if (f) {
        std::fwrite(data.data(), 1, data.size(), f);
        std::fclose(f);
      }
    }
    std::memset(artPath, 0, sizeof artPath);
  }
  ~ArtFiles() { std::filesystem::current_path(saved); }
};

struct Pilot {
  Mover mover;
  MechWarrior* warrior = nullptr;
  std::string callsign = "Ace";
  Pilot(Team* team, int alignment, int localId) {
    mover.objectClass = 2;
    mover.localMoverId = localId;
    mover.flags = 1;
    warrior = ::new MechWarrior;
    warrior->init();
    warrior->vehicle = &mover;
    warrior->team = team;
    warrior->alignment = int8_t(alignment);
    warrior->callsign = callsign.data();
  }
  ~Pilot() { warrior->callsign = nullptr, warrior->vehicle = nullptr, warrior->team = nullptr; }
};
}  // namespace

// The second pass over the warriors takes the home team's by team; the first counted them by alignment and mover id. A
// warrior on the home team of the other alignment, or with no mover id, is a record past the table the original
// allocated (its count is the first pass's): taken no more than counted.
TEST(missionres_activate_second_pass_takes_no_more_than_counted) {
  World w;
  ArtFiles art(w.dir);
  Team home;
  home.alignment = 1;
  homeTeam = &home;
  Pilot counted(&home, 1, 3), other(&home, -1, 4), nobody(&home, 1, -1);
  MechWarrior* table[4] = {nullptr, counted.warrior, other.warrior, nobody.warrior};
  Scenario scenario;
  scenario.numWarriors = 3;
  scenario.warriors = table;
  events.scenario = &scenario;
  events.scenarioResult = 5;
  Solo = 0;
  auto* s = new MissionResultsScreen;
  EXPECT(s->init() == 0);
  EXPECT(s->activate() == 0);
  EXPECT(s->pilotCount == 1);
  EXPECT(s->pilots != nullptr && s->pilots[0].warrior == counted.warrior);
  w.screen->removeChild(s);
  s->ended = 1;
  s->destroy();
  delete s;
  homeTeam = nullptr;
}

// No pilot is counted: a solo screen takes none, and the network screen's top pilot (the first record of a table of
// none, which the original reads) is left out.
TEST(missionres_activate_with_no_pilots_and_no_callsign) {
  World w;
  ArtFiles art(w.dir);
  Team home;
  home.alignment = 1;
  homeTeam = &home;
  events.scenario = nullptr;
  for (int network = 0; network < 2; ++network) {
    events.MPlayer = network ? &w.network : nullptr;
    events.scenarioResult = 3;
    auto* s = new MissionResultsScreen;
    EXPECT(s->init() == 0);
    EXPECT(s->activate() == 0);
    EXPECT(s->pilotCount == 0);
    w.screen->removeChild(s);
    s->ended = 1;
    s->destroy();
    delete s;
  }
  events.MPlayer = nullptr;
  Pilot nameless(&home, 1, 1);
  nameless.warrior->callsign = nullptr;  // the original reads the callsign's first three letters
  MechWarrior* table[2] = {nullptr, nameless.warrior};
  Scenario scenario;
  scenario.numWarriors = 1;
  scenario.warriors = table;
  events.scenario = &scenario;
  events.scenarioResult = 5;
  auto* s = new MissionResultsScreen;
  EXPECT(s->init() == 0);
  EXPECT(s->activate() == 0);
  EXPECT(s->pilotCount == 1);
  w.screen->removeChild(s);
  s->ended = 1;
  s->destroy();
  delete s;
  homeTeam = nullptr;
}

// ---- Mission (MC1-187, docs/mission.md): its guards (FIX (A), docs/fixes.md) where the original reads past its tables
// or through address 0, and its files in the write folder.
namespace {
// Mission's hooks put back and the game segment, the movie flags and the mission paths kept.
struct MissionSaved {
  MissionHooks hooks = missionHooks;
  int32_t segment = shell.globalGameSegment, escaped = shell.escapedSmackerMovie, cheats = events.cheatsOn;
  char path[80];
  char art[80];
  MissionSaved() {
    std::memcpy(path, missionPath, sizeof path);
    std::memcpy(art, artPath, sizeof art);
    missionHooks = MissionHooks{};
    missionHooks.driveType = [](const char*) { return uint32_t(3); };  // (no CD drive)
    shell.escapedSmackerMovie = 0;
  }
  ~MissionSaved() {
    missionHooks = hooks;
    shell.globalGameSegment = segment, shell.escapedSmackerMovie = escaped, events.cheatsOn = cheats;
    std::memcpy(missionPath, path, sizeof path);
    std::memcpy(artPath, art, sizeof art);
  }
};

void writeText(const std::string& name, const std::string& text) {
  FILE* f = std::fopen(name.c_str(), "wb");
  EXPECT(f != nullptr);
  if (f) {
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
  }
}

// A campaign file of three movies and four scenarios and its segment 1 (without the block named).
std::string campaignFit(const std::string& drop = "") {
  std::string t = "FITini\r\n";
  if (drop != "HeapInfo") t += "[HeapInfo]\r\nul HeapSize = 65536\r\n";
  if (drop != "Movies")
    t += "[Movies]\r\nul NumMovies = 3\r\nst Movie0 = \"m0\"\r\nst Movie1 = \"m1\"\r\nst Movie2 = \"m2\"\r\n";
  t += "[Scenarios]\r\nul NumScenarios = 4\r\nul LastScenario = 3\r\nst Scenario0 = \"s0\"\r\nst Scenario1 = \"s1\"\r\n"
       "st Scenario2 = \"s2\"\r\nst Scenario3 = \"s3\"\r\n";
  t += "[GameSegment1]\r\nul GameState = 10\r\nul SmackerMovieId = 1\r\nul ScenarioId = 2\r\nul NextGameState = 3\r\n";
  return t + "FITend\r\n";
}

// run's state 10 for the movie: the name the port gives an id past the table or a table let go is empty.
void playMovie(Mission& m, int32_t movie) {
  m.state = 10;
  m.movieId = movie;
  EXPECT(m.run() == 0);
  EXPECT(m.state == 8);
}
}  // namespace

// The movie's name with no table, an id past the table and a name not read (the original reads each through address
// 0 or past the table, then copies from there).
TEST(mission_movie_names_past_the_table) {
  World w;
  MissionSaved saved;
  Mission& m = w.mission;
  playMovie(m, 1);  // no table
  char* names[3] = {const_cast<char*>("m0"), nullptr, const_cast<char*>("m2")};
  m.movies = names;
  m.numMovies = 3;
  playMovie(m, 1);  // a name not read
  playMovie(m, 7);  // past the table
  playMovie(m, 2);
  m.movies = nullptr;
  m.numMovies = 0;
}

// A game segment's campaign read, then read again without its movies: the old heap let go takes the tables with it
// (the original keeps pointers into it), so the movies played after and after destroy have empty names.
TEST(mission_init_again_failed_then_destroy) {
  World w;
  MissionSaved saved;
  const std::string dir = w.dir + "/mission/";
  std::filesystem::create_directories(dir);
  writeText(dir + "camp.fit", campaignFit());
  writeText(dir + "camp2.fit", campaignFit("Movies"));
  const std::filesystem::path before = std::filesystem::current_path();
  std::filesystem::current_path(dir);  // (missionPath holds 80 bytes: empty, the files in the current folder)
  missionPath[0] = '\0';
  shell.globalGameSegment = 1;
  Mission& m = w.mission;
  m = Mission{};
  EXPECT(m.init(const_cast<char*>("camp")) == 0);
  EXPECT(m.state == 11 && m.movieId == 1 && m.scenarioId == 2 && m.numMovies == 3 && m.numScenarios == 4);
  EXPECT(std::strcmp(m.movies[1], "m1") == 0 && std::strcmp(m.scenarios[3], "s3") == 0);
  EXPECT(m.initAgain(const_cast<char*>("camp2")) != 0);  // no [Movies]: the new heap made, the tables gone
  EXPECT(m.movies == nullptr && m.scenarios == nullptr && m.heap != nullptr);
  playMovie(m, 1);
  m.destroy();
  EXPECT(m.movies == nullptr && m.scenarios == nullptr && m.heap == nullptr && m.file == nullptr);
  EXPECT(application->numCallbacks == 0);
  playMovie(m, 0);
  m = Mission{};
  EXPECT(m.init(const_cast<char*>("camp")) == 0);  // read, then let go: the tables go with the heap
  m.destroy();
  EXPECT(m.movies == nullptr && m.scenarios == nullptr);
  playMovie(m, 1);
  m = Mission{};
  std::filesystem::current_path(before);
}

// The window status: windows.tmp written in the write folder, then windows.fit in its place; read back, the palette
// window shown as it was.
TEST(mission_window_status_in_the_write_folder) {
  World w;
  MissionSaved saved;
  Font font;
  font.height = 8;
  Font* const savedLine = lineFont;
  lineFont = &font;
  aMainWindow* const savedHolder = mainHolder;
  mainHolder = new aMainWindow;
  EXPECT(mainHolder->init() == 0);
  static aObject* panel = nullptr;
  static aObject* palette = nullptr;
  panel = new aObject;
  palette = new aObject;
  EXPECT(panel->init(0, 0, 8, 8, nullptr) == 0 && palette->init(0, 0, 8, 8, nullptr) == 0);
  static InterfaceObject windowsInterface;
  alignas(TacticalMap) static unsigned char windowsMapStorage[sizeof(TacticalMap)];
  TacticalMap& windowsMap = *::new (windowsMapStorage) TacticalMap;  // (never destroyed: its fields only)
  windowsInterface.tacMap = &windowsMap;
  windowsMap.object798 = palette;
  InterfaceObject* const windowsSaved = events.theInterface;
  events.theInterface = &windowsInterface;
  const std::string fit = inWriteFolder("windows.fit"), tmp = inWriteFolder("windows.tmp");
  std::remove(fit.c_str());
  palette->ShowGUIWindow(1);
  w.mission.saveWindowStatus();
  EXPECT(std::filesystem::exists(fit) && !std::filesystem::exists(tmp));
  palette->ShowGUIWindow(0);
  w.mission.loadWindowStatus();
  EXPECT(palette->IsShowing() == 1);
  EXPECT(windowsMap.IsHidden() == 0);
  palette->ShowGUIWindow(0);
  w.mission.saveWindowStatus();
  palette->ShowGUIWindow(1);
  w.mission.loadWindowStatus();
  EXPECT(palette->IsShowing() == 0);
  std::remove(fit.c_str());
  palette->ShowGUIWindow(0);
  w.mission.loadWindowStatus();  // (no file: the palette window left as it is)
  EXPECT(palette->IsShowing() == 0);
  events.theInterface = nullptr;  // (no interface: nothing saved or set; FIX (A), docs/fixes.md)
  w.mission.saveWindowStatus();
  w.mission.loadWindowStatus();
  EXPECT(palette->IsShowing() == 0);
  std::remove(fit.c_str());
  for (aObject* o : {panel, palette}) {
    o->destroy();
    delete o;
  }
  windowsMap.object798 = nullptr;
  events.theInterface = windowsSaved;
  mainHolder->destroy();
  delete mainHolder;
  mainHolder = savedHolder;
  lineFont = savedLine;
}

// The results screen let go with a scenario up and no mission: no EndScenario (the original calls it through address
// 0), the pause still lifted.
TEST(mission_results_destroy_with_no_mission) {
  World w;
  MissionSaved saved;
  auto* s = newScreen(w);
  alignas(16) static uint8_t scenarioRoom[sizeof(Scenario)] = {};  // (never read: no EndScenario)
  events.scenario = reinterpret_cast<Scenario*>(scenarioRoom);
  events.mission = nullptr;
  events.gamePaused = 1;
  gameOver = 0;
  s->text = nullptr;
  s->donePort = s->failedPort = s->port4c4 = nullptr;
  s->moveOn = nullptr;
  s->pilotSwitch = nullptr;
  w.screen->removeChild(s);
  s->destroy();
  delete s;
  EXPECT(events.gamePaused == 0);
  events.scenario = nullptr;
  events.mission = &w.mission;
  w.mission.resultsScreen = nullptr;
}

// The demo's features screen (run's state 20): features.tga from artPath made the screen, then, done, let go.
TEST(mission_features_screen) {
  World w;
  MissionSaved saved;
  ArtFiles art(w.dir);
  const uint16_t width = 640, height = 480;
  std::vector<uint8_t> tga(18 + 768 + size_t(width) * height, 0x11);
  std::fill(tga.begin(), tga.begin() + 18, uint8_t(0));
  tga[1] = tga[2] = 1, tga[16] = 8;
  tga[5] = 0, tga[6] = 1, tga[7] = 24;
  std::memcpy(&tga[0xc], &width, 2);
  std::memcpy(&tga[0xe], &height, 2);
  writeText("features.tga", std::string(tga.begin(), tga.end()));
  SoundSystem sound;  // (not started: the music asked for, nothing played)
  SoundSystem* const savedSound = soundSystem;
  const int32_t savedUse = useSound;
  soundSystem = &sound, useSound = 0;
  Mission& m = w.mission;
  m.state = 20;
  events.featureScreenDone = 0;
  EXPECT(m.run() == 0);
  EXPECT(events.featureScreen != nullptr && m.state == 20);
  events.featureScreenDone = 1;
  EXPECT(m.run() == 0);
  EXPECT(events.featureScreen == nullptr && m.state == 0x10);
  EXPECT(featureMusicPlaying == 1);
  events.featureScreenDone = 0;
  featureMusicPlaying = 0;
  soundSystem = savedSound, useSound = savedUse;
}

// MC1-280: nine objectives (the 0x3f0 block's size): the screen asks for the one after the last (0x72d450 reads it).
TEST(missionres_objectives_full_table) {
  World w;
  Scenario scenario;
  ScenarioObjective table[SCENARIO_MAX_OBJECTIVES];
  std::memset(table, 0, sizeof table);
  for (int k = 0; k < SCENARIO_MAX_OBJECTIVES; ++k) {
    table[k].type = uint32_t(k % 3);
    table[k].status = uint32_t(k % 3);
    std::strcpy(table[k].name, "objective");
  }
  scenario.numObjectives = SCENARIO_MAX_OBJECTIVES;
  scenario.objectives = table;
  events.scenario = &scenario;
  events.MPlayer = nullptr;
  for (int result = 0; result < 7; ++result) {
    events.scenarioResult = uint32_t(result);
    auto* s = newScreen(w);
    s->donePort = new aPort;
    s->failedPort = new aPort;
    s->donePort->init(8, 8);
    s->failedPort->init(8, 8);
    for (int stage = 0; stage < 6; ++stage) {
      s->stage = stage, s->index = 0, s->objectiveHeader = 0, s->cursorY = 0x92;
      for (int k = 0; k < 12; ++k) s->drawObjectives();
    }
    s->donePort->destroy(), s->failedPort->destroy();
    delete s->donePort, delete s->failedPort;
    s->donePort = s->failedPort = nullptr;
    freeScreen(w, s);
  }
  events.scenario = nullptr;
}

namespace {
// One counted pilot with these skills through a solo activate (a win: skills raised); its record's skills read back.
struct SkillRun {
  int32_t skills[4] = {};
  float level[4] = {}, points[4] = {};
  SkillRun(const float (&levels)[4], const float (&pointsIn)[4], float maxSkill) {
    World w;
    ArtFiles art(w.dir);
    Team home;
    home.alignment = 1;
    homeTeam = &home;
    Pilot pilot(&home, 1, 3);
    for (int k = 0; k < 4; ++k) pilot.warrior->skillLevel[k] = levels[k], pilot.warrior->skillPoints[k] = pointsIn[k];
    MechWarrior* table[2] = {nullptr, pilot.warrior};
    Scenario scenario;
    scenario.numWarriors = 1;
    scenario.warriors = table;
    events.scenario = &scenario;
    events.scenarioResult = 5;
    Solo = 0;
    const float savedMax = MaxPilotSkill;
    MaxPilotSkill = maxSkill;
    auto* s = new MissionResultsScreen;
    EXPECT(s->init() == 0);
    EXPECT(s->activate() == 0);
    EXPECT(s->pilotCount == 1);
    if (s->pilots != nullptr) std::memcpy(skills, s->pilots[0].skills, sizeof skills);
    for (int k = 0; k < 4; ++k) level[k] = pilot.warrior->skillLevel[k], points[k] = pilot.warrior->skillPoints[k];
    MaxPilotSkill = savedMax;
    w.screen->removeChild(s);
    s->ended = 1;
    s->destroy();
    delete s;
    events.scenario = nullptr;
    homeTeam = nullptr;
  }
};
}  // namespace

// A record's skill is the level through _ftol (0x72ecb6: wraps); a NaN top skill raises (0x72ecf2: C0).
TEST(missionres_activate_skill_ftol_and_nan_top) {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  SkillRun run({3.0e9f, 1.0f, 2.0f, 2.0f}, {0.0f, 3.0f, 0.0f, 0.0f}, nan);
  EXPECT(run.skills[0] == crt_ftol(3.0e9));
  EXPECT(run.level[1] == 3.0f && run.points[1] == 0.0f);
  SkillRun control({2.0f, 1.0f, 2.0f, 2.0f}, {0.0f, 3.0f, 0.0f, 0.0f}, 1.0f);  // (the control: none raised)
  EXPECT(control.level[1] == 1.0f && control.points[1] == 0.0f);
}

// A NaN level is passed over (0x72eccc: C3), and NaN points stop the raising (0x72ecdf: C0).
TEST(missionres_activate_nan_skill_stops) {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  SkillRun run({2.0f, nan, 2.0f, 2.0f}, {0.0f, 5.0f, nan, 0.0f}, 80.0f);
  EXPECT(run.skills[1] == 0 && std::isnan(run.level[1]));
  EXPECT(run.level[2] == 2.0f && std::isnan(run.points[2]));
}
