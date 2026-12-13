#include <cstdint>

#include "HonorB.h"
#include "Lib/Inifile.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "network/multplyr.h"
#include "sprite/mactor.h"
#include "sprite/sprtmgr.h"
#include "Sound/soundsys.h"

LogMainHooks logMainHooks;

// MCX.EXE 2.99.7.2601 @ 0x00608fc0 ?leaveSession@MultiPlayer@@QAEXXZ: the call DoExit makes on MPlayer; a test seam.
void logLeaveSession() { static_cast<MultiPlayer*>(events.MPlayer)->leaveSession(); }
// MCX.EXE 2.99.7.2601 @ 0x0073ac10 ?stopDigitalMusic@SoundSystem@@QAEXXZ; a test seam.
void logStopMusic() { soundSystem->stopDigitalMusic(); }
// MCX.EXE 2.99.7.2601 @ 0x0073a2e0 ?playDigitalMusic@SoundSystem@@QAEJJ_N@Z; a test seam.
void logPlayMusic(int32_t tune, bool loop) { soundSystem->playDigitalMusic(tune, loop); }
// MCX.EXE 2.99.7.2601 @ 0x0073adc0 ?playPilotSpeech@SoundSystem@@QAEJPADJ@Z; a test seam.
void logPlaySpeech(const char* pak, int32_t packet) { soundSystem->playPilotSpeech(pak, packet); }
// MCX.EXE 2.99.7.2601 @ 0x00614da0 ?gammaCorrectCurrentPalette@aSystem@@QAEXJ@Z; a test seam.
void logGamma(int32_t level) { application->gammaCorrectCurrentPalette(level); }

namespace {
// ShowPreferences' screen (the logistics' +0x4dc): its elements, the sliders at +0xc to +0x18 and the difficulty buttons at
// +0x20, +0x24, +0x28 of the element array.
// FIX (A): docs/fixes.md (LogMainHooks): no screen, or an element past its count: none (the original read past its array).
aObject* prefElement(int32_t index) {
  GenericScreen* screen = static_cast<GenericScreen*>(logFields.fileScreenC);
  if (screen == nullptr || screen->elements == nullptr || index < 0 || index >= screen->numElements) return nullptr;
  return screen->elements[index];
}
void setSlider(int32_t index, int32_t value) {
  if (aObject* slider = prefElement(index)) static_cast<lSlider*>(slider)->setCurrentValue(value);
}
void setToggled(int32_t index, int32_t value) {
  if (aObject* button = prefElement(index)) static_cast<lToolButton*>(button)->toggled = value;
}

// 0x00706170, 0x007061d0, 0x00706230: the three buttons' states, then each drawn.
void setDifficulty(int32_t easy, int32_t regular, int32_t hard) {
  setToggled(8, easy);
  setToggled(9, regular);
  setToggled(10, hard);
  for (int32_t index = 8; index <= 10; ++index)
    if (aObject* button = prefElement(index)) static_cast<lToolButton*>(button)->draw();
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
}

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
  setSlider(3, application->gamma);
  setSlider(4, logFields.prefMusic);
  setSlider(5, logFields.prefRadio);
  setSlider(6, logFields.prefSfx);
  if (GameDifficulty == 0) {
    setToggled(8, 1);
    setToggled(9, 0);
    setToggled(10, 0);
  } else {
    setToggled(8, 0);
    if (GameDifficulty == 1) {
      setToggled(9, 1);
      setToggled(10, 0);
    } else {
      setToggled(9, 0);
      setToggled(10, 1);
    }
  }
  if (logFields.mainScreen != nullptr) logFields.mainScreen->ShowGUIWindow(0);
  logFields.currentScreen = logFields.fileScreenC;
  if (logFields.fileScreenC != nullptr) logFields.fileScreenC->ShowGUIWindow(1);
  logFields.screenState = 9;
}

// MCX.EXE 2.99.7.2601 @ 0x00702670 ?CancelPrefs@@YAXXZ (CancelPrefs)
void CancelPrefs() {
  application->field4c8 = logFields.prefPalette;
  only45Pixel = logFields.prefOnly45;
  logMainHooks.gammaCorrect(logFields.prefGamma);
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
  // FIX (A): docs/fixes.md (LogMainHooks): no mission: its state is not set.
  if (events.mission != nullptr) {
    events.mission->state = 10;
    events.mission->movieId = 0;
  }
  if (logFields.mainScreen != nullptr) logFields.mainScreen->ShowGUIWindow(0);
  logMainHooks.stopDigitalMusic();
}

