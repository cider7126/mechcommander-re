#include <cstdint>
#include <cstdio>
#include <cstring>

#include "HonorB.h"
#include "crt/atol.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Lib/win32file.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/logsession.h"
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

LogRegistryHooks logRegistryHooks;

namespace {
const char* const mcxRegistryKey = "Software\\Fasa Interactive\\MechCommander Expansion";  // 0x0079ef74
}

// MCX.EXE 2.99.7.2601 @ 0x00700840 ?CheckRegistryVersionNumber@@YA_NXZ (CheckRegistryVersionNumber)
// FIX (A): docs/fixes.md (CheckRegistryVersionNumber): the registry is a hook; a key that didn't open isn't closed.
bool CheckRegistryVersionNumber() {
  uint32_t key = 0;
  if (logRegistryHooks.openKey == nullptr || logRegistryHooks.openKey(mcxRegistryKey, &key) != 0) return false;
  char found[100] = {};
  char wanted[100] = {};
  uint32_t size = 0x63;
  if (logRegistryHooks.queryValue != nullptr) logRegistryHooks.queryValue(key, "Version", found, &size);
  cLoadString(nullptr, 0x282, wanted, 0x63);
  if (std::strncmp(found, wanted, 0xd) == 0 && found[0xd] == '.') return true;
  if (logRegistryHooks.closeKey != nullptr) logRegistryHooks.closeKey(key);
  return false;
}

// MCX.EXE 2.99.7.2601 @ 0x00700950 ?WriteRegistryVersionNumber@@YAXXZ (WriteRegistryVersionNumber)
// FIX (A): docs/fixes.md (CheckRegistryVersionNumber): the registry is a hook; a key that didn't open isn't closed;
// the version text has room for its added dot (the original's buffer ends at its key handle).
void WriteRegistryVersionNumber() {
  uint32_t key = 0;
  if (logRegistryHooks.openKey == nullptr || logRegistryHooks.openKey(mcxRegistryKey, &key) != 0) return;
  char text[0x68] = {};
  cLoadString(nullptr, 0x282, text, 0x63);
  std::strcat(text, ".");
  if (logRegistryHooks.setValue != nullptr)
    logRegistryHooks.setValue(key, "Version", text, uint32_t(std::strlen(text)) + 1);
  cLoadString(nullptr, 0x384, text, 0x63);
  if (logRegistryHooks.setValue != nullptr)
    logRegistryHooks.setValue(key, "Language", text, uint32_t(std::strlen(text)) + 1);
  if (logRegistryHooks.closeKey != nullptr) logRegistryHooks.closeKey(key);
}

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

LogNetHooks logNetHooks;

// FIX (A): docs/fixes.md (LogNetCalls)
LogNetCalls logNetCalls = {
    [](SessionManager* m) { return m->isModemAvailable(); },
    [](SessionManager* m) { return m->isIPXAvailable(); },
    [](SessionManager* m) { return m->isTCPAvailable(); },
    [](SessionManager* m) { return m->FindModems(); },
    [](SessionManager* m, int32_t index) { return m->GetModemName(index); },
    [](SessionManager* m) { m->ConnectIPX(); },
    [](SessionManager* m, const char* address) { m->ConnectTCP(address); },
    [](SessionManager* m, const char* phone, const char* modem) { return m->ConnectModem(phone, modem); },
    [](SessionManager* m, uint32_t port, uint32_t baud, uint32_t stop, uint32_t parity, uint32_t flow) {
      return m->ConnectComPort(port, baud, stop, parity, flow);
    },
    [](SessionManager* m) { return m->Dial(); },
    [](SessionManager* m) { m->CancelDialing(); },
    [](SessionManager* m) { return m->LockSession(); },
    [](SessionManager* m, FIDPSession* session) { return m->GetPlayers(session); },
    [](SessionManager* m, const LinkUpGuid* guid) { return m->FindMatchingSession(guid); },
    [](SessionManager* m, const LinkUpGuid* guid, const char* name) { return m->JoinSession(guid, name); },
    [](MultiPlayer* mp, const char* name, const char* player, int32_t maxPlayers) { return mp->createSession(name, player, maxPlayers); },
    [](MultiPlayer* mp, const char* name, const char* player) { return mp->joinSession(name, player); },
};

namespace {
MultiPlayer* netPlayer() { return static_cast<MultiPlayer*>(events.MPlayer); }
// FIX (A): docs/fixes.md (M1b menus): no MPlayer or no session manager: the network is not there, the call is skipped.
SessionManager* netManager() {
  MultiPlayer* mp = netPlayer();
  return mp != nullptr ? static_cast<SessionManager*>(mp->sessionManager) : nullptr;
}
// FIX (A): docs/fixes.md (M1b menus): a screen or element that is not there is skipped; the original reads through 0.
aObject* elementOf(aObject* screen, int32_t index) {
  GenericScreen* generic = static_cast<GenericScreen*>(screen);
  if (generic == nullptr || generic->elements == nullptr || index < 0 || index >= generic->numElements) return nullptr;
  return generic->elements[index];
}
lTextObject* textOf(aObject* screen, int32_t index) { return static_cast<lTextObject*>(elementOf(screen, index)); }
lScrollTextObject* listOf(aObject* screen, int32_t index) { return static_cast<lScrollTextObject*>(elementOf(screen, index)); }
void showWindow(aObject* object, int32_t show) {
  if (object != nullptr) object->ShowGUIWindow(show);
}
void setDisabled(aObject* button, int32_t disabled) {
  if (button == nullptr) return;
  static_cast<lButton*>(button)->disabled = disabled;
  button->draw();
}
void showBlock(aObject* screen, int32_t index) {
  if (screen != nullptr) static_cast<MCSplashScreen*>(screen)->showBlock(index);
}
const char* playerName(char* buffer) {
  uint32_t size = 0x3f;
  return MyGetUserName(buffer, &size) != 0 ? buffer : "Player";
}
void setScreen(aObject* from, aObject* to, int32_t state) {
  showWindow(from, 0);
  showWindow(to, 1);
  logFields.currentScreen = to;
  logFields.screenState = state;
}

void dialogText(ReusableDialog* dialog, int32_t id, int32_t size, int32_t two) {
  char text[0x200];
  cLoadString(thisInstance, uint32_t(id), text, size);
  dialog->setText(text);
  dialog->setTwoButton(two);
}
void oneButton(ReusableDialog* dialog, const char* up, const char* down) {
  dialog->button1->setUpPicture(up);
  dialog->button1->setDownPicture(down);
  dialog->button1->disabled = 0;
  dialog->button1->draw();
}
void secondButton(ReusableDialog* dialog, const char* up, const char* down) {
  dialog->button2->setUpPicture(up);
  dialog->button2->setDownPicture(down);
  dialog->button2->disabled = 0;
  dialog->button2->draw();
}
// 0x00703690, 0x00703810: a list with a game chosen goes back to none chosen, its guid read from the object's own words
// before its list (+0x4e8 to +0x4f4: the original's copy).
void clearGameChoice(GameList* games) {
  if (games == nullptr || games->numGames < 0) return;
  games->selected = -1;
  games->selectedGuid[0] = uint32_t(games->unused4e8);
  games->selectedGuid[1] = uint32_t(games->scrolling);
  games->selectedGuid[2] = uint32_t(games->tabColumn);
  games->selectedGuid[3] = uint32_t(games->fontSize);
}
// FIX (A): docs/fixes.md (M1b menus): no player list: no players.
int32_t playersInSession(SessionManager* manager) {
  FLinkedList<FIDPPlayer>* players = logNetCalls.getPlayers(manager, nullptr);
  return players != nullptr ? players->count : 0;
}
aFont* netFontAt(int32_t index) { return (&guiFonts.fonts[0][0])[index]; }
int32_t clampPlayers(lTextObject* text) {
  int32_t players = text != nullptr && text->buffer != nullptr ? int32_t(crtAtol(text->buffer)) : 2;  // FIX (A): docs/fixes.md (M1b menus)
  return players < 2 ? 2 : players > 6 ? 6 : players;
}
}

