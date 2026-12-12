#include <cstdint>

#include "HonorB.h"
#include "Lib/Inifile.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"
#include "Sound/soundsys.h"

LogMainHooks logMainHooks;

namespace {
Logistics& log() { return *static_cast<Logistics*>(globalLogPtr); }

// ShowPreferences' screen (the logistics' +0x4dc): its elements, the sliders at +0xc to +0x18 and the difficulty buttons at
// +0x20, +0x24, +0x28 of the element array.
aObject** prefElements() { return static_cast<GenericScreen*>(logFields.fileScreenC)->elements; }
lToolButton* prefButton(int32_t index) { return static_cast<lToolButton*>(prefElements()[index]); }

// 0x00706170, 0x007061d0, 0x00706230: the three buttons' states, then each drawn.
void setDifficulty(int32_t easy, int32_t regular, int32_t hard) {
  lToolButton* a = prefButton(8);
  lToolButton* b = prefButton(9);
  lToolButton* c = prefButton(10);
  a->toggled = easy;
  b->toggled = regular;
  c->toggled = hard;
  a->draw();
  b->draw();
  c->draw();
}

// 0x007021f0 to 0x00702667, 0x00702890 to 0x00702bc9: the registry version check, then the drive scan.
// FIX (A): docs/fixes.md (NewCampaign): the registry's version check and write are hooks; the scan looks in the game's folder.
bool checkVersionAndDisc(void (*tester)(int32_t)) {
  if (logStartHooks.checkRegistryVersion != nullptr && !logStartHooks.checkRegistryVersion() &&
      logStartHooks.writeRegistryVersion != nullptr)
    logStartHooks.writeRegistryVersion();
  if (discFound()) return true;
  askForDisc(tester);
  return false;
}
}  // namespace

int32_t whackTimer = 0;  // 0x00808664

// MCX.EXE 2.99.7.2601 @ 0x00700820 ?PrefCampaignCDTester@@YAXJ@Z (PrefCampaignCDTester)
void PrefCampaignCDTester(int32_t result) {
  if (result == 1) ShowPreferences();
}

// MCX.EXE 2.99.7.2601 @ 0x00700830 ?CineCampaignCDTester@@YAXJ@Z (CineCampaignCDTester)
void CineCampaignCDTester(int32_t result) {
  if (result == 1) ReplayCinema();
}

// MCX.EXE 2.99.7.2601 @ 0x00702880 ?ReplayCDTester@@YAXJ@Z (ReplayCDTester): never called; preserved.
void ReplayCDTester(int32_t result) {
  if (result == 1) ReplayCinema();
}

// MCX.EXE 2.99.7.2601 @ 0x007021f0 ?ShowPreferences@@YAXXZ (ShowPreferences)
void ShowPreferences() {
  if (!checkVersionAndDisc(PrefCampaignCDTester)) return;
  logFields.prefPalette = application->field4c8;
  logFields.prefOnly45 = only45Pixel;
  logFields.prefGamma = application->gamma;
  logFields.prefMusic = soundSystem->musicVolume;
  logFields.prefRadio = soundSystem->radioVolume;
  logFields.prefSfx = soundSystem->sfxVolume;
  logFields.prefDifficulty = GameDifficulty;
  aObject** elements = prefElements();
  static_cast<lSlider*>(elements[3])->setCurrentValue(application->gamma);
  static_cast<lSlider*>(elements[4])->setCurrentValue(logFields.prefMusic);
  static_cast<lSlider*>(elements[5])->setCurrentValue(logFields.prefRadio);
  static_cast<lSlider*>(elements[6])->setCurrentValue(logFields.prefSfx);
  if (GameDifficulty == 0) {
    prefButton(8)->toggled = 1;
    prefButton(9)->toggled = 0;
    prefButton(10)->toggled = 0;
  } else {
    prefButton(8)->toggled = 0;
    if (GameDifficulty == 1) {
      prefButton(9)->toggled = 1;
      prefButton(10)->toggled = 0;
    } else {
      prefButton(9)->toggled = 0;
      prefButton(10)->toggled = 1;
    }
  }
  logFields.mainScreen->ShowGUIWindow(0);
  logFields.currentScreen = logFields.fileScreenC;
  logFields.fileScreenC->ShowGUIWindow(1);
  logFields.screenState = 9;
}

