cmake_minimum_required(VERSION 3.21)
project(mcgre LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The player's copy the tests and tools read (git-ignored, never in the repo): -DMCG_GAME_DIR=... for another.
set(MCG_GAME_DIR "${CMAKE_SOURCE_DIR}/game" CACHE PATH "The MechCommander Gold copy the tests and tools read")

# The version mcg --version gives: git's describe (a tag, or the commit) and the commit count.
execute_process(COMMAND git describe --tags --match "mcg-v[0-9]*" --always --dirty WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                OUTPUT_VARIABLE MCG_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git rev-list --count HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                OUTPUT_VARIABLE MCG_BUILD_NUMBER OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT MCG_VERSION)
  set(MCG_VERSION "unknown")
endif()
# A release's tag, mcg-vX.Y.Z, given by tools/build_package.py: the version, stamped in the program for the launcher
# (src/build_info.cpp), and the same as the VERSION file's. Empty in any other build, which holds no stamp.
set(MCG_RELEASE_TAG "" CACHE STRING "The release's tag, mcg-vX.Y.Z (release packages set it)")
if(NOT MCG_RELEASE_TAG STREQUAL "")
  if(NOT MCG_RELEASE_TAG MATCHES "^mcg-v[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "MCG_RELEASE_TAG is a release's tag, mcg-vX.Y.Z, or empty: ${MCG_RELEASE_TAG}")
  endif()
  file(STRINGS "${CMAKE_SOURCE_DIR}/VERSION" MCG_VERSION_FILE LIMIT_COUNT 1)
  if(NOT MCG_RELEASE_TAG STREQUAL "mcg-v${MCG_VERSION_FILE}")
    message(FATAL_ERROR "${MCG_RELEASE_TAG} is not mcg-v${MCG_VERSION_FILE}, the VERSION file's")
  endif()
  set(MCG_VERSION "${MCG_RELEASE_TAG}")
endif()
if(NOT MCG_BUILD_NUMBER)
  set(MCG_BUILD_NUMBER 0)
endif()

option(MCG_TRIM_PATHS "Name source files relative to the tree in the program (packages)" OFF)
if(MCG_TRIM_PATHS)
  set(mcg_path_maps "${CMAKE_SOURCE_DIR}=mechcommander-re")
  if(MCG_SDL_SOURCE_DIR)
    list(APPEND mcg_path_maps "${MCG_SDL_SOURCE_DIR}=SDL")
  endif()
  list(APPEND mcg_path_maps "${CMAKE_BINARY_DIR}=build")
  foreach(path_map IN LISTS mcg_path_maps)
    string(REGEX REPLACE "=.*" "" from "${path_map}")
    if(MSVC)
      file(TO_NATIVE_PATH "${from}/" native_from)
      add_compile_options("/d1trimfile:${native_from}" "/d1trimfile:${from}/")
    else()
      add_compile_options("-ffile-prefix-map=${path_map}")
    endif()
  endforeach()
endif()

# SDL3: built here from its source when MCG_SDL_SOURCE_DIR is given (CI, packages: a pinned commit), shared;
# otherwise the system's (Homebrew, a distribution's package, a -devel zip found through SDL3_DIR).
set(MCG_SDL_SOURCE_DIR "" CACHE PATH "SDL3's source, built here as a shared library")
if(MCG_SDL_SOURCE_DIR)
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  add_subdirectory("${MCG_SDL_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/sdl3" EXCLUDE_FROM_ALL)
endif()
if(NOT TARGET SDL3::SDL3)
  find_package(SDL3 CONFIG QUIET)
endif()

# The setup kit's archive reader takes libarchive (with zlib and liblzma) when found: static, from the deps scripts
# (tools/deps/build_archive.sh, tools/windows/build_deps_archive.cmd: deps/archive); a development Mac may use
# Homebrew's. Without it the kit reads folders, drives, .iso, .cue and .nrg only, and no zip.
find_path(LIBARCHIVE_INCLUDE archive.h
          HINTS "${CMAKE_SOURCE_DIR}/deps/archive/include" /opt/homebrew/opt/libarchive/include /usr/local/opt/libarchive/include)
find_library(LIBARCHIVE_LIB NAMES archive archive_static
             HINTS "${CMAKE_SOURCE_DIR}/deps/archive/lib" /opt/homebrew/opt/libarchive/lib /usr/local/opt/libarchive/lib)
if(LIBARCHIVE_INCLUDE AND LIBARCHIVE_LIB)
  message(STATUS "libarchive: ${LIBARCHIVE_LIB}")
else()
  set(LIBARCHIVE_INCLUDE "")
  set(LIBARCHIVE_LIB "")
  message(STATUS "libarchive not found: the kit reads folders, drives, .iso, .cue and .nrg only")
endif()
set(REKIT_LIBARCHIVE_INCLUDE "${LIBARCHIVE_INCLUDE}" CACHE PATH "" FORCE)
set(REKIT_LIBARCHIVE_LIB "${LIBARCHIVE_LIB}" CACHE FILEPATH "" FORCE)

# The shared setup kit (extern/re-kit, a submodule; its DESIGN.md): finding the player's copy in a folder or
# an archive, and the launcher's contract (--status, --setup). Added after SDL so rekit_sdl is built on it.
if(NOT EXISTS "${CMAKE_SOURCE_DIR}/extern/re-kit/CMakeLists.txt")
  message(FATAL_ERROR "extern/re-kit is missing: git submodule update --init")
endif()
add_subdirectory(extern/re-kit "${CMAKE_BINARY_DIR}/re-kit")
if(WIN32 AND LIBARCHIVE_LIB MATCHES "\\.(a|lib)$")
  target_link_libraries(rekit PUBLIC bcrypt)  # a static libarchive's BCryptGenRandom
  target_link_libraries(rekit_core PUBLIC bcrypt)
endif()

# Our warnings, for our code only (set after SDL and the kit, which keep their own).
if(MSVC)
  add_compile_options(/W4 /utf-8 "$<$<COMPILE_LANGUAGE:CXX>:/EHsc>")
  # FIX (A): docs/fixes.md (/OPT:NOICF): the game compares function addresses; the Release link would fold
  # identical functions into one.
  add_link_options(/OPT:NOICF)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
  # The x87 never fuses a multiply and an add; clang does by default on arm64, which rounds differently from the
  # original (docs/testing.md, The FPU). MSVC's default /fp:precise doesn't fuse.
  add_compile_options(-ffp-contract=off)
  # VC6 wraps whole-number overflow (price * amount); here it would be undefined (docs/testing.md, Whole-number overflow).
  add_compile_options(-fwrapv)
endif()

# The rebuilt game: plain C++, no SDL, no platform types. The front end talks to it through src/gui/display.h.
# src/ mirrors the original's source tree as the exe's own strings name it (docs/README.md).
add_library(mcgcore STATIC
  src/build_info.cpp
  src/main.cpp
  src/HonorB.cpp
  src/mainwin.cpp
  src/Lib/fastfile.cpp
  src/Lib/ffile.cpp
  src/Lib/File.cpp
  src/Lib/writefolder.cpp
  src/Lib/Inifile.cpp
  src/Lib/Packet.cpp
  src/Lib/aError.cpp
  src/Lib/lzcomp.cpp
  src/Lib/lzdecomp.cpp
  src/Lib/win32file.cpp
  src/Lib/Heap.cpp
  src/Lib/LList.cpp
  src/Lib/Pqueue.cpp
  src/Lib/hbTime.cpp
  src/Lib/Routines.cpp
  src/Lib/Cident.cpp
  src/Color/Color.cpp
  src/Camera/camera.cpp
  src/Camera/camlist.cpp
  src/Engine/bitflag.cpp
  src/Engine/crater.cpp
  src/Engine/cepoly.cpp
  src/Engine/celement.cpp
  src/Engine/ceglist.cpp
  src/Engine/cfont.cpp
  src/Engine/elements.cpp
  src/Engine/Writegif.cpp
  src/Engine/font.cpp
  src/Object/Sortlist.cpp
  src/Object/aictrl.cpp
  src/Object/artlry.cpp
  src/Object/bldng.cpp
  src/Object/bridge.cpp
  src/Object/bullet.cpp
  src/Object/collsn.cpp
  src/Object/comndr.cpp
  src/Object/contact.cpp
  src/Object/control.cpp
  src/Object/debris.cpp
  src/Object/dyn.cpp
  src/Object/elemctrl.cpp
  src/Object/elemdyn.cpp
  src/Object/elemntl.cpp
  src/Object/explode.cpp
  src/Object/fire.cpp
  src/Object/gameobj.cpp
  src/Object/objblck.cpp
  src/Object/object.cpp
  src/Object/objque.cpp
  src/Object/cmponent.cpp
  src/Object/wchunk.cpp
  src/Object/gate.cpp
  src/Object/group.cpp
  src/Object/gvehdyn.cpp
  src/Object/gvehctrl.cpp
  src/Object/gvehicl.cpp
  src/Object/jet.cpp
  src/Object/laser.cpp
  src/Object/light.cpp
  src/Object/mech.cpp
  src/Object/mechctrl.cpp
  src/Object/mechdyn.cpp
  src/Object/netctrl.cpp
  src/Object/objevnt.cpp
  src/Object/objtype.cpp
  src/Object/objwtch.cpp
  src/Object/plyrctrl.cpp
  src/Object/prjlase.cpp
  src/Object/smoke.cpp
  src/Object/smokmgr.cpp
  src/Object/tbldng.cpp
  src/Object/terrobj.cpp
  src/Object/team.cpp
  src/Object/train.cpp
  src/Object/mover.cpp
  src/Object/warrior.cpp
  src/Object/tree.cpp
  src/Object/turret.cpp
  src/Vfx/vfxa.cpp
  src/Vfx/vfx3d.cpp
  src/Vfx/vfx_ellipse.cpp
  src/Vfx/vfx_math.cpp
  src/Vfx/vfx_pictures.cpp
  src/Vfx/shapetable.cpp
  src/Vfx/AlphaPalette.cpp
  src/Vfx/vfx_map_polygon.cpp
  src/Vfx/vfx_translatedraw.cpp
  src/Vfx/vfx_transform.cpp
  src/Vfx/fastshp.cpp
  src/Vfx/vfxtile.cpp
  src/Vfx/encode_vfx.cpp
  src/sprite/vfxshape.cpp
  src/sprite/sprtmgr.cpp
  src/sprite/sprite.cpp
  src/sprite/actor.cpp
  src/sprite/gvactor.cpp
  src/sprite/puactor.cpp
  src/sprite/armactor.cpp
  src/sprite/bactor.cpp
  src/sprite/spritree.cpp
  src/sprite/elmtree.cpp
  src/sprite/lactor.cpp
  src/sprite/mactor.cpp
  src/abl/ablmem.cpp
  src/abl/ablscan.cpp
  src/abl/ablsymt.cpp
  src/abl/ablerr.cpp
  src/abl/ablexec.cpp
  src/abl/abldecl.cpp
  src/abl/ablexpr.cpp
  src/abl/ablstmt.cpp
  src/abl/ablrtn.cpp
  src/abl/ablenv.cpp
  src/abl/ablgamereal.cpp
  src/abl/ablxgame.cpp
  src/abl/ablstd.cpp
  src/abl/ablxexpr.cpp
  src/abl/ablxstmt.cpp
  src/abl/ablxstd.cpp
  src/abl/abldbug.cpp
  src/Appear/appear.cpp
  src/Appear/apprtype.cpp
  src/Appear/lineappr.cpp
  src/crt/qsort.cpp
  src/gui/aanim.cpp
  src/gui/afont.cpp
  src/gui/abutton.cpp
  src/gui/aobject.cpp
  src/gui/aport.cpp
  src/gui/ascroll.cpp
  src/gui/atextbox.cpp
  src/gui/alistbox.cpp
  src/gui/ahelp.cpp
  src/gui/scrlpane.cpp
  src/gui/asystem.cpp
  src/gui/smuti.cpp
  src/gui/atimer.cpp
  src/gui/updisp.cpp
  src/gui/display.cpp
  src/gui/gdi.cpp
  src/gui/instance.cpp
  src/gui/debugstart.cpp
  src/gui/events.cpp
  src/gui/winput.cpp
  src/GameOS/dsound.cpp
  src/GameOS/soundchannel.cpp
  src/GameOS/soundresource.cpp
  src/GameOS/soundrenderer.cpp
  src/Sound/soundsys.cpp
  src/Sound/radio.cpp
  src/network/multplyr.cpp
  src/network/netstart.cpp
  src/LinkUp/dpgroup.cpp src/LinkUp/dpmessage.cpp src/LinkUp/filetransfer.cpp src/LinkUp/session.cpp
  src/LinkUp/dpdialog.cpp
  src/LinkUp/dpobject.cpp
  src/LinkUp/dpplayer.cpp
  src/LinkUp/sessionmanager.cpp
  src/LinkUp/linkedlist.cpp
  src/LinkUp/linkup.cpp
  src/Terrain/terrain.cpp
  src/Terrain/terrmap.cpp
  src/Terrain/terrtxm.cpp
  src/Terrain/vertex.cpp
  src/ai/genordr.cpp
  src/ai/move.cpp
  src/ai/globalmap.cpp
  src/Smacker/smacker.cpp
  src/gui/awindow.cpp
  src/logistics/lport.cpp
  src/logistics/misslog.cpp
  src/logistics/loggen.cpp src/logistics/logistics.cpp src/logistics/logmech.cpp src/logistics/logwarrior.cpp src/logistics/logvehicle.cpp
  src/logistics/logdlg.cpp
  src/logistics/logbri.cpp src/logistics/mrblock.cpp src/logistics/logscreen.cpp src/logistics/logscrn.cpp src/logistics/logcampaign.cpp src/logistics/logdestroy.cpp src/logistics/logscenario.cpp src/logistics/logmulti.cpp src/logistics/logsession.cpp
  src/logistics/loginit.cpp src/logistics/logpur.cpp src/logistics/purchase.cpp src/logistics/logrep.cpp src/logistics/logstart.cpp src/logistics/logmain.cpp
  src/logistics/logcheat.cpp
  src/logistics/invblock.cpp
  src/logistics/ticker.cpp
  src/mission/mission.cpp
  src/iface/iface.cpp
  src/iface/statwin.cpp
  src/iface/parser.cpp
  src/mission/scenario.cpp
  src/mission/scninit.cpp
  src/fixes/settings.cpp
  src/upgrades/widescreen/widescreen.cpp
  src/upgrades/cursor/cursor.cpp
  src/upgrades/filter/filter.cpp
  src/upgrades/fullcolor/fullcolor.cpp
  src/upgrades/sharp/sharp.cpp
  src/upgrades/screen/screen.cpp
)
target_include_directories(mcgcore PUBLIC src)
target_compile_definitions(mcgcore PRIVATE MCG_VERSION="${MCG_VERSION}" MCG_BUILD_NUMBER=${MCG_BUILD_NUMBER})
if(NOT MCG_RELEASE_TAG STREQUAL "")
  target_compile_definitions(mcgcore PRIVATE MCG_RELEASE_TAG="${MCG_RELEASE_TAG}")
endif()
set_target_properties(mcgcore PROPERTIES POSITION_INDEPENDENT_CODE ON)  # linked into the shared probe below

# On Windows the DLLs a program links (SDL3.dll) are copied beside it, so it starts from its own folder.
function(mcg_copy_runtime_dlls target)
  if(WIN32)
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND "$<$<BOOL:$<TARGET_RUNTIME_DLLS:${target}>>:${CMAKE_COMMAND};-E;copy_if_different;$<TARGET_RUNTIME_DLLS:${target}>;$<TARGET_FILE_DIR:${target}>>"
      COMMAND_EXPAND_LISTS)
  endif()
endfunction()

# mcgpak (tools/mcgpak/README.md): lists, unpacks and packs the game's archives through the port's readers and writers.
add_library(mcgpaklib STATIC tools/mcgpak/mcgpak.cpp)
target_include_directories(mcgpaklib PUBLIC tools/mcgpak)
target_link_libraries(mcgpaklib PUBLIC mcgcore)
add_executable(mcgpak tools/mcgpak/main.cpp)
target_link_libraries(mcgpak PRIVATE mcgpaklib)

enable_testing()

# The game's tests: plain C++, no SDL (tests/check.h, docs/testing.md).
add_executable(mcgtests
  tests/main.cpp
  tests/test_build_info.cpp
  tests/test_win32file.cpp
  tests/test_pqueue_bounds.cpp
  tests/test_calendar_bounds.cpp
  tests/test_x87trig.cpp
  tests/test_move_bounds.cpp
  tests/test_hook_wiring.cpp
  tests/test_linkup_bounds.cpp
  tests/test_multiplayer_bounds.cpp
  tests/test_collision_bounds.cpp
  tests/test_effects_bounds.cpp
  tests/test_shots_bounds.cpp
  tests/test_trains_bounds.cpp
  tests/test_teams_bounds.cpp
  tests/test_mover_bounds.cpp
  tests/test_terrobj_bounds.cpp
  tests/test_buildings_bounds.cpp
  tests/test_bridges_bounds.cpp
  tests/test_gates_bounds.cpp
  tests/test_turrets_bounds.cpp
  tests/test_testnames.cpp
  tests/test_mover_gs_bounds.cpp
  tests/test_pilot_hooks.cpp
  tests/test_misslog_bounds.cpp
  tests/test_logmulti_bounds.cpp
  tests/test_logmain_bounds.cpp
  tests/test_logsession_bounds.cpp
  tests/test_lognet_bounds.cpp
  tests/test_honorb_debugger_bounds.cpp
  tests/test_scninit_bounds.cpp
  tests/test_scenario_bounds.cpp
  tests/test_scenario_parts_bounds.cpp
  tests/test_warrior_bounds.cpp
  tests/test_elementals_bounds.cpp
  tests/test_leftovers_bounds.cpp
  tests/test_library_last_bounds.cpp
  tests/test_missionres_bounds.cpp
  tests/test_tacmap_bounds.cpp
  tests/test_honorb.cpp
  tests/test_crashtext.cpp
  tests/test_iface_bounds.cpp
  tests/test_elemmove_bounds.cpp
  tests/test_gvehicles_bounds.cpp
  tests/test_mechs_bounds.cpp
  tests/test_mechmove_bounds.cpp
  tests/test_mechrender_bounds.cpp
  tests/test_mechfire_bounds.cpp
  tests/test_mechhits_bounds.cpp
  tests/test_gvmove_bounds.cpp
  tests/test_gvnet_bounds.cpp
  tests/test_gvupdate_bounds.cpp
  tests/test_gvhits_bounds.cpp
  tests/test_gvdestroy_bounds.cpp
  tests/test_gvfire_bounds.cpp
  tests/test_artlry_compares.cpp
  tests/test_train_compares.cpp
  tests/test_building_compares.cpp
  tests/test_collision_compares.cpp
  tests/test_team_compares.cpp
  tests/test_contact_compares.cpp
  tests/test_explode_compares.cpp
  tests/test_vfx_font_bounds.cpp
  tests/test_picture_bounds.cpp
  tests/test_shape_bounds.cpp
  tests/test_appearance_teardown.cpp
  tests/test_pu_tint.cpp
  tests/test_drawlist.cpp
  tests/test_shell.cpp
  tests/test_widescreen.cpp
  tests/test_input.cpp
  tests/test_gui.cpp
  tests/test_hook_defaults.cpp
  tests/test_sound.cpp
  tests/test_abl_getsalvage.cpp
  tests/test_abl_debugger.cpp
  tests/test_abl_pilots.cpp
  tests/test_abl_game_hooks.cpp
  tests/test_mcgpak.cpp
)
add_executable(mcgexitheld tests/exit_held_table.cpp)
target_link_libraries(mcgexitheld PRIVATE mcgcore)
add_dependencies(mcgtests mcgexitheld)
target_compile_definitions(mcgtests PRIVATE MCG_EXIT_HELD_PATH="$<TARGET_FILE:mcgexitheld>")
target_include_directories(mcgtests PRIVATE tests)
target_link_libraries(mcgtests PRIVATE mcgpaklib rekit_test_build rekit_core)  # (mcgcore through mcgpaklib) the kit's test build: never the real /Applications
target_compile_definitions(mcgtests PRIVATE MCG_GAME_DIR="${MCG_GAME_DIR}" MCG_TEST_TMP_ROOT="${CMAKE_BINARY_DIR}")
add_test(NAME mcgtests COMMAND mcgtests)

# The differential tests (tests/differential, docs/testing.md): the original exe's functions run in the Unicorn
# emulator beside the port, reached through this C interface.
add_library(mcgprobe SHARED tests/probe.cpp tests/probe_abl.cpp tests/probe_objtype.cpp tests/probe_gameobj.cpp tests/probe_wchunk.cpp tests/probe_objque.cpp tests/probe_control.cpp tests/probe_mframe.cpp tests/probe_cmponent.cpp tests/probe_artlry.cpp tests/probe_ablgame.cpp tests/probe_move.cpp tests/probe_collsn.cpp tests/probe_effects.cpp tests/probe_shots.cpp tests/probe_trains.cpp tests/probe_teams.cpp tests/probe_terrobj.cpp tests/probe_buildings.cpp tests/probe_bridges.cpp tests/probe_mover.cpp tests/probe_gates.cpp tests/probe_turrets.cpp tests/probe_warrior.cpp tests/probe_elementals.cpp tests/probe_marines.cpp tests/probe_refit.cpp tests/probe_gvehicles.cpp tests/probe_gvmove.cpp tests/probe_gvnet.cpp tests/probe_gvhits.cpp tests/probe_gvfire.cpp tests/probe_gvupdate.cpp tests/probe_netchunks.cpp tests/probe_mover_gs.cpp tests/probe_scenario.cpp tests/probe_scenario_parts.cpp tests/probe_mechs.cpp tests/probe_mechfire.cpp tests/probe_mechhits.cpp tests/probe_scninit.cpp tests/probe_missionres.cpp tests/probe_tacmap.cpp tests/probe_mission.cpp tests/probe_iface.cpp tests/probe_misslog.cpp tests/probe_inventory.cpp tests/probe_brief.cpp tests/probe_invscreen.cpp tests/probe_purchase.cpp tests/probe_linkup.cpp tests/probe_sessionmanager.cpp tests/probe_menu.cpp tests/probe_debugcb.cpp tests/probe_session.cpp tests/probe_netmenu.cpp tests/probe_libtail.cpp)
target_link_libraries(mcgprobe PRIVATE mcgcore)
# MSVC's linker folds functions of identical code into one address (/OPT:ICF, on in Release): the probe tells its
# stand-ins apart by address (docs/testing.md, MC1-323).
if(MSVC)
  target_link_options(mcgprobe PRIVATE /OPT:NOICF)
endif()

# One TEST per differential script, so they run through the test ledger like the rest. They need the player's
# MCX.EXE and Python with Unicorn (.venv), so neither CTest nor CI runs them.
if(WIN32)
  set(MCG_PYTHON_DEFAULT "${CMAKE_SOURCE_DIR}/.venv/Scripts/python.exe")
else()
  set(MCG_PYTHON_DEFAULT "${CMAKE_SOURCE_DIR}/.venv/bin/python")
endif()
set(MCG_PYTHON "${MCG_PYTHON_DEFAULT}" CACHE FILEPATH "The Python with Unicorn the differential tests run on")
add_executable(mcgdifftests tests/main.cpp tests/test_differential.cpp)
target_include_directories(mcgdifftests PRIVATE tests src)
target_link_libraries(mcgdifftests PRIVATE mcgprobe)  # a real input of the binary, so the ledger fingerprints the probe
if(WIN32)
  target_link_libraries(mcgdifftests PRIVATE mcgcore)  # a DLL exports only what it names: tests/main.cpp's setWriteFolder comes from this copy
endif()
target_compile_definitions(mcgdifftests PRIVATE MCG_TEST_TMP_ROOT="${CMAKE_BINARY_DIR}"
  MCG_SOURCE_DIR="${CMAKE_SOURCE_DIR}" MCG_PYTHON="${MCG_PYTHON}" MCG_PROBE_PATH="$<TARGET_FILE:mcgprobe>")
# Under the address sanitizer on macOS the scripts run on the interpreter with ASan's runtime put in first
# (tests/differential/asan_python.py): the probe is built with it and can't be loaded without it.
if(APPLE AND CMAKE_CXX_FLAGS MATCHES "-fsanitize=address")
  execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=libclang_rt.asan_osx_dynamic.dylib
                  OUTPUT_VARIABLE MCG_ASAN_RUNTIME OUTPUT_STRIP_TRAILING_WHITESPACE)
  target_compile_definitions(mcgdifftests PRIVATE MCG_ASAN_RUNTIME="${MCG_ASAN_RUNTIME}")
