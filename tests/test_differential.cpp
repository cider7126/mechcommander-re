// The differential tests, one TEST per script in tests/differential, so they run through the test ledger
// (docs/testing.md). Each script runs on MCG_PYTHON (the .venv with Unicorn) with the build's probe library, and
// passes when it exits 0. They need the player's MCX.EXE (game/install or game/disc, or MCG_EXE).
#include <cstdlib>
#include <string>

#include "check.h"
#include "probe_link.h"

namespace {

bool run_script(const char* name, const char* args = "") {
  probe_link();  // the probe is linked in: its code is in this binary's fingerprint
  std::string env = std::string("MCG_PROBE=") + MCG_PROBE_PATH;
#if defined(_WIN32)
  _putenv(env.c_str());
#else
  setenv("MCG_PROBE", MCG_PROBE_PATH, 1);
#endif
  std::string cmd = std::string("\"") + MCG_PYTHON + "\" -I \"" + MCG_SOURCE_DIR + "/tests/differential/" + name +
                    "\" " + args;
#if defined(MCG_ASAN_RUNTIME)
  setenv("MCG_ASAN_RUNTIME", MCG_ASAN_RUNTIME, 1);
  cmd = std::string("\"") + MCG_PYTHON + "\" -I \"" + MCG_SOURCE_DIR + "/tests/differential/asan_python.py\" \"" +
        MCG_SOURCE_DIR + "/tests/differential/" + name + "\" " + args;
#endif
#if defined(_WIN32)
  cmd = "\"" + cmd + "\"";  // cmd.exe strips one pair of quotes around the whole line
#endif
  return std::system(cmd.c_str()) == 0;
}

}  // namespace

