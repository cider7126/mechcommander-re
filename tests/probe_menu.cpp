// MC1-266's probe: the front end's solo menus (logistics/logmain.cpp) against test_logistics_menu.py.
#include <cstdint>
#include <cstring>
#include <vector>

#include "Lib/Inifile.h"
#include "Sound/soundsys.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"

#define PROBE extern "C" __attribute__((visibility("default")))

extern "C" aObject* probe_wg_made_object(int32_t k);

namespace {
std::vector<int32_t> mnLog;
MCSplashScreen* mnPrefs = nullptr;
Mission mnMission;
int32_t mnPlayer = 0;
bool mnRegistry = true;

lSlider* slider(int32_t k) { return static_cast<lSlider*>(mnPrefs->elements[3 + k]); }
lToolButton* tool(int32_t k) { return static_cast<lToolButton*>(mnPrefs->elements[8 + k]); }
int32_t where(aObject* screen) {
  if (screen == nullptr) return 0;
  if (screen == logFields.mainScreen) return 1;
  if (screen == logFields.fileScreenC) return 2;
  return 3;
}
int32_t sum(const char* s) {
  int32_t h = 0;
  for (int32_t k = 0; s[k] != 0; ++k) h = (h * 31 + uint8_t(s[k])) & 0x7fffffff;
  return h;
}
void drain() {
  DisplayMessage m;
  while (winput::peek(&m)) mnLog.insert(mnLog.end(), {25, int32_t(m.message), int32_t(m.wParam), int32_t(m.lParam)});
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
    default: break;
  }
}

// One call; the log is what the functions did.
PROBE void probe_mn_call(int32_t op, int32_t a, int32_t b) {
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
    default: break;
  }
  drain();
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
  auto exec = [](lButton* b) { return b->callback()->execRoutine == DoExit ? 1 : 0; };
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
  v.push_back(d->callbackRoutine == PrefCampaignCDTester ? 1 : d->callbackRoutine == CineCampaignCDTester ? 2 : d->callbackRoutine != nullptr ? 9 : 0);
  v.push_back(exec(d->button1));
  v.push_back(exec(d->button2));
  for (size_t k = 0; k < v.size(); ++k) out[k] = v[k];
  return int32_t(v.size());
}
