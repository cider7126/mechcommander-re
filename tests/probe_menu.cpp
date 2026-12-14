// MC1-266's probe: the front end's solo menus (logistics/logmain.cpp) against test_logistics_menu.py.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "network/multplyr.h"

#include "Lib/Inifile.h"
#include "Sound/soundsys.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/mrblock.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "Object/mover.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

extern "C" aObject* probe_wg_made_object(int32_t k);
extern "C" void probe_ls_write_save(const char* path, int32_t a, int32_t b, int32_t c, int32_t d);

namespace {
std::vector<int32_t> mnLog;
MCSplashScreen* mnPrefs = nullptr;
Mission mnMission;
int32_t mnPlayer = 0;
bool mnRegistry = true;
int32_t mnLoadResult = 0, mnSaveResult = 0;

lSlider* slider(int32_t k) { return static_cast<lSlider*>(mnPrefs->elements[3 + k]); }
lToolButton* tool(int32_t k) { return static_cast<lToolButton*>(mnPrefs->elements[8 + k]); }
int32_t where(aObject* screen) {
  if (screen == nullptr) return 0;
  if (screen == logFields.mainScreen) return 1;
  if (screen == logFields.fileScreenC) return 2;
  if (screen == logFields.fileScreenA) return 4;
  if (screen == logFields.fileScreenB) return 5;
  return 3;
}
int32_t sum(const char* s) {
  if (s == nullptr) return -1;
  int32_t h = 0;
  for (int32_t k = 0; s[k] != 0; ++k) h = int32_t((int64_t(h) * 31 + uint8_t(s[k])) & 0x7fffffff);
  return h;
}
void drain() {
  DisplayMessage m;
  while (winput::peek(&m)) mnLog.insert(mnLog.end(), {25, int32_t(m.message), int32_t(m.wParam), int32_t(m.lParam)});
}
}  // namespace

// The cheat codes' world (test_logistics_menu.py builds the original's the same): mechs with repair blocks, an inventory,
// two lists of pilots, every call the cheats make logged (codes 50 to 61).
namespace {
std::vector<void*> chBlocks;
std::vector<LogMech*> chMechs;
alignas(16) char chLab[64], chPurchase[64];
alignas(16) char chBriefing[64];
const char* const chNames[] = {"Bob", "Scott", "Bob"};
const char* const chCalls[] = {"Alpha", "rooster", "ROOSTER", "Alpha", "rOoStEr"};

int32_t chBlockIndex(const void* block) {
  for (size_t k = 0; k < chBlocks.size(); ++k)
    if (chBlocks[k] == block) return int32_t(k);
  return -1;
}

int32_t chScreenId(const void* screen) {
  return screen == chLab ? 1 : screen == chPurchase ? 2 : screen == chBriefing ? 3 : 0;
}

char* chText(const char* text) {
  char* at = static_cast<char*>(std::calloc(16, 1));
  std::strcpy(at, text);
  return at;
}

void chInstall() {
  logCheatHooks.repairArmor = [](MechRepairBlock* block, int32_t v) { mnLog.insert(mnLog.end(), {51, chBlockIndex(block), v}); };
  logCheatHooks.repairInternal = [](MechRepairBlock* block, int32_t v) { mnLog.insert(mnLog.end(), {52, chBlockIndex(block), v}); };
  logCheatHooks.setUpCompInv = [](LogInvScreen* screen, int32_t a, int32_t b) {
    mnLog.insert(mnLog.end(), {53, chScreenId(screen), a, b});
  };
  logCheatHooks.calcTonnages = [](BriefingScreen* screen) { mnLog.insert(mnLog.end(), {54, chScreenId(screen)}); };
  logCheatHooks.playBettySample = [](uint32_t sample) { mnLog.insert(mnLog.end(), {50, int32_t(sample)}); };
  logCheatHooks.setWindowText = [](const char* text) { mnLog.insert(mnLog.end(), {60, sum(text)}); };
  logCheatHooks.freeMemory = []() -> uint32_t { return 12345; };
  campaignHooks.createCompInvBlock = [](LogInvScreen* screen) { mnLog.insert(mnLog.end(), {55, chScreenId(screen)}); };
  mechRepairHooks.setArmorSlider = [](MechRepairBlock* block, int32_t v) { mnLog.insert(mnLog.end(), {56, chBlockIndex(block), v}); };
  mechRepairHooks.setInternalSlider = [](MechRepairBlock* block, int32_t v) { mnLog.insert(mnLog.end(), {57, chBlockIndex(block), v}); };
  mechRepairHooks.setEngineSlider = [](MechRepairBlock* block, int32_t v) { mnLog.insert(mnLog.end(), {58, chBlockIndex(block), v}); };
  briefingBoxHooks.mechDrawBackground = [](void* block, int32_t row, lPort* port) {
    mnLog.insert(mnLog.end(), {59, chBlockIndex(block), row, port != nullptr});
  };
}
}  // namespace

