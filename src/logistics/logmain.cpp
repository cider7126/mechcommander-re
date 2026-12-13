#include <cstdint>
#include <cstdio>
#include <cstring>

#include "HonorB.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/win32file.h"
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
// MCX.EXE 2.99.7.2601 @ 0x006f4de0 ?loadCampaign@Logistics@@QAEJPAD0HH@Z; a test seam.
int32_t logLoadCampaign(const char* name, const char* ext, int32_t fromStart, int32_t keepPilots) {
  return static_cast<Logistics*>(globalLogPtr)->loadCampaign(name, ext, fromStart, keepPilots);
}
// MCX.EXE 2.99.7.2601 @ 0x006f4dc0 ?saveCampaign@Logistics@@QAEJPAD@Z; a test seam.
int32_t logSaveCampaign(const char* name) { return static_cast<Logistics*>(globalLogPtr)->saveCampaign(name); }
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

namespace {
// The file lists of the load (+0x4d4) and save (+0x4d8) screens: their file pane, at +0x4cc of the screen.
FileScrollPane* pane(aObject* screen) { return screen != nullptr ? static_cast<GenericScreen*>(screen)->filePane : nullptr; }
bool chosen(FileScrollPane* list) { return list != nullptr && list->selected > -1 && list->selected < list->count; }
// 0x00702dd0 to 0x00702f4f, 0x00703310 to 0x007034c0: the pane of whichever file screen is showing.
FileScrollPane* shownPane() {
  FileScrollPane* list = nullptr;
  if (logFields.currentScreen == logFields.fileScreenA) list = pane(logFields.fileScreenA);
  if (logFields.currentScreen == logFields.fileScreenB) list = pane(logFields.fileScreenB);
  return list;
}
void deleteSaved(const char* directory, const char* name, const char* ext) {
  FullPathFileName path;
  path.init(directory, name, ext);
  win32::DeleteFileA(path.fullName);  // FIX (A): docs/fixes.md (LogMainHooks): SetFileAttributesA (0x007033ab) is not called
}
}

// MCX.EXE 2.99.7.2601 @ 0x007007f0 ?SaveCampaignCDTester@@YAXJ@Z (SaveCampaignCDTester)
void SaveCampaignCDTester(int32_t result) {
  if (result == 1) SaveScreen();
}

// MCX.EXE 2.99.7.2601 @ 0x00700800 ?LoadCampaignCDTester@@YAXJ@Z (LoadCampaignCDTester)
void LoadCampaignCDTester(int32_t result) {
  if (result == 1) LoadScreen();
}

// MCX.EXE 2.99.7.2601 @ 0x00700810 ?SoloCampaignCDTester@@YAXJ@Z (SoloCampaignCDTester)
void SoloCampaignCDTester(int32_t result) {
  if (result == 1) SoloLoadScreen();
}

