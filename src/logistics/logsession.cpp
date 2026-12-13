#include "logistics/logsession.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "HonorB.h"
#include "LinkUp/dpgroup.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/linkup.h"
#include "LinkUp/sessionmanager.h"
#include "Lib/aError.h"
#include "Vfx/vfx.h"
#include "gui/afont.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logdlg.h"
#include "logistics/logistics.h"
#include "logistics/ticker.h"
#include "main.h"
#include "mission/mission.h"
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

int32_t pointsOf(lTextObject* object) { return object->buffer != nullptr ? int32_t(std::atol(object->buffer)) : 0; }
}  // namespace

// stand for 0x0070b780, 0x0070c730, 0x0070c7d0, 0x0070cac0, 0x00703800 (docs/fixes.md SessionScreenHooks)
void lScreenSwitchEventHandler(aObject* object, aEvent* event) {
  if (sessionScreenHooks.screenSwitch != nullptr) sessionScreenHooks.screenSwitch(object, event);
}
void LoadMissionCallback() {
  if (sessionScreenHooks.loadMission != nullptr) sessionScreenHooks.loadMission();
}
void StartMissionCallback() {
  if (sessionScreenHooks.startMission != nullptr) sessionScreenHooks.startMission();
}
void SessionScreenDrawRoutine(aObject* object) {
  if (sessionScreenHooks.drawRoutine != nullptr) sessionScreenHooks.drawRoutine(object);
}
void CancelToMPlayer() {
  if (sessionScreenHooks.cancelToMPlayer != nullptr) sessionScreenHooks.cancelToMPlayer();
}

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
    error = uint32_t(beginButton->init(0x1de, 0x1b4, 0x5e, 0x13, nullptr));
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
    error = uint32_t(description->init(0x17f, 0x35, 0xdc, 0x82, nullptr));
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
    team2Points->lObject::init(0x1d1, 0x184, 0x42, 0xe, nullptr, nullptr);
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
      {&team2Up, 0x1c4, 0x183, "Ses_bh_rpup.tga", "Ses_bg_rpup.tga", "Ses_bn_rpup.tga"},
      {&team2Down, 0x1c4, 0x18b, "Ses_bh_rpdn.tga", "Ses_bg_rpdn.tga", "Ses_bn_rpdn.tga"},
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
  techButtonInit(techButton[2], 0x215, "ses_bh_is.tga", "ses_bg_is.tga", 2, 1, false);
  techButtonInit(techButton[3], 0x23b, "ses_bh_clan.tga", "ses_bg_clan.tga", 2, -1, true);

  dropTargetCount = 6;
  dropTargets = static_cast<GuiRect*>(::operator new(0x60, std::nothrow));
  if (dropTargets != nullptr) {
    static const int32_t rects[6][4] = {{0xf7, 0x132, 0x199, 0x144}, {0xf7, 0x148, 0x199, 0x15a}, {0xf7, 0x15d, 0x199, 0x16f},
                                        {0x1b9, 0x132, 0x25b, 0x144}, {0x1b9, 0x148, 0x25b, 0x15a}, {0x1b9, 0x15d, 0x25a, 0x16f}};
    for (int32_t i = 0; i < 6; ++i) dropTargets[i] = GuiRect{rects[i][0], rects[i][1], rects[i][2], rects[i][3]};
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
  if (field54c != nullptr) {
    logisticsHeapDelete(field54c);
    field54c = nullptr;
  }
  if (playersText != nullptr) {
    logisticsHeapDelete(playersText);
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
  aFont::writeString(guiFonts.medWhiteFont, port->frame(), 0x20e, 199,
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
    aFont::writeString(guiFonts.lgWhiteFont, lportValue->frame(), 0x219, 0x185, reinterpret_cast<uint8_t*>(text), -1);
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
      if (sessionScreenHooks.assignPlayer != nullptr)
        sessionScreenHooks.assignPlayer(this, object->playerId, hit < 0 ? 0 : teams[hit], hit < 0 ? 0 : slots[hit], 0);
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
  if (sessionScreenHooks.cancelMission != nullptr) sessionScreenHooks.cancelMission(this);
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
    if (sessionScreenHooks.setPlayerId != nullptr) sessionScreenHooks.setPlayerId(object, ids[index]);
    object->ShowGUIWindow(-1);
    object->field4cc = 0;
    if (sessionScreenHooks.assignPlayer != nullptr) sessionScreenHooks.assignPlayer(this, ids[index], 0, 0, -1);
    lights->setPlayerID(index, ids[index]);
    lights->setPlayerStatus(ids[index], joined == 0 ? 0 : 2);
    ++index;
  } while (index < 6 && ids[index] != 0xffffffff);
  if (host == 0 || joined != 0) {
    if (sessionScreenHooks.controlsOff != nullptr) sessionScreenHooks.controlsOff(this);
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
      if (sessionScreenHooks.someoneCheckedIn != nullptr) sessionScreenHooks.someoneCheckedIn(this);
    }
  } else if (sessionScreenHooks.controlsOn != nullptr) {
    sessionScreenHooks.controlsOn(this);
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