// The solo menus' world: the prefs screen from a FIT file, the main screen and the reusable dialog made by the generic
// probe (their indexes among the made objects), and every call the functions make logged.
PROBE int32_t probe_mn_world(const char* fit, int32_t mainIndex, int32_t dialogIndex) {
  FitIniFile f;
  if (f.open(fit, READ, 0x32) != 0) return -1;
  mnPrefs = new MCSplashScreen;
  mnPrefs->init(&f);
  f.close();
  logFields.mainScreen = probe_wg_made_object(mainIndex);
  logFields.fileScreenC = mnPrefs;
  logFields.reusableDialog = static_cast<ReusableDialog*>(probe_wg_made_object(dialogIndex));
  logFields.currentScreen = nullptr;
  if (application == nullptr) application = new aSystem;
  if (soundSystem == nullptr) soundSystem = new SoundSystem;
  chInstall();
  events.mission = &mnMission;
  mnMission.state = 0;
  mnMission.movieId = 0;
  mnLog.clear();
  briefingScreenHooks.setUpPurchaseScreen = [](int32_t a) { mnLog.insert(mnLog.end(), {10, a}); };
  briefingScreenHooks.setUpRepairScreen = [](int32_t a) { mnLog.insert(mnLog.end(), {11, a}); };
  briefingScreenHooks.setUpBriefingScreen = [](int32_t a) { mnLog.insert(mnLog.end(), {12, a}); };
  briefingScreenHooks.setUpMainScreen = [](int32_t a) { mnLog.insert(mnLog.end(), {13, a}); };
  logMainHooks.killTheGame = []() { mnLog.push_back(14); };
  logScreenHooks.destroyMultiplayer = []() { mnLog.push_back(15); };
  logMainHooks.leaveSession = []() { mnLog.push_back(16); };
  logStartHooks.checkRegistryVersion = []() {
    mnLog.push_back(17);
    return mnRegistry;
  };
  logStartHooks.writeRegistryVersion = []() { mnLog.push_back(18); };
  logMainHooks.stopDigitalMusic = []() { mnLog.push_back(20); };
  logMainHooks.playDigitalMusic = [](int32_t tune, bool loop) { mnLog.insert(mnLog.end(), {21, tune, int32_t(loop)}); };
  logMainHooks.playPilotSpeech = [](const char* pak, int32_t packet) { mnLog.insert(mnLog.end(), {22, sum(pak), packet}); };
  logGenHooks.playSample = [](uint32_t bite) {
    mnLog.insert(mnLog.end(), {23, int32_t(bite)});
    return 0;
  };
  logMainHooks.gammaCorrect = [](int32_t level) { mnLog.insert(mnLog.end(), {24, level}); };
  logMainHooks.loadCampaign = [](const char* name, const char* ext, int32_t fromStart, int32_t keep) {
    mnLog.insert(mnLog.end(), {30, sum(name), sum(ext), fromStart, keep});
    return mnLoadResult;
  };
  logMainHooks.saveCampaign = [](const char* name) {
    mnLog.insert(mnLog.end(), {31, sum(name)});
    if (mnSaveResult == 0) {
      std::string path = std::string("s/") + name + ".sav";
      probe_ls_write_save(path.c_str(), 1, 3, 1000, 1);
    }
    return mnSaveResult;
  };
  multiPlayerHooks.loadMission = [](aObject* screen, const char* name) {
    mnLog.insert(mnLog.end(), {32, screen == nullptr ? 0 : 1, sum(name)});
  };
  return 0;
}

