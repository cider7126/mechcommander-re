#include "logistics/logsession.h"
#include "crt/atol.h"
#include "upgrades/widescreen/widescreen.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "HonorB.h"
#include "LinkUp/dpgroup.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/linkup.h"
#include "LinkUp/sessionmanager.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Vfx/vfx3d.h"
#include "crt/splitpath.h"
#include "Vfx/vfx.h"
#include "gui/afont.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logdlg.h"
#include "logistics/logistics.h"
#include "logistics/ticker.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "network/multplyr.h"

SessionScreenHooks sessionScreenHooks;
uint32_t sessionPingUntil = 0;  // 0x00808684
int32_t sessionPinging = 0;     // 0x00808688

namespace {
MultiPlayer* multiPlayer() { return static_cast<MultiPlayer*>(events.MPlayer); }
SessionManager* managerOf(MultiPlayer* mp) { return static_cast<SessionManager*>(mp->sessionManager); }

bool intersects(const GuiRect& a, const GuiRect& b) {
  if (a.left >= a.right || a.top >= a.bottom || b.left >= b.right || b.top >= b.bottom) return false;
  return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

int32_t pointsOf(lTextObject* object) { return object->buffer != nullptr ? int32_t(crtAtol(object->buffer)) : 0; }
}  // namespace

aObject* newSessionScreen() { return new SessionScreen; }

void logActivateSession(aObject* screen, int32_t joined) { static_cast<SessionScreen*>(screen)->activate(joined); }

// MCX.EXE 2.99.7.2601 @ 0x0070cb30 ?init@SessionScreen@@UAEJJJJJPAD@Z (SessionScreen::init)
int32_t SessionScreen::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char* name) {
  uint32_t error = uint32_t(lObject::init(atX, atY, w, h, name, nullptr));
  setPaintRoutine(SessionScreenDrawRoutine);
  Assert(error == 0, error, " Error initing session screen ", nullptr);

  sessionButton = new lToolButton;
  if (sessionButton != nullptr) {
    error = uint32_t(sessionButton->init(2, 0x10, 0xcf, 0x12, nullptr));
    Assert(error == 0, error, " Error initing session button on session screen ", nullptr);
    error = uint32_t(sessionButton->setUpPicture("bn_session.tga"));
    Assert(error == 0, error, " Error initing session button art on session screen ", nullptr);
    error = uint32_t(sessionButton->setDownPicture("bg_session.tga"));
    Assert(error == 0, error, " Error initing session button art on session screen ", nullptr);
    error = uint32_t(sessionButton->setOverPicture("bh_session.tga"));
    Assert(error == 0, error, " Error initing session button art on session screen ", nullptr);
    sessionButton->toggled = -1;
    sessionButton->setEventRoutine(lScreenSwitchEventHandler);
    addChild(sessionButton);
  }

  exitButton = new lToolButton;
  if (exitButton != nullptr) {
    error = uint32_t(exitButton->init(2, 0x22, 0xcf, 0x12, nullptr));
    Assert(error == 0, error, " Error initing session button on session screen ", nullptr);
    error = uint32_t(exitButton->setUpPicture("bn_exit.tga"));
    Assert(error == 0, error, " Error initing session button art on session screen ", nullptr);
    error = uint32_t(exitButton->setDownPicture("bg_exit.tga"));
    Assert(error == 0, error, " Error initing session button art on session screen ", nullptr);
    error = uint32_t(exitButton->setOverPicture("bh_exit.tga"));
    Assert(error == 0, error, " Error initing session button art on session screen ", nullptr);
    exitButton->setEventRoutine(lScreenSwitchEventHandler);
    exitButton->callback()->setExec(launchedFromLobby == 0 ? Cancel : CancelToMPlayer);
    addChild(exitButton);
  }

  loadButton = new lButton;
  if (loadButton != nullptr) {
    error = uint32_t(loadButton->init(0x107, 0xd1, 0x5e, 0x13, nullptr));
    Assert(error == 0, error, " Error initing load button on session screen ", nullptr);
    error = uint32_t(loadButton->setUpPicture("ses_bh_map.tga"));
    Assert(error == 0, error, " Error initing load button art on session screen ", nullptr);
    error = uint32_t(loadButton->setOverPicture("ses_bh_map.tga"));
    Assert(error == 0, error, " Error initing load button art on session screen ", nullptr);
    loadButton->callback()->setExec(LoadMissionCallback);
    error = uint32_t(loadButton->setDownPicture("ses_bg_map.tga"));
    Assert(error == 0, error, " Error initing load button art on session screen ", nullptr);
    error = uint32_t(loadButton->setGrayPicture("ses_bn_map.tga"));
    Assert(error == 0, error, " Error initing load button art on session screen ", nullptr);
    loadButton->SetTransparent(-1);
    addChild(loadButton);
  }

  beginButton = new lButton;
  if (beginButton != nullptr) {
    error = uint32_t(beginButton->init(0x1de + upgrades::widescreen::panelExtra(), 0x1b4, 0x5e, 0x13, nullptr));  // UPGRADE (widescreen): docs/widescreen-screens.md
    Assert(error == 0, error, " Error initing load button on session screen ", nullptr);
    error = uint32_t(beginButton->setUpPicture("ses_bh_begin.tga"));
    Assert(error == 0, error, " Error initing load button art on session screen ", nullptr);
    error = uint32_t(beginButton->setOverPicture("ses_bh_begin.tga"));
    Assert(error == 0, error, " Error initing load button art on session screen ", nullptr);
    error = uint32_t(beginButton->setDownPicture("ses_bg_begin.tga"));
    Assert(error == 0, error, " Error initing load button art on session screen ", nullptr);
    beginButton->callback()->setExec(StartMissionCallback);
    error = uint32_t(beginButton->setGrayPicture("ses_bn_begin.tga"));
    Assert(error == 0, error, " Error initing load button art on session screen ", nullptr);
    addChild(beginButton);
    beginButton->disabled = -1;
    beginButton->display();
    beginButton->SetTransparent(-1);
  }

  description = new lScrollTextObject;
  if (description != nullptr) {
    error = uint32_t(description->init(0x17f, 0x35, 0xdc + upgrades::widescreen::panelExtra(), 0x82, nullptr));  // UPGRADE (widescreen): docs/widescreen-screens.md
    Assert(error == 0, error, " Error initing mission description on session screen ", nullptr);
    description->tab->ShowGUIWindow(0);
    description->scrolling = 0;
    addChild(description);
  }

  team1Points = new lTextObject;
  if (team1Points != nullptr) {
    team1Points->lObject::init(0x10f, 0x184, 0x42, 0xe, nullptr, nullptr);
    team1Points->font = guiFonts.lgBlackFont;
    team1Points->backColorValue = 0x1f;
    team1Points->cursor = 0;
    team1Points->cursorX = 0;
    VFX_pane_wipe(team1Points->lportValue->frame(), 0x1f);
    team1Points->initBuffer(8, -1);
    team1Points->setStringBuffer("0");
    team1Points->setBackColor(0x10);
    team1Points->font = guiFonts.lgWhiteFont;
    addChild(team1Points);
  }

  team2Points = new lTextObject;
  if (team2Points != nullptr) {
    team2Points->lObject::init(0x1d1 + upgrades::widescreen::panelExtra(), 0x184, 0x42, 0xe, nullptr, nullptr);  // UPGRADE (widescreen): docs/widescreen-screens.md
    team2Points->backColorValue = 0x1f;
    team2Points->cursor = 0;
    team2Points->cursorX = 0;
    team2Points->font = guiFonts.lgBlackFont;
    VFX_pane_wipe(team2Points->lportValue->frame(), 0x1f);
    team2Points->initBuffer(8, -1);
    team2Points->setStringBuffer("0");
    team2Points->setBackColor(0x10);
    team2Points->font = guiFonts.lgWhiteFont;
    addChild(team2Points);
  }

  struct SpinnerSpec {
    lSpinnerButton** at;
    int32_t x, y;
    const char* up;
    const char* down;
    const char* gray;
  };
  const SpinnerSpec spinners[4] = {
      {&team1Up, 0x102, 0x183, "Ses_bh_rpup.tga", "Ses_bg_rpup.tga", "Ses_bn_rpup.tga"},
      {&team1Down, 0x102, 0x18b, "Ses_bh_rpdn.tga", "Ses_bg_rpdn.tga", "Ses_bn_rpdn.tga"},
      {&team2Up, 0x1c4 + upgrades::widescreen::panelExtra(), 0x183, "Ses_bh_rpup.tga", "Ses_bg_rpup.tga", "Ses_bn_rpup.tga"},  // UPGRADE (widescreen): docs/widescreen-screens.md
      {&team2Down, 0x1c4 + upgrades::widescreen::panelExtra(), 0x18b, "Ses_bh_rpdn.tga", "Ses_bg_rpdn.tga", "Ses_bn_rpdn.tga"},  // UPGRADE (widescreen): docs/widescreen-screens.md
  };
  for (const SpinnerSpec& spec : spinners) {
    lSpinnerButton* spinner = new lSpinnerButton;
    *spec.at = spinner;
    if (spinner != nullptr) {
      spinner->init(spec.x, spec.y, 9, 7, nullptr);
      spinner->setUpPicture(spec.up);
      spinner->setDownPicture(spec.down);
      spinner->setGrayPicture(spec.gray);
      spinner->setEventRoutine(nullptr);
      spinner->clickSound = 0xf;
      addChild(spinner);
    }
  }

  techbase1 = 1;
  auto techButtonInit = [this](lToolButton*& at, int32_t x, const char* name, const char* down, int32_t team, int32_t tech,
                               bool toggled) {
    at = new lToolButton;
    if (at != nullptr) {
      at->init(x, 0x10c, 0x27, 0xe, nullptr);
      at->setUpPicture(name);
      at->setOverPicture(name);
      at->setDownPicture(down);
      at->team = team;
      at->isTech = tech;
      if (toggled) at->toggled = -1;
      at->SetTransparent(-1);
      at->clickSound = 0xf;
      addChild(at);
    }
  };
  techButtonInit(techButton[0], 0x153, "ses_bh_is.tga", "ses_bg_is.tga", 1, 1, true);
  techButtonInit(techButton[1], 0x179, "ses_bh_clan.tga", "ses_bg_clan.tga", 1, -1, false);
  techbase2 = -1;
  techButtonInit(techButton[2], 0x215 + upgrades::widescreen::panelExtra(), "ses_bh_is.tga", "ses_bg_is.tga", 2, 1, false);  // UPGRADE (widescreen): docs/widescreen-screens.md
  techButtonInit(techButton[3], 0x23b + upgrades::widescreen::panelExtra(), "ses_bh_clan.tga", "ses_bg_clan.tga", 2, -1, true);  // UPGRADE (widescreen): docs/widescreen-screens.md

  dropTargetCount = 6;
  dropTargets = static_cast<GuiRect*>(::operator new(0x60, std::nothrow));
  if (dropTargets != nullptr) {
    static const int32_t rects[6][4] = {{0xf7, 0x132, 0x199, 0x144}, {0xf7, 0x148, 0x199, 0x15a}, {0xf7, 0x15d, 0x199, 0x16f},
                                        {0x1b9, 0x132, 0x25b, 0x144}, {0x1b9, 0x148, 0x25b, 0x15a}, {0x1b9, 0x15d, 0x25a, 0x16f}};
    const int32_t wide = upgrades::widescreen::panelExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md (MC1-348)
    for (int32_t i = 0; i < 6; ++i) {
      const int32_t shift = i >= 3 ? wide : 0;
      dropTargets[i] = GuiRect{rects[i][0] + shift, rects[i][1], rects[i][2] + shift, rects[i][3]};
    }
  }

  int32_t y = 0x162;
  for (int32_t i = 0; y < 0x1da; ++i, y += 0x14) {
    lPort art;
    PlayerNameObject* object = new PlayerNameObject;
    playerNames[i] = object;
    object->init(0xb, 0x162, 0xa0, 0x10, nullptr);
    addChild(object);
    object->moveTo(0xb, y, 0);
    object->ShowGUIWindow(0);
    object->SetTransparent(-1);
    char file[12];
    std::snprintf(file, sizeof file, "ses_p%i.tga", i + 1);
    VFX_pane_wipe(object->lport()->frame(), backColorValue);
    art.init(file);
    art.copyTo(object->lport()->frame(), 1, 1, 0);
    art.destroy();
  }
  setBackground("ses_bk00.tga");
  events.screenWindow->addChild(this);
  ShowGUIWindow(0);
  rowsFilled = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0070d970 ?destroy@SessionScreen@@UAEXXZ (SessionScreen::destroy)
void SessionScreen::destroy() {
  auto drop = [](auto*& object) {
    if (object != nullptr) {
      delete object;
      object = nullptr;
    }
  };
  auto dropAfterDestroy = [](auto*& object) {
    if (object != nullptr) {
      object->destroy();
      delete object;
      object = nullptr;
    }
  };
  drop(sessionButton);
  drop(exitButton);
  drop(loadButton);
  drop(beginButton);
  drop(description);
  dropAfterDestroy(team1Points);
  dropAfterDestroy(team2Points);
  dropAfterDestroy(team1Up);
  dropAfterDestroy(team1Down);
  dropAfterDestroy(team2Up);
  dropAfterDestroy(team2Down);
  for (lToolButton*& button : techButton) dropAfterDestroy(button);
  for (PlayerNameObject*& object : playerNames) drop(object);
  if (dropTargets != nullptr) {
    ::operator delete(dropTargets);
    dropTargets = nullptr;
  }
  if (missionFile != nullptr) {
    logisticsHeap->free(missionFile);
    missionFile = nullptr;
  }
  if (playersText != nullptr) {
    logisticsHeap->free(playersText);
    playersText = nullptr;
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x0070dbe0 ?draw@SessionScreen@@UAEXXZ (SessionScreen::draw)
void SessionScreen::draw() {
  MultiPlayer* mp = multiPlayer();
  // FIX (A): docs/fixes.md (SessionScreen::draw): the original reads MPlayer, its manager and the teams' groups through 0.
  if (mp == nullptr || managerOf(mp) == nullptr || managerOf(mp)->currentSession == nullptr) return;
  lObject::draw();
  lPort* port = lportValue;
  aFont::writeString(guiFonts.medWhiteFont, port->frame(), 0x180, 199, reinterpret_cast<uint8_t*>(missionText), -1);
  aFont::writeString(guiFonts.medWhiteFont, port->frame(), 0x180, 0xe3, reinterpret_cast<uint8_t*>(playersText), -1);
  char title[256];
  cLoadString(nullptr, 0x37f, title, 0xfe);
  aFont::writeString(guiFonts.medWhiteFont, port->frame(), 0x20e + upgrades::widescreen::panelExtra(), 199,  // UPGRADE (widescreen): docs/widescreen-screens.md
                     reinterpret_cast<uint8_t*>(mapName[0] != 0 ? mapName : title), -1);
  if (mp->clanGroup != 0) {
    int32_t divisor = 1;
    FIDPGroup* group = managerOf(mp)->GetGroup(mp->innerSphereGroup);  // FIX (A): no group: the divisor stays 1
    if (group != nullptr) {
      divisor = group->players.count;
      if (divisor == 0) divisor = 1;
    }
    char text[12];
    std::snprintf(text, sizeof text, "%d", pointsOf(team1Points) / divisor);
    aFont::writeString(guiFonts.lgWhiteFont, lportValue->frame(), 0x157, 0x185, reinterpret_cast<uint8_t*>(text), -1);
    group = managerOf(mp)->GetGroup(mp->clanGroup);
    divisor = group != nullptr ? group->players.count : 1;  // FIX (A): no group: the divisor is 1
    if (divisor == 0) divisor = 1;
    std::snprintf(text, sizeof text, "%d", pointsOf(team2Points) / divisor);
    aFont::writeString(guiFonts.lgWhiteFont, lportValue->frame(), 0x219 + upgrades::widescreen::panelExtra(), 0x185, reinterpret_cast<uint8_t*>(text), -1);  // UPGRADE (widescreen): docs/widescreen-screens.md
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0070ddd0 ?handleEvent@SessionScreen@@UAEXPAVaEvent@@@Z (SessionScreen::handleEvent)
void SessionScreen::handleEvent(aEvent* event) {
  if (event->type == EVENT_TIMER) {
    if (event->wParam == 0) {
      MultiPlayer* mp = multiPlayer();
      if (mp == nullptr) {
        application->RemoveTimer(this, 0);
      } else {
        SessionManager* manager = managerOf(mp);
        if (manager == nullptr) {  // FIX (A): docs/fixes.md (SessionScreen::handleEvent): the original reads the manager through 0
          aObject::handleEvent(event);
          return;
        }
        if (sessionPinging != 0) {
          if (linkUpMilliseconds() < sessionPingUntil) {
            if (manager->isServer == 0) {
              if (sessionScreenHooks.sendPing != nullptr)
                sessionScreenHooks.sendPing(manager);
              else
                manager->SendPing();
            }
          } else {
            sessionPinging = 0;
          }
        }
        const int32_t points[2] = {pointsOf(team1Points), pointsOf(team2Points)};
        int32_t* const sent[2] = {&team1Sent, &team2Sent};
        for (int32_t team = 0; team < 2; ++team) {
          if (*sent[team] == points[team]) continue;
          *sent[team] = points[team];
          if (mp->isHost != 0) {
            uint8_t message[0x10] = {};
            const uint16_t type = 0x102b;
            std::memcpy(message, &type, sizeof type);
            std::memcpy(message + 8, &points[team], 4);
            const int32_t number = team + 1;
            std::memcpy(message + 0xc, &number, 4);
            logMultiHooks.sendToGroup(manager, 0, message, 0x10);
          }
        }
      }
    }
  } else if (event->type == 0x1d) {
    // FIX (A): docs/fixes.md (SessionScreen::handleEvent): the original reads +0x4c8 of the event's object.
    PlayerNameObject* object = dynamic_cast<PlayerNameObject*>(event->object);
    if (object != nullptr) {
      const GuiRect box{object->globalX(), object->globalY(), object->globalX() + 0x14, object->globalY() + object->height()};
      static const char teams[6] = {1, 1, 1, 2, 2, 2};
      static const char slots[6] = {0, 1, 2, 0, 1, 2};
      int32_t hit = -1;
      for (int32_t i = 0; i < 6 && hit < 0; ++i)
        if (intersects(box, dropTargets[i])) hit = i;
      assignPlayer(object->playerId, hit < 0 ? 0 : teams[hit], hit < 0 ? 0 : slots[hit], 0);
    }
  }
  aObject::handleEvent(event);
}

// handleAppRPUpdate's call of the screen's vtable slot 0x40 (0x006022b0)
void logSessionScreenDraw(aObject* screen) { screen->draw(); }

// MCX.EXE 2.99.7.2601 @ 0x0070e100 ?CompareLong@@YAHPBX0@Z (CompareLong)
int compareLong(const void* a, const void* b) {
  const uint32_t first = *static_cast<const uint32_t*>(a);
  const uint32_t second = *static_cast<const uint32_t*>(b);
  if (second == first) return 0;
  return (second < first ? 1 : 0) * 2 - 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0070e120 ?activate@SessionScreen@@QAEXJ@Z (SessionScreen::activate)
void SessionScreen::activate(int32_t joined) {
  MultiPlayer* mp = multiPlayer();
  if (mp == nullptr || managerOf(mp) == nullptr) return;  // FIX (A): docs/fixes.md (SessionScreen::activate)
  SessionManager* manager = managerOf(mp);
  const int32_t host = mp->isHost;
  FLinkedList<FIDPPlayer>* players = manager->GetPlayers(nullptr);
  if (players->count < 2) {
    logGenHooks.cancel();
    return;
  }
  sessionPingUntil = linkUpMilliseconds() + 3000;
  sessionPinging = -1;
  sessionButton->disabled = 0;
  sessionButton->display();
  exitButton->toggled = 0;
  exitButton->disabled = 0;
  exitButton->display();
  beginButton->disabled = -1;
  beginButton->display();
  if (launchedFromLobby != 0) exitButton->callback()->setExec(CancelToMPlayer);
  cancelMission();
  team2Sent = 0;
  team1Sent = 0;
  int32_t y = 0x162;
  for (PlayerNameObject* object : playerNames) {
    object->moveTo(0xb, y, 0);
    object->ShowGUIWindow(0);
    y += 0x14;
  }
  for (int32_t i = 0; i < 3; ++i) {
    slotA[i] = -1;
    slotB[i] = -1;
  }
  rowsFilled = 0;
  numPlayers = 0;
  if (host != 0 && joined == 0) {
    uint8_t message[0x10] = {};  // FIX (bug): docs/fixes.md (SessionScreen::activate): the word at +0xc is not set in the original
    const uint16_t type = 0x102a;
    std::memcpy(message, &type, sizeof type);
    message[8] = 1;
    logMultiHooks.sendToGroup(manager, 0, message, 0x10);
  }
  techButton[0]->toggled = -1;
  techButton[1]->toggled = 0;
  techButton[2]->toggled = 0;
  techbase1 = 1;
  techButton[3]->toggled = -1;
  techbase2 = -1;
  players = manager->GetPlayers(nullptr);
  numPlayers = players->count;
  uint32_t ids[6];
  int32_t found = 0;
  FLink<FIDPPlayer>* link = players->head;
  FIDPPlayer* player = link != nullptr ? link->data : nullptr;
  if (player != nullptr) {
    // FIX (A): docs/fixes.md (SessionScreen::activate): the original keeps storing past six players.
    while (player != nullptr) {
      ids[found++] = player->id;
      if (found >= 6) break;
      link = link->next;
      if (link == nullptr) break;
      player = link->data;
    }
  }
  if (found < 6)
    for (int32_t i = found; i < 6; ++i) ids[i] = 0xffffffff;
  std::qsort(ids, 6, 4, compareLong);
  if (logFields.networkWindow == nullptr) {
    auto* lights = new MPPlayerLights;
    lights->init();
    logFields.networkWindow = lights;
  }
  auto* lights = static_cast<MPPlayerLights*>(logFields.networkWindow);
  if (lights->parent != nullptr) lights->parent->removeChild(lights);
  addChild(lights);
  lights->setNumPlayers(numPlayers);
  int32_t index = 0;
  do {
    PlayerNameObject* object = playerNames[index];
    object->setPlayerId(ids[index]);
    object->ShowGUIWindow(-1);
    object->draggable = 0;
    assignPlayer(ids[index], 0, 0, -1);
    lights->setPlayerID(index, ids[index]);
    lights->setPlayerStatus(ids[index], joined == 0 ? 0 : 2);
    ++index;
  } while (index < 6 && ids[index] != 0xffffffff);
  if (host == 0 || joined != 0) {
    controlsOff();
    if (joined != 0) {
      char text[0x400];
      cLoadString(nullptr, 0xb8, text, 0xfe);
      description->Clear();
      description->fontSize = 2;
      description->Print(text, 0x1f);
      uint8_t message[8] = {};
      const uint16_t type = 0x102d;
      std::memcpy(message, &type, sizeof type);
      logMultiHooks.sendToGroup(manager, 0, message, 8);
      // FIX (A): docs/fixes.md (SessionScreen::activate): no local player, or a player number past the table.
      if (manager->localPlayer != nullptr && uint32_t(manager->localPlayer->playerNumber) < 6)
        mp->sessionCheckedIn[manager->localPlayer->playerNumber] = -1;
      someoneCheckedIn();
    }
  } else {
    controlsOn();
  }
  missionText = nullptr;
  playersText = nullptr;
  std::memset(mapName, 0, 10);
  if (logFields.chatWindow != nullptr) {
    LogChatWindow* chat = logFields.chatWindow;
    chat->moveTo(2, 0x42, 0);
    chat->resize(0x10a);
    if (chat->parent != nullptr) chat->parent->removeChild(chat);
    addChild(chat);
    chat->ShowGUIWindow(-1);
  }
  if (logFields.ticker != nullptr) {
    Ticker* ticker = logFields.ticker;
    if (ticker->parent != nullptr) ticker->parent->removeChild(ticker);
    addChild(ticker);
    ticker->setPort(lportValue);
    ticker->setPos(3, 3);
  }
  application->AddTimer(this, 0, 500, 0, 0, 0);
  draw();
  mp->chatCallback = LogisticsChatCallback;
}

namespace {
SessionScreen* sessionScreen() { return static_cast<SessionScreen*>(logFields.sessionScreen); }
MPPlayerLights* lights() { return static_cast<MPPlayerLights*>(logFields.networkWindow); }

int32_t slotOf(const int32_t (&slots)[3], uint32_t id) {
  for (int32_t i = 0; i < 3; ++i)
    if (id == uint32_t(slots[i])) return i;
  return -1;
}

void sendTo(SessionManager* manager, void* message, uint32_t size) { logMultiHooks.sendToGroup(manager, 0, message, size); }

void dialogButton(const char* up, const char* down) {
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->button1->setUpPicture(up);
  dialog->button1->setDownPicture(down);
  dialog->button1->disabled = 0;
  dialog->button1->draw();
}

char* copyToLogisticsHeap(const char* text) {
  const size_t size = std::strlen(text) + 1;
  auto* block = static_cast<char*>(logisticsHeap->malloc(uint32_t(size)));
  if (block != nullptr) std::memcpy(block, text, size);
  return block;
}

// 0x0070c5f0, 0x0070c7d0: the message a mission file's name goes out in (type, six zero bytes, the name from +0xc).
void sendFileName(SessionManager* manager, uint16_t type, const char* name) {
  const size_t size = std::strlen(name) + 1 + 0xc;
  std::vector<uint8_t> message(size, 0);  // FIX (bug): docs/fixes.md (MPLoadWorkedCallback): bytes +8 to +0xb are not set in the original
  std::memcpy(message.data(), &type, sizeof type);
  std::memcpy(message.data() + 0xc, name, size - 0xc);
  sendTo(manager, message.data(), uint32_t(size));
}
}  // namespace

// ---------------------------------------------------------------- lSpinnerButton
// MCX.EXE 2.99.7.2601 @ 0x0070ba00 lSpinnerButton::handleEvent
void lSpinnerButton::handleEvent(aEvent* event) {
  if (event->type == 1) {
    uint32_t sample;
    if (disabled == 0) {
      toggled = -1;
      draw();
      application->grab(this);
      application->AddTimer(this, 1, 500, 0, 0, 0);
      callbackValue->exec();
      sample = clickSound;
    } else {
      sample = 0x33;
    }
    logGenHooks.playSample(sample);
  } else {
    if (event->type == 4) {
      toggled = 0;
      draw();
      application->release();
      application->RemoveTimer(this, 1);
      application->RemoveTimer(this, 2);
      aObject::handleEvent(event);
      return;
    }
    if (event->type == 0x13) {
      if (event->wParam == 1) {
        application->RemoveTimer(this, 1);
        application->AddTimer(this, 2, 100, 0, 0, 0);
      }
      if (event->wParam == 2) {
        callbackValue->exec();
        aObject::handleEvent(event);
        return;
      }
    }
  }
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x0070bb40 lSpinnerButton::draw
void lSpinnerButton::draw() {
  lPort* picture = toggled != 0 ? downPicture : upPicture;
  if (picture != nullptr) picture->copyTo(lportValue->frame(), 0, 0, 0);
  lObject::draw();
}

// ---------------------------------------------------------------- PlayerNameObject
// MCX.EXE 2.99.7.2601 @ 0x0070c270 PlayerNameObject::init
int32_t PlayerNameObject::init(int32_t atX, int32_t atY, int32_t w, int32_t h, const char*) {
  if (name != nullptr) {
    logisticsHeap->free(name);
    name = nullptr;
  }
  const int32_t result = lObject::init(atX, atY, w, h, nullptr, nullptr);
  setFont(guiFonts.lgWhiteFont);
  backColorValue = 0xff;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x0070c2e0 PlayerNameObject::destroy
void PlayerNameObject::destroy() {
  if (name != nullptr) {
    logisticsHeap->free(name);
    name = nullptr;
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x0070c320 PlayerNameObject::draw
void PlayerNameObject::draw() {
  const uint8_t color = uint8_t(backColorValue);
  const int16_t bottom = int16_t(height() - 1);
  const int16_t right = int16_t(width() - 1);
  FillBox(0x14, 1, right, bottom, color);
  if (font != nullptr && application->grabbedObject() != this)
    aFont::writeString(font, lportValue->frame(), 0x1b, 2, reinterpret_cast<uint8_t*>(name), -1);
}

// MCX.EXE 2.99.7.2601 @ 0x0070c390 PlayerNameObject::handleEvent
void PlayerNameObject::handleEvent(aEvent* event) {
  if (event->type == 1) {
    if (draggable != 0) {
      int32_t grabX = event->x - x();
      if (grabX > 0x14) grabX = 0x14;
      application->grab(this);
      startDrag(grabX, event->y - y());
      draw();
    }
  } else if (event->type == 4) {
    if (application->grabbedObject() == this) {
      application->release();
      ShowGUIWindow(0);
      events.screenWindow->findObject(event->x, event->y);
      ShowGUIWindow(-1);
      aEvent drop;
      drop.clear();
      drop.type = 0x1d;
      drop.object = this;
      parent->handleEvent(&drop);
      draw();
      aObject::handleEvent(event);
      return;
    }
  } else if (event->type == 7) {
    if (application->grabbedObject() == this) {
      const int32_t startY = dragStartY();
      const int32_t startX = dragStartX();
      moveTo(event->x - startX, event->y - startY, 0);
      aObject::handleEvent(event);
      return;
    }
  }
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x0070c4f0 PlayerNameObject::setPlayerName
void PlayerNameObject::setPlayerName(const char* newName) {
  if (name != nullptr) logisticsHeap->free(name);
  name = copyToLogisticsHeap(newName);
  draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070c570 PlayerNameObject::setPlayerId
void PlayerNameObject::setPlayerId(uint32_t id) {
  MultiPlayer* mp = multiPlayer();
  playerId = id;
  if (mp != nullptr && managerOf(mp) != nullptr) {
    FIDPPlayer* player = managerOf(mp)->GetPlayer(id);
    if (player != nullptr) setPlayerName(player->shortName);
  }
}

// ---------------------------------------------------------------- the callbacks
// MCX.EXE 2.99.7.2601 @ 0x0070c5d0 MPCancelCallback
void MPCancelCallback() {
  logFields.reusableDialog->callbackRoutine = nullptr;
  sessionScreen()->cancelMission();
}

// MCX.EXE 2.99.7.2601 @ 0x0070c5f0 MPLoadWorkedCallback
void MPLoadWorkedCallback(int32_t) {
  SessionScreen* screen = sessionScreen();
  auto* files = static_cast<GenericScreen*>(logFields.fileScreenA);
  files->cancelButton->callback()->setExec(Cancel);
  files->actionButton->callback()->setExec(LoadGame);
  files->filePane->setMultiplayer(0);
  logFields.currentScreen->ShowGUIWindow(0);
  logFields.currentScreen = screen;
  logFields.screenState = 8;
  static_cast<Logistics*>(globalLogPtr)->showLogScreen(-1, -1);
  // FIX (A): docs/fixes.md (MPLoadWorkedCallback): no mission file chosen, no manager
  MultiPlayer* mp = multiPlayer();
  if (screen->missionFile != nullptr && mp != nullptr && managerOf(mp) != nullptr)
    sendFileName(managerOf(mp), 0x1027, screen->missionFile);
}

// MCX.EXE 2.99.7.2601 @ 0x0070c730 LoadMissionCallback
void LoadMissionCallback() {
  auto* files = static_cast<GenericScreen*>(logFields.fileScreenA);
  files->actionButton->callback()->setExec(LoadMPGame);
  files->cancelButton->callback()->setExec(CancelToSession);
  files->filePane->setMultiplayer(-1);
  logFields.currentScreen->ShowGUIWindow(0);
  logFields.currentScreen = files;
  logFields.screenState = 5;
  static_cast<Logistics*>(globalLogPtr)->showLogScreen(-1, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x0070c7d0 StartMissionCallback
void StartMissionCallback() {
  SessionScreen* screen = sessionScreen();
  MultiPlayer* mp = multiPlayer();
  char name[256];
  // FIX (A): docs/fixes.md (StartMissionCallback): no mission file, no MPlayer or no manager: nothing is started
  if (screen->missionFile == nullptr || mp == nullptr || managerOf(mp) == nullptr) return;
  crt_splitpath(screen->missionFile, nullptr, nullptr, name, nullptr);  // 0x00761c49
  sendFileName(managerOf(mp), 0x1028, name);
  multiPlayerHooks.removeTimer(screen, 0);
  managerOf(mp)->SendLatencyInfo();
  multiPlayerHooks.playBettySample(0x19);
  multiPlayerHooks.initializeMultiplayer();
  multiPlayerHooks.loadCampaign(name, ".MPK", 0, 0);
  multiPlayerHooks.setUpBriefingScreen(0);
}

// MCX.EXE 2.99.7.2601 @ 0x0070c900 techTabRoutine
void techTabRoutine(aObject* object, aEvent* event) {
  if (event->type != 1) return;
  auto* button = static_cast<lToolButton*>(object);
  const int32_t techBase = button->isTech;
  const int32_t team = button->team;
  sessionScreen()->setTeamTechBase(char(team), char(techBase));
  MultiPlayer* mp = multiPlayer();
  if (mp != nullptr && managerOf(mp) != nullptr && mp->isHost != 0) {  // FIX (A): docs/fixes.md (techTabRoutine): no MPlayer or manager
    uint8_t message[0x10] = {};
    const uint16_t type = 0x102c;
    std::memcpy(message, &type, sizeof type);
    std::memcpy(message + 8, &team, 4);
    std::memcpy(message + 0xc, &techBase, 4);
    sendTo(managerOf(mp), message, 0x10);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0070c980 incrementTeam1RP
void incrementTeam1RP() {
  SessionScreen* screen = sessionScreen();
  screen->setTeam1RP(pointsOf(screen->team1Points) + 1000);
  screen->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070c9d0 incrementTeam2RP
void incrementTeam2RP() {
  SessionScreen* screen = sessionScreen();
  screen->setTeam2RP(pointsOf(screen->team2Points) + 1000);
  screen->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070ca20 decrementTeam1RP
void decrementTeam1RP() {
  SessionScreen* screen = sessionScreen();
  int32_t points = pointsOf(screen->team1Points) - 1000;
  if (points < 0) points = 0;
  screen->setTeam1RP(points);
  screen->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070ca70 decrementTeam2RP
void decrementTeam2RP() {
  SessionScreen* screen = sessionScreen();
  int32_t points = pointsOf(screen->team2Points) - 1000;
  if (points < 0) points = 0;
  screen->setTeam2RP(points);
  screen->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070cac0 SessionScreenDrawRoutine
void SessionScreenDrawRoutine(aObject* object) {
  auto* base = static_cast<lObject*>(object);
  base->FillBox(0x1f, 0x162, 0xc6, 0x1d3, 0x10);
  SessionScreen* screen = sessionScreen();
  if (screen == nullptr) return;  // FIX (A): docs/fixes.md (SessionScreenDrawRoutine): the screen is not the Logistics' yet
  int16_t y = 0x163;
  for (int32_t i = 0; i < screen->rowsFilled; ++i, y = int16_t(y + 0x14)) base->FillBox(0x1f, y, 0xc6, int16_t(y + 0xd), 0x12);
}

// ---------------------------------------------------------------- SessionScreen
// MCX.EXE 2.99.7.2601 @ 0x0070ec40 SessionScreen::setTeam1RP
void SessionScreen::setTeam1RP(int32_t points) {
  char text[16];
  std::snprintf(text, sizeof text, "%d", points);
  team1Points->setStringBuffer(text);
}

// MCX.EXE 2.99.7.2601 @ 0x0070ec80 SessionScreen::setTeam2RP
void SessionScreen::setTeam2RP(int32_t points) {
  char text[16];
  std::snprintf(text, sizeof text, "%d", points);
  team2Points->setStringBuffer(text);
}

// MCX.EXE 2.99.7.2601 @ 0x0070ecc0 SessionScreen::setMap
void SessionScreen::setMap(const char* name) {
  if (name != nullptr) {
    auto* art = new lPort;
    FullPathFileName path;
    path.init(terrainPath, name, ".log.tga");
    const uint32_t error = uint32_t(art->init(path.fullName));
    if (error != 0) Fatal(error, " Unable to create Port for TacMap ", nullptr);
    const uint32_t xMax = uint32_t(art->frame()->window->x_max) << 16;
    const uint32_t yMax = uint32_t(art->frame()->window->y_max) << 16;
    const SCRNVERTEX corners[4] = {{0xf4, 0x33, 0, 0, 0, 0}, {0x177, 0x33, 0, xMax, 0, 0}, {0x177, 0xb6, 0, xMax, yMax, 0},
                                   {0xf4, 0xb6, 0, 0, yMax, 0}};
    VFX_map_polygon(lbackground->frame(), 4, corners, art->frame()->window, 2);
    draw();
    art->destroy();
    delete art;
    return;
  }
  PANE pane = *lbackground->frame();
  pane.x0 = 0xf4;
  pane.y0 = 0x33;
  pane.x1 = 0x177;
  pane.y1 = 0xb6;
  VFX_pane_wipe(&pane, 0x10);
}

// MCX.EXE 2.99.7.2601 @ 0x0070ee90 SessionScreen::setMissionName
void SessionScreen::setMissionName(const char* name) {
  if (missionText != nullptr) {
    logisticsHeap->free(missionText);
    missionText = nullptr;
  }
  if (name != nullptr) missionText = copyToLogisticsHeap(name);
}

// MCX.EXE 2.99.7.2601 @ 0x0070ef10 SessionScreen::setMapName
void SessionScreen::setMapName(const char* name) {
  if (playersText != nullptr) {
    logisticsHeap->free(playersText);
    playersText = nullptr;
  }
  if (name != nullptr) playersText = copyToLogisticsHeap(name);
}

// MCX.EXE 2.99.7.2601 @ 0x0070fa30 SessionScreen::cancelMission
void SessionScreen::cancelMission() {
  setMissionName(nullptr);
  setMapName(nullptr);
  setMap(nullptr);
  if (missionFile != nullptr) logisticsHeap->free(missionFile);
  missionFile = nullptr;
  std::memset(mapName, 0, 10);
  setTeam1RP(0);
  setTeam2RP(0);
  description->Clear();
  for (PlayerNameObject* object : playerNames) object->fileState = 0xff;
}

// MCX.EXE 2.99.7.2601 @ 0x0070fac0 SessionScreen::fillDPIDArray
void SessionScreen::fillDPIDArray(uint32_t* ids, int32_t* count, int32_t team) {
  *count = 0;
  MultiPlayer* mp = multiPlayer();
  // FIX (A): docs/fixes.md (SessionScreen::fillDPIDArray): no MPlayer, manager or local player: the local player is on the first team
  const FIDPPlayer* local = mp != nullptr && managerOf(mp) != nullptr ? managerOf(mp)->localPlayer : nullptr;
  const bool onSecond = local != nullptr && slotOf(slotB, local->id) >= 0;
  const int32_t(&slots)[3] = (team == 0 ? !onSecond : onSecond) ? slotB : slotA;
  for (int32_t slot : slots)
    if (slot != -1) ids[(*count)++] = uint32_t(slot);
}

// MCX.EXE 2.99.7.2601 @ 0x0070fb70 SessionScreen::checkGoodToGo
void SessionScreen::checkGoodToGo() {
  bool good = false;
  MultiPlayer* mp = multiPlayer();
  if (rowsFilled == 0 && missionFile != nullptr && mp != nullptr && managerOf(mp) != nullptr) {  // FIX (A): docs/fixes.md (SessionScreen::checkGoodToGo): no MPlayer or manager
    FLinkedList<uint32_t>* home = mp->playersOnHomeTeam();
    FLinkedList<uint32_t>* enemy = mp->playersOnEnemyTeam();
    if (home != nullptr && enemy != nullptr && home->count != 0 && enemy->count != 0) {  // FIX (A): no team's group
      bool first = false, second = false;
      for (int32_t i = 0; i < 3; ++i) {
        if (slotA[i] != -1) first = true;
        if (slotB[i] != -1) second = true;
        if (first && second) break;
      }
      good = first && second;
    }
  }
  beginButton->disabled = good ? 0 : 1;
  beginButton->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070fec0 SessionScreen::setTeamTechBase
void SessionScreen::setTeamTechBase(char team, char techBase) {
  if (techBase != 1 && techBase != -1) return;
  if (team == 1) {
    techbase1 = techBase;
  } else if (team == 2) {
    techbase2 = techBase;
  } else {
    return;
  }
  const int32_t first = team == 1 ? 0 : 2;
  lToolButton* chosen = techButton[first + (techBase == 1 ? 0 : 1)];
  lToolButton* other = techButton[first + (techBase == 1 ? 1 : 0)];
  chosen->toggled = -1;
  chosen->draw();
  other->toggled = 0;
  other->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070ef90 SessionScreen::someoneCheckedIn
void SessionScreen::someoneCheckedIn() {
  MultiPlayer* mp = multiPlayer();
  if (mp == nullptr) return;  // FIX (A): docs/fixes.md (SessionScreen::someoneCheckedIn): no MPlayer
  bool everyone = true;
  for (int32_t i = 0; i < 6; ++i) {
    if (playerNames[i]->playerId == 0xffffffff) continue;
    if (mp->sessionCheckedIn[i] == 0)
      everyone = false;
    else
      lights()->setPlayerStatus(playerNames[i]->playerId, 0);
  }
  if (everyone) {
    description->Clear();
    description->fontSize = 0;
    if (mp->isHost != 0) controlsOn();
  }
}

namespace {
void spinners(SessionScreen* s, bool on) {
  s->team1Points->type = on ? 1 : -1;
  s->team2Points->type = on ? 1 : -1;
  void (*const routines[4])() = {incrementTeam1RP, decrementTeam1RP, incrementTeam2RP, decrementTeam2RP};
  lSpinnerButton* const buttons[4] = {s->team1Up, s->team1Down, s->team2Up, s->team2Down};
  for (int32_t i = 0; i < 4; ++i) buttons[i]->callback()->setExec(on ? routines[i] : nullptr);
  for (lSpinnerButton* button : buttons) {
    button->disabled = on ? 0 : -1;
    button->draw();
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00710030 SessionScreen::controlsOn
void SessionScreen::controlsOn() {
  spinners(this, true);
  for (lToolButton* button : techButton) button->setEventRoutine(techTabRoutine);
  for (PlayerNameObject* object : playerNames) object->draggable = -1;
  loadButton->disabled = 0;
  loadButton->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x00710180 SessionScreen::controlsOff
void SessionScreen::controlsOff() {
  spinners(this, false);
  for (lToolButton* button : techButton) button->setEventRoutine(nullptr);
  for (PlayerNameObject* object : playerNames) object->draggable = 0;
  loadButton->disabled = -1;
  loadButton->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x007102c0 SessionScreen::lockControls
void SessionScreen::lockControls(int32_t lock) {
  if (lock == 0) {
    spinners(this, true);
    for (lToolButton* button : techButton) button->setEventRoutine(techTabRoutine);
    return;
  }
  spinners(this, false);
  for (lToolButton* button : techButton) button->setEventRoutine(nullptr);
  setTeamTechBase(1, 1);
  setTeamTechBase(2, -1);
  MultiPlayer* mp = multiPlayer();
  if (mp == nullptr || managerOf(mp) == nullptr) return;  // FIX (A): docs/fixes.md (SessionScreen::lockControls): no MPlayer or manager
  uint8_t message[0x10] = {};
  const uint16_t type = 0x102c;
  std::memcpy(message, &type, sizeof type);
  const int32_t team1[2] = {1, 1}, team2[2] = {2, -1};
  std::memcpy(message + 8, team1, 8);
  sendTo(managerOf(mp), message, 0x10);
  std::memcpy(message + 8, team2, 8);
  sendTo(managerOf(mp), message, 0x10);
}

// MCX.EXE 2.99.7.2601 @ 0x0070e6b0 SessionScreen::assignPlayer
void SessionScreen::assignPlayer(uint32_t id, char team, char slot, int32_t flag) {
  MultiPlayer* mp = multiPlayer();
  if (mp == nullptr || managerOf(mp) == nullptr) return;  // FIX (A): docs/fixes.md (SessionScreen::assignPlayer): no MPlayer or manager
  SessionManager* manager = managerOf(mp);
  PlayerNameObject* object = nullptr;
  for (PlayerNameObject* candidate : playerNames) {
    if (candidate->playerId == id) {
      object = candidate;
      break;
    }
  }
  // FIX (A): docs/fixes.md (SessionScreen::assignPlayer): no name object for the id: it is not moved
  auto moveObject = [&](int32_t x, int32_t y) {
    if (object != nullptr) object->moveTo(x, y, 0);
  };
  auto seated = [&](uint32_t other) { return slotOf(slotA, other) >= 0 || slotOf(slotB, other) >= 0; };
  auto light = [&](int32_t status) {
    if (lights() != nullptr) lights()->setPlayerStatus(id, status);  // FIX (A): docs/fixes.md (SessionScreen::assignPlayer): no lights
  };
  if (team == 0) {
    if (flag == 0) {
      int32_t at = slotOf(slotA, id);
      if (at >= 0) {
        moveObject(0xb, rowsFilled * 0x14 + 0x162);
        slotA[at] = -1;
        manager->RemovePlayerFromGroup(mp->innerSphereGroup, id);
        ++rowsFilled;
      } else if ((at = slotOf(slotB, id)) >= 0) {
        moveObject(0xb, rowsFilled * 0x14 + 0x162);
        slotB[at] = -1;
        manager->RemovePlayerFromGroup(mp->clanGroup, id);
        ++rowsFilled;
      } else {
        rowsFilled = 0;
        for (PlayerNameObject* other : playerNames) {
          if (other->playerId != 0xffffffff && !seated(other->playerId)) {
            other->moveTo(0xb, rowsFilled * 0x14 + 0x162, 0);
            ++rowsFilled;
          }
        }
      }
      light(0);
    } else {
      ++rowsFilled;
    }
  } else if ((team == 1 || team == 2) && slot >= 0 && slot <= 2) {  // FIX (A): docs/fixes.md (SessionScreen::assignPlayer): slot past the three
    int32_t(&mine)[3] = team == 1 ? slotA : slotB;
    const uint32_t group = team == 1 ? mp->innerSphereGroup : mp->clanGroup;
    if (mine[slot] != -1) assignPlayer(uint32_t(mine[slot]), 0, 0, 0);
    int32_t at = slotOf(slotA, id);
    if (at >= 0) {
      slotA[at] = -1;
      manager->RemovePlayerFromGroup(mp->innerSphereGroup, id);
    } else if ((at = slotOf(slotB, id)) >= 0) {
      slotB[at] = -1;
      manager->RemovePlayerFromGroup(mp->clanGroup, id);
    } else {
      rowsFilled = 0;
      // FIX (A): docs/fixes.md (SessionScreen::assignPlayer): more players than the six names
      const int32_t count = numPlayers < 6 ? numPlayers : 6;
      for (int32_t k = 0; k < count; ++k) {
        PlayerNameObject* other = playerNames[k];
        if (other->playerId != id && !seated(other->playerId)) {
          other->moveTo(0xb, rowsFilled * 0x14 + 0x162, 0);
          ++rowsFilled;
        }
      }
    }
    mine[slot] = int32_t(id);
    manager->AddPlayerToGroup(group, id);
    if (manager->localPlayer != nullptr && manager->localPlayer->id == id) {  // FIX (A): docs/fixes.md (SessionScreen::assignPlayer): no local player
      mp->localTeam = team == 1 ? 0 : 1;
      mp->teamTarget = int32_t(group);
      mp->enemyGroup = team == 1 ? mp->clanGroup : mp->innerSphereGroup;
    }
    moveObject(team == 1 ? 0xf8 : 0x1ba + upgrades::widescreen::panelExtra(), slot * 0x16 + 0x133);  // UPGRADE (widescreen): docs/widescreen-screens.md
    light(1);
  }
  if (flag == 0 && mp->isHost != 0) {
    uint8_t message[0xe] = {};
    const uint16_t type = 0x1029;
    std::memcpy(message, &type, sizeof type);
    std::memcpy(message + 8, &id, 4);
    message[0xc] = uint8_t(team);
    message[0xd] = uint8_t(slot);
    sendTo(manager, message, 0xe);
  }
  checkGoodToGo();
  draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070fc10 SessionScreen::removePlayer (never called; preserved)
void SessionScreen::removePlayer(uint32_t id) {
  --numPlayers;
  ReusableDialog* dialog = logFields.reusableDialog;
  if (numPlayers < 2) {
    char text[256];
    cLoadString(thisInstance, launchedFromLobby == 0 ? 0xb0 : 0xba, text, 0xfe);
    dialog->setText(text);
    dialog->setTwoButton(0);
    dialog->callbackRoutine = nullptr;
    dialog->button1->callback()->setExec(launchedFromLobby == 0 ? Cancel : GameOverMan);
    dialogButton("bh_okay.tga", "bg_okay.tga");
    dialog->activate();
    return;
  }
  for (PlayerNameObject* object : playerNames) {
    if (object->playerId == id) {
      object->ShowGUIWindow(0);
      object->fileState = 0xff;
      object->setPlayerId(0xffffffff);
      someoneCheckedIn();
      fileReport(0xffffffff, 0);
      if (lights() != nullptr) lights()->setPlayerStatus(id, 0);  // FIX (A): docs/fixes.md (SessionScreen::assignPlayer): no lights
      break;
    }
  }
  int32_t at = slotOf(slotA, id);
  if (at >= 0) {
    slotA[at] = -1;
  } else if ((at = slotOf(slotB, id)) >= 0) {
    slotB[at] = -1;
  } else {
    rowsFilled = 0;
    for (PlayerNameObject* object : playerNames) {
      if (object->playerId != 0xffffffff && slotOf(slotA, object->playerId) < 0 && slotOf(slotB, object->playerId) < 0) {
        object->moveTo(0xb, rowsFilled * 0x14 + 0x162, 0);
        ++rowsFilled;
      }
    }
  }
  checkGoodToGo();
  draw();
}

// MCX.EXE 2.99.7.2601 @ 0x0070f040 SessionScreen::fileReport
void SessionScreen::fileReport(uint32_t id, int32_t haveIt) {
  int32_t i = 0;
  while (playerNames[i]->fileState == 0xff) {
    if (++i > 5) return;
  }
  for (PlayerNameObject* object : playerNames) {
    if (object->playerId == id) {
      object->fileState = haveIt == 0 ? 1 : 2;
      break;
    }
  }
  bool lacks = false;
  for (PlayerNameObject* object : playerNames) {
    if (object->fileState == 0) return;
    if (object->fileState == 1) lacks = true;
  }
  ReusableDialog* dialog = logFields.reusableDialog;
  if (!lacks) {
    application->AddTimer(dialog, 0, 1000, 0, 0, 0);
    dialog->button1->callback()->setExec(nullptr);
    checkGoodToGo();
    return;
  }
  char text[1024];
  cLoadString(thisInstance, 0xab, text, 0xfe);
  for (PlayerNameObject* object : playerNames) {
    // FIX (A): docs/fixes.md (SessionScreen::fileReport): no name, and the text stays inside its 1024 bytes
    if (object->fileState == 1 && object->name != nullptr) std::strncat(text, object->name, sizeof text - std::strlen(text) - 1);
    object->fileState = 0xff;
  }
  dialog->setText(text);
  dialog->setTwoButton(0);
  dialog->button1->callback()->setExec(MPCancelCallback);
  dialogButton("bh_okay.tga", "bg_okay.tga");
  dialog->callbackRoutine = nullptr;
  dialog->activate();
}

// MCX.EXE 2.99.7.2601 @ 0x0070f290 SessionScreen::loadMission
void SessionScreen::loadMission(const char* name) {
  MultiPlayer* mp = multiPlayer();
  if (mp == nullptr) return;  // FIX (A): docs/fixes.md (SessionScreen::loadMission): no MPlayer
  PacketFile packets;
  FitIniFile fit;
  File lines;
  FullPathFileName path;
  if (mp->isHost == 0)
    path.init(name, "", "");
  else
    path.init(savePath, name, ".mpk");
  packets.usesCheckSum = -1;
  uint32_t result = uint32_t(packets.open(path.fullName, READ, 0x32));
  Assert(result == 0, result, " Couldn't open .MPK file ", nullptr);
  if (result == 0) result = uint32_t(packets.seekPacket(0));
  Assert(result == 0, result, " Couldn't find packet 0 in .MPK file ", nullptr);
  char text[0x400];
  uint32_t value = 0;
  bool opened = false;
  bool described = false;
  if (result == 0) {
    result = uint32_t(fit.open(&packets, uint32_t(packets.getPacketSize()), 0x32));
    Assert(result == 0, result, " Couldn't open packet 0 in .MPK file ", nullptr);
    if (result == 0) {
      opened = true;
      result = uint32_t(fit.seekBlock("Multiplayer"));
    }
  }
  Assert(result == 0, result, " Couldn't find Multiplayer block in file ", nullptr);
  if (result == 0) result = uint32_t(fit.readIdString("LongMissionName", text, 0xfe));
  Assert(result == 0, result, " Couldn't read mission name in Multiplayer file ", nullptr);
  if (result == 0) {
    setMissionName(text);
    result = uint32_t(fit.readIdString("LongMapName", text, 0xfe));
  }
  Assert(result == 0, result, " Couldn't read map name in Multiplayer file ", nullptr);
  if (result == 0) {
    setMapName(text);
    result = uint32_t(fit.readIdString("MapFileName", text, 0xfe));
  }
  Assert(result == 0, result, " Couldn't read map file name in Multiplayer file ", nullptr);
  if (result == 0) {
    setMap(text);
    if (fit.readIdULong("MissionTime", value) == 0) {
      std::snprintf(text, sizeof text, "%01d:%02d", int32_t(value) / 60, int32_t(value) % 60);
      std::memcpy(mapName, text, std::strlen(text) + 1);
    }
    result = uint32_t(fit.seekBlock("ResourcePoints"));
  }
  Assert(result == 0, result, " Couldn't find ResourcePoints block in MPK file ", nullptr);
  if (result == 0) {
    const int32_t first = fit.readIdULong("Team1Points", value);
    if (first == 0) setTeam1RP(int32_t(value));
    const int32_t second = fit.readIdULong("Team2Points", value);
    if (second == 0) setTeam2RP(int32_t(value));
    if (first != 0 || second != 0) {
      if (fit.readIdULong("numPoints", value) == 0) {
        if (first != 0) setTeam1RP(int32_t(value));
        if (second != 0) setTeam2RP(int32_t(value));
      } else {
        if (first != 0) setTeam1RP(0);
        if (second != 0) setTeam2RP(0);
      }
    }
  }
  if (mp->isHost != 0) lockControls(opened && fit.seekBlock("Lock") == 0 ? 1 : 0);  // FIX (A): docs/fixes.md (SessionScreen::loadMission): no file
  if (opened) fit.close();
  result = uint32_t(packets.isOpen() != 0 ? packets.seekPacket(1) : -1);  // FIX (A): docs/fixes.md (SessionScreen::loadMission): no file
  Assert(result == 0, result, " Couldn't find packet 1 in .MPK file ", nullptr);
  if (result == 0) {
    result = uint32_t(lines.open(&packets, uint32_t(packets.getPacketSize()), 0x32));
    Assert(result == 0, result, " Couldn't open packet 1 in .MPK file ", nullptr);
    if (result == 0) {
      description->Clear();
      description->fontSize = 0;
      while (lines.eof() == 0) {
        lines.readLine(reinterpret_cast<uint8_t*>(text), 0xfe);
        description->Print(text, 0x1f);
      }
      described = lines.eof() != 0;
      Assert(lines.eof(), 0, "Error reading MP mission description", nullptr);
    }
  }
  if (described) {
    SessionManager* manager = managerOf(mp);
    if (mp->isHost != 0 && manager != nullptr) {  // FIX (A): docs/fixes.md (SessionScreen::loadMission): no manager
      if (missionFile != nullptr) logisticsHeap->free(missionFile);
      missionFile = copyToLogisticsHeap(path.fullName);
      mp->sendFileInquiry(path.fullName);
      for (PlayerNameObject* object : playerNames) {
        if (object->playerId != 0xffffffff) object->fileState = 0;
        if (object->playerId == manager->serverId) object->fileState = 2;
      }
      char message[256];
      cLoadString(thisInstance, 0xac, message, 0xfe);
      ReusableDialog* dialog = logFields.reusableDialog;
      dialog->setText(message);
      dialog->setTwoButton(0);
      dialog->callbackRoutine = MPLoadWorkedCallback;
      dialog->button1->callback()->setExec(MPCancelCallback);
      dialogButton("bh_cancl.tga", "bg_cancl.tga");
      dialog->activate();
    }
    draw();
    return;
  }
  setMissionName(nullptr);
  setMapName(nullptr);
  setMap(nullptr);
  std::memset(mapName, 0, 10);
  setTeam1RP(0);
  setTeam2RP(0);
  description->Clear();
  char format[256];
  cLoadString(thisInstance, 0xad, format, 0xfe);
  char message[0x400];
  std::snprintf(message, sizeof message, format, name);  // FIX (A): docs/fixes.md (SessionScreen::loadMission): the message stays inside its 1024 bytes
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->setText(message);
  dialog->setTwoButton(0);
  dialog->button1->callback()->setExec(MPCancelCallback);
  dialogButton("bh_okay.tga", "bg_okay.tga");
  dialog->callbackRoutine = nullptr;
  dialog->activate();
}

// What multiPlayerHooks defaults to for the screen's functions (docs/multiplayer-port.md)
// FIX (A): docs/fixes.md (logSessionDefaults): no session screen: nothing to do (the original calls through 0)
void logAssignPlayer(aObject* screen, uint32_t id, int32_t team, int32_t slot, int32_t flag) {
  if (screen != nullptr) static_cast<SessionScreen*>(screen)->assignPlayer(id, char(team), char(slot), flag);
}
void logSetTeam1RP(aObject* screen, int32_t points) {
  if (screen != nullptr) static_cast<SessionScreen*>(screen)->setTeam1RP(points);
}
void logSetTeam2RP(aObject* screen, int32_t points) {
  if (screen != nullptr) static_cast<SessionScreen*>(screen)->setTeam2RP(points);
}
void logSetTeamTechBase(aObject* screen, int32_t team, int32_t techBase) {
  if (screen != nullptr) static_cast<SessionScreen*>(screen)->setTeamTechBase(char(team), char(techBase));
}
void logFileReport(aObject* screen, uint32_t id, int32_t haveIt) {
  if (screen != nullptr) static_cast<SessionScreen*>(screen)->fileReport(id, haveIt);
}
void logLoadMission(aObject* screen, const char* name) {
  if (screen != nullptr) static_cast<SessionScreen*>(screen)->loadMission(name);
}
void logSomeoneCheckedIn() {
  if (sessionScreen() != nullptr) sessionScreen()->someoneCheckedIn();
}