// MCX.EXE 2.99.7.2601 @ 0x00702bd0 ?ReturnToGame@@YAXXZ (ReturnToGame)
void ReturnToGame() {
  if (logFields.missionNumber == -1) return;
  if (logFields.previousScreenState == 2) {
    briefingScreenHooks.setUpPurchaseScreen(0);
  } else if (logFields.previousScreenState == 4) {
    briefingScreenHooks.setUpRepairScreen(0);
  } else {
    briefingScreenHooks.setUpBriefingScreen(0);
  }
  if (logFields.mainScreen != nullptr) logFields.mainScreen->ShowGUIWindow(0);
}

// MCX.EXE 2.99.7.2601 @ 0x00702c20 ?GameOverMan@@YAXXZ (GameOverMan)
// FIX (A): docs/fixes.md (Mission): PostMessageA(application->window(), WM_DESTROY, 0, 0) is the platform layer's post.
void GameOverMan() {
  winput::post(WM_DESTROY, 0, 0);
  logMainHooks.stopDigitalMusic();
}

// MCX.EXE 2.99.7.2601 @ 0x00703650 ?Cancel@@YAXXZ (Cancel)
void Cancel() {
  if (logFields.currentScreen != logFields.mainScreen) {
    whackTimer = 1;
    briefingScreenHooks.setUpMainScreen(1);
    LoadingSolo = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00706080 ?PrefScreenHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (PrefScreenHandleEvent): Logistics::init's handler for the preferences screen (0x006eed2a).
void PrefScreenHandleEvent(aObject*, aEvent*) {}

// MCX.EXE 2.99.7.2601 @ 0x00706090 ?SlideScreenBrightness@@YAXPAVaObject@@PAVaEvent@@@Z (SlideScreenBrightness)
void SlideScreenBrightness(aObject* slider, aEvent*) {
  // FIX (A): docs/fixes.md (LogMainHooks): no slider: nothing.
  if (slider == nullptr) return;
  logMainHooks.gammaCorrect(static_cast<lSlider*>(slider)->currentValue);
}

// MCX.EXE 2.99.7.2601 @ 0x007060b0 ?SlideMusicVolume@@YAXPAVaObject@@PAVaEvent@@@Z (SlideMusicVolume)
void SlideMusicVolume(aObject* slider, aEvent* event) {
  // FIX (A): docs/fixes.md (LogMainHooks): no slider or event: nothing.
  if (slider == nullptr || event == nullptr || event->type != EVENT_LEFT_UP) return;
  const uint8_t value = uint8_t(static_cast<lSlider*>(slider)->currentValue);
  if (value < 0x80) soundSystem->musicVolume = value;
  logMainHooks.stopDigitalMusic();
  logMainHooks.playDigitalMusic(0x16, true);
}

// MCX.EXE 2.99.7.2601 @ 0x007060f0 ?SlideRadioVolume@@YAXPAVaObject@@PAVaEvent@@@Z (SlideRadioVolume)
void SlideRadioVolume(aObject* slider, aEvent* event) {
  // FIX (A): docs/fixes.md (LogMainHooks): no slider or event: nothing.
  if (slider == nullptr || event == nullptr || event->type != EVENT_LEFT_UP) return;
  const uint8_t value = uint8_t(static_cast<lSlider*>(slider)->currentValue);
  if (value < 0x80) soundSystem->radioVolume = value;
  logMainHooks.playPilotSpeech("pilotd", 0x15);
}

// MCX.EXE 2.99.7.2601 @ 0x00706130 ?SlideFXVolume@@YAXPAVaObject@@PAVaEvent@@@Z (SlideFXVolume)
void SlideFXVolume(aObject* slider, aEvent* event) {
  // FIX (A): docs/fixes.md (LogMainHooks): no slider or event: nothing.
  if (slider == nullptr || event == nullptr || event->type != EVENT_LEFT_UP) return;
  const uint8_t value = uint8_t(static_cast<lSlider*>(slider)->currentValue);
  if (value < 0x80) soundSystem->sfxVolume = value;
  logGenHooks.playSample(0xf);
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
      logMainHooks.killTheGame();
      return;
    }
    logScreenHooks.destroyMultiplayer();
    logMainHooks.leaveSession();
  }
  briefingScreenHooks.setUpMainScreen(0);
}

// MCX.EXE 2.99.7.2601 @ 0x007062d0 ?CheckExit@@YAXXZ (CheckExit)
void CheckExit() {
  char text[256];
  cLoadString(thisInstance, 0xaf, text, 0xfe);
  ReusableDialog* dialog = logFields.reusableDialog;
  // FIX (A): docs/fixes.md (LogMainHooks): no dialog: nothing.
  if (dialog == nullptr) return;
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