// What the original's globals are set to: the same on the port.
PROBE void probe_mn_set(int32_t what, int32_t a, int32_t b) {
  switch (what) {
    case 0: application->field4c8 = a; break;
    case 1: application->gamma = a; break;
    case 2: only45Pixel = a; break;
    case 3: GameDifficulty = a; break;
    case 4: soundSystem->musicVolume = uint8_t(a); break;
    case 5: soundSystem->radioVolume = uint8_t(a); break;
    case 6: soundSystem->sfxVolume = uint8_t(a); break;
    case 7: shell.gFullScreen = a; break;
    case 8: use90PixelSprite = a; break;
    case 9: force16MB = a; break;
    case 10: force32MB = a; break;
    case 11: LoadingSolo = a; break;
    case 12: whackTimer = a; break;
    case 13: logFields.missionNumber = a; break;
    case 14: logFields.previousScreenState = a; break;
    case 15: logFields.screenState = a; break;
    case 16: logFields.currentScreen = a == 0 ? nullptr : a == 1 ? logFields.mainScreen : a == 2 ? logFields.fileScreenC : logFields.reusableDialog; break;
    case 17: events.MPlayer = a != 0 ? static_cast<void*>(&mnPlayer) : nullptr; break;
    case 18: launchedFromLobby = a; break;
    case 19: mnRegistry = a != 0; break;
    case 20: nextGameState = uint32_t(a); break;
    case 21: mnMission.state = a; break;
    case 22: mnMission.movieId = a; break;
    case 23: logFields.prefPalette = a; break;
    case 24: logFields.prefOnly45 = a; break;
    case 25: logFields.prefGamma = a; break;
    case 26: logFields.prefMusic = a; break;
    case 27: logFields.prefRadio = a; break;
    case 28: logFields.prefSfx = a; break;
    case 29: logFields.prefDifficulty = a; break;
    case 30: slider(a)->currentValue = b; break;
    case 31: tool(a)->toggled = b; break;
    case 32: logFields.mainScreen->showing = a; break;
    case 33: logFields.fileScreenC->showing = a; break;
    case 40: mnLoadResult = a; break;
    case 41: mnSaveResult = a; break;
    case 42: logFields.fileScreenA = probe_wg_made_object(a); break;
    case 43: logFields.fileScreenB = probe_wg_made_object(a); break;
    case 44: logFields.currentScreen = a == 4 ? logFields.fileScreenA : a == 5 ? logFields.fileScreenB : logFields.currentScreen; break;
    case 45: logFields.sessionScreen = probe_wg_made_object(a); break;
    case 46: {
      alignas(16) static char briefingBlock[0x800];
      logFields.briefingScreen = reinterpret_cast<BriefingScreen*>(briefingBlock);
      break;
    }
    default: break;
  }
}

// One call; the log is what the functions did.
PROBE void probe_mn_call(int32_t op, int32_t a, int32_t b, int32_t c) {
  aEvent event;
  event.type = a;
  aObject* sliderObject = b >= 0 && b < 4 ? slider(b) : nullptr;
  switch (op) {
    case 901: ShowPreferences(); break;
    case 902: CancelPrefs(); break;
    case 903: WritePrefs(); break;
    case 904: ReplayCinema(); break;
    case 905: ReturnToGame(); break;
    case 906: GameOverMan(); break;
    case 907: Cancel(); break;
    case 908: DoExit(); break;
    case 909: CheckExit(); break;
    case 910: PrefCampaignCDTester(a); break;
    case 911: CineCampaignCDTester(a); break;
    case 912: ReplayCDTester(a); break;
    case 913: SlideScreenBrightness(sliderObject, &event); break;
    case 914: SlideMusicVolume(sliderObject, &event); break;
    case 915: SlideRadioVolume(sliderObject, &event); break;
    case 916: SlideFXVolume(sliderObject, &event); break;
    case 917: EasyToggle(); break;
    case 918: RegularToggle(); break;
    case 919: HardToggle(); break;
    case 920: PrefScreenHandleEvent(sliderObject, &event); break;
    case 930: SaveScreen(); break;
    case 931: LoadScreen(); break;
    case 932: SoloLoadScreen(); break;
    case 933: LoadGame(); break;
    case 934: LoadMPGame(); break;
    case 935: SaveWorkedCallback(a); break;
    case 936: SaveGameCallback(); break;
    case 937: ClearForSaveGameCallback(); break;
    case 938: SaveGame(); break;
    case 939: DeleteCallbackTrue(); break;
    case 940: DeleteCallbackFalse(); break;
    case 941: DeleteGame(); break;
    case 942: {
      event.type = 0x1e;
      event.wParam = uint32_t(b);
      LoadSaveScreenHandleEvent(c == 4 ? logFields.fileScreenA : logFields.fileScreenB, &event);
      break;
    }
    case 943: SaveCampaignCDTester(a); break;
    case 944: LoadCampaignCDTester(a); break;
    case 945: SoloCampaignCDTester(a); break;
    default: break;
  }
  drain();
}

PROBE void probe_mn_text(int32_t pane, const char* text) {
  FileScrollPane* list = static_cast<GenericScreen*>(pane == 4 ? logFields.fileScreenA : logFields.fileScreenB)->filePane;
  if (list != nullptr && list->nameEdit != nullptr && list->nameEdit->parent != nullptr) list->nameEdit->setStringBuffer(text);
}