// MCX.EXE 2.99.7.2601 @ 0x00701200 ?SaveScreen@@YAXXZ (SaveScreen)
void SaveScreen() {
  if (!checkVersionAndDisc(SaveCampaignCDTester)) return;
  if (logFields.missionNumber != -1) {
    logFields.mainScreen->ShowGUIWindow(0);
    logFields.currentScreen = logFields.fileScreenB;
    logFields.fileScreenB->ShowGUIWindow(1);
    logFields.screenState = 6;
    pane(logFields.fileScreenB)->setSelectedFile(-1);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00701b10 ?LoadScreen@@YAXXZ (LoadScreen)
void LoadScreen() {
  if (!checkVersionAndDisc(LoadCampaignCDTester)) return;
  logFields.mainScreen->ShowGUIWindow(0);
  logFields.currentScreen = logFields.fileScreenA;
  logFields.fileScreenA->ShowGUIWindow(1);
  logFields.screenState = 5;
  pane(logFields.fileScreenA)->setSelectedFile(-1);
}

// MCX.EXE 2.99.7.2601 @ 0x00701e80 ?SoloLoadScreen@@YAXXZ (SoloLoadScreen)
void SoloLoadScreen() {
  if (!checkVersionAndDisc(SoloCampaignCDTester)) return;
  logFields.mainScreen->ShowGUIWindow(0);
  LoadingSolo = 1;
  logFields.currentScreen = logFields.fileScreenA;
  logFields.fileScreenA->ShowGUIWindow(1);
  logFields.screenState = 5;
  pane(logFields.fileScreenA)->setSelectedFile(-1);
}

// MCX.EXE 2.99.7.2601 @ 0x00702c50 ?LoadGame@@YAXXZ (LoadGame)
void LoadGame() {
  FileScrollPane* list = pane(logFields.fileScreenA);
  if (!chosen(list)) return;
  const char* name = list->names[list->selected];
  logMainHooks.stopDigitalMusic();
  logFields.briefingScreen->shownBox = nullptr;
  const bool notSolo = LoadingSolo == 0;
  const char* ext = ".sav";
  if (!notSolo) {
    LoadingSolo = 0;
    ext = ".sol";
  }
  Solo = !notSolo;
  LastLogisticsMissionState = 0;
  if (logMainHooks.loadCampaign(name, ext, 0, 1) == 0) {
    logFields.fileScreenB->ShowGUIWindow(0);
    briefingScreenHooks.setUpBriefingScreen(0);
    logMainHooks.playDigitalMusic(0x16, true);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00702d20 ?LoadMPGame@@YAXXZ (LoadMPGame)
void LoadMPGame() {
  FileScrollPane* list = pane(logFields.fileScreenA);
  if (chosen(list) && multiPlayerHooks.loadMission != nullptr)
    multiPlayerHooks.loadMission(logFields.sessionScreen, list->names[list->selected]);
}

// MCX.EXE 2.99.7.2601 @ 0x00702d60 ?SaveWorkedCallback@@YAXJ@Z (SaveWorkedCallback)
void SaveWorkedCallback(int32_t) {
  logFields.fileScreenB->ShowGUIWindow(0);
  if (logFields.previousScreenState == 2) {
    briefingScreenHooks.setUpPurchaseScreen(0);
  } else if (logFields.previousScreenState != 4) {
    briefingScreenHooks.setUpBriefingScreen(0);
  } else {
    briefingScreenHooks.setUpRepairScreen(0);
  }
  logMainHooks.playDigitalMusic(0x16, true);
}

// MCX.EXE 2.99.7.2601 @ 0x00702dd0 ?SaveGameCallback@@YAXXZ (SaveGameCallback)
void SaveGameCallback() {
  int32_t result = -1;
  FileScrollPane* list = pane(logFields.fileScreenB);
  if (list == nullptr) return;
  if (chosen(list)) {
    const char* name = list->names[list->selected];
    if (name != nullptr) {
      logMainHooks.stopDigitalMusic();
      result = logMainHooks.saveCampaign(name);
    }
  }
  if (result != 0) list->setSelectedFile(-1);
  list->getAllFiles(".sav", true);
  list->drawFiles();
  if (result == 0) {
    char text[256];
    cLoadString(thisInstance, 0x76, text, 0xfe);
    ReusableDialog* dialog = logFields.reusableDialog;
    dialog->setText(text);
    dialog->setTwoButton(0);
    dialog->callbackRoutine = SaveWorkedCallback;
    dialog->button1->setUpPicture("bh_okay.tga");
    dialog->button1->setDownPicture("bg_okay.tga");
    dialog->button1->disabled = 0;
    dialog->button1->draw();
    dialog->timeout = 3000;
    dialog->activate();
    if (list->nameEdit != nullptr) list->nameEdit->destroy();
  }
  logMainHooks.playDigitalMusic(0x16, true);
}

// MCX.EXE 2.99.7.2601 @ 0x00702f50 ?ClearForSaveGameCallback@@YAXXZ (ClearForSaveGameCallback)
void ClearForSaveGameCallback() {
  FileScrollPane* list = pane(logFields.fileScreenB);
  if (!chosen(list)) return;
  FullPathFileName path;
  path.init(list->directory, list->names[list->selected], ".sav");
  // FIX (A): docs/fixes.md (LogMainHooks): SetFileAttributesA (0x00702f99) is not called
  if (win32::DeleteFileA(path.fullName)) SaveGameCallback();
}

// MCX.EXE 2.99.7.2601 @ 0x00702fc0 ?SaveGame@@YAXXZ (SaveGame)
void SaveGame() {
  FileScrollPane* list = pane(logFields.fileScreenB);
  if (!chosen(list)) return;
  lTextObject* edit = list->nameEdit;
  if (edit != nullptr && edit->parent == list) {
    const char* typed = edit->buffer;
    if (typed[0] == 0) typed = EmptyFile;
    char*& slot = list->names[list->selected];
    logisticsHeap->free(slot);
    slot = static_cast<char*>(logisticsHeap->malloc(std::strlen(typed) + 1));
    std::strcpy(slot, typed);
  }
  char** slot = &list->names[list->selected];
  char* name = *slot;
  if (name == nullptr) return;
  FullPathFileName path;
  if (std::strcmp(EmptyFile, name) == 0) {
    const char* directory = list->directory;
    for (int32_t index = 0; index < 1000; ++index) {
      char format[0x95];
      char numbered[200];
      cLoadString(thisInstance, 0x37c, format, 0x95);
      std::snprintf(numbered, sizeof numbered, format, index);
      path.init(directory, numbered, ".sav");
      if (fileExists(path.fullName) == 0) {
        logisticsHeap->free(*slot);
        *slot = static_cast<char*>(logisticsHeap->malloc(std::strlen(numbered) + 1));
        std::strcpy(*slot, numbered);
        break;
      }
    }
  }
  path.init(list->directory, name, ".sav");
  if (fileExists(path.fullName) == 0) {
    SaveGameCallback();
    return;
  }
  char text[256];
  cLoadString(thisInstance, 0x75, text, 0xfe);
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->setText(text);
  dialog->setTwoButton(1);
  dialog->callbackRoutine = nullptr;
  dialog->button1->setUpPicture("bh_okay.tga");
  dialog->button1->setDownPicture("bg_okay.tga");
  dialog->button1->callback()->setExec(ClearForSaveGameCallback);
  dialog->button2->setUpPicture("bh_cancl.tga");
  dialog->button2->setDownPicture("bg_cancl.tga");
  dialog->activate();
}

// MCX.EXE 2.99.7.2601 @ 0x00703310 ?DeleteCallbackTrue@@YAXXZ (DeleteCallbackTrue)
void DeleteCallbackTrue() {
  FileScrollPane* list = shownPane();
  if (!chosen(list)) return;
  const char* ext = LoadingSolo == 0 ? ".sav" : ".sol";
  deleteSaved(list->directory, list->names[list->selected], ext);
  list->setSelectedFile(-1);
  aObject* redrawn;
  if (LoadingSolo == 0) {
    pane(logFields.fileScreenA)->getAllFiles(".sav", true);
    pane(logFields.fileScreenA)->draw();
    pane(logFields.fileScreenB)->getAllFiles(".sav", true);
    redrawn = logFields.fileScreenB;
  } else {
    pane(logFields.fileScreenA)->getAllFiles(".sol", true);
    redrawn = logFields.fileScreenA;
  }
  pane(redrawn)->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x00703470 ?DeleteCallbackFalse@@YAXXZ (DeleteCallbackFalse)
void DeleteCallbackFalse() {
  FileScrollPane* list = shownPane();
  if (list != nullptr && list->nameEdit != nullptr) list->nameEdit->destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x007034c0 ?DeleteGame@@YAXXZ (DeleteGame)
void DeleteGame() {
  FileScrollPane* list = shownPane();
  if (!chosen(list)) return;
  char text[256];
  cLoadString(thisInstance, 0x74, text, 0xfe);
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->setText(text);
  dialog->setTwoButton(1);
  dialog->callbackRoutine = nullptr;
  dialog->button1->setUpPicture("bh_okay.tga");
  dialog->button1->setDownPicture("bg_okay.tga");
  dialog->button1->callback()->setExec(DeleteCallbackTrue);
  dialog->button2->setUpPicture("bh_cancl.tga");
  dialog->button2->setDownPicture("bg_cancl.tga");
  dialog->button2->callback()->setExec(DeleteCallbackFalse);
  dialog->activate();
  if (list->nameEdit != nullptr) list->nameEdit->destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x00705dd0 ?LoadSaveScreenHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (LoadSaveScreenHandleEvent)
void LoadSaveScreenHandleEvent(aObject* screen, aEvent* event) {
  if (event->type != 0x1e) return;
  GenericScreen* generic = static_cast<GenericScreen*>(screen);
  if (event->wParam == 1) {
    generic->actionButton->disabled = 0;
    generic->actionButton->draw();
    generic->deleteButton->disabled = 1;
    generic->deleteButton->draw();
    FileScrollPane* list = generic->filePane;
    if (chosen(list) && std::strcmp(list->names[list->selected], EmptyFile) != 0) {
      generic->deleteButton->disabled = 0;
      generic->deleteButton->draw();
    }
  } else if (event->wParam == 2) {
    generic->actionButton->disabled = 1;
    generic->actionButton->draw();
    generic->deleteButton->disabled = 1;
    generic->deleteButton->draw();
  } else if (event->wParam == 5 && screen == logFields.fileScreenB) {
    logGenHooks.playSample(generic->actionButton->clickSound);
    SaveGame();
  }
}