// Each TEST written out: the test ledger finds the tests by their TEST(name) lines.
TEST(diff_fpu_default) { EXPECT(run_script("test_fpu_default.py")); }
TEST(diff_cvmath_dot) { EXPECT(run_script("test_cvmath_dot.py")); }
TEST(diff_lzdecomp) { EXPECT(run_script("test_lzdecomp.py")); }
TEST(diff_fastfile) { EXPECT(run_script("test_fastfile.py")); }
TEST(diff_file_open) { EXPECT(run_script("test_file_open.py")); }
TEST(diff_fastfile_all) { EXPECT(run_script("test_fastfile_all.py")); }
TEST(diff_packetfile_all) { EXPECT(run_script("test_packetfile_all.py")); }
TEST(diff_mcgpak_all) { EXPECT(run_script("test_mcgpak_all.py")); }  // starts the build's mcgpak (--programs mcgpak)
TEST(diff_packetfile_write) { EXPECT(run_script("test_packetfile_write.py")); }
TEST(diff_lzcomp) { EXPECT(run_script("test_lzcomp.py")); }
TEST(diff_fit_all) { EXPECT(run_script("test_fit_all.py")); }
TEST(diff_fit_write) { EXPECT(run_script("test_fit_write.py")); }
TEST(diff_cloadstring) { EXPECT(run_script("test_cloadstring.py")); }
TEST(diff_assert) { EXPECT(run_script("test_assert.py")); }
TEST(diff_file_more) { EXPECT(run_script("test_file_more.py")); }
TEST(diff_heap) { EXPECT(run_script("test_heap.py")); }
TEST(diff_heap_sort) { EXPECT(run_script("test_heap_sort.py")); }
TEST(diff_sort) { EXPECT(run_script("test_sort.py")); }
TEST(diff_pqueue) { EXPECT(run_script("test_pqueue.py")); }
TEST(diff_hbdate) { EXPECT(run_script("test_hbdate.py")); }
TEST(diff_llist) { EXPECT(run_script("test_llist.py")); }
TEST(diff_linkup_lists) { EXPECT(run_script("test_linkup_lists.py")); }
TEST(diff_linkup_records) { EXPECT(run_script("test_linkup_records.py")); }
TEST(diff_sessionmanager) { EXPECT(run_script("test_sessionmanager.py")); }
TEST(diff_session_players) { EXPECT(run_script("test_session_players.py")); }
TEST(diff_session_messages) { EXPECT(run_script("test_session_messages.py")); }
TEST(diff_session_lobby) { EXPECT(run_script("test_session_lobby.py")); }
TEST(diff_multiplayer) { EXPECT(run_script("test_multiplayer.py")); }
TEST(diff_multiplayer_pregame) { EXPECT(run_script("test_multiplayer_pregame.py")); }
TEST(diff_multiplayer_orders) { EXPECT(run_script("test_multiplayer_orders.py")); }
TEST(diff_multiplayer_world) { EXPECT(run_script("test_multiplayer_world.py")); }
TEST(diff_routines) { EXPECT(run_script("test_routines.py")); }
TEST(diff_vfx) { EXPECT(run_script("test_vfx.py")); }
TEST(diff_vfx_shapes) { EXPECT(run_script("test_vfx_shapes.py")); }
TEST(diff_color) { EXPECT(run_script("test_color.py")); }
TEST(diff_vfx_fonts) { EXPECT(run_script("test_vfx_fonts.py")); }
TEST(diff_font) { EXPECT(run_script("test_font.py")); }
TEST(diff_sprites) { EXPECT(run_script("test_sprites.py")); }
TEST(diff_sprites_all) { EXPECT(run_script("test_sprites_all.py")); }
TEST(diff_alpha_palette) { EXPECT(run_script("test_alpha_palette.py")); }
TEST(diff_shape_scan) { EXPECT(run_script("test_shape_scan.py")); }
TEST(diff_palette_editor) { EXPECT(run_script("test_palette_editor.py")); }
TEST(diff_heap_dump) { EXPECT(run_script("test_heap_dump.py")); }
TEST(diff_vfx_unused) { EXPECT(run_script("test_vfx_unused.py")); }
TEST(diff_polygons) { EXPECT(run_script("test_polygons.py")); }
TEST(diff_drawlist) { EXPECT(run_script("test_drawlist.py")); }
TEST(diff_shell) { EXPECT(run_script("test_shell.py")); }
TEST(diff_input) { EXPECT(run_script("test_input.py")); }
TEST(diff_gui) { EXPECT(run_script("test_gui.py")); }
TEST(diff_widgets) { EXPECT(run_script("test_widgets.py")); }
TEST(diff_widget_boxes) { EXPECT(run_script("test_widget_boxes.py")); }
TEST(diff_logistics_panes) { EXPECT(run_script("test_logistics_panes.py")); }
TEST(diff_logistics_controls) { EXPECT(run_script("test_logistics_controls.py")); }
TEST(diff_logistics_dialogs) { EXPECT(run_script("test_logistics_dialogs.py")); }
TEST(diff_logistics_screens) { EXPECT(run_script("test_logistics_screens.py")); }
TEST(diff_logistics_chat) { EXPECT(run_script("test_logistics_chat.py")); }
TEST(diff_logistics_inventory) { EXPECT(run_script("test_logistics_inventory.py")); }
TEST(diff_logistics_lab) { EXPECT(run_script("test_logistics_lab.py")); }
TEST(diff_logistics_mechs) { EXPECT(run_script("test_logistics_mechs.py")); }
TEST(diff_logistics_pilots) { EXPECT(run_script("test_logistics_pilots.py")); }
TEST(diff_logistics_bridge) { EXPECT(run_script("test_logistics_bridge.py")); }
TEST(diff_logistics_brief) { EXPECT(run_script("test_logistics_brief.py")); }
TEST(diff_logistics_briefscreen) { EXPECT(run_script("test_logistics_briefscreen.py")); }
TEST(diff_logistics_purchase) { EXPECT(run_script("test_logistics_purchase.py")); }
TEST(diff_logistics_switch) { EXPECT(run_script("test_logistics_switch.py")); }
TEST(diff_logistics_invscreen) { EXPECT(run_script("test_logistics_invscreen.py")); }
TEST(diff_logistics_campaign) { EXPECT(run_script("test_logistics_campaign.py")); }
TEST(diff_logistics_campaign_brf0401) { EXPECT(run_script("test_logistics_campaign.py", "6 241 brf0401")); }  // the player's MISSION.FST brf0401.txt, the old stream, through round 5 (MC1-436)
TEST(diff_logistics_invblock) { EXPECT(run_script("test_logistics_invblock.py")); }
TEST(diff_logistics_scenario) { EXPECT(run_script("test_logistics_scenario.py")); }
TEST(diff_logistics_multi) { EXPECT(run_script("test_logistics_multi.py")); }
TEST(diff_logistics_force) { EXPECT(run_script("test_logistics_force.py")); }
TEST(diff_logistics_menu) { EXPECT(run_script("test_logistics_menu.py")); }
TEST(diff_logistics_session) { EXPECT(run_script("test_logistics_session.py")); }
TEST(diff_logistics_netmenu) { EXPECT(run_script("test_logistics_netmenu.py")); }
TEST(diff_abl_debug_callback) { EXPECT(run_script("test_abl_debug_callback.py")); }
TEST(diff_logistics_init) { EXPECT(run_script("test_logistics_init.py")); }
TEST(diff_logistics_destroy) { EXPECT(run_script("test_logistics_destroy.py")); }
TEST(diff_logistics_invblock2) { EXPECT(run_script("test_logistics_invblock2.py")); }
TEST(diff_logistics_repair) { EXPECT(run_script("test_logistics_repair.py")); }
TEST(diff_logistics_repair2) { EXPECT(run_script("test_logistics_repair2.py")); }

