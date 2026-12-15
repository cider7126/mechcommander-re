# The multiplayer port: the plan

MCX.EXE 2.99.7.2601, 2026-12-12. This is a plan: nothing below `MultiPlayer` is ported yet. It is modeled on the
MechWarrior 3 rebuild's plan of the same name, and its transport is MW3's ENet transport adapted.

**In short.** MechCommander Gold has two layers over DirectPlay 3. The game's side, `MultiPlayer`
(`network/multplyr.cpp`, 113 functions, 31.3 KB, 0x00601000 to 0x00609450), builds and handles every game message.
Below it, `SessionManager` and its records (the `LinkUp` library, 202 functions, 50.7 KB, 0x0074a0b0 to 0x00757270)
run sessions, players, teams and **their own guaranteed delivery**. LinkUp sends every message, guaranteed or not, with
DirectPlay's plain unreliable `Send` (flags 0, at most 0x200 bytes). It keeps its own send counts, acknowledgements,
resends, ordering, pings, latency and file transfer. So DirectPlay is used only as a datagram carrier, a name server
(players, teams, sessions) and a session finder.

The plan keeps both layers as the exe has them and replaces only DirectPlay itself. LinkUp's 25 or so
`IDirectPlay3` calls go to a small object with the same contract, built on MW3's ENet transport. Peers form a mesh
over UDP, with a LAN broadcast to find games and a direct `IP:port` to join one. IPX, modem, serial, the lobby
launch and the Windows registry checks go (FIX (A)). Playing against the original exe is not possible and not a goal.

## 1. What the game uses of DirectPlay

Sources: `analysis-output/platform-calls.tsv` (the interface calls by slot), the decompiled functions, and
`analysis-output/mcx.asm` for the callers.

### The objects

| Field | Object | Made by |
|---|---|---|
| `SessionManager` +0x13c | `IDirectPlay3A` | `CoCreateInstance` in `SessionManager::CreateDirectPlayInterface` (0x0074e900); `QueryInterface` from the lobby's connection in `SetupLobbyConnection` (0x00750c00) |
| (local) | `IDirectPlayLobby2A` | `DirectPlayLobbyCreateA` (DPLAYX ordinal 4, the only DPLAYX import) in `SessionManager::CreateLobby` (0x00750b00) and `WasLaunchedFromLobby` (0x00750b60); `CoCreateInstance` in `SetupLobbyConnection` |

`SessionManager::SessionManager` (0x0074ddb0) calls `CoInitialize`; `destroy` (0x0074e670) calls `CoUninitialize`.

### The IDirectPlay3A methods called

Each is called once unless a count is given.

| Slot | Method | Caller | What for |
|---|---|---|---|
| +0x0c | AddPlayerToGroup | `AddPlayerToGroup` 0x0074fe40 | a player joins a team group |
| +0x10 | Close | `LeaveSession` 0x0074fb50, `SetupLobbyConnection` | leave |
| +0x14 | CreateGroup | `CreateGroup` 0x0074fcc0 | the host's three groups: "AllPlayerGroup", "InnerSphereGroup", "ClanGroup" (`MultiPlayer::createSession` 0x00606230) |
| +0x18 | CreatePlayer | `CreatePlayer` 0x0074f390 | the local player, with a receive event (`CreateEventA`) that nothing waits on (below) |
| +0x1c | DeletePlayerFromGroup | `RemovePlayerFromGroup` 0x007500e0 | a player leaves a team |
| +0x2c | EnumGroups | `GetGroups` 0x007519b0 | the groups list |
| +0x30 | EnumPlayers | `EnumeratePlayers` 0x007518b0 (2), `GetGroups` | the players list, and each group's players |
| +0x34 | EnumSessions | `GetSessions` 0x00751750, `Dial` 0x00751a90 | the game list: flags 0xd1 (AVAILABLE, ASYNC, PASSWORDREQUIRED, RETURNSTATUS), the application GUID `thisAppGUID` (0x0080a650) |
| +0x48 | GetPlayerAddress | `FindModems` 0x007509d0 (2) | the modem names |
| +0x60 | Open | `HostSession` 0x0074f660 (0x82: CREATE, RETURNSTATUS), `JoinSession` 0x0074f8a0 (0x81: JOIN, RETURNSTATUS) | host or join |
| +0x64 | Receive | `FIDPMessage::ReceiveMessage` 0x0074a6a0 | every message, system ones from id 0 |
| +0x68 | Send | `SendMessageA` 0x00754350 | **every** message: flags 0 (never DPSEND_GUARANTEED), the size capped at 0x200 |
| +0x6c | SetGroupData | `SetGroupData` 0x00750200 | a team's record |
| +0x7c | SetSessionDesc | `LockSession` 0x0074fac0 | the host locks the session (DPSESSION_NEWPLAYERSDISABLED) at launch |
| +0x98 | InitializeConnection | `InitializeConnection` 0x00750790, `SetCurrentConnection` 0x00750260 | bind the chosen service provider |
| +0x8c | EnumConnections | `EnumerateConnections` 0x0074ea80 | the service providers |
| +0x00 / +0x08 | QueryInterface / Release | `SetupLobbyConnection`, `DestroyDirectPlayInterface` 0x0074e9a0 | COM |

The lobby object: GetConnectionSettings (`WasLaunchedFromLobby`, and twice in `SetupLobbyConnection`),
SetConnectionSettings and Connect (`SetupLobbyConnection`), QueryInterface and Release. This is **the lobby
launch**: a game started by a lobby program with its session chosen. No such service exists now.

The session it creates (`FIDPSession::FIDPSession` 0x0074cf70): DPSESSIONDESC2 of 0x50 bytes, flags 0x44
(DPSESSION_KEEPALIVE, DPSESSION_MIGRATEHOST: peer to peer, the host may change), `thisAppGUID`, **at most 6
players**, a name and a password.

### DirectPlay's system messages it reads

`ProcessSystemMessages` (0x00751d90) takes the messages from id 0 off the system list and calls
`HandlePreSystemMessage` (0x007556d0), the game's system callback (`SessionManager` +0x118, which is
`MultiPlayerSystemCallback` 0x00604560), then `HandlePostSystemMessage` (0x00755820):

| Type | DPSYS_ | LinkUp | MultiPlayer |
|---|---|---|---|
| 3 | CREATEPLAYERORGROUP | `AddPlayerOrGroup` 0x00754880 | `handleSysCreatePlayer` 0x00601cf0 |
| 5 | DESTROYPLAYERORGROUP | `PlayerOrGroupLeaving` 0x00754fc0, then `DeletePlayerOrGroup` 0x007550d0 | (case 5) |
| 7 | ADDPLAYERTOGROUP | the group's `AddPlayer`, the player's `JoinGroup` | `handleSysAddPlayerToGroup` 0x00601d70 |
| 0x21 | DELETEPLAYERFROMGROUP | the group's `RemovePlayer`, the player's `LeaveGroup` | |
| 0x31 | SESSIONLOST | stops the frame's processing | `handleLocalPlayerRemoved` 0x00604300 |
| 0x104 | SETSESSIONDESC | read in `HandlePreSystemMessage` | |

### The Windows calls beside DirectPlay

- Critical sections around the queues and sends, `QueryPerformanceCounter`/`Frequency` and `timeGetTime` for the
  resend and ping clocks, `GlobalMemoryStatus` (`SendSystemInformation`), `FormatMessageA` (`ReportError`),
  `MessageBoxA` (`AddConnection`, `AddSession`).
- The registry: `isTCPAvailable`, `isIPXAvailable` (0x00755460, 0x00755560), `Enable`/`DisableDialupNetworking`
  (0x00750390, 0x007503f0), `DisableCallerID`/`ReEnableCallerID` (0x0074d560, 0x0074d6d0, around hosting on a modem).
- `dpdialog.cpp` (0x0074a0b0 to 0x0074a400): a Win32 dialog to pick a connection (`ConnectUsingDialog`,
  `ConnectWndProc`). Nothing in the game calls `ConnectUsingDialog` (no callers in `mcx.asm`); it is preserved code.
- **No thread.** `SessionManagerReceiveThread` (0x0074dd60) is a thread routine nobody starts: `CreateThread` is not
  imported, and nothing takes its address. `SessionManager::ReceiveThread` (0x00752030), despite its name, is called
  from `ProcessMessages` (0x00751c70) once a frame, inside the critical section. The receive event `CreatePlayer`
  makes is never waited on. The whole layer runs on the game's thread, so the port needs no threads or locks.

### LinkUp's entry points the game calls

The functions outside LinkUp and `multplyr.cpp` that call into them. The full table, with every caller, can be
regenerated from `mcx.asm`.

- **The session**: `SessionManager::GetGlobalPointer`, `InitLinkUpHeap`, the constructor, `HostSession`,
  `JoinSession`, `FindMatchingSession` (the game list, `JoinGame`, `PlayerListHandleEvent`, `LanScreenHandleEvent`),
  `GetSessions` (`GameList::handleEvent`), `LockSession` (`GOCallback`), `StartGame`, `WasLaunchedFromLobby`
  (`userInit`).