// MCX.EXE 2.99.7.2601 @ 0x00702670 ?CancelPrefs@@YAXXZ (CancelPrefs)
void CancelPrefs() {
  application->field4c8 = logFields.prefPalette;
  only45Pixel = logFields.prefOnly45;
  application->gammaCorrectCurrentPalette(logFields.prefGamma);
  if (uint8_t(logFields.prefMusic) < 0x80) soundSystem->musicVolume = uint8_t(logFields.prefMusic);
  if (uint8_t(logFields.prefRadio) < 0x80) soundSystem->radioVolume = uint8_t(logFields.prefRadio);
  if (uint8_t(logFields.prefSfx) < 0x80) soundSystem->sfxVolume = uint8_t(logFields.prefSfx);
  GameDifficulty = logFields.prefDifficulty;
  Cancel();
}

// MCX.EXE 2.99.7.2601 @ 0x007026f0 ?WritePrefs@@YAXXZ (WritePrefs)
void WritePrefs() {
  FitIniFile prefs;
  prefs.create("prefs.cfg");
  prefs.writeBlock("MechCommander");
  prefs.writeIdBoolean("PaletteCycle", application->field4c8);
  prefs.writeIdBoolean("DirectDraw", shell.gFullScreen != 0);
  prefs.writeIdBoolean("Use90Pixel", use90PixelSprite);
  prefs.writeIdBoolean("Force45Pixel", only45Pixel);
  prefs.writeIdBoolean("Force16Mb", force16MB);
  prefs.writeIdBoolean("Force32Mb", force32MB);
  prefs.writeIdLong("Difficulty", GameDifficulty);
  prefs.writeIdLong("Brightness", application->gamma);
  prefs.writeIdLong("MusicVolume", soundSystem->musicVolume);
  prefs.writeIdLong("RadioVolume", soundSystem->radioVolume);
  prefs.writeIdLong("SFXVolume", soundSystem->sfxVolume);
  Cancel();
}

// MCX.EXE 2.99.7.2601 @ 0x00702890 ?ReplayCinema@@YAXXZ (ReplayCinema)
void ReplayCinema() {
  if (!checkVersionAndDisc(CineCampaignCDTester)) return;
  nextGameState = 10;
  events.mission->state = 10;
  events.mission->movieId = 0;
  logFields.mainScreen->ShowGUIWindow(0);
  soundSystem->stopDigitalMusic();
}

// MCX.EXE 2.99.7.2601 @ 0x00702bd0 ?ReturnToGame@@YAXXZ (ReturnToGame)
void ReturnToGame() {
  if (logFields.missionNumber == -1) return;
  if (logFields.previousScreenState == 2) {
    log().setUpPurchaseScreen(0);
  } else if (logFields.previousScreenState == 4) {
    log().setUpRepairScreen(0);
  } else {
    log().setUpBriefingScreen(0);
  }
  logFields.mainScreen->ShowGUIWindow(0);
}

// MCX.EXE 2.99.7.2601 @ 0x00702c20 ?GameOverMan@@YAXXZ (GameOverMan)
// FIX (A): docs/fixes.md (Mission): PostMessageA(application->window(), WM_DESTROY, 0, 0) is the platform layer's post.
void GameOverMan() {
  winput::post(WM_DESTROY, 0, 0);
  soundSystem->stopDigitalMusic();
}

