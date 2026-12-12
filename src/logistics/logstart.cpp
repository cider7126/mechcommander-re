#include <cstring>

#include "HonorB.h"
#include "Lib/File.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "Sound/soundsys.h"

LogStartHooks logStartHooks;

// 0x00700aa0 to 0x00700d04, 0x00700e50 to 0x00701097: the drive scan C: to Z: for the CD with \data\tiles\gtiles90.pak.
// FIX (A): docs/fixes.md (NewCampaign): the game's folder is the one disc, as checkForCDInDrive finds it, and no path names a drive.
bool discFound() {
  FullPathFileName pak;
  pak.init(".", "\\data\\tiles\\gtiles90", ".pak");
  return pak.fullName != nullptr && fileExists(pak.fullName) != 0;
}

// 0x00700d05 to 0x00700e4c, 0x00701098 to 0x007012ae: no CD in a drive; the dialog with the retry button's routine.
void askForDisc(void (*tester)(int32_t)) {
  char text[0x162];
  cLoadString(thisInstance, 0x4e8, text, 0x162);
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->setText(text);
  dialog->setTwoButton(1);
  dialog->callbackRoutine = tester;
  dialog->button1->setUpPicture("bh_okay.tga");
  dialog->button1->setDownPicture("bg_okay.tga");
  dialog->button1->callback()->setExec(nullptr);
  dialog->button1->result = 1;
  dialog->button2->setUpPicture("bh_cancl.tga");
  dialog->button2->setDownPicture("bg_cancl.tga");
  dialog->button2->callback()->setExec(nullptr);
  dialog->keepCallback = 1;
  dialog->button2->result = 2;
  dialog->activate();
}

namespace {
// 0x00700aa0, 0x00700e50: the tail NewCampaign and NewMCXCampaign share.
void startCampaign(const char* mission, const char* start, bool planet) {
  soundSystem->stopDigitalMusic();
  soundSystem->playBettySample(0x19);
  std::strcpy(missionName, mission);
  events.mission->initAgain(missionName);
  Logistics& log = *static_cast<Logistics*>(globalLogPtr);
  if (planet) events.CurPlanet = 0;
  Solo = 0;
  LastLogisticsMissionState = 0;
  log.loadCampaign(start, ".pkk", 0, 0);
  logFields.briefingScreen->shownBox = nullptr;
  log.setUpBriefingScreen(0);
  logFields.mainScreen->ShowGUIWindow(0);
}
}

// MCX.EXE 2.99.7.2601 @ 0x007007c0 ?NewCampaignCDTester@@YAXJ@Z (NewCampaignCDTester)
void NewCampaignCDTester(int32_t result) {
  if (result == 1) NewCampaign();
}

// MCX.EXE 2.99.7.2601 @ 0x007007d0 ?MCXCampaignCDTester@@YAXJ@Z (MCXCampaignCDTester)
void MCXCampaignCDTester(int32_t result) {
  if (result == 1) NewMCXCampaign();
}

// MCX.EXE 2.99.7.2601 @ 0x00700aa0 ?NewCampaign@@YAXXZ (NewCampaign)
// FIX (A): docs/fixes.md (NewCampaign): the registry's version check and write are hooks.
void NewCampaign() {
  if (logStartHooks.checkRegistryVersion != nullptr && !logStartHooks.checkRegistryVersion() &&
      logStartHooks.writeRegistryVersion != nullptr)
    logStartHooks.writeRegistryVersion();
  if (!discFound()) {
    askForDisc(NewCampaignCDTester);
    return;
  }
  startCampaign("mechcmdr1", "start0", true);
}

// MCX.EXE 2.99.7.2601 @ 0x00700e50 ?NewMCXCampaign@@YAXXZ (NewMCXCampaign)
// FIX (A): docs/fixes.md (NewCampaign): the registry's version check and write are hooks.
void NewMCXCampaign() {
  if (logStartHooks.checkRegistryVersion != nullptr && !logStartHooks.checkRegistryVersion() &&
      logStartHooks.writeRegistryVersion != nullptr)
    logStartHooks.writeRegistryVersion();
  if (!discFound()) {
    askForDisc(MCXCampaignCDTester);
    return;
  }
  startCampaign("xmechcmdr1", "xstart0", false);
}