- **Players and teams**: `GetPlayer` (the chat windows, the logistics' force messages, `handleLostPlayer`, the
  player lights, the name boxes: the name at +4, the color at +0x5d8), `GetPlayers` (8 callers), `GetPlayerNumber`
  (the interface's mouse, the mission results), `GetGroup` (`SessionScreen::draw`), `AddPlayerToGroup` and
  `RemovePlayerFromGroup` (`SessionScreen::assignPlayer`), `FIDPPlayer::IsInGroup`
  (`Logistics::prepareMultiplayerScenario`).
- **Messages**: `SendMessageToGroupGuaranteed` (27 callers: `MultiPlayer`'s senders, the logistics' force messages,
  the session screen), `SendPing` (the ready room's list, `SessionScreen::handleEvent`), `SendLatencyInfo`
  (`StartMissionCallback`), `ProcessMessages` (through `MultiPlayer::processReceiveList`),
  `MessageTagger::Clear`.
- **Connections**: `ConnectTCP`, `ConnectIPX`, `ConnectModem`, `ConnectComPort`, `FindModems`, `GetModemName`,
  `Dial`, `CancelDialing`, `isTCPAvailable`, `isIPXAvailable`, `isModemAvailable` (the front end's network menus,
  logistics M1b).
- **Stats**: `GetStats` (`viewWindow::display`).

`MultiPlayer`'s entry points are listed in `docs/porting-order.md` (layer 7's callers): the object, mission, interface,
ABL and logistics code call its `add*Chunk`, `send*`, `addTo*Roster`, `processReceiveList`, `players*`, `init`,
`createSession`, `joinSession`, `leaveSession` and `destroy`.

## 2. LinkUp's own protocol

Every message starts with an 8-byte header (`FIMessageHeader` / `FIGuaranteedMessageHeader`):

| Offset | Size | What |
|---|---|---|
| +0 | 2 | the type (low 10 bits, `& 0x3ff`), 0x0800 a flag cleared before every send, 0x1000 "guaranteed" |
| +2 | 6 | one send count per player number (0 to 5): the guaranteed message's sequence for that receiver |

- **Guaranteed sends** (`SendMessageToPlayerGuaranteed` 0x00753f80): the player's count goes up by one and is
  written at +2 + its number, then the message is sent and a copy is kept on the player's verify list
  (`FIDPPlayer::AddToVerifyList`) with its send time. `UpdatePlayerGuaranteedMessages` (0x007529b0) resends each
  copy when the player's resend time times its tries has passed. A full verify list removes the player from the game
  (`RemovePlayerFromGame` 0x0074ffb0). To a group or all (`SendMessageToGroupGuaranteed` 0x00753470) is one
  guaranteed send per member. To the server (`SendMessageToServerGuaranteed` 0x007541b0) goes to the session's
  server player (`SessionManager` +0xc4).
- **Acknowledgements** (type 1, "verify"): each frame the receiver gathers what it got in six buffers (+0xb4c, one
  per sender: a count byte at +2, then 6 bytes each) and sends them at the end of `ReceiveThread`, and from
  `SendVerifies` 0x00751b70. The sender's `RemoveFromVerifyList` drops the copies and measures the round trip.
- **Order**: `FIDPPlayer::HandleIncomingMessage`, `SetNextIncomingSendCount` and `NextMessageToProcess` deliver each
  sender's guaranteed messages in count order. `ProcessGuaranteedMessages` (0x00751e50) hands them to the
  application.
- **Not guaranteed**: `BroadcastMessage` 0x00754260 (the mover and turret updates) and `SendMessageToServer`
  0x00754280 (`updateServer`'s player update).
- **Before an id**: a joiner has no player number until the host gives one (`GivePlayerAnID` 0x00754700, type 2).
  Guaranteed messages sent before then wait on a list (+0x54) and go out in `SendPreIDGuaranteedMessages`
  (0x00753360).
- **The server**: one player is the game's server (the host at first). `SwitchServers` (0x00753e50) and
  `MultiPlayer::switchServers` move it when it leaves, chosen from the latencies (types 0xa to 0xc).
- **Files**: `FileTransferInfo` and `UpdateFilesToSend` (0x00752bc0) send a file in pieces (types 7 and 8), for the
  mission a host has and a joiner lacks (`sendFileInquiry`, `handleAppFileInquiry`).

LinkUp's own types:

| Type | What | Sent by | Handled by |
|---|---|---|---|
| 1 | verify: the guaranteed messages received | `ReceiveThread`, `SendVerifies` | `RTProcessApplicationMessage` |
| 2 | a player's id and number | `AddPlayerOrGroup`, `SetupLobbyConnection` | `HandleApplicationMessage` |
| 3 | the players in a group | `SendPlayersInGroupMessages` 0x007531c0 | `HandleApplicationMessage` |
| 5 | start the game | `StartGame` 0x00752f00 | `HandleApplicationMessage` |
| 6 | a new server | the constructor's prepared header | `handleAppNewServer` 0x00601e80 |
| 7, 8 | a file's start and its pieces | `CreateBeginTransferMessage`, `PrepareNextMessage` | `HandleApplicationMessage` |
| 9 | a player removed | `RemovePlayerFromGame` | `handleLocalPlayerRemoved` |
| 0xa | ping | `SendPing` 0x00752f80 | `HandlePingUpdate` 0x00756030 |
| 0xb | system information (the memory) | `SendSystemInformation` 0x0074f950 | `ProcessSystemInfoMessage` |
| 0xc | latencies | `SendLatencyInfo` 0x00753d10 | `ProcessLatencyMessage`; the game's callback then asks `ReadyToChooseServer` |

Type 4 has no sender or handler in the scan of header writes (every `& 0xfc00 | n` and `= 0x10nn` store in the
decompiled code).

### LinkUp's records (N2)

`src/LinkUp/` (MC1-269) holds LinkUp's message, list and player records as the exe has them:

- **`FIDPMessage`** (0x28 bytes, made in LinkUp's heap): a buffer of the size asked, the bytes in it, the sender
  DirectPlay named, the times it was sent and first sent, how often it was sent again, and whether a verify list
  holds it. Its header's per-player send count is the byte at 2 + the player's number.
- **`FIDPPlayer`** (0x600 bytes): the names (0x7f and 0xff characters at most, copied with `strncpy`, so a longer
  name is not ended), the id and flags, and the guaranteed layer's state:
  - the **verify list**, the guaranteed messages sent to this player and not yet acknowledged. An acknowledgement
    names the send count, and the first message with that count leaves the list. A message sent only once gives a
    latency, (now − sent) / `TicksPerMS`; the last five give the average (500 ms when none is above 0). The list
    counts as full when the next send count is 128 or more past the oldest one waiting.
  - the **incoming window**, 256 slots by send count. A guaranteed message is kept when its count is up to 127
    ahead of the next one expected and its slot is free; the game takes them out in order.
  - the groups the player is in, as a list of ids.
- **`FLinkedList`**: tail, current, count and head. Deleting the tail resets the current link to the head. The
  constructors leave the current link unset (the port's is null).
- **`FIDPMsgList`**: tail, count and head; every change counts the links again and stops the game (`Fatal`) when the
  count is wrong. Taking the head off frees the link, not the message, and leaves the tail where it was.

The differential test `tests/differential/test_linkup_lists.py` runs each of them against the original, the five
`FLinkedList::Del`s included.

### LinkUp's other records (N3)

`src/LinkUp/` (MC1-270) adds the rest of LinkUp's records:

- **`FIDPGroup`** (0x168 bytes, in LinkUp's heap): the id, the short name (64 characters copied with `strncpy` into
  64 bytes, so a 64-character name runs on into the long name), the long name, the flags, the group's data and the
  players in it, a list of ids each in a 4-byte block of its own. Adding a player already in it, or removing one
  not in it, does nothing and answers 0. The destructor frees the ids but not the group's data, which stays in the
  heap until it is destroyed. The constructor with a name leaves the data pointer unset (the port's is null).
- **`FIDPSession`**: DirectPlay's session description, the name (63 characters at most; "No name" when none) and the
  password (63). Setting no password clears the password flag (0x400) but leaves the description pointing at the
  empty password buffer. Building one from a description keeps its size, flags, both GUIDs, the player counts and
  the first two user words; the reserved words and the last two user words start at 0.
- **`FIDPNetworkProtocol`** (0x14c bytes): the names, the connection buffer and the protocol type (-1 until set).
  Clearing a list of them frees each connection buffer twice (`destroy`, then the destructor's `destroy`); the heap
  finds the second block already free and leaves it.
- **`FileTransferInfo`** (0x28 bytes): a file sent or received in 100-byte pieces, at `HomeDirectory` (the folder
  the game started in, 0x0080a418) + `\` + the folder + the name. Each piece is a type-8 message: a 9-byte header
  and the bytes, and the transfer ends at a piece whose last byte is 0 (or an empty one). The opening message is
  type 7: the size, the transfer's id and the name followed by the folder, with a `\` between them unless the
  folder starts with one.
- **`InitLinkUpHeap`** makes LinkUp's heap once (1,900,000 bytes, named "LinkUP") and sets its +0x2c word to 1.
  `UserHeap::malloc` loads that word (0x00648054) and compares it (0x006481c1), but an unconditional jump follows
  the compare, so it changes nothing. `DestroyLinkUpHeap` frees the heap.
- `DebugColor` and `TimeStamp` are never called.

`tests/differential/test_linkup_records.py` runs each against the original, the files on both sides in a folder of
their own.

### SessionManager's life and connections (N4)

`src/LinkUp/sessionmanager.cpp` (MC1-271) ports `SessionManager`'s constructor, destructor and `destroy`, the
DirectPlay object's making and release, the empty-message queue, the connections and the global pointer:

- **The constructor** makes the DirectPlay object (and lists its connections) before it sets `thisAppGUID`, so
  `EnumConnections` is asked with the old GUID. It makes six message lists, a player iterator, a 0xc header (word
  0x1006) and a 0xd800-byte verify buffer in LinkUp's heap, split in six 0x2400 parts. It leaves the connection-type
  bits (+0x140) unset, so they start as whatever the heap block held, and the `SetConnectionType` ORs land on that.
- **The destructor** removes the links of every list but not what they hold: connections, sessions, players, groups
  and files stay in LinkUp's heap. `destroy` never frees the verify buffer, so each manager keeps 0xd800 bytes; the
  heap's 1,900,000 bytes hold about 34.
- **Connections**: `SetConnectionType` maps the service provider's GUID to a type (TCP/IP 1, IPX 2, serial 4, modem 8,
  the one at 0x00784a38 0x10). `AddConnection` refuses a callback for another manager with a message box ("Wrong
  object receiving callback"). `SetCurrentConnection` remakes the object when a connection is already set; the
  original then hands DirectPlay the buffer it found before the remake, which the remake freed (fixed, docs/fixes.md).
  `ConnectTCP` builds a compound address (the service provider and the `DPAID_INet` text) through the lobby.
- **`ReportError`** answers 0 for no error and 1 for any other. The original also copies one of 50 DirectPlay error
  texts into a buffer nothing reads; the port leaves the texts out.
- `SessionManagerReceiveThread` (the thread's entry) is never called.

The **DirectPlay3 object** (`src/LinkUp/dpobject.cpp`, FIX (A)) offers one connection, "Internet TCP/IP Connection
For DirectPlay". `InitializeConnection` takes the address from the compound address (empty: the LAN search);
`EnumSessions` (flags 0xd1 as `GetSessions` asks) answers each session found with an instance GUID made from its
address, then once more with DPESC_TIMEDOUT; `Open` hosts or joins the session of that GUID; players, groups, data,
the session's description and `Send` are the transport's. `Receive` lays each transport event out as DirectPlay's
DPMSG_ structure with the names after it, and keeps a message the buffer was too small for. The object is made
through `sessionManagerHooks.createDirectPlay`, which the front end sets to one on `EnetTransport` (port 27940 when
hosting).

`tests/differential/test_sessionmanager.py` runs the ported functions against the original, with DirectPlay, the
lobby and COM as recording stubs on both sides; `tests/test_dpobject.cpp` runs the object and a manager over the
transport on loopback (a host and a joiner, the search, a wrong password, the system messages, a buffer too small,
the session lost), and `HomeDirectory` in the write folder.

### The old connections (N5)

`src/LinkUp/sessionmanager.cpp` and `src/LinkUp/dpdialog.cpp` (MC1-272) port what the rebuild has no use for, kept
as the exe has it: IPX (`ConnectIPX`), the modem (`ConnectModem`, `FindModems` with `ModemCallback` and
`AddModemName`, `GetModemName`, `Dial`, `CancelDialing`), the serial cable (`ConnectComPort`), the caller id
(`DisableCallerID`, `ReEnableCallerID`), Windows' automatic dial-up (`EnableDialupNetworking`), the lobby launch
(`WasLaunchedFromLobby`, `SetupLobbyConnection`), the availability checks (`isTCPAvailable`, `isIPXAvailable`,
`isModemAvailable`) and the connection dialog (`ConnectUsingDialog`, `ConnectWndProc`, `ConnectToSelectedService`,
`EnableDlgButton`).

- **What they answer.** The registry answers "not found", so the caller id and dial-up settings are left alone and no
  IPX is found; `isTCPAvailable` answers 1 (FIX (A): the original looks for Windows 95's TCP/IP). No modem is listed
  (our DirectPlay has no modem connection), so `isModemAvailable` answers 0. Our lobby is never lobbied, so
  `WasLaunchedFromLobby` answers 0 and `SetupLobbyConnection` DPERR_NOTLOBBIED. The dialog is never shown.
- **Who calls them.** `userInit` (`WasLaunchedFromLobby`), `MultiPlayer::setupLobbyGame` and `init(FitIniFile*)`
  (`SetupLobbyConnection`), `HostSession` (`DisableCallerID` on a modem), `CreatePlayer` and `LeaveSession` (the
  dial-up, the caller id). The rest are the front end's connect screens' (`ConnectScreen` 0x00701570, `ShowLANScreen`
  0x00703c90, the modem and serial screens), not ported yet. `ConnectUsingDialog` and `ConnectToSelectedService` have
  no caller and no pointer to them in the exe: never called.
- **The hooks.** `sessionManagerHooks.wasLaunchedFromLobby`, `setupLobbyConnection`, `disableCallerID`,
  `reEnableCallerID` and `enableDialupNetworking` stay as test seams that default to the ported functions (the
  mission, MultiPlayer and session tests stand in for them). `createLobby` makes the lobby object (null: ours).
- **Quirks.** `isModemAvailable` never sets the flag that says it has looked, so it looks every time.
  `SetupLobbyConnection` hosting numbers the players from 6 (docs/discoveries.md); its message's writes past 0x21
  bytes, a joiner with no done routine, more than ten modem names, a negative modem number and a protocol not listed
  for `SetCurrentConnection` are guarded (docs/fixes.md).

`tests/differential/test_session_lobby.py` runs them against the original (20 games: every function at random, and
`SetupLobbyConnection` hosting and joining with up to seven players, the lobby's and DirectPlay's failures, more than
six players); `tests/test_linkup_bounds.cpp` has the guards and the answers.

### Sessions, players and groups (N6)

`src/LinkUp/sessionmanager.cpp` (MC1-273) ports who is in the game, as LinkUp tracks it: the enumeration callbacks
(sessions, players, groups), the finds (`GetPlayer`, `GetGroup`, `GetPlayerNumber`, `FindMatchingSession`),
`CreatePlayer`, `HostSession`, `JoinSession`, `LockSession`, `LeaveSession`, the groups (create, add, remove, data),
`RemovePlayerWithID` and `RemovePlayerFromGame`, the session list (`ClearSessionList`, `GetSessions`), `GetPlayers`,
`EnumeratePlayers`, `GetGroups`, `ProcessSystemMessages` with `HandlePreSystemMessage` and `HandlePostSystemMessage`,
the player numbers (`GivePlayerAnID`), `AddPlayerOrGroup`, `PlayerOrGroupLeaving` (the server's successor),
`DeletePlayerOrGroup`, `StartGame`, `SwitchServers`, the system information message, `GetProfileData`, `GetStats`
and `OutputSessionManagerStats` (never called; preserved). The caller-id calls and the dial-up are N5's, called
through `sessionManagerHooks` until then; the guaranteed sends and `SendPlayersInGroupMessages` are N7's (below).

What the code does:

- **Player numbers** (0 to 5, +0x5d8) are what the game shows as the player's slot and chat color. The server gives
  each joiner the lowest free number (`GivePlayerAnID`: the numbers in use sorted, the first gap, else one past the
  last) and sends it a 0x21-byte message (0x1002): the six ids by number and the joiner's own number. From a lobby
  the numbers come from `newPlayerNumbers` (0x0080a660) instead.
- **The server's successor**: when the server leaves, the next is the first player in `playerOrder` (+0xb7c) whose
  number `GetPlayerNumber` finds active. `GetPlayerNumber` answers the first player with that number only, so an
  inactive one hides an active one with the same number. `SwitchServers` (the host handing over before the game)
  picks the player reporting the most memory, over 100,000 bytes (each player sends `GlobalMemoryStatus`'s physical
  memory when it joins: 0x100b).
- **Quirks kept**: a player enumerated twice leaks the second record (and the original leaves its critical section
  held); `GetGroups` for a session enumerates that session's players with the groups' callback; a group deleted is
  only taken off the list (the record stays); `DeletePlayerOrGroup` sets every `playerIds` slot that is not -1 to the
  deleted id; a joiner added before the ids are given (+0x138 clear) is kept in the list at +0x7c as well as the
  players, and stays there, freed, when it is deleted; `GetPlayer` finds no player whose id is in `playerIds`.
- **Memory**: `CreatePlayer` adds 900 messages of 0x200 bytes to the empty queue (460,800 bytes of LinkUp's
  1,900,000) every time it succeeds; neither `LeaveSession` nor the destructor frees them (the queue's destructor
  frees only its links). Hosting or joining a fourth game in one run exhausted LinkUp's heap: N8 guards it (see N8).
- `CreatePlayer`'s `DPNAME` leaves `dwFlags` as the stack had it; DirectPlay ignored it, the port's is 0.

The hooks that stood for N6 are gone: `chatHooks` (`localPlayerId`, `playerName`, `playerColorIndex`),
`gameListHooks`, `multiPlayerHooks` (`localPlayerId`, `getPlayerNumber`), `missionResultsHooks.playerFromNumber`,
`cameraHooks.sessionStats`, and N4's `sessionManagerHooks.leaveSession` and `getSessions`. Their callers read
MPlayer's manager through `networkSessionManager` (`src/network/multplyr.cpp`), which answers none outside a network
game (docs/fixes.md).

`tests/differential/test_session_players.py` makes managers on both sides and drives every function at random
(DirectPlay's calls, the N5/N7 calls and the system callback logged with their bytes; DirectPlay's `EnumPlayers`
reporting a player by a tail call into the callback), comparing the players, groups, sessions, ids and LinkUp's
globals after each call. `diff_logistics_controls` compares `GameList` with sessions, and the chat, interface,
mission results, camera and check-in tests read real managers on both sides (`tests/netsession.h`,
`tests/differential/netsession.py`). The guards are `tests/test_linkup_bounds.cpp`'s.

### Messages: the guaranteed layer (N7)

`src/LinkUp/sessionmanager.cpp` (MC1-274) ports sending and receiving: `SendMessageA` (DirectPlay's `Send`, cut at
0x200 bytes), `BroadcastMessage`, `SendMessageToServer`, the guaranteed sends to a player, a group and the server,
`SetupMessageSendCounts`, `SendMessageFromInfo`, the pre-id lists (`SendPreIDGuaranteedMessages`), `ProcessMessages`
with `ReceiveThread` (called from it: no thread), `RTProcessApplicationMessage`, `RTHandleNewGuaranteedMessage`,
`RTGetIDFromPlayerNumber`, `RTGetPlayer`, the resends (`UpdateGuaranteedMessages`, `UpdatePlayerGuaranteedMessages`),
`ProcessGuaranteedMessages`, `ProcessApplicationMessages`, `HandleApplicationMessage` (types 2, 3, 5 to 8, 0xa to 0xc),
pings and latencies (`SendPing` with its sort, `HandlePingUpdate`, `SendLatencyInfo`, `ProcessLatencyMessage`,
`TallyLatencies`), `SendPlayersInGroupMessages`, `GetPlayerListForGroup`, `BroadcastFile` and the file pieces.
`SendVerifies` (0x00751b70), `ShiftPointerArray` (0x00751d50) and `UpdateFilesToSend` (0x00752bc0) are never called
(no call, jump, pointer or address bytes in the exe): ported and preserved. So a file is announced and received, but
the sender never sends its pieces.

What the code does:

- **Each frame** (`ProcessMessages`): the server pings every 2 seconds (+0xb98); everything waiting is received, each
  sender's acknowledgements gathered (40 a frame at most: past that a guaranteed message is dropped unacknowledged and
  waits for its resend) and sent; the verify lists resent where due; the system messages handled; then the
  application's messages, and each sender's guaranteed ones in count order.
- **Resends**: a copy is resent when its player's resend time (+0x5e8, 1,500 ms) times its tries has passed since it
  was last sent: 1.5, then 3, then 4.5 seconds and so on. A sent copy whose send failed is dated one resend time
  early (from `timeGetTime`, against the counter's ticks, as the exe). A player whose oldest unacknowledged count is
  more than 127 behind its next is removed from the game (type 9). The receiver takes a count up to 127 ahead of the
  next it expects and holds it until the gap fills.
- **Where it gives way**: a player is dropped when one copy goes unacknowledged while 127 more go out. The tries
  come at 0, 1.5, 4.5, 9, 15 and 22.5 seconds. At ten messages a second to a player, the window is 12.7 seconds, so
  four failed tries drop the player: about 1 in 10,000 copies at 5% loss each way. The loopback test ran at that pace
  until MC1-281, because its host sends each player two copies a round (one direct, one to the group), and it failed
  about once in 12 runs: the host dropped a joiner, stopped resending to it (resends need the player active, +0x5e4),
  and its last copies stayed unacknowledged. At five a second (the test's pace since), the window is 25.4 seconds and
  six tries fit. At 20% loss even that pace drops players in most runs. The exe's numbers stay (Open).
- **Pings**: the server sends the other players' numbers sorted by average latency (type 10, VC6's qsort); the
  others keep them as `playerOrder`, the server's successors. Latencies are each player's last five round trips.
- **Files**: the begin (type 7) names the file and its folder under `HomeDirectory`; the pieces (type 8) end with a
  zero byte; the receiver tells the file callback (+0x128) when one is complete.
- **The transport**: ENet's packet throttle is held at full for every peer (`net_enet.cpp`), or ENet itself threw
  away LinkUp's unreliable datagrams whenever the round trip varied (under load: hundreds of resends a run and
  players dropped at 5% loss). LinkUp's own resends are the only loss control.

`multiPlayerHooks.sendMessageToServerGuaranteed` is gone: `MultiPlayer::sendPlayerCheckIn` calls the manager.

`tests/differential/test_session_messages.py` makes managers with players, numbers and groups on both sides and calls
every N7 function at random, with DirectPlay's `Send` logged byte for byte and its `Receive` answering an inbox of the
other players' messages (guaranteed ones near the expected counts, acknowledgements of what was sent, the id message,
pings, removals, file begins and pieces), the clocks moved on; it compares every verify list, the incoming messages,
the six verify buffers, the four message lists, the files received and the counters (32 calls, about 20,000 checks).
`dpobject_guaranteed_messages_under_loss` (`tests/test_dpobject.cpp`) hosts and joins three managers over ENet on
loopback with N1's loss shim at 5%, sends 100 numbered guaranteed messages from each to each and the host's 100 to
everyone, and checks all 800 arrive once and in order with every copy acknowledged. The guards are
`tests/test_linkup_bounds.cpp`'s.

### MultiPlayer's life and session (N8)

`src/network/multplyr.cpp` (MC1-275) ports `MultiPlayer`'s game side of a session: new and delete (from the system
heap) with `destroy`, the three `init`s (the one from a FIT file, 0x006053f0, sits only in slot 0 of the vtable
0x0077a3c8, its one copy in the exe, and no call through the slot was found), the update frequencies from
`prefs.cfg`, the start-up parameters, `connectInternet` (0x00606200) and `sendToHost` (0x00606620) and
`resetForNewGame` (0x00608fe0) (never called: none of the three addresses is in the exe's bytes or its disassembly;
ported and preserved), `createSession`, `joinSession`, `leaveSession`, `setupLobbyGame`, `setServer`, the system
handlers (`handleSysCreatePlayer`, `handleSysAddPlayerToGroup`, `handleAppNewServer`), `playerLeftGame` with the
server's take-over of the movers, `handleLocalPlayerRemoved` and `LostConnectionDialogExit`, the three callbacks
(system, application, files), `ShowConnectStatus` and `DestroyConnectStatusWindow`, the counts and teams
(`numPlayers`, `playersOnHomeTeam`, `allPlayersCheckedIn`). `userInit` makes MPlayer and deletes it when no lobby
launched the game (as the exe); `userDestroy`, `killTheGame` and `Mission::EndScenario` delete it.

Retired: `userInit`'s MultiPlayer FIX row; `missionHooks.setupLobbyGame` and `deleteMultiPlayer`;
`missionResultsHooks.leaveSession`; `logMainHooks.leaveSession`; `briefingScreenHooks.homeTeamCount`, `team` and
`localPlayerName` (the briefing screen reads MPlayer: `networkTeam`, `networkHomeTeamCount`,
`networkLocalPlayerName`); `AblGameState`'s `isServer`.

**Stand-ins kept** (`multiPlayerHooks` in `multplyr.h`, each "stands for" its address): they are test seams for code
not ported yet, not fixes, and null does nothing.

| Hook | Retired by |
|---|---|
| `handleAppChat`, `sendChat`, `sendPlayerSetup`, `sendStartScenario` and the N9 handlers | N9 (MC1-276): now seams that default to the ported functions |
| `sendPlayerArtillery`, `handleAppPlayerOrder`, `handleAppPlayerMoverGroup`, `handleAppPlayerArtillery`, `handleAppMoverUpdate`, `handleAppTurretUpdate`, `handleAppMoverWeaponFireUpdate`, `handleAppTurretWeaponFireUpdate`, `handleAppMoverCriticalHitUpdate` | N10 (MC1-277): now seams that default to the ported functions |
| `handleAppWeaponHitUpdate`, `handleAppWorldStateUpdate`, `sendWorldStateUpdate`, `sendWeaponHitUpdate` (the last two added by N10, for `updateClients`) | N11 (MC1-278): now seams that default to the ported functions |
| `handleDeployForceMessage`, `handleRemoveForceMessage`, `handlePrepareScenarioMessage`, `handleLostPlayer` (Logistics) | M2b (milestone 4, not filed yet) |
| `someoneCheckedIn`, `assignPlayer`, `setTeam1RP`, `setTeam2RP`, `setTeamTechBase`, `fileReport`, `loadMission` | M3b (MC1-287): now seams that default to the session screen's ported functions (`logSomeoneCheckedIn`, `logAssignPlayer` and the rest in `logsession.cpp`; no screen: nothing) |
| `cancelBool` (`CancelBool` 0x006fe430) | M3b (MC1-287): now a seam that defaults to the ported `CancelBool` (`logmulti.cpp`) |
| `sessionScreenSlot40` (the session screen's vtable slot 0x40, `draw` 0x0070dbe0) | M3 (MC1-286): now a seam that defaults to the ported `draw` |
| `sessionScreenHooks.cancelToMPlayer`, `cancelToSession` (and `logDlgHooks.cancelToMPlayer`) | M1b (MC1-288): retired; `CancelToMPlayer` and `CancelToSession` are the ported functions in `logmain.cpp` |
| `sessionScreenHooks.assignPlayer`, `cancelMission`, `controlsOn`, `controlsOff`, `someoneCheckedIn`, `setPlayerId`, `screenSwitch`, `loadMission`, `startMission`, `drawRoutine` | M3b (MC1-287): retired; the screen calls its own ported functions and hands its buttons and its paint the ported routines (`LoadMissionCallback`, `StartMissionCallback`, `lScreenSwitchEventHandler`, `SessionScreenDrawRoutine`) |
| `sessionScreenHooks.sendPing` (`logsession.h`): stands for `SessionManager::SendPing` 0x00752f80, a test seam only (null: the real call); stays | none |

`multiPlayerHooks.deleteMultiPlayer` is a test seam only: null runs `destroy` and delete.

What the code does:

- **A removed player** (type 9, sent by a server when a player falls 127 messages behind): `ProcessApplicationMessages`
  hands it to `handleLocalPlayerRemoved` and answers -1 with it still at the head of the list. The handler leaves the
  session, which zeroes the manager's local id, and `ProcessMessages` returns at once without a local id, so the
  message is never handled again; the next game's `CreatePlayer` starts afresh. Between missions the screens go back to
  the main screen; the dialog's OK runs `LostConnectionDialogExit`, which deletes MPlayer (or ends the game when a
  lobby launched it).
- **The heap**: the connect screen's Cancel leaves the session but keeps MPlayer and its manager, and every
  `CreatePlayer` adds 900 messages (460,800 bytes) that `LeaveSession` keeps. On the fourth host or join in one run
  LinkUp's heap (1,900,000 bytes) ran out and the next message's buffer was null. The port stops adding messages while
  less than 256 KB is left, so the queue stays at about 2,700 (FIX (A)).
- **A lost player**: `playerLeftGame` counts the LAN players down, ends the mission when too few are left, shows a
  dialog on the session screen and file screen ("%s %s": the name and string 0x35f, or 0x365 from a lobby, gone after
  15 seconds), and passes the server on to the next in `playerOrder`; a new server puts the roster's movers under its
  AI.

`tests/differential/test_multiplayer.py` runs 24 games against the original (hosting, joining, players arriving and
leaving, every handler and callback, the inits from FIT files, lost connections), comparing MultiPlayer's fields, the
world it touches and every call it makes (about 13,800 checks). `tests/test_dpobject.cpp` hosts one MultiPlayer eight
times over loopback (the heap) and joins one with `--join`'s address to a host that removes it (type 9 handled once, a
chat sent after it never handled, the host sees it go). `tests/test_gui.cpp` `gui_multiplayer_dialogs` shows the
dialogs on a real `ReusableDialog`; the guards are `tests/test_multiplayer_bounds.cpp`'s.

### The pre-game messages (N9)

`src/network/multplyr.cpp` (MC1-276) ports the messages of the lobby and the briefing: the senders `sendChat`,
`sendPlayerSetup`, `sendStartPlanning`, `sendReadyForBattle`, `sendPrepareScenario`, `sendStartScenario`,
`sendEndScenario` and `sendFileInquiry`; the handlers of chat (0xd), check-in (0xf), player setup (0x10), check-in
receipt (0x11), start planning (0x13), start and end the scenario (0x14, 0x15), player update (0x22), ready for battle
(0x24), file inquiry and report (0x25, 0x26), load mission (0x27), start (0x28), join team (0x29), switch screen
(0x2a), resource points (0x2b) and techbase (0x2c); `getCheckSum`; and the debug pair `TestMsgCallback` and
`SendAndReceiveTestMessages` (Asystem.cpp's: an endless send-and-receive loop of type 0x64 that only Escape ends, an
assert "User exited"; called by `StartMultiplayerGame` 0x006106a0, ported in N12). In the rebuild Escape can't reach these waits: they run before the window exists, and SDL has no keyboard without one (docs/fixes.md, `asyncKeyState`); a waiting `-network` start is ended from its terminal (Ctrl+C) or by closing it. Never called, ported and
preserved: `sendPlayerCheckInReceipt` (0x006069c0), `sendFile` (0x00608420) and `updateServer` (0x00608610): none of
the three addresses is in the exe's bytes or its disassembly. `ABLi_getDebugger` was marked never called; the exe
calls it from 34 places, these handlers among them, and the mark is gone.

The handlers and four senders stay as seams in `multiPlayerHooks`, defaulting to the ported functions (the N8 test
stands in for them); `chatHooks.sendChat`, `briefingScreenHooks.sendReadyForBattle` and `sendChat` and
`scenarioHooks.sendEndScenario` default to MPlayer's senders (`networkSendChat`, `networkSendReadyForBattle`,
`networkSendEndScenario`). `handleAppStart` and `handleAppSwitchScreen` reach the ported `aSystem::RemoveTimer`,
`SoundSystem::playBettySample` and Logistics' `setUpSessionScreen`, `loadCampaign` and `setUpBriefingScreen` through
seams of the same kind.

**Stand-ins added** (`multiPlayerHooks`, null does nothing): `setPlayerStatus` (`MPPlayerLights::setPlayerStatus`
0x00700330, the lights at Logistics +0x04) and `initializeMultiplayer` (`Logistics::initializeMultiplayer` 0x006f05a0),
retired by M2b; `assignPlayer`, `setTeam1RP`, `setTeam2RP`, `setTeamTechBase`, `fileReport` and `loadMission`
(`SessionScreen` 0x0070e6b0, 0x0070ec40, 0x0070ec80, 0x0070fec0, 0x0070f040, 0x0070f290) are now seams defaulting to the ported functions (M3b, MC1-287);
`sessionScreenSlot40` (the session screen's vtable slot 0x40, `draw`) was retired by M3 (MC1-286). `asyncKeyState` stands for `GetAsyncKeyState` (null: no key
down).

What the code does:

- **Check-in**: each player sends its number and team (0xf); the server notes the sender's id at `checkedIn[number]`
  and, when every active player has checked in, sends start scenario to all and to itself. The check-in receipt (0x11)
  does the same with start planning; nothing sends it. Ready for battle (0x24) has the host (`isHost`, +0x2ec) collect
  the numbers again and send prepare scenario (0x23) when all are in. Each check-in and ready lights the sender's lamp
  on the session screen (status 2).
- **Start scenario** (0x14): the check-in ids (one a player), a byte per roster mover (bit 0 its pilot's +0x38) at
  +0x20, and a text at +0x38 that the ABL debugger prints. Each player gives every scenario part whose commander is a
  player that player's id (the mover's +0x1d0) and name (+0x1d4), and the pilots their bit; the mission is held
  (+0x3d0) and `scenarioPrepared` cleared.
- **Player setup** (0x10): the server's groups (all, clan, Inner Sphere at +8, +0xc, +0x10); the player joins its
  team's group and the all-players group, and its team target and enemy group follow its team.
- **Files**: a file inquiry (0x25, to the all-players group) asks each player for a mission file by name; the answer
  (0x26) carries the file's "checksum", which is its first four bytes read as a number, and the session screen hears
  whether it is 0.

`tests/differential/test_multiplayer_pregame.py` runs 24 games against the original: every sender and handler on random
bodies, the application callback on the pre-game kinds, `getCheckSum` on files of 0 to 8 bytes, with the manager both
before and after it has its id, comparing the messages' bytes sent through DirectPlay, the stand-ins' calls, MultiPlayer
and the pilots (about 13,000 checks). The guards are `tests/test_multiplayer_bounds.cpp`'s.

### The orders and the units' states (N10)

`src/network/multplyr.cpp` (MC1-277) ports what runs during a network mission: the rosters (`addToLocalMovers`
0x00605960, `addToMoverRoster` 0x006059c0, `addToPlayerMoverRoster` 0x00605a20), `processReceiveList` 0x006065e0, the
senders `sendPlayerOrder` 0x00607220, `sendPlayerMoverGroup` 0x00607550, `sendPlayerArtillery` 0x006076b0,
`sendMoverUpdate` 0x00607840, `sendTurretUpdate` 0x00607a30, `sendMoverWeaponFireUpdate` 0x00607c00,
`sendTurretWeaponFireUpdate` 0x00607d90, `sendMoverCriticalHitUpdate` 0x00607f70 and `updateClients` 0x00608510, and
the handlers of messages 0x16 to 0x1d (section 3's table). `src/Object/warrior.cpp` gains the two the mover update
handler reaches: `compareTacOrderId` 0x006a2a10 (an order id's order, with the wrap from 0xff to 0) and
`MechWarrior::updateClientOrderQueue` 0x006a2a50 (a client drops the queued orders the server has carried out). The
MultiPlayer words they use are named: `numLocalMovers` (+0x28), `localMovers` (+0x34, 12; the camera's first, which
`Scenario::initFinish` follows), `nextMoverUpdate` (+0x414), `moverUpdateNumber` (+0x41c, 16 bits), `nextTurretUpdate`
(+0x420), `turretUpdateNumber` (+0x428) and `nextWorldStateUpdate` (+0x430).

`parserHooks.sendPlayerOrder` and `sendPlayerMoverGroup`, `multiPlayerHooks.sendPlayerArtillery` and
`scenarioHooks.processReceiveList`, `updateClients`, `addToMoverRoster`, `addToPlayerMoverRoster` and
`addToLocalMovers` now default to MPlayer's functions (`networkSendPlayerOrder` and the others); the eight handlers
stay as seams defaulting to the ported ones. Every caller of these is inside a network game (`inNetworkGame`, MPlayer
set, or the scenario's `network`), so a single-player mission doesn't reach them. The handlers reach the terrain's
elevation, `MoverGroup::calcJumpGoals` 0x00667a60, `MoverGroup::handleTacticalOrder` 0x00667f40, `CallArtillery`
0x0064dda0, `Commander::setGroup` 0x00658470 and `ObjectQueue::findObjectFromPart` 0x0068e720 through test seams of
the same kind. Stand-ins added for `sendWorldStateUpdate` 0x00608270 and `sendWeaponHitUpdate` 0x00608160, which
`updateClients` calls, were retired by N11 (MC1-278): they are seams defaulting to the ported functions.

What the code does:

- **Orders** (0x16): a client's order goes to the server only: the sender (+8), flags (+9: bit 0 "sort", bit
  `1 << (group + 1)` for each of its groups, 0x20 a jump), the way point's x and y for a move or jump to a place (+0xa,
  +0xe; other orders leave the buffer's old bytes), and `TacticalOrder::pack`'s two words (+0x12, +0x16). Each unit
  named gets its pilot's next order id and, for a "stop" (0xb), an emptied queue. The server unpacks it, takes the
  elevation, turns an attack with a jump (attack kind 1) and a jump at a unit (5) into a jump to a place (4) at the
  target's position, spreads the jumpers' goals (`calcJumpGoals`, up to 72), and gives the order to each unit and each
  group. The sort test reads bit 0x10 (`0x00602a0d`), not the sender's bit 0: bit 0x10 is the fourth group's.
- **Mover groups** (0x17): the sender, the group number and a 16-bit word: 12 bits of the commander's movers and the
  point mover's place; the others call `Commander::setGroup`.
- **Artillery** (0x18): the strike's place and `ArtilleryChunk`'s word; the server calls the strike.
- **Mover states** (0x19, every `moverUpdateFrequency`): a 16-bit number, then each roster mover's move word, status
  word and its pilot's order id byte; broadcast and not guaranteed, so a client drops one older than the newest it
  has. **Turret states** (0x1a): a byte for each turret's target: its roster place for a mover (classes 2, 3, 4, 8),
  its part id less 0x80248 for anything else, 0xff for none or asleep. The client reads the byte as a signed place in
  MultiPlayer's words from +0x64 (`0x0060352b`): 0 to 23 the roster, then the commanders' rows, then the turrets; the
  branch for 0x80 and up (`cmp edx, 0x80` at `0x00603511`) is never taken: the byte was sign-extended first (`movsx`, `0x0060350d`).
- **Weapon fire** (0x1b, 0x1c) and **critical hits** (0x1d), every `worldStateUpdateFrequency`: the movers' chunks of
  list 0 (the first mover and a count, then each mover's count and the words or bytes), at most 0x77 words a message
  for the fire; the clients add them to list 1.
- `updateClients` (the server, each frame once the mission is held): the world state, the fire, the hits and the
  critical hits when their time is up, the mover and turret states when theirs is.

`tests/differential/test_multiplayer_orders.py` runs 16 games against the original with 24 movers and their pilots,
16 turrets, other objects and 6 commanders with 4 groups each: every function above on random rosters, orders and
bodies, the handlers directly and through the application callback, comparing the messages' bytes, the calls made
(the movers' order, chunk and state calls, the groups' orders, `setGroup`, the jump goals, the strikes), MultiPlayer,
the rosters, the movers' chunk lists and their pilots' order ids and queues (about 25,000 checks).

**The commanders' rows and the turrets** (MC1-282): MultiPlayer has six rows of 12 movers at +0xc4, one a player,
and the turret roster right after them at +0x1e4. The code that reads and adds to the rows takes any number: rows 6
to 10 are the turret roster's first 60 places (`commanderSlot`). `addToPlayerMoverRoster` for a commander of 6 or
more (a scenario part's commander) puts the mover in the turret roster's first empty place among them, and
`TacticalOrder::getGroup` and the turret update's target bytes read them back from there. The port keeps this. An order to a point
(0x11) is only sent there: its unpack asks the terrain, which `TacticalOrder`'s own tests cover. The guards are
`tests/test_multiplayer_bounds.cpp`'s.

### The hits and the world's state (N11)

MC1-278 ports `WorldStateChunk` (its `operator new` and `delete`, the five builders, `pack`, `unpack`, `equalTo`),
MultiPlayer's world state list (`addWorldStateChunk` and the five adders, `grabWorldStateChunks`), `grabWeaponHitChunks`,
`sendWeaponHitUpdate`, `sendWorldStateUpdate` and the two handlers, in `src/network/multplyr.cpp`. MultiPlayer's
world state list is named: `numWorldStateChunks` (+0x143c) and `worldStateChunks` (+0x1440, 0x400 words), and
`WorldStateChunkTally` (0x007a9e34, ten counts by type, emptied with each message). The Object hooks
(`artilleryHooks.addArtilleryChunk` and `addMineChunk`, `trainHooks.addMineChunk`, `fireHooks.addLightOnFireChunk`,
`warriorHooks.addPilotKillStat`) and `ablGameState.addMissionScriptMessageChunk` now default to MPlayer's adders
(`networkAddMineChunk` and the others, nothing with no MPlayer); `multiPlayerHooks`' two senders and two handlers
are seams defaulting to the ported ones. The handlers reach `CreateExplosion`, the four `lightOnFire`,
`Scenario::handleMultiplayMessage`, `MechWarrior::radioMessage` and `DoRefit` through test seams of the same kind
(`lightOnFire` one seam choosing by the object's class).

A world state chunk (0x1e bytes) packs into one word, its type in the low 4 bits:

| Type | What | Packed above the type |
|---|---|---|
| 0 | a mine: its cell's row and column, its team (0 to 2), its state (0 to 3; 3 plus the explosion's kind 0 to 2: 4 and 5 explode) | column (10 bits), row (10), state (3), team (**1**) |
| 1 | a terrain object lit: its part id as block, vertex and item, the seconds (0 to 255) | item (3), vertex (9), block (8), seconds (**6**, from bit 24; the pack puts all 8 there) |
| 2 to 7 | an artillery strike: the commander (the type less 2), the strike's kind (0 to 7), its cell, its seconds (-1 to 30) | column (10), row (10), seconds plus 1 (5), kind (3) |
| 8 | a mission script message: code (0 to 255) and parameter (-32000 to 32000) | code (8), parameter plus 32000 (16) |
| 9 | a pilot's kill: the mover's roster place and the kill's class (0 to 7) | class (3), place (5) |

`addWorldStateChunk` packs the chunk, unpacks the word into a fresh chunk and compares the two: a team of 2 or a fire
of more than 63 seconds comes back different, and the original stops the game ("WorldState Chunks don't match").
The port keeps this. The server sends the list every `worldStateUpdateFrequency` (`updateClients`): all of it in one
message (the count a byte: past 255 chunks the clients read the count less 256; past 125 the message is over 0x200
bytes, which asserts with the ten tallies, after `DebugMissionScriptMessages`), then empties the list, the tallies
and the script messages' count. A client (not the server, in a mission of two or more) marks the mine on its map
tile (two bits at 13 for team 1, at 11 for the others, the state capped at 3) and explodes the 4s and 5s,
lights the object (a building, tree, wall or tree building; anything else stops the game), calls the strike, hands
the script message to the scenario, or counts the kill on the unit's pilot and radios it when the pilot is on the
home team.

The weapon hits (`sendWeaponHitUpdate`) go out in messages of up to 0x7d words until the list is empty. A client
unpacks each (`WeaponHitChunk`): a hit goes to the unit's `handleWeaponHit` (the roster place for a mover, the part
for a terrain object or a train car, the entry angle one of 0, 180, -90, 90), a refit to `DoRefit` with the damage as
its points. The refit's "ammunition only" flag is the damage being -6 (`cmp [ebp-0x18], 0xc0c00000` at `0x00603a17`),
which the chunk can't carry (`WeaponHitChunk::unpack` makes it 10 bits times 0.25, `0x006642bd`): it is never set.

`tests/differential/test_multiplayer_world.py` runs test_multiplayer_orders.py's games with N11's calls (the adders,
the grabs, the senders, `updateClients`, both handlers directly and through the application callback) against the
original, comparing the messages' bytes, the calls made, both lists and the tallies, the map's tiles and the pilots'
kill tallies (about 74,000 checks). The guards are `tests/test_multiplayer_bounds.cpp`'s.

### Two rebuilds play (N12)

`tests/test_window.cpp`'s `mcg_network_game_two_rebuilds` starts two `mcg`s on this machine's loopback, headless
and silent: one `--host`, one `--join 127.0.0.1`, each with a script (`docs/testing.md`, "Scripts that wait"). Both
go through the real menus: MULTIPLAYER, NETWORK, the TCP/IP notice; the host makes a game and the joiner picks it
from the list once it shows (`wait games 1`); the host takes the ready room's GO, puts both players on teams, loads
Arena (no time limit; the other maps' 1200 seconds are too long for a test) and begins planning. Each buys a mech
and a pilot, fits them in the mech bay, drops the mech in the briefing and begins the mission. Once both are in the
mission (state 7), the joiner leaves through Escape and "Exit multiplayer?"; the host's `playerLeftGame` ends the
game, both reach the results (state 6), take NEXT MISSION back to the main menu and quit there. The test checks both
reach two players, the mission, the results and the main menu with no session, and that neither asserts or times out.

What the run found in the rebuild's own seams, both stand-ins left from before the mission was reached over the
network: `campaignHooks.mpResourceText` was unset, so the host's load of the network campaign called through 0
(now `logMpResourceText`, the session screen's team points); and `scenarioHooks.timeGetTime` was unset, so
`MissionStartTime` stayed 0 and ten seconds in the game stopped with "runningTime is not working...why?" (now a
steady millisecond clock). `briefingScreenHooks.showSessionScreen` and `removeLobbyTimers` (the network briefing's chat
window and the lobby timers, `logbri.cpp`) were null too; MC1-298 defaults them, and the run turns the briefing to its
mission page and back.

Units moving and firing between the two are covered by `mcg_network_battle_two_rebuilds` (MC1-299, its own port, so it can
run beside the other). Two things it found, both kept:

- **The joiner's last picture lags the host's (MC1-357).** The server's `Scenario::run` (0x007368b0) runs the mission
  script, and when the script returns a result sends it (`sendEndScenario` 0x00607150, guaranteed) and then calls
  `updateClients` (0x00608510), which sends the hits (`sendWeaponHitUpdate` 0x00608160) and the mech states
  (`sendMoverUpdate` 0x00607840) only when their timers (`nextWorldStateUpdate` +0x430, 0.75 s; `nextMoverUpdate` +0x414,
  0.33 s, both from `initUpdateFrequencies` 0x00605110) are up. The client's `Scenario::run` takes the result
  from `handleAppEndScenario` (0x00602590, MPlayer +0x3d4), and `playScenario` (0x00729ae0) stops calling it once the result
  is nonzero, so the receive list isn't read again: a hit or a state still to come is never applied. On the joiner the
  mech that lost is therefore sometimes a hit short and not yet disabled (seen: 16 structure lost against the host's 20,
  status 0 against 1), never ahead of the host's. The test asserts both sides agree on the result and that the joiner is
  never ahead (armor, structure, status).
- **Ports for two runs at once.** `--net-port N` takes N and N + 1, so two runs need ports at least 2 apart.

`multiplayer_receive_fuzz` (`tests/test_multiplayer_bounds.cpp`) hands every message kind, random or cut short in
LinkUp's 0x200-byte buffer, to `MultiPlayerApplicationCallback` in a mission with a full roster and turrets, as
server and client, under the address sanitizer. It found one more of the original's reads past its objects: an order
naming a commander's place that holds a turret (rows 6 to 10 are the turret roster's) sorts and orders the turret as
a mover (`docs/fixes.md`, `handleAppPlayerOrder`).

`StartMultiplayerGame` (0x006106a0, the command line's `-network`) is ported: it opens the mission's `[Multiplayer]`
block, makes the MultiPlayer, and when not lobbied hosts (waiting for the players, Escape gives up) or joins (Escape
gives up), then waits for its player number and runs `SendAndReceiveTestMessages`. `BackToSession` (0x006fe450) and
`BackToSessionBool` (0x006fe460) set up the session screen; no pointer to either is in the exe: never called;
preserved.

## 3. The game's messages

`MultiPlayerApplicationCallback` (0x006046a0) handles each message by its type. All but 0x19, 0x1a and 0x22 are
guaranteed. "Group" is `SendMessageToGroupGuaranteed` (0: all players), "server" is
`SendMessageToServerGuaranteed`, "player" is `SendMessageToPlayerGuaranteed`.

| Type | Message | Sender (size in bytes, with the header) | Route | Handler |
|---|---|---|---|---|
| 0xd | chat | `MultiPlayer::sendChat` 0x00606690 (text + 10) | group or a player | `MPlayer` +0x408, which is `handleAppChat` 0x00601df0 |
| 0xf | check in | `sendPlayerCheckIn` 0x006067d0 (10); `sendReadyForBattle` also writes it | server | `handleAppPlayerCheckIn` 0x00601ea0 |
| 0x10 | player setup | `sendPlayerSetup` 0x006068b0 (0x14) | group, or one player | `handleAppPlayerSetup` 0x00601f90 |
| 0x11 | check-in receipt | `sendPlayerCheckInReceipt` 0x006069c0 (0xc) | server | `handleAppPlayerCheckInReceipt` 0x006020f0 |
| 0x13 | start planning | `sendStartPlanning` 0x00606a70 (8) | group | `handleAppStartPlanning` 0x00602190 |
| 0x14 | start the scenario | `sendStartScenario` 0x00606f70 | group | `handleAppStartScenario` 0x006023b0 |
| 0x15 | end the scenario | `sendEndScenario` 0x00607150 (0xc) | group | `handleAppEndScenario` 0x00602590 |
| 0x16 | a player's order | `sendPlayerOrder` 0x00607220 (0x1a) | server | `handleAppPlayerOrder` 0x006025b0 (2.2 KB) |
| 0x17 | a mover group | `sendPlayerMoverGroup` 0x00607550 (0xc) | group | `handleAppPlayerMoverGroup` 0x00603040 |
| 0x18 | artillery | `sendPlayerArtillery` 0x006076b0 (0x14) | group | `handleAppPlayerArtillery` 0x006031a0 |
| 0x19 | mover states | `sendMoverUpdate` 0x00607840 (counted) | broadcast, not guaranteed | `handleAppMoverUpdate` 0x00603270 |
| 0x1a | turret states | `sendTurretUpdate` 0x00607a30 (counted) | broadcast, not guaranteed | `handleAppTurretUpdate` 0x00603440 |
| 0x1b | mover weapon fire | `sendMoverWeaponFireUpdate` 0x00607c00 (counted) | group | `handleAppMoverWeaponFireUpdate` 0x00603590 |
| 0x1c | turret weapon fire | `sendTurretWeaponFireUpdate` 0x00607d90 (counted) | group | `handleAppTurretWeaponFireUpdate` 0x00603650 |
| 0x1d | critical hits | `sendMoverCriticalHitUpdate` 0x00607f70 (counted) | group | `handleAppMoverCriticalHitUpdate` 0x00603730 |
| 0x1e | weapon hits | `sendWeaponHitUpdate` 0x00608160 (counted) | group | `handleAppWeaponHitUpdate` 0x006038a0 |
| 0x1f | world state (mines, fires, artillery, script messages, kill stats) | `sendWorldStateUpdate` 0x00608270 (counted; `WorldStateChunk::pack`) | group | `handleAppWorldStateUpdate` 0x00603b20 |
| 0x20 | deploy a force (a mech or a vehicle) | `Logistics::SendAddMechMessage` 0x006fe1c0, `SendAddVehicleMessage` 0x006fe330 (count * 2 + 0xd) | group | `Logistics::HandleDeployForceMessage` |
| 0x21 | remove a force | `Logistics::SendRemoveForceMessage` 0x006fe160 (10) | group | `Logistics::HandleRemoveForceMessage` |
| 0x22 | player update | `MultiPlayer::updateServer` 0x00608610 (6) | server, not guaranteed | `handleAppPlayerUpdate` 0x00603f80 |
| 0x23 | prepare the scenario | `sendPrepareScenario` 0x00606c50 (8) | group | inline: clears `MPlayer` +0x39c, `Logistics::handlePrepareScenarioMessage` |
| 0x24 | ready for battle | `sendReadyForBattle` 0x00606b60 (10) | group | `handleAppReadyForBattle` 0x006021b0 |
| 0x25 | file inquiry | `sendFileInquiry` 0x00608450 (name + 9) | the team group | `handleAppFileInquiry` 0x00604070 |
| 0x26 | file report | `handleAppFileInquiry` (name + 0xd) | the asking player | `handleAppFileReport` 0x00604160 |
| 0x27 | load the mission | `MPLoadWorkedCallback` 0x0070c5f0 | group | `handleAppLoadMission` 0x006041c0 |
| 0x28 | start | `StartMissionCallback` 0x0070c7d0 | group | `handleAppStart` 0x00604200 |
| 0x29 | join a team | `SessionScreen::assignPlayer` 0x0070e6b0 (0xe) | group | `handleAppJoinTeam` 0x00602260 |
| 0x2a | switch screen | `SessionScreen::activate` 0x0070e120 (0x10) | group | `handleAppSwitchScreen` 0x00602380 |
| 0x2b | resource points | no sender found by the header scan | | `handleAppRPUpdate` 0x006022b0 |
| 0x2c | techbase | `techTabRoutine` 0x0070c900, `SessionScreen::lockControls` 0x007102c0 (0x10) | group | `handleAppTechbaseChange` 0x00602330 |
| 0x2d | checked in to the session screen | `SessionScreen::activate` (8) | group | inline: `MPlayer` +0x3b4, `SessionScreen::someoneCheckedIn` |
| 0x64 | a test message | `SendAndReceiveTestMessages` 0x006105f0 (debug) | group | |

The senders in the logistics and the session screen are logistics stories M2b, M3 and M3b (`docs/logistics.md`).

## 4. The replacement

**The boundary is DirectPlay's interface, not LinkUp's.** MW3 replaced its network layer (zNetwork) whole, because
zNetwork leaned on DirectPlay's guaranteed delivery. MechCommander's LinkUp does its own, over unreliable datagrams,
so the faithful port keeps LinkUp and gives it what it asked of DirectPlay:

- **datagrams** up to 0x200 bytes, to a player or to all, **not guaranteed**: ENet's unsequenced, unreliable channel.
  LinkUp's own resends, acknowledgements and order then work as in the exe, and its timings (resend times, pings,
  latencies, server choice) measure the real link;
- **a name server**: the host gives player and group ids, and tells everyone of players and groups made, joined, left
  or destroyed, and of the session's description. These are DirectPlay's system messages (section 1's table), carried
  on ENet's reliable channel as MW3's transport already does (its `kPlayer`, `kGroupMade`, `kGroupAdd`, `kDesc`...);
- **sessions**: open as host or join, at most 6 players, locked at launch; the host may migrate (DPSESSION_MIGRATEHOST,
  a new host from the lowest id, as MW3's);
- **finding sessions**: a LAN broadcast and a direct `IP:port`, answered with the session's name, players, limit and
  password flag (EnumSessions' fields).

That is MW3's `EnetTransport` (its `host`, `join`, `create_player`, groups, `set_data`, `set_session_desc`,
`find_sessions`, `send`, `receive`), adapted (N1, MC1-268: `src/network/transport.h`, `src/frontend/sdl/net_enet.cpp`).
What changed from MW3's:

- **Sends are unreliable unless asked.** LinkUp's datagrams take ENet's unreliable channel; the reliable one carries
  only the name server's news. MW3's send-done event (its latency measure) is gone: LinkUp measures its own.
- **The session carries a password and DirectPlay's flags** (DPSESSIONDESC2's `lpszPassword`, `dwFlags`). A joiner
  sends the password with its hello, and the host refuses a wrong one, a full session, and a session with
  DPSESSION_NEWPLAYERSDISABLED (`LockSession`). MW3 locked a game by its fourth user word instead. The search's answer
  carries the flags and whether a password is needed; the password itself goes only to players in the session, so a
  new host after a migration can check joiners.
- **No system message to the player whose call made the change**, as DirectPlay: a group made, joined or left, data
  set or the session's description changed here applies here without an event; the others get one. MW3 told the
  maker too, because its lobby needed it.
- **Only the host's word counts** for the session's description, new players and kicks, and only the host may kick;
  a player's datagram must come over that player's own link. After a migration the players take the new host's word
  (the host is known by its id).
  MW3 believed any peer.
- **At most 6 players** (`FIDPSession`'s limit), checked when hosting, when changing the description and in the
  search's answers; the protocol's words are `MCGR?` and `MCGR!`, and the shim's variables `MCG_NET_LOSS` and
  `MCG_NET_DELAY`.
- **DPSYS_SESSIONLOST** (N4): a joined machine whose last link to another player drops without a goodbye loses the
  session: the transport clears its players and groups, closes, and sends DPSYS_SESSIONLOST. A player leaving says
  goodbye (ENet's disconnect data 1), so a host that leaves cleanly migrates instead; the host never loses its own
  session.

`--host` and `--join ADDR[:PORT]` are parsed by `net::parseNetStart` (N1) into `net::netStartOption` by `mcg` (N8).
`--host` does nothing more. With `--join`, a TCP/IP connection made with no address takes it (`DirectPlay3::InitializeConnection`,
FIX (A)): the connect screen's `DoTheTCPThang` (0x00703bc0) calls `ConnectTCP("")`, and nothing calls
`MultiPlayer::connectInternet`. The options reach play through the connect screen (M1b, MC1-288): the network button's `DoTheTCPThang`; a
straight-to-lobby start would be an upgrade in `src/upgrades`, off by default. A thin `DirectPlay3` object
(the slots of section 1, in a FIX (A) file) turns LinkUp's calls into the transport's and the transport's events into
DPSYS_ messages in LinkUp's receive buffers, so `SessionManager` keeps the exe's code paths.

### The transport's wire (N1)

One ENet host per machine (16 peers: 6 players and joins in progress), two channels: 0 reliable and ordered, 1
unreliable and unsequenced. Every frame starts with a kind byte; fields are little-endian, written by offset, not
as structs. A `str` or `bytes` is a u32 length and that many bytes. A `desc` is `str` name, `str` password, u32 flags,
u32 player limit, 4 × u32 user words.

| Kind | Frame | Sent | Fields after the kind |
|---|---|---|---|
| 1 | game | a player to a player, a group's members or all; channel 1, or 0 when guaranteed | u32 from, u32 to, LinkUp's datagram |
| 2 | hello | joiner to host | u32 protocol (1), `str` password |
| 3 | welcome | host to joiner | `desc`, u32 host id, u32 count, per player: u32 id, `str` short name, `str` long name, u32 IP, u16 port, `bytes` data; u32 count, per group: u32 id, `str` name, `bytes` data, u32 count, u32 member ids |
| 4 | create | joiner to host | `str` short name, `str` long name |
| 5 | id | host to joiner | u32 its id, u32 count, per player made since its welcome: u32 id, `str`, `str`, u32 IP, u16 port |
| 6 | player | host to the others | u32 id, `str`, `str`, u32 IP, u16 port |
| 7 | mesh | a new player to each other player, over its own link | u32 its id |
| 8 | group made | the maker to all | u32 id, `str` name |
| 9 | group gone | to all | u32 id |
| 10, 11 | group add, delete | to all | u32 group, u32 player |
| 12 | data | to all | u8 group (1) or player (0), u32 id, `bytes` data |
| 13 | kick | host to a player | (none) |
| 14 | refused | host to joiner | (none) |
| 15 | desc | host to the others | `desc` |

**Joining.** The joiner links to the host, sends hello, and waits up to 5 s for welcome or refused. Creating its
player sends create and waits up to 5 s for id (or refused, when two joiners were welcomed for the last place). It
then links to every other player, and each link's first frame is mesh. A frame for a player whose link is not up yet
waits on that player and goes when it is. A mesh that comes before the host's player frame holds the player unnamed
(not listed, no event) until the player frame names it. Group ids are 0x10000 × the maker's id plus a count, so
they need no word from the host and stay apart from player ids.

**The host leaving.** When the host's link goes, the lowest listed id left is the host. That machine starts hosting:
it answers hello and create, gives ids after the highest it knows, answers the LAN's search, and gets DPSYS_HOST.

**Trust.** Every frame is a peer's, so:
- a game frame counts only when its `from` is the player of the link it came over;
- welcome, id and refused count only from the link a join went out on, and a second welcome is dropped;
- player, desc and kick count only from the host's player, by id;
- mesh is dropped for a player already linked over another link;
- group and data frames count only from a player in the session;
- create counts only from a link with no player;
- a frame cut short is dropped whole;
- a joiner refuses a welcome that doesn't list the host.

**The search.** A probe is `MCGR?` padded with zeros to 128 bytes. A hosting machine answers it on its discovery
port (UDP 27941, bound while hosting) and on its game port, where it is taken before ENet reads the datagram. The
answer is `MCGR!`, u32 protocol, u16 game port, `str` name (at most 63 bytes), u32 players, u32 limit, u32 flags,
u8 password needed, 4 × u32 user words: at most 101 bytes. So a host is no use for amplifying traffic sent with a
forged source address:
- probes under 128 bytes get no answer, so no answer is larger than its probe;
- each source address gets at most 4 answers a second (the table of addresses drops quiet ones past 256).

The searcher sends a probe each second, to the LAN's broadcast address or to one address, and keeps the answers by
address. An answer is dropped when its protocol is another, its port is 0, its limit is 0 or above 6, or its
players are more than its limit. Its name is cut at its first NUL and at 63 bytes, and control characters show as `?`.

**The shim.** `NetOptions::loss` (or `MCG_NET_LOSS`) drops that share of the unreliable frames as they arrive;
`delay_ms` (or `MCG_NET_DELAY`) holds everything received that long before `receive` hands it up.

**Connections.** One provider, TCP/IP's, shown as "LAN / Internet". `isTCPAvailable` answers yes; `isIPXAvailable`
and `isModemAvailable` answer no, so the front end's IPX, modem and serial buttons are off as on a machine without
them (FIX (A)). The modem, serial, dial-up and caller-ID code is ported for preservation, and its DirectPlay and
registry calls answer "not available". `dpdialog.cpp` is ported and never called.

**The lobby launch.** `WasLaunchedFromLobby` answers no (no `DirectPlayLobbyCreateA`): `userInit` goes on as when no
lobby started it, and `launchedFromLobby` stays 0. `SetupLobbyConnection` is ported and unreachable. A `--join` on the
command line gives the connect screen its address (section 4).

**Ports.** MW3 uses UDP 27930 (game) and 27931 (discovery). MC's are UDP 27940 (game) and 27941 (discovery), so
both rebuilds can run on one machine (decision 718). Internet play needs the host's port forwarded; UPnP mapping, as in
MW3's piece 9c, is a later story.

**Against the original exe**: not possible. It would need DirectPlay 3's wire protocol reimplemented. Two rebuilds
play each other.

## 5. Payload hazards: 64-bit and byte order

The wire is little-endian x86 data laid out by offset. The port reads and writes each field by offset, and never casts
a struct onto a buffer.

- **Pointers.** `FIDPMessage` (0x28 bytes) holds its buffer's pointer at +0x18, and the receive lists hold
  `FIDPMessage` pointers. None goes on the wire; they become host pointers in our own structs (FIX (A), as the other
  heaps' records).
- **Player ids.** DirectPlay's DPIDs are 32 bits; ours stay 32 bits, 0 meaning all players and the system sender.
  LinkUp keeps both the id (`FIDPPlayer` +0x184) and the player number (+0x5d8, 0 to 5).
- **Sizes.** The counted messages (0x19 to 0x1f, 0x20) carry their counts. The exe trusts them; the port checks the
  size against the counts before reading, and drops a message that doesn't fit (a peer's message is untrusted).
- **The 0x200 cap.** `SendMessageA` truncates longer messages, as the exe does. `WorldStateChunk::pack` and the update
  builders size their messages under it. The truncation is kept and logged in the tests.
- **Timers.** `QueryPerformanceCounter` ticks and `TicksPerMS` set the resend and ping clocks. The port's counter
  keeps the exe's 32-bit wrap (the low part only is compared), counting microseconds (N7: in nanoseconds it wrapped
  every 4.3 seconds and a third resend never came).

## 6. Tests

- **Differential, as everywhere**: `SessionManager`'s and `MultiPlayer`'s functions against the exe in Unicorn, with
  DirectPlay's interface as a recording stub on the original's side (the slots of section 1) and the port's
  `DirectPlay3` object recording on its side. Compared: the calls and their arguments, every byte sent, the lists
  (players, groups, verify lists, the send counts), and the game's state the handlers change.
- **The protocol in one process**: two or more `SessionManager`s on an in-process loopback transport, with loss,
  delay and reordering. Checks: every guaranteed message arrives once and in order, a full verify list removes the
  player, the server moves when it leaves.
- **Two processes on this Mac's loopback**, headless and silent: one hosts, one finds it on the LAN and joins, both
  reach the session screen, launch a small mission, and end the game (N12). MC1-299 adds the battle: each side orders its mech to move, then to attack the other's, and both processes
  report the same places and the same armor lost (`mcg_network_battle_two_rebuilds`, on its own port).
- **The receive path fuzzed**: random and truncated messages never crash (N12).

## 7. The split

Sizes are the decompiled bytes, as in `docs/logistics.md` (at most about 12 KB each). Each story ports its functions
with their tests and retires the hooks named.

| # | Story | KB | Functions | Retires | After |
|---|---|---|---|---|---|
| N1 | The transport: MW3's `EnetTransport` adapted (unreliable datagrams, the name server, sessions of 6, LAN broadcast and direct address, host migration), an in-process loopback, the loss and lag shim, `--host` and `--join` | new code | | | |
| N2 | LinkUp's messages, lists and players: `FIDPMessage`, `FIDPMsgList`, the `FLinkedList` templates, `FIDPPlayer` (verify lists, send counts, latency, groups) | 7.8 | 42 | | |
| N3 | LinkUp's groups, sessions, protocols and file transfers: `FIDPGroup`, `FIDPSession`, `FIDPNetworkProtocol`, `FileTransferInfo`, the LinkUp heap | 6.4 | 36 | | N2 |
| N4 | `SessionManager`'s life and connections: the constructor, destructor and `destroy`, the DirectPlay object (our `DirectPlay3` over N1), the message queues, the connections (TCP/IP), `ReportError`, the global pointer | 6.7 | 22 | | N1, N3 |
| N5 | The connections that are gone, preserved: IPX, modem, serial, dial-up, caller ID, the lobby launch (`WasLaunchedFromLobby`, `SetupLobbyConnection`), `dpdialog.cpp`; the availability checks | 6.1 | 24 | `userInit`'s FIX row in part (`WasLaunchedFromLobby`) | N4 |
| N6 | Sessions, players and groups: host, join, find, lock, leave; create, enumerate, add and remove players and groups; the system messages (`HandlePre`/`PostSystemMessage`); the ids; the server switch; the stats | 11.6 | 41 | `chatHooks.localPlayerId`, `playerName`, `playerColorIndex`; `gameListHooks.sessions`, `findSession` (GameList then compared to the exe); `multiPlayerHooks.localPlayerId`, `getPlayerNumber`; `missionResultsHooks.playerFromNumber`; `cameraHooks.sessionStats` | N4 |
| N7 | Messages: send (to a player, a group, the server, all), the guaranteed layer (verifies, resends, order, pre-id messages), receive and process, pings and latencies, files | 12.0 | 34 | `multiPlayerHooks.sendMessageToServerGuaranteed` | N6 |
| N8 | `MultiPlayer`'s life and session: new and delete, the three `init`s, the update frequencies, the start-up parameters, create, join and leave the session, the callbacks, the system handlers, a lost player, the connect status window, the counts and teams | 11.2 | 38 | `userInit`'s MultiPlayer FIX row (MC1-191); `missionHooks.setupLobbyGame`, `deleteMultiPlayer`; `missionResultsHooks.leaveSession`; `logMainHooks.leaveSession` (MC1-266's); `briefingScreenHooks.homeTeamCount`, `team`, `localPlayerName`; `AblGameState`'s `isServer` | N7 |
| N9 | The pre-game messages: chat, check in and its receipt, player setup, start planning, ready for battle, prepare, start and end the scenario, files (inquiry, report, send), load mission, start, join team, switch screen, resource points, techbase, player update | 5.3 | 32 | `multiPlayerHooks.handleAppPlayerCheckIn`; `chatHooks.sendChat`; `briefingScreenHooks.sendChat`, `sendReadyForBattle`; `scenarioHooks.sendEndScenario` | N8 |
| N10 | In the mission, the orders and the units' states: orders, mover groups, artillery; mover and turret updates; weapon fire; critical hits; the rosters; `updateClients` | 9.0 | 22 | `parserHooks` `sendPlayerOrder`, `sendPlayerMoverGroup`; `multiPlayerHooks.sendPlayerArtillery`; `scenarioHooks.addToMoverRoster`, `addToPlayerMoverRoster`, `addToLocalMovers`, `updateClients`, `processReceiveList` | N8 |
| N11 | In the mission, the hits and the world: weapon hits, the world state chunks (mines, fires, artillery, script messages, kill stats), their queues | 6.3 | 24 | `artilleryHooks.addMineChunk`; `fireHooks.addLightOnFireChunk`; `trainHooks`' chunks; `AblGameState`'s `addMissionScriptMessageChunk`; the `sendWeaponHitChunk` FIX row's stand-in | N8 |
| N12 | Two rebuilds play: the two-process test through the front end and a mission, the fuzzing, UPnP when hosting (if wanted) | new code | | | N1 to N11, logistics M1b, M2, M2b, M3, M3b |

Together 82.4 KB in N2 to N11 (`multplyr.obj`'s templates go with N8, `TacticalOrder`'s copy with N10). N2 and N3 can run beside N1. N9,
N10 and N11 can run beside each other once N8 is in. The front end's network screens and the lobby are the logistics
stories M1b, M2, M2b, M3 and M3b; they wait on N6 and N8 for real sessions, and until then keep their hooks.

## Open

- Whether the guaranteed layer's timings need a floor or a cap on a fast LAN (LinkUp measured 1999's modems and LANs):
  kept as the exe has them (N7's loopback test shows them holding at 5% loss; see N7 for where they give way).
- MC1-219 (the ABL debugger's network callback) waits on N8.