endif()
mcg_copy_runtime_dlls(mcgdifftests)
add_dependencies(mcgdifftests mcgpak)  # test_mcgpak_all.py starts it

# ENet 1.3.18 (third_party/enet, MIT): the network under LinkUp (docs/multiplayer-port.md section 4), unmodified, its
# warnings not ours. unix.c's feature macros as its own build finds them on macOS and Linux.
add_library(enet STATIC
  third_party/enet/callbacks.c third_party/enet/compress.c third_party/enet/host.c third_party/enet/list.c
  third_party/enet/packet.c third_party/enet/peer.c third_party/enet/protocol.c third_party/enet/unix.c
  third_party/enet/win32.c)
target_include_directories(enet PUBLIC third_party/enet/include)
target_compile_options(enet PRIVATE "$<IF:$<C_COMPILER_ID:MSVC>,/w,-w>")
if(WIN32)
  target_link_libraries(enet PUBLIC ws2_32 winmm)
else()
  target_compile_definitions(enet PRIVATE HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1
                             HAS_INET_PTON=1 HAS_INET_NTOP=1 HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
endif()

# The SDL3 front end (src/frontend/sdl): it stands in for DirectX and Win32, one to one.
if(TARGET SDL3::SDL3)
  add_library(mcgsdl STATIC
    src/frontend/sdl/app.cpp
    src/frontend/sdl/audio_sdl.cpp
    src/frontend/sdl/display_sdl.cpp
    src/frontend/sdl/kit_menu.cpp
    src/frontend/sdl/launcher.cpp
    src/frontend/sdl/net_enet.cpp
    src/frontend/sdl/setup.cpp
    src/frontend/sdl/compact.cpp
  )
  target_include_directories(mcgsdl PUBLIC src)
  # BT-127/BT-86: the kit's core and its disc module only (the disc's files are loose: no cabinets, no CD audio).
  target_link_libraries(mcgsdl PUBLIC mcgcore mcgpaklib rekit_sdl_core rekit_disc SDL3::SDL3 enet)
  if(APPLE)
    target_link_libraries(mcgsdl PUBLIC objc "-framework AppKit")  # NSCursor (docs/fixes.md, display)
  endif()

  add_executable(mcg src/frontend/sdl/main.cpp)
  target_link_libraries(mcg PRIVATE mcgsdl)
  if(MSVC)
    target_sources(mcg PRIVATE tools/package/mcg.manifest)  # UTF-8 is the program's code page on Windows
    target_sources(mcg PRIVATE tools/package/mcg.rc)  # the program's icon
  endif()
  # A package's program opens no console window (tools/build_package.py sets it); it still writes to redirected
  # stdout and stderr, which is how the launcher reads --status.
  option(MCG_WINDOWS_GUI "Windows: link mcg as a GUI program (no console)" OFF)
  if(MSVC AND MCG_WINDOWS_GUI)
    target_link_options(mcg PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
  endif()
  mcg_copy_runtime_dlls(mcg)

  # The front end's tests, on SDL's dummy video and audio: no window on screen, no sound.
  add_executable(mcgsdltests
    tests/main.cpp
    tests/test_window.cpp
    tests/test_launcher.cpp
    tests/test_net_enet.cpp
    tests/test_setup.cpp
    tests/test_dpobject.cpp
  )
  target_include_directories(mcgsdltests PRIVATE tests extern/re-kit/tests extern/re-kit/third_party)
  target_link_libraries(mcgsdltests PRIVATE mcgsdl rekit_test_build)
  target_compile_definitions(mcgsdltests PRIVATE MCG_WATCH_REAL_FOLDERS MCG_GAME_DIR="${MCG_GAME_DIR}" MCG_TEST_TMP_ROOT="${CMAKE_BINARY_DIR}"
    MCG_PROGRAM="$<TARGET_FILE:mcg>" MCG_PAK_PROGRAM="$<TARGET_FILE:mcgpak>" MCG_SDLTESTS_PROGRAM="$<TARGET_FILE:mcgsdltests>")
  add_dependencies(mcgsdltests mcg mcgpak)
  mcg_copy_runtime_dlls(mcgsdltests)
  add_test(NAME mcgsdltests COMMAND mcgsdltests)

  # The program itself, started as a player would: it opens its window, draws a few frames and quits (the game's
  # copy from MCG_GAME_DIR, a scratch write folder).
  add_test(NAME mcg_starts COMMAND mcg --game "${MCG_GAME_DIR}/install" --write-dir "${CMAKE_BINARY_DIR}/test-tmp/mcg_starts"
    --frames 3)
  add_test(NAME mcg_version COMMAND mcg --version)
  set_tests_properties(mcg_version PROPERTIES PASS_REGULAR_EXPRESSION "^MechCommander Gold Rebuild ")
  set_tests_properties(mcgsdltests mcg_starts PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
else()
  message(STATUS "SDL3 not found: mcg is not built (brew install sdl3, or -DMCG_SDL_SOURCE_DIR=<SDL's source>)")
endif()