// MCX.EXE 2.99.7.2601 @ 0x00703650 ?Cancel@@YAXXZ (Cancel)
void Cancel() {
  if (logFields.currentScreen != logFields.mainScreen) {
    whackTimer = 1;
    log().setUpMainScreen(1);
    LoadingSolo = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00706080 ?PrefScreenHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (PrefScreenHandleEvent): never called; preserved.
void PrefScreenHandleEvent(aObject*, aEvent*) {}

// MCX.EXE 2.99.7.2601 @ 0x00706090 ?SlideScreenBrightness@@YAXPAVaObject@@PAVaEvent@@@Z (SlideScreenBrightness)
void SlideScreenBrightness(aObject* slider, aEvent*) {
  application->gammaCorrectCurrentPalette(static_cast<lSlider*>(slider)->currentValue);
}

// MCX.EXE 2.99.7.2601 @ 0x007060b0 ?SlideMusicVolume@@YAXPAVaObject@@PAVaEvent@@@Z (SlideMusicVolume)
void SlideMusicVolume(aObject* slider, aEvent* event) {
  if (event->type != EVENT_LEFT_UP) return;
  const uint8_t value = uint8_t(static_cast<lSlider*>(slider)->currentValue);
  if (value < 0x80) soundSystem->musicVolume = value;
  soundSystem->stopDigitalMusic();
  soundSystem->playDigitalMusic(0x16, true);
}

// MCX.EXE 2.99.7.2601 @ 0x007060f0 ?SlideRadioVolume@@YAXPAVaObject@@PAVaEvent@@@Z (SlideRadioVolume)
void SlideRadioVolume(aObject* slider, aEvent* event) {
  if (event->type != EVENT_LEFT_UP) return;
  const uint8_t value = uint8_t(static_cast<lSlider*>(slider)->currentValue);
  if (value < 0x80) soundSystem->radioVolume = value;
  soundSystem->playPilotSpeech(const_cast<char*>("pilotd"), 0x15);
}

// MCX.EXE 2.99.7.2601 @ 0x00706130 ?SlideFXVolume@@YAXPAVaObject@@PAVaEvent@@@Z (SlideFXVolume)
void SlideFXVolume(aObject* slider, aEvent* event) {
  if (event->type != EVENT_LEFT_UP) return;
  const uint8_t value = uint8_t(static_cast<lSlider*>(slider)->currentValue);
  if (value < 0x80) soundSystem->sfxVolume = value;
  soundSystem->playDigitalSample(0xf, 1, nullptr, 0, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x00706170 ?EasyToggle@@YAXXZ (EasyToggle)
void EasyToggle() {
  setDifficulty(1, 0, 0);
  GameDifficulty = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007061d0 ?RegularToggle@@YAXXZ (RegularToggle)
void RegularToggle() {
  setDifficulty(0, 1, 0);
  GameDifficulty = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00706230 ?HardToggle@@YAXXZ (HardToggle)
void HardToggle() {
  setDifficulty(0, 0, 1);
  GameDifficulty = 2;
}

// MCX.EXE 2.99.7.2601 @ 0x00706290 ?DoExit@@YAXXZ (DoExit)
void DoExit() {
  if (events.MPlayer != nullptr) {
    if (launchedFromLobby != 0) {
      killTheGame();
      return;
    }
    if (logScreenHooks.destroyMultiplayer) logScreenHooks.destroyMultiplayer();
    if (logMainHooks.leaveSession) logMainHooks.leaveSession();
  }
  log().setUpMainScreen(0);
}

// MCX.EXE 2.99.7.2601 @ 0x007062d0 ?CheckExit@@YAXXZ (CheckExit)
void CheckExit() {
  char text[256];
  cLoadString(thisInstance, 0xaf, text, 0xfe);
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->setText(text);
  dialog->setTwoButton(1);
  dialog->button1->setUpPicture("bh_okay.tga");
  dialog->button1->setDownPicture("bg_okay.tga");
  dialog->button1->disabled = 0;
  dialog->button1->draw();
  dialog->button1->callback()->setExec(DoExit);
  dialog->button2->setUpPicture("bh_cancl.tga");
  dialog->button2->setDownPicture("bh_cancl.tga");
  dialog->button2->disabled = 0;
  dialog->button2->draw();
  dialog->activate();
}