TEST(diff_logistics_repscreen) { EXPECT(run_script("test_logistics_repscreen.py")); }
TEST(diff_logistics_replists) { EXPECT(run_script("test_logistics_replists.py")); }
TEST(diff_logistics_repair3) { EXPECT(run_script("test_logistics_repair3.py")); }
TEST(diff_logistics_purmechs) { EXPECT(run_script("test_logistics_purmechs.py")); }
TEST(diff_logistics_purblock) { EXPECT(run_script("test_logistics_purblock.py")); }
TEST(diff_logistics_purvehicles) { EXPECT(run_script("test_logistics_purvehicles.py")); }
TEST(diff_logistics_purvblock) { EXPECT(run_script("test_logistics_purvblock.py")); }
TEST(diff_logistics_purpilots) { EXPECT(run_script("test_logistics_purpilots.py")); }
TEST(diff_logistics_purblocks) { EXPECT(run_script("test_logistics_purblocks.py")); }
TEST(diff_logistics_compblock) { EXPECT(run_script("test_logistics_compblock.py")); }
TEST(diff_logistics_unitcb) { EXPECT(run_script("test_logistics_unitcb.py")); }
TEST(diff_smuti) { EXPECT(run_script("test_smuti.py")); }
TEST(diff_shell_palettes) { EXPECT(run_script("test_shell_palettes.py")); }
TEST(diff_startup_window) { EXPECT(run_script("test_startup_window.py")); }
TEST(diff_ticker) { EXPECT(run_script("test_ticker.py")); }
TEST(diff_vfx_math) { EXPECT(run_script("test_vfx_math.py")); }
TEST(diff_ellipses_scroll) { EXPECT(run_script("test_ellipses_scroll.py")); }
TEST(diff_shape_transform) { EXPECT(run_script("test_shape_transform.py")); }
TEST(diff_shape_transform_all) { EXPECT(run_script("test_shape_transform_all.py")); }
TEST(diff_pictures) { EXPECT(run_script("test_pictures.py")); }
TEST(diff_screenshots) { EXPECT(run_script("test_screenshots.py")); }
TEST(diff_crt_acos) { EXPECT(run_script("test_crt_acos.py")); }
TEST(diff_crt_text) { EXPECT(run_script("test_crt_text.py")); }
TEST(diff_sound_channels) { EXPECT(run_script("test_sound_channels.py")); }
TEST(diff_sound_music) { EXPECT(run_script("test_sound_music.py")); }
TEST(diff_sound_samples) { EXPECT(run_script("test_sound_samples.py")); }
TEST(diff_sound_radio) { EXPECT(run_script("test_sound_radio.py")); }
TEST(diff_smacker) { EXPECT(run_script("test_smacker.py")); }
TEST(diff_smacker_all) { EXPECT(run_script("test_smacker_all.py")); }
TEST(diff_terrain) { EXPECT(run_script("test_terrain.py")); }
TEST(diff_terrain_all) { EXPECT(run_script("test_terrain_all.py")); }
TEST(diff_camera) { EXPECT(run_script("test_camera.py")); }
TEST(diff_camera_render) { EXPECT(run_script("test_camera_render.py")); }
TEST(diff_camera_follow) { EXPECT(run_script("test_camera_follow.py")); }
TEST(diff_attackers) { EXPECT(run_script("test_attackers.py")); }
TEST(diff_camera_windows) { EXPECT(run_script("test_camera_windows.py")); }
TEST(diff_camera_list) { EXPECT(run_script("test_camera_list.py")); }
TEST(diff_scroll_screen) { EXPECT(run_script("test_scroll_screen.py")); }
TEST(diff_tacmap) { EXPECT(run_script("test_tacmap.py")); }
TEST(diff_tacbuttons) { EXPECT(run_script("test_tacbuttons.py")); }
TEST(diff_tacinit) { EXPECT(run_script("test_tacinit.py")); }
TEST(diff_tachandle) { EXPECT(run_script("test_tachandle.py")); }
TEST(diff_tacdisplay) { EXPECT(run_script("test_tacdisplay.py")); }
TEST(diff_tacpanel) { EXPECT(run_script("test_tacpanel.py")); }
TEST(diff_crashtext) { EXPECT(run_script("test_crashtext.py")); }
TEST(diff_iface) { EXPECT(run_script("test_iface.py")); }
TEST(diff_terrain_draw) { EXPECT(run_script("test_terrain_draw.py")); }
TEST(diff_terrain_draw_all) { EXPECT(run_script("test_terrain_draw_all.py")); }
TEST(diff_move) { EXPECT(run_script("test_move.py")); }
TEST(diff_move_all) { EXPECT(run_script("test_move_all.py")); }
TEST(diff_collision) { EXPECT(run_script("test_collision.py")); }
TEST(diff_collision_all) { EXPECT(run_script("test_collision_all.py")); }
TEST(diff_movemap) { EXPECT(run_script("test_movemap.py")); }
TEST(diff_movemap_all) { EXPECT(run_script("test_movemap_all.py")); }
TEST(diff_globalmap) { EXPECT(run_script("test_globalmap.py")); }
// The 73 maps in four runs, each under the ledger's cap (test_globalmap_all.py: together, the whole sweep).
TEST(diff_globalmap_all_1) { EXPECT(run_script("test_globalmap_all.py", "0:18")); }
TEST(diff_globalmap_all_2) { EXPECT(run_script("test_globalmap_all.py", "18:36")); }
TEST(diff_globalmap_all_3) { EXPECT(run_script("test_globalmap_all.py", "36:55")); }
TEST(diff_globalmap_all_4) { EXPECT(run_script("test_globalmap_all.py", "55:73")); }
TEST(diff_appearance) { EXPECT(run_script("test_appearance.py")); }
TEST(diff_appearance_all) { EXPECT(run_script("test_appearance_all.py")); }
TEST(diff_appearance_render) { EXPECT(run_script("test_appearance_render.py")); }
TEST(diff_appearance_render_all) { EXPECT(run_script("test_appearance_render_all.py")); }
TEST(diff_objtypes) { EXPECT(run_script("test_objtypes.py")); }
TEST(diff_objtypes_all) { EXPECT(run_script("test_objtypes_all.py")); }
TEST(diff_gv_render) { EXPECT(run_script("test_gv_render.py")); }
TEST(diff_pu_render) { EXPECT(run_script("test_pu_render.py")); }
TEST(diff_appearance_nan) { EXPECT(run_script("test_appearance_nan.py")); }
TEST(diff_arm_render) { EXPECT(run_script("test_arm_render.py")); }
TEST(diff_building_render) { EXPECT(run_script("test_building_render.py")); }
TEST(diff_elemental_render) { EXPECT(run_script("test_elemental_render.py")); }
TEST(diff_mech_render) { EXPECT(run_script("test_mech_render.py")); }
TEST(diff_abl) { EXPECT(run_script("test_abl.py")); }
TEST(diff_abl_all) { EXPECT(run_script("test_abl_all.py")); }
TEST(diff_abl_errors) { EXPECT(run_script("test_abl_errors.py")); }
TEST(diff_abl_run) { EXPECT(run_script("test_abl_run.py")); }
TEST(diff_abl_run_all) { EXPECT(run_script("test_abl_run_all.py")); }
TEST(diff_abl_run_cases) { EXPECT(run_script("test_abl_run_cases.py")); }
TEST(diff_abl_game) { EXPECT(run_script("test_abl_game.py")); }
TEST(diff_abl_debugger) { EXPECT(run_script("test_abl_debugger.py")); }
TEST(diff_gameobj) { EXPECT(run_script("test_gameobj.py")); }
TEST(diff_mover) { EXPECT(run_script("test_mover.py")); }
TEST(diff_mover_paths) { EXPECT(run_script("test_mover_paths.py")); }
TEST(diff_tacorders) { EXPECT(run_script("test_tacorders.py")); }
TEST(diff_objque) { EXPECT(run_script("test_objque.py")); }
TEST(diff_control) { EXPECT(run_script("test_control.py")); }
TEST(diff_mover_frame) { EXPECT(run_script("test_mover_frame.py")); }
TEST(diff_cmponent) { EXPECT(run_script("test_cmponent.py")); }
TEST(diff_refit) { EXPECT(run_script("test_refit.py")); }
TEST(diff_refit_direct) { EXPECT(run_script("test_refit_direct.py")); }
TEST(diff_salvage_text) { EXPECT(run_script("test_salvage_text.py")); }
TEST(diff_multiplayer_hits) { EXPECT(run_script("test_multiplayer_hits.py")); }
TEST(diff_wchunk) { EXPECT(run_script("test_wchunk.py")); }
TEST(diff_artlry) { EXPECT(run_script("test_artlry.py")); }
TEST(diff_artlry_shifted) { EXPECT(run_script("test_artlry.py", "3000 shifted")); }
TEST(diff_effects) { EXPECT(run_script("test_effects.py")); }
TEST(diff_library_last) { EXPECT(run_script("test_library_last.py")); }
TEST(diff_shots) { EXPECT(run_script("test_shots.py")); }
TEST(diff_trains) { EXPECT(run_script("test_trains.py")); }
TEST(diff_teams) { EXPECT(run_script("test_teams.py")); }
TEST(diff_terrobjs) { EXPECT(run_script("test_terrobjs.py")); }
TEST(diff_buildings) { EXPECT(run_script("test_buildings.py")); }
TEST(diff_bridges) { EXPECT(run_script("test_bridges.py")); }
TEST(diff_gates) { EXPECT(run_script("test_gates.py")); }
TEST(diff_turrets) { EXPECT(run_script("test_turrets.py")); }
TEST(diff_turretfire) { EXPECT(run_script("test_turretfire.py")); }
TEST(diff_scenario) { EXPECT(run_script("test_scenario.py")); }
TEST(diff_scenario_parts) { EXPECT(run_script("test_scenario_parts.py")); }
TEST(diff_elementals) { EXPECT(run_script("test_elementals.py")); }
// The stream whose heap compare failed before the heaps were zeroed on allocation (MC1-164).
TEST(diff_elementals_seed4) { EXPECT(run_script("test_elementals.py", "1500 4")); }
TEST(diff_marines) { EXPECT(run_script("test_marines.py")); }
TEST(diff_elemmove) { EXPECT(run_script("test_elemmove.py")); }
TEST(diff_elemscreen) { EXPECT(run_script("test_elemscreen.py")); }
TEST(diff_elemrender) { EXPECT(run_script("test_elemrender.py")); }
TEST(diff_elemfire) { EXPECT(run_script("test_elemfire.py")); }
TEST(diff_elemshoot) { EXPECT(run_script("test_elemshoot.py")); }
TEST(diff_gvehicles) { EXPECT(run_script("test_gvehicles.py")); }
TEST(diff_mechs) { EXPECT(run_script("test_mechs.py")); }
TEST(diff_mechmove) { EXPECT(run_script("test_mechmove.py")); }
TEST(diff_mechnet) { EXPECT(run_script("test_mechnet.py")); }
TEST(diff_mechupdate) { EXPECT(run_script("test_mechupdate.py")); }
TEST(diff_mechrender) { EXPECT(run_script("test_mechrender.py")); }
TEST(diff_mechfire) { EXPECT(run_script("test_mechfire.py")); }
TEST(diff_mechhits) { EXPECT(run_script("test_mechhits.py")); }
TEST(diff_gvmove) { EXPECT(run_script("test_gvmove.py")); }
TEST(diff_gvnet) { EXPECT(run_script("test_gvnet.py")); }
TEST(diff_gvhits) { EXPECT(run_script("test_gvhits.py")); }
TEST(diff_gvdestroy) { EXPECT(run_script("test_gvdestroy.py")); }
TEST(diff_gvfire) { EXPECT(run_script("test_gvfire.py")); }
TEST(diff_precheck) { EXPECT(run_script("test_precheck.py")); }
TEST(diff_harness_pairs) { EXPECT(run_script("test_harness_pairs.py")); }
TEST(diff_gvupdate) { EXPECT(run_script("test_gvupdate.py")); }
TEST(diff_mover_gs) { EXPECT(run_script("test_mover_gs.py")); }
TEST(diff_scninit) { EXPECT(run_script("test_scninit.py")); }
TEST(diff_scninit_world) { EXPECT(run_script("test_scninit_world.py")); }
TEST(diff_scninit_world_all) { EXPECT(run_script("test_scninit_world.py", "--all")); }
TEST(diff_scninit_script) { EXPECT(run_script("test_scninit_script.py")); }
TEST(diff_scninit_script_all) { EXPECT(run_script("test_scninit_script.py", "--all")); }
TEST(diff_scninit_parts) { EXPECT(run_script("test_scninit_parts.py")); }
TEST(diff_scninit_parts_all) { EXPECT(run_script("test_scninit_parts.py", "--all")); }
TEST(diff_scninit_finish) { EXPECT(run_script("test_scninit_finish.py")); }
TEST(diff_scninit_finish_all) { EXPECT(run_script("test_scninit_finish.py", "--all")); }
TEST(diff_misslog) { EXPECT(run_script("test_misslog.py")); }
TEST(diff_missionres) { EXPECT(run_script("test_missionres.py")); }
TEST(diff_missionact) { EXPECT(run_script("test_missionres.py", "--activate")); }
TEST(diff_mission) { EXPECT(run_script("test_mission.py")); }
TEST(diff_mission_run) { EXPECT(run_script("test_mission_run.py")); }
TEST(diff_mission_flow) { EXPECT(run_script("test_mission_flow.py")); }
TEST(diff_hook_defaults) { EXPECT(run_script("test_hook_defaults.py")); }