// MCX.EXE 2.99.7.2601 @ 0x007007e0 ?MPXCampaignCDTester@@YAXJ@Z (MPXCampaignCDTester)
void MPXCampaignCDTester(int32_t result) {
  if (result == 1) ConnectScreen();
}

// MCX.EXE 2.99.7.2601 @ 0x00706410 ?SaveUserName@@YAXPAD@Z (SaveUserName)
// FIX (A): docs/fixes.md (LogNetHooks): the registry's Player Name is a hook.
void SaveUserName(const char* name) {
  if (name != nullptr && logNetHooks.savePlayerName != nullptr) logNetHooks.savePlayerName(name);
}

// FIX (B): docs/fixes.md (ConnectScreen): the help box under the Internet button, made once, shown while the mouse is over it.
static void makeInternetTip(aObject* screen, aObject* internet) {
  static const char* const text[5] = {"The Internet services this", "button used (Mplayer and the", "MSN Gaming Zone) have shut",
                                      "down. Use Network to host or", "join a game directly."};
  if (internet == nullptr || screen == nullptr) return;
  logHoverTip.button = static_cast<lButton*>(internet);
  const int32_t lineHeight = guiFonts.medWhiteFont->height() + 2;
  for (int32_t i = 0; i < 5; ++i) {
    if (logHoverTip.lines[i] != nullptr) continue;
    auto* line = new lTextObject;
    line->lObject::init(390, 280 + i * lineHeight, 175, lineHeight, nullptr, nullptr);
    line->cursor = -1;
    line->backColorValue = 0xed;
    line->font = guiFonts.medWhiteFont;
    line->initBuffer(0x20, 2);
    line->setStringBuffer(text[i]);
    VFX_pane_wipe(line->lportValue->frame(), 0xed);
    line->ShowGUIWindow(0);
    screen->addChild(line);
    logHoverTip.lines[i] = line;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00701570 ?ConnectScreen@@YAXXZ (ConnectScreen)
// FIX (B): docs/fixes.md (ConnectScreen): the Internet button stays grayed out, with help on hover.
// FIX (A): docs/fixes.md (ConnectScreen): no drive letters to set in the paths; the memory test is a hook.
void ConnectScreen() {
  if (!checkVersionAndDisc(MPXCampaignCDTester)) return;
  aObject* main = logFields.screen4d0;
  if (netPlayer() == nullptr) {
    auto* player = new MultiPlayer;  // MultiPlayer::operator new 0x00604e40, size 0x2458
    if (player != nullptr) player->init();
    events.MPlayer = player;
    Assert(player != nullptr, 0, " Unable to create MultiPlayer object ", nullptr);
    if (player != nullptr) player->init(0x7d000, 0x100, 100);
  }
  showWindow(logFields.mainScreen, 0);
  showWindow(main, 1);
  logFields.currentScreen = main;
  logFields.screenState = 10;
  aObject* modem = elementOf(main, 2);
  aObject* serial = elementOf(main, 3);
  aObject* network = elementOf(main, 4);
  aObject* internet = elementOf(main, 5);
  setDisabled(modem, 1);
  setDisabled(serial, 1);
  setDisabled(network, 1);
  setDisabled(internet, 1);
  if (SessionManager* manager = netManager()) {
    if (logNetCalls.isModemAvailable(manager) != 0) setDisabled(modem, 0);
    if ((manager->connectionTypes & 4) != 0) setDisabled(serial, 0);
    if (logNetCalls.isIPXAvailable(manager) != 0 || logNetCalls.isTCPAvailable(manager) != 0) setDisabled(network, 0);
    // FIX (B): docs/fixes.md (ConnectScreen): Mplayer and the Gaming Zone are gone, so the button stays grayed out.
    if ((manager->connectionTypes & 0x10) != 0 && logMainHooks.internetDisabled == 0) setDisabled(internet, 0);
  }
  if (logMainHooks.internetDisabled != 0) {
    setDisabled(internet, 1);
    makeInternetTip(main, internet);
  }
  const uint32_t physical = logNetHooks.totalPhysical != nullptr ? logNetHooks.totalPhysical() : 0xffffffffu;
  if (physical < 32000000) {
    ReusableDialog* dialog = logFields.reusableDialog;
    dialogText(dialog, 0x371, 0xfe, 0);
    dialog->callbackRoutine = nullptr;
    dialog->button1->setUpPicture("bh_okay.tga");
    dialog->button1->setDownPicture("bg_okay.tga");
    dialog->button1->disabled = 0;
    dialog->button1->draw();
    dialog->activate();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00702830 ?ShowMultiPlayer@@YAXXZ (ShowMultiPlayer)
void ShowMultiPlayer() {
  showWindow(logFields.mainScreen, 0);
  showWindow(logFields.screen4d0, 1);
  Solo = 0;
  logFields.currentScreen = logFields.screen4d0;
  logFields.screenState = 10;
}

// MCX.EXE 2.99.7.2601 @ 0x00703690 ?CancelToConnect@@YAXXZ (CancelToConnect)
void CancelToConnect() {
  whackTimer = 1;
  setScreen(logFields.currentScreen, logFields.screen4d0, 10);
  showBlock(logFields.splashB, 0);
  showBlock(logFields.screen4c4, 0);
  aObject* lan = logFields.splashB;
  clearGameChoice(static_cast<GameList*>(elementOf(lan, 2)));
  if (lScrollTextObject* players = listOf(lan, 3)) players->Clear();
  if (aObject* join = elementOf(lan, 6)) setDisabled(join, 1);
  if (logFields.sessionScreen != nullptr) {
    application->RemoveTimer(static_cast<SessionScreen*>(logFields.sessionScreen)->team1Points, 0);
    application->RemoveTimer(static_cast<SessionScreen*>(logFields.sessionScreen)->team1Points, 0);
  }
  if (netPlayer() != nullptr) logMainHooks.leaveSession();
  if (logFields.networkWindow != nullptr) {
    delete logFields.networkWindow;
    logFields.networkWindow = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00703800 ?CancelToMPlayer@@YAXXZ (CancelToMPlayer)
void CancelToMPlayer() { logMainHooks.killTheGame(); }

// MCX.EXE 2.99.7.2601 @ 0x00703810 ?CancelToLAN@@YAXXZ (CancelToLAN)
void CancelToLAN() {
  setScreen(logFields.currentScreen, logFields.splashB, 0xb);
  showBlock(logFields.splashB, 0);
  clearGameChoice(static_cast<GameList*>(elementOf(logFields.splashB, 2)));
}

// MCX.EXE 2.99.7.2601 @ 0x007038b0 ?CancelToSession@@YAXXZ (CancelToSession)
void CancelToSession() {
  GenericScreen* files = static_cast<GenericScreen*>(logFields.fileScreenA);
  files->cancelButton->callback()->setExec(Cancel);
  files->actionButton->callback()->setExec(LoadGame);
  files->filePane->setMultiplayer(0);
  showWindow(logFields.currentScreen, 0);
  logFields.currentScreen = logFields.sessionScreen;
  logFields.screenState = 8;
  static_cast<Logistics*>(globalLogPtr)->showLogScreen(1, 1);
}

// MCX.EXE 2.99.7.2601 @ 0x00703950 ?ShowModemScreen@@YAXXZ (ShowModemScreen)
void ShowModemScreen() {
  if (netPlayer() != nullptr) {
    lScrollTextObject* list = listOf(logFields.screen4c4, 10);
    char name[64];
    if (lTextObject* nameText = textOf(logFields.screen4c4, 4)) nameText->setStringBuffer(playerName(name));
    SessionManager* manager = netManager();
    if (manager != nullptr) logNetCalls.findModems(manager);
    if (list != nullptr) {
      const int32_t highlight = list->highlightLine[0];
      list->Clear();
      list->highlightLine[0] = highlight;
      list->draw();
      for (int32_t index = 0; manager != nullptr; ++index) {
        char* modem = logNetCalls.getModemName(manager, index);
        if (modem == nullptr) break;
        list->Print(modem, 0x1f);
      }
    }
  }
  showWindow(logFields.screen4d0, 0);
  logFields.currentScreen = logFields.screen4c4;
  showWindow(logFields.screen4c4, 1);
  logFields.screenState = 0xc;
  showBlock(logFields.screen4c4, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x00703a80 ?ShowSerialScreen@@YAXXZ (ShowSerialScreen)
void ShowSerialScreen() {
  char name[64];
  if (lTextObject* nameText = textOf(logFields.screen4bc, 4)) nameText->setStringBuffer(playerName(name));
  showWindow(logFields.screen4d0, 0);
  logFields.currentScreen = logFields.screen4bc;
  showWindow(logFields.screen4bc, 1);
  logFields.screenState = 0xd;
  application->setText(textOf(logFields.screen4bc, 4));
}

// MCX.EXE 2.99.7.2601 @ 0x00703b30 ?DoTheIPXThang@@YAXXZ (DoTheIPXThang)
void DoTheIPXThang() {
  if (SessionManager* manager = netManager()) logNetCalls.connectIPX(manager);
  showWindow(logFields.screen4d0, 0);
  showWindow(logFields.splashB, 1);
  showBlock(logFields.splashB, 0);
  logFields.currentScreen = logFields.splashB;
  logFields.screenState = 0xb;
  application->setText(textOf(logFields.splashB, 4));
}

// MCX.EXE 2.99.7.2601 @ 0x00703bc0 ?DoTheTCPThang@@YAXXZ (DoTheTCPThang)
void DoTheTCPThang() {
  if (SessionManager* manager = netManager()) logNetCalls.connectTCP(manager, "");
  showWindow(logFields.screen4d0, 0);
  showWindow(logFields.splashB, 1);
  showBlock(logFields.splashB, 0);
  logFields.currentScreen = logFields.splashB;
  logFields.screenState = 0xb;
  application->setText(textOf(logFields.splashB, 4));
}

// MCX.EXE 2.99.7.2601 @ 0x00703c50 ?TCPIPXDialogCallback@@YAXJ@Z (TCPIPXDialogCallback)
void TCPIPXDialogCallback(int32_t result) {
  if (result == 1) {
    DoTheIPXThang();
    return;
  }
  if (result == 2) DoTheTCPThang();
}

// MCX.EXE 2.99.7.2601 @ 0x00703c70 ?CallDoTheIPXThang@@YAXJ@Z (CallDoTheIPXThang)
void CallDoTheIPXThang(int32_t) { DoTheIPXThang(); }

// MCX.EXE 2.99.7.2601 @ 0x00703c80 ?CallDoTheTCPThang@@YAXJ@Z (CallDoTheTCPThang)
void CallDoTheTCPThang(int32_t) { DoTheTCPThang(); }

// MCX.EXE 2.99.7.2601 @ 0x00703c90 ?ShowLANScreen@@YAXXZ (ShowLANScreen)
// FIX (A): docs/fixes.md (M1b menus): the game's name stays inside its 512 bytes; no session manager: no dialog.
void ShowLANScreen() {
  char name[64];
  char text[0x200];
  uint32_t size = 0x3f;
  lTextObject* nameText = textOf(logFields.splashB, 4);
  lTextObject* gameText = textOf(logFields.splashB, 10);
  const char* game;
  if (MyGetUserName(name, &size) == 0) {
    if (nameText != nullptr) nameText->setStringBuffer("Player");
    game = "Game";
  } else {
    if (nameText != nullptr) nameText->setStringBuffer(name);
    char format[0x100];
    cLoadString(thisInstance, 0x377, format, 0xfe);
    std::snprintf(text, sizeof text, format, name);
    if (gameText != nullptr) gameText->initBuffer(0x18, 0);
    game = text;
  }
  if (gameText != nullptr) gameText->setStringBuffer(game);
  SessionManager* manager = netManager();
  if (manager == nullptr) return;
  ReusableDialog* dialog = logFields.reusableDialog;
  if (logNetCalls.isIPXAvailable(manager) != 0 && logNetCalls.isTCPAvailable(manager) != 0) {
    dialogText(dialog, 0xa6, 0xfe, 1);
    dialog->callbackRoutine = TCPIPXDialogCallback;
    dialog->button1->setUpPicture("bh_ipx.tga");
    dialog->button1->setDownPicture("bg_ipx.tga");
    dialog->button1->disabled = 0;
    dialog->button1->draw();
    dialog->button1->result = 1;
    dialog->button2->setUpPicture("bh_tcp.tga");
    dialog->button2->setDownPicture("bg_tcp.tga");
    dialog->button2->disabled = 0;
    dialog->button2->draw();
    dialog->button2->result = 2;
    dialog->activate();
    return;
  }
  if (logNetCalls.isIPXAvailable(manager) != 0) {
    dialogText(dialog, 0x36f, 0xfe, 0);
    dialog->callbackRoutine = CallDoTheIPXThang;
    oneButton(dialog, "bh_okay.tga", "bg_okay.tga");
    dialog->activate();
    return;
  }
  if (logNetCalls.isTCPAvailable(manager) != 0) {
    dialogText(dialog, 0x36e, 0xfe, 0);
    dialog->callbackRoutine = CallDoTheTCPThang;
    oneButton(dialog, "bh_okay.tga", "bg_okay.tga");
    dialog->activate();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00704920 ?ShowInternet@@YAXXZ (ShowInternet)
// no longer reached; preserved (FIX (B): docs/fixes.md, ConnectScreen)
void ShowInternet() {
  ReusableDialog* dialog = logFields.reusableDialog;
  dialogText(dialog, 0x352, 0xfe, 1);
  dialog->callbackRoutine = nullptr;
  oneButton(dialog, "bh_okay.tga", "bg_okay.tga");
  dialog->button1->callback()->setExec(DoExitToMplayer);
  secondButton(dialog, "bh_cancl.tga", "bh_cancl.tga");
  dialog->button2->callback()->setExec(DoExitToZone);
  dialog->activate();
}

// MCX.EXE 2.99.7.2601 @ 0x00704810 ?DoExitToMplayer@@YAXXZ (DoExitToMplayer)
// no longer reached; preserved (FIX (B): docs/fixes.md, ConnectScreen)
// FIX (A): docs/fixes.md (LogNetHooks): CreateProcessA("mplaynow.exe") is a hook; unset it fails.
void DoExitToMplayer() {
  if (logNetHooks.launchMPlayNow != nullptr && logNetHooks.launchMPlayNow() != 0) {
    logMainHooks.killTheGame();
    return;
  }
  ReusableDialog* dialog = logFields.reusableDialog;
  dialogText(dialog, 0x353, 0xfe, 0);
  dialog->callbackRoutine = nullptr;
  oneButton(dialog, "bh_okay.tga", "bg_okay.tga");
  dialog->activate();
}

// MCX.EXE 2.99.7.2601 @ 0x007046a0 ?DoExitToZone@@YAXXZ (DoExitToZone)
// no longer reached; preserved (FIX (B): docs/fixes.md, ConnectScreen)
void DoExitToZone() {
  ReusableDialog* dialog = static_cast<ReusableDialog*>(logFields.dialog18ac);
  dialogText(dialog, 0x4e9, 0xfe, 1);
  dialog->callbackRoutine = nullptr;
  oneButton(dialog, "bh_okay.tga", "bg_okay.tga");
  dialog->button1->callback()->setExec(DoExitToZone1);
  secondButton(dialog, "bh_cancl.tga", "bh_cancl.tga");
  dialog->button2->callback()->setExec(nullptr);
  dialog->activate();
}

// MCX.EXE 2.99.7.2601 @ 0x00704a90 ?HostGame@@YAXXZ (HostGame)
// FIX (A): docs/fixes.md (M1b menus): the game's text stays inside its 512 bytes.
void HostGame() {
  lTextObject* nameText = textOf(logFields.splashB, 4);
  const char* name = nameText != nullptr ? nameText->buffer : nullptr;
  SaveUserName(name);
  showBlock(logFields.splashB, 1);
  application->setText(elementOf(logFields.splashB, 11));
  char format[0x100];
  char text[0x200];
  cLoadString(thisInstance, 0x377, format, 0xfe);
  std::snprintf(text, sizeof text, format, name != nullptr ? name : "");
  if (lTextObject* gameText = textOf(logFields.splashB, 10)) gameText->setStringBuffer(text);
}

// MCX.EXE 2.99.7.2601 @ 0x00704b50 ?ResetReadyRoom@@YAXXZ (ResetReadyRoom)
void ResetReadyRoom() {
  aEvent event;
  event.clear();
  event.type = 0x13;
  event.wParam = 0;
  if (aObject* list = elementOf(logFields.splashA, 3)) ReadyRoomPlayerListHandleEvent(list, &event);
  event.clear();
  event.type = 0x1e;
  event.wParam = 4;
  if (aObject* list = elementOf(logFields.splashB, 3)) PlayerListHandleEvent(list, &event);
}

// MCX.EXE 2.99.7.2601 @ 0x00704bd0 ?JoinGame@@YAXXZ (JoinGame)
void JoinGame() {
  SessionManager* manager = netManager();
  if (manager == nullptr) return;
  GameList* games = static_cast<GameList*>(elementOf(logFields.splashB, 2));
  uint32_t* guid = games != nullptr ? games->getSelectedGame() : nullptr;
  FIDPSession* session = guid != nullptr ? logNetCalls.findMatchingSession(manager, reinterpret_cast<const LinkUpGuid*>(guid)) : nullptr;
  if (session != nullptr) {
    lTextObject* nameText = textOf(logFields.splashB, 4);
    const char* name = nameText != nullptr ? nameText->buffer : nullptr;
    SaveUserName(name);
    if (session->desc.dwCurrentPlayers < session->desc.dwMaxPlayers) {
      const int32_t joined = logNetCalls.sessionJoin(manager, &session->desc.guidInstance, name);
      NumLANPlayers = playersInSession(manager);
      if (joined == 0) {
        showWindow(logFields.splashB, 0);
        showWindow(logFields.splashA, 1);
        logFields.currentScreen = logFields.splashA;
        logFields.screenState = 0xe;
        if (aObject* begin = elementOf(logFields.splashA, 2)) setDisabled(begin, 1);
        numReadyRoomTimerTicks = 0;
        ResetReadyRoom();
        return;
      }
    }
  }
  ReusableDialog* dialog = logFields.reusableDialog;
  dialogText(dialog, 0xa7, 0xfe, 0);
  dialog->callbackRoutine = nullptr;
  oneButton(dialog, "bh_okay.tga", "bg_okay.tga");
  dialog->activate();
}

// MCX.EXE 2.99.7.2601 @ 0x00704dd0 ?CreateSession@@YAXXZ (CreateSession)
void CreateSession() {
  if (netManager() != nullptr) {
    lTextObject* gameName = textOf(logFields.splashB, 10);
    lTextObject* nameText = textOf(logFields.splashB, 4);
    logNetCalls.createSession(netPlayer(), gameName != nullptr ? gameName->buffer : nullptr, nameText != nullptr ? nameText->buffer : nullptr,
                               clampPlayers(textOf(logFields.splashB, 11)));
  }
  showWindow(logFields.splashB, 0);
  showWindow(logFields.splashA, 1);
  numReadyRoomTimerTicks = 0;
  logFields.currentScreen = logFields.splashA;
  logFields.screenState = 0xe;
  ResetReadyRoom();
}

// MCX.EXE 2.99.7.2601 @ 0x00704eb0 ?CreateSerialSession@@YAXXZ (CreateSerialSession)
// FIX (A): docs/fixes.md (M1b menus): no MPlayer: no session is made.
void CreateSerialSession() {
  SessionManager* manager = netManager();
  lTextObject* port = textOf(logFields.screen4bc, 5);
  if (manager == nullptr || port == nullptr || port->buffer == nullptr) return;
  const int32_t number = int32_t(crtAtol(port->buffer));
  if (number <= 0 || number >= 5) return;
  logNetCalls.connectComPort(manager, uint32_t(number), 0xe100, 0, 0, 4);
  lTextObject* nameText = textOf(logFields.screen4bc, 4);
  const char* name = nameText != nullptr ? nameText->buffer : nullptr;
  SaveUserName(name);
  if (netPlayer() != nullptr && logNetCalls.createSession(netPlayer(), "SerialGame", name, 2) == 0) {
    showWindow(logFields.screen4bc, 0);
    showWindow(logFields.splashA, 1);
    logFields.currentScreen = logFields.splashA;
    logFields.screenState = 0xe;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00704fb0 ?SerialJoinButtonPressed@@YAXXZ (SerialJoinButtonPressed)
void SerialJoinButtonPressed() {
  if (netPlayer() == nullptr) return;
  lTextObject* nameText = textOf(logFields.screen4bc, 4);
  SaveUserName(nameText != nullptr ? nameText->buffer : nullptr);
  whackTimer = 1;
  lTextObject* port = textOf(logFields.screen4bc, 5);
  if (port == nullptr || port->buffer == nullptr) return;
  const int32_t number = int32_t(crtAtol(port->buffer));
  if (number > 0 && number < 5 && netManager() != nullptr &&
      logNetCalls.connectComPort(netManager(), uint32_t(number), 0xe100, 0, 0, 4) == 0)
    JoinSerialSession();
}

// MCX.EXE 2.99.7.2601 @ 0x00705040 ?JoinSerialSession@@YAXXZ (JoinSerialSession)
void JoinSerialSession() {
  if (netPlayer() == nullptr) return;
  lTextObject* nameText = textOf(logFields.screen4bc, 4);
  if (logNetCalls.joinSession(netPlayer(), "SerialGame", nameText != nullptr ? nameText->buffer : nullptr) != 0) {
    application->AddTimer(logFields.screen4bc, 0, 1000, 0, 0, 0);
    whackTimer = 0;
    ReusableDialog* dialog = logFields.reusableDialog;
    dialogText(dialog, 0xb1, 0xfe, 0);
    dialog->callbackRoutine = nullptr;
    oneButton(dialog, "bh_cancl.tga", "bg_cancl.tga");
    dialog->button1->callback()->setExec(CancelToConnect);
    dialog->activate();
    return;
  }
  if (netManager() != nullptr) NumLANPlayers = playersInSession(netManager());
  showWindow(logFields.screen4bc, 0);
  showWindow(logFields.splashA, 1);
  logFields.currentScreen = logFields.splashA;
  logFields.screenState = 0xe;
  setDisabled(elementOf(logFields.splashA, 2), 1);
  logFields.reusableDialog->deactivate(0);
}

// MCX.EXE 2.99.7.2601 @ 0x00705210 ?JoinModemSession@@YAXXZ (JoinModemSession)
// FIX (A): docs/fixes.md (M1b menus): no MPlayer: no session is joined.
void JoinModemSession() {
  if (netPlayer() == nullptr) return;
  lTextObject* nameText = textOf(logFields.screen4c4, 4);
  if (logNetCalls.joinSession(netPlayer(), "MC Modem Game", nameText != nullptr ? nameText->buffer : nullptr) != 0) {
    application->AddTimer(logFields.screen4c4, 1, 1000, 0, 0, 0);
    whackTimer = 0;
    return;
  }
  if (netManager() != nullptr) NumLANPlayers = playersInSession(netManager());
  showWindow(logFields.screen4c4, 0);
  showWindow(logFields.splashA, 1);
  logFields.currentScreen = logFields.splashA;
  logFields.screenState = 0xe;
  setDisabled(elementOf(logFields.splashA, 2), 1);
  logFields.reusableDialog->deactivate(0);
  whackTimer = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00705310 ?DialModemSession@@YAJXZ (DialModemSession)
int32_t DialModemSession() {
  int32_t result = -1;
  if (netPlayer() != nullptr) {
    lTextObject* nameText = textOf(logFields.screen4c4, 4);
    SaveUserName(nameText != nullptr ? nameText->buffer : nullptr);
    result = netManager() != nullptr ? logNetCalls.dial(netManager()) : -1;
    if (result == 0) {
      JoinModemSession();
      return 0;
    }
    application->AddTimer(logFields.screen4c4, 0, 1000, 0, 0, 0);
    whackTimer = 0;
    result = (result == -0x7788fea2) + 1;
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x007053a0 ?AllGoneCallback@@YAXJ@Z (AllGoneCallback)
void AllGoneCallback(int32_t) {
  ReusableDialog* dialog = logFields.reusableDialog;
  dialogText(dialog, 0xbb, 0xfe, 0);
  dialog->callbackRoutine = nullptr;
  oneButton(dialog, "bh_okay.tga", "bg_okay.tga");
  dialog->button1->callback()->setExec(nullptr);
  dialog->activate();
}

// MCX.EXE 2.99.7.2601 @ 0x00705470 ?GOCallback@@YAXXZ (GOCallback)
void GOCallback() {
  if (netPlayer() == nullptr) return;
  showWindow(logFields.currentScreen, 0);
  logFields.currentScreen = logFields.sessionScreen;
  static_cast<Logistics*>(globalLogPtr)->showLogScreen(1, 1);
  logFields.screenState = 8;
  static_cast<SessionScreen*>(logFields.sessionScreen)->activate(0);
  if (netManager() != nullptr) {
    logNetCalls.lockSession(netManager());
    return;
  }
  logFields.reusableDialog->callbackRoutine = AllGoneCallback;
}

// MCX.EXE 2.99.7.2601 @ 0x007054f0 ?GO@@YAXXZ (GO)
void GO() {
  SessionManager* manager = netManager();
  if (manager == nullptr || manager->currentSession == nullptr) return;
  int32_t maxPlayers;
  if (manager->connectionType == 2 || manager->connectionType == 1)
    maxPlayers = clampPlayers(textOf(logFields.splashB, 11));
  else
    maxPlayers = manager->connectionType != 0x10 ? 2 : 6;
  const int32_t players = int32_t(manager->currentSession->desc.dwCurrentPlayers);
  Assert(players <= maxPlayers, uint32_t(players), " How'd we get too many players? ", nullptr);
  GOCallback();
}

// MCX.EXE 2.99.7.2601 @ 0x00705590 ?Leave@@YAXXZ (Leave)
void Leave() {}

// MCX.EXE 2.99.7.2601 @ 0x007055a0 ?WaitForCall@@YAXXZ (WaitForCall)
void WaitForCall() {
  if (netManager() != nullptr) {
    lScrollTextObject* list = listOf(logFields.screen4c4, 10);
    char modem[0x100];
    if (list != nullptr && list->getTextLine(list->highlightLine[0] + 1, modem, 0xff) != 0) {
      logNetCalls.connectModem(netManager(), "", modem);
      lTextObject* nameText = textOf(logFields.screen4c4, 4);
      const char* name = nameText != nullptr ? nameText->buffer : nullptr;
      SaveUserName(name);
      logNetCalls.createSession(netPlayer(), "MC Modem Game", name, 2);
    }
  }
  if (lTextObject* players = textOf(logFields.splashB, 11)) players->initBuffer(2, 1);
  showWindow(logFields.screen4c4, 0);
  setDisabled(elementOf(logFields.splashA, 2), 0);
  showWindow(logFields.splashA, 1);
  logFields.currentScreen = logFields.splashA;
  logFields.screenState = 0xe;
  application->setText(textOf(logFields.screen4c4, 4));
  application->AddTimer(textOf(logFields.screen4c4, 4), 0,
                        int32_t(logGenHooks.caretBlinkTime ? logGenHooks.caretBlinkTime() : 530), 0, 0, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x00705720 ?GetNumber@@YAXXZ (GetNumber)
void GetNumber() {
  application->setText(elementOf(logFields.screen4c4, 5));
  showBlock(logFields.screen4c4, 1);
}

// MCX.EXE 2.99.7.2601 @ 0x00705760 ?CancelDial@@YAXXZ (CancelDial)
void CancelDial() {
  whackTimer = 1;
  if (netManager() != nullptr) logNetCalls.cancelDialing(netManager());
}

// MCX.EXE 2.99.7.2601 @ 0x00705780 ?Dial@@YAXXZ (Dial)
void Dial() {
  GenericScreen* modem = static_cast<GenericScreen*>(logFields.screen4c4);
  lScrollTextObject* list = listOf(modem, 10);
  if (netPlayer() == nullptr) return;
  if (netManager() == nullptr) return;
  char number[0x100];
  if (list == nullptr || list->getTextLine(list->highlightLine[0] + 1, number, 0xff) == 0) return;
  lTextObject* phone = textOf(modem, 5);
  logNetCalls.connectModem(netManager(), phone != nullptr ? phone->buffer : nullptr, number);
  const int32_t result = DialModemSession();
  Assert(result != 1, 0, " Not currently connected to a modem ", nullptr);
  ReusableDialog* dialog = logFields.reusableDialog;
  switch (result) {
    case 0:
      showWindow(logFields.screen4c4, 0);
      showWindow(logFields.splashA, 1);
      logFields.currentScreen = logFields.splashA;
      logFields.screenState = 0xe;
      setDisabled(elementOf(logFields.splashA, 2), 1);
      return;
    case 1:
    case 3:
      dialogText(dialog, 0xb3, 0xfe, 0);
      dialog->callbackRoutine = nullptr;
      oneButton(dialog, "bh_okay.tga", "bg_okay.tga");
      break;
    case 2:
      application->AddTimer(logFields.screen4c4, 0, 1000, 0, 0, 0);
      whackTimer = 0;
      dialogText(dialog, 0xb2, 0xfe, 0);
      dialog->callbackRoutine = nullptr;
      oneButton(dialog, "bh_cancl.tga", "bg_cancl.tga");
      dialog->button1->callback()->setExec(CancelDial);
      break;
    default:
      return;
  }
  dialog->activate();
}

// MCX.EXE 2.99.7.2601 @ 0x00705a50 ?ImageHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (ImageHandleEvent)
void ImageHandleEvent(aObject* object, aEvent* event) {
  if (object->parent != nullptr) object->parent->handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x00705a70 ?ModemListHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (ModemListHandleEvent)
void ModemListHandleEvent(aObject* object, aEvent* event) {
  if (event->type != 1) return;
  auto* list = static_cast<lScrollTextObject*>(object);
  const int32_t row = (list->firstPixel + event->y - list->globalY()) / (netFontAt(list->fontSize)->height() + 4);
  if (list->getTextLine(row + 1, nullptr, 0) != 0) {
    list->highlightLine[0] = row;
    list->draw();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00705ae0 ?PlayerListHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (PlayerListHandleEvent)
void PlayerListHandleEvent(aObject* object, aEvent* event) {
  if (event->type != 0x1e) return;
  auto* list = static_cast<lScrollTextObject*>(object);
  if (event->wParam == 3) {
    SessionManager* manager = netManager();
    if (object->parent != nullptr && manager != nullptr) {
      GameList* games = static_cast<GameList*>(elementOf(object->parent, 2));
      list->Clear();
      if (games != nullptr && games->selected > -1) {
        FIDPSession* session = logNetCalls.findMatchingSession(manager, reinterpret_cast<const LinkUpGuid*>(games->getSelectedGame()));
        FLinkedList<FIDPPlayer>* players = session != nullptr ? logNetCalls.getPlayers(manager, session) : nullptr;
        if (players != nullptr) {
          int32_t count = players->count;
          players->current = players->head;
          while (count > 0) {
            FIDPPlayer* player = players->ReadAndNext();
            if (player != nullptr) list->Print(player->shortName, 0x1f);
            --count;
          }
        }
      }
      list->draw();
    }
  } else if (event->wParam == 4) {
    list->Clear();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00705be0 ?ReadyRoomPlayerListHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (ReadyRoomPlayerListHandleEvent)
void ReadyRoomPlayerListHandleEvent(aObject* object, aEvent* event) {
  SessionManager* manager = netManager();
  if (event->type != 0x13 || manager == nullptr) return;
  auto* list = static_cast<lScrollTextObject*>(object);
  FIDPSession* session = manager->currentSession;
  ++numReadyRoomTimerTicks;
  if (session != nullptr) {
    if (manager->isServer == 0 && launchedFromLobby == 0) {
      if (sessionScreenHooks.sendPing != nullptr)
        sessionScreenHooks.sendPing(manager);
      else
        manager->SendPing();
    }
    list->Clear();
    FLinkedList<FIDPPlayer>* players = logNetCalls.getPlayers(manager, session);
    if (players != nullptr) {
      for (FLink<FIDPPlayer>* node = players->head; node != nullptr && node->data != nullptr; node = node->next) {
        FIDPPlayer* player = node->data;
        if (launchedFromLobby == 0) {
          char line[0x100];
          std::snprintf(line, sizeof line, "%s  %04d ms", player->shortName, int32_t(player->lastLatency));  // FIX (A): docs/fixes.md (M1b menus)
          list->Print(line, 0x1f);
        } else {
          list->Print(player->shortName, 0x1f);
        }
      }
      if (manager->isServer != 0) setDisabled(elementOf(logFields.splashA, 2), players->count < 2);
    }
  }
  list->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x00705d30 ?LanScreenHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (LanScreenHandleEvent)
// FIX (A): docs/fixes.md (M1b menus): no session for the game chosen: the join button stays off.
void LanScreenHandleEvent(aObject* screen, aEvent* event) {
  aObject* games = elementOf(screen, 2);
  aObject* players = elementOf(screen, 3);
  aObject* join = elementOf(screen, 6);
  if (event->type == 0x13) {
    if (games != nullptr) games->handleEvent(event);
    if (players != nullptr) players->handleEvent(event);
  } else if (event->type == 0x1e) {
    if (event->wParam == 3) {
      SessionManager* manager = netManager();
      uint32_t* guid = games != nullptr ? static_cast<GameList*>(games)->getSelectedGame() : nullptr;
      FIDPSession* session =
          manager != nullptr && guid != nullptr ? logNetCalls.findMatchingSession(manager, reinterpret_cast<const LinkUpGuid*>(guid)) : nullptr;
      if (players != nullptr) players->handleEvent(event);
      setDisabled(join, session == nullptr || session->desc.dwMaxPlayers <= session->desc.dwCurrentPlayers);
    } else if (event->wParam == 4) {
      if (players != nullptr) players->handleEvent(event);
      setDisabled(join, 1);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00705f00 ?ComPortTextHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (ComPortTextHandleEvent)
// FIX (bug): docs/fixes.md (ComPortTextHandleEvent): the two events it builds leave most of their bytes unset in the original.
void ComPortTextHandleEvent(aObject* object, aEvent* event) {
  if (event->type != 10) return;
  auto* text = static_cast<lTextObject*>(object);
  int32_t valid = 0;
  const char* buffer = text->buffer;
  if (buffer != nullptr && buffer[0] != '\0' && event->lParam != 999) {
    if (crtAtol(buffer) < 5 && crtAtol(buffer) != 0) {
      valid = 1;
    } else {
      aEvent backspace;
      backspace.clear();
      backspace.type = 10;
      backspace.key = 8;
      backspace.lParam = 999;
      object->handleEvent(&backspace);
    }
  }
  aEvent notice;
  notice.clear();
  notice.type = 0x1e;
  notice.wParam = 6;
  notice.lParam = valid;
  if (object->parent != nullptr) object->parent->handleEvent(&notice);
}

// MCX.EXE 2.99.7.2601 @ 0x00705fb0 ?SerialScreenHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (SerialScreenHandleEvent)
void SerialScreenHandleEvent(aObject* screen, aEvent* event) {
  if (event->type == 0x13) {
    application->RemoveTimer(screen, 0);
    if (whackTimer == 0) JoinSerialSession();
  } else if (event->type == 0x1e && event->wParam == 6) {
    setDisabled(elementOf(screen, 2), event->lParam == 0);
    setDisabled(elementOf(screen, 3), event->lParam == 0);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00706020 ?ModemScreenHandleEvent@@YAXPAVaObject@@PAVaEvent@@@Z (ModemScreenHandleEvent)
void ModemScreenHandleEvent(aObject* screen, aEvent* event) {
  if (event->type != 0x13) return;
  if (event->wParam == 0) {
    application->RemoveTimer(screen, 0);
    if (whackTimer == 0) DialModemSession();
  } else if (event->wParam == 1) {
    application->RemoveTimer(screen, 1);
    if (whackTimer == 0) JoinModemSession();
  }
}

namespace {
// 0x00704070: the browser's command from a registry value such as "C:\...\iexplore.exe" -nohome %1: the program, then the
// arguments with the Zone's page where the %1 stood.
// FIX (A): docs/fixes.md (DoExitToZone1): the scan for a quote or a dot stops at the value's 99 bytes (the original reads on through its stack).
void browserCommand(const uint8_t* value, char* path, char* command) {
  const char* v = reinterpret_cast<const char*>(value);
  const uint32_t length = uint32_t(std::strlen(v));
  uint32_t first = 0;
  while (v[first] == '"' || v[first] == ' ') ++first;
  uint32_t end = first;
  while (v[end] != '"' && v[end] != '.' && end < 99) ++end;
  while (v[end] != '"' && v[end] != ' ') {
    if (length <= end) break;
    ++end;
  }
  std::strncpy(path, v + first, end - first);
  path[end - first] = '\0';
  if (end < length) {
    uint32_t percent = end + 1;
    while (v[percent] != '%') {
      if (length <= percent) break;
      ++percent;
    }
    char arguments[0x400];
    if (percent < length) {
      const uint32_t count = percent - (end + 1);
      std::strncpy(arguments, v + end + 1, count);
      arguments[count] = '\0';
      std::snprintf(command, 0x400, "%s%s%s", arguments, "http://www.zone.com/asp/mchxredir.asp", v + percent + 2);
    } else {
      std::strcpy(arguments, v + end + 1);
      std::snprintf(command, 0x400, "%s%s", arguments, " http://www.zone.com/asp/mchxredir.asp");
    }
  } else {
    std::snprintf(command, 0x400, "%s", "http://www.zone.com/asp/mchxredir.asp");
  }
}

int32_t zoneRegistryKeyExists(const char* key) {
  return logNetHooks.registryKeyExists != nullptr ? logNetHooks.registryKeyExists(key) : 0;
}
int32_t zoneEnumValue(const char* key, uint32_t index, char* name, uint32_t* nameSize, uint32_t* type, uint8_t* data,
                      uint32_t* dataSize) {
  return logNetHooks.registryEnumValue != nullptr ? logNetHooks.registryEnumValue(key, index, name, nameSize, type, data, dataSize) : 1;
}
int32_t zoneCreateProcess(const char* application, const char* commandLine, uint32_t* error) {
  *error = 2;
  return logNetHooks.createProcess != nullptr ? logNetHooks.createProcess(application, commandLine, error) : 0;
}
void zoneMessageBox(const char* text, const char* title) {
  if (logNetHooks.messageBox != nullptr) logNetHooks.messageBox(text, title);
}
void zoneWindowMode() {
  if (logNetHooks.initWindowMode != nullptr)
    logNetHooks.initWindowMode();
  else
    InitWindowMode();
}
}

// MCX.EXE 2.99.7.2601 @ 0x00704070 ?DoExitToZone1@@YAXXZ (DoExitToZone1)
// no longer reached; preserved (FIX (B): docs/fixes.md, ConnectScreen)
// FIX (A): docs/fixes.md (DoExitToZone1): the registry, CreateProcessA and MessageBoxA are hooks.
// FIX (bug): docs/fixes.md (DoExitToZone1): the value read is cleared first (the original parses its stack when the read fails);
// the search of the game's key for a value starting with P stops when the values end (the original loops on).
void DoExitToZone1() {
  static const char* const zoneKey = "Software\\Microsoft\\Internet Gaming Zone";
  static const char* const browserKey = "Software\\CLASSES\\http\\shell\\open\\command";
  static const char* const gameKey = "Software\\Fasa Interactive\\MechCommander Expansion";
  char name[0x34] = {};
  uint32_t nameSize = 0x31;
  uint8_t value[100] = {};
  char path[0x400] = {};
  char command[0x400] = {};
  char text[0x400];
  uint32_t error = 0;
  uint32_t type = 0;
  uint32_t valueSize;
  int32_t status;
  if (zoneRegistryKeyExists(zoneKey) != 0) {
    valueSize = 99;
    status = int32_t(uint32_t(zoneEnumValue(browserKey, 0, name, &nameSize, &type, value, &valueSize)));
    browserCommand(value, path, command);
    if (status == 0 && zoneCreateProcess(path, command, &error) == 0) {
      zoneWindowMode();
      std::snprintf(text, sizeof text, "Unable to run Browser:  Error %d", int32_t(error));
      zoneMessageBox(text, "Browser Launch Error");
    }
  } else {
    uint8_t game[100] = {};
    uint32_t gameSize = 99;
    bool opened = false;
    for (uint32_t index = 0;; ++index) {
      if (name[0] == 'P' || name[0] == 'p') {
        opened = true;
        break;
      }
      const int32_t listed = zoneEnumValue(gameKey, index, name, &nameSize, &type, game, &gameSize);
      if (listed != 0) break;
    }
    if (opened) {
      std::snprintf(text, sizeof text, "%s\\zonea502.exe", reinterpret_cast<const char*>(game));
      zoneCreateProcess(text, nullptr, &error);
    }
    valueSize = 99;
    status = zoneEnumValue(browserKey, 0, name, &nameSize, &type, value, &valueSize);
    browserCommand(value, path, command);
    if (status == 0 && zoneCreateProcess(path, command, &error) == 0) {
      zoneWindowMode();
      std::snprintf(text, sizeof text, "Unable to run Browser:  Error %d", int32_t(error));
      zoneMessageBox(text, "Browser Launch Error");
      zoneMessageBox(path, command);
    }
  }
  logMainHooks.killTheGame();
}
