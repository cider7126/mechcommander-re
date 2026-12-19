# Logistics: the screens between missions (MC1-211 groundwork)

Groundwork for MC1-211, written from `docs/symbols.csv`, `analysis-output/mcx.asm` (the calls) and the exe's data (the
vtables); no code is ported by this note. Every function of the `logistics/` folder and `logistics.cpp` is in
[logistics-functions.md](logistics-functions.md) with its address, size, callers and ported status.

## What is there

- **661 functions**, 327 KB; **29 are ported** (4.3 KB: `lPort`, `lObject`, `Ticker`). **632 are not, 323 KB.**
- One class holds the logic, `Logistics` (0x1908 bytes, `globalLogPtr`); the rest are the screens, their blocks and the lists it keeps.

| File | Unported KB | Functions | What it holds |
|---|---|---|---|
| `logistics.cpp` | 96.9 | 168 | `Logistics` (init, loadCampaign, prepareScenario, getCurrentMission, the screen set-ups, the multiplayer parts), the mech, vehicle, pilot and inventory lists, `MPPlayerLights` |
| `logistics/mrblock.cpp` | 36.9 | 51 | `MechRepairBlock`, `VehicleRepairBlock`, `BriefingBox`, `LogMech::calcStatus` |
| `logistics/purchase.cpp` | 31.6 | 54 | the purchase blocks and their lists |
| `logistics/invblock.cpp` | 24.3 | 31 | the inventory blocks (mech, vehicle, pilot, component) |
| `logistics/loggen.cpp` | 23.6 | 68 | the screens' controls (`lButton`, `lTextObject`, `lSlider`...), `FileScrollPane`, `GenericScreen`, `MCSplashScreen`, `GameList` |
| `logistics/logmain.cpp` | 22.7 | 87 | the front end's menus and their button callbacks, the network menus |
| `logistics/logsession.cpp` | 19.0 | 54 | the session (lobby) screen, the chat input, the player names |
| `logistics/logbri.cpp` | 19.0 | 20 | `BriefingScreen`, `MechBriefBlock` |
| `logistics/misslog.cpp` | 18.9 | 16 | `MissionLogisticsBridge`: the files that carry a result into the next mission and the player's force into it |
| `logistics/logscrn.cpp` | 9.9 | 26 | `LogInvScreen` (the lab's panes), `LogChatWindow` |
| `logistics/logdlg.cpp` | 7.9 | 31 | the dialogs |
| `logistics/logrep.cpp` | 6.4 | 12 | `RepairScreen` |
| `logistics/logpur.cpp` | 3.8 | 5 | `PurchaseScreen` |
| `logistics/smuti.cpp` | 1.6 | 3 | `SMUTI::process` |
| `logistics/loggen.h` | 0.1 | 6 | inline `lButton` getters |

## How the mission uses it

`Mission` (ported, MC1-186..190) calls Logistics only through `missionHooks` (`src/mission/mission.h`). Each hook below stands for a
function listed with its callers from `mcx.asm`:

| Hook | Stands for | Called by (the original) |
|---|---|---|
| `newLogistics`, `logisticsInit` | `operator new` + `Logistics::init` 0x6edcc0 (9.8 KB) | `Mission::init`, `Mission::EndScenario` |
| `deleteLogistics` | `Logistics::destroy` 0x6f0d90 (3.2 KB; ported, L15) | `Mission::destroy`, `Mission::StartScenario` |
| `loadCampaign` | `Logistics::loadCampaign` 0x6f4de0 (7.5 KB) | `Mission::EndScenario` (and the front end's New/Load) |
| `getCurrentMission` | 0x6fc810 (1.6 KB) | `Mission::SetupNextSegment`, `Mission::run`, `Mission::EndScenario`, `loadCampaign` |
| `setUpBriefingScreen` | 0x6f3dc0 (1.5 KB) | `Mission::EndScenario` and the front end |
| `showLogScreen`, `logScreenShowing`, `logOnMainScreen`, `hideLogScreen`, `logToMainScreen` | 0x6f1a20 and field reads at +0x4b4, +0x4cc, +0x224 | `Mission::run` state 3, `Mission::EndScenario` |
| `prepareScenario` | 0x6f6b60 (17 KB) | `Mission::StartScenario` |
| `writeBridge` | `MissionLogisticsBridge::missionResultsStartingFitWriter` 0x7111e0 (2.8 KB) | `Mission::EndScenario` |
| `logMission`, `logNetworkMission`, `lobbyFailedDialog` | field reads at +0xc, +0x1904, and `Mission::init`'s dialog (0x72a310..0x72a3c7) | `Mission::run`, `Mission::init` |
| `logisticsChat` | `LogisticsChatCallback` 0x6fe650 | the network |

Outside the mission, Logistics' functions are called from `aSystem::stop` (`destroyAllFITFiles`), the network's callbacks
(`MultiPlayerApplicationCallback`, `handleApp*` in `multplyr.cpp`: the force messages, `SessionScreen`'s `assignPlayer`, `loadMission`...) and `AssertTest`
(`BriefingScreen::StopSmackerMovies`). `ReusableDialog::activate/setText/setTwoButton` and `lButton::setUpPicture/setDownPicture` are called by `Mission::init`'s dialog.

## What logistics needs from outside, still unported

Direct calls out of the folder to functions that are not ported (and are not C library) are only the network's. Everything else a
logistics function calls directly is ported already (the gui, iface, mission, FIT files, sprites, sound).

| Needs | From | Used by |
|---|---|---|
| 24 functions: FIDPPlayer::IsInGroup, SessionManager::AddPlayerToGroup, SessionManager::CancelDialing, SessionManager::ConnectComPort, SessionManager::ConnectIPX, SessionManager::ConnectModem, SessionManager::ConnectTCP, SessionManager::Dial, SessionManager::FindMatchingSession, SessionManager::FindModems, SessionManager::GetGroup, SessionManager::GetModemName, SessionManager::GetPlayer, SessionManager::GetPlayers, SessionManager::GetSessions, SessionManager::JoinSession, SessionManager::LockSession, SessionManager::RemovePlayerFromGroup, SessionManager::SendLatencyInfo, SessionManager::SendMessageToGroupGuaranteed, SessionManager::SendPing, SessionManager::isIPXAvailable, SessionManager::isModemAvailable, SessionManager::isTCPAvailable | `LinkUp` (5.7 KB) | loggen.cpp, logistics.cpp, logmain.cpp, logscrn.cpp, logsession.cpp |
| 2 functions: FLinkedList<char>::Del, MessageTagger::Clear | `Linkup` (0.2 KB) | logistics.cpp, logsession.cpp |
| 15 functions: MultiPlayer::createSession, MultiPlayer::destroy, MultiPlayer::init, MultiPlayer::isMyTeammate, MultiPlayer::joinSession, MultiPlayer::leaveSession, MultiPlayer::numPlayers, MultiPlayer::operator_delete, MultiPlayer::operator_new, MultiPlayer::playersOnEnemyTeam, MultiPlayer::playersOnHomeTeam, MultiPlayer::sendChat, MultiPlayer::sendFileInquiry, MultiPlayer::sendReadyForBattle | `network` (2.7 KB) | logbri.cpp, logistics.cpp, logmain.cpp, logsession.cpp |

Two limits of this list: a call through a pointer (a virtual call, a callback) is not in `mcx.asm` as a call, so I followed the vtables
the exe's data holds and every address a function takes (the screens' button callbacks), but not what a screen calls in its *objects*
(the gui widgets' virtual methods); those are ported. Globals are not listed; each story's note lists the ones its functions use.
The multiplayer functions (`MultiPlayer`, `SessionManager`) belong to MC1-171 (network): the stories that call them (M2, M2b, M3, M3b, M1b)
go after it, or port with hooks as `Mission` did (`setupLobbyGame`, `deleteMultiPlayer`).

## The split

Sizes: the project's calibration puts a 13-point story at 1 to 1.5 hours, and the ports ran at about 6.6 KB an hour, so a story here holds
at most about 12 KB, and a single function past that (`prepareScenario` 17 KB, `MechRepairBlock::handleEvent` 11.8 KB, `Logistics::init`
9.8 KB) goes in sections, each tested against the original to a stop as `Scenario::init` and `InterfaceObject::handleEvent` were. Points are
by KB (under 2: 2; 4: 3; 6.5: 5; 10: 8; more: 13), 13 for a function in sections. Confidence is low until a story's own groundwork.

The order is by what makes the campaign play: the order of the rows is the order to do them in. Calls to a story later in the table are hooks, as `Mission`
does today, and the later story retires them; the table gives each story's calls into others (count of called functions) so the hooks can be listed up front.

| # | Story | Pts | KB | Fns | Retires | Calls into later stories (hooks) | Calls into earlier |
|---|---|---|---|---|---|---|---|
| 1 | **L1** The mission writes its results for the next one: MissionLogisticsBridge::missionResults* (the bridge the results screen hands on) and destroyAllFITFiles | 5 | 6.4 | 5 | `writeBridge` (MissionLogisticsBridge::missionResultsStartingFitWriter 0x7111e0) |  |  |
| 2 | **L2** The logistics screens' controls: buttons, text, scrolling text, sliders, the game list (loggen.cpp, minus the screens) | 8 | 8.6 | 51 |  | L4 (3), L5 (2), L16 (1), M1 (1), M3b (3) |  |
| 3 | **L3** The dialogs: LogDialogBox, ReusableDialog (retires Mission::init's lobby-failed hook), PurchaseDlg, RefitDialog (logdlg.cpp) | 8 | 7.9 | 31 |  | L4 (8), L5 (2), L8 (1), M3b (3) | L2 |
| 4 | **L4** The file list and the generic screen: FileScrollPane, GenericScreen | 8 | 9.9 | 17 |  | L5 (4), L16 (1), M1 (7), L10 (5), M3b (6), M1b (1) | L2 |
| 5 | **L5** The logistics main screen and its chat strip: MCSplashScreen, LogChatWindow, SMUTI | 8 | 8.6 | 18 |  | L16 (3), L17 (3), L22 (2), M1 (16), L10 (6), M2b (3), M3b (21), M1b (18) | L2, L3, L4 |
| 6 | **L8** The inventory list and the lab's helpers: InventoryList, drag icons and drop slots, the compare functions, reorder, pilot shifts, the skill bar and body drawing | 8 | 9.1 | 46 |  | L6 (3), L7 (1), L11 (4), L12 (5), L16 (7), L17 (6), L20 (5), L21 (1), L22 (6), L24b (3), L25 (3), M3 (4) | L3, L5 |
| 7 | **L6** The player's mechs as a list: LogMech, LogMechList (add, replace, delete, sort, load) | 13 | 11.7 | 30 |  | L7 (2), L9 (1), L11 (5), L12 (5), L16 (4), L17 (3), L19 (1), L20 (2), L21 (1), L22 (6), L25 (3), M3 (4) | L3, L5, L8 |
| 8 | **L7** The player's vehicles and pilots as lists: LogVehicleList, LogWarriorList and their items | 13 | 12.6 | 47 |  | L9 (2), L11 (9), L12 (10), L16 (10), L17 (7), L20 (4), L21 (2), L22 (13), L25 (6), M3 (8) | L3, L5, L8, L6 |
| 9 | **L9** The bridge into the mission: logisticsStartingFitWriter and the mech, vehicle and pilot profile writers (the files the next mission loads) | 8 | 8.4 | 8 |  | L23 (1), L24 (1), L24b (1) | L8, L6, L7 |
| 10 | **L11** The briefing's mech blocks: MechBriefBlock and BriefingBox | 8 | 8.1 | 13 |  | L12 (3), L19 (1), L20 (2), L22 (1), M2b (3) | L2, L3, L8, L6, L7 |
| 11 | **L12** The briefing screen: BriefingScreen (the tonnage bars, the mission text, deploy) | 13 | 12.4 | 14 |  | L13 (4), M1 (1), L10 (1) | L2, L3, L8, L6, L7, L11 |
| 12 | **L13** Moving between the logistics screens: setUpMainScreen, setUpBriefingScreen, setUpPurchaseScreen, setUpRepairScreen, setUpSessionScreen, drawScreenButtons, transition, showLogScreen, getCurrentMission | 8 | 6.7 | 9 | `showLogScreen`, `logScreenShowing`, `logOnMainScreen`, `hideLogScreen`, `logToMainScreen`, `setUpBriefingScreen`, `getCurrentMission`, `logMission`, `logNetworkMission` (it also introduces `class Logistics` with the layout so far: `docs/class-layouts.md`) | L18 (12), L16 (1), L22 (3), L25 (1), M2 (2), M3 (1) | L5, L11, L12 |
| 13 | **L14** Loading a campaign: loadCampaign and the campaign purchasing set-ups | 13 | 13.5 | 5 | `loadCampaign` | L18 (7), L23 (6), L24 (6), L24b (6), L10 (1), M2 (1), M2b (2) | L8, L6, L7, L11, L13 |
| 14 | **L15** Leaving the logistics: Logistics::destroy and the lists' destructors | 3 | 3.1 | 1 | `deleteLogistics` | L23 (1), L24 (1), L24b (1), M2 (1) | L8, L6, L7 |
| 15 | **L27** Logistics::prepareScenario, part 1: the first half of its 17 KB, in sections, each tested against the original to its stop | 13 | 8.3 | 1 |  | L10 (1), M2 (1) | L6, L7, L9 |
| 16 | **L28** Logistics::prepareScenario, part 2: the second half, with the bridge and the mission's start; retires the prepareScenario hook | 13 | 8.3 | 0 | `prepareScenario` |  |  |
| 17 | **L26** Logistics::init (9.8 KB, in sections, to the screens' construction) and MyGetUserName | 13 | 9.8 | 2 | `newLogistics`, `logisticsInit`, `lobbyFailedDialog` (the dialog Logistics' init builds) | L17 (3), L22 (7), L25 (4), M1 (1), L10 (1), M3 (4), M1b (7) | L2, L3, L5, L8, L6, L7, L12, L13 |
| | **Milestone 1: won mission 1 → the next mission's briefing → deploy → mission 2** (cumulative 154 KB, 163 points) | | | | | | |
| 18 | **L18** The inventory screen's panes: LogInvScreen | 8 | 8.0 | 17 |  | L16 (3), L17 (3), L19 (1), L22 (1), L23 (3), L24 (2), L24b (3) | L8, L6, L7 |
| 19 | **L16** The mech lab's inventory, part 1: InventoryBlock, MechInventoryBlock, PilotInventoryBlock | 13 | 11.5 | 18 |  | L17 (3), L19 (1), L22 (2), L24b (1) | L2, L3, L5, L8, L6, L7, L18 |
| 20 | **L17** The mech lab's inventory, part 2: VehicleInventoryBlock, CompInventoryBlock and their callbacks | 13 | 11.9 | 11 |  | L20 (2), L22 (3) | L2, L3, L5, L8, L6, L7, L18, L16 |
| 21 | **L19** The mech repair block, part 1: its drawing and set-up | 8 | 6.9 | 8 |  | L20 (3) | L8, L6, L18 |
| 22 | **L20** The mech repair block, part 2: the bars, the pilot and weapon lists, the repairs, the item drag icon | 13 | 11.2 | 23 |  | M2b (1) | L5, L8, L6, L7, L18, L16, L17, L19 |
| 23 | **L21** MechRepairBlock::handleEvent (11.8 KB, in sections), with its stops | 13 | 11.5 | 1 |  | L22 (2) | L2, L3, L5, L8, L6, L7, L18, L16, L17, L19, L20 |
| 24 | **L22** The vehicle repair block and the repair screen: VehicleRepairBlock, RepairScreen | 13 | 10.8 | 21 |  | M1 (1), L10 (1) | L8, L6, L7, L13, L18, L19 |
| 25 | **L23** Buying mechs: MechPurchaseBlock, PurMechList, PurMechData | 13 | 12.9 | 17 |  | L24 (2), L24b (2) | L2, L3, L5, L8 |
| 26 | **L24** Buying vehicles: VehiclePurchaseBlock, PurVehicleList and their items | 8 | 7.8 | 15 |  | L24b (2) | L2, L3, L5, L8 |
| 27 | **L24b** Buying components and pilots: CompPurchaseBlock, PilotPurchaseBlock, PurPilotList and the purchase callbacks | 13 | 10.9 | 22 |  |  | L2, L3, L5, L8, L6, L7, L18, L16, L17, L23, L24 |
| 28 | **L25** The purchase screen: PurchaseScreen | 3 | 3.8 | 5 | `newPurchaseScreen`, `drawPurchaseBackground` | M1 (1), L10 (1) | L13, L18 |
| 29 | **M1** The front end's solo menus: NewCampaign, NewMCXCampaign, ShowPreferences, ReplayCinema, game over, exit and their callbacks (logmain.cpp) | 5 | 5.3 | 27 |  | L10 (11), M2 (1) | L2, L3, L13, L14 |
| 30 | **L10** Saving: logisticsSaveGame, saveCampaign, processCheatCode, the save and load screens' callbacks | 13 | 11.5 | 20 |  | M3b (1) | L2, L3, L4, L8, L7, L9, L12, L13, L14, L18, L19, L20, L23, L24, L24b, M1 |
| 31 | **M2** Multiplayer in Logistics, part 1: prepareMultiplayerScenario, initializeMultiplayer, destroyMultiplayer, the slots and the purchasing set-up | 8 | 8.8 | 5 |  | M2b (1), M3b (1) | L8, L6, L7, L9, L17, L22, L23, L24, L24b |
| 32 | **M2b** Multiplayer in Logistics, part 2: the force messages, the chat, the lost player and the player lights | 5 | 5.4 | 22 | `logisticsChat` | M3 (1) | L2, L3, L5, L8, L6, L7, L11, L12, M1, M2 |
| 33 | **M3** The session (lobby) screen, part 1: SessionScreen's set-up, draw and events | 8 | 6.7 | 8 |  | M3b (21), M1b (2) | L2, L4, L5, L13, M1, M2b |
| 34 | **M3b** The session (lobby) screen, part 2: assigning players, files and the mission; the chat input, the player name, the tool and spinner buttons | 13 | 12.4 | 49 |  | M1b (1) | L2, L3, L4, L5, L13, L14, M1, L10, M2, M2b |
| 35 | **M1b** The front end's network menus: ConnectScreen, the LAN, modem, serial and internet screens, host and join (logmain.cpp) | 13 | 11.6 | 45 |  |  | L2, L3, L4, L5, L13, L26, M1, L10, M3 |

Total: 35 stories, 346 points, 323 KB (the unported part of the folder: 323 KB, `prepareScenario` counted once).

### Milestones

1. **Milestone 1** (stories 1 to 17, 154 KB): a won mission writes its result (L1), the campaign's next start file is loaded (L14), the briefing shows the next mission with its mechs and pilots (L11, L12, L13), the player deploys, and `prepareScenario` writes the bridge and mission 2 starts (L27, L28). `Logistics::init` (L26) builds the screens; the mech lab's three screens and the session screen are built by hooks until their stories (`RepairScreen::init`, `PurchaseScreen::init`, `SessionScreen::init` stay hooks). The mech lab buttons on the briefing do nothing until then.
2. **The mech lab** (L18 to L25: LogInvScreen, the inventory, repair and purchase blocks and screens): salvage, repairs, buying; the hooks of milestone 1 go.
3. **The front end and saving** (M1, L10): New campaign, Load, Save, preferences, the cinema replay, so a campaign starts from the menu.
4. **Multiplayer** (M2, M2b, M3, M3b, M1b): after MC1-171.

A smaller first slice tests mission 1 → mission 2 sooner: L1, L8, L6, L7, L9, L14, L15, L27, L28 (about 82 KB) with every screen a hook and the choices made by a test (a fixed force), which tests the chain without any screen. `loadCampaign` and the lists call the repair, purchase and briefing screens (their `addMechToList` and the like), so those calls are hooks in that slice too.

### Notes on single stories

- **Address-taken edges.** Many of the "calls into later stories" for the early screens (L4, L5) are addresses a screen takes to wire its buttons (`MCSplashScreen::init` takes every menu callback of `logmain.cpp`). Until the callback's story, the screen gets a null or a stand-in for that button; a later story fills it in. They are counted with the calls so none is a surprise.
- The story names (L1..L28, M1..M3b) are this note's, to be replaced by the lead's keys; the order of the table is the order of work.
- **L13** starts the C++ class `Logistics`: the layout is in `docs/class-layouts.md` only for `Ticker` today. Later stories add fields as their functions use them.
- **L14**: `loadCampaign` calls `setUpCampaignPurchasing` -> `setUpPurchasing` and `loadQuickStart` (a solo, "quick start" force); `setUpMPPurchasing` is in M2.
- **L27 and L28**: `prepareScenario` is one 17 KB function; its multiplayer branch calls `prepareMultiplayerScenario` (M2, 5 KB), which stays a hook.
- **L21**: one function, `MechRepairBlock::handleEvent`: the biggest in the mech lab.
- **Unused code**: `missionResultsVehicleProfileWriter`, `addReorderPilotIndexes`, `removeReorderPilotIndexes`, the `*Reader` and `*LoadGame` stubs have no callers in `mcx.asm`; they are ported "never called; preserved" with the rest of their file.
- The button callbacks of `logmain.cpp` (`NewCampaign`, `SaveScreen`...) have no direct callers: they are reached through function pointers the menu screens take (the `*CDTester` functions and the screens' tables), so they are in M1/L10/M1b by what they do.

## Each story's functions

The list of the functions by story is in [logistics-functions.md](logistics-functions.md) (the same table, the story in the last column).

## How this was made

- Functions and sizes: `docs/symbols.csv`, the rows whose source is `logistics.cpp` or `logistics/`.
- Ported: an `MCX.EXE 2.99.7.2601 @ 0x...` line for the address in `src/`.
- Callers: `call` and tail `jmp` instructions in `analysis-output/mcx.asm`, plus ("vtable") the exe's data words that hold the address, and ("taken") an address pushed or moved as a value.
- The calls into other stories and the stories' sizes come from the same data; both lists are one function, one story.

## L1: the results bridge writers (MC1-229)

`logistics/misslog.cpp`'s first five functions are ported in `src/logistics/misslog.cpp`:

| Address | Function | What it writes |
|---|---|---|
| 0x00711140 | `destroyAllFITFiles(path)` | deletes every `*.fit` in a folder (`aSystem::stop` calls it on `saveTempPath` first, 0x00613b7e; the port's `stop` does too) |
| 0x007111e0 | `missionResultsStartingFitWriter(name)` | `<saveTempPath><name>.fit` (the planet, the purchase file, the resource points, a `[Warriors]` and a `[Mechs]` list that name a packet each, the 50 components with their counts), then a packet file `<savePath><name>.pkk` of that file and each profile (packet 0 the starting FIT, then the pilots', the mechs'), then every temporary file deleted (the profiles, `bridge`, `mech0000`..`mech0011`, `warr0000`..`warr0011`) |
| 0x00711cd0 | `missionResultsMechProfileWriter(name, mech, salvaged)` | one mech's profile: its type and name, engine, armor (max and current), body locations (CASE, structure, hot spot, critical spaces) and inventory |
| 0x00712380 | `missionResultsVehicleProfileWriter(name, vehicle)` | the same for a ground vehicle (never called; preserved) |
| 0x007127b0 | `missionResultsWarriorProfileWriter(name, pilot)` | a pilot: names, personality, skills (current, original, latest, points) and wounds |

Every float that goes into a byte (`CurInternalStructure`, `CurArmorPoints`, `MaxRunSpeed`, the pilots' skills and
wounds) is `_ftol`'s (wrapping), then the low byte. `Mission::EndScenario` makes the bridge on its stack and calls the
starting writer with the scenario's script name (`missionHooks.writeBridge`, which now defaults to the real
writer; the mission tests that log it keep their stand-in).
The pilot loops of the starting writer take a warrior whose mech is the home team's, this machine's, and not one still
to be won before a win; the mech and vehicle profile writers write their inventory lists alike (the items that are not
weapons or ammo, then the weapons, then the ammo). `MissionLogisticsBridge` has no fields (sizeof 1: `Mission::EndScenario`
makes one on its stack, 0x0072bcd2).
Test: `tests/differential/test_misslog.py` (the files against the original's), `tests/test_misslog_bounds.cpp` (ASan).

## L2: the screens' controls (MC1-230)

`logistics/loggen.cpp`'s controls are ported in `src/logistics/loggen.{h,cpp}`: every one is an `lObject` (a block from
the logistics heap, `aObject`'s constructor, then the vtable), made by the screens' `init`s.

| Class (size) | Vtable | What it is |
|---|---|---|
| `lCallback` (0x10) | 0x00781aa4 | an `aCallback` from the logistics heap |
| `lButton` (0x4e4) | 0x007816f0 | four pictures (up, over, down, gray), a callback, the click sound (0xf) and the enter sound (-1); `draw` picks the picture, a click plays the sound, draws, updates the display (0x61e2e0) and runs the callback |
| `lTextObject` (0x4ec) | 0x00781838 | an edit box: a buffer and the text it began with, a caret (a timer from `GetCaretBlinkTime`) and a type (0 text, 1 digits, 2 anything, 3 the digits 2 to 6, -1 not editable) |
| `lScrollTextObject` (0x4f8) | 0x00781f9c | lines of colored text in a 0x1000-byte buffer (one color byte, then the line and `\n`), a scroll tab (`LogPaintScrollTab`, `LogScrollTabEventHandler`) and highlighted lines |
| `GameList` (0x910) | 0x00781e5c | a scroll text of the hosted games: 64 session ids, the one selected, the sessions a player left (`deletedSessions`, 64) |
| `lSlider` (0x4cc) | 0x007820dc | a thumb picture (`prefs_02.tga`) on a range |

Quirks kept (docs/discoveries.md has the ones that change play):

- `lTextObject`'s constructor is inline in every screen that makes one (0x6e56cc and two more): the type and the
  caret start at -1 (not editable until `initBuffer` gives it a type); `initBuffer` leaves the length and the cursor.
- `setStringBuffer` of a text as long as the buffer cuts it to `size - 1` and returns -1 without changing the length;
  a key then puts the cursor at the buffer's size (a byte past it: the block's slack).
- `lScrollTextObject` indexes its fonts as `fonts[color][size]` (`color * 3 + fontSize`): `fontSize` is 0 to 2. An
  `init` under 0x1e high stops with no text buffer (the tab's height would be negative).
- `GameList::getSelectedGame` with nothing selected asks the list to refresh itself (a timer event) and returns
  `&guids[-1]`, a pointer inside the object. `handleEvent`'s walk over the sessions stops at the first session left.
- `lSlider` takes the mouse offset as a single float, then divides by the room (the width less the thumb's) and
  multiplies by the range, as `_ftol`'s double math.
- The game list's two posted events (a pick: wParam 3, lParam the row; the list refreshed: wParam 4, lParam -1) set
  only their type and two fields: the rest is the original's stack.

What the port stands in for (FIX (A), docs/fixes.md): the sound, `UpdateDisplay`, `Cancel` (M1's) and
`GetCaretBlinkTime` go through `LogGenHooks`. The sessions are MPlayer's `SessionManager`'s (MC1-273):
`diff_logistics_controls` gives both sides the same sessions (the original's lists, the port's through a DirectPlay
that reports them) and compares the list read, the games and the left sessions.

The four picture setters (`lButton::setUpPicture`, `setOverPicture`, `setGrayPicture`, `setDownPicture`) share one routine, `loadPicture`: the old picture's port is freed, a new one is read from the file, and a failure frees the new one again and leaves the slot empty.

Tests: `tests/differential/test_logistics_controls.py` (the five controls and their children against the original, on
the logistics panes' heap and pictures: 100 random calls a round), `gui_logistics_controls_guards` in
`tests/test_gui.cpp` (ASan).

## L3: the dialogs (MC1-231)

`logistics/logdlg.cpp`'s dialogs are ported in `src/logistics/logdlg.{h,cpp}`: each is an `lObject` made by
`Logistics::init` (the constructors are inline there: 0x6ef0e9, 0x6ef144, 0x6ef250) and added to the screen window.

| Class (size) | Vtable | What it is |
|---|---|---|
| `LogDialogBox` (0x4d8) | 0x007833e4 | the box's frame (`lspcb00.tga`), its two buttons (`lspcb01`, `lspcb02`) and a spinner (`lspcb05`, `lspcb06`), over a darkened copy of the screen; `activate` grabs the mouse and draws, `deactivate` lets go and calls its routine with the result |
| `PurchaseDlg` (0x4f4) | 0x00782b78 | a `LogDialogBox` for buying: a type (0 to 7: the picture and which arrows work), a unit price, a limit, two texts (the title and a line, red for type 3), an amount held between 0 and the limit by the resource points, the arrows' timer (every 200 ms while held) |
| `ReusableDialog` (0x4ec) | 0x00782a44 | the message box: `dbox_top`, `dbox_middle` (repeated per two lines of text) and `dbox_bottom` tiles, a text wrapped to the width less 0x14, one or two `lDialogButton`s, an optional timeout that deactivates it with a result |
| `lDialogButton` (0x4ec) | 0x007815a8 | an `lButton` that, clicked, draws pressed, plays 0x34, runs its callback and deactivates its parent with its result |
| `RefitDialog` (0x4f4) | 0x00782910 | a `ReusableDialog` whose text is a comma-separated list, drawn one item a line under two resource strings (0x54, 0x62) |

Quirks kept:

- A dialog is shown (`activate`) before it takes events or draws: `LogDialogBox::drawBackground` copies the backdrop
  `activate` makes (FIX (A): nothing is copied while there is none).
- `ReusableDialog::init` ignores its arguments and puts the dialog at 200 down and centered; `activate` centers it on
  the 640 by 480 screen with `moveTo`.
- `deactivate` keeps the routine and the buttons' callbacks when `keepCallback` (+0x4d4) is set, once; otherwise it
  clears them, the timer and the timeout.
- `RefitDialog::setText` turns the commas into periods to count them, then copies the text back; `draw` cuts each
  comma with a 0 as it writes the line, so the text is drawn once (`drawn`, +0x4f0) until set again.
- `PurchaseDlg::init` keeps a title and a line of its own (the CRT's `new`), not the heap's; a replaced picture frees the old one.
- The price and the points are written with the black font's width and the white font's pixels.
- `RefitDialog::wrapText` after its last piece writes a space over the string's end and goes on reading the bytes
  after it: FIX (A), it stops there (docs/fixes.md).
- The original asks `IsBadReadPtr` before calling a dialog's routine; the port calls it when it is not null (FIX (A)).

What the port stands in for (FIX (A), docs/fixes.md, `LogDlgHooks`): `Logistics::darken` (0x6fd090, L8's: the
screen behind the dialog is not darkened until it is ported); `CancelToMPlayer` (0x703800, the lobby-failed
dialog's button) is the ported one since M1b (MC1-288). `Mission::init`'s lobby-failed hook (`missionHooks.lobbyFailedDialog`) still stands, because its
dialog is a field of the `Logistics` (+0x18a8), not ported until L26; `logLobbyFailedDialog` is its sequence on a
dialog, ready for it.

Tests: `tests/differential/test_logistics_dialogs.py` (the four dialogs and the buttons against the original, on the
logistics panes' heap and pictures: 120 random calls a round), `gui_logistics_dialogs_guards` in `tests/test_gui.cpp`
(ASan).


## L4: the file lists and the generic screen (MC1-232)

`logistics/loggen.cpp`'s file list and the screen built from a FIT file are ported in `src/logistics/loggen.{h,cpp}`.

| Class (size) | Vtable | What it is |
|---|---|---|
| `FileScrollPane` (0x550) | 0x0078196c | a `ScrollPane` listing the files of a folder (`.sav`, `.sol`, `.mpk`): a name a line, the selected one boxed; three headers (the bar's art tiled, an up and a down arrow); on a save screen a click on a row opens a text box over it to type the name |
| `GenericScreen` (0x4dc) | 0x00781be0 | an `lObject` filled from a FIT file's `Elements` block: the background (with its palette, if asked), buttons (`lButton`s with up, gray, down and over pictures, a sound, and one of 12 routines), text boxes, a file list; `ShowGUIWindow` enables its buttons by the mission, the saves, the movie and the memory |

What `getAllFiles` does, as the original: counts the files with the extension (one more on a save screen with a mission),
makes the names, the operation, the mission and the points arrays, opens the two master mission files (`mechcmdr1`,
`xmechcmdr1`) for every list that is not multiplayer (and asserts when they are not there), reads each save's packet 0
(planet, mission number, resource points) and the operation and mission the master says for that mission, sorts the
names with an exchange sort (the other arrays with them), and keeps the selected name selected.

Quirks kept:

- The directory name is copied into a new block each time `setStartDirectory` is called; the old one is never freed (`setStartDirectory` stores the new block at `[this+0x524]` at 0x6e288e without a free of the old pointer before it).
- The sort compares the names with `strcmp` (case matters); the master file chosen is the save's planet.
- `GenericScreen::ShowGUIWindow` reads the first file screen's list (+0x4cc) when the screen shown is a file screen, a
  null one included; and the main screen's buttons are the elements 2, 7, 3, 10, 5, 4 and 6, whatever they are.
- `FileScrollPane::setSelectedFile`'s scroll down compares the list's height with `(lineHeight + 1) * index - offset`
  while the first scroll up compares `lineHeight * index - offset`.
- The list's bar is drawn with `0xc0, 0x10, 0x1c, 0x1a ... 0x17, 0x10, 0xc0` rows (the `ScrollPane`'s is 0x35).

What the port stands in for (FIX (A), docs/fixes.md): the `Logistics` fields (`logFields`), the screens' button routines
(`genericScreenCallbacks`), `Cancel` (`logGenHooks.cancel`), the two palette calls (`logGenHooks.activatePalette`,
`activateGamePalette`) and the C runtime's `_findfirst` (`findFiles`); the pointer arrays are 8 bytes beside blocks of
the original's size; a palette file shorter than 0x312 bytes is read as zeros.

Tests: `tests/differential/test_logistics_screens.py` (the list and the screen against the original, on the dialogs'
heap and pictures: a folder of saves, mission and movie files made by the port's writers each round, about 90 random
calls a round), `gui_logistics_screens_guards` in `tests/test_gui.cpp` (ASan).

Left out of the differential test: a picture that is not there or is empty (it stops the game, `GeneralMsg`), a list
under 40 high and one resized (the original writes the thumb past the bar), a multiplayer list with a save pane and a
mission (the original crashes sorting a null name), `.mpk` lists opened as saves, and screens whose elements the
original reads past (a main screen with fewer than 11 elements, a file screen with no list); each is a FIX (A) guard
checked in `gui_logistics_screens_guards`, or a case the game never makes.

## L5: the splash screen, the chat window and SMUTI (MC1-233)

`MCSplashScreen` and `LogChatWindow` are ported in `src/logistics/loggen.{h,cpp}`, `SMUTI` in `src/gui/smuti.{h,cpp}`
(its object is the `aSystem` member `smuti`, `+0x7d4`).

| Class (size) | Vtable | What it is |
|---|---|---|
| `MCSplashScreen` (0x4e4) | 0x00781aac | a `GenericScreen` with more element types: a picture (6), a scrolling text (7), a game list (8), a slider (9), a tool button (10), blocks (`Blocks`: which elements show together) and the shared background port (`genericPort`, loaded once for all the splash screens; its file name kept so the next screen with the same art does not load it again) |
| `LogChatWindow` (0x4d0) | 0x007832b0 | an `lObject` with a strip picture at the bottom, a `ScrollPane` over a port `scrollback` bytes big (a message scrolls it up by the lines it takes and prints into the room), and an `lChatInput` below |
| `SMUTI` (0x128) | | the text printer the chat and the briefing use: the text's codes between the letters |

SMUTI's codes: `%c` (center the text up to the next `%`), `%fc<digit>` (color), `%fl`, `%fm`, `%fs` (large, medium,
small), `%n` (new line), `%t<n>` (tab to n), `%%`; any other `%x` prints both letters. Lines wrap at the width on the
last space.

Quirks kept:

- A `%c` line ends by writing the last letter of its text over the byte where the scan stopped: the source text is
  changed, and the letter is drawn twice when the line is cut at the width. The chat window prints a line twice (to
  measure it and to draw it), so the second print sees the changed text.
- A wrap with nothing on the line reads and clears the byte before the line (the high byte of the color index) at
  0x0072947f and 0x00729490.
- `MCSplashScreen::init` sets the picture elements' depth to -11 for the sixth element and -10 for the others (`i == 6`).
- The chat window's destructor runs `lObject::destroy` three times (`destroy`, the destructor's own call, the base
  destructor's); each finds its fields cleared.
- `LogChatWindow::handleEvent` calls `x()` and `y()` and passes a key event (type 9) to its parent.
- `processChatString` asks `GetPlayer` for the color even for the sender 0; the name is "?" for 0.

What the port stands in for (FIX (A), docs/fixes.md): the splash screen's button, picture, slider and toggle routines
(`splashHooks`), the Logistics' splash screens and chat colors (`logFields`), the session screens' `lToolButton` and
`lChatInput` (an `lButton` and an `lObject` here), the player names and colors (`chatHooks`, as `aChatWindow`).

Tests: `tests/differential/test_smuti.py` (random texts of words and every code, on and off a port, the text, the state
and the line buffer after each against the original's real SMUTI), `test_logistics_screens.py` (now with splash
screens: all the element types but the tool button, every callback number, the blocks, `showBlock`, the timers) and
`test_logistics_chat.py` (messages, resize, reset, events, timers, delete; the original's lChatInput made an
lObject by its vtable), `gui_logistics_splash_chat_guards` in `tests/test_gui.cpp` (ASan).

Left out of the differential tests: the tool button (type 10: `lToolButton`'s own `init` is not ported), a negative
color index (the original reads before the font table), a line cut short by the end of the text, characters from 0x80
(the original's `VFX_character_draw` crashes on them), clicks on a splash screen's file list (the file screens'
routines), and a chat line taller than its pane; each is a FIX (A) guard checked in the guards test, or a case the
game never makes.

## L8: the inventory list, drag and drop, and reordering (MC1-234)

`InventoryList` (12 bytes: head, count, a byte counter for the statistics' order), its items (0x48 bytes: master ID,
name, copies, description, statistics, a purchase block and an inventory block) and their statistics (0x1c bytes) are
ported in `src/logistics/logistics.{h,cpp}` with `DragIcon::display`, `DropSlot`'s `new` and `delete`, the two compare
functions, and the members of `Logistics` that order the lists and draw the lab's bars and figures.

Quirks kept:

- The list is sorted by master ID, largest first. `addItem` on a component already there puts the new statistic after
  the first one unless the first one's order key is smaller; the loop that was meant to walk the copies never runs. The
  empty list's first item has no description loaded; every other new item does (`loadDescription`: the file named by
  `objectPath` and `objectDesc`, the block `Desc<master index>`, its `DescString` printed behind `%fc4`).
- `getBinaryData` counts every item's size from the first item's copies.
- `sortRange` and `sortName` skip the last item, and `sortName`'s first pass reads its names from the second array while
  swapping the first. Neither is called.
- `reorderMechs` and `reorderVehicles` keep the node they just looked at as the previous one even when they moved it, so
  two moved nodes side by side leave a list pointing at a moved node (a list can loop). `reorderWarriors` keeps its
  walking pointers between warriors.
- `drawVehicleBodyLoc` makes its picture port before it checks that the location has a figure, and leaves it when it has none.

What the port stands in for (FIX (A), docs/fixes.md): the nodes of the mech, vehicle and pilot lists and their calls
(`LogisticsHooks`), the blocks' `init` (`inventoryHooks`), the fields of `*globalLogPtr` (`logFields`).

Tests: `tests/differential/test_logistics_inventory.py` (random lists of components, every call and the heap after),
`test_logistics_lab.py` (the lists' calls and the drawing on random panes), `gui_logistics_l8_guards`
(`tests/test_gui.cpp`, ASan). Left out of the differential tests: the original's crashing calls (an empty list's
`getFacing`, `hitItem`; `getBinaryData` into a buffer of more than one item), a reorder that loops, a body location past
the figures; each is a FIX (A) guard or a case the game never makes.

## L6: the player's mechs (MC1-235)

`LogMech` (600 bytes in the original) and `LogMechList` (8 bytes: the head and the count) are in
`src/logistics/logmech.cpp` and `logistics.h`: 30 functions. A mech is made only from a profile: `addMech(name, ...)` opens
`<profilePath><name>.fit`; `addMech(PacketFile*, packet)` reads a packet of a campaign file; both go through
`addMech(FitIniFile*, required, sorted, blocks)` (6.6 KB), which reads the header (`FileType` must be `MechProfile`), the
`General` block, the `Engine`, `Armor`, `MaxArmorPoints`, `CurArmorPoints` and `InventoryInfo` blocks, one `Item:<n>` block
for each component, one block for each of the eight locations (`CASE`, `CurInternalStructure`, `HotSpotNumber` and a
`Component:<n>` pair for each critical space: the copy's order and the damage, which `hitItem` applies), and the chassis'
`InternalStructure` block from the object packet file (`objectPath` + `objectPakName`, packet = `Chassis`). It then
makes the sort key (`mechSort[NameIndex] * 3`, plus 1 or 2 for the variant), puts the mech in the list in that order (or at
the front when the list is empty or unsorted), runs `calcBR` and `calcPilotModifier` and sets four texts from the string
table (the weight class, the armor class, the structure and the jump jets).

Quirks kept:

- `placeItem` puts a weapon in the location (right arm, left arm, right torso or left torso; large weapons by the large
  count and small by the small count) with the fewest, and when that location is full writes the next location's first
  slot (the slot index runs to 12). An item of form 0xb fills every free slot of the leg location it picks instead of
  one.
- The critical-slot fill is 0xc0 bytes of 0x120, so the sixth to eighth locations' slots are left as they were
  (`FIX (A)`: empty).
- `addMech`'s test of the new `InventoryList` looks at the mech, not the list.
- `calcStatus` takes the torso's rear armor in place of the front when the rear is lower, multiplies the torso, arms and
  head, and the pilot's table {1.0, 0.95, 0.85, 0.75, 0.5, 0.3, 0.0, the head's factor} by the pilot's value.
- `deleteMech` takes the blocks away through their destructors (slot 0, argument 1) and the inventory pane's slot 0x2c.

Never called, ported for preservation: `getMechSize`, `getBinaryData`, `saveMechBinary` and the saved-mechs path of
`addMech`. `saveMechBinary` passes its buffer
pointer's own address, a stack smash (`FIX (A)`).

What the port stands in for (`LogMechHooks`, docs/fixes.md): the three blocks a mech makes with `blocks` set and takes away
(L11, L16, L19) and the inventory pane's removal (the profile writer is L9's, ported). L8's stand-in `LogMech` and the hooks for
`mechCount`, `mechInfo` and `calcPilotModifier` are gone.

Tests: `diff_logistics_mechs` (`tests/differential/test_logistics_mechs.py`: mechs made from generated profiles, random
calls, every field and the inventory compared, the heap compared) and `gui_logistics_l6_guards` (ASan; the guards).
Not covered by the differential test: the `blocks` path (the hooks), `replaceMech` and the packet-file overload of
`addMech`, the saved-mechs path, `loadDescription` of a missing file (a `Fatal`).

## L7: the player's pilots and vehicles (MC1-236)

`LogWarrior` (300 bytes in the original) and `LogWarriorList` (8 bytes: the head and the count) are in
`src/logistics/logwarrior.cpp`; `LogVehicle` (0xd0 bytes) and `LogVehicleList` in `logvehicle.cpp`; the structs and lists
are in `logistics.h`: 47 functions. A pilot is made from a profile (`addWarrior(name, sorted)` opens
`<warriorPath><name>.fit`; the packet overload reads a campaign's packet), through `addWarrior(FitIniFile*, sorted)`:
the `General` block (name, callsign, picture, video, audio, brain, description index, paint scheme and four optional
flags), the personality traits, the skills (with optional original and starting skills and skill points), optional
affinities and the wounds. It sets the rank from the skills (`calcRank`: the weighted mean against `WarriorRankScale`),
the file name from the profile's, puts the pilot in the list by rank and then callsign (or at the front when unsorted) and
makes its inventory block. `replaceWarrior` finds the pilot with the packet's callsign and rewrites its fields. A vehicle
is made the same way from a `GroundVehicleProfile` (the `General`, `Engine`, `Armor`, `InventoryInfo`, item and five
location blocks), with its cost from its items' resource points (`calcVehicleCost`), sorted by tonnage, and three blocks.

Quirks kept:

- A pilot's cost of a wound: 6 minus its wounds is its health; at 0 or less the pilot is "sold" and its status 4.
- `addWarrior` reads the callsign's missing-key message: its assertion text says `NameIndex`.
- `addVehicle(name, ...)` does not read its blocks argument: it always makes the blocks (the argument is pushed and dropped).
- `reorder` swaps with the pilot reached as if it were the next one (a sorted list is the original's exactly), and
  moves the mechs' pilot numbers to follow.
- The warrior and vehicle lists keep their nodes by `next` at +0xc and +0xcc.

Never called, ported for preservation: `replaceVehicle`, `getWarriorSize`, `getBinaryData` and the binary saves of both
lists and the saved-pilots and saved-vehicles paths of the adds.

What the port stands in for (`LogWarriorHooks`, `LogVehicleHooks`, docs/fixes.md): the blocks a pilot or vehicle makes and
takes away (L16, L19) (the two profile writers are L9's, ported). L8's stand-in `LogVehicle`, `LogWarrior`, the lists and
`logisticsHooks.warriorInfo` are gone; L8's reordering and `requiredAssigned` read the real fields (a vehicle's
`assigned` is +0x74 and `deployed` +0x78).

Tests: `diff_logistics_pilots` (`tests/differential/test_logistics_pilots.py`: pilots and vehicles made from generated
profiles and packets, random calls, every field, the inventory and the blocks' log compared, the heap compared) and
`gui_logistics_l7_guards` (ASan; the guards). Not covered by the differential test: the saved-pilots and saved-vehicles
paths, `reorder` on a list it cannot sort, the binary saves, a `Crew` past eight characters.

## L9: the force written into the next mission (MC1-237)

The Logistics side of the bridge is ported in `src/logistics/misslog.cpp`, beside L1's mission side:

| Address | Function | What it writes |
|---|---|---|
| 0x00712b30 | `logisticsStartingFitWriter(name, skipDeployed)` | `<saveTempPath><name>.fit` (the planet, the purchase file's name at `*globalLogPtr` +0x10, the resource points, then the force by list: `Warriors` and `AssWarriors`, `Mechs` and `AssMechs`, `Vehicles` and `AssVehicles`, each member's packet number, the 50 components with the counts in the inventory list), `<savePath><name>.pur` (the purchase lists: mechs with their three types' files and amounts, vehicles, components, pilots with a status) and `<savePath><name>.pkk` (packet 0 the FIT, then each profile, the `.pur` last) |
| 0x00713ca0 | `logisticsMechProfileWriter(name, mech, required)` | one mech's profile, as the mission side's, from the lab's mech; it renumbers the mech's items on the way (`placeItem` into the critical spaces, the counts of other, weapons and ammo) |
| 0x007144c0 | `logisticsVehicleProfileWriter(name, vehicle, required)` | a vehicle's profile |
| 0x00714990 | `logisticsWarriorProfileWriter(name, pilot)` | a pilot's profile |
| 0x00714cb0, 0x00714cc0, 0x00714cd0, 0x00714ce0 | the four `*Reader`s | return 0 (never called; preserved: no `0x00714cb0`, `0x00714cc0`, `0x00714cd0` or `0x00714ce0` anywhere in mcx.asm but their own labels) |

The starting writer's list order: a list is walked from its end for the pilots (the packets run in that order), from its
head for the mechs and vehicles. A pilot goes in `Warriors` when it is not assigned and in `AssWarriors` when it is (the
second list of pilots); a mech in `Mechs` when it is not assigned and in `AssMechs` when it is assigned, not still to be won,
and (when `skipDeployed` is set) not deployed; a vehicle in `Vehicles` when not deployed (the first list's unassigned ones,
then the second list's assigned ones) and in `AssVehicles` when assigned, deployed and not still to be won. A profile's
packet number is the count of the members written before it, in that order (pilots, assigned pilots, mechs, assigned
mechs, vehicles, assigned vehicles). Each purchase pilot's status is looked up in the two pilot lists by description number
(the last match wins: 2, or 1 with health above 0, or 3 for a sold one; the first list first), else the purchase pilot's
own.

Quirks kept:

- The temporary profiles are deleted only for the first (vehicles + mechs + pilots) numbers: the tail ones stay in the
  temp folder.
- A mech's `Pilot` is written as -1 when it is -8 and the mech is not still to be won.
- `placeItem` is called on the lab's mech for every item copy, writing into its critical spaces, so a profile written
  changes the mech (the counts and the spaces as the file has them); each copy's order number (`+0x14`) is its number
  in the file.
- A vehicle's `Crew` is the nine bytes at +0x9c as a string: a nine-character crew runs on into the fields after it.
- The `.pur`'s `ComponantID` has a capital D and the FIT's `ComponantId` does not.

What the port stands in for (`LogBridgeHooks`, docs/fixes.md): the three purchase lists' counts and rows (`PurMechList`,
`PurVehicleList`, `PurPilotList`: L23, L24, L24b). The profile-writer hooks of L6 and L7 (`LogMechHooks`,
`LogWarriorHooks`, `LogVehicleHooks`) are gone: the lists' `save*Text` call the writers, and the L6 and L7 tests run them
on both sides.

Tests: `diff_logistics_bridge` (`tests/differential/test_logistics_bridge.py`: forces made with the L6 and L7 adds, their
flags set, the writers called on both sides, every file under both folders and the lists' state compared, a folder that is
not there) and `gui_logistics_l9_guards` (ASan). Not covered by the differential test: a failure on the second or later
file of the starting writer (a profile that fails to open), a nine-character `Crew` (the ASan test has one).


## L11: the briefing's mech blocks and the briefing box (MC1-238)

Ported in `src/logistics/logbri.cpp` (`MechBriefBlock`, with `BriefingScreen`'s fields it reads) and `src/logistics/mrblock.cpp`
(`BriefingBox`):

| Address | Function | What it does |
|---|---|---|
| 0x006dd760 | `MechBriefBlock::MechBriefBlock` | the 0x4c4-byte block (`operator new`) |
| 0x006dd7c0, 0x006dd810 | `MechBriefBlock::init` (mech, vehicle) | a 0x34 by 0x2e block on its owner (the briefing screen or the mech pane), set on the mech's `+0x24c` or the vehicle's `+0xc8`, drawn once |
| 0x006dd860 | `MechBriefBlock::destroy` | clears the mech and vehicle |
| 0x006dd880 | `MechBriefBlock::handleEvent` | the press (the box shown, the drag started), the drag, the drop on a slot or back in the pane, the right click's free slot, the ticker's text |
| 0x006deb90 | `MechBriefBlock::drawBackground` | the picture, the callsign, the body locations, the condition and health bars |
| 0x0071e6c0 | `BriefingBox::init` | the box of a mech (with its scroll pane of items) or a vehicle |
| 0x0071e780, 0x0071e7b0, 0x0071ebc0, 0x0071ec10 | `destroy`, `drawBackground`, `handleEvent`, `draw` | the box's picture and its pane, drawn on the briefing screen |
| 0x0071eba0, 0x0071ebb0 | `drawVehicleBackground`, `display` | empty (never called; preserved) |

The drop's tests, in the order the original makes them: a block let go on a free slot takes it when the force's tonnage
after it is within the limit (or the no-limit flag is set), else the too-heavy dialog and Betty; a block let go on a slot
that has a mech or a vehicle swaps with it, taking the old one's tonnage off first; a block let go anywhere else goes back in
the pane. A right click (type 6) with no drag from a slot takes the key held (1, 2 or 3: that row) or the first free slot.
Pulling a mech out of the pane is refused with a dialog when its first form-4 item has been hit or any of its eight
locations' part bytes is zero.

Quirks kept:

- The health bar scales the pilot's health by 3.0 and starts at 31.
- A right click with no key held and no free slot scans row 3 (`deploySlot[12..15]`, always zero), so it falls to the
  drop test with the event's point.
- The too-heavy test on a swap counts the old mech's tonnage as already taken off.

Port notes: `tonnageAfter` is the original's sum of `curDeployTonnage` and a mech's or vehicle's tonnage, done in double as
x87 does it; `finishPlacement` is the end every placement shares (the block leaves its parent, joins the screen, moves to
the slot's corner, is drawn, and the tonnages are recalculated).

Stand-ins (FIX (A), docs/fixes.md): `BriefingHooks` (the three force messages: M2b; L12 ported the screen's own
`setUpDeploy`, `drawTonnageBar` and `calcTonnages`), `BriefingBoxHooks` (the repair blocks' `setInventory` and `drawBackground`: L21).

## L12: the briefing screen (MC1-239)

Ported in `src/logistics/logbri.cpp` (`BriefingScreen`, 0x5cc bytes, vtable 0x00782f14, made by `Logistics::init`):

| Address | Function | What it does |
|---|---|---|
| 0x006da4b0 | `BriefingScreen::init` | the background, the mission text pane and the deploy pane, the 12 slot rectangles, the screen added to `screenWindow` |
| 0x006da9c0 | `drawBackground` | the background, the empty-slot covers, the terrain map (`<mission>.log.tga` mapped onto the map's rectangle), the three deploy rows and, in multiplayer, each drop zone's marker line |
| 0x006db5b0, 0x006db6d0 | `display`, `draw` | `display` redraws the movie's last picture when the movie ended; `draw` is empty |
| 0x006db6e0 | `destroy` | stops the movie, leaves `screenWindow`, deletes the ports, panes and the Smack |
| 0x006db880, 0x006dbb10 | `mpCalcTonnages`, `calcTonnages` | the three rows' tonnages (one running total each, `ftol` after every add), then the bar |
| 0x006dbee0 | `drawTonnageBar` | the maximum and the current tonnage, the bar (`cur / max * 149`, at most 0x95 wide), the launch button's picture |
| 0x006dc270 | `handleEvent` | the hover tips, the clicks (the tabs, the operation and mission buttons, the launch), the keys, the two timers |
| 0x006dcef0 | `ShowGUIWindow` | shows or hides the panes |
| 0x006dcf30, 0x006dd290 | `setUpOperation`, `setUpMission` | the operation page (and its movie) and the mission page |
| 0x006dd3b0 | `StopSmackerMovies` | closes the movie and its window |
| 0x006dd410 | `setUpDeploy` | the deploy pane's blocks for the mechs and vehicles that are not on a slot |
| 0x006f0310 | the deleting destructor | `destroy` |

The launch button (`handleEvent`, a click on 0x205,0x14a to 0x270,0x15c with the button not yet pressed): with no tonnage, or over
the limit, or with a required pilot not assigned (the last two only when the tonnage limit applies), Betty says no (sample
0x1b). Otherwise the button's pressed picture is shown; in a single-player game the mechs and vehicles of both forces are
counted: under 0x33, the scenario starts; at 0x33 or more, a dialog says how many to sell back. In multiplayer the screen's
flag is set, the host is told the player is ready, and the chat says so (with the player's name).

Quirks kept:

- The cheat key (Ctrl and Alt held, `=` pressed: +1000 resource points) never works. The original compares the key's byte,
  zero-extended, with -0x45 (`0x006dc8ea`); the port writes the same comparison.
- The movie's window is given the movie's width and height as its right and bottom, not the corner.
- `calcTonnages` allocates its picture port and never frees it (the original's leak; the port does the same).
- The tonnage totals truncate after every add: 12.9 and 12.9 are 12 and 24, not 25.
- The ticker's text pane is one row wider than its buffer (L5); the test masks the heap's end marker it lands on.

Stand-ins (FIX (A), docs/fixes.md): `BriefingScreenHooks`: the routines the screen calls that belong to later stories (the
buttons' screens, the cheat codes, the exit, `Mission::StartScenario`, the session screen, the multiplayer messages).

Tests: `diff_logistics_briefscreen` (`tests/differential/test_logistics_briefscreen.py`) runs the original's own
`BriefingScreen::init` and functions beside the port's on random forces and slots, single-player and multiplayer, comparing
the calls to the stand-ins, the timers, the ticker's text, the state, the logistics heap and every pixel of the screen. The
movie itself is not played there (the Smacker player has its own tests); `gui_logistics_l12_guards` (ASan) runs the
wild inputs: a deployed mech and vehicle with no block, drop zones at 1e9 meters, a force over the limit, a missing movie.
`diff_logistics_brief` (L11) now runs the original's real `setUpDeploy`, `calcTonnages` and `drawTonnageBar` too.

While a block is grabbed, `diff_logistics_brief` sends every event to that block, as the game's `handleEvent`
(0x00610fb0) does (MC1-290). Before that, one event in ten during a drag went to another block. A release on a block
that wasn't the dragged one placed that block's unit in a second slot. Dragging it out of one slot and dropping it on
the other then made its own block delete itself, and `MechBriefBlock::handleEvent` read the freed block's +0x4bc
(0x006de7a5). The game can't reach that, because the grab sends everything to the dragged block. The panes' world puts
a freed block's old bytes back (`on_free`), so the original read stale pixels and crashed. The test had passed since
L11 only because no seed hit the sequence until MC1-262 added three draws to the bridge's `make_force`, which moved
seed 238's stream.

## L13: moving between the logistics screens (MC1-240)

Ported in `src/logistics/logscreen.cpp` (methods of the empty `Logistics` class, which work on `logFields`):

| Address | Function | What it does |
|---|---|---|
| 0x006f1a20 | `showLogScreen` | loads the palette of `logart\lsrupm05.tga` when asked, then shows or hides the current screen (its vtable slot 0xfc) |
| 0x006f1a80 | `setUpMainScreen` | hides the current screen, makes the main screen current (state 1); in multiplayer, ends the game: the multiplayer object is destroyed and deleted, the timers stopped, the lobby screen hidden; resets the chat window |
| 0x006f4390 | `setUpSessionScreen` | hides the current screen, shows the session screen (state 8) and activates it |
| 0x006f3c30 | `drawScreenButtons` | on the briefing, purchase or mech lab screen: the three tab pictures and the current tab's lit one |
| 0x006fce70 | `transition` | a quarter-second slide between two ports on a new layer of the current screen, by the performance counter, 427 pixels a quarter second |
| 0x006f3780 | `setUpPurchaseScreen` | the purchase screen (state 2): the lobby timer, the ticker, the buttons, the inventory set-ups, the network window, and the slide from the briefing or the mech lab |
| 0x006f43f0 | `setUpRepairScreen` | the same for the mech lab (state 4), with the first mech or vehicle selected when nothing is |
| 0x006f3dc0 | `setUpBriefingScreen` | the briefing (state 3): the slot covers, the mission text, the mech blocks, the chat window and the network window in multiplayer, the first block's box, the slide in |
| 0x006fc810 | `getCurrentMission` | the mission's `.fit`: the tonnage limit, the briefing text (drawn through SMUTI into the mission pane's port), the terrain's name, and each drop zone's slots, position and offsets |

`Logistics::init`'s own screens (`RepairScreen`, `PurchaseScreen`, `SessionScreen`) are not ported yet: the switching treats the
purchase and mech lab screens as `LogInvScreen` (their two fields it reads) and calls the later stories' routines through
`LogScreenHooks` (the palette load, the inventory set-ups of L18, the two backgrounds of L22 and L25, `selectMech`,
`selectVehicle`, `destroyMultiplayer` of M2, `SessionScreen::activate` of M3, and the performance counter and frequency).

Retired by this story: `BriefingScreenHooks`' four screen hooks (`drawScreenButtons`, `setUpPurchaseScreen`,
`setUpRepairScreen`, `setUpMainScreen`) default to the ported functions, and `MissionHooks`' `logScreenShowing`,
`logOnMainScreen`, `hideLogScreen`, `logToMainScreen`, `logMission` and `logNetworkMission` are gone (the mission reads
`logFields`). `MissionHooks::getCurrentMission`, `showLogScreen` and `setUpBriefingScreen` are test seams that default to the
ported functions: only the mission tests replace them, as they keep their stand-ins for the whole Logistics. `processCheatCode`
and `checkExit` stay hooks (L10 and M1).

Tests: `diff_logistics_switch` (`tests/differential/test_logistics_switch.py`) runs the original's real `showLogScreen`,
`setUpMainScreen`, `setUpPurchaseScreen`, `setUpRepairScreen`, `setUpBriefingScreen`, `setUpSessionScreen`,
`drawScreenButtons`, `transition` and `getCurrentMission` beside the port's, on L12's world with the screens added: random
current screens, screen states, timer flags and slide steps, single-player and multiplayer (the host and the other team), drop
zones from none to six with any number of slots, missions that do not open, and every pixel of the screens and the two slide
ports, each slide frame's hash, the calls to the later stories' routines, the timers, the sounds and the heap. The chat window
is a plain screen there (its resize and reset belong to L5's test). `gui_logistics_l13_guards` (ASan) runs the wild inputs
(seven drop zones, a home team of none, nine slots, no files, a transition onto a port of another size).
`diff_mission`, `diff_mission_flow` and `diff_mission_run` reach the changed mission reads and were run again.

## L18: the mech lab's inventory screen and its panes (MC1-247)

Ported in `src/logistics/logscrn.cpp` (methods of `LogInvScreen`, the purchase and mech lab screens' class):

| Address | Function | What it does |
|---|---|---|
| 0x00708e40 | `createVehiclePane` | the mech lab's list of repair blocks (mechs, then vehicles) drawn onto one tall port, 0x70 a row |
| 0x00709040 | `createPurVehiclePane` | the purchase screen's four lists (mechs with their three variants' stock, vehicles, components, pilots not yet hired), each onto its own port |
| 0x00709660, 0x00709750, 0x00709840 | `createMechInvBlock`, `createVhclInvBlock`, `createPilotInvBlock` | the inventory port of mechs, vehicles or pilots (0x2b a row, at least 0x10d high) and each block's drawing |
| 0x00709950 | `drawBlankInvInfoBlock` | the empty info picture of the current (or given) inventory mode, put on the current screen at (2, 0x18a) |
| 0x00709a50 | `createCompInvBlock` | the component inventory port, after `reIndexInventory` |
| 0x00709b20, 0x00709f60, 0x0070a230, 0x0070a500 | `setUpMechInv`, `setUpPilotInv`, `setUpCompInv`, `setUpVhclInv` | the inventory mode (0 to 3), the two backdrops (`lsci?` and `lscdw?`), the lab's and the purchase screen's inventory panes emptied and refilled, their display port set |
| 0x00709de0, 0x0070a7c0, 0x0070a8f0, 0x0070aaa0 | `setUpMechPurchase`, `setUpVehiclePurchase`, `setUpPilotPurchase`, `setUpCompPurchase` | the purchase screen's list pane (only when it is the current screen) |
| 0x0070aa20 | `reIndexComponents` | the purchase components' rows, in their place order |
| 0x0070abc0 | `removePilot` | a hired pilot's row taken out of the pilot port, the rows below it moved up |

Kept as written: `setUpPilotInv` stops at the first assigned pilot; `createPurVehiclePane` leaks the pilot port when it
rebuilds and does not set a display port for vehicles; `removePilot` leaks its old port and renumbers by the 0x70 stride;
`reIndexComponents` runs the same pass twice; `createMechInvBlock` frees the old port before it makes the new one and the
other two do it after. The allocation order is the original's (the tests compare the heap).

The blocks' own drawing (`MechRepairBlock::drawBackground` and nine more) belongs to L16, L17, L19, L20, L24 and L24b: they
are called through `LogInvScreenHooks`. The blocks themselves are `LogPaneBlock` views of the real objects (`row` +0x4bc,
`index` +0x4c0, `state` +0x4c8), the purchase lists `PurMechList`, `PurVehicleList` and `PurPilotList` views of theirs.

Retired by this story: `LogScreenHooks::setUpInventory` and `setUpPurchase` default to the ported set-ups (`logSetUpInventory`
and `logSetUpPurchase`: the mode picks the function); `LogInvScreen`'s purchase and lab fields are named.

Tests: `diff_logistics_invscreen` (`tests/differential/test_logistics_invscreen.py`) runs the original's 17 functions beside
the port's on a world of both screens, their panes, mech, vehicle, pilot and component lists (random sizes and indexes),
the purchase lists, and the four info pictures, with the ten drawing routines stood in for on both sides (each call logged with
its block and arguments): the log, each pane's port and children, each block's place and depth and numbers, every port's
pixels, both screens' pixels and the heap, after each of a random run of calls. `gui_logistics_l18_guards` (ASan) runs lists
with blocks missing, no lists and no pictures. `diff_logistics_switch` and `gui_logistics_l13_guards` reach the changed
seams and were run again.
## L17: the mech lab's vehicle and component blocks (MC1-249)

The other two blocks of the lab's inventory pane are ported in `src/logistics/invblock.cpp`: `VehicleInventoryBlock` (vtable
`0x00783650`, 0x4d4 bytes) and `CompInventoryBlock` (vtable `0x00780e0c`, 0x508 bytes), with `VehicleSellCallback`
(`0x006d45c0`) and `CompSellCallback` (`0x006d4550`). 11 functions: both blocks' `init`, `destroy`, `handleEvent`,
`drawBackground`, the vehicle block's empty `draw` and the two callbacks (the component block's `drawBackground` `0x006da2c0`
is the twelfth, called by the pane builders).

The vehicle block shows the vehicle's name, its tonnage with a weight class word (under 40, 60 and 80 tons: strings `0x4f`..`0x52`), a
speed class from the vehicle's `armorTonnage` figure (at most 2, 7, 12 and 17: strings `100`, `0x4f`, `0x65`, `0x51`, `0x66`)
and the five-location body diagram (`drawVehicleBodyLoc`). A drag works as the mech block's (L16) with its own globals and
the vehicle's sell: the price is the vehicle's cost, halved outside multiplayer and the solo campaign; a required vehicle is not
sold. Dropped on the lab's list pane a vehicle goes to the pane (the lab must hold fewer than 16 mechs and vehicles together,
else the message `0x285`), raises the second figure of every deployed slot (`deployedMech[i][1]`, where the mechs raise the
first) and goes to the repair screen's list (`addVehicleToList`, `selectVehicle`, L22).

The component block shows the component's name, its icon (`lscicc%02d.tga` by the item's table index), a tonnage figure (both
parts of a two-part weapon, forms 8 and 9, count) and three more figures (range class, damage, recycle time for the weapons;
a length for the others), on a picture that is green, blue or red by the weapon's `+0x74` figure (under 76, under 151, more) with
five lines in the corner for a Clan part. In the lab a block is dimmed (`darken` with the fade table) when no mech is selected, the
mech has no free tonnage for it, the mech already carries a part of the same form (forms 2, 0x10 and 0x11 allow one), or the part
is one of the restricted ones (`restrictedComps`: 15, 37, 38, 42, 43; not for the mechs with name index 5, 0xe or 0x10). A
dimmed block cannot be picked up. Dropped on the selected mech in the lab, the part is added to the mech's inventory (one
copy; two for forms 8 and 9, the partner's id is at `+0x65` of the table entry) and the mech's weights and battle value are
updated; too heavy, the message `99` is shown. Dropped on the purchase screen's pane it asks to sell; the callback takes the
sold count off the item and gives the price times that count back (`ResourcePoints`). With the count at zero the pane is
rebuilt without the block (its position becomes -1: `Logistics::reIndexInventory`).

Retired by this story: `InventoryList::addItem` and `MechSellCallback` make a real `CompInventoryBlock` (the old
`initInventoryBlock` hook stays as a test seam), `addVehicle` makes the real `VehicleInventoryBlock` and deleting the vehicle frees
it, and the two pane builders' drawing hooks default to the ported `drawBackground` functions. The repair screen's
`addVehicleToList` and `selectVehicle` (L22) and the repair block's `undeployMech` and `setInventory` (L20) are hooks.

Tests: `diff_logistics_invblock2` (`tests/differential/test_logistics_invblock2.py`) builds on L16's world: mechs with weights,
deployed flags, name indexes and the lab's pane, vehicles in both lists with repair blocks and real blocks, a master table of 256
components, the player's items (counts, icons, positions) with real blocks and the description file. It then sends the blocks
random events (presses, moves, releases, keys, over the blocks, both panes, a mech's row and elsewhere; on the purchase screen and the
lab), scripted drops (a vehicle on the list pane with the lab's count at 15 and 16, a component on the selected mech with the
free tonnage equal to, just under and over its weight), the two callbacks (sold or not) and redraws of every block, comparing the
dialogs' calls, the drag globals, the deployed slots, the vehicles', mechs' (weights, battle value, carried components) and
items' fields, the blocks' texts, the ticker, every port's pixels, both screens' pixels and the heap. `gui_logistics_l17_guards`
(ASan) makes the blocks with no purchase screen and with one that has no port, for each form, and draws a dropped one.

## L19: the mech repair block's drawing and set-up (MC1-250)

`MechRepairBlock` (vtable `0x007827dc`, 0x584 bytes; `src/logistics/mrblock.cpp`) is the block the repair screen and the lab
show for each mech (0x19a by 0x70). Ported here: `init` `0x00715f20`, `drawBackground` `0x007191b0`, `drawButtons` `0x00719630`,
`drawDamageDiagram` `0x00719a50`, `drawBR` `0x00719db0`, `drawSlider` `0x0071a390` with its three one-line callers
(`drawArmorSlider` `0x0071a370`, `drawInternalSlider` `0x0071a840`, `drawEngineSlider` `0x0071a860`), `drawInventory`
`0x0071a8b0` and `RefitItemCallback` `0x00715d80`.

The block's layout: the lObject's own fields to `+0x4b8`, then `row` (`+0x4bc`), the mech, the inventory pane (a `ScrollPane`
0x62 by 0x58 made in `init` and added as the only child), the mech's name index, eleven numbers cleared in `init` (`+0x4cc`),
`+0x4f8` (-1), the small bar picture `lsrupm05.tga` (`+0x4fc`), `refit` and `hurt` (`+0x500`, `+0x504`), the three sliders' pairs
(`+0x508`/`+0x53c`, `+0x540`/`+0x574`, `+0x578`/`+0x57c`: set by the slider set-ups of L20, copied into their "current" twin at the
end of `init`), the structure and armor figures with their scales (`+0x50c`, `+0x544`: 61 over the sum of the maximums) and the
engine's stat chain (`+0x580`: the first item whose table form is 4).

`drawBackground` draws the block's backdrop (the shared one from the logistics' port `+0x10e8` in the lab, `lsbbkm00.tga` on a
port of its own), the mech's picture (`lscflma`, `lscflmw` or `lscflmj` by name variant), the weight class picture, the weight
text, a frame when it is the selected mech, then the pilot's figures (L20 hooks) and the rest. With no port it draws on the lab
pane's display port at the block's row and ends with the inventory list (`setInventory`, L20, and `drawInventory`), dimmed when it
is not the selected mech. Every part draws in two ways: a null port means "the lab pane at my row", a given port means a block of
its own (row 0, a few pixels' different x). The damage diagram shades each of the eight armor and eight structure locations by the
share left (over 75, 50, 25, anything, none) through five lookaside tables per layer. The battle value bar is the rating over
18010 times 80 pixels with the pilot's modifier added (green, up) or taken off (down). `RefitItemCallback` takes the mech's hurt
weapons and ammunition off it and gives back their weight (the partner of a two-part weapon too), then redraws.

Quirk kept: the callback moves on to the next item before it removes a part when that is the item's last copy, then walks the
next item's chain without looking at its form again.

Retired by this story (all stay as test seams that default to the real code): `LogInvScreenHooks::mechRepairDraw`,
`BriefingBoxHooks::mechDrawBackground`, `InvBlockHooks::drawBR`, `LogMechHooks::newRepairBlock` (a mech added to a list now gets a real
block). Hooks for L20: `setEngineSlider` `0x0071b0a0`, `setArmorSlider` `0x0071b1e0` and `setInternalSlider` `0x0071b170`
(`MechRepairHooks`; the pilot's figures and `setInventory` keep their own hooks).

Tests: `diff_logistics_repair` (`tests/differential/test_logistics_repair.py`) builds on L17's world, gives every mech a real block
made by the original's `init` (random armor and structure, name variants, pilots, battle value and modifier, inventories with hurt
parts, the master table, shape and lookaside tables, backdrops, pictures), then draws every function (whole blocks at a row or on a
port, each part on the pane or a port, the selected mech or not) and runs the callback, changing the figures between calls. After
each call it compares the calls to later stories, every block's numbers, the mechs' weights, battle value and inventories, the
pane's and ports' pixels, both screens' pixels and the heap. `gui_logistics_l19_guards` (ASan): a mech with no engine
item or no items, a slider number outside 0 to 2.

## L20: the mech repair block's bars, pilot and weapon lists, repairs and item drag icon (MC1-251)

Ported in `src/logistics/mrblock.cpp`: `destroy` `0x00716180` (the destructor `0x006ed390` calls it), `undeployMech` `0x007162a0`,
`draw` `0x0071a880`, `setBar` `0x0071ad30`, the three slider set-ups `setEngineSlider` `0x0071b0a0`, `setInternalSlider` `0x0071b170`
and `setArmorSlider` `0x0071b1e0`, `clearPilot` `0x0071b300`, `setPilotStats` `0x0071b3e0`, `setPilotHealth` `0x0071b940`,
`setMechStats` `0x0071baa0` (empty), `setWeaponLists` `0x0071bab0`, `sortWeaponList` `0x0071bf50`, `getInvItem` `0x0071c090`,
`repairArmor` `0x0071c0f0`, `repairInternal` `0x0071c510`, `setInventory` `0x0071c8b0`, `getItemFromScrollPane` `0x0071ed40`,
`setUpItemDragIcon` `0x0071ee40` and `DebugFunction1` `0x0071f3e0`.

The weapon lists (`+0x4cc` to `+0x4f4`): four lists of item numbers (small weapons under range 76, medium under 151, long, and
the other items of forms 2, 0x10 and 0x11) and one list of hit marks, one entry for each copy of an item (the item's count). A
weapon of form 7, 8 or 9 goes by the third range figure of its table entry. `sortWeaponList` puts a list in order by table
damage, weakest first (a selection sort that swaps the hit marks along); `getInvItem` finds the item behind a list entry and which copy of it
the entry is (the number of equal entries just before it), giving back the copy's order number; `getItemFromScrollPane` turns a
line of the inventory pane into a list and an entry (the bands' title lines give nothing). `setInventory` draws the four bands
(titles, a tinted bar each) and a line for every copy ("%c %s": a class mark, then the name; blue text for sound parts, grey for
hurt ones) on a picture the height of the lines, makes it the pane's picture, and draws the weight bar (the weapons' tons over the
free tons, 53 pixels) either on the lab pane's picture at the block's row or, when given a pane (the briefing's), on the briefing
screen's port. In a network game it draws nothing for a mech that is neither in the second list nor the box the briefing shows.

The sliders: `setEngineSlider(-1)` reads the engine's mark (0 to 3) and sets the slider's position (0x127, 0x113, 0xff, 0xeb); the
armor and internal-structure ones are 0xea minus 61 times the share left (current over the maximum, truncated through `_ftol`).
`setPilotStats` copies the pilot's picture, the figure bars and the call sign and rank; `setPilotHealth` draws one three-pixel
tick for each point of health. A mech's pilot is either a warrior it carries or an index into the second list of warriors (field
`+0x84`). `repairArmor` and `repairInternal` give back points one at a time to the part with the least share left (ties go to the
earlier part; the head, the arms and legs carry weights of 0.2, 0.4 and 0.3 against the share), or all of them for a negative
number. `undeployMech` sends the remove message in a network game, takes the mech's object off its parent, hides it and clears
the deployed slot that holds the mech. `setUpItemDragIcon` makes the 32 by 32 icon the lab drags (the item's picture with a red
frame, darkened for a hurt part), takes the part (and the partner of a two-part weapon) off the mech and its weight with it, shows
the part's description at the foot of the lab and redraws the block.

Retired by this story (all stay as test seams that default to the real code): `MechRepairHooks::setEngineSlider`,
`setArmorSlider`, `setInternalSlider`, `BriefingBoxHooks::setInventory`, `InvBlockHooks::undeployMech` and `setInventory`,
`LogisticsHooks::setPilotStats`, `setPilotHealth` and `clearPilot`.

Tests: `diff_logistics_repair2` (`tests/differential/test_logistics_repair2.py`) builds on L19's world: pilots with skills, mechs
carrying a warrior, an index into the second list or neither, the briefing screen with its box, spies for a mech's object, and a
stat on every copy of every item. It then calls the routines in random order on random blocks (the sliders, the pilot, the lists
made again, shuffled and sorted, read by line and by index, repairs of random points, the inventory drawn on the lab pane or the
briefing screen with the network game on or off, the mech undeployed, the item picked up for the drag icon) and compares the logs,
the lists, the parts, the deployed slots and every pane's, port's and screen's pixels and the heap. `gui_logistics_l20_guards`
(ASan): no engine item, no warrior for the pilot, parts at zero, a long item name, lines past the lists, points far past a part.
Three rounds fill the original's logistics heap.

## L21: the mech repair block's clicks and drags (MC1-252)

Ported in `src/logistics/mrblock.cpp`: `MechRepairBlock::handleEvent` `0x00716350` (vtable `0x007827dc`, 11,816 bytes), in the
original's order. The drag state is the struct `mechRepairDrag` (`0x0080868c` to `0x008086c0`, the item index at `0x0079fff8`: the
vehicle block's globals from `0x008086c4` are MC1-253's `repairBlockDrag`, a separate struct), with the last x of a slider drag in
`objectDrag.lastX`. Nothing from L19 or L20 uses these; `RefitItemCallback` reads `globalMechPurchaseBlock` (`0x00808694`) only.

Events by type: 1 left down, 3 right down, 4 left up, 6 right up, 7 moved, 8 and 9 keys (a key with nothing held is handed to the
block's parent). While the purchase screen is the current one the block does nothing.

- **Hover** (nothing held, key 0): eleven rectangles pick a line of the ticker (strings `0x35` to `0x40`: the pilot's picture
  two ways, the weapon bands, the sliders, the refit and repair buttons, the stats). Outside them the ticker is cleared.
- **Moved** (and the end of every release): over the lab's inventory list the item under the pointer is shown in the info block
  (picture, name, description, the numbers of a part; a part with no block makes one); a pilot's picture shows the pilot's;
  otherwise the info block is blanked. A slider being dragged follows the pointer: the pointer's step in x turns into points
  (`ResourcePoints` is charged by the cost of a point of armor, structure or engine), the three repairs run, the damage diagram,
  the bar and the battle value are drawn again and `objectDrag.lastX` keeps the pointer.
- **Press**: on a mech that is not the selected one it only selects it (`RepairScreen::selectMech`). On the selected one: the
  inventory list's scroll bar is handed on and the list redrawn; an item in the list is picked up (`setUpItemDragIcon`);
  the pilot's picture picks up the pilot (the pilot speaks, a 32 by 32 icon with the picture); the rest of the block's left
  part picks up the mech (an icon drawn from its eight locations); the three sliders start a drag; the refit and repair-all
  buttons act (below).
- **Release** (left or right up, with the pointer over the lab's pane or anywhere): a held pilot given back leaves the mech
  (`Logistics::shiftPilots`, `setPilot`, `reorderWarriors`, the pilot lists redrawn, the pilot speaks); a held mech dropped
  off the block undeploys, is taken from the lab (`RepairScreen::removeMechFromList`) and its pilot freed; a held part is
  put into the selected mech's list (`createStat`, `addItem`, the weight and battle value added, the block drawn again) or back
  in the shop's list (its count up by one, the shop's inventory block drawn again); a slider being dragged is let go.
- **Refit** (the refit line of the buttons, selected mech only): each hurt weapon or ammunition part is taken from the shop's
  list if the shop has a copy (its count goes down, the part's marks cleared); a part the shop has none of is named in a
  dialog ("%s", then ",%s" for the next); a refit with any such part is not confirmed.

Hooks: the dialogs the refit and repair-all open (`RefitDialog::setText`, `setTwoButton`, the ok and cancel buttons, `activate`)
and the reusable dialog's are `MechRepairHooks::dialog`, and `RepairScreen::removeMechFromList` is `MechRepairHooks::removeMechFromList`. Both are test seams:
unset they run the real functions. `RepairScreen::selectMech` is `LogScreenHooks::selectMech`.

Tests: `diff_logistics_repair3` (`tests/differential/test_logistics_repair3.py`) extends L20's world: ports for the refit pictures,
mech pictures for every name, a shop with a list item (count 0 to 5) for every part a mech carries, every two-part weapon's partner
in its mech's list, a fake refit dialog, a pilot for every mech. It sends random gestures to random blocks (mech selected
or not, presses on every part of the block, drags by random paths, releases anywhere, moves, keys) and after each event compares
the calls the original makes into the dialogs and screens (as logged), the drag state, `ResourcePoints`, every mech's weights, battle
value, pilot and parts, the blocks' lists, every pane's, port's and screen's pixels, the ticker and, every round, the heap.
A round ends when the original reads a null pointer (a pilot with no warrior behind it after a drop): `gui_logistics_l21_guards`
(ASan) runs the guards the port has there.

## L14: loading a campaign (MC1-241)

Ported in `src/logistics/logcampaign.cpp`:

| Address | Function | What it does |
|---|---|---|
| 0x006f4de0 | `loadCampaign` | opens the save's `.pkk`; the mission file, the purchase file, the resource points, the warriors, mechs, vehicles and components (named in the file or in the packets after it), the previous mission's results, the purchase set-up, the screens |
| 0x006f1bc0 | `setUpCampaignPurchasing` | opens the purchase file (`<missionPath><file>.fit`): the armor, internal, engine and clan costs and the rest of the prices, then the purchasable lists through `setUpPurchasing`; returns a heap string (the purchase file's name) the caller frees |
| 0x006f28a0 | `setUpPurchasing` | makes the purchase mech, vehicle and pilot lists and the purchase components from the packet file's last packet |
| 0x006f31c0 | `setUpOldPurchasing` | reads the mission before's purchase file (`Header`: `NumMechs`, `NumVehicles`, `NumComponants`, `NumWarriors`) and applies it to the purchase lists, when the pilots are not kept |
| 0x006f48c0 | `loadQuickStart` | the quick start's force, from the multiplayer file's `MPQuickStart` block |

Retired: `MissionHooks::loadCampaign` (now a test seam defaulting to the ported function). The six `LogInvScreen` panes the
loading builds (`createPurVehiclePane`, `createVehiclePane`, `createMechInvBlock`, `createPilotInvBlock`, `createCompInvBlock`,
`createVhclInvBlock`, L18) are `CampaignHooks` that default to the ported methods; the campaign test replaces them with logging
stand-ins on both sides. Not ported yet, as `CampaignHooks` (`docs/fixes.md`): the purchase lists' routines (L23, L24, L24b),
`setUpMPPurchasing` (M2), `saveCampaign` (L10).

Tests: `diff_logistics_campaign` runs the original's `loadCampaign` beside the port's on random campaign files (single
player: warriors, mechs, vehicles and components named or packed, assigned ones, results of the mission before, from the
start or not, pilots kept or not, both planets) and compares the logs of every hook call, the lists, the inventories, the
globals, the logistics heap and the screens. It also runs `loadQuickStart` on random quick-start files (both teams, slots on or
off, mechs and vehicles, with and without the tonnage limit, the repair blocks' indexes); the new mechs' pixels are not compared
there (their conditions are heap leftovers in the original). The multiplayer branch of `loadCampaign` is not in the differential
test (the session screen and network objects are not in its world); `gui_logistics_l14_guards` runs it under ASan with a home
team of no players and a missing file.

**Slow on long descriptions (MC1-436).** `File::readLine` (0x006460e0) takes a line longer than the 0xfe buffer
`FitIniFile::findNextBlockStart` (0x006490f0) gives it in 254-byte pieces, and each description seek in `loadCampaign` and
`loadQuickStart` (0x006f48c0) scans the file from its top, so a 1020 to 1100 character `DescString` costs the original
more than 50 million instructions. The port does the same work; the differential test gives those two calls a 4 billion
instruction budget (`LOAD_COUNT` in `test_logistics_campaign.py`).

## L16: the mech lab's inventory blocks (MC1-248)

The three block classes the lab's inventory pane holds are ported in `src/logistics/invblock.cpp`: `InventoryBlock` (the
shared base: `init`, `destroy`, `drawBackground`, `drawDisabled` (empty in the exe), `enableBlock`), `MechInventoryBlock`
(vtable `0x007826a8`, 0x4cc bytes) and `PilotInventoryBlock` (vtable `0x00782440`, 0x4d8 bytes), with the two sell callbacks
the purchase dialog calls (`MechSellCallback` `0x006d4150`, `PilotSellCallback` `0x006d4440`).

How a drag works (both blocks): a left press on a block copies its picture to a 0x20 by 0x20 `DragIcon` (a red cross is drawn
over it), takes the mouse (`aSystem::grab`), marks the mech or pilot assigned and rebuilds the pane without it. The icon follows
the mouse; a release over the pane puts the thing back, a release over the purchase pane's sell area asks the player to
confirm. A right press starts a sale in one go (the "selling" flag). The mouse position and the two flags live in nine globals
(mech `0x00808060..0x0080806c`, pilot `0x00808070..0x00808080`), kept together in `invBlockDrag`.

Sales: `MechSellCallback` with a yes gives the mech's parts back to the player's inventory (a component whose form is 2, 7, 8,
9, 0x10, 0x11 or 0x12 and which is whole, adding a `CompInventoryBlock` when the player had none), removes the mech and takes
the price from `ResourcePoints`; with a no it puts the mech back. `PilotSellCallback` speaks the pilot's line, marks the pilot
sold and removes the warrior.

The pilot's health marks are single pixels (colors `0xcf` and `0xee`) at rows `0x192` and `0x193` of the info picture, three
apart.

Retired by this story: the mech and pilot block constructors and destructors are no longer hooks: `LogMechList::addMech` and
`LogWarriorList::addWarrior` make the real blocks and the lists' delete frees them (the hooks stay as test seams). The
`LogInvScreenHooks` entries for the two blocks' `drawBackground` also default to the ported functions. The vehicle,
repair, purchase and component blocks' drawing is L17, L19, L20, L24 and L24b.

Tests: `diff_logistics_invblock` (`tests/differential/test_logistics_invblock.py`) builds both screens and panes, mechs
with a repair block and a real `MechInventoryBlock`, pilots with a real `PilotInventoryBlock`, then runs random mouse and key
events (presses, moves, releases, drags, drops, keys), sell callbacks (yes and no, with the dialogs' calls logged) and
select/draw calls against the original, comparing the globals, each pane's children, every block's fields, the
ticker text, both screens' pixels, the sounds and speeches played and the heap. `gui_logistics_l16_guards` (ASan) makes
and drops both blocks with no purchase screen and with one that has no port.

## L15: tearing the logistics down (MC1-242)

Ported in `src/logistics/logdestroy.cpp`:

| Address | Function | What it does |
|---|---|---|
| 0x006f0d90 | `Logistics::destroy` | deletes what the logistics holds, in the original's order: the network window, the ticker, the chat window; the multiplayer's state (when `requiredAssigned` is set); the campaign's briefing text and the movie's name; the 32 ports from `+0x10e8` to `+0x1180`; the four shape tables (24, 24, 35 and 35 heap blocks); the lobby screen (taken off the screen window first), the dialogs; the mission's name; the vehicle, mech, warrior, inventory and purchase lists; the table of master IDs; the inventory ports; the screens (the demo keeps seven of them); the heap itself and `EmptyFile` |

The second vehicle and mech lists (`+0x1d0`, `+0x1cc`) are deleted only without a multiplayer game, and seven screens (`+0x4d0`,
`+0x4c8`, `+0x4c4`, `+0x4bc`, `+0x4c0`, `+0x4b8`, `+0x4dc`) only when `InDemo` is 0; what is kept keeps its pointer.
The fields no other function reads yet are named by their offsets (`LogisticsFields`: seventeen ports, three screens, two
dialogs, two shape tables). `aSystem::stop` now starts with `destroyAllFITFiles(saveTempPath)` as the original's does
(0x00613b7e); no test reaches `aSystem::stop`.

Retired: `MissionHooks::deleteLogistics` now defaults to `destroy` (a test seam as `loadCampaign`'s is). The original's
`Mission::destroy` (0x0072adc9) and `StartScenario` (0x0072b804) go on to Del the object's linked lists and free the object: those
belong to the object's constructor and destructor (MC1-211), which the port does not have yet, so the default leaves them to it.

Tests: `diff_logistics_destroy` fills every field on both sides (the loaded campaign's, then ports, shape blocks, screens, dialogs,
a lobby screen and a table of IDs at random), sets the multiplayer, demo and required switches at random, runs the original's
`destroy` beside the port's and compares which fields hold something afterwards, the calls to the later stories' routines, and
the logistics heap block by block. Each round runs in a process of its own. `gui_logistics_l15_guards` (ASan) runs the real
destroy over real objects with the heap deleted for real, with the multiplayer and demo switches kept, and over empty fields.

## L27: preparing the next mission, first half (MC1-243)

Ported in `src/logistics/logscenario.cpp`: `Logistics::prepareScenario` (0x006f6b60) from its entry to the teams' groups, as
seven functions that share a `ScenarioPrep` (`logscenario.h`: the open files, the counts and the original's scratch locals). The
second half (L28) continues from the same object.

| Section | Original address | What it does |
|---|---|---|
| A `prepareScenarioBegin` | 0x006f6b60 | remembers the mission number; returns early for a multiplayer game (`prepareMultiplayerScenario` stays a hook); opens the master mission file and reads the operation and mission numbers; solo games log the campaign-saved message and call `saveCampaign` |
| B `prepareScenarioForces` | 0x006f6d18 | the twelve deployed slots: each mech or vehicle (and its pilot) written as `mechNNNN`, `warrNNNN` files |
| C1 `prepareScenarioFiles` | 0x006f6e4b | opens the logistics scenario file to read and creates the bridge file |
| C2 `prepareScenarioBlocks` | 0x006f6f31 | copies the blocks the scenario takes as they are (ContactManager to Script, libraries, smoke, artillery, optional keys) |
| D `prepareScenarioParts` | 0x006f8632 | the pilots' map, the warriors and the parts, renumbered for the written file |
| E `prepareScenarioObjectives` | 0x006f8f30 | elemental carriers, the objectives |
| F `prepareScenarioTeams` | 0x006f94f6 | the teams, the allied team and each commander's groups, with their mates renumbered through the part table |

Tests: `diff_logistics_scenario` runs the original from the entry through each section's stop beside the port's section, on random
scenario files (every block and key, optional ones left out, one block or key taken out in every fourth round) and compares the
files written so far, the reports and the `saveCampaign` texts after each stop, and the locals the next section needs; every fifth
round is a multiplayer game. Each chunk of ten rounds runs in a process of its own. `gui_logistics_l27_guards` (ASan) runs the
sections over a scenario with no warriors, 300 parts, a pilot number past the map and mates past the part table.

The pilots' map (section D): byte n is the pilot part n has, and byte numWarriors + n is the number that pilot gets in the written file. The part table starts at -1.

## L28: preparing the next mission, second half (MC1-244)

Ported in `src/logistics/logscenario.cpp`, from 0x006f9858 to the return, as eight more functions on the same `ScenarioPrep`
(the scratch locals the sections share are named by their frame offsets in `logscenario.h`), and `Logistics::prepareScenario`
(0x006f6b60) itself, which runs the fifteen in order.

| Section | Original address | What it does |
|---|---|---|
| G `prepareScenarioInactive` | 0x006f9858 | reads the Parts again: a part of team 0 that is not active (or is capturable) is an inactive part; a mech (its profile has no "v") is added to the mech list with its position and its pilot's profile to the warrior list, a vehicle to the vehicle list; at most four |
| H `prepareScenarioLance` | 0x006f9d3e | numbers the new mechs' pilots, finds the open lance (the third, when it holds no one), and puts the new mechs and vehicles into its slots |
| I `prepareScenarioWarriors` | 0x006f9e6e | writes a Warrior block for each deployed mech's pilot and each vehicle's crew (the crew's brain from its profile file) |
| J `prepareScenarioPartsOut` | 0x006fa1ca | writes a Part block for each deployed slot, gives the mech or vehicle its number in the written file (`LogMech`/`LogVehicle` `partNumber`, +0x3c), and the open lance's positions from the file read, the others' from the drop zones |
| K `prepareScenarioHeads` | 0x006fa899 | writes the Warriors block (capture chance, count, brain parameter file) and the Parts block's count; finds the first lance with someone in it |
| L `prepareScenarioGroups` | 0x006faa43 | a Commander0Group block of mates (part numbers) for each lance with someone in it |
| M `prepareScenarioTrains` | 0x006fabee | the Trains copied as they are |
| N `prepareScenarioEnd` | 0x006fad6c | closes both files, writes the logistics data (`logisticsStartingFitWriter`, `start<N+1>`) |

The multiplayer branch calls `campaignHooks.prepareMultiplayerScenario` (0x006fe6a0, M2; unset answers 0). Retired:
`MissionHooks::prepareScenario` now defaults to `Logistics::prepareScenario` (a test seam, as `loadCampaign`'s).

Tests: `diff_logistics_scenario` now stops the original after each of the fifteen sections and compares the files so far, the
reports, the saved-campaign texts, the section's locals, and (after G and H) the mech, vehicle and warrior lists node by node
(the fields the original leaves unset in the nodes it makes are zeroed, as the lists' tests do); inactive mechs, vehicles and
pilots are made from the world's profile files, vehicle crews from files written per round, and the drop zones' positions and
offsets are random. `gui_logistics_l28_guards` (ASan) runs H, J and L with no lance open for six inactive parts and deployed
slots the lists don't hold.

## L26: Logistics starts up (MC1-245)

Ported in `src/logistics/loginit.cpp`: `Logistics::init` (0x006edcc0, 9.8 KB) as fifteen sections that share an `InitPrep` (the
scratch locals, named by their frame offsets in `loginit.h`), and `MyGetUserName` (0x006edbf0).

| Section | Original address | What it does |
|---|---|---|
| A `initBegin` | 0x006edcc0 | the "empty" text, the fields reset, the window title, the logistics heap |
| B `initLists` | 0x006ede2a | the two transition ports, the deploy tables, the chat colors, the mech, warrior, vehicle and inventory lists |
| C `initArt` | 0x006ee125 | the four blank info pictures |
| D `initScreens` | 0x006ee281 | the splash screens, the chat window, the session, repair, briefing and purchase screens |
| E `initMainScreen` | 0x006ee58a | the current screen, then mainScreen.fit |
| F, G, H | 0x006ee611, 0x006ee86d, 0x006ee9bf | the LAN, modem and serial screens (the ready room's lists, text fields and handlers); skipped in the demo |
| I `initFileScreens` | 0x006eeb94 | loadScreen.fit, saveScreen.fit, prefScreen.fit (not in the demo), the session screen's init |
| J `initFiles` | 0x006eed69 | the temp folder name, comp.rsp (the id table and item values), objsort.rsp |
| K `initInventory` | 0x006eef3b | the inventory blocks' picture, the ticker, the purchase, two reusable and the refit dialogs, the inventory ports |
| L `initShapes` | 0x006ef3b8 | the 24 mech and 35 vehicle shapes (representations and icons) |
| M `initTables` | 0x006ef6ed | the ten 256-byte color tables |
| N `initPictures` | 0x006ef7d5 | the pictures of the screens' buttons |
| O `initGameSys` | 0x006f00cf | gamesys.fit (pilot skills, rank scale, multiplayer colors), then the screen to show: the main screen, or the lobby's ready room |

`initShapes` registers each complete shape file with VFX. `Logistics::destroy` forgets each table before freeing its buffer.
`gui_logistics_shape_registration` loads synthetic files, draws their pixels and checks the registry after destruction.

`initTables` fills the same tables the repair and purchase screens use. The first five at +0x6e8 translate internal
structure pixels (0xe8) and the next five at +0xbe8 translate armor pixels (0xe6). `gui_logistics_damage_diagram_colors`
draws mech and vehicle diagrams after initialization and checks the pixels at all five damage levels.

What stays a hook (`LogInitHooks`, docs/fixes.md): the repair, purchase and session screens (`RepairScreen::init`
0x00707410, `PurchaseScreen::init` 0x007064c0 and the session screen's constructor; their stories), the nine event routines of
the network, file and preference screens, and the registry and system user names. `MissionHooks::newLogistics`,
`logisticsInit` and `lobbyFailedDialog` now default to `new Logistics`, `Logistics::init` and `logLobbyFailedDialog` on the
Logistics' dialog (+0x18a8).

Tests: `diff_logistics_init` stops the original at the end of each section and compares the Logistics' fields, every object
and port it points at (class, event routine, back color, a screen's elements one by one, the ports' sizes and pixels), the
shapes, color tables, name tables, globals and the window title, then the logistics heap's memory at the end. Rounds vary the
demo switch, how the user's name is found and the lobby's ready room; every third round runs the whole function against
`Logistics::init`. The original's lToolButton, lChatInput and session screen act as lObject or lButton (their own inits are
unported), and the repair and purchase screens are blocks of the original's size. `gui_logistics_l26_guards` (ASan) checks
`MyGetUserName`'s three answers.

While heap-checking, `LogMechList` and `LogVehicleList` turned out to take 12 bytes from the heap (every caller pushes 0xc),
not 8; both now do (a correction of the port, not a fix).

## L25: the purchase screen (MC1-257)

Ported in `src/logistics/logpur.cpp` (`PurchaseScreen`, 0x4ec bytes, vtable 0x00782de0, made by `Logistics::init`; a `LogInvScreen`,
whose four pictures at +0x4dc to +0x4e8 are `infoPort`):

| Address | Function | What it does |
|---|---|---|
| 0x007064c0 | `PurchaseScreen::init` | the object, the background `lspbk00`, the chat window picture `lscdwm` copied to 0xc4,0x65, the inventory pane (0xb8 by 0x10d at 8,0x6b), the list pane (0x1aa by 0x1cc at 0xd3,0x11, background `lsrbk01`), the screen added to `screenWindow`, the four info pictures `lspbim00`, `lspbip00`, `lspbic00`, `lspbiv00` |
| 0x007068b0 | `destroy` | leaves `screenWindow`, deletes the info pictures, the four type pictures and the two panes |
| 0x00706a90 | `drawBackground` | loads `lspbk00` and copies it over the screen, as `VFX_pane_copy` (zero pixels too) |
| 0x00706b50 | `handleEvent` | the hover tips and pictures, the clicks (the repair, briefing and main screens, the four inventory modes), the keys, the timer |
| 0x007073d0 | `ShowGUIWindow` | shows or hides the two panes |
| 0x006f0390 | the deleting destructor | `destroy` |

`handleEvent` does nothing unless this is the current screen. Hovers (a key-less event that is not the timer) redraw the buttons
and the empty info block, then put the tip of the rectangle under the pointer in the ticker; the main, briefing and repair
buttons' lit pictures are stamped at 2,0x10, 2,0x22 and 2,0x46 (the main button's by the multiplayer flag). Clicks (type 1):
the repair button (2,0x46) and the briefing button (2,0x22) go to their screens, the main button leaves for the main screen (in
a multiplayer game `CheckExit` runs instead); the four rectangles at x 0xc2 switch the inventory to mechs, pilots, components
or vehicles (each calls the inventory set-up with -1, -1 and then the purchase set-up). The timer (type 0x13) toggles the
briefing button between its two pictures. Quirks kept:

- The cheat key (Ctrl and Alt held, `=`: +1000 resource points) never works, as in the briefing: the original compares the key's
  zero-extended byte with -0x45 (`0x00707308`).
- This screen does not set the cursor on a hover; the briefing screen does.
- The click rectangles have a right edge of 0xd1 while the hover ones end at 0xd0.
- The four inventory rectangles are tested one after another (they do not overlap, so at most one acts); only the vehicles'
  branch returns.

`FIX (A)` (docs/fixes.md): a hover over the inventory strip (7,0x6a to 0xb3,0x178) with an inventory mode outside 0 to 3 hands
the ticker a stack buffer the function never wrote; the port hands it an empty one. `purchaseScreenHooks` stands for the calls
into `LogInvScreen` (tested in L18), so the screen's test can log them.

Retired: `LogInitHooks::newPurchaseScreen` and `LogScreenHooks::drawPurchaseBackground` now default to the real functions (they
stay as test seams); `BriefingScreenHooks::setUpBriefingScreen` is new (it stands for `Logistics::setUpBriefingScreen`
0x006f3dc0, ported in L13, so the test can log it).

Tests: `diff_logistics_purchase` (`tests/differential/test_logistics_purchase.py`) runs the original's own `PurchaseScreen::init`
and functions beside the port's on the briefing screen's world, single-player and multiplayer, random hovers, clicks, keys,
timers and inventory modes, comparing the calls into the inventory screen and the other screens, the sounds, the ticker, the
flags, the two panes' place and size, the heap and every pixel; `gui_logistics_l25_guards` (ASan) runs the hover with an
inventory mode of -1, 4 and 99.

## L22: the repair screen and the vehicle repair blocks (MC1-253)

`RepairScreen` (`logrep.cpp`) derives from `LogInvScreen` (it shares +0x4bc to +0x4d0; its own `operator new` asks for 0x4d4).
`VehicleRepairBlock` (`mrblock.cpp`, 0x4e0 bytes, row at +0x4bc, vehicle at +0x4c0) is the vehicle's block in the lab list.

| Address | Function |
|---|---|
| 0x00707410 | `RepairScreen::init` (background `lsrbk00`, the inventory pane 0xb8 wide, the vehicle pane from `lsrbk01`) |
| 0x007075e0 | `destroy` |
| 0x00707650 / 0x00707710 | `selectMech` / `selectVehicle` (redraw the old and new blocks, then reset the inventory strip) |
| 0x007077d0 / 0x007079d0 | `addMechToList` / `addVehicleToList` (a taller display port, the old one copied in, blocks re-placed) |
| 0x00707cf0 / 0x00707fe0 | `removeMechFromList` / `removeVehicleFromList` |
| 0x007082d0, 0x007083a0, 0x00708c60, 0x00708ca0 | `drawBackground`, `handleEvent`, `ShowGUIWindow`, `display` (resource points, the clock) |
| 0x0071d4d0 to 0x0071e410 | `VehicleRepairBlock::init`, `destroy`, `handleEvent`, `drawDamageDiagram`, `drawBackground`, `setBar` |
| 0x0071e690, 0x0071e6a0, 0x0071e6b0 | `setPilotStats`, `setPilotHealth`, `clearPilot` (empty; never called; preserved) |

`setBar` mirrors the x87 compares: a NaN counts as "below" (`!(x >= 0.5)`, `!(x > 0.2)`); the bar's condition is the weapons' unhit
share times the armor factors (`cur/max * 0.6 + 0.4`, the fifth side 1.0 when its maximum is 0). The vehicle block's drag globals
(0x008086c4 to 0x008086d8) are only used by `VehicleRepairBlock::handleEvent`: `RepairBlockDrag` in `mrblock.h`.

`FIX (A)` (docs/fixes.md): `display` with a resource display state of 3 or more reaches the text draw with the buffer unwritten
(stack garbage); the port draws an empty string. `__strtime` goes through `RepairScreenHooks::strtime`.

Retired: `newRepairScreen`, `drawRepairBackground`, `selectMech`, `selectVehicle`, `addMechToList`, `addVehicleToList`,
`newRepairBlock` (vehicles) and the vehicle block's drawing in the briefing box and `createVehiclePane` now default to the real
functions (they stay as test seams). `PilotInventoryBlock::field4d4` became `vehicle` (`LogVehicle*`: a pointer does not fit the
original's 32-bit field).

Tests: `diff_logistics_repscreen` (the screen against the original: hovers, clicks, keys, timers, inventory modes, display, pixels,
heap) and `diff_logistics_replists` (vehicle blocks drawn whole, in parts and on ports with random armor and hits, the selection,
the four list functions, vehicle block events with drags and drops, pixels, state, heap).

## L23: the purchase mech list and block (MC1-254)

`PurMechList` (the purchase screen's mechs: nodes of three variants, the A, the J and the W), `PurMechData` (one variant's record, 0x148
bytes on the logistics heap) and `MechPurchaseBlock` (0x4e0 bytes, row at +0x4bc, state at +0x4c8: which variant shows) are in
`purchase.cpp`/`purchase.h`. Nodes of the list use the CRT `operator new`; the records, their inventories and descriptions use the
logistics heap.

| Address | Function |
|---|---|
| 0x0071faf0, 0x0071fb00, 0x0071fb10 | `PurMechList` constructor, `init`, `destroy` (frees each variant's inventory, description and record, the block, the node) |
| 0x0071fc10 | `addMech(node, name, slot)`: opens `<name>.fit` in four places (the game's data folder, the save folder, the temp folder, the bare name), reads the record |
| 0x007209e0 | `addMech(a, count, j, count, w, count)`: the node, the three records and the block; slot 1 takes the third name, slot 2 the second |
| 0x00720b40 | `modMech` (the stock counts of the A, W and J records, clamped at 0) |
| 0x00720c40, 0x00720c50, 0x00720c80 | `removeMech` (returns 0; never called; preserved), `getMechInfo`, `getMechCount` |
| 0x00720c90, 0x00720d00 | `MechPurchaseBlock::init`, `destroy` |
| 0x00720dd0 | `handleEvent`: hover tips (0x44, 0x45, 0x46, 0x37, 0x30), the tab clicks, starting a drag with a `DragIcon`, the drop (the buy dialog, or message 0x4d when the points are short), the drag's move |
| 0x00721810 | `drawBackground(row)`: the info picture, the mech's art and shape picture, the class strings, the weapons by range (long range under 76, under 151, beyond), the ammo line, the battle value gauge, the tabs and their pictures, stock and cost, the description |
| 0x00722d50, 0x00721800 | `setBar`, `draw` (empty) |
| 0x00726f90, 0x00727140 | `PurMechData::loadDescription`, `calcBR` |

`checkMaxUnits` (0x0071f3f0) and `MechPurchaseCallback` (0x0071f670) are L24b's (below): `PurchaseBlockHooks` keeps them as test
seams (unset: the real ones run). The buy and the sell dialogs share `invBlockDialog` (`invblock.h`), which both sides log in the tests.

`FIX (A)` (docs/fixes.md): the original's three weapon index arrays hold 49 entries (an item list over 49 weapons of one range
writes past them); the port's hold 256 and ignore the rest. `PurMechData` starts zeroed (the original's heap block keeps what it
had). `FullPathFileName::init` with no extension crashes the original (the fourth open try, the bare name); the port's FIX (bug)
tolerates it.

Retired: the L9 `LogBridgeHooks` `mechCount` and `mechInfo` and the L14 `CampaignHooks` mech list hooks (new, destroy, delete,
init, add, modify) now default to the real functions (they stay as test seams).

Tests: `diff_logistics_purmechs` (the list and the records against the original: both `addMech`s with the four open tries, `modMech`,
`getMechInfo`, the count, `calcBR`, `loadDescription`, destroy, the logistics heap) and `diff_logistics_purblock` (the block
drawn at random rows and states with random weapons, stock, battle value and descriptions, and mouse events: hovers, tab clicks,
drags, drops with the buy dialog, the sounds, the drag icon, the purchase pane's pixels, the state, the heap),
`gui_logistics_l23_guards` (300 weapons of one range under ASan).

## L24: the purchase vehicle list and block (MC1-255)

`PurVehicleList` (the purchase screen's vehicles: nodes sorted by tonnage), `PurVehicleData` (one vehicle's record, 0x3c bytes) and
`VehiclePurchaseBlock` (0x4d4 bytes, row at +0x4bc, picture at +0x4c8) are in `purchase.cpp`/`purchase.h`. A node is 0xc bytes on
the logistics heap (data, block, next); the record uses the CRT `operator new`; its name, description and inventory use the
logistics heap.

| Address | Function |
|---|---|
| 0x00722d60, 0x00722d70, 0x00722d80 | `PurVehicleList` constructor, `init`, `destroy` (frees each record's name, inventory and description, the block, the node) |
| 0x00722e60 | `modVehicle(name, delta)`: the stock of the named vehicle, clamped at 0; -1 when none matches |
| 0x00722f00 | `addVehicle(name, stock)`: opens `<name>.fit` (the game's profile folder, then the save's temp folder), reads the profile, makes the block, keeps the list sorted by tonnage |
| 0x007237a0, 0x007237b0, 0x007237e0 | `removeVehicle` (returns 0; never called; preserved), `getVehicleInfo`, `getVehicleCount` |
| 0x007237f0, 0x00723a10, 0x00723760 | `VehiclePurchaseBlock::init`, `destroy`, the deleting destructor |
| 0x00723aa0 | `handleEvent`: the drag's start (on the picture, off the tab rectangle), the drop (the buy dialog, or message 0x4d when the points are short), the move, the hover tip (0x30) |
| 0x00724270 | `drawBackground(row)`: the info picture, the vehicle's art and shape pictures, the class strings, the weapons by range (long range under 76, under 151, beyond), the equipment lines, stock and cost, the description |
| 0x00724bc0 | `setBar` (empty) |
| 0x007273d0 | `PurVehicle::calcVehicleCost` (the profile's points plus each item's resource points by its count) |
| 0x00727410 | `PurVehicleData::loadDescription` (reads the data's own description index, not its argument) |

`VehiclePurchaseCallback` (0x0071fa30) and `checkMaxUnits` (0x0071f3f0) are L24b's: `PurchaseBlockHooks` keeps them as test seams
(unset: the real ones run). `invBlockDialog` takes 6 as the purchase dialog's kind for a vehicle (0 for a mech) and `kVehiclePurchaseCallback`
as its callback.

`FIX (A)` (docs/fixes.md): the weapon index arrays (the original's hold 62, 50 and 49 entries, written unchecked) hold 256 in the port;
`PurVehicleData` starts zeroed; a profile with no General block (the original's binary format) reads 0xd0 bytes into a 0xc byte node
in the original, into a scratch buffer in the port, and stops at the file's end.

Retired: the L9 `LogBridgeHooks` `vehicleCount` and `vehicleInfo`, the L14 `CampaignHooks` vehicle list hooks (new, destroy, delete,
init, add, modify), and `LogInvScreenHooks` `vehiclePurchaseDraw` and `mechPurchaseDraw` (missed by L23) now default to the real
functions (they stay as test seams).

Tests: `diff_logistics_purvehicles` (the list and the records against the original: `addVehicle` with its open tries, `modVehicle`,
`getVehicleInfo`, the count, `calcVehicleCost`, `loadDescription`, destroy, the logistics heap), `diff_logistics_purvblock` (the block
drawn at random rows with random weapons, stock, cost and descriptions, and mouse events: hovers, drags, drops with the buy dialog, the
sounds, the drag icon, the vehicle pane's pixels, the state), `gui_logistics_l24_guards` (300 weapons of every range and a profile with
no General block, under ASan).

## L24b: buying components and pilots, the unit checks and the callbacks (MC1-256)

All in `purchase.cpp`/`purchase.h` (after L23's). The purchase dialogs and the screen's own functions are called through
`PurchaseBlockHooks::dialog` and `calls` (test seams; unset they run the real ones).

| Address | Function |
|---|---|
| 0x0071f3f0 | `checkMaxUnits`: more than 0x31 units in the four lists (mechs and vehicles, A and B) plays sample 0x33 and shows message 0x374; returns 1 |
| 0x0071f520 | `checkNumUnits`: from 0x28 units a warning (message 0x374 at exactly 0x32, else message 0x372 with the count and 0x32), the sample 0x33 after the text |
| 0x0071f670, 0x0071fa30 | `MechPurchaseCallback`, `VehiclePurchaseCallback`: add `count` units by name, reorder, rebuild the inventory block and mode, take `count` off the stock, redraw the block's row, charge `price * count`, `checkNumUnits` |
| 0x0071f760, 0x0071f8a0 | `PilotPurchaseCallback` (the warrior, the status, the pane, the speech), `CompPurchaseCallback` (the stat, the item, the points) |
| 0x00724bd0, 0x00725040, 0x00725050, 0x00725860 | `CompPurchaseBlock::init` (the four text lines), `destroy`, `handleEvent` (hover, press with the buy dialog or the too-poor message, drag, drop), `drawBackground` |
| 0x00725cd0, 0x00725d10, 0x00725d20, 0x00726510 | `PilotPurchaseBlock::init`, `destroy`, `handleEvent`, `drawBackground` |
| 0x00726960, 0x007269d0, 0x00726ea0, 0x00726f00, 0x00726f40, 0x00726f70 | `PurPilotList` `destroy`, `addPilot`, `removePilot`, `setPilotStatus`, `getPilotInfo`, `getVisiblePilotCount` |
| 0x007271a0, 0x00727250 | `PurPilotData::calcRank`, `loadDescription` |

`CompPurchaseBlock`'s four text lines (0x33 bytes each) are one `char texts[0xcc]` in the port (the original's members +0x4c4 to
+0x590 are 32-bit). For parts other than a weapon or ammunition the original passes a pointer's bits as the float of "%.1f m",
which prints 0.0; the port prints 0.0. A weapon's three lines come from its range (under 76, under 151, beyond), its damage (times
3 when its flags are 4) and its recycle time.

Retired: the L9 and L14 pilot hooks, L13's `setUpPurchase` hooks and the L24b hooks of `PurchaseBlockHooks` default to the real
functions (they stay as test seams).

Tests: `diff_logistics_purpilots` (the list), `diff_logistics_purblocks` (the pilot blocks and callback in the purchase screen:
presses, drags, drops, the buy and too-poor dialogs, redraws, pixels, state, heap), `diff_logistics_compblock` (the component
blocks and callback, the text lines, the thresholds on their edges), `diff_logistics_unitcb` (the unit checks and the two callbacks
with the lists on the limits), `gui_logistics_l24b_guards` (ASan).


## L10: the campaign is saved between missions (MC1-262)

`Logistics::saveCampaign` (0x006f4dc0) is a five-line thunk: it calls `MissionLogisticsBridge::logisticsSaveGame` (0x00714cf0, in `misslog.cpp`) on a bridge of its own. `loadCampaign` calls it after the old purchase lists are read (every mission-to-mission step, when `LastLogisticsMissionState` is below the mission number and the pilots are not kept) and `prepareScenarioBegin` calls it for a campaign (not a solo mission). Not ported here: the save and load screens, `processCheatCode` and the screens' callbacks (the rest of the planned L10).

The original reads the lists through the `Mission` object's +0x40 (the Logistics block); the port reads the same lists from `logFields`.

`logisticsSaveGame(name)` is `logisticsStartingFitWriter`'s twin, with its own sorting. It writes `<saveTempPath><name>.fit` (the planet; `General` with the purchase file by planet (`purchase` or `xpur`), the mission number at `*globalLogPtr` +0xc, `LastScenarioTime`, `LastLogisticsTime`; the resource points; then the force), `<savePath><name>.pur` (the purchase lists, as the starting writer's), and packs them with every profile into `<savePath><name>.sav` (packet 0 the FIT, then the profiles, the `.pur` last); the FIT, the `.pur` and the profiles are then deleted.

Where it differs from the starting writer: a pilot, mech or vehicle goes in the plain section when it is not assigned (list A) and in the `Ass` section when it is assigned (list B), whatever its deployed flag; the mech and vehicle profiles are written as required; a vehicle's number in `AssVehicles` is the count of vehicles plus its own index; every temporary profile is deleted (the starting writer leaves the tail ones). Everything else is as the starting writer: the list walk orders, the pilots' status lookup, the components block of 50 (0x32) entries, the `ComponantId` and `ComponantID` spellings, the failure returns (a file that does not open returns its error with the rest left as it is).

Tests: `diff_logistics_bridge` (now also the save: random forces and flags, a planet, the times and the mission number, every file under both folders compared byte for byte, and a folder that is not there) and `gui_logistics_l9_guards` (ASan: the save, the thunk, a folder that is not there).

## M2: Logistics in a network game (MC1-284)

`logistics/logmulti.cpp`: `Logistics::initializeMultiplayer` (0x006f05a0), `SetupSlotsForMultiplayer` (0x006f0b10), `destroyMultiplayer` (0x006f0b60), `setUpMPPurchasing` (0x006f2080) and `prepareMultiplayerScenario` (0x006fe6a0). They retire `prepareScenario`'s multiplayer hook and N9's `initializeMultiplayer` stand-in: `handleAppStart` (0x00604244) calls initializeMultiplayer, `loadCampaign` (0x006f68b7) setUpMPPurchasing, `prepareScenario` (0x006f6b8e) prepareMultiplayerScenario, and `Logistics::destroy`, `setUpMainScreen`, `setUpSessionScreen` and `handleLocalPlayerRemoved` destroyMultiplayer. Not ported here: the callers in M2b and M3 (`HandleDeployForceMessage` 0x006fdbeb, `StartMissionCallback` 0x0070c8c9, `DoExit` 0x007062ad); the session screen's `fillDPIDArray` (0x0070fac0) and its two techbase bytes are stood in for (`LogMultiHooks`, M3).

The Logistics fields they use (`logFields`):

| Offset | Field | What |
| --- | --- | --- |
| +0x10 | `purchaseFile` | `ispur` or `clanpur`, by the session screen's techbase byte for the local team (+0x504 team 0, +0x505 otherwise; 1 the Inner Sphere) |
| +0x1d4..+0x200 | `mpLists[12]` | 0..5 mech lists, 6..11 vehicle lists, each with its player's id at +0x8 (`owner`): this team's players at 0.., the other team's at 3.. (mechs) and 9.. (vehicles) |
| +0x204 | `mpWarriors` | the other players' pilots |
| +0x240 | `deploySlot[12]` | this machine's slots: 12 / players of them from the local player's place on |
| +0x270 | the drop zones | six zones' X and Y (the IS team's zones 0..2, the Clans' 3..5) |
| +0x300 | `dropOffset[24][3]` | each slot's X and Y offsets and rotation |
| +0x420, +0x450 | `dropSlots[2][12]` | this team's and the other team's slots (zone, place, unit: a `LogMech` or `LogVehicle`, its +0x0 1 for a mech) |
| +0x18c4, +0x18d4, +0x18e4 | `netMechs`, `netWarriors`, `netVehicles` | the lines of `netmechs.rsp`, `netwars.rsp`, `netvhcls.rsp` in `profilePath`, 0x29-byte blocks of the logistics heap |
| +0x18f4 | `requiredAssigned` | set once initializeMultiplayer has run; destroyMultiplayer clears it |
| +0x18f8 | 500 bytes, +0x1904 `networkMission` | 0x80 bytes |

How they work:

- initializeMultiplayer does nothing once it has run. It clears MPlayer's six check-in flags, sets its mission flag, makes a mech and a vehicle list for each teammate and each enemy, reads the three name files, finds the local player among the teammates (an Assert when it isn't there) and gives it its slots, makes the other pilots' list, sets the chat callback to `LogisticsChatCallback` (0x006fe650), makes the 24 drop slots and picks the purchase file.
- The enemies' lists start at 3 and 9, so with four or more teammates the enemies' mech lists are written over theirs, and a fourth enemy's mech list lands on the first teammate vehicle list (6); a fourth or fifth enemy's vehicle list would land past the 12 (the port keeps it out: docs/fixes.md).
- Each name file's last line is lost: the read stops when the file is at its end after a line, so the line read last is freed, not kept (a file ending without a newline loses its last line too).
- destroyMultiplayer frees the mission block, gives the chat back to `handleAppChat`, frees the three name lists (the pilots' from the current link, which `Del` has moved on), the 500 bytes, and the lists 0, 1, 3, 4, 5 and 6, 7, 9, 10, 11: lists 2 and 8 (this team's third player's) are never freed.
- setUpMPPurchasing is loadCampaign's purchasing set-up for a network game: the purchase lists made again and filled from `<missionPath><purchaseFile>.fit` (gifts, mechs and vehicles from the last, components, pilots not already held).
- prepareMultiplayerScenario writes `<saveTempPath><bridge>.fit` in text mode (CRLF): the mission file's lines up to `[Campaign]` or `FITend`, then `[Campaign]` (the map, the tonnage divided among the home team's players, the drop zones, the side's briefing file), a `[Commander:n]` block per player with its side's artillery divided among that side's players, a `[Warriorn]` per pilot (this machine's assigned pilots, then the others'), the local force put into this team's slots (an Assert when a slot already holds a unit: "local/remote mech conflict"), then a `[Partn]` per unit in a slot (the Inner Sphere's slots first, then the Clans'), each with its profile written as `part<n>`, its team, commander, color (`multiPlayerColors` by the slot's place among the team's players, the other team's from 3), its zone's position plus the slot's offset, and its pilot (a mech: this machine's pilot's number, or the other pilots' list's place after this machine's pilots; a vehicle: a new `PCREWB` warrior with the `pbrain` brain). Then `[Parts]`, `[Warriors]`, and the groups: each run of a commander's units within a row of four is a `[CommanderNGroup:G]` with its parts as `Mates` (12, the rest 0).
- The control type is 2 on the server, 3 on a client.

Tests: `diff_logistics_multi` (tests/differential/test_logistics_multi.py: two to six players on either side, the session, the name files and a network mission with a key taken out now and then; initializeMultiplayer twice, SetupSlotsForMultiplayer, the slots given the force lists' units (with commanders, player-part flags and pilots, and the local force's conflicts), prepareMultiplayerScenario and destroyMultiplayer twice; the Asserts, every file, the fields, the lists, the slots, MPlayer's flags, the units' commanders and the logistics heap against the original), and `logmulti_bounds_*` (ASan: no MPlayer, eight teammates and enemies, the local player missing, the slots' indexes, an empty home team and the colors past six). `diff_logistics_campaign` now also calls setUpMPPurchasing on both sides, twice a round, on a purchase file with gifts (the purchase lists' stand-ins logging, as for loadCampaign's own set-ups).

## M2b: the force messages, the chat, the lost player and the player lights (MC1-285)

`logistics/logmulti.cpp`: `Logistics::FindMPMechList` (0x006fd5e0), `FindMPVehicleList` (0x006fd870), `AddMechFromNetworkMessage` (0x006fd950), `AddVehicleFromNetworkMessage` (0x006fdac0), `HandleDeployForceMessage` (0x006fdbd0), `HandleRemoveForceMessage` (0x006fde30), `RemoveForceAtDropSlot` (0x006fde70), `HandleChatMessage` (0x006fe070), `SendRemoveForceMessage` (0x006fe160), `SendAddMechMessage` (0x006fe1c0), `SendAddVehicleMessage` (0x006fe330), `LostPlayerHandler` (0x006fe470), `handleLostPlayer` (0x006fe570), `LogisticsChatCallback` (0x006fe650), `handlePrepareScenarioMessage` (0x006fe670), and `MPPlayerLights` (`init` 0x00700070, `destroy` 0x00700220, `setNumPlayers` 0x007002e0, `setPlayerID` 0x00700310, `setPlayerStatus` 0x00700330, `draw` 0x007003b0, `handleEvent` 0x00700620). They retire the stand-ins of MultiPlayerApplicationCallback's deploy and remove kinds (0x00604a76, 0x00604ab5), the prepare-scenario kind and `sendPrepareScenario` (0x0060482f, 0x00606d14), `playerLeftGame`'s lost player (0x00608d3f), the lights' status in `handleAppPlayerCheckIn` and `handleAppReadyForBattle`, the briefing's three senders (`MechBriefBlock::handleEvent`, `loadQuickStart` 0x006f4b84 and 0x006f4cde, `MechRepairBlock::undeployMech` 0x007162ea) and MPlayer's chat callback after `initializeMultiplayer` (0x006f0a27). Not ported here: `SessionScreen::activate` (M3), which makes the lights (0x50c bytes, vtable 0x00783b40) at Logistics +0x04 and sets the chat callback too, and `DoExit` (0x00706290, M1), reached through `LogMultiHooks::doExit` (a test seam defaulting to the ported DoExit since MC1-326).

The messages (in Logistics +0x18f8's 500 bytes):

| Bytes | Deploy (kind 0x1020) | Remove (0x1021) |
| --- | --- | --- |
| 0..1 | the kind | the kind |
| 2..7 | MessageTagger, cleared (a vehicle's: zeros) | zeros |
| 8 | bit 0 a mech, bit 1 the Clans' team, bits 2-3 the mech's variant, bits 4-5 the row, bits 6-7 the column | the column |
| 9 | the name's place in `netmechs.rsp` / 3 (a mech: + the variant gives its line), or in `netvhcls.rsp` | the row |
| 10 | the pilot's line in `netwars.rsp` (0xff for a vehicle) | |
| 0xb | 0xff | |
| 0xc, 0xd.. | the count, then a word per copy of each component (its master id; the high byte 0) | |

How they work:

- The senders send to the whole session (group 0): a mech by its name index, variant, pilot and inventory, a vehicle by its name index, a remove by row and column.
- A deploy from a teammate (the message's side is the local team) goes to that player's list among 0..2 (mechs) or 6..8 (vehicles), an enemy's among 3..5 or 9..11; the unit is added by its name (`addMech` with blocks off, `addVehicle`), given a new pilot from `netwars.rsp` (a mech: the list's first, which is the one just added), its components (one copy each, by master id), its commander (the sender's player number), row and column, and put in the team's drop slot. A teammate's also gets a `MechBriefBlock` on the briefing screen at its slot, a mech its status first, and the tonnages are counted again (`mpCalcTonnages`).
- Finding no list for the sender Asserts; for mechs it first writes `nomechlist.log`: the team flag, the player's name and id, and the six lists' owners ("Sanity Check!!!").
- A remove empties the slot and takes the unit out of the sender's list, a mech's pilot out of `mpWarriors` by its id. A teammate's also counts the tonnages again, takes the briefing box shown off the screen, and draws the empty-slot picture (`lsbdf06.tga`) over the slot.
- A chat: on the briefing screen before planning, the briefing's chat timer (5, 250 ms) once; on the purchase or the lab screen, that screen's timer (7 or 8) once; then (except on the briefing screen while planning) the briefing's chat flag (+0x4cc) and sample 0x14; always the line in the chat window.
- A lost player: "`<name>` `<text>`" (string 0x35f, or 0x365 in a lobbied game) in a five-second dialog whose OK leaves the game (DoExit); if the dialog is already up as a leave-game dialog, its callback becomes the lost player's instead.
- The prepare-scenario message plays sample 0x3a and starts the network mission (Logistics +0x1904).
- The lights: a frame (`lsc_p0.tga`) on the parent at 0xd3, then a light per player (`lsc_p1.tga`..), a waiting player's with `lsc_ph.tga` over it, a ready one's (status 2) the green light, dim and bright in turn on a 500 ms timer that the first ready player starts. Pointing at a light shows its player's name on the ticker.

Tests: `diff_logistics_force` (tests/differential/test_logistics_force.py: the three senders on the world's units, deploys from either team's players (this team's on test_logistics_brief.py's briefing screen), removes, and the finders, against the original), `logmulti_bounds_*` (ASan: an unknown id in the finders, row 3 and missing lists and names in a deploy, a remove's slots and missing lists, the send's 500 bytes, the lights' six, the prepare-scenario message), and `gui_logistics_chat_lost_player_lights` (a chat to self through MPlayer's callback on every screen and with no Logistics, the lost player's dialog, the lights drawn, blinking and naming a player).


## M1: the solo menus (MC1-266)

`src/logistics/logmain.cpp`: `ShowPreferences` `0x007021f0`, `CancelPrefs` `0x00702670`, `WritePrefs` `0x007026f0`, `ReplayCinema` `0x00702890`, `ReturnToGame` `0x00702bd0`, `GameOverMan` `0x00702c20`, `Cancel` `0x00703650`, `DoExit` `0x00706290`, `CheckExit` `0x007062d0`, the three CD testers (`PrefCampaignCDTester` `0x00700820`, `CineCampaignCDTester` `0x00700830`, `ReplayCDTester` `0x00702880`, never called), `PrefScreenHandleEvent` `0x00706080` (empty, never called), the four sliders' events (`0x00706090` to `0x00706130`) and the three difficulty toggles (`0x00706170`, `0x007061d0`, `0x00706230`). The preferences screen is `prefscreen.fit`: element 0 the background, 1 OK, 2 cancel, 3 to 6 the sliders (brightness 0 to 3, the volumes 0 to 127), 8 to 10 the difficulty buttons.

What the port stands in for (docs/fixes.md, LogMainHooks): the screen switches (`Logistics::setUpMainScreen`, `setUpPurchaseScreen`, `setUpRepairScreen`, `setUpBriefingScreen`) are `briefingScreenHooks`', `destroyMultiplayer` is `logScreenHooks`', and `leaveSession`, `killTheGame`, the music, the pilot's speech and the brightness are `logMainHooks`' (each defaults to the real call). The registry version check and write are `logStartHooks`'. The drive scan looks in the game's folder, as for `NewCampaign`. `GameOverMan` posts `WM_DESTROY` to the platform layer's queue.

Tests: `diff_logistics_menu` (tests/differential/test_logistics_menu.py: 30 rounds of 40 calls on a world set at random, the options, volumes, screens, a multiplayer game or none, the CD and the registry; every function against the original, comparing the calls each made, the state it changed, the dialog and `prefs.cfg` byte for byte) and `logmain_bounds_*` (ASan: no preferences screen, one with five elements, no slider, no mission, main screen or dialog).

## L10b: the save and load screens' callbacks and the cheat codes (MC1-267)

`src/logistics/logmain.cpp`: the three CD testers (`SaveCampaignCDTester` `0x007007f0`, `LoadCampaignCDTester` `0x00700800`, `SoloCampaignCDTester` `0x00700810`), `SaveScreen` `0x00701200`, `LoadScreen` `0x00701b10`, `SoloLoadScreen` `0x00701e80`, `LoadGame` `0x00702c50`, `LoadMPGame` `0x00702d20`, `SaveWorkedCallback` `0x00702d60`, `SaveGameCallback` `0x00702dd0`, `ClearForSaveGameCallback` `0x00702f50`, `SaveGame` `0x00702fc0`, `DeleteCallbackTrue` `0x00703310`, `DeleteCallbackFalse` `0x00703470`, `DeleteGame` `0x007034c0` and `LoadSaveScreenHandleEvent` `0x00705dd0`. `src/logistics/logcheat.cpp`: `Logistics::processCheatCode` `0x006ffa50`. `MissionLogisticsBridge::logisticsLoadGame` `0x00715d60` and `missionToLogisticsBridgeSave` `0x00715d70` (`xor eax, eax; ret 4`; never called; preserved) are in misslog.cpp.

Callers (mcx.asm): the three file-list buttons of the load, save and solo-load screens (Callbacks 8, 9, 10 of the generic screen: `LoadGame`, `SaveGame`, `DeleteGame`) and the main screen's Save, Load and Solo Load buttons (`SaveScreen`, `LoadScreen`, `SoloLoadScreen`, through `genericScreenCallbacks` and `splashHooks.menu[0x29]`); the CD testers by the drive scan inside each of the three screens; `LoadSaveScreenHandleEvent` as the load and save screens' event routine (`logInitHooks.loadSaveScreen`); `LoadMPGame` by `LoadMissionCallback` (M3b), so it stays unwired here; `processCheatCode` by `BriefingScreen::handleEvent`, `PurchaseScreen::handleEvent` and `RepairScreen::handleEvent` through `briefingScreenHooks.processCheatCode`. That hook's default is now the real function; `briefingScreenHooks.processCheatCode` stays a seam.

The cheats are the keys of the table at `0x00782210` (seven rows of 18 scan codes, each ended by 0xff): a row fires when every key of it has been typed in turn; a wrong key drops that row. Row 0 repairs every mech's armor and structure and clears its hits; row 1 adds one to every component; row 2 adds 1,000,000 to the resource points; row 4 lifts the tonnage limit; row 5 clears the mission-number entry; row 6 shows the free memory in the window's title. Row 3 does nothing; the Scott code (a pilot called "rooster" or "Scott" gets the best skills) and the mission-number entry (flag `0x00808654`, which nothing sets) sit behind switch values the table cannot produce, so they are ported for preservation and never run. The cheats do nothing in a demo, in a network game, or with cheats off.

Saves and loads go through the write folder (MC1-263): the save and load lists scan it, `SaveGame` writes through `Logistics::saveCampaign` and `ClearForSaveGameCallback` and `DeleteCallbackTrue` delete through `win32::DeleteFileA`, which hides the game's own files. `SaveGame` keeps the original's order: the name pointer is read before an empty name's slot is freed and replaced, then used again for the number-search and the file name, in the logistics heap the rebuild owns.

Tests: `diff_logistics_menu` (the same script as M1, now with the two file screens beside the main one: every callback against the original, the calls each made, the state, the dialog, both lists' selection, names and name edit, and the saves folder byte for byte after each call, restored between the original's run and the port's; and the cheat codes, with mechs, inventories and pilots built in both memories, the table's key sequences cut, broken and mixed with other keys) and `logmain_bounds_file_callbacks_*` (ASan: no screen, no pane, nothing chosen, a selection past the count, an event of another kind).

## M3: the session (lobby) screen, part 1 (MC1-286)

`src/logistics/logsession.cpp`: `SessionScreen::init` `0x0070cb30`, `destroy` `0x0070d970` (and its vector deleting destructor `0x006f04f0`), `draw` `0x0070dbe0`, `handleEvent` `0x0070ddd0`, `activate` `0x0070e120`, and `CompareLong` `0x0070e100` (`activate`'s `qsort` callback: nothing else calls it, so it comes with `activate`). The defaults of `LogInitHooks::newSessionScreen` (what `Logistics::init` builds the screen with) and `LogScreenHooks::activateSession` (what `setUpSessionScreen` calls) are now these, and MC1-276's `sessionScreenSlot40` (the screen's vtable slot 0x40 is `draw`, which `handleAppRPUpdate` calls) defaults to `draw`.

The screen is 0x554 bytes (vtable `0x0078317c`): the six drop targets (`+0x4a4` the count, `+0x4a8` six rectangles in a 0x60-byte block), the session and exit buttons (`+0x4bc`, `+0x4c0`), the map (load) and begin buttons (`+0x4c4`, `+0x4c8`), the two teams' resource-point boxes (`+0x4cc`, `+0x4d0`), the mission's description (`+0x4d4`), the four spinners (`+0x4d8` to `+0x4e4`), the 12-byte map name (`+0x4e8`), the four techbase buttons (`+0x4f4` to `+0x500`: the Inner Sphere's and the Clans' of each team) and their two bytes (`+0x504`, `+0x505`), the six player-name objects (`+0x508`), the player and row counts (`+0x520`, `+0x524`), the two teams' three slots (`+0x528`, `+0x534`), the points last sent for each team (`+0x540`, `+0x544`) and the mission, the 0x54c block and the players' text (`+0x548`, `+0x54c`, `+0x550`).

What each does: `init` makes the background and the buttons from the `ses_*` pictures (each with its normal, gray and over pictures), the two points boxes, the description, the spinners, the four techbase buttons, the six name objects (each a `ses_p<n>` picture copied into its frame) and the drop-target table. `activate(joined)` starts the ping window (3 seconds from `timeGetTime`), resets the buttons and the six rows, tells the group to switch to this screen (type `0x102a`, a host that has not joined), sorts the players' ids, makes the lights (`MPPlayerLights`, once, at Logistics +0x04) and gives each name object its id, tells the group it has checked in (`0x102d`) and marks itself in MPlayer's table (a player that joined), sets the chat window and the ticker on the screen, starts the half-second timer and sets MPlayer's chat callback. A room of fewer than two players is `Cancel`led. `draw` writes the mission, the players' text and the map name (or the string 0x37f), and each team's points divided by its group's players. `handleEvent` has two kinds: the timer (the ping every tick while the window is open and this machine is not the server; a host sends a team's points, `0x102b`, when they differ from those last sent) and a name dropped (the six drop rectangles against a 0x14-wide box on the name: the team and slot go to `assignPlayer`).

Quirks kept: a team's group with no players divides by 1 (0x0070dcf7, 0x0070dd75); `activate` sends the `0x102a` message with a word the original leaves uninitialized (the port sends 0); the points boxes are read with `atol` at each tick.

What the port stands in for (docs/fixes.md, `SessionScreenHooks`, retired by M3b, MC1-287, and `CancelToMPlayer` by M1b, MC1-288): `assignPlayer`, `cancelMission`, `controlsOn`, `controlsOff`, `someoneCheckedIn` (`SessionScreen`'s `0x0070e6b0`, `0x0070fa30`, `0x00710030`, `0x00710180`, `0x0070ef90`), `PlayerNameObject::setPlayerId` (`0x0070c570`), and the routines the buttons and the paint hold (`lScreenSwitchEventHandler` `0x0070b780`, `LoadMissionCallback` `0x0070c730`, `StartMissionCallback` `0x0070c7d0`, `SessionScreenDrawRoutine` `0x0070cac0`, `CancelToMPlayer` `0x00703800`). `lToolButton`, `lSpinnerButton` and `PlayerNameObject` are stand-in classes with the original's sizes (`lSpinnerButton` and `PlayerNameObject` act as an `lButton` and an `lObject`; their own draw and events are M3b's).

Tests: `diff_logistics_session` (tests/differential/test_logistics_session.py: 14 rounds of 30 calls on a network game set at random (the host or not, the server or not, one to six players, each team's group, the local player's number), each against the original: `init`, `activate` (joined or not), `draw`, the timer's points and ping, the drops and `display`; comparing the calls each made to what belongs to M3b and the network, every field of the screen and of each child (pictures, callbacks, states), the chat window, ticker and lights, MPlayer's check-in table and chat callback, the screen's pixels, the timers and the logistics heap, then the screen deleted and the heap compared again) and `logsession_bounds_*` (ASan: `CompareLong`'s three results; `activate` with no MPlayer or manager, with nine players, and with no local player or one numbered past the check-in marks; `draw` and the timer with no manager, session or team group; a drop of something that is not a name object).

## M3b: the session (lobby) screen, part 2 (MC1-287)

`src/logistics/logsession.cpp`: `SessionScreen::assignPlayer` `0x0070e6b0`, `setTeam1RP` `0x0070ec40`, `setTeam2RP` `0x0070ec80`, `setMap` `0x0070ecc0`, `setMissionName` `0x0070ee90`, `setMapName` `0x0070ef10`, `someoneCheckedIn` `0x0070ef90`, `fileReport` `0x0070f040`, `loadMission` `0x0070f290`, `cancelMission` `0x0070fa30`, `fillDPIDArray` `0x0070fac0`, `checkGoodToGo` `0x0070fb70`, `removePlayer` `0x0070fc10` (never called; preserved), `setTeamTechBase` `0x0070fec0`, `controlsOn` `0x00710030`, `controlsOff` `0x00710180`, `lockControls` `0x007102c0`; `PlayerNameObject` (`init` `0x0070c270`, `destroy` `0x0070c2e0`, `draw` `0x0070c320`, `handleEvent` `0x0070c390`, `setPlayerName` `0x0070c4f0`, `setPlayerId` `0x0070c570`, `setFont` `0x0070c5c0`); `lSpinnerButton::handleEvent` `0x0070ba00` and `draw` `0x0070bb40`; the callbacks `MPCancelCallback` `0x0070c5d0`, `MPLoadWorkedCallback` `0x0070c5f0`, `LoadMissionCallback` `0x0070c730`, `StartMissionCallback` `0x0070c7d0`, `techTabRoutine` `0x0070c900`, `incrementTeam1RP` `0x0070c980`, `incrementTeam2RP` `0x0070c9d0`, `decrementTeam1RP` `0x0070ca20`, `decrementTeam2RP` `0x0070ca70`, `SessionScreenDrawRoutine` `0x0070cac0`, `CancelToMPlayer` `0x00703800` and `CancelToSession` `0x007038b0` (M1b's, MC1-288: in `logmain.cpp`). `src/logistics/loggen.cpp`: `lToolButton` (`init` `0x0070b7d0`, `handleEvent` `0x0070b820`, `draw` `0x0070b880`), `lToolButtonEventHandler` `0x0070b6e0`, `ChatTeamButtonEventHandler` `0x0070b750`, `lScreenSwitchEventHandler` `0x0070b780` and `lChatInput` (`init` `0x0070bbb0`, `destroy` `0x0070bd20`, `draw` `0x0070bd50`, `display` `0x0070be80`, `handleEvent` `0x0070bee0`, `setCursorPos` `0x0070c160`). `src/logistics/logmulti.cpp`: `CancelBool` `0x006fe430`.

What each does: `assignPlayer(id, team, slot, flag)` seats a player: team 0 with flag 0 takes the player off the team that holds them (the name object back to the waiting rows, the group's `RemovePlayerFromGroup`, the light off) and with another flag only counts the row; team 1 or 2 seats the id in that slot (first clearing the slot's old holder, and the id from its old team), calls `AddPlayerToGroup`, and, for the local player, sets MPlayer's team, its target group and its enemy group; the name object moves to its row. `fileReport(id, haveIt)` marks the player's file state (1 lacks the mission file, 2 has it) and, when every name has answered, either starts the dialog's timer and `checkGoodToGo`, or says who lacks the file. `loadMission(name)` opens the `.mpk` packet file (the host's `savePath` and `.mpk`; others the name as given), reads the Multiplayer block (the names, the map, the time, the resource points, the `Lock` block that locks the host's controls) and packet 1 (the description), then the host remembers the file, asks the group for it (`sendFileInquiry`), marks every name waiting and opens the dialog; a file that is not there or not right ends in the dialog's refusal text. `someoneCheckedIn`, `checkGoodToGo`, `controlsOn`, `controlsOff`, `lockControls` set the buttons and the techbase tabs from who has checked in and who the host is. `StartMissionCallback` sends the mission's name (`0x1028`) and starts the briefing; `MPLoadWorkedCallback` returns to the screen and sends the name (`0x1027`); `techTabRoutine` sets a team's techbase and, on the host, tells the group (`0x102c`); the four RP routines move a team's points by 1000 (not below 0). `lChatInput` is the chat window's input line: the blinking caret (a timer), the typed text (255 bytes), the team button (`lToolButton`: all or team), and the Enter that sends the line (`sendChat`) and writes it to the window.

Quirks kept: `lToolButtonEventHandler` sets `toggled` to 1 (not -1) on a click; `lToolButton::draw` checks only the cursor's upper bounds; `lChatInput::init`'s three picture asserts test the result of the first `setOverPicture` (so they hold or fail together); `lChatInput::handleEvent` clears 255 of the 256 bytes of text; `fileReport` and `loadMission` do their effects in the original's order (the dialog's picture before its text, the file inquiry before the names' states).

What the port stands in for (docs/fixes.md): `SessionManager::SendPing` (`sendPing`, a test seam); `CancelToMPlayer` and `CancelToSession` are the ported functions (M1b, MC1-288). The ten other `SessionScreenHooks` entries and the `multiPlayerHooks` stand-ins `assignPlayer`, `setTeam1RP`, `setTeam2RP`, `setTeamTechBase`, `fileReport`, `loadMission`, `someoneCheckedIn` and `cancelBool` are retired: the hooks stay as seams defaulting to the ported functions (`logAssignPlayer` and the rest, `CancelBool`; no session screen: nothing), and `logMultiHooks.fillDPIDArray` and `sessionTechbase` default to the screen's own fields.

Tests: `diff_logistics_session` now runs every function above against the original (the screen on a network game set at random; the calls of a name dropped, of `assignPlayer`, `fileReport` (with the dialog's text), `setTeamTechBase`, `someoneCheckedIn`, `controlsOn`, `controlsOff`, `checkGoodToGo`, `cancelMission`, `MPCancelCallback` and the RP setters, and events at random to the techbase and session buttons, the spinners, the name objects and the chat input; the DirectPlay calls through a fake that logs them; the messages' bytes +8 to +0xb masked, see FIX (bug)); `diff_logistics_chat` and `diff_logistics_init` run the real `lChatInput` and `lToolButton` on both sides; `logsession_bounds_*` (ASan) hold the guards in docs/fixes.md. `loadMission`, `LoadMissionCallback`, `StartMissionCallback` and `MPLoadWorkedCallback` are not compared against the original (they need a `.mpk` file, the file screens, the briefing and the sound: ASan guards only).

## M1b: the front end's network menus (MC1-288)

`src/logistics/logmain.cpp`: `MPXCampaignCDTester` `0x007007e0`, `ConnectScreen` `0x00701570`, `ShowMultiPlayer` `0x00702830`, `CancelToConnect` `0x00703690`, `CancelToMPlayer` `0x00703800`, `CancelToLAN` `0x00703810`, `CancelToSession` `0x007038b0`, `ShowModemScreen` `0x00703950`, `ShowSerialScreen` `0x00703a80`, `DoTheIPXThang` `0x00703b30`, `DoTheTCPThang` `0x00703bc0`, `TCPIPXDialogCallback` `0x00703c50`, `CallDoTheIPXThang` `0x00703c70`, `CallDoTheTCPThang` `0x00703c80`, `ShowLANScreen` `0x00703c90`, `DoExitToZone1` `0x00704070`, `DoExitToZone` `0x007046a0`, `DoExitToMplayer` `0x00704810`, `ShowInternet` `0x00704920`, `HostGame` `0x00704a90`, `ResetReadyRoom` `0x00704b50`, `JoinGame` `0x00704bd0`, `CreateSession` `0x00704dd0`, `CreateSerialSession` `0x00704eb0`, `SerialJoinButtonPressed` `0x00704fb0`, `JoinSerialSession` `0x00705040`, `JoinModemSession` `0x00705210`, `DialModemSession` `0x00705310`, `AllGoneCallback` `0x007053a0`, `GOCallback` `0x00705470`, `GO` `0x007054f0`, `Leave` `0x00705590`, `WaitForCall` `0x007055a0`, `GetNumber` `0x00705720`, `CancelDial` `0x00705760`, `Dial` `0x00705780`, `ImageHandleEvent` `0x00705a50`, `ModemListHandleEvent` `0x00705a70`, `PlayerListHandleEvent` `0x00705ae0`, `ReadyRoomPlayerListHandleEvent` `0x00705be0`, `LanScreenHandleEvent` `0x00705d30`, `ComPortTextHandleEvent` `0x00705f00`, `SerialScreenHandleEvent` `0x00705fb0`, `ModemScreenHandleEvent` `0x00706020`, `SaveUserName` `0x00706410`.

The multiplayer button on the main screen (`ConnectScreen`) checks the version and the disc as the solo menus do, makes the MPlayer when there is none, shows the connect screen (`screenState` 10) and enables its four buttons by what the session manager reports: the modem button when a modem is there, the serial button when the manager's connection types have bit 4, the network button when IPX or TCP/IP is there, the internet button when they have bit 0x10 (FIX (B): the port leaves it grayed out and shows help while the mouse is over it, docs/fixes.md). A machine with under 32,000,000 bytes of memory gets a warning dialog. The network button (`ShowLANScreen`) fills the name and game boxes and asks which connection: with IPX and TCP/IP both there, the dialog with an IPX and a TCP/IP button (`TCPIPXDialogCallback`), with one of them, a dialog with an OK button that makes that connection (`CallDoTheIPXThang`, `CallDoTheTCPThang`); `DoTheTCPThang` connects with the address `""` (where `--join`'s address enters, docs/fixes.md). The LAN screen (`screenState` 0xb) lists the games found (the game list's lines are filled by the session code, N6), the players of the one selected, and hosts (`HostGame` opens the name and size boxes, `CreateSession` makes the session and shows the ready room, `screenState` 0xe) or joins (`JoinGame`, which saves the name, asks the manager to join and shows the ready room, or a dialog when it cannot). The modem and serial screens do the same with a phone number or a COM port (`Dial`, `WaitForCall`, `GetNumber`, `CreateSerialSession`, `SerialJoinButtonPressed`) and the modem list; the ready room (`splashA`) has its own player list, which pings the server on the timer ticks of a client that did not start from the lobby. `CancelToMPlayer` leaves the game; `CancelToSession` returns from the file screens to the lobby. The internet button (never reached in the port, FIX (B)) asks which service (MPlayNow or the Zone) and leaves the game to start it: `DoExitToZone1` finds the Zone's installer or the browser in the registry and starts it with the Zone's page.

Quirks kept: `CancelToConnect` and `CancelToLAN` copy the game list's selected guid from the list's own `unused4e8`, `scrolling`, `tabColumn` and `fontSize` words (original +0x4e8 to +0x4f4, all inside the list); `GO` with a TCP/IP or IPX session takes the limit from the players box and clamps it to 2 to 6, with `Assert` on a session with more players; `Leave` does nothing; `DialModemSession` returns 1 for any failed dial but "no carrier" (`-0x7788fea2`, 2), and `Dial` asserts on 1. The IPX, modem and serial buttons stay off by what the session manager reports (N5).

Quirks guarded: the docs/fixes.md rows (the network menus read through no MPlayer, no manager, a game that is not selected; `DoExitToZone1`'s scan and its search for a value named P; `ComPortTextHandleEvent`'s two events).

What the port stands in for (docs/fixes.md, `LogNetCalls`, `LogNetHooks`): the calls on the session manager and MPlayer (`logNetCalls`, test seams), the registry, `CreateProcessA`, `MessageBoxA`, the memory test and the user's name (`logNetHooks`; the SDL front end installs the message box and the memory test). `CancelToMPlayer` runs `logMainHooks.killTheGame`.

The internet button on a machine with no MPlayNow and no Zone key: `ShowInternet` shows "Exit to mplayer.com to launch an Internet game?" (0x352) with OK and Cancel. OK (`DoExitToMplayer`): `mplaynow.exe` cannot be started, so the dialog 0x353 ("The MPlayNow executable was not found. Please re-install it...") shows with one OK button and the game keeps running. Cancel (`DoExitToZone`): "Exit to MSN Gaming Zone to launch an Internet game?" (0x4e9) with OK and Cancel. Its Cancel closes the dialog and the game keeps running. Its OK (`DoExitToZone1` `0x00704070`: `RegOpenKeyExA` at `0x00704083` on the Zone key, then the game key, then `RegEnumValueA` at `0x0070436a` on the browser's key) finds no Zone key and no game key, reads the browser's command (none), starts nothing, shows no box and calls `killTheGame`: the game quits with no explanation. The original does the same on such a machine, except that it parses an uninitialized buffer where the browser's command should be (FIX (bug)).

Tests: `diff_logistics_netmenu` (tests/differential/test_logistics_netmenu.py: every round is `Logistics::init`'s world, then 30 random calls on a network game set at random (the players, the session, the connection, what the manager answers, the screen up, the name boxes, the game list, the disc, the memory, the Zone's registry): the menus' routines, the dialogs' callbacks, the screens' event routines and `ConnectScreen`; after each call every call made to the manager and MPlayer with its arguments, the screens, both dialogs and their buttons' routines, the lists' lines, and `Logistics::init`'s dump of every screen's elements and texts), `gui_logistics_internet_button_is_grayed_with_help` (MC1-400: the button grayed with the session manager offering the internet, its five help lines hidden, shown on enter, hidden on leave, a click playing the disabled sound; breaks: the grayed state, the enter and leave calls), `lognet_bounds_*` under ASan (tests/test_lognet_bounds.cpp: `DoExitToZone1` with no registry, with a value as long as its buffer and with odd values, with no game path; `DoExitToMplayer`; the connect calls and the event routines with no network, no screens), breaks: the percent sign's offset in the browser command, the memory test's bound, the join button's comparison and state, `DoExitToZone1`'s scan bound, `JoinModemSession`'s guard. Not covered against the original: `GO` and `GOCallback` (they open the lobby screen, which `Logistics::init`'s world holds as a plain block), `SaveUserName`'s registry write, and the game list holding games (the draw reads lines the test's list does not have); the other differential tests stand for what the retired hooks reached (`diff_logistics_dialogs`, `diff_logistics_session`, `diff_logistics_init`, `diff_logistics_chat`).