PROBE int32_t probe_mn_log(int32_t* out) {
  const int32_t n = int32_t(mnLog.size());
  for (int32_t k = 0; k < n; ++k) out[k] = mnLog[size_t(k)];
  mnLog.clear();
  return n;
}

// The state the test compares (test_logistics_menu.py lays the original's out the same).
PROBE int32_t probe_mn_dump(int32_t* out) {
  std::vector<int32_t> v;
  auto exec = [](lButton* b) {
    auto* f = b->callback()->execRoutine;
    return f == DoExit ? 1 : f == ClearForSaveGameCallback ? 2 : f == DeleteCallbackTrue ? 3 : f == DeleteCallbackFalse ? 4 : 0;
  };
  v.insert(v.end(), {where(logFields.currentScreen), logFields.screenState, logFields.previousScreenState,
                     logFields.missionNumber, logFields.prefPalette, logFields.prefOnly45, logFields.prefGamma,
                     logFields.prefMusic, logFields.prefRadio, logFields.prefSfx, logFields.prefDifficulty, LoadingSolo,
                     whackTimer, application->field4c8, application->gamma, only45Pixel, GameDifficulty,
                     soundSystem->musicVolume, soundSystem->radioVolume, soundSystem->sfxVolume, shell.gFullScreen,
                     use90PixelSprite, force16MB, force32MB, int32_t(nextGameState), mnMission.state, mnMission.movieId,
                     events.MPlayer != nullptr, launchedFromLobby, logFields.mainScreen->showing,
                     logFields.fileScreenC->showing});
  for (int32_t k = 0; k < 4; ++k) v.push_back(slider(k)->currentValue);
  for (int32_t k = 0; k < 3; ++k) v.push_back(tool(k)->toggled);
  ReusableDialog* d = logFields.reusableDialog;
  v.push_back(d->callbackRoutine == PrefCampaignCDTester ? 1 : d->callbackRoutine == CineCampaignCDTester ? 2
              : d->callbackRoutine == SaveCampaignCDTester ? 3 : d->callbackRoutine == LoadCampaignCDTester ? 4
              : d->callbackRoutine == SoloCampaignCDTester ? 5 : d->callbackRoutine == SaveWorkedCallback ? 6
              : d->callbackRoutine != nullptr ? 9 : 0);
  v.insert(v.end(), {d->twoButton, d->timeout, d->keepCallback, d->text != nullptr ? sum(d->text) : -1});
  v.push_back(exec(d->button1));
  v.push_back(exec(d->button2));
  for (aObject* screen : {logFields.fileScreenA, logFields.fileScreenB}) {
    GenericScreen* generic = static_cast<GenericScreen*>(screen);
    FileScrollPane* list = generic != nullptr ? generic->filePane : nullptr;
    if (list == nullptr) {
      v.insert(v.end(), {-9, 0, 0, 0, 0, 0, 0});
      continue;
    }
    int32_t names = 0;
    for (int32_t k = 0; k < list->count; ++k) names = int32_t((int64_t(names) * 31 + sum(list->names[k])) & 0x7fffffff);
    v.insert(v.end(), {list->selected, list->count, names, list->nameEdit != nullptr,
                       list->nameEdit != nullptr ? sum(list->nameEdit->buffer) : -1, generic->actionButton->disabled,
                       generic->deleteButton->disabled});
  }
  for (size_t k = 0; k < v.size(); ++k) out[k] = v[k];
  return int32_t(v.size());
}

// spec: mechs (pilot, items (count, stats (hit)...)...), the inventory's counts, the pilots (name, callsign, skill, health,
// rank) of list A then list B, which screen is up.
PROBE void probe_ch_build(const int32_t* spec) {
  const int32_t* at = spec;
  chBlocks.clear();
  chMechs.clear();
  auto* mechs = static_cast<LogMechList*>(std::calloc(1, 16));
  LogMech** tailMech = &mechs->head;
  const int32_t nm = *at++;
  for (int32_t m = 0; m < nm; ++m) {
    auto* mech = static_cast<LogMech*>(std::calloc(1, sizeof(LogMech) + 64));
    mech->pilot = *at++;
    auto* list = static_cast<InventoryList*>(std::calloc(1, 16));
    mech->inventory = list;
    auto* block = static_cast<MechRepairBlock*>(std::calloc(1, sizeof(MechRepairBlock) + 64));
    block->row = m + 3;
    mech->repairBlock = block;
    chBlocks.push_back(block);
    const int32_t ni = *at++;
    LogInventoryItem** itemTail = &list->head;
    for (int32_t i = 0; i < ni; ++i) {
      auto* item = static_cast<LogInventoryItem*>(std::calloc(1, sizeof(LogInventoryItem)));
      item->count = *at++;
      const int32_t ns = *at++;
      LogInventoryStat** statTail = &item->stats;
      for (int32_t k = 0; k < ns; ++k) {
        auto* stat = static_cast<LogInventoryStat*>(std::calloc(1, sizeof(LogInventoryStat)));
        stat->hit = uint8_t(*at++);
        *statTail = stat;
        statTail = &stat->next;
      }
      *itemTail = item;
      itemTail = &item->next;
    }
    *tailMech = mech;
    tailMech = &mech->next;
    chMechs.push_back(mech);
  }
  logFields.mechsB = mechs;
  auto* inventory = static_cast<InventoryList*>(std::calloc(1, 16));
  LogInventoryItem** itemTail = &inventory->head;
  const int32_t nv = *at++;
  for (int32_t i = 0; i < nv; ++i) {
    auto* item = static_cast<LogInventoryItem*>(std::calloc(1, sizeof(LogInventoryItem)));
    item->count = *at++;
    *itemTail = item;
    itemTail = &item->next;
  }
  logFields.inventory = inventory;
  const int32_t counts[2] = {at[0], at[1]};
  at += 2;
  LogWarriorList* lists[2];
  for (int32_t side = 0; side < 2; ++side) {
    lists[side] = static_cast<LogWarriorList*>(std::calloc(1, 16));
    LogWarrior** pilotTail = &lists[side]->head;
    for (int32_t k = 0; k < counts[side]; ++k) {
      auto* pilot = static_cast<LogWarrior*>(std::calloc(1, sizeof(LogWarrior) + 64));
      pilot->name = chText(chNames[*at++]);
      pilot->callsign = chText(chCalls[*at++]);
      pilot->skills[0] = pilot->skills[1] = pilot->skills[2] = pilot->skills[3] = int8_t(*at++);
      pilot->health = float(*at++);
      pilot->rank = *at++;
      *pilotTail = pilot;
      pilotTail = &pilot->next;
    }
  }
  logFields.warriorsA = lists[0];
  logFields.warriorsB = lists[1];
  logFields.labScreen = reinterpret_cast<lObject*>(chLab);
  logFields.purchaseScreen = reinterpret_cast<LogInvScreen*>(chPurchase);
  logFields.currentScreen = reinterpret_cast<aObject*>(*at++ == 0 ? chLab : chPurchase);
  logFields.briefingScreen = reinterpret_cast<BriefingScreen*>(chBriefing);
}

PROBE void probe_ch_set(int32_t what, int32_t a) {
  switch (what) {
    case 0: InDemo = a; break;
    case 1: events.cheatsOn = a; break;
    case 2: events.MPlayer = a != 0 ? static_cast<void*>(chBriefing) : nullptr; break;
    case 3: ResourcePoints = a; break;
    case 4: logFields.noTonnageLimit = a; break;
    case 5: LogCurCheatChar = a; break;
    case 6: LogCheatNumber = int8_t(a); break;
    case 7: MaxPilotSkill = float(a); break;
    default: LogCheatActive[what - 8] = a; break;
  }
}

PROBE void probe_ch_key(int32_t key) { logProcessCheatCode(int16_t(key)); }

PROBE int32_t probe_ch_dump(int32_t* out) {
  std::vector<int32_t> v;
  v.push_back(LogCurCheatChar);
  for (int32_t active : LogCheatActive) v.push_back(active);
  v.insert(v.end(), {LogCheatNumber, ResourcePoints, logFields.noTonnageLimit});
  if (logFields.mechsB != nullptr) {
    for (const LogMech* mech = logFields.mechsB->head; mech != nullptr; mech = mech->next)
      for (const LogInventoryItem* item = mech->inventory->head; item != nullptr; item = item->next) {
        v.push_back(item->count);
        for (const LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) v.push_back(stat->hit);
      }
    for (const LogInventoryItem* item = logFields.inventory->head; item != nullptr; item = item->next) v.push_back(item->count);
    for (const LogWarriorList* list : {logFields.warriorsA, logFields.warriorsB})
      for (const LogWarrior* pilot = list->head; pilot != nullptr; pilot = pilot->next) {
        int32_t bits;
        std::memcpy(&bits, &pilot->health, 4);
        v.insert(v.end(), {pilot->skills[0], pilot->skills[1], pilot->skills[2], pilot->skills[3], bits, pilot->rank,
                           sum(pilot->name), sum(pilot->callsign)});
      }
  }
  for (size_t k = 0; k < v.size(); ++k) out[k] = v[k];
  return int32_t(v.size());
}
