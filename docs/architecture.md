# Architecture

pre:burst, re:burst's GameCube sub-build ([README](../README.md)), compiles Phantasy Star Online Episode I & II
Plus's own code for PC and runs it on sonarlib. The code comes from the decompilation, which the port never edits. sonarlib replaces the console under it. The rules come
from [sonarlib's porting guide](https://github.com/zeroz41/sonarlib/blob/master/docs/porting.md). This page says how
they apply here.

## Goals

The developer set these goals on 2026-11-28. Every step works toward them:

- **Playable in full.** The port is driven until the whole game plays, then compared with the original.
- **Every draw at a seam, nothing translated.** The game's draws reach sonarlib's core through seams on `kits/ninja`
  and core's own API. There is no GX translation layer, no TEV or lighting interpreter and no GX state layer. The
  code at the seams is clean, accurate and precise.
- **A more efficient pipeline, and lower CPU and GPU cost.** The draws are merged into core's retained, batched
  pipeline structure, not drawn the way the console drew them. Each step that touches a frame measures its CPU and GPU
  cost and drives it down.
- **The game's models compiled once, and not read again to draw.** Ninja's and Ginja's models, their display lists
  among them, are compiled once, at import or when the game first loads them, and bound to the game's own objects
  then. A draw records the compiled model with what changes from one frame to the next: its nodes' matrices from the
  game's own walk, and the values each object sets. It reads none of the game's lists again. Game code that rewrites
  a model in place, as Ginja's UV scroll does (`scroll_ginja_mesh_uvs`), gets a seam that hands the draw the change as
  a value. Animal Crossing's port could not avoid this, because its emu64 kit walks the game's display lists every
  frame.
- **Every sonarlib feature, at parity with Animal Crossing's port.** The port takes each feature as soon as it can:
  interpolation at any frame rate, any resolution and aspect, the post chain, texture packs, the effects and lighting,
  the overlay's pages and replays. Each has an off switch that gives the original.
- **64-bit as an optional pass, 32-bit kept open.** `host64` is an optional Python rewrite pass that the build runs for
  modern 64-bit hosts. `./preburst build --no-host64` leaves it out. A 32-bit build stays possible, for a later port to
  the Sega Dreamcast or another 32-bit host.
- **Only the overrides that are needed, and pso-decomp's updates easy to take.** Each override is here because the
  decompilation, as it is, cannot run on the host, and it goes once pso-decomp fixes the cause (What the overrides are,
  below). The port never edits the decompilation, so `./preburst update` takes pso-decomp's new work cleanly.
- **Clean engineering.** Each step is specified before it starts and built in order. Each change is gated on GCC and
  Clang and committed in small commits. Generic work goes into sonarlib and game work stays here.
- **On zkit.** The work on the decompilation's code and on the port uses zkit's tools and follows its rules.

## The layers

```
decomp/          the game's code, as pso-decomp has it; never edited
include/         headers the port shadows, each at the include path of the one it replaces
override/        functions the port overrides, one a file, found by their address
seam/            the port's own units: the few names of MSL's that the game uses, in place of MSL's units, and
                 until step 17, GX's stubs (preburst_seam); the frame, the screen's draws and their textures, the heap,
                 the models bound where the game loads them, the chunk models' draws on them, the game's objects
                 that own the draws' ids, and the boot (preburst_boot)
adapter/         the program's main (preburst_port): it starts sonarlib and the kits and runs the game's main
importer/        preburst-import, which reads the player's disc and writes the package the game reads its files from
sonarlib         fetched by the build: core (drawing, audio, input, saves, settings, frame pacing),
                 kits (one for each SDK module or middleware, for any game that uses it)
```

The game's code calls the SDK and its middleware by their original names, as it did on the GameCube. sonarlib's
kits define those names on its core, and the seam files the few that no kit has. The game's own code never calls
sonarlib, and nothing in sonarlib knows about this game.

The game's `main` returns nothing, and C++ on the host would take it for the program's. The build compiles every game
unit with `main=preburst_game_main`, so the game's `main` has a name of its own, which the adapter calls.

## The adapter

`adapter/preburst_port.c` is the program's `main`, and the only file of the port that is not the game's, a seam's or an
override's. Its options are in [development.md](development.md#play-options).
It starts sonarlib in the order Animal Crossing's port does:

1. sonarlib, with the port's version, its importer's and the port's lines for a crash report (below); in a window,
   the file system with the player's directories, where the log's file opens, the settings from `settings.toml` with
   each `--set` over them for the run, and the window system; headless with `--display`, each `--set` and the window
   system, so the GPU sink starts as a window launched with those settings does (its scene of rays, by
   `sonar.video.shadows`);
2. the renderer, on the GPU in a window and on the null sink headless; the package mounted as `game:`, from the
   importer `preburst` at its version, which refuses a package from another; input; the cards' save store, the
   player's saves in a window and one in memory headless and in a replay, which starts on its recording's saves; a
   replay's start (`--replay`, sonarlib's `sl_input_replay_start`); os, deterministic headless, recorded or in a
   replay, from the recorded calendar in a replay;
3. the memory card's slots, `card-a` in slot A unless the settings name another, which the SDK kit's `CARDInit` puts
   in from that store (`sl_dolphin_sdk_desc.card_store`); audio, on the main thread, with MusyX's frame of 160 samples
   at 32,029 Hz, so the kit's `hwInit` finds it started;
4. in a window, the window, the window's, audio's and input's settings, and sonarlib's overlay with a page of the
   game's controls and files;
5. the SDK kit with the console's main memory and the disc on `game:`, and the MusyX kit on the SDK's ARAM;
6. in a window, the network kit, `kits/avetcp`, and the broadband adapter's type at EXI channel 0, device 2. Headless,
   in a recorded run and a replay, and on a host without sockets, the game finds no adapter;
7. the game thread `main`, which starts `--record`'s recording (`sl_input_record_start`, its bytes written to the
   file as each tick begins), starts the runtime at fixed ticks and runs the game's `main` (`seam/boot.cpp`,
   `preburst_game_run`). The main thread presents the frames the game submits until the window closes. A recorded
   window and a replay in one are deterministic, paced by the host's clock, and end on the game's side at a retrace,
   as a headless run does.

**When it fails.** The port's version is the checkout's commit, with `+` for changes not committed, which
`cmake/version.cmake` writes into a header at each build; the importer's is `preburst <version>`. The log's first line
names both. A window's log is also a file, `user:logs/log-<time>-<process>.log`, the last five runs' kept; headless,
where no user directory is mounted, it is stderr only. A crash, an abort among them, writes sonarlib's crash report
beside the log's file, or to stderr headless: the cause, both versions, the functions on the crashed thread's stack by
name, the log's last lines, the settings in effect, and under `port:` the adapter's lines (`crash_lines`): the run's
kind and its ticks, a recorded run's or a replay's file, the main loop's phase entered last, and the floor as the
run's `preburst_floor:` line gives it.
Those lines are built without the C library and read a moment's values, as a crash handler must. The game stops this
way when it opens a file of the disc the package leaves out for a later step (The importer, What it leaves out), and
`preburst_pending_file` checks that stop's line and its report. Every run ends through one function, which writes out
stdout, stderr and the log's file before it leaves, since the game's thread never returns.

A run that went wrong runs again from its recording. `--record <file>` records the run with sonarlib's input recording:
the pads each tick, the calendar and the cards' saves as the run found them, and the start floor, each tick's bytes in
the file as the tick begins, so a crash, a hang or a kill leaves the recording up to its tick. `--replay <file>` runs
it again, headless or in a window, on the recorded saves in a store in memory, and ends where the recording does; the
game's code does what it did, in the same ticks, so `./preburst replay --sanitize <file>` puts the sanitizers' build on
the very run that failed. A recorded run is deterministic and has no network, and a recording is of the package it was
recorded with. `preburst_replay` checks that a replay ends with the recorded run's saves and stops in a recorded
stop's tick, and `preburst_window` that a recorded window replays with no window.

A hang is a crash too. With `--watchdog <s>`, headless, the main thread, which otherwise waits for the game's, reads
the runtime's tick count each quarter second; when it has not moved for that many seconds of the host's time, it
prints `preburst_watchdog:` and sends SIGABRT to the game's thread, so the crash report is of the code that thread was
in. The soak (`tests/soak.py`, [development.md](development.md)) runs every floor of both episodes with it, walked
and with `--rooms`, in the release builds and the sanitized one; there each run's end also writes the functions it reached
(`-fsanitize-coverage=func`, dumped before `_Exit` as gcov's counters must be).

A setting changes during a headless run as a player's change in the overlay does: a `<retrace> set <key>=<value>` line
of the `--input-script` (sonarlib's `sonar/dev/input_script.h`) sets it on the game's side at that retrace's tick, and
with `--goldens` and a `--display` the display's next frame, which begins at the next capture, takes it, as a window's
next refresh does (sonarlib's `sonar/dev/goldens.h`). `preburst_live_settings` checks every video setting so, by the
cases of `tests/live_settings.cases` (`tests/live_settings_test.cmake`): Pioneer 2 after `tests/city_input.txt`'s walk,
at 854x480 on lavapipe, in a run that sets and sets back each case in turn, a run that sets none and a run started with
each case (`--set`) that sets it back; past the frame captured to take a live change, the next is the started run's byte
for byte, and past the one that takes it set back, the next is the run's that set none, in the frame's picture and the
display's window's. A case that fails is marked `known` there until its setting applies live: planar reflections, whose
mirror shows the last frame's kept scene with its own reflections in it, so a live change matches a started run's from
the third frame past the one that takes it. The overlay's settings, `sonar.ui`, are sonarlib's test's
(`tests/unit/core/ui_test.cpp`), as a headless run has no overlay.

The run ends at `--ticks`'s limit or when the window closes, and prints one line: the ticks, the frames, the audio
frames mixed and those loud, the phases the game's main loop entered, and the last frame's hash headless; a line
of the scene's views' counts; and one of the lights' and the fog's (`preburst_lights`, below).

The seams the adapter's run reaches, through overrides:

- **The frame**, `seam/frame.c`. The game's frame begin (`begin_gx_frame`), its copy to the display
  (`copy_efb_to_framebuffer`), its present interval (`set_present_interval`) and its frame end
  (`present_frame_and_wait_vsync`) begin one of sonarlib's frames, cleared to the game's copy clear color, submit
  it, set the tick to the interval's retraces and wait for the next tick. A draw after the copy opens the next frame,
  as GX's goes to the EFB the copy cleared. The frame end is the runtime's wait (`sl_tick_wait`), not the console's
  count of retraces with interrupts off: each of the game's frames is one tick, 30 a second at the game's interval of
  2, in a window as in a headless run, and after a frame that ran long the runtime's catch-up brings the game back
  to the clock. `preburst_window` fails on a run in a window whose frames are fewer than its ticks.
- **The screen**, `seam/screen.c`. The game's 2D, the logos, the agreement, the time set, the title, its fades and its
  debug text, is drawn on sonarlib's Ninja kit (`kits/ninja/screen.h`) on core, with no GX call and no TEV stage
  interpreted: the overrides of the functions that drew it with `GXBegin` hand the screen their vertices, and those of
  the game's state calls, its blend, depth, alpha test, cull, viewport, scissor, matrices, its one TEV stage's two
  modes and GX's swap tables (`init_tev_swap`, `set_tev_swap_mode`, `set_tev_swap_channels`, which a particle strip
  uses to read alpha in every channel), hand it their state. They still set GX's projection and viewport, which the
  game reads back (`GXGetProjectionv`, `GXGetViewportv`) to place its labels, until step 17 gives those readers the
  seam's state. The quads of the scene's capture over the screen, the motion blur's overlay (`draw_screen_quad`), De
  Rol Le's tunnel and the capture pass's previews (`draw_textured_screen_quad`), are drawn on the screen too, in the
  mode of their one stage (`GX_DECAL`), and a quad that reads a copy of the frame the host did not make draws nothing
  (`seam/view.c`).
  `preburst_boot` checks no draw is dropped and none of those functions reaches GX's stubs; `preburst_goldens` checks
  six of the frames on lavapipe, and `preburst_menus` five more, from the title's menu to the character select.
  `preburst_strip_swap` checks a strip's swap reaches the screen's state and its draw's material, and goes back with
  `init_tev_swap`.
  Between two ticks the screen's runs blend: the kit gives each run an id of what it draws and its place among the
  frame's runs alike, so with smooth motion on (`sonar.video.smooth_motion`, the default) a run the tick before drew
  as well moves and fades from there to the tick's, as the chat balloon moving into place over the head and its name
  plate fading in. A run whose id changed pairs by its place with one of the tick before that is drawn alike, where each
  triangle shows its texture at a crop of the other's, and blends its texture coordinates as well: the balloon's body
  opens smoothly though `TWindowFukidasi::draw_body` crops its rounded ends and middle to its size each tick while it
  opens (its 24, 36 or 54 vertices paired triangle by triangle, the middle it opens between its ends growing out of the
  seam between them), and text that types out keeps its glyphs. A run that scrolls its texture or turns a glyph another
  shows as the tick drew it; off, all the 2D does. The particle tree's sprites, which the game rebuilds each tick in an
  order of its own, are marked unordered (`preburst_draw_unordered`, sonarlib's `unordered`, in the overrides of
  `run_frame` and `TMainTask::render_particle_effects`), so their runs pair with none and show as the tick drew them,
  where a sprite blended with another's place of the tick before strewed or collapsed the title's sparkles and the
  load's tunnel between ticks; `preburst_view_particles_unordered` checks it. A sprite the game placed from the world,
  projected through the tick's camera (each sprite whose type is not 1; a type-1 sprite's place is the screen's), is
  marked as placed by that camera (`preburst_draw_scene_view`, sonarlib's `scene_view`, in the overrides of the five
  `TQuadSprite*::render` and of `TParticleBallistic::draw_sprite_quad`): sonarlib records it in the world and shows
  it at a present between two ticks through the scene's blended camera, as the world, where it stood at the tick
  camera's place and so ran a part of a tick ahead of the world, stepping back at each tick, left and right as the
  player strafed (Forest 1's floating particles among them).
  The game's windows, the field's HUD and the in-game menus alike, are laid out on any display and at any UI scale by
  sonarlib's rule (`sl_panel_layout_run`, its docs/rendering.md): the override of `TWindowCtrlScreen::render`, the
  one place each viewport's windows are drawn, hands each window of the viewport's root to it, and `seam/windows.cpp`
  (`preburst_windows_render`) only marks what each one is and draws it where the layout places it
  (`preburst_draw_anchor_place`). The marks: where the window rests on the console's frame (`target_position`,
  `target_size`); a menu's (`SL_PANEL_MENU`), one the game opens and closes with its sound, against the HUD's, which
  it shows silently (`window_flags` 0x20: the player's status, the radar, the action palette, the lock-on); shown
  (`SL_PANEL_SHOWN`), open and drawn in the frame before, so a HUD window closing or drawing nothing holds no place;
  and alone (`SL_PANEL_ALONE`), a balloon (`TWindowFukidasi`), which belongs to the scene (below). Each window's
  render is marked as its own object's (`preburst_object_begin`), as the game's walk marks every other object's. A window of no size, as the `TWindowCallBack` that draws the menu's clock, is anchored by where its first
  draw lands (`preburst_draw_anchor_by_first_draw`) at the scale its place gives. By the rule, windows that touch are
  one block, anchored where its first window rests, so a block in a corner keeps to the display's corner and a menu
  and its sub-windows move as one; the HUD follows `sonar.video.ui_scale` by the display's rule and never moves or
  changes its size as a menu opens; the in-game menus are drawn at the menus' own scale, never under the console's
  100 nor over 150, at the greatest up to the setting at which each finds a place clear of the HUD and of each other,
  so at a UI scale under 100 only the HUD shrinks. At the game's own 100 the HUD and the menus are drawn alike, the
  console's frame on any display, and a menu opened against the player's status joins it into one block, the main
  menu's column one frame with the status as on the console; at any other UI scale the column stands in its own
  frame, as in a split screen's tile (`TWindowMenuMainMenu::is_not_split_screen`'s override,
  `preburst_windows_menu_joins_hud`, sonarlib's `sl_panel_layout_one_scale`). The menu's backdrop, the strips around
  the scene the game moves beside the menu, is stretched across the display, and its inner edges stand where the
  windows beside them are drawn (`preburst_windows_backdrop`): the left column's edge at the game's column times the
  menus' scale (`sl_panel_layout_menu_scale`) from the display's left edge, the bottom strip's top at its distance
  from the frame's bottom times that scale; the moved scene, stretched too, keeps its middle in the frame the edges
  leave (`preburst_windows_scene_moved`, its projection moved by half of what each edge moved). So the windows, the
  strips and the scene meet as on the console on any display, at any UI scale.
  What the game's window layer draws outside the windows, as a palette button's press flash, which the game places from
  the palette's place on the console's frame, takes the place of the block of windows its first draw lands on
  (`sl_panel_layout_place_rect`): the override of `TMainTask::render_ui` marks the layer (`preburst_windows_layer`),
  so the flash stays on the palette on any display. The rule is the play session's (`is_game_scene_phase`: the offline game, and online the lobby and its
  games). The title's windows, which `TWindowCtrlMain` draws, stay centered, and so do a viewport's windows in every
  other phase, as the character maker's name keyboard, which belongs to the centered screen the maker draws around it.
  The game's UI it places at a point of the scene it projects, a speech balloon at its speaker's head, an item's name
  and a damage number (`TFontSmallTask`), a help text over an object (`TFontSmallHelp`) and a grave's name, keeps to
  that point on any display and at any UI scale: the override of `project_world_to_screen` hands each point the
  game projects to the screen's seam with whether it lies before the eye (`preburst_draw_scene_point`), and what the
  object that projected it in its render draws after it of the game's 2D, centered, tied to no window and of the
  automatic kind, is drawn as sonarlib's Ninja kit's `SL_NINJA_SCREEN_IN_SCENE`: where the widened scene shows the
  point, at the display's UI scale for the frame's middle (sonarlib's `sl_anchor_ui_scale`), about the point. An
  object's draws in a frame take one point, the nearest to the projected point of the rectangle its draws took in the
  frame before, so a balloon the game moves to a slot away from its far speaker shrinks toward the speaker and stays
  whole; an object that projects no point in a frame keeps the last frame's. The game's updates' tests of what is in
  view project outside a render and count none; the effects that place their 2D at projected points are drawn over
  the scene (below), not as UI. Each run's screen line counts the draws (`in_scene <I>`).
  `preburst_hud_corners` checks Forest 1 at 21:9, where the game shows the radar and opens the action palette: the
  player's status at the left edge and the radar and the action palette at the right, then the flash of the palette's
  entry A presses on that entry, then the main menu open, its column at the left edge and its status display and clock
  at the right, each the 4:3 run's at its edge's place. `preburst_hud_status` checks the player's HP bar with the main
  menu open at 21:9 and UI scale 69 where the 4:3 run at that scale draws it with the menu closed, and
  `preburst_hud_menu_size` the main menu's help window and status display at 21:9 and UI scale 69 the 4:3 run's at the
  game's UI scale, the console's size.
  The menus' rules, the main menu's footer line and the character creation's wall strips reach the display's edges
  (`preburst_draw_kind(PREBURST_KIND_EDGES)`, sonarlib's `SL_NINJA_SCREEN_EDGES`, in the overrides of
  `TAdDrawLineCtrl::render`, `TObjCMMainMenu::draw_footer_divider` and `TChCrEffWall::render`), while their joins stay
  on the text they frame. The loading compass keeps to the display's bottom right corner, and the particle tree, the
  floor's load's warp and the title's sparkles, is drawn over the scene (`PREBURST_KIND_OVER_SCENE`), placed as the
  scene is (the overrides of `draw_loading_compass`, `run_frame` and `TMainTask::render_particle_effects`), as are
  the other effects the game draws in its 2D at places it projects from the scene: the sprites a particle draws at
  once, lights' glares, lens flares and star lights' trails (the overrides of `TParticleBallistic::draw_sprite_quad`,
  `TLightGlare::render`, `TEF_LensFlare::render` and `TEffStarLight2D::render`, which give back the kind they
  replace). Placed as the game's 2D, centered and at the UI scale, they sat in a 4:3 box on a wide display, as Central
  Control Area's haze did. sonarlib draws what the kind marks after the scene's bloom and ambient occlusion
  (`SL_VIEW_OVER_SCENE`), as it drew the game's 2D, so the occlusion does not darken a fireball. The quests'
  load's stripes and bars and the cutscenes' bars are stretched (`TAdLoadQuestCellGC::render_state` and
  `TCineCtrl::render`), though no route reaches them yet. Each run's report prints the screen's draws by anchor and by
  kind (`preburst_screen: left <L> right <R> edges <E> over <O> in_scene <I>`). `preburst_menus_21x9` checks the game mode's rules
  and the wall's right strip to the edges, and `preburst_load_wide` counts the compass's draws through the boot's loads
  and the warp's through the floor's load.
- **The scene's views**, `seam/view.c`. The game's 3D as views of its own in each frame, before the 2D drawn after
  it, so sonarlib's effects find the scene before the first 2D view and widescreen widens it. The view's state is the
  screen's projection, viewport, scissor and scissor offset, the camera `set_camera_look_at` makes and the split
  screen's tile `TCameraCtrl::set_split_viewport` sets (`set_fullscreen_viewport` ends it). A view opens at the first
  3D draw after the state changed, so a set-up that draws nothing makes none. The chunk and Ginja models' draws on the
  kit ask for the view they draw in (`preburst_view_draw`); the 3D that still reaches GX's stubs, the draws left on
  the game's path, still opens its view by the stubs' count of `GXBegin` and `GXCallDisplayList`, and draws nothing
  in it. A full-width perspective
  view and each tile are `SL_ANCHOR_STRETCH`, and a view drawn while a window's rectangle is marked is tied to it
  (sonarlib's `sl_view_tie_to_rect`); the views' ids are their kinds' counts by sonarlib's `sl_view_ids`, the tied
  views' counted apart from the scene's (each anchor a kind of its own, and kinds past the count get no id); a
  frame begun in another phase than the last blends nothing (`sl_frame_snap_all`). The run prints the counts on a
  line of its own. `preburst_view_*` check them on the null sink. The effects' frame meshes, whose vertices are in eye
  space already, draw in a view of the same lens whose camera is none: sonarlib's added lights
  (`sonar.video.added_lights`) take a light given in such a view at its place in the eye, so a technique's fire lights
  the ground it flies over, and a map's lamp lights the ground and the walls around it (sonarlib's docs/rendering.md,
  What gives light); the prelit ground receives them with `sonar.video.made_normals` on. The adapter's `sl_render_desc`
  gives `world_meter` 10, the game's units in a meter, so a map's lamp reaches 110 units and a technique's or a blast's
  glow 50, the radii pso-rewritten's lights use (its `SceneLights.hpp`); the game's own positional lights, which the
  lights' seam hands in (below), light the prelit world too while the added lights are on. The lights the game keeps as
  data and draws no glow for are the actors' light objects (`TActorLight`, children of `tl_07`): a technique's charge
  in its element's color, a status's, an armor's or a weapon's glow, a hit's flash, each turning its actor's light to
  its color for its span. The first scene view of each frame hands each live one to sonarlib as a light of the scene
  that moves (`seam/scene_lights.cpp`, `sl_frame_scene_light`), at its actor's center in its color, with sonarlib's
  reach for its kind (a radius of 0): full through the first half of its span, as the game holds the color, fading
  over the second, as the game turns it back. As the game turns only its actor's light, it is given in its actor's
  owner (`seam/objects.cpp`) as a light of that owner alone (`SL_SCENE_LIGHT_OWNER_ONLY`), so it lights the actor's
  draws and not the floor or the others around, at a transform of its own in that owner that sonarlib blends with the
  last tick's, so it moves with the actor at any frame rate. With the added lights off it reads nothing of the game's.
  Which light it is, how far it reaches and what it lights are sonarlib's, as for every glow; the seam only reads the
  game's record and marks its owner.
  The radar's map and markers are drawn in a view of the radar's window: the overrides of `TRaderMapCore`'s
  `configure_viewport`, `set_view_scissor` and `setup_view` hand the screen the viewport, the scissor box offset and the
  scissor they set (`preburst_draw_viewport`, `preburst_draw_scissor_offset`, `preburst_draw_scissor`) in place of GX's
  stubs, so the view the next model draw opens is the radar's box, `radar_backdrop_origin` and `radar_backdrop_size`'s
  for each of its three modes, with the depth kept as GX keeps it, and `setup_view` puts the whole screen back for the
  draws after it. The override of `TRaderMapCore::render` marks that box (`preburst_draw_anchor_window`) around the
  radar's draws, so its backdrop and compass keep to the box's corner as the HUD's windows do, and its map's view is
  tied to the box (`sl_view_tie_to_rect`): its viewport and scissor take the box's anchor and the UI scale, and its
  draws are the HUD's, which no effect or added light reaches. On any display and at any UI scale the radar sits in
  the HUD's corner at the HUD's size. The map's regions are Ginja models (`render_region_records`, by `draw_ginja_model`), drawn once the
  player comes near enough for `TObjRaderCol` to show them. `preburst_ginja_radar_view` checks a marker drawn between
  two scene draws through the game's `begin_map_view`, `draw_player_markers` and `setup_view` on the null sink: in a
  view of the radar's box with its projection and no clear in each mode, the views in the draws' order, the draws
  around it in the whole screen's, and no census leak.
- **The lights and the fog**, `seam/lights.c` (step 17f). GX's light objects are the lights' seam: the stubs of
  `GXInitLight*` in `seam/gx_stubs.c` compute and keep their values as the SDK does, so the game's light functions stay
  the game's (`TSceneDirectionalLight::render` sets its own spot and attenuation), and `GXLoadLightObjImm` leaves each
  of GX's eight slots its light, in the eye space of the view the game computed it in. A draw on the kits takes the
  lights of its channel's mask (`preburst_lights_record`): each becomes a light of sonarlib's frame (`sl_frame_light`),
  placed by the inverse of the draw's view, so a light that holds through the frame is one light of the frame, and one
  changed between draws is one for each of its values, each in the draws that took it. A light's id is the game's
  object's that takes it first, with its slot and a count of that object's lights of the slot in the frame (The game's
  objects, below), so it pairs with the light the same object took in the last frame whatever the frame drew before it.
  `GXSetFog`, as `apply_scene_fog` calls it, and `GXSetFogRangeAdj`, as `TFogCtrl::apply_fog_entry` does, keep the fog's
  registers, which a draw takes as core's `sl_fog` and fog values (`preburst_fog_for_draw`). The chunk and Ginja draws
  (`seam/chunk.cpp`) take them once a tree or model, when it closes, by `preburst_lighting_for_draw`: the lights of the
  mask the game hands `GXSetChanCtrl` (`gx_chan_ctrl_light_mask`, which `submit_light0` sets, and by which Ginja's
  `set_ginja_channel_ctrl` sets its records' channels), channel 0's ambient color and the fog as GX holds them then; the
  Ginja draws take channel 1's ambient and material colors too, which their records' second channel reads. The shadow
  pass's overrides (`setup_model_draw_state`, `end_chunk_draw`) set the fog off and on again by `apply_scene_fog`, as
  the game's lines do, so its draws take no fog; Ginja's shadow pass does the same by the game's own
  `prepare_ginja_model` before the draw opens and its entries' lines after it closes, and the kit draws it unlit. Each
  run's report counts the calls, the slots held through a frame and changed in it, and the lights made
  (`preburst_lights: inits <I> loads <L> changed <C> held <H> between <B> values <V> fogs <F> fog_set <S> ranges <R>
  colors <K> draws <D> lights <N> refused <X>`). `preburst_light_world_space`, `preburst_light_spot_attn_kept` and
  `preburst_fog_from_scene` check them on the null sink, and `preburst_light_object_owners` that two objects' lights
  taken in the other order the next tick each blend with their own.
- **The textures**, `seam/texture.c`. The overrides of the game's texture and palette binds (`load_list_texture`,
  `load_context_texture_obj`, `init_and_load_tlut`) hand their texels, format and palette to the seam, which makes
  core's texture from them through sonarlib's `formats/gx` and keeps it by its texels' hash. The overrides of the
  functions that write or free texels the game has drawn with (`copy_texture_data_and_flush`, `upload_font_glyph`,
  `free_texture_pixels`) tell it, so a texture is made again only when its texels change. A texture the game loads
  into a slot (`reload_texture_slot_pixels`) is made then, under the load, and held until its texels change
  (sonarlib's `sl_gx_texture_cache_prepare`), so that no draw decodes it, the first after the load or one after any
  number of frames without one; a CI texture, whose palette is bound at its draw, is made at its draw. `--check-texels`
  hashes every bind again and counts the stale ones; `preburst_boot` runs with it and wants none.
- **The heap**, `seam/heap.c`. The game's global `operator new` and `delete`, and their array forms, replace the
  process's, so sonarlib's C++ code, RmlUi's and the GPU driver's reach them too. A block for a thread that is not the
  game's, for code inside sonarlib's host scope, or from before the game's heap exists comes from the host's heap. Every
  block goes back to the heap it lies in, whichever thread frees it. `preburst_heap` checks them. The forms C++ adds,
  the sized and the nothrow, go through the game's (`seam/new_delete.cpp`), so a sanitizer's runtime, which defines each
  form itself, takes no block from one heap that another gives back. `seam/pool_marks.c` holds the marks `THeap`'s
  two overrides set on the game's pools in a sanitized build (The pools under AddressSanitizer below).
- **The models**, `seam/models.cpp` (step 17c). The game's relocators are seams: `apply_rel_relocations` (a `.rel`
  file whole, as `create_named_object`, `load_relocatable_file`, `relocate_rel_data` and the items' `RelocatedFile`
  load one), `apply_pointer_relocations` (a file and its pointer table, `alloc_named_object`'s),
  `relocate_data_block_pointers` (a data block), and `read_ninja_chunk` and `load_nj_chunk_model_resource` (a model
  chunk's body, `NJCM` or `GJCM`, relocated by its POF0, as `init_bin_model_request`'s loads read the BMLs'). Each
  hands the seam the bytes in place before it adds the base, the bytes of the unit the importer hashed. The seam hashes
  them once (xxh3, seed 0), opens the entry `preburst/models/<hash>` through `sl_fs`, reads its store by
  `importer/model_store.cpp`, the one unit the importer writes it by, and binds each compile at the address the game
  loaded it to, in `kits/ninja`'s table (`sl_ninja_bindings`): each tree's root with its walk, each model on its own,
  and each node's model address with its index. Bytes of no entry are a miss, counted by relocator and listed by file
  name where the relocator has one. The models read are kept by the hash, so the same bytes loaded again, at that
  address or another, bind them without a read; those nothing binds stay read, the least recently bound going first
  once their entries pass 16 MB. A load over a block bound before unbinds that block first. Every free of a block of
  the game's system heap passes `free_to_sys_heap`: `xfree` through the global allocator, `operator delete`'s game
  blocks (`override/operator_delete.cpp`, by `seam/heap.c`'s owner check), and the pools of `THeap` when they go,
  whose own frees hold no loaded file. Its override unbinds the block's range, sized by the dolphin_sdk kit's
  `OSReferentSize`, before the game frees it. The two leaves
  of the draws the port overrides, `draw_chunk_vertices_cached` and `draw_ginja_model_lists`, count each model they
  draw that nothing bound, the run line's `unbound`; the chunk and Ginja draws below draw from the bindings and count
  theirs there. Each unit's entry holds its file's class (step 17f), by the importer's class table (The importer,
  below): a draw of a binding takes its unit's class by `preburst_models_draw_class`, or the class a seam sets over
  the draws after it by `preburst_draw_class_over`, which gives back the class set before, for the seam to set again
  when its draws end. The chunk and Ginja draws give it to their descs' `cls`, so a class hidden by
  `sonar.video.hidden_classes` hides them. The run's `preburst_models: held by class` line counts the bindings held
  by their classes. `--models-report` prints the counts by relocator, the misses and the models drawn unbound. The
  loads, frees and draws are the game's, one game thread at a time, as the kit's table asks. `preburst_bind_unbind`
  and `preburst_bind_every_draw` check them.
- **The chunk draws**, `seam/chunk.cpp` (step 17d). The game's chunk models drawn on sonarlib's Ninja kit from the
  models bound at load, with nothing of a model read at a draw. The overrides of the game's five draw entries,
  `draw_chunk_object`, `draw_model_motion`, `draw_chunk_model`, `draw_model_blend_motion` and
  `draw_chunk_model_with_shape_motion`, open a draw of the binding of their tree's root under the walk they run, and
  `end_chunk_draw`'s closes it. The game's walk runs as on the console: it multiplies its matrices, hides nodes and
  calls its nodes' callbacks, and its leaf, `draw_chunk_vertices_cached`, hands each node's model, matrix and draw
  state to the seam in place of reading the model. The close draws the tree by one `sl_ninja_draw_chunk` call, or one
  a run of leaves in the same state where a node's callback changed the game's draw state, with a matrix a node, the
  nodes the walk did not draw left out, the list's textures through `seam/texture.c`, and the game's flags, in the
  scene's view (`preburst_view_draw`). A node's callback that draws another tree opens a draw over the open one; the
  open draws are a stack, and the inner one is drawn first, when it closes. A draw's id is the game's object that draws
  it (The game's objects, below) with its binding's owner and its count of that pair's draws in the frame, so each
  object draws its trees with the same ids from frame to frame whatever the frame drew before it.
  `setup_model_draw_state`'s and `end_chunk_draw`'s overrides keep the game's lines but GX's: the vertex formats and
  matrices are the kit's, and the depth and alpha tests they restore go to the draws' seam.
  The proportions' blend draws on the kit (step 17g). `blend_creation_proportion_shapes`'s override hands each tree's
  blended models, its root, its three samples' roots and the weights to the models' seam after the tree's loop
  (`preburst_models_shaped`), which makes a morph of the tree's compiled model whose keys are the samples' compiled
  models (sonarlib's `sl_ninja_morph_create`), once for a set of samples, and the tree's draws draw that morph at the
  weights: core's morph targets blend it on the GPU, and no model byte is read. The character maker's preview
  (`TCMCharacter`, which blends every frame) and each character whose preview samples
  `TChCrLoadReq::load_preview_models` loads, the player among them, draw so; the game still writes their vertices,
  which no draw on the kit reads. A model the game writes is drawn by the kit as well, with the write as a value (The
  game's writes into a model, below). A shape motion's draw, the jellyfish's, the slimes' and Vol Opt's door's, draws
  on the kit as well: `draw_chunk_model_with_shape_motion`'s override opens the tree's draw with the shape motion and
  its frame (`preburst_chunk_open_shape`), and the models' seam makes a morph of the tree's compiled model whose keys
  are the motion's keys, once for a motion and a tree (`preburst_models_shape_motion`, sonarlib's
  `sl_ninja_shape_create`), from the rows the import lays out (The importer, below, `preburst_shape_motion_rows`); the
  frame's weights are the two keys' around it, as Ninja's sampler finds them (`sl_ninja_shape_weights`), and core's
  morph targets blend them on the GPU. `sample_shape_node_vertices`' override then blends no vertex list, as no draw
  reads one, and steps the rows as the game does. What the kit does not draw yet takes the game's own path, on GX's
  stubs, counted: a shape motion whose tree has no morph (`shape_motion_failures` in `--models-report`, logged); a
  blended tree whose walk has no morph; and a blended model drawn alone. A walk begun at a node inside a bound tree (a lid's light node, `TOCapsuleLabo::render`) draws that tree's
  binding from the node, found by any of its nodes (sonarlib's `sl_ninja_bindings_find_inner`). A leaf whose model the
  open tree does not hold (a tree the game hung another under, `clear_chain_flags`), and each leaf of a tree no load
  bound (a copy of a tree's nodes, the De Rol Le's tentacle), draws its model alone by the model's own binding, which
  the import compiles for every model body, at the leaf's node, as a draw opened over the open one. A chunk tree of
  the game's code, which the host build keeps in the executable's data where no load binds it
  (`debug_cylinder_object`, the rope's colliders' `debug_chunk_b_object`), is compiled from its host structures once,
  at its first draw, and bound at its root for the run (`preburst_models_compile_host`, sonarlib's
  `sl_ninja_compile_chunk_host`): each is logged and counted (`host_compiles` in `--models-report`), and a tree on the
  host's stack or heap is not compiled. Only a model nothing bound draws nothing, and counts as unbound. The objects'
  shadow pass (`render_shadows`)
  draws its trees a second time, each with an id of its own, in the shadow pass's views (The game's shadow pass,
  below). Each takes the game's lights and fog when it closes (The lights and the fog, above). A run of leaves also
  takes GX's culling and stage 0's swap as the screen's seam holds them when its leaves are drawn (a queued Ginja
  node's at the queue's draw), so the Gol Dragon's flash, which `set_tev_swap_channels(3, 3, 3, 3)` reads in alpha
  until `init_tev_swap`, draws so on the kit; `preburst_chunk_swap` and `preburst_ginja_swap` check it.
- **The game's shadow pass**, `seam/view.c`, `seam/texture.c` and `seam/chunk.cpp`. The game draws its casters from
  a light above the camera into the EFB's top left square of 256 pixels (`begin_shadow_map_pass`), copies them to its
  shadow map as IA4, clearing what it copied (`end_shadow_map_pass`), and projects the map onto the receivers, the
  scene's sections of flag 0x10, the shadowed objects' nodes and the first boss's floor, by an extra TEV stage after
  their records' (`render_projected_shadow_receiver` to `TScene::apply_single_screen_state`). The pass's overrides are
  seams with the game's lines: the pass's viewport, scissor and frustum go to the draws' state, and the light's view to
  `preburst_view_shadow_begin`, which opens a view clearing the square to the copy clear and gives the casters' draws
  views in the light's view, all marked `SL_VIEW_SHADOW_MAP` and laid out against the frame's pixels;
  `preburst_view_shadow_end` copies the pass's last view to the shadow map's copy target
  (`preburst_texture_copy_target`), RA4 with the copy's clear, and the maps bound to the map's texels sample the
  target from then on. The receiver's stage, DECAL of map 1 by coordinates 1, the positions through texture matrix 0,
  goes to the TEV seams (`preburst_draw_tev_stage`, `preburst_draw_texgen`), whose state is GX's one TEV state for the
  screen's strips and the Ginja draws alike (seam/screen.c, `preburst_draw_tev`); the receiver's end is the game's own
  `TScene::apply_single_screen_state`, which ends the counts and the flag and leaves the stage set, as GX does. A
  Ginja run takes the state as it stands when the console draws it (`ginja_assign`): under the render flag 0x80000
  and Ginja's post counts, the stages and generators the counts add, which the kit draws after each record's
  (`SL_NINJA_DRAW_EXTRA_STAGES`), and while indirect stages are set, those and the stages' uses of them, which offset
  the records' coordinates (the desc's `indirects`). With `sonar.video.shadows` on, core hides the
  pass's draws (class `SL_DRAW_CLASS_BLOB_SHADOW`, reason `shadow_map`), so the copy holds the clear and the
  receivers show nothing of the game's own shadow under core's. A run's end prints the passes and their copies on its
  `preburst_view:` line (`shadow_passes`, `shadow_copies`), and `--models-report` the Ginja sections drawn with the
  stage (`extra_drawn`). `preburst_view_shadow_map` and `preburst_ginja_post_stages` check them on the null sink,
  the latter with an indirect stage held over a record.
  `--models-report` prints the counts as a `preburst_chunk:` line: the trees, the nodes drawn, the kit's calls and
  sections, the draws unbound and those left to the game's path (`written_draws`), the vertices the kit summed on the
  CPU, the blended trees drawn by their morph and those on the game's path (`shaped`, `shape_misses`), the shape
  motions' trees drawn by their morph (`shape_motions`), and the kit's calls given a written model's values
  (`value_draws`), with the blends' and the shape motions' counts on the `preburst_models:` line.
  `preburst_chunk_*` draw trees the test compiles and binds, with poisoned models, through the game's
  `draw_chunk_object`, its walk and its leaf: one kit call a tree, a hidden node left out, a nested draw,
  stable ids, two objects' draws of one tree that keep their own ids when the game's walk takes them in the other order
  (`_object_owners`), no vertex summed on the CPU, a blend drawn as the blended bytes compiled draw, a shape motion
  drawn at three frames as the bytes of its keys' blend compiled draw (`_shape_motion`), and a scrolled
  list's model drawn as the scrolled bytes compiled draw, with the list never read or written (`_written_values`).
  `preburst_bind_reads_nothing` draws the trees of a block of the package's file and draws the same frames with the
  block's bodies poisoned after the bind.
- **The Ginja draws**, `seam/chunk.cpp` (step 17e). The game's Ginja models, drawn by `kits/ninja` from the trees the
  import compiled and the models' seam bound, on the chunk draws' stack, ids and scene's view. Each of the game's five
  entry points, `draw_ginja_object`, `draw_ginja_model_with_motion`, `draw_ginja_model`, `draw_ginja_motion` and
  `draw_ginja_motion_link`, opens a draw of its root before the game's own walk and closes it when the walk returns.
  The walk's leaves, `queue_model_draw_matrix` for the two walks through Ginja's model queue and
  `draw_ginja_model_lists` for the other three, hand each node's model with the game's current matrix and draw state
  to the seam instead of loading GX's matrices and reading the model, and the close draws the tree by one
  `sl_ninja_draw_ginja` call a run of leaves in the same state: the queue's with sonarlib's `SL_NINJA_GINJA_QUEUED`,
  each node's own matrix for its normals and environment, with GX's texture matrices as the game loaded them
  (`seam/gx_stubs.c` keeps matrices 0 to 9), the lists `set_ginja_draw_list_mask` sets and the flags of
  `set_ginja_draw_flags` and `model_render_flags`. Of the game's texture list, which runs to hundreds of textures,
  a call makes only the ones the model binds (sonarlib's `sl_ninja_model_textures`) and the one its start state
  holds, and leaves the rest empty, as the draw reads no others. A queued node is drawn in the state of the tenth queued
  since the last or of `flush_model_draw_queue`'s call, as the console's queue draws it. The matrix loads of the walks
  (`load_ginja_model_matrices`, `render_matrix_chain`, `render_model_tree`) and of `end_ginja_model_draw` are left
  out; the close leaves GX's blend, depth and alpha test and texture matrix 4 as the console's draw leaves them. The
  seam takes every leaf, so the three overrides keep none of the game's GX lines: a leaf of a tree nothing bound, or
  of a model no node of the binding has, draws nothing and is counted unbound. A tree with a model the game writes
  draws on the kit with the writes as values (The game's writes into a model, below). `--models-report` prints the
  counts on a `preburst_ginja:` line: the draws opened, bound and unbound, the leaves, queued and drawn by a node,
  those nothing bound, the kit's calls, those given a written model's values (`value_draws`) and sections, and the GX
  calls inside bound draws. Each draw takes the lights, channel colors and fog GX
  holds at its close, after the queue's flush, and its binding's class, as the chunk draws do (The lights and the fog,
  above). `preburst_ginja_queue_one_call`, `_texture_matrix4`, `_lists_mask`, `_ids_stable` and `_lights_fog` check
  them on the null sink, and `_written_values` a scrolled and re-textured model drawn as the written bytes compiled
  draw.
- **The game's writes into a model**, `seam/models.cpp` and `seam/chunk.cpp` (step 17g). Three of the game's functions
  write a model's own data each frame or at a state change: `scroll_chunk_plist_uvs` adds a step to the coordinates
  of the strips after a texture chunk and clears its clamps (the last boss's room, water and light shafts),
  `scroll_ginja_mesh_uvs` adds a step to a Ginja model's 16-bit coordinates and may set its first records' wraps to
  repeat (the map sections' scrolling layers, doors' lock beams, warps, screens), and
  `set_ginja_model_texture_slot` sets the texture index of its first records (doors' and switches' states). A bound
  model's bytes are never read by a draw, so each is a seam that hands the change to the models' seam as a value, by
  the model's address: `preburst_models_plist_scrolled` (the list's models are found once, by the model's pointer to
  the list, among the models of the list's block, and kept until a load or free over either), which reads and writes
  nothing of the list; `preburst_models_ginja_scrolled`, after the game's own test of the record's texture, which
  steps no coordinate and flushes no cache; and `preburst_models_ginja_slot`, beside the game's own write of the
  parameter's index, which the game reads back. The values are the steps' sums by texture index, the lists whose
  wraps repeat and the slot. A draw of a tree takes the values of the models its binding has when it closes
  (`preburst_models_tree_values`: nothing while no model is written, a range check a node otherwise) and gives them
  to the kit as `sl_ninja_uv_offset` and `sl_ninja_texture_write` entries: a scroll is a texture transform sonarlib
  blends between ticks, a slot or a wrap another texture or sampler of the same sections. A load or free over a model
  forgets its values. A scroll of a list no bound model has is counted (`unresolved_writes` on the
  `preburst_models:` line, with `written`, the models whose values are held) and moves nothing.
- **Looping motions**, `seam/chunk.cpp`. `draw_model_motion`, `draw_ginja_motion` and `draw_ginja_model_with_motion`
  give the draw they open their motion's frame and `nbFrame` (`preburst_draw_motion`), which the kit gives each node as
  its phase (`motion_frame`, `sl_xform_set_phase`). Where the frame wraps and a node's pose restarts, as a warp's beam
  does each loop (`TObjAreaWarpForest::run_task` adds 4 a tick and goes back to 0 past 30), sonarlib does not blend
  back across the whole loop: with smooth motion on (`sonar.video.smooth_motion`, the default) the pair goes on at the
  step before to the loop's last key, then comes in from before the restarted pose to it; off, it holds the restarted
  pose between the two ticks. A loop that closes blends on. The two-motion blends, `draw_model_blend_motion` and
  `draw_ginja_motion_link`, give none.
- **The game's 3D strips**, `seam/strip.cpp` (step 17i). The particle strips, trails, lines and fans the game writes
  with `GXBegin` each frame, drawn on sonarlib's Ninja kit as frame meshes in the scene's view (`preburst_view_draw`),
  with no GX call. The overrides of the four functions that write them, `emit_particle_strip_vertices`,
  `draw_untextured_trail_strip`, `draw_line_list` and `draw_tri_fan_3d`, keep the game's arithmetic and write the
  vertices into the seam's buffer (`preburst_strip_begin` and `preburst_strip_end`), and the seam draws each strip as
  one frame mesh through the screen's seam (sonarlib's `sl_ninja_screen_draw_world`), in the state the callers' setups
  handed the screen and in the view's world, the camera given by `load_camera_view_matrix`'s override as the position
  matrix. A line's width, `current_line_width` in sixths of a pixel, is drawn as quads that wide. A strip's id is the
  game's object that draws it (The game's objects, below) with its family and its vertices' offset in the console's
  memory, hashed, and its count of that key's strips in the object in the frame, so a strip has the same id from frame
  to frame and run to run and the presenter blends it with its last frame. The strips are drawn without the scene's
  fog, which 17f's `preburst_lighting_for_draw` can now give. Each run's report prints a `preburst_strip: particle <P>
  trail <T> line <L> fan <F> tev <V> dropped <X> refused <R> untextured <U>` line, which `preburst_city` compares
  between its two runs; neither route reaches the four functions yet.
  `preburst_strip_families`, `_two_stages` and `_ids_stable` check the meshes, the telepipe's strip and the ids on the
  null sink, two objects' strips of the same vertices among them, and `preburst_strip_hash` the frames' hash over two
  runs.
- **The telepipe and the refractions**, `seam/screen.c`, `seam/view.c` and `seam/texture.c` (step 17j). The
  telepipe's marker (`TTelepipeMarker::render`) and a refracting particle
  (`TParticle::draw_particle_refraction_quad`) are particle strips drawn through two TEV stages: the particle's
  texture, then the scene's capture at map 1, by coordinates projected from the positions through texture matrix 0,
  over it (DECAL, `setup_particle_tev`) or blended in (BLEND, `setup_capture_blend_tev`), its coordinates offset by an
  indirect lookup of the indirect control's texture at map 5 (`setup_indirect_tev_ordinary`, a half of each texel
  through the indirect matrix). Their overrides hand GX's TEV calls, in GX's values, to the TEV seams
  (`preburst_draw_tev_counts`, `_tev_stage`, `_texgen`, `_indirect_stages`, `_indirect`, `_tev_indirect`,
  `_tev_direct` and `_indirect_matrix`), which hold them as GX holds its registers, and the strip's draw gives them to
  the Ninja kit as the world's `sl_ninja_screen_tev`, with the textures bound to the maps they read, the texture
  matrices and the maps' sizes; the kit draws them through core's combiner, its indirect stages included, so no GX
  call is left on the path. The scene's capture (`capture_viewport_texture`, 640x480 of the frame as RGB565) goes to
  `preburst_view_capture`, which ends the scene's view there, so that the 3D drawn after it goes in a view after the
  copy, and records core's copy of that view to the capture's copy target (`preburst_texture_copy_target`) at the
  first draw that reads the capture's texels (the textures' watch, `preburst_texture_watch`), or at once with the
  game's clear: a frame whose capture nothing reads copies nothing. The indirect control's texture, which the game
  writes each tick (`TEffIndirectCtrl::copy_and_flush_texture`), is made again when next drawn
  (`preburst_draw_texels_changed`). A run's end prints the strips drawn so on its `preburst_strip:` line (`tev`) and
  the captures and their copies on its `preburst_view:` line (`captures`, `capture_copies`).
  `preburst_strip_two_stages` draws the telepipe's strip on the null sink.
- **The water and the floor reflection**, `seam/chunk.cpp`, `seam/screen.c` and `seam/view.c`. The game's water is
  Ginja draws under the TEV state the refractions set: the rivers' and the seabed's sections of flag 0x200 are drawn
  under `setup_indirect_tev_ordinary`'s indirect stage, and the 0x400 sections' models
  (`TIndirectEffectDrawTask::render`) and the ripple rings (`setup_particle_tev`) add a stage that reads the scene's
  capture at map 2 or 1. A Ginja run takes that state as it stands at its draw (The game's shadow pass, above), so
  the kit draws the warp and the capture's stage as the console does; the rings drew black while the capture's stage
  went to GX's stubs. The floor reflection (`TFloorReflection`, the areas whose floors mirror the scene) draws the
  mirrored layers, copies them with a clear to its render target (`GinjaRenderTarget::copy_efb_to_texture`, to
  `preburst_view_capture` with its clear), and the floors' setup (`setup_projection_texture`) blends the copy over
  them by the same projection as the refractions'. Their overrides hand the stage and its generator to the TEV seams
  and keep the game's lines.
- **The game's objects**, `seam/objects.cpp`. The owners of the draws' ids, so that the presenter, which blends a draw
  between two ticks with the draw of the same id in the last, blends each of the game's objects with itself. The
  overrides of the game's walks of its objects' draws, `TObject::render_nodes`, `render_deferred_nodes` and
  `render_shadows_for_each_node`, mark each object's `render()` and `render_shadows()` by `preburst_object_begin` and
  `preburst_object_end`, and every chunk and Ginja draw, 3D strip and light between them takes an id of the innermost
  object open, the key of what it draws (a binding's owner, a strip's key, a light's slot) and a count of that pair's
  draws in the frame: core's keyed owners (`sl_owner_begin_keyed`, `sl_owner_id`), which the seam only marks, beginning
  those still open again in each frame that opens after them. Each pass counts its draws apart: in the shadow pass and
  a split screen's tile the key is mixed with the pass's views' tag (`preburst_view_pass`), so an object the shadow
  pass draws in one frame and not the next (`TObjEnemy::render_shadows` behind its actor's flag) blends its scene draw
  with its scene draw, never with a draw in the light's view; `preburst_view_pass_ids` checks it. An object is its
  offset in the console's memory (or in the program's data, for one the program holds), retired in core
  (`sl_owner_retire`) when `TObject`'s destructor's override tells the seam it ended (`preburst_object_gone`), so an
  object made where another ended never blends with it. The
  model's owner alone, which every object that draws the model shares, would blend one object with another's matrices,
  texture scrolls and fades whenever the frame's order changed. A draw outside every object (one that `TMainTask` or the
  main loop makes itself) keeps its key's id, with a count of the key's draws in the frame; an object the game renders
  by calling its `render()` itself, outside the walks (`TDeferredRenderQueue::render_queued`, a mag's child,
  `TObjControl`), draws as part of the object open then, with ids in that object's order.
- **The census of GX's state**, `seam/gx_census.c`. Each call of a stub of GX's view and draw state, the viewport,
  scissor, scissor box offset, projection, current position matrix, z mode, z compare's place, blend, alpha compare
  and culling, that sets another value than the draws' state holds is pending, by its caller, until a setter of the
  draws' state (`preburst_draw_*`) or a stub's call of the held value sets the state again; a draw on the seams that
  reads the state meanwhile (`preburst_view_draw`, the screen's draws, and the chunk and Ginja draws' culling, depth,
  blend and alpha) counts the call's leak, once a call, as GX would have drawn it otherwise. `GXSetColorUpdate`'s calls
  are counted and never pending, as no draw on the seams reads it. Each run's report prints a `preburst_gx_census:
  leaks <L> viewport <calls>/<changes>/<leaks> ...` line by family, and `--models-report` a
  `preburst_gx_census_caller:` line for each caller and family, the caller and the first draw that read one of its
  calls as offsets from `preburst_gx_census_read`, for `addr2line`. The shadow pass's leaks are gone: its overrides
  set its viewport, scissor and projection on the draws' state, and its casters draw in views of their own (The game's
  shadow pass, above). No blend leaks: a Ginja tree the game writes draws on the kit with its written
  values (step 17g), so `apply_ginja_material_params` no longer runs on the game's path, and since the proportions'
  blend draws on the kit, `set_chunk_blend_depth_mode` sets none. `preburst_gx_stubs` checks the census's counts.
- **The boot**, `seam/boot.cpp`. `main`'s override records each phase of `main_phase_table` the game enters, for
  the run's line. `preburst_boot` checks the logos; the boot's scenes, the agreement, the time set and the title; the
  opening movie; and the logos again, in order, with the presses of `tests/boot_input.txt` as the player's.
  `tests/city_input.txt` goes on through the maker to a character saved, the episode select and the principal's opening
  message into Pioneer 2, phase 14 from frame 3308, and walks there from frame 7500; `preburst_city` checks it. By hand:
  `SDL_VIDEO_DRIVER=offscreen build/preburst_port --package preburst.pkg --headless --ticks 9000 --input-script
  tests/city_input.txt --check-texels`, whose line ends in the phases `1 10 3 5 6 14`.
- **The boot's logos**, `seam/logos.cpp`. `TLogo` shows every logo of the boot in turn, SEGA's, Sonic Team's and the
  middleware's (Sofdec, ADX and Dolby), each a screen that fades in for 32 frames, holds for 61, counted in its own
  `run_task`, and fades out for 32. Its override (`override/TLogo_run_task.cpp`, a change) asks `preburst_logo_skip`
  each frame, before the screen runs: with the port's setting `port.skip_logos` on, the default, a press of Start or A
  on any controller, or the keyboard's confirm key, ends the screen at once. While it holds, its count is put at its
  end, so it fades out by its own code; while it fades in, its fade-in is put away and the screen's fade-out, with the
  screen's own callback, starts from the fade-in's level. The fade-out is the console's, 8 levels a frame, and the game
  goes on by its own steps; a file read the game queued holds the press until it is done. Off, each logo holds its full
  time, as on the console. The overlay's page for the game has the setting; `--set port.skip_logos=false`, or a device
  script's step `0 set port.skip_logos=false`, turns it off for a run. `preburst_logos` checks it
  (`tests/logos_test.cmake`).
- **The players**, `seam/player.cpp`. Where the game's player in slot 0 of `player_slot_table` stands, read through the
  game's headers for the run's `preburst_player` line, which `preburst_city` reads to see the walk move the player;
  and, for the `preburst_items` line, the floor, the player's HP, TP, level, experience and meseta and its inventory's
  records as a character save takes them (`TPlyItem::run_state_query`), each item's `data1` bytes and its `data2`
  word with its equipped flag. `tests/forest_fight_input.txt` is `tests/forest_input.txt`'s way into Forest 1 with
  its presses six retraces later, and goes on through the first room's fight, an enemy's drop, two boxes and the
  warp at the area's start back to Pioneer 2, then through the main menu's item pack there (the dropped Handgun
  equipped for the starting saber, the Frame taken off, a Monofluid refused and one fed to the mag) and End game's
  save to the card. `preburst_forest` checks by the items line that the fight gave experience, the pickups meseta
  and an item, Monomates were used and the item pack made its changes, and by the card line that the save rewrote
  the character (`tests/forest_test.cmake`). The six retraces are for the drop: the game seeds its drops once from
  `rand()` (`TItemDrop::create_drop`), and at `forest_input.txt`'s own retraces no enemy of the fight leaves an
  item. The presses past Forest 1's load are recorded, not written by hand: `./preburst record-forest` builds, plays
  the fight under gdb with no window and no sound, a driver choosing the pad at each read from the game's state
  (`tests/record_forest.py`, `tests/record_forest_gdb.py`), and writes the presses down with the ticks the test's
  entry in `CMakeLists.txt` takes. It is for when a change moves a frame or a position and the fixed presses miss,
  and it is no part of `test` or the gate.
- **The console's state**, `seam/player.cpp` and `tests/console_state.watch`. The console in Dolphin is the measure
  of the game's behavior: the same presses on both, the same named values compared at the same game ticks.
  `--state-trace <file>` writes a row each game tick (`actor_frame_tick`, +1 a main-loop update on both, while a load
  counts none on either side, so the rows line up on the game's state, never on time; the game sets it back to 0 as
  the game proper starts, phase 14, which `sl-capture` takes as the trace's next part): the phase, the floor, the pad
  the game read for the next tick (`pad_status[0]` as its two PADStatus words), `rand()`'s state, the counts of
  entities, players and enemies, the player's position, direction, mode, HP, max HP, TP, level, EXP, meseta and item
  count, the first 16 entity slots' ids, enemy kinds and HP, and the 32 story-flag words of the first difficulty,
  read from the port's objects by field name (`preburst_state_trace_line`). The row of a game tick is written at its
  last sonarlib tick boundary, where the game has read the next tick's pad. `tests/console_state.watch` names the
  same values at the console's addresses (pointer chains for the player's and the entities'). sonarlib's
  `sl-capture trace --boot <the disc> --watches tests/console_state.watch --pad <the port's trace>` plays the pad
  the port's game read into Dolphin's Pipes controller, each on the tick it was read, reads the watches each tick,
  and `sl-capture compare-trace` names the first tick at which each value parts (sonarlib `docs/testing.md`, State
  traced in Dolphin). The run takes a card in slot A (`--set Dolphin.Core.SlotA=1`, a raw card in the run's own
  user folder), as the port's runs start on a newly formatted one. It is no part of `test` or the gate.
- **The floors**, `seam/floor.cpp` (step 16d). A headless run cannot walk a new character to the Caves, so
  `--start-floor <episode>:<floor>` asks the game for a floor the way its own warps ask. Once the offline game, phase
  14, stands in Pioneer 2 of the episode the menus chose with the local player made and no floor change pending, the
  seam runs, once, what the quest VM's `go_floor` opcode (`qst_op_go_floor`) runs:
  `floor_transition_state.set_next_floor` with the floor and the map variant the game drew for it
  (`get_floor_map_terrain`), `mark_area_change_pending`, `send_inter_level_warp_all` and
  `send_6x21_inter_level_warp`. The offline game's next frame answers the pending change with
  `run_offline_area_transfer`, the teleporter's load. `main`'s override calls `preburst_floor_poll` after each
  `update`; without the option it asks nothing. The run's `preburst_floor` line gives the episode, floor and area the
  game stands on and the updates at the ask, at the arrival and at the end. `tests/episode1_input.txt` and
  `tests/episode2_input.txt` are `tests/city_input.txt`'s presses to the episode select, each choosing its episode,
  with no press after Pioneer 2's load. Two passes for test runs follow the arrival: `--rooms` puts the player at each
  row, room and wave as `p_setpos` puts it, and `--fights` at each room and wave of the enemy rows until they are
  gone, keeping the character standing by the game's own `restore_hp` and Reverser, so that a driver's presses fight
  every enemy of the floor (`preburst_floor_fights_get`, the `preburst_fights:` line); `--fights-level` first sets
  the player's level as a battle's `char_level` rule does (`TObjPlayer::apply_battle_level_reset`), and
  `--fights-limit` stays longer at a group (a boss) than the 5,400 updates; `--fights-exit` goes on after the last
  group to the area warp the game makes on the floor (a boss arena's, after the death), for the driver to take,
  and ends on the floor the warp's load reaches, or in the ending an ending's warp starts (the
  `preburst_fights_exit:` line).
- **The draw distance**, `seam/distance.cpp`. sonarlib's `sonar.video.draw_distance` (its docs/rendering.md,
  Distance and detail) on the game's hiding by distance, for the drawing alone. At `game`, the default, every hook
  gives the game's answer. At `far_plane` the game's tests of a distance answer the drawing out to the view's far
  plane, while the game keeps its own answer. The hooks are the tests the census found behind the enemies, the
  objects, the items, the boxes, the blood and the map:
  - the view depth of `TObjBase::update_object_view_visibility` and `classify_actor_view_detail`, which the set
    objects, most enemies, the bosses and the sunbeams (`TKomorebi`, 400) test in their render, each with its own far
    depth (400 to 650 for most, 1000 for bosses), and of `is_point_on_screen`, which the items on the floor and the
    mags test;
  - the corpse marks' 150 across the ground (`TDeadSpot::render`, the blood where an enemy fell);
  - the boxes' fade by distance, out past 300 across the ground and in a step a tick within it
    (`CameraDistanceFade::update_visibility`), which the drawing takes as faded in whole;
  - the classes' own copies of the view-depth test (`TObjCamera`, `TObjContainerIdo`, `TObjHashiBase`), the doors'
    700 from the camera (`TObjDoor::is_visible`), the footprints' 150 (`TPlayerFootStamp::render`), the floor-14
    gates' 400 (`TObjWarpBoss`, `TObjWarpBossMulti`, `TObjCityMainWarpChallenge`) and the lens flares' 10 x scale.x
    from the player (`TEF_LensFlare::is_player_out_of_range`; a range of zero stays hidden). Each open-codes its
    test with helpers and a camera that the near hides and the geometry share, so no callee carries the far limit:
    each hook is one condition on `preburst_distance_within`;
  - the talk objects' test of a player within 70 across the ground on their floor
    (`TOQuestTalkBase::update_active_state`, activation 1, in the object's state 0), whose `active` the update keeps
    to offer the talk and the renders read to draw the lit model: the Rico capsules' turning cone
    (`TOCapsuleAncient01::render`), the lab capsules' light (`TOCapsuleLabo::render`) and the talk objects' model in
    motion (`TOQuestTalkBase::render`). The test is the update's, which decides the talk, so each render asks
    `preburst_distance_talk_active` (`seam/player.cpp`) for `active` instead: for the drawing it answers the test out
    to 70 times the factor, so at `far_plane` every capsule drawn shows its cone, which the update turns every tick
    whether it shows or not, while the game keeps its `active` and its talk;
  - the map's sections and listed rooms farther than the scene root's radius, which cull modes 0 and 2 hide
    (`cull_sections_within_map_radius`, `update_room_visibility_from_camera` with `check_object_in_view_cone`), in
    `TScene::render`, where the cull is chosen: the drawing culls with the radius times the factor, draws, and culls
    again with the game's radius, so the sections' marks, which lie in the scene file outside the scene's block, are
    the game's when its draw ends and the scene is drawn once. It culls in the translucent pass too, which the game
    draws with the opaque pass's marks. Mode 1 (online, and split-screen Forest 1), mode 3 (the reflection pass
    alone) and the 10000 view depth of a room's objects (`update_room_object_visibility`) stay the game's.

  At `far_plane` a frame holds up to 6,555 draws (Ruins 2) and more than 4,096 transforms (Ruins 3): the adapter's
  `max_draws` and `max_xforms` of 16,384 are sized for it, and its comment has the sweep of the floors.

  The display's wider sides take the same hooks. The game hides an object past the left or right edge of its 4:3
  screen, x 0 and 640 (`near_dist` beyond them for the doors), in `TObjBase::update_object_view_visibility`,
  `classify_actor_view_detail`, `is_point_on_screen` and the classes' own copies (`TObjCamera`, `TObjContainerIdo`,
  `TObjHashiBase`, `TObjDoor::is_visible`); a display wider than 4:3 (sonarlib's `sl_render_get_widening` above 1)
  shows 320 times the widening less 1 more on each side, where those objects popped in and out as the camera turned,
  right beside the player. Each edge test asks `preburst_distance_on_screen` after the game's own fails, which
  answers the drawing out to the display's edges, by the widening read once a frame. It is a condition of its own,
  apart from the draw distance's factor: at `game` too. `is_point_on_screen` asks for the object drawn now rather
  than the point's block, as a mag asks at its owner's centre. Widescreen off, or a 4:3 window, every hook gives the
  game's answer (`tests/game_distance.cpp`, `preburst_distance_edges`).

  The game decides in an object's render, and the render writes the object: the visibility the simulation reads (a
  door's, a boss's `is_visible`), a box's in-view mark the lock-on cursor reads, the flag that defers its draw, a fade's
  alpha, and `rand()`. So the task tree's walks (`TObject::render_nodes` and `render_deferred_nodes`) draw each object
  of the game's pools through `preburst_distance_render`, first for the drawing, its pool block and rand's state
  saved. When a hook answered otherwise than the game, the block and rand's state are put back and the render runs
  again, its draws muted (`preburst_distance_muted`: the chunk, Ginja, strip and screen seams record nothing and take
  no id, so the object's draws keep the ids of its one drawn run, The game's objects above), so the game keeps what
  its own render writes. The drawing's bytes of the block are kept for the frame's deferred pass. An
  object the game alone would draw the same is drawn once. `THeap`'s alloc and free tell the seam of each block.
  The game's draw state is put back with them (`seam/draw_state.cpp`): what the Ginja and chunk model draws read, the
  render flags, polygon masks, material colour, alpha compare reference and unlit flag, and the copies a render keeps
  of them (`pso/render/model_render_state.h`, `render_util.h`, `MaterialAlphaCompare.h`, `RenderSbssGlobals.h`). A
  render sets them for the draws after it and they carry from one object to the next, so an object the game hides,
  drawn for the drawing alone, would otherwise hand the next object's render its own colour, which `TObjPlayer` keeps
  in its block (`RenderMaterialState::save`). State whose setters write GX's as well, as the depth and alpha settings
  (`depth_buffer_settings`) do, stays as the drawing set it, with GX's own. The values a render writes into the models
  (`seam/models.cpp`, a UV scroll or a texture index, step 17g) are logged with the value each had before
  (`preburst_models_keep`). When the drawing's run changed one, the run is tried again from the game's bytes, its draws
  muted. A write the trial makes again comes from bytes the put back undid, as the laser fence switch's scroll by the
  steps its update sums in its block, gated by a tick kept there too (`TLazerFenceSw::draw_laser_beam`,
  `TObjComputer::draw_model`), and gets back its value from before, as the drawn draws already took the run's values.
  Kept, the switch's console text, drawn beside the game's view or past its distance, scrolled every tick by the whole
  sum of its steps so far, one more every 5 ticks (39 a tick after 197 ticks in Forest 1), where the game moves 1 in 5
  ticks. A write the trial does not make again comes from state outside the block, as a global gate the first render of
  a shared model in a tick sets (`TKomorebi::render`, `TObjDoorKey::draw_active_beam`, `TOComputerMachine01::render`),
  and stays, so the game's objects drawn after it find the gate set and the model moves once a tick
  (`preburst_distance_model_writes`). A gate in the block with a fixed step (`TObjSeabedSuisoBrakable::pre_draw`) is put
  back as well, so such a model the drawing alone shows stands at its first step until the game draws it. What else a
  render writes outside its block is not put back, the trial repeats it, and a render that takes or frees a block while
  it draws for the drawing keeps the drawing's state, which the log says once.

  The proof is a replay's state: `--state-hashes <file>` writes, at each tick, a hash of every live block of the
  game's pools, their sizes and bytes in address order, of rand's state and of the draw state (sonarlib's
  `sonar/dev/state.h`). The host's pointers are left out as values (a pointer into a block counts as that block's
  rank and offset, any other word in the host's pointer ranges as one mark), as they move with what the drawing
  allocates. Two runs of the same presses, one with the setting and one without, both under `setarch -R`, must write
  the same file (and so must one with `--set sonar.video.widescreen=true` and one with `=false`, at a 16:9 `--display`
  on the GPU, the null sink widening nothing):
  `setarch -R build/preburst_port --package preburst.pkg --headless --ticks 14600 --input-script
  tests/forest_fight_input.txt --goldens <scenes> <dir> --display 640x480 --set sonar.video.draw_distance=far_plane
  --state-hashes far.txt`, and the same without the `--set` into `game.txt`. Two runs at `game` differ as well in
  the few ticks a file load's block lives that holds bytes the game does not write the same each run (Forest 1, about
  tick 3530), and from the first item on, at every tick, when the pools landed apart, as they do in some runs (64 MB):
  an item's amount is kept xor the low 32 bits of its own address (`TItemObject::encoded_amount`). Not hooked yet:
  the ambient particle sources and pods the game spawns and updates by distance in their `run_task`
  (`spawn_decorations_in_range`, `TObjParticle::run_task`, `TParticleCtrl::run_task`), which decide what updates, not
  only what draws. Parts a parent draws itself, the near hides (the
  sunbeams' within 40 of the camera, `TObjMapObject::is_in_view_depth`) and the tombstones' labels, shown by the
  nearest tombstone within 40 to 50 of the player, keep the game's distance. So do the rest of the renders' tests a
  census of the game's renders found (d1203): the rain's streaks, 300 from the camera (`TObjRain::draw_streaks`), the
  near hides of the doors, the map objects and the sunbeams, and the tests of a player's distance that are the game's
  play, not its drawing: a jellyfish's vanish as a player comes near (`TOKurage`), the doors' and fences' opening, the
  lobby's ball (`TObjGoGoBall`) and a speech bubble's tail (`TWindowFukidasi::draw_tail`). The game's shadow pass keeps
  its range too: its walk (`TMainTask::render_shadows`, through `render_shadows_for_each_node`, not the seam) draws the
  casters, the NPCs and most enemies among them (`TObjEnemy::render_shadows`), into its map of the ground around the
  shadow light above the camera, and their renders test `is_in_shadow_range` there (the distance across the ground
  and the caster's radius within about 92 of the light), the reach of the map itself, which a caster farther away
  would miss. The floor reflection, drawn from that walk (`TFloorReflection::render_shadows`), draws its layers
  through `render_nodes`, and so through the seam.
- **MusyX's groups**, `seam/musyx.c`. The game's push of a sound group (`SoundControlState::update_sound_bank_load`)
  hands MusyX its project, pool and sample directory converted to the host's order by `kits/musyx`, and its pop
  (`SoundControlState::pop_sound_groups`) frees those copies.
- **The movie.** `TMovie::TMovie` makes no player until step 19 reads the game's SFD movies, so the movie phase ends
  before its first frame, the game's own path for a player that failed.
- **The disc's other programs**, `override/LaunchDol.cpp` and `seam/boot.cpp`. The title's WEBSITE, and the network
  setup the game opens when no settings are saved, hand the console over to `switcher.dol`, which starts
  `iwanaga.dol`, the disc's web browser, whose end boots the disc again at its logos. The game's `LaunchDol` jumps into
  the image in assembly no host runs, so its seam hands the start to the Dolphin SDK kit
  (`sl_dolphin_sdk_start_program`), which names the program in the log and boots the disc again through
  `OSResetSystem`'s restart: the port starts again at its logos, as the console did when the browser ended.
  `preburst_website` chooses WEBSITE (`tests/website_input.txt`) headless, and sonarlib ends a run a device script
  drives at its reset, so the run ends there; the test checks the kit's line for the browser, the one reset and no
  panic.

## The rules

- **The decompilation is never edited.** `./preburst check` proves this at every configure.
  - A change that keeps the match goes upstream to pso-decomp.
  - The fields and records read at the console's raw offsets and sizes are named by sonarlib's `layout` rewrite
    pass, as the build runs, in the build directory.
  - The integers that hold addresses are widened for a 64-bit host by sonarlib's `host64` rewrite pass, as the
    build runs, in the build directory.
  - Any other change is an override, a shadowed header or a replaced unit, tagged with its kind.
- **Only the seams call sonarlib.** The seam files and the adapter are the only code that includes sonarlib's
  headers. A seam audit will enforce this from the step that first compiles the game's units. Six of sonarlib's
  headers reach the game's code without a call into one of sonarlib's systems:
  - the shadowed type headers include `sonar/legacy/types.h`;
  - `sonar::legacy` forces `sonar/legacy/compiler.h` and `sonar/legacy/libm.h` into each unit;
  - the overrides that are C fallbacks of the game's assembly include `sonar/legacy/fp.h` and `sonar/legacy/math.h`,
    the console's instructions, as the forced headers are its compiler and its math library;
  - the overrides of kind `portability` that read or write data in a given byte order include `sonar/endian.h`, whose
    functions are all inline.
- **Generic in sonarlib.** Whatever another GameCube game could use is built in sonarlib, never here:
  - the Dolphin SDK's glue;
  - kits for MusyX, Ninja and Ginja, and AVE-TCP (sonarlib's D55), at their boundaries; CRI's ADX and file system
    are compiled as the game's units;
  - formats;
  - enhancements.

  This repository keeps what only this game has.
- **sonarlib's public API only.** The port uses:
  - the headers that sonarlib's targets export;
  - the targets themselves (`sonar::...`);
  - `SonarPort.cmake`.

  It never names a path inside sonarlib's sources. Today the build pins one sonarlib commit. From sonarlib 1.0 it
  pins a release, whose API and C ABI stay stable across a major version (sonarlib's D50). Moving to a new release
  then changes no code here.
- **Simple to use.** `./preburst` is the one entry point. Nothing needs more than one command.

## Keeping up with the decompilation

pso-decomp keeps changing after it is matched: cleaner sources, folded units, renamed functions. The port takes all
of it with `./preburst update`:

- each override is found again by its function's address, so a rename or a move does not lose it;
- each original that changed is merged into the port's copy three ways;
- the gate runs;
- if anything fails, nothing changes.

A conflict is left in `.sl_port/update/`. Resolve it there and run `./preburst update --resolved .sl_port/update`.

### What the overrides are

There are 332 overrides, and each is there because nothing else can do its job yet. `./preburst status` counts them by
kind; by cause they are:

| Overrides | Cause | What retires them |
|---|---|---|
| 79 `seam` | The game's draws, their state and textures, the frame and its end's wait for the next tick (`present_frame_and_wait_vsync`), the camera's look-at and split tiles, the windows' anchors (`TWindowCtrlScreen::render`, `seam/windows.cpp`) and their layer's (`TMainTask::render_ui`), the menus' rules and the loads' marks (step 2d-5: `TAdDrawLineCtrl::render`, `TObjCMMainMenu::draw_footer_divider` and `TChCrEffWall::render` to the display's edges, `draw_loading_compass` to its bottom right corner, the particle tree over the scene in `run_frame` and `TMainTask::render_particle_effects`, the effects the game projects and draws in its 2D over it in `TParticleBallistic::draw_sprite_quad`, `TLightGlare::render`, `TEF_LensFlare::render` and `TEffStarLight2D::render`, and the quests' load and the cutscenes' bars stretched in `TAdLoadQuestCellGC::render_state` and `TCineCtrl::render`, whose bars' color word is built by value as well), `main` and two sound-bank hooks reach sonarlib, the five relocators bind the models compiled at import where the game loads them and the system heap's free unbinds them (`seam/models.cpp`, step 17c), the five chunk draws' entries, their model setup and end and their leaf draw the bound models on the Ninja kit (`seam/chunk.cpp`, step 17d), the UV scroll hands the models' seam its steps as values of the models whose list it is, which their draws give the kit, and neither reads nor writes the list (`scroll_chunk_plist_uvs`, step 17g), and the character maker's blend hands each tree's weights to a morph of its samples on the kit (`blend_creation_proportion_shapes`, step 17g), and the integrity check reads the importer's record of the player's disc instead of the converted files (`seam/integrity.c`, step 16b's E10) | Nothing: they are the port. Step 17 adds the rest of the game's GX callers |
| 14 `seam` | The Ginja draws (step 17e, The Ginja draws above): the five entry points `draw_ginja_object`, `draw_ginja_model_with_motion`, `draw_ginja_model`, `draw_ginja_motion` and `draw_ginja_motion_link`; the leaves `queue_model_draw_matrix` and `draw_ginja_model_lists`, which keeps its return of 0 where the original falls off its end (a one-off before); the queue's `flush_model_draw_queue`; the draw's end `end_ginja_model_draw`; the walks' matrix loads `load_ginja_model_matrices`, `render_matrix_chain` and `render_model_tree`, left out; and the writes to a model `scroll_ginja_mesh_uvs` and `set_ginja_model_texture_slot`, which hand the models' seam the change as a value the draw gives the kit (step 17g) | Nothing: they are the draws' seams |
| 5 `seam` | The game's 3D strips (step 17i, The game's 3D strips above): the four functions that write them with `GXBegin`, `emit_particle_strip_vertices`, `draw_untextured_trail_strip`, `draw_line_list` and `draw_tri_fan_3d`, and the camera's matrix they load, `load_camera_view_matrix` | Nothing: they are the draws' seams |
| 14 `seam` | The telepipe and the refractions (step 17j, The telepipe and the refractions above): `TTelepipeMarker::render` and `TParticle::draw_particle_refraction_quad`, which set two TEV stages and two coordinates; `setup_particle_tev` and `setup_capture_blend_tev`, the second stage; `setup_indirect_tev_ordinary` and `setup_indirect_tev_alternate`, the indirect lookup, and `TEffIndirectSampler::disable_indirect_tev`, `reset_indirect_tev` and `disable_indirect_tev`, its end; `capture_viewport_texture`, the scene's capture; and `TEffIndirectCtrl::copy_and_flush_texture`, the indirect texture's writes; and the water's (The water and the floor reflection above): `GinjaRenderTarget::copy_efb_to_texture`, the floor reflection's copy, and `setup_projection_texture` and `TIndirectEffectDrawTask::setup_projection_tex_matrix`, the projected stages | Nothing: they are the draws' seams |
| 3 `seam` | The game's shadow pass (The game's shadow pass above): `begin_shadow_map_pass`, which draws the casters from the light above the camera into the EFB's top left square, `end_shadow_map_pass`, which copies them to the shadow map, and `render_projected_shadow_receiver`, which projects the map onto the receivers by an extra TEV stage; each keeps the game's lines and hands the pass's views, its copy and the stage to the view's and the draws' seams | Nothing: they are the pass's seams |
| 3 `seam` | GX's swap tables (The screen above): `init_tev_swap`, `set_tev_swap_mode` and `set_tev_swap_channels`, which hand the screen's and the models' draws the swap of stage 0, as a particle strip and the Gol Dragon's flash read alpha in every channel | Nothing: they are the draws' state seams |
| 1 `seam` | A texture the game loads into a slot (The textures above): `reload_texture_slot_pixels`, which hands the seam the slot's texels so it makes the texture under the load and holds it until its texels change | Nothing: it is the textures' seam |
| 4 `seam` | The radar's view (The scene's views above): `TRaderMapCore`'s `configure_viewport`, `set_view_scissor` and `setup_view`, which hand the screen the radar's viewport, scissor box offset and scissor, and its `render`, which marks the radar's box for its draws' anchor and its view's tie | Nothing: they are the view's seams |
| 1 `seam` | The start of another program of the disc, `LaunchDol` (The disc's other programs, above), whose jump into the program's image no host runs: the seam hands it to the Dolphin SDK kit, which boots the disc again | Nothing: no host runs the console's jump |
| 4 `interpolation` | The owners of the draws' ids (The game's objects above): the game's walks of its objects' draws, `TObject::render_nodes`, `render_deferred_nodes` and `render_shadows_for_each_node`, which mark each object's draws, and `TObject`'s destructor, which retires its place; the first two also draw each object through the draw distance's seam (The draw distance above), an enhancement whose default is the game's draw | Nothing: the presenter's identity is not the console's |
| 31 | C fallbacks for functions the decompilation keeps as assembly: paired-single math, MusyX's DSP effects | Each goes when pso-decomp writes its function in C |
| 11 | CRI's ADX reads its streams in place, big-endian | Nothing: the streams stay the disc's bytes (sonarlib's D55) |
| 14 | Byte order: the game's swaps, the network's ports and addresses, `SubtractiveRng`'s words | Nothing: they are right on either byte order |
| 20 | Values the console laid in its byte order that the game reads or writes a byte at a time, or whose bytes it reads as a word, found by `preburst_puns` (Byte-order puns, below): the card's serial number in the system file, written and compared as the console's bytes, high byte first, a file of pre:burst's builds before 89b3ced, low byte first, taken as the card's and its serial put back high byte first (`TAdSinglePlyChrSelectGC::reset_save_header`, `check_slot_a_card_save`, `check_slot_b_card_save`, 3); the network configuration's cipher key and blocks, the card's bytes read as four big-endian words (`allocate_network_info_cipher_key`, `decrypt_network_info_cipher_block`, 2); a quest download's seed and CRC words, big-endian as the cipher's words after them (`TQuestVmDownLoadServer`'s `encrypt_download_data`, `unshuffle_and_decrypt` and `verify_checksum`, 3); the keyboard's SI response, whose key codes are its words' bytes (`poll_keyboard_port`, 1); the quests' event flags, bytes the opcodes read and set two or four at a time, the value's high byte at the lower index (`qst_op_get_eventflag16` and `32`, `qst_op_set_eventflag16` and `32`, `qst_op_write_flag_buf_to_event_flags`, 5); a mag's synchro, IQ, photon blasts, color and wrapped flag, the bytes 0 to 3 of `TItemData`'s `data2`, which the port holds in the host's order (`set_wrapped`, `is_wrapped`, `serialize_mag`, `deserialize_mag`, 4); and the telepipe packet's room id, of whose four bytes the console swaps two (`G_SetTelepipeState_6x68`'s `send` and `bswap`, 2) | Each when pso-decomp reads or writes the value by value, through a big-endian accessor or a byte-index macro |
| 2 | Colors built from their bytes and read as a word: the light trails of shots and swings, and the Canadine's fading line, whose life was 16 ticks on the host, not 4 (`TEffStarLight2D::draw_segment`, `TObjEneMe1Canadin_EffLineFade::run_task`) | Each when pso-decomp builds the word by value |
| 18 | The materials' colors in the Ninja chunks' polygon lists, which the importer lays in the host's order as 16-bit words (sonarlib's `sl_ninja_chunk_list_to_host`): the game stores a color as one 32-bit word, whose halves lie the other way round on the host, or writes its bytes at the console's offsets, each the other byte of its 16-bit word on the host. Each writes the color as the chunk's two words, the high half first, found by `preburst_puns`: `TObjEneMe1Canadin`'s, `TObjEneMe1CanadinLeader`'s and `TObjEneMe1Gee`'s `apply_model_color`, `TObjEneMe3Shinowa`'s and `TObjEneMe3SinowZoa`'s `render` and `render_demo` (4), `TObjEneMe3Stelth`'s `render` and `draw_with_debug_info`, `TObjEneRe7Berura::render`, `TObjEneEpsilonBody::set_guard_part_colors`, De Rol Le's shell and joints (`TBoss2DeRolLe::update_pulsing_colors`, `TBoss2Joint::apply_flash_color`) and Vol Opt's (`TBoss3VoloptP01::render` and four of `TBoss3VoloptP02`'s). No test draws these enemies yet, so what the colors change on the screen is not yet seen | Each when pso-decomp writes the color as the chunk's 16-bit words |
| 9 | Textures, palettes, the font and the language file read in place, in the console's formats, and the texture waves' GVRs, whose size and index halfwords and RGB5A3 texels `TTextureWave::init_image_buffer` and `distort_image` read and write big-endian (2) | The textures' may become seams on `kits/ninja` in step 17; the waves' when pso-decomp reads the halfwords big-endian; the rest never |
| 2 | The console's locked cache at a literal address: the matrix stack and the PRS decoder's window | The matrix stack's when pso-decomp names its address, as it names the window's; the window's never, as the host's threads decode at once |
| 9 | Sizes and strides in the console's bytes that the host's layouts pass: Ninja's motion rows, a shape motion's rows, counted as 4 bytes a pointer where the import lays a row out as the host's `NJS_MDATA2` (`set_shape_motion_row_stride`), the character maker's buffer for a class's shape samples, two tables of six load and release pairs run and released as 0x30 bytes, the console's size, three pairs on the host: Barba Ray's, whose crawfish then had no resource (`TBoss7DeRolLeC::load_resources` and `run_exit_callbacks`), and the character select's (`init_single_player_char_select_scene`, `release_single_ply_chr_select_scene`) (4, step 16d), and the item registry's pointers, which `TItem::insert_sorted_by_id` and `TItem::unregister_item` moved by the console's 4 bytes each, half a pointer on the host, so a Booma's drop in Forest 1's first room, put into the registry, stopped the game with a fault in `insert_sorted_by_id` (2) | The motion rows' when pso-decomp pads a row to a pointer, and the shape motion's when it also counts the row's pointers by `sizeof(void *)`; the shape samples' never; the tables' when pso-decomp passes their `sizeof`; the registry's, a stopgap, when sonarlib's layout pass gets its rule for a byte count that is a count times the console's pointer size, or when pso-decomp moves `sizeof(TItem *)` each |
| 9 | The floors' set rows, whose pointer slot the host widens (step 16b's E3): the readers of the set files, the quests' set records and the rooms' decoration rows, which step each console row into a host row with its pointer NULL (`seam/set_rows.c`) (7), and the drop modes' `SetDataTable*.rel`, read into a buffer of the host's size, `PREBURST_SET_DATA_TABLE_BYTES` (2) | Never, as the disc's files and the quests hold the console's rows |
| 6 | The quest VM's context, whose `QuestValue`s hold a pointer and are 8 bytes on the host (step 16b's E7): its arguments and call stack, copied as the console's blocks of 0x20 and 0x100 bytes at its offsets (`QuestVmContext::copy`) and by the size of the context's stack of `s32`s, half the running VM's stack, which `host64` widens to `saddr` (`save_globals`, `load_globals`), found by `preburst_puns` (3); and three opcodes' arguments, read as the console's words over `qst_args` (`qst_op_wrap_item_with_color`) or as a record of words laid over them, whose vector and count are written over the registers the same way (`qst_op_compute_bezier_curve_point`, `qst_op_get_vector_from_path`), found by the layout pass's punned check (3) | When pso-decomp copies the members and gives both stacks one element type; the opcodes' when it reads each argument and writes each register as its element |
| 4 | The game's `operator new` and `delete`, on its heaps | Nothing |
| 1 | A thread that polls without blocking: `open_afs_file_wait_input` waits for an AFS archive's table of contents, which CRI's file server reads only at a retrace, and on the host a thread that never blocks keeps the next retrace from coming (sonarlib's deterministic runtime), so the loop sleeps a retrace each turn (`sl_os_thread_sleep`) | When sonarlib or a kit moves time on for a game thread that polls |
| 2 | The game's pools' blocks (`THeap::heap_alloc`), counted in the console's bytes (The pools count the console's bytes below) and given as zeros: some constructors leave a member to what the object before left, which on the console is the same on every run and on the host holds pointers that differ from run to run; in a sanitized build it also marks the pool and the block (The pools under AddressSanitizer below), and it tells the draw distance's seam of the block (The draw distance above). And `TTitleBackground`'s constructor, which leaves `frame` so: the title's pulse and its rings' flash draw while `frame % 300` lies from 150 to 170, which on the console it never does, its word negative (Dolphin's frames of the title), and from a zero the magic circle flashed white every 300 ticks; it starts `frame` at `0x80000000` | Nothing: the console's stale bytes are not the host's |
| 1 | The end of a pool's free list (`THeap::heap_free`): the game's walk to the first free node at or after a block has no test for it, as the console's 8-byte header leaves a pool of alignment 16 or 32 a last free node no block takes whole. The message log's pool, of alignment 8, has no such bytes on the console either, and before the pools counted the console's bytes the host's 16-byte header left the pools of alignment 16 none; a block that fits the last free node takes it, and the free of a block after it then read a null node's link, the crash of the random walk on Episode II's floor 14. The override stops the walk at the list's end and joins the nodes by their console sizes scaled (The pools count the console's bytes below), and in a sanitized build marks the freed block (The pools under AddressSanitizer below); it tells the draw distance's seam of the free (The draw distance above) | Nothing: the list's end is the console's own, and the nodes' bytes and the marks are the host's |
| 1 | The game's pools' arenas (`THeap::THeap`), laid for the console's count: `PREBURST_POOL_SCALE` of the host's bytes for each of the console's and the first free node's room the console's, which `heap_alloc` and `heap_free` above count and join in the console's bytes (The pools count the console's bytes below) | Nothing: a matching decompilation counts the host's sizes on the host; a host of 4-byte pointers has a scale of 1 |
| 7 | Variables the console's linker placed side by side, which the game reaches as neighbors: the card records through a record of the unit's pooled data (3), the character maker's part arrays read past their end (1), the quest label's terminator written into its neighbor (2), and the containers' archives of VR Temple, VR Spaceship, the battle areas and two bosses' rooms, which `load_ancient_container_resources` reaches one and two records past the first's (1, step 16d) | The pooled records' and the containers' when pso-decomp names each variable where it uses it; the rest never, as the console's code reads and writes memory it does not own |
| 8 | Two trail points declared as two `Vec`s that `matrix_mult_vec_array` writes as an array of two through the first, where CodeWarrior laid the second 12 bytes after the first: `TObjEneBeast`'s, `TObjEneDimedian`'s, `TObjEneDolmOlm`'s and `TObjEneShark`'s `update_attack_trail`, `TObjEneSaver::state_nail`, `TObjEneMe3Shinowa::state_f_attack`, `TObjEneDubchik::update_scratch` and `TObjGrass::update_swing_attack`; on the GCC build the stack's guard stopped the game at a Booma's attack in Forest 1, in `TObjEneBeast::update_attack_trail` | Each when pso-decomp declares the two points as one `Vec` array, as `TObjEneMoja`'s trail is |
| 21 | Objects read or written through another type's fields at the console's offsets: the character select's plates and the lock-on marker's `MarkerColor`, cast to the color it holds, which on the host is its virtual table's address, as CodeWarrior lays the color out first and the host's compilers the table (`TMainCursor::update_chair`); and, found by `preburst_puns` as one type's bytes read as another's (14): members reached at their console offset from the object (`TObjEneBm5GibonU::alerted_state`, and `TObjChara`'s, `TOAttackableCol`'s and `TWindowQuantity`'s constructors) or at a stride of the console's 4-byte pointer (`TItemShootParticle::spawn_slot_emitter`, `TBoss6Mag::destroy_part_object`), and views laid at the console's offsets: the dead spot's corners (`TDeadSpot`'s constructor), the small help font's player (`TFontSmallHelp`'s constructor and `run_task`), the symbol chat collision's ids (`TOSymbolchatColli::init_collision_params`), the texture list's previous texture (`resolve_texlist_entry`), and a joining player's `TPlyJoinLobbyEntry` read as a `LobbyPlayerEntry`, whose character is the console's 0x41C bytes (`TLobby`'s `on_game_player_add` and `on_lobby_player_add`, `construct_lobby_players`, 3); and, found by the layout pass's punned check (3): each player's `TObjPlayer` read through `TLobbyPlayer`, whose owner is the player's parent at the console's 0x10 (`reset_map`), and the duel result's pages' layout tables, declared as `void *` words and read as their records (`TWindowDuelResult`'s `build_stats_page` and `build_ranking_page`), which no rewrite types, as a record's kind is only in its first word; and, found by step 16d's floors, Olga Flow's strips reached at a stride of the console's pointer (`Boss6ScrollStrips::scroll_strips_uv`) and, of the same kind, the Grass Assassin's hit targets written at their console offset (`TObjGrass::update_charge_attack`) (2) | Each when pso-decomp reads or writes it through its own type or member, and declares the tables as their records |
| 6 | Uses of a name through a declaration that disagrees with its definition and changes a value on the host: the Moja's calls of `select_enemy_destination`, `copy_position_if_valid` and `enemy_pursue_point`, declared to take an address and defined to take a `Vec` by value (5), and the read of `is_trap_stock_empty`'s result as a word, defined as a `bool` (1). GCC's LTO link finds them (Declarations that disagree) | Each when pso-decomp declares the name as it defines it |
| 1 | A call through a cast of a function's name to another function type that changes a value on the host: `TWindowSubMag::create_action_menu` reads `is_mag_full`'s `bool` as an `s32`, whose upper bits are what the call before left, so the Clang build grayed the mag's feed entry and the GCC build, which inlines the callee, did not. No link finds these (Declarations that disagree) | A rule of sonarlib's rewrite passes that makes such a call by the function's own type, or pso-decomp calling `is_mag_full(item)` by its own type |
| 4 | One-offs: an inline key function, MSL's lone `%`, the sound banks' console offsets, and Olga Flow's empty warp, whose strip draw rotates a constant table's colors in place, a write the host's read-only data would fault on (`draw_empty_warp_overlay`) | Some when pso-decomp changes the function; the rest never |
| 19 `enhancement` | The draw distance (The draw distance above): the tests of a distance in `TObjBase::update_object_view_visibility`, `classify_actor_view_detail`, `is_point_on_screen`, `TDeadSpot::render`, `CameraDistanceFade::update_visibility`, the classes' own view tests (`TObjCamera`, `TObjContainerIdo`, `TObjHashiBase`), `TObjDoor::is_visible`, `TPlayerFootStamp::render`, the floor-14 gates' renders (`TObjWarpBoss`, `TObjWarpBossMulti`, `TObjCityMainWarpChallenge`), `TEF_LensFlare::is_player_out_of_range` and the map's cull radius in `TScene::render`, the talk objects' `active` their renders read (`TOCapsuleAncient01::render`, `TOCapsuleLabo::render`, `TOQuestTalkBase::render`), and the tests of the screen's edges in the first three, the classes' own view tests and `TObjDoor::is_visible`; and MSL's `rand`, whose state the seam saves and puts back | Nothing: they are the enhancement's hooks |
| 1 `change` | `TMovie`'s constructor | Step 19, the movies |
| 1 `change` | The boot's logo sequence, `TLogo::run_task`, whose logos a press of Start or A ends under the setting `port.skip_logos` (The boot's logos above) | Nothing: it is the port's change of behavior, kept while the setting is |

Shadowed headers are there for a layout or a type as well: `pso/ui/charcreate/CharacterLoadBuffer.h` and
`pso/item/TItemLoad.h`, which pso-decomp names each slot's size in once, set the sizes for the host. The character
arena's slot of 0xA000 bytes, which a class's in-game parts pass on the host (41,568 bytes, plK's), is 0xB000 (step
16b's E6), and the item loader's twelve model slots of 0x2C00 bytes, which `ItemModel.afs`'s largest member passes on
the host (11,552 bytes), are 0x3000, the console's margin of 736 bytes; the four functions of the arena and the two of
the item loader that size and step them are the game's. Neither is retired while the host's models are larger than
the console's. `preburst_rewrite_faults` runs the layout pass's census (`rewrite --faults`, sonarlib's docs/porting.md).
It fails when a unit casts a variable's address to a larger type and reads past the variable, unless the site is in
`port.toml`'s `in_bounds`, where each entry says why its reads stay in the variable's bytes. It also fails on an object
read as another type whose fields the host lays elsewhere (the layout pass's punned check): a variable or buffer passed
by a byte or `void` pointer and read as a record, a scalar read at the start of a record that has a virtual table, and a
model read through a pointer member typed as another record, as Ginja's radius through `chunk_model`. The pass fixes
what it can prove: it declares a variable read only as one other type as that type, its initializer converted
(`word_select_mode_window_placement` and `TWindowSubStatusDisp::window_layout`, read as `WindowDescriptor`s, where the
host found the layout pointer in the placement's flags, 3, so the chat's word select crashed), names the field a scalar
at a record's start is on the console, names a count of bytes into an object a call passes by a `void` pointer by the
field every caller's object holds there on the console (`get_field_d4`'s 0xd4, `TObjChara`'s `override_blend_speed`),
and reads the member of the type `port.toml`'s `[rewrite.layout] data` names for a model at the bytes the console reads
(the 22 constructors that read a Ginja model's radius as `chunk_model->r`, as `SceneModel`'s `center[0]`). The rest are
overrides, or are listed in `punned` with why the host reads them right. It fails as well on a count of bytes over
objects the host sizes otherwise that the pass can neither name by `sizeof` nor find in `port.toml`'s `bytes`, and on
a function that passes its own pointer and count on to such a function and is not in `byte_counts`. The same test runs
the convert pass's proof beside it.

#### Declarations that disagree

A unit of the decompilation declares what it uses from another unit itself, and its declaration can disagree with
the definition: a parameter left out, a byte's result read as a word, a `Vec` by value declared as its address. On
the console most of these changed nothing; on the host some change a value, and no compiler of one unit sees them.
`preburst_declarations`, sonarlib's `sonar_port_declarations`, compiles the game's units with GCC's fat LTO objects
and joins them in a relocatable link with `-Wlto-type-mismatch` and `-Wodr`. Each warning must be in
`tests/declarations.toml`, which says for each why it changes no value or which overrides fix it, and an entry that
no warning matches fails as well. The 32 warnings are in 30 entries; 4 change a value, and the 6 overrides of their
`fixed_by` call the definitions through their own types. Each is flagged to pso-decomp, and its entry leaves the list
when the decompilation agrees with itself. By Clang the test is skipped, as only GCC writes the bytecode it reads.

A call through a cast of a function's name to another function type is the same disagreement inside one unit
(`((s32 (*)(TItemMag *))is_mag_full)(item)`, where `is_mag_full` returns a `bool`), and this test does not see it,
as the unit's declaration agrees with the definition. On the console a narrow result or argument fills its register
as a whole word. On the host only its low bits are defined: a function returns a `bool` or a `u8` in the low byte
and leaves the rest of the word, Clang's functions read a narrow parameter's whole word as the caller left it and
GCC's extend it again. So the Clang build grayed the mag's feed entry where the GCC build did not (an override, the
table above), and its item pack's windows differed from the GCC build's in 12 pixels of a two-byte glyph's quad
(`override/draw_window_text.cpp`, a seam that copied the original's casts and now calls the font's functions by
their own types). Clang's `-Wcast-function-type-strict` lists such casts: 562 in the game's units as the port
builds them, 28 of them called where the cast stands and the rest kept as pointers, handler tables for the most
part. No test lists them and no pass rewrites them yet; `preburst_forest` runs the mag's menu on both compilers.

#### Byte-order puns

The decompilation reads some values' bytes at another width than it wrote them: a word's bytes through a `u8 *`, a
union's bytes against its word, a copy from one type into another. The console laid a word's bytes high byte first and
the host lays them low byte first, so such a read gives the host another value. `preburst_puns`, sonarlib's
`sonar_port_puns`, walks every unit the build compiles, the game's with each override in its original's place and the
port's `seam/`, `adapter/` and `importer/` units, and lists each such read (sonarlib's `docs/porting.md`, Byte-order
puns). Each must be in `tests/puns.toml` with the reason it reads the console's value, and an entry no finding matches
fails as well. A defect is fixed by a portability override, never listed: the walk of 2026-11-29 found the 60 the
table above counts by cause (the materials' colors in the chunks, the values the console laid in its byte order, the
members reached at the console's offsets and the quest VM's context). `port.toml`'s `[puns]` names the color types the
port lays in the host's order (`NJS_COLOR`, `NJS_BGRA`) and fdlibm's `__HI` and `__LO`, which take the right word of a
double on a little-endian host, as `sonar/legacy/libm.h` defines `__LITTLE_ENDIAN` there.

The 1,686 findings of the GCC build are in 1,139 entries: 1,242 in the game's units, 269 in the overrides, 131 in
MusyX, 29 in the SDK's GX FIFO, 13 in the importer, 1 in the port's seams (the items line's copy of an item's
`data1`) and 1 in a header of the decompilation. 91 of MusyX's are listed with a reason that starts `UNTRIAGED:`, a
library family past the triage's cap, read once (`mcmdSetADSR`, whose
envelopes `kits/musyx`'s `sl_musyx_group_to_host` lays so that its byte reads and swaps give the console's values) and
left for its own pass: they are listed so the test guards everything else, with no claim that they are safe. An
item's code, `TItemData`'s `data1`, lies in the wire's little-endian order on either machine, its bytes read as bytes
and its 16-bit fields through the game's swaps, `sl_load_le16` here (sonarlib's table of 64-bit and endianness, row
392). Its `data2` is a word held in the host's order, its value the console's, and four overrides read and write a
mag's four bytes in it by value. A save on the card holds the host's order of its records until step 18's GCI import
and export convert them.

The decompilation-side fixes that keep the match and would retire overrides are reported to pso-decomp, never made
here.

#### The pools count the console's bytes

The game takes its objects from pools, `THeap`s, each of a size in the console's bytes: `obj_heap` (0x7a000 bytes)
for every `TObject`, `alt_heap` (0x17000) and the particles' own (0x100000, made by the game mode select's scene) for
the particles, and those of the area events (0x8000), the async file reads (0x4000), the set rows (0xA000), the radar
map (0x1000) and the message log (0x2000). A full pool refuses: `heap_alloc` gives null, and the game makes no
particle, no enemy, no message. On a 64-bit host the game's records are larger, a `TParticle` 248 bytes against the
console's 196, and the node header 16 bytes against 8, so a pool that counted the host's bytes filled sooner than the
console's.

The pools count the console's bytes instead (`seam/preburst_seam.h`, The heap):

- sonarlib's `layout` pass, with `[rewrite.layout] pools = ["THeap::heap_alloc(n)"]` in `port.toml`, finds every
  function that gives its own size to the pool, the classes' `operator new` among them, and before each allocation
  from one of a record the host sizes otherwise, a `new` of such a class or a call given `sizeof` of the record, says
  the console's size from its layout, `(sl_mem_console_size_next(sizeof(TParticle), 0x...), new TParticle(...))`
  (sonarlib's `docs/porting.md`, Pools): in the game's units, in the tree's copies of the overrides, and once in a
  macro's body for all its uses, as `TObject.cpp`'s `o` and `TTecCtrl.cpp`'s `CHARGE_LIGHT`, whose `sizeof(INIT)` is
  each charge's. `build/sl_port/rewrite/layout.txt` lists the functions, the sizes said, the allocations it cannot
  say the size before (none: 2,031 said), and the counts of all three kinds.
- `heap_alloc`'s override reads it (`sl_mem_console_size`) and counts the block as the console did: its node is the
  console's header of 8 bytes and the console's size rounded to the alignment, from the console's free list. The size
  is forgotten once the block is given, before the record's constructor allocates its own; a pool that refuses leaves
  it said, as `TParticle`'s `operator new` tries the particles' pool after `alt_heap`. A size nobody said is counted
  as the host's: a pool's bytes of no record count alike, and a record the pass would leave, which `layout.txt` would
  list, fills the pool sooner than the console's and never past its node.
- The host lays each node at its console offset times `PREBURST_POOL_SCALE`, the pointer's size over the console's 4:
  `THeap`'s constructor makes the arena that many times the pool's size, and a node's header, the host's pointer and
  `size_t`, is the console's 8 bytes scaled. `heap_free` joins nodes by their console sizes scaled. A 64-bit host lays
  a record whose scalars are aligned to their size out in at most twice its console size, so the record fits its
  node. sonarlib checks each one: a record its node does not hold is counted at the fewest bytes whose node does,
  logged as an error and counted (`sl_mem_console_size_overruns`), and `preburst_heap` and the game's runs in the tests
  fail on it (`tests/run_port.cmake`).

So a pool takes the blocks the console's took and refuses those it refused, and its free list has the console's
shape, the last free node of a pool of alignment 16 or 32 keeping the console's 8 or 24 bytes. On a host of 4-byte
pointers the scale is 1 and the arena and the nodes are the game's. `preburst_heap` checks the console's count and
places at each alignment, the sizes said and their fallback, the overrun count, and the marks below.

Measured under gdb on a run from the boot through the title and the menus into the load's tunnel to Pioneer 2 (6,800
ticks, the original preset), before and after the pools counted the console's bytes:

- `alt_heap` refused 368 particles before, 200 at the title and 168 in the tunnel from its 22nd frame on, and 97
  after, all at the title. At the title the particles' own pool takes what `alt_heap` refuses, so the title's pictures
  are the same before and after (34 frames, byte for byte). In the tunnel the game has freed that pool, so each
  refusal was a particle not made.
- The tunnel's pictures, ticks 0x10 to 0x40, against the console's (Dolphin's frames 6726 to 6774, 49 each):
  streaks crossing a circle of radius 120 about the center, 31.7 on the console, 25.8 before and 32.4 after; the lit
  area, 8.7 %, 5.4 % and 7.5 %. The center's glow, its pixels over 230, is 515 on the console, 384 before and 380
  after: the pools do not account for it.
- The pools alive at once held at most 1,667,072 of the console's bytes, so 3,334,144 bytes of the host's arenas on a
  64-bit host, 1,667,072 more than before.
- No record overran its node.

In Forest 1's first room fought (`tests/forest_fight_input.txt`, 16,260 ticks), `obj_heap` kept at least 391,848
of the console's bytes free (354,912 of the host's before), and `alt_heap` refused 4,467 particles (5,689 before).

#### The pools under AddressSanitizer

The game takes its objects from pools, `THeap`s: `obj_heap` for every `TObject`, `alt_heap` for the particles, the
particles' own for those `alt_heap` has no room for, and those of the set manager, the area events, the async file
reads, the radar map and the message log. A pool is one block of the system heap with the game's free list inside it,
so to AddressSanitizer a read past one object into the next, or of an object freed, was a read inside one live block,
and `./preburst sanitize` could not see it. In that build alone `THeap`'s two overrides mark the pools' bytes
(`seam/preburst_seam.h`, The heap; `seam/pool_marks.c`):

- `heap_alloc`, the first time it sees a pool, poisons the pool's header and its free nodes. The constructor and the
  destructor stay the game's: a pool that goes gives its block to the system heap, which sonarlib's SDK kit poisons
  (sonarlib's `docs/threads-and-memory.md`), and a new pool's block comes addressable. It makes a block addressable
  for exactly the bytes asked for, so the node's header and the bytes the alignment adds stay poisoned.
- `heap_free` poisons the block again, to the end of the free node it is now part of. Before the list changes it
  hands the seam a block that is free already, lies inside a free node, or has no header before it (a pointer into a
  live block): `preburst_pool_bad_free` prints the pool and the block and reads a poisoned byte, so the report, a
  use-after-poison at `seam/pool_marks.c`, names who freed it, and the lines after it break the list as in any build.

Both functions read and write the poisoned headers, so they are compiled without the sanitizer's checks
(`PREBURST_POOL_HEADERS`). The marks change no node, address or size: `preburst_heap` checks each block's address and
room against the game's arithmetic in every build and each byte's mark in the sanitized one. Without the sanitizer the
marks compile to nothing. A report in a pool is a use-after-poison: the sanitizer does not tell a freed block from the
bytes past a live one, and the line and the bytes near the address do.

The marks found no stray write behind the crash in `THeap::heap_free` on Episode II's floor 14: the list was whole and
ended below the block. A pool's first free node is the pool's bytes less one header, and a block's node is a multiple
of the alignment. On the console, whose header is 8 bytes, the last free node of a pool of alignment 16 or 32
therefore keeps 8 or 24 bytes that no block takes, the list always has a node after every block, and the game's walk
to it has no test for the list's end. Before the pools counted the console's bytes the host's header was 16 bytes in
the count, so the last free node of a pool of alignment 16 was a whole number of blocks: on floor 14 Barba Ray's
splashes fill `alt_heap`, a particle took its last free node whole, and the free of a particle above the last free
node left read a null node's link. The message log's pool, of alignment 8, can still take its last free node whole,
on the console as well. `heap_free`'s override stops the walk at the list's end and makes the block the last free
node; `preburst_heap` frees such blocks at alignment 8, and checks that the header leaves none at 16 and 32.

## 64-bit and the host

The game was written for a 32-bit big-endian PowerPC. The port is not a patch on the decompilation. It is this
repository's own files, in this order of preference:

1. **The types, the C library and the compiler's intrinsics.** Each is fixed once, for every unit: - the decompilation's
   type headers, `include/types.h` and the SDK's `dolphin/types.h`, are shadowed onto sonarlib's `sonar/legacy/types.h`,
   so `u32` is 32 bits on every host; `include/types.h` also defines the console's layout checks (`LAYOUT_ASSERT`) and
   parameter alignments (`ATTRIBUTE_ALIGN_PARAM`) empty; - the host's C and C++ libraries replace the stand-ins that the
   decompilation, MSL and the SDK provide. `port.toml` lists them under `stand_ins`, and `preburst_headers` proves that
   no unit reaches one; - CodeWarrior's extensions and intrinsics come from sonarlib's `sonar/legacy/compiler.h`, which
   the target `sonar::legacy` forces into each unit with the flags that keep the original compiler's behavior; - the
   game's math is the console's: MSL's math units, which `port.toml` keeps from `leave_out`, build as `preburst_msl`,
   and sonarlib's `sonar/legacy/libm.h` gives them and the game's calls names of their own, so the host's math library
   computes none of it. `preburst_libm_check` proves no object of `preburst_msl` calls the host's, and `preburst_math`
   checks the results. The SDK's `libc/math.h` is shadowed for the host, and so is its `libc/ctype.h`, which declares
   MSL's character classes and upper-case map for the units that read them directly; - so are the game's random numbers:
   MSL's `rand.c` builds in `preburst_msl` too, and sonarlib's `sonar/legacy/libc.h` gives it and the game's calls names
   of their own, so the game draws MSL's sequence, 0 to 32767, never the host's. The same header makes the game's
   `memcpy` the host's `memmove`, which moves overlapping bytes as the console's `memcpy` did; - MSL's other names the
   game uses come from `seam/`, whose units replace MSL's: `msl_ctype.c` defines those two tables once, as MSL's
   `ctype.c` does, and `msl_ansi_fp.c` defines `ansi_fp_abs`, which `include/stdlib.h` declares beside the host's
   `<stdlib.h>`, shadowing the decompilation's `clib/stdlib.h`. The host's C library stands in for the rest of both
   units; - CodeWarrior's runtime helpers, such as `__construct_array`, come with `sonar::legacy`, and each static
   initializer that the game registers in `.ctors` runs before `main`, by the overlay's `SL_CW_CTOR`; - GX's functions
   and render modes, which the game's drawing calls, are stubs in `seam/gx_stubs.c`. Each that draws or sets state draws
   nothing and logs its first call once, in the module `preburst.gx`; the getters give back what their setters stored,
   and the SDK's arithmetic that sizes the game's buffers and places its labels (`GXGetTexBufferSize`,
   `GXGetYScaleFactor`, `GXAdjustForOverscan`, `GXProject`) is computed as the SDK computes it, and so are the light
   objects', the channels' colors and the fog's registers, which the lights' seam reads (`seam/lights.c`, step 17f).
   `preburst_gx_stubs` checks them and the census of their calls (The census of GX's state, above). The file is scaffolding: step 15 moved the screen's draws, their textures and their state to the seams,
   step 17 moves every other file that calls GX to a seam on the kits, as the port never links a GX front end, and the
   file goes with the last call; - the network is sonarlib's `kits/avetcp`, on core's network (sonarlib's
   `docs/kits-and-formats.md`, AVE-TCP). `port.toml` leaves the 47 units of the AVE-TCP stack out, and the game's own
   network code, its sockets, its set-up, its protocol and its sessions, compiles as it is and calls the kit under
   AVE-TCP's names. No adapter is emulated and no packet is built: the host's sockets carry the connections.
   `seam/launch_dol_context.cpp` gives `get_launch_dol_context`, which the stack's units defined, its block in place of
   the console's memory at `0x80003100`. The adapter calls `sl_avetcp_init` in a window and gives EXI channel 0, device
   2 the adapter's type. `preburst_avetcp_layout` checks the decompilation's network records against the kit's, and
   `preburst_net` makes the game's own calls on the loopback;
2. **The address types, and the `host64` pass.** pso-decomp's `uaddr` and `saddr` are `u32` and `s32` on the
   console, which keeps the match, and `include/types.h` widens them here to `uintptr_t` and `intptr_t`. On a 64-bit
   host, the option `PREBURST_HOST64`, on by default there, runs sonarlib's `host64` rewrite pass as the build runs (its
   specification is sonarlib's `docs/porting.md`, The host64 pass). It types every integer of the decompilation that
   holds an address as `uaddr` or `saddr`, in each declaration, and spells each cast between a pointer and a 32-bit
   integer through them. Its edits are written into the build directory, never into this repository, so upstream's
   changes need no merge. `./preburst build --no-host64` leaves it out, as a 32-bit target would.
   - `build/sl_port/rewrite/host64.txt` lists its edits by kind and the sites it leaves: those in macros and in the
     port's own files, the address read out of raw bytes, which waits for the importer's layouts, and the casts from
     a 32-bit integer to a pointer.
   - `preburst_host64` checks that no unit, as it compiles, still converts an address through a 32-bit integer.
   - The option `PREBURST_LAYOUT`, on by default on every host, runs sonarlib's `layout` pass beside it (sonarlib's
     `docs/porting.md`, The layout pass). It lays out each record as CodeWarrior did and names the field at each raw
     offset the decompilation reads or writes, `__builtin_offsetof(T, field)`, and the record at each allocation of its
     console size, `sizeof(T)`, so the code finds its fields once `host64` and the host's alignment move them.
     `port.toml`'s `[rewrite.layout] allocators` adds the game's heaps, `alloc`, `alloc_from_heap`, `sys_alloc` and
     `xmalloc`, to C++'s and CodeWarrior's allocators. A count of the console's bytes given to a function that takes
     one, over pointers or records the host sizes otherwise, it names by `sizeof`, and a run of a record's members by
     `offsetof`: the item registry's 1024 pointers, cleared by `0x1000` and moved by `n * 4` (`TItem.cpp:318`, `:708`,
     `:735`), are cleared and moved whole. Of the 802 such calls in the units built it names 19, leaves the 89 built
     on `sizeof` already, the 372 over bytes of no type and the 320 over objects the host sizes alike, and none is
     left unproven, which `preburst_rewrite_faults` would fail on. `byte_counts` names the game's 31 functions that
     take a count of bytes beside the C library's six, and `bytes` the two counts a review found right by design, the
     pool's arena in the override of `THeap::THeap` and a block's bytes in that of
     `THeap::heap_alloc`. `pools` names the game's pools, whose allocations of records it gives the console's sizes
     (The pools count the console's bytes, below).
     `build/sl_port/rewrite/layout.txt` lists the counts it names and the offsets it leaves, flagged to pso-decomp:
     inside a field, at the vtable pointer, or beyond a record declared short.
     `./preburst build --no-layout` leaves it out.
   - The option `PREBURST_CONVERT`, on by default on every host, runs sonarlib's `convert` pass (sonarlib's
     `docs/porting.md`, The convert pass). It wraps each conversion of a float to an unsigned 32-bit integer in
     `__cvt_fp2unsigned`, sonarlib's copy of CodeWarrior's runtime conversion, so a negative value gives 0, a NaN or one
     from 2^32 up 0xFFFFFFFF, as on the console, where the host's conversion is undefined. It wraps each conversion to
     a signed integer of 32 bits or fewer, or an unsigned one of 8 or 16 bits, in `sl_fp_fctiwz_i32`, the integer the
     console's `fctiwz` gave, saturated at the signed 32-bit range, whose low bits the type keeps. Each function's
     counts are proven against the console's calls in its split object, by its relocations, and its `fctiwz`
     instructions, crediting the inline helpers the console's code holds inlined. `port.toml`'s
     `[rewrite.convert] reviewed` names the one function whose count of calls differs by review, MusyX's
     `SetFXParameters`, which the console's inliner converts twice from one value, and `fctiwz_reviewed` the six whose
     `fctiwz` the console's optimizer made once for a value spelled more than once, or as many times as it unrolled a
     loop, each with its addresses.
     The port's overrides are converted the same way: the pass edits a copy of each override it has an edit for, in
     `build/sl_port/tree/.port/override/`, which the unit compiles in the override's place, and the file in
     `override/` stays as written. The 42 conversions in 22 overrides it only listed before are wrapped; the 16 it
     leaves are each inside a macro's text.
     `build/sl_port/rewrite/convert.txt` lists the edits, the functions proven and the overrides' counts, and
     `preburst_rewrite_faults` fails on a count no review explains. `./preburst build --no-convert` leaves it out.
3. **Overrides of kind `portability`.** Whatever is left, one function at a time. Among them, the byte order
   (sonarlib's `docs/porting.md`, 64-bit and endianness):
   - `bswap_16` and `bswap_32` turn little-endian data in memory to and from the CPU's order: the wire's packets,
     the words of the network's cipher and of `SubtractiveRng::crypt_data_be`, and the files the Dreamcast versions
     left little-endian. On the console they swap; here they are `sl_load_le16` and `sl_load_le32`, which do nothing
     on a little-endian host.
   - `TLanguage::read_file_header` builds each field of a GVM header from its bytes, little-endian, and then swaps
     it, which on the console gives the file's big-endian value. Its override reads the header big-endian.
   - `SubtractiveRng`'s `xor_buffer` and `apply_rng_cipher` work on a buffer's 32-bit words in the CPU's order,
     big-endian on the console. Their overrides read and write the words big-endian, so the same plain bytes give
     the console's encrypted bytes on the disc, the card and the wire.
   - `to_le_uint16_t` and `TSocket::set_ip_address` read a native value byte by byte; their overrides give the
     console's result.
   - `TUdpSocket`'s `open` and its two `send`s keep their swaps of the ports, through `sl_bswap16`: the stack reads the
     port, not the CPU, and the console gave it swapped.
   - A color the game writes a byte at a time, through a union of a word and its bytes, and hands on as the word, is
     another word on the host, which holds the bytes in the other order. pso-decomp 8369a016f5 lays the bytes of
     `NJS_COLOR` and `RgbaColor` in the CPU's order (`PSO_LITTLE_ENDIAN`, `ByteOrder.h`), so a byte written
     by name lands where the console's did, and four bytes copied in whole land reversed. That retired the overrides of
     the screen's fade, the floors' fade, the death tint, a tinted sprite (`TLobbySpriteColor`, whose host word drew
     every sprite tinted below full alpha opaque and without its blue: the character maker's hex tiles came out solid
     green over its menu), the radar's backing and compass marker, the character maker's hair-color bars, the HUD's HP
     and TP text fades, the lens flare and Olga Flow's after-image trail. The character select's plates copied their
     layout's color in whole; their constructor's override (counted with the objects written through another type's
     fields) builds the word by value, and the plates draw the layout's orange, not blue. The light trails of shots
     and swings, whose red and green swapped and whose alpha came from blue, and the Canadine's fading line keep their
     overrides (the colors row), and the quests' letterbox bars are built by value in their seam.
   - `preburst_puns` finds the rest (Byte-order puns, above). A material's color in a Ninja chunk's polygon list,
     which the importer lays in the host's order as 16-bit words, is written as those two words, the high half first.
     The card's serial number in the system file, the network configuration's cipher words, a quest download's seed
     and CRC, the keyboard's SI response and the quests' event flags, two or four at a time, are read and written as
     the console laid them, big-endian, and a mag's bytes in `TItemData`'s `data2` and the telepipe packet's room id
     by value.
   - CRI's ADX middleware reads ADX streams and ACX tables in place, big-endian, as the importer copies them from the
     disc; unlike the formats of point 4, they are never converted. Eleven overrides read their 16- and 32-bit
     fields big-endian: the magic number `adxb_decode_header` tests; the header's cutoff, loop points and loop block
     (`adx_parse_header_cutoff`, `adx_parse_header_loop_points`, `adx_parse_header_loop`); the footer's type and
     length (`adx_parse_packet_header_len`), the footer test of `decode_audio_stream_step` and the end marker
     (`adx_find_end_marker`); each frame's scale in `decode_adx_mono_blocks`, `decode_adx_stereo` and
     `decode_adx_stereo_downmix`; and an ACX table's count and offsets (`ADXT_StartMemIdx`). What the middleware
     reads a byte at a time, such as `adx_parse_header_info`'s fields, needs none.
   - The textures stay the console's bytes, which `kits/ninja` reads. Their chunk tags and sizes are little-endian,
     and the game's swaps of them, `bswap32_in_place`, `bswap_u32`, `bswap_u32_in_place`, `swap_gvrt_word` and
     `swap_u32_bytes`, are the identity on a little-endian host, as `bswap_32` is. Their other fields are big-endian,
     which the console's CPU read as they lay: `find_gvrt_texture_chunk`, `load_gvm_texture_archive`,
     `load_gvpl_palette` and `replace_gvm_texture_directory` read them big-endian.
   - What the console kept at literal addresses, where a host maps nothing, is the port's own: PRS's window at
     0x80001800 is an array for each thread (`PrsDecoder::prs_decompress`), and the matrix stack in the locked cache
     at 0xE0000000 is a block of its size (`init_matrix_stack`).
   - Records the game sizes or steps through by the console's sizes take the host's: a GVM directory's names
     (`replace_gvm_texture_directory`), the sound banks' routes (`resolve_sound_effect_bank`), a Ninja motion's rows
     and a shape motion's (`set_motion_row_stride`, `set_shape_motion_row_stride`), the character maker's buffer
     for a class's shape samples, which two classes' files
     pass on the host (`load_creation_shape_rel`), and the item registry's pointers, which an item placed or taken out
     moves a pointer's size each (`TItem::insert_sorted_by_id`, `TItem::unregister_item`).
4. **Data from the disc is converted when it is imported.** A file the game relocates in place, its tables and texts
   among them, is laid out again at the host's sizes by sonarlib's schema walker, each pointer a pointer-wide offset,
   and its tables and records in the host's order (`importer/walk.cpp`). The files the kits read in the console's
   formats, its textures, sounds and movies, are copied as they are, and so is what the game reads as little-endian.

## The importer

`preburst-import <source> <package> <cache>`, which `./preburst import` runs, writes the package the game reads its
files from, on sonarlib's `sonar::import`. Only it and the tests read the disc. It runs in this order
(`importer/import.cpp`):

1. **The disc.** The source is an ISO or GCM image, or a directory with the disc's `sys/` and `files/`. Its header
   must say `GPOE8P`, disc 0, revision 2, and `sys/main.dol`, `PsoV3.dol` and every file it converts must have the
   release's SHA-1s, which `importer/disc.txt` lists for every file of the release. Anything else stops the import
   with the file's name and SHA-1, and nothing is written. The files it copies are not hashed.
2. **The rules.** `importer/rules.cpp` is one ordered table, and the first of its rows whose pattern matches a file
   decides what the package holds of it: `convert` by a recipe, `copy` as it is, `later` for the step that converts
   it, copied until then only where the boot reads the file as bytes, or `leave` with its reason. A file that no row
   matches stops the import. Each row names the step it comes from. `preburst_import_rules` checks that each file of the
   release has a row and each row decides a file. Beside the rules, the class table (step 17f) gives the class of the
   models of each file a model converter converts (the models' store, below).
3. **The package.** Each file copied or converted is at `files/<path>`, the disc's header at `sys/boot.bin`, and
   `preburst/integrity.txt` records the console sizes and CRC-32s of the files the game's integrity check reads
   (`importer/integrity.cpp`). The package converts the four it checks by CRC, so the check reads the record instead
   (`override/verify_game_file_integrity.cpp`, `seam/integrity.c`) and compares it with the game's table as the game
   compared the disc's files. The converters (`importer/converters.cpp`) give the game's records in the host's
   layouts and byte order: for `particleentry*.dat` and `screen.bin` through `importer/preburst.schema`, whose records
   `sonar_add_schema` writes in C++ against the game's own types.
4. **What it leaves out.** The package records each file it does not hold, at the file's path, with the kind and the
   reason of the row that leaves it out (`sl_import_leave`), so the game's file system can tell a file the port
   left out from one the disc never had. A `later` row's files are *pending*, with the step that converts them, and
   sonarlib's DVD library stops the game when it opens one, naming the file and the reason: the console had the file,
   and a game that went on without it would crash somewhere else. A `leave` row's files are *unused*: the open fails
   as on a disc without the file, with one line in the log. A `later` row whose `ahead` is set is for a file the
   game opens ahead of its use, as Pioneer 2 loads the shops' tables with the city: its record is *deferred*, so its
   open fails with an error in the log and the game goes on until what uses the file, which fails; the mark is for a
   file that would otherwise stop every run, and the row's reason says what fails. No row sets it now: the shops' and
   the tekker's tables, the five rows that had it, are converted (Pioneer 2's counters, below). A member an archive
   leaves out is
   recorded at `files/<its name>`, where the game opens it once its archive has no member of that name
   (`TGStream.cpp:348-362`), unless the disc has a file there, whose own row decides. A package of an importer
   before these records is refused (`importer_version` 2). `preburst-import --ledger`, which `./preburst status`
   prints, counts the release's files and members by what the package holds of each and lists each row that leaves
   some pending, with its count and its reason; it reads no disc. `preburst_import_rules` checks each record's
   reason and the ledger's counts, and `preburst_import_disc` each record of the package against the rules.

The relocatable files' converters (`importer/walk.cpp`), those of `PlyLevelTbl.cpt`, the language texts' `.pr2` and
`.pr3` and `AdDrawLineTask.prs`, decipher or decode each file, read its relocation table, lay its tree out again at the
host's sizes with sonarlib's schema walker and the structures of `importer/preburst.schema`, and write it in the game's
own form, enciphered or compressed again, in the host's order. The layers under them are the game's cipher in big-endian
words (`importer/cipher.cpp`), PRS, the relocation tables (`importer/relocs.cpp`) and the BML container
(`importer/bml.cpp`). `preburst_import_units` checks each converter on files it writes in the console's form.

Ninja's resources, in the BMLs, the shape samples' `.rel` files and the AFS archives, are converted chunk by chunk
(`importer/ninja.cpp`): each chunk's body laid out at the host's sizes by the schema walker, its chunk and vertex
lists in the host's order, and a new POF0 after it for its host slots. The BMLs go through `bml.ninja`, the block
the archive's small flag gives, or `bml-sector.ninja` for those `LoadBmlExec` reads in whole sectors; each member must
decode to its record's rawSize, so each import checks the block. The town's notice board, `bm_obj_city_board_*.bml`,
is one of them at the disc's root, outside `gsl_city.gsl`: `load_city_season_resources` reads the season's board or
the normal one (`CitySeasonResources.cpp:248-262`), and offline, with no season, the normal one. The lock-on cursors,
`bm_ply_lock_on_cursor.bml`, are another, three models `load_target_cursor_models` reads when the players are set
up (`TMainCursor.cpp:84-90`). AFS archives are read and written by sonarlib's
`formats/afs` (`importer/afs.cpp`).

Pioneer 2's floor is converted by its own recipes. `rel.scene` lays out the scene's tree, `map_city00_00n.rel`, from
its sections and objects down to each Ginja model's vertex arrays and draw records, its motions, its texture
animation and its texture names. Since the game binds the textures by index and never reads the names, the stray
bytes the tools left after the last name's NUL are zeroed first. `rel.collision` lays out `map_city00_00c.rel`, its
groups, vertices and faces. The scenes' tables go through `table.texture_animation` (every `.tam`),
`table.room_visibility` (`b.bin` and `bm.bin`) and `table.material_info` (`i.bin` and `im.bin`). The Ginja models'
vertex streams and display lists stay in the console's order until step 17 compiles them.

Forest 1's floor goes through the same recipes and three of its own. Its scene, `map_forest01n.rel`, is of format
`fmt2`, which `rel.scene` lays out as it does an `fmt1` scene but for its UV scrolls, 0x18 bytes each where an
`fmt1` scene's are 0x14, their last word a buffer `initialize_fmt2_materials` news only when it is NULL
(`TScene.cpp:910-917`), so the disc's 0 is the host's NULL and `rel.scene` refuses another; `map_forest01c.rel` goes through `rel.collision` and the sky, `map_forest01s.gj`,
through `ninja.chunks`. `rel.radar` lays out the radar map, `map_forest01r.rel`, from its `RadarMapData` root down to
each region's model tree; `rel.texture_wave` lays out `map_forest01t.rel`'s texture wave records, each record's GVR
and its displacement map kept as the console's bytes; and `rel.camera_bank` lays out the field's
camera bank, `CommonCam.rel`, from its `CameraBankDirectory` down to each motion's keys and actions. The field's
archive, `gsl_forest01.gsl`, holds its enemies' BMLs, `bm_ene_*.bml`, which go through `bml-packed.ninja`, as
`TObjMotion::draw` samples their motions with packed rotation (`TObjMotion.cpp:261-262`), its objects' BMLs through
`bml.ninja`, and its dialogue scripts, chat sensors and symbol chat presets as Pioneer 2's. The photon blasts'
`pm_mdl.bml`, whose motions of type 7 every reader samples packed (`PackedMotion3`), goes through
`bml-packed.ninja`, and `item.bml`, `obj_f_enemy.bml`, `bm_tec_regurar.bml` and `bm_technic.bml` through
`bml.ninja`. The slimes' `bm4_ps_ma_body.bml`, an enemy's archive by another name
(`TObjEneSlimeTailAttack.cpp:85`), goes through `bml-packed.ninja` as the enemies' do. The Seabed dolphin's
`bm_obj_seabed_dolphin.bml` has a recipe of its own, `bml-dolphin.ninja`, as its readers sample its motions both
ways: the body's, `d_dolf.njm`, with packed rotation (`TObjPathObj.cpp:246-248`), and the five paths it swims
without (`:149-164`), so that one member is laid out as packed keys and the others full. A motion's bytes do not
say how its reader samples it: `d_dolf.njm`'s own angle keys are 16 bytes a key, which the console reads 8 bytes a
key all the same, and the host reads the same bytes in the same order. The import does not correct that motion.

A shape motion, an NSSM chunk, moves a model's vertices and normals and not its nodes. Every BML recipe lays one
out (`NjsShapeMotion`, `NjsShapeRow` and `NjsMKeyP` of the schema): a row for each node, the vertex and the normal
keys' pointers and then their counts, as the host's `NJS_MDATA2`, and each key's floats, three a vertex, as many as
reach the next object, since only the node's model, in another member, holds their count. A shape motion of
another type or with other channels than those two fails the import. The disc has four: the jellyfish's
(`bm_fs_obj_kurage.bml`, in the Caves' and the Seabed's archives and at the disc's root), Vol Opt's door's
(`bm_o_door_vo_ship.bml`) and the slimes' two. The kit draws them by a morph made from those rows at the first
draw (The adapter, The chunk models); the game's own sampler, with `set_shape_motion_row_stride`'s override for the
host's row, reads them where a tree has no morph.

A BML's compressed member is read only as far as its stored size, a chunk at a time while a chunk
starts before it (`BmlResource.cpp:475`), so a host member that compresses to no further than its last chunk's start
is stored with zeros after the PRS stream to just past it (`item.bml`'s `gun_bullet.gj`). The techniques'
`indirect.dat` goes through `table.indirect_source` (`importer/table.cpp`): of its 8 `TEffIndirectSource` records, a GVR's header
and its I8 texels, the game reads in place only the global index, a big-endian word, which is written in the host's
order; the rest stays the console's bytes.

The other floors' scene files go through the same recipes by their suffix (step 16d): every map's `c.rel` through
`rel.collision`, `r.rel` through `rel.radar`, `t.rel` through `rel.texture_wave`, sky `s.gj` and its motion `s.njm`
through `ninja.chunks`, and `n.rel` and `nm.rel`, the scene `load_scene_rel_file` reads in place of the `n.rel` when
the screen is split (`TScene.cpp:527-567`), through `rel.scene`. Their scenes hold two kinds Pioneer 2's and
Forest 1's do not: an object whose flags hold 0x200 names by its first word not its node but an indirect record, its
node, an effect the game fills from `indirect.dat` and the material's sampler, id, scale and effect id
(`resolve_indirect_node_record` and `init_material_nodes`, `TScene.cpp:122-134,1071-1080`), which `rel.scene` lays out
by the object's flags, refusing flags no scene on the disc holds and a record whose effect is not NULL; and a motion
of type 0x2001, a position and a quaternion a node, whose keys are five words. Of the disc's 199 scenes, 156 hold
bytes no pointer from their root reaches: whole trees of nodes, models and display lists the game never reads, as
it reads a scene only from its root. The host's file keeps their place as gaps (The scenes' gaps, below). 183 scenes
are converted, the lobby's 15 wait for its step (E11), and the ship's boss room's `map_boss01sw*`, which no code names
and whose scene is of no format the game knows, is left out.

The rest of the files at the disc's root that the game reads after the title are decided by their readers (step 16d).
The boss rooms' camera banks, `Bo*Cam.rel`, go through `rel.camera_bank`; the ending's credit lines, `AdEnding.rel`,
pointers to their strings with no count, which `TAdEndText` reads up to the first line that begins with `*`, through
`rel.credit_lines`, which lays the pointers out from the root to the data's end; and the ending's players' motions,
`PlyEndingMotionData.rel`, through `rel.motion_list`. The areas' dialogue scripts (`map_*.bin`), the offline quests'
scripts and set rows (`Quest/*.bin`, `quest*_j.dat`, `challenge*_j.dat`, `battle*_j.dat`), the floors' event and set
files only `SetDataTable_TGS2001.rel` names, the GBA programs and `npcplayerchar.dat` are copied, as the game reads
their bytes. The shops' and the tekker's tables are converted by the items' step (Pioneer 2's counters, below), and
no row matches the rest of the disc, so a file no row names stops the import.

GSL archives are read and written by `importer/gsl.cpp` as `open_gsl_archive` reads them. Each member is decided by the
first rule matching the archive's path, a `/` and the member's name, as a file is, and copied, converted or left out
of the host's archive; `importer/members.txt` lists every member of the release with its size. A member left out is
not in the host's archive, so the game finds no member of its name.

The floors' set files, the members of `gsl_set_*.gsl` and the rooms' decoration rows `map_*d.dat`, are copied: each
holds rows as the console's game kept them live, the fields and a 32-bit slot for the pointer the game fills, and the
game's readers step them into the host's rows, their pointers NULL (step 16b's E3, the overrides above). The drop
modes' `SetDataTable*.rel` go through `rel.set_data_table`, which lays out the `MapSetModule` at the root, its areas,
their layouts and each layout's three set file names. The area's dialogue scripts, the `map_city_*.bin` members of
`gsl_city.gsl`, are copied: the quest VM reads them as bytes, with its register file after them (step 16b's E7).

The players' motions and the town NPCs' are converted by `rlc.motion_list` and `cpt.motion_list` (`importer/rlc.cpp`).
`PlyMotionData.rlc` is an RLC archive, read and written by `read_rlc` and `write_rlc` as `RlcArchive` reads it, whose
572 chunks are each an enciphered motion list of one entry; the game uploads the archive whole to ARAM at the boot and
decodes a chunk into a cell of 0x4000 bytes when a character takes the motion. `PlyMotionNpcTown.cpt` is one
enciphered list of four. Each list is laid out for the host by the schema walker, with its motions' rows as the game
samples them, packed: position keys of four words and angle keys of three 16-bit angles at a 16-bit frame
(`PackedMotion` in `importer/preburst.schema`). A few rows store more keys than they count, which the walker keeps.
Each list is enciphered again with its file's seed. The host's lists are longer, and the largest, chunk 439, takes
16192 bytes of the cell's 16384 (the console's 15712), so the cell keeps its size (step 16b's E8 is not needed); the
converter refuses a chunk whose list would pass the cell.

The in-game players' parts, the 198 `pl*.nj` files, go through `ninja.chunks`: each is one Ninja chunk file, its
`NJCM` and `NJTL` chunks relocated by `read_ninja_chunk` into a slot of the character arena, which `ninja.chunks` lays
out for the host chunk by chunk with the schema walker. The host's chunks are longer, and a class's body, cap, hair
and head take at most 41568 bytes on the host (plK's; the console's 39168, plK's too) of a slot of 0xA000, 40960, so
the slot is `CHARACTER_LOAD_SLOT_SIZE`, 0xB000 (step 16b's E6, the shadowed headers above). `placap09.nj` is on the
disc, but no class of `class_appearance_table` names it and no code does; it is converted like the rest.

`Effect_nt.rel` and the town NPCs' models, the 14 `npc_*_data.rel` members of `gsl_city.gsl`, go through
`rel.njs_object`. Each is a REL of one `NJS_OBJECT` tree, the root word last, and before the tree the texture names,
their `NJS_TEXNAME`s and the `NJS_TEXLIST` over them, which no pointer of the file reaches: the game finds the list
after the names itself (`TObjNpcHHM00.cpp:37-48`, `TEffClitical.cpp:31,49`). The converter finds the list as the
first slot whose word points at whole `NJS_TEXNAME`s ending at it, lays out the list and the tree each from its own
root, and writes them one after the other with the root word last. With it, `--leave-out-unconverted` leaves out no
member of the archives. The root folder's `npc_*_data.rel`, which `create_named_object` reads when no area's archive
holds the name (`TGStream.cpp:348-366`), go through it as well (step 16d).

The items' tables are converted by their own recipes, each a root walker of `importer/walk.cpp` over the game's types.
`ItemPMT.prs` goes through `prs-rel.item_pmt`, decoded, its `ItemPmt` root laid out with every list it points at, and
compressed again; `ItemMagEdit.prs` through `prs-rel.mag_edit`, its `MagEditData` root the same way. The drop tables,
the members of `itempt.gsl` and `itemrt.gsl`, go through `rel.item_drop` and `rel.item_rare_drop`, their roots
`ItemDropTable` and `ItemDropRareTable`. The host's `ItemPMT` decodes to 65408 bytes of the 0x10000 the game reads it
into (`item_pmt.cpp:507`), and the largest drop table is 2560 bytes of the 0xC00 it is read into
(`TItemDrop.cpp:884-885`), so both buffers keep their sizes. The walker lays out `ItemPMT`'s lists in the console's
order, each right after the one before, so a reader that steps one record past a list's count, as several of the game's
do, returns the host's copy of the console object it read, the next list's first record (`preburst_item_files` checks
each). `ItemModel.afs`'s 303 members, each a PRS-compressed file of Ninja or Ginja chunks, go through `afs-prs.ninja`:
decoded, converted chunk by chunk as the BMLs' are, and compressed again. The largest takes 11552 bytes on the host of
the item loader's slot of 0x2C00, 11264, so the slot is `ITEM_MODEL_SLOT_SIZE`, 0x3000 (the shadowed headers above).
`ItemTexture.afs` and `ItemKT.afs`, archives of textures, are copied.

Pioneer 2's counters read five kinds of relocatable files, each loaded whole by `create_named_object` and relocated
where it lies (`MallocLoadFilePrc.cpp:1287-1301`), so a host file longer than the console's needs no buffer of its own.
Each goes through its own root walker of `importer/walk.cpp`: the weapon shop's stock for each difficulty,
`WeaponRandom*.rel`, through `rel.weapon_random`, its root `ShopWeaponRandomTables`; the armor shop's, `ArmorRandom.rel`,
through `rel.armor_random` (`ArmorRandomTables`); the item shop's, `ToolRandom.rel`, through `rel.tool_random`
(`ShopToolRandomTables`); the tekker's rules, `JudgeItem.rel`, through `rel.judge_item`, `ItemAppraisalRules` and a
third score list after it that no code reads (`JudgeItemFile`, `importer/walk_roots.h`); and each language's counter
text, `TextShop*.rel`, through `rel.text_shop`, a pointer to its groups of strings (`TextShopFile`). None gives a count
for its arrays, so each array runs to the next object the file points at. `preburst_counter_files` reads each host file
by the game's types against the disc's bytes, and runs the tekker's `lookup_appraisal_score` and
`lookup_appraisal_grind_score` and the counters' `get_quest_list_text` and `get_shop_text` on the host's trees.

The tables the town reads are converted or copied by the byte order the game reads them in, checked against the
disc's bytes and each reader. `ChatSensor.prs`, at the root and in `gsl_city.gsl`, goes through `cpt.chat_sensor_table`
(`importer/walk.cpp`): deciphered, its `ChatSensorTable` root laid out with its texts, and enciphered again with its
seed, as `load_chat_sensor` reads it through `load_encrypted_archive_data`. `fogentry.dat` goes through
`table.fog_entry` (`importer/table.cpp`): its 128 `FogEntry` records are big-endian on the disc and the game reads
them in place with no swap (`TFogCtrl.cpp:73-76`), so each is written in the host's order. The rest are copied, as the
game swaps each field as it reads it, a swap that keeps a little-endian word on the host: `symbolchatcolli.prs`, 24
`SymbolChatPreset` records whose words are little-endian (`bswap_entry`); `lightentry.bin`, 96 `LightEntry` records of
17 little-endian words (`bswap_data`); the four `BattleParamEntry*.dat`, a `BattleParameterFile` of 0xF600 bytes,
little-endian, swapped record by record by `load_battle_param_entry`; `ItemMagMotion.dat`, 90 `MagFollowParameters`
of 0x64 bytes with no pointers, little-endian, each word but the bytes at 4 and 12 swapped by `bswap_32` as
`TItemMag::load_data_files` reads it (`TItemMag.cpp:415-436`); `ItemShieldEntry.dat`, the shields' 50 block
effects of 0x2C bytes with no pointers, little-endian, each word swapped by `bswap_32` as `TItemProShield::load_data`
reads it (`TItemProShield.cpp:41-63`); and `indinfo.dat`, 64 `TEffIndirectRecipe`
records of bytes alone. `preburst_table_files` reads each as the game does, and checks that the order taken gives
plausible values and the other does not. `fogentry_a.dat`, which the game reads into the same records online
(`TFogCtrl.cpp:115-120`), goes through `table.fog_entry` as `fogentry.dat` does (step 16d).

The word select data, `ws_data_jp.bin`, `ws_data_us.bin`, `ws_data_de.bin`, `ws_data_fr.bin` and `ws_data_es.bin`,
are read by `ws_data_load` through `load_encrypted_archive_data` as the offline game's scene starts
(`TWindowDD.cpp:123`, `TWindowDD_WordSelect.cpp:1497-1569`), the one of the game's language. Each goes through a recipe
of its root's layout (`importer/walk.cpp`), deciphered, its root laid out with every list it points at, and enciphered
again with its seed, as `ChatSensor.prs`: `cpt.word_select_jp`, a root of the first four fields of
`WordSelectDataUS`, as the Japanese reader reads no more; `cpt.word_select_us`, `WordSelectDataUS`;
`cpt.word_select_defr`, the first seven fields of `WordSelectDataEU`, the form lists before the form index as against
the US file's order, as the French file's root ends after them and `WordSelectDataEU`'s last two words would be read
from its relocations; and `cpt.word_select_es`, `WordSelectDataEU` with the word after it the Spanish file
holds. The roots are in
`importer/walk_roots.h`, each checked field by field against the decompilation's types. The strings, the word string
index, the base and table lists of `TWindowDDValueList` and the form tables are laid out each as many as reach the next
object, as no count of them is in the file: the formatters index them by the word ids the lists hold.

Step 17b compiles the models at import (`importer/models.cpp`). The converters that lay out models, which
`lays_out_models` names (`rel.njs_object`, `ninja.chunks`, `bml.ninja`, `bml-packed.ninja`, `bml-dolphin.ninja`,
`bml-sector.ninja`,
`rel.shape_samples`, `afs.ninja`, `afs-prs.ninja`, `rel.scene` and `rel.radar`, and `gsl` for its members), report each unit the game's loader relocates whole, a chunk's body or a `.rel`
file, to the thread's `ModelSink`, with its console bytes, its relocation slots, the walk's objects and the host's
bytes. `compile_models` compiles each from the console's bytes, its slots relocated to `model_data_base` as the
game's loader relocates them and as `preburst_ninja_disc` compiles them (`compile_console_model`): every tree the walk
laid out, an `NJS_OBJECT` no other's child or sibling reaches, under the static and the motion walks, and every model
on its own (`SL_NINJA_COMPILE_MODEL`), all with every node's lists (`SL_NINJA_COMPILE_ALL_NODES`), one model kept of
those whose keys are equal. A store holds one converted file's models: each unit by the xxh3 of its host bytes, which
the relocator hashes at load (step 17c), each compile's root or model as its host offset, its walk and its model, each
node's `NJS_OBJECT` and model as their host offsets for the importer's pointer width, and each model's bytes from
`sl_ninja_model_write`, with `sl_ninja_compile_version()` in its header, and each unit's class, its file's (the layout
is in `importer/model_store.cpp`). Each
model is compiled, written and released before the next, and the store is the converted file's alone. The entry's
path and the store's reader are in `importer/model_store.cpp`, which the importer and the port's load (`seam/models.cpp`,
step 17c) share, so the entry the load opens is the one the import wrote, read by the code that checks it.

The import runs the pass inside each model converter's convert (`convert_with_models`). Each unit gets its own store,
written beside the converted file as the entry `preburst/models/<hash>`: the unit's xxh3 in 16 lowercase hexadecimal
digits, the name the load opens (step 17c). A unit with no compiles gets an entry too. The entries are written with
sonarlib's `sl_import_write_entry`, so the cache keeps them with the converted file, and a cached import gives them
again without compiling. A unit that several files hold, such as a character's part loose as `.nj` and again in a
`.bml`, is one entry: sonarlib keeps a derived entry with the same path and bytes once. The class is in the entry, so
a unit that files of two classes held would be two entries at one path, which sonarlib refuses, and the import with
it; on the disc no unit is (`preburst_model_classes`). A model converter's entry
version mixes in the store's version and `sl_ninja_compile_version()` (`model_entry_version`), so either change
compiles again. A compile that fails is printed in the import's summary with its recipe's counts. It does not fail
the import. On the disc, the 1,956 distinct units come to 549,398,160 bytes of entries at the kit's compile version
4; at version 3 they came to 534,300,252, 316,418,876 of them the 94 units of the scenes with gaps (The scenes'
gaps, below). The cold import, its pass included, took about 46 s, 19 s of
it on the CPU and the rest waiting on the disk, when it was timed at step 16d, before those scenes were converted.

The class table (`importer/rules.cpp`, step 17f) is the classes of the models each file holds, as the rules, ordered,
the first row whose pattern matches a file's path, or a GSL member's as its archive's path, a `/` and its name,
deciding: a scene's rooms (`Scene/*n.rel`, and `Scene/*nm.rel` for one view) are `SL_DRAW_CLASS_WORLD`, its sky
(`Scene/*s.gj`) and its sky's motion (`Scene/*s.njm`) `SKY`, the players' parts, the character maker's figures, the
NPCs, the enemies and the bosses `CHARACTER`, the objects of the town, the fields and the bosses' rooms (an `obj` in the
name, or `bm_o_`) `WORLD`, the effects, the techniques', the photon blasts', the mark an enemy's corpse leaves, a frozen
enemy's ice, the rocks Gal Gryphon's fight throws up and the light through the forest's leaves `EFFECT`, and the radar's
map and marks and the lock-on cursors `HUD`. The rows by name hold in every area's archive and at the disc's root alike
(step 16d), as a unit two files share takes one class. The items' models, `item.bml` and `ItemModel.afs`, are an object
and two effects and models that lie on the ground or in a player's hands, Vol Opt's and Dark Falz's archives hold their
rooms' parts beside the bosses', and the online ending's model is of no class its names show, so they are `UNKNOWN`, for
core to class draw by draw, or a seam over them. Each row says what its files' models are. `preburst_import_rules`
checks that every model file and member of the release has a row and every row classes one, and `preburst_model_classes`
counts the units by class: of the files and members with units, 6 are `UNKNOWN` (403 distinct units), 1,429 `WORLD`
(676), 717 `CHARACTER` (721), 101 `SKY` (23), 21 `EFFECT` (32) and 142 `HUD` (94).

### The scenes' gaps

156 of the disc's 198 scenes of format `fmt1` or `fmt2` hold bytes their root does not reach: 21,014,616 of the 198
files' 140,675,072 bytes of data, in 1,266 runs between the objects the root reaches. sonarlib's walk lays a file out
from its root and types each object it reaches, since a pointer is 8 bytes on the host, so bytes it did not reach have
no layout. Each file's relocation table says where its pointers are, and by it every one of those bytes was classed:

- No reached object points into a run: of the files' 813,537 relocated words, 693,278 lie in reached objects, each at
  a field the schema types as a pointer, and 120,259 lie inside the runs. So the schema lacks no field and types none
  wrong for what the root reaches.
- Cut at each byte a relocated word points at, the runs are 120,426 regions. 120,147 of them, 20,992,944 bytes, are
  pointed at only from inside the runs: whole Ginja models, 11,592 trees of nodes whose head nothing points at with
  their models, vertices, display lists and textures' lists, and 205 motions. No pointer in a run leaves it.
- 279 regions, 21,672 bytes, nothing points at: scroll and cycle records after the last one a section's material
  names (242), such records and zeros at a file's start (14), arrays of nodes with a model each after a reached model
  (20), zeros after a cycle record (1) and bytes with no relocated word after a reached model (2).

The game reads a scene only from its root: every reader goes from `scene_material_root` through `sections[i]` for
`i < count`, a section's `objects` and `animated` records by its two counts, and from a record to its node, its
material's scroll and cycle records and its motion (`TScene.cpp:200-434,863-1110` and the draw loops at
`1128-1939`; the root's other readers, `get_scene_material_root`, `find_scene_room_by_id` and
`find_section_at_position`, read the sections' own fields). So the runs are bytes the game never reads, most likely
models an exporter left in the file.

`rel.scene` walks a scene by `sl_schema_walk_gaps` (sonarlib's `docs/porting.md`): the bytes between two reached
objects that are not zero padding become a gap, which keeps its place and its size in the host's data as bytes of
0xDD (`rel_gap_fill`), with no relocated word. The host's file lists its gaps after the relocation steps, a table of
pairs of 32-bit words, the gap's offset in the data and its size, and the trailer's `pad_14`, zeros on the console,
holds `gaps`, the table's offset and its count (`importer/relocs.cpp`). A file without gaps is byte for byte what it
was. The game's loader reads neither. In the build of `./preburst sanitize` the relocator's override,
`apply_rel_relocations`, hands the relocated file to `preburst_rel_gaps_poison` (`seam/pool_marks.c`), which poisons
each gap, so a read of one is an AddressSanitizer report that names the reader, a use-after-poison, and a wrong
verdict on a region shows when its floor is played there. AddressSanitizer marks whole 8-byte words: a gap's bytes
from its start to its last whole word are poisoned, and up to 7 bytes at its end, in the word the next object begins
in, are not. The marks go when the game frees the scene's block, as the system heap marks it then. In any build a
pointer read from a gap is 0xDDDDDDDDDDDDDDDD, no canonical address on x86-64, so a read through it faults at once.

That walk refuses a count taken from where the next object begins (`[extent]`), since with gaps the next object may
lie past bytes nothing reaches. A scene's motions were counted that way and the file holds no count of their rows, so
the schema's `SceneMotion` now takes them from `scene_motion_rows`: a motion holds a row for each node of the tree it
is played on that steps it, the most of its objects' trees where several play it, which `scene_checks`
(`importer/ninja.cpp`) counts from the game's readers (`ModelDrawContext.cpp:31-75`, `MotionContext.cpp:310-353`).
On the disc that count ends each of the 942 motions of the 198 scenes where the next pointed-at bytes begin.

The gaps cost their bytes: 21,014,616 in the package's scenes, and the 8 bytes a gap of the tables, 10,128. The game
reads a scene whole, as on the console, so the load reads those bytes too, and nothing else is done for them outside
the sanitized build. The 156 scenes are 128,883,904 bytes of the package, and the models compiled from them
316,418,876 in 94 entries, as 62 of the 156 files are another's bytes.

`preburst_import_test` checks the table's form and what `write_inline` and `read_inline` refuse (a gap over a
relocated word, gaps out of order or touching, a table outside the file); `preburst_scene_fixture` a scene with an
island, laid out as one gap; `preburst_scene_files` every scene the import converts, the game's own readers on the
host's file against the console's bytes, each gap's bytes the fill and no pointer of the tree into one, and the
totals above, 156 files, 1,266 gaps and 21,014,616 bytes, so a schema change that cut a pointer off, which the walk
would now keep as a gap in place of refusing, fails there; in the sanitized build it also checks each gap's marks.
`preburst_floor_cave1` starts on Cave 1, whose scene holds gaps.

## Files

| Path | What it is |
|---|---|
| `preburst` | The commands, a Python script for Linux, macOS and Windows ([development.md](development.md#hosts)). |
| `preburst.cmd` | `.\preburst` on Windows: runs `preburst` with Python. |
| `port.toml` | The manifest. It names the decompilation's config, configure steps, include roots and stand-ins for the host's headers, the units replaced or left out, and the gate. |
| `port.lock` | The pin: the decompilation's commit, and each edit's base. Written by `./preburst`, never by hand. |
| `decomp/` | The decompilation, a submodule. |
| `include/`, `override/`, `seam/` | The edits, as above. |
| `cmake/` | `version.cmake`, which writes the port's version, the checkout's commit, into a header at each build. |
| `adapter/` | `preburst_port.c`, the program's `main` (The adapter, above). Planned: this game's kit settings and its interpolation hooks. |
| `importer/` | `preburst-import`, as above: the rules and the class table beside them, the release's files and SHA-1s (`disc.txt`), the converters and the layers under them, the models' compile pass (`models.cpp`), the store's entry path and reader the port's load shares (`model_store.cpp`), and `preburst.schema`. |
| `tests/` | `preburst_game_test`, the whole game in one program: `preburst_link`, that it links and its static constructors run; `preburst_byte_order`, that its functions whose results depend on the CPU's byte order give the console's, `preburst_adx` and `preburst_adx_disc`, that CRI's ADX middleware reads ADX streams and ACX tables as the console did, and `preburst_prs` and `preburst_prs_disc`, that the game's PRS decoder reads what sonarlib's `formats/prs` reads and writes, each second one from your disc's own files and skipped without it; `preburst_math`'s checks of the game's math, `preburst_asm`'s of the C fallbacks of its assembly, `preburst_sdk_calls`' of the game's SDK calls on `kits/dolphin_sdk`, `preburst_musyx`'s of MusyX's runtime on `kits/musyx`, `preburst_net`'s of the game's own network calls on `kits/avetcp`, on the loopback (`net_rest_of_game.cpp` stands in for the rest of the game), and the layout checks of the SDK's, MusyX's and the network's headers; `preburst_heap`'s of the game's global `new` and `delete`, and of a `THeap` pool's blocks, zeros over what its earlier blocks left, at the addresses and with the room the game's arithmetic gives in the console's bytes, the console's count of a record whose console size is said and the size kept for the next pool when one refuses, freed with no free node after them, and, in a sanitized build, each byte's mark and the frees of what is no live block; `preburst_declarations`, by GCC, that the game's units agree on the names they declare but for the disagreements `tests/declarations.toml` lists (Declarations that disagree, above); `preburst_puns`, that no unit the build compiles reads a value's bytes at another width than it wrote them but for the puns `tests/puns.toml` lists (Byte-order puns, above); `preburst_card_serial`, that the game's new system file holds slot A's card serial high byte first, as the console laid it, and that each slot's check takes its own card's serial as its own, high byte first or low byte first as pre:burst's builds before 89b3ced wrote it, then put back high byte first, and the other card's serial in either order as not, on two cards the test makes in memory; `preburst_import_test`'s of the importer: `preburst_import_units` (its rules, layers and converters on inputs it builds, and its refusals), `preburst_import_rules` (every file of the release against the rules, every model file and member against the class table, and the integrity record's files against the game's `file_integrity_table`), `preburst_import_cipher` (its cipher against the game's `SubtractiveRng`, linked in) and `preburst_import_disc` (the disc in `decomp/orig/GPOE8P` imported, and the package read back, each of its 1,855 units' models' entries a store of that unit at its hash's path, skipped without one); `preburst_ninja_disc`, the disc's Ninja and Ginja models relocated as the game loads them and compiled by sonarlib's Ninja kit, with what each compile leaves out printed, skipped without the disc; `preburst_models_test`'s of the import's compile pass on the disc, each skipped without it: `preburst_import_compiles_models`, every tree and model of the files the model converters convert compiled with no failure, its node and model offsets those of objects the walk laid out, and with no bad parameters or unset vertex state but those the test names, none, with each converter's counts, the compile's time, the stores' sizes and the Ginja models' bytes printed; `preburst_model_store_roundtrip`, each file's store written, read and written to the same bytes, and each model read back with its key, counts and bytes; `preburst_import_offsets`, each stored offset an object of the walk whose host fields are its console fields converted, the pointers aside, and each node's host model pointer the stored model offset; `preburst_model_classes`, the units of the files the model converters convert counted by their files' classes, and no unit held by files of two; `preburst_models_skin`, each chunk model of every eighth file the model converters convert and of the city's and Forest 1's GSLs, the players' parts and the maker's BML, far from the origin and seen from near it, at rest and in three poses of each node turned by up to 45 degrees, each vertex core skins on the GPU within 0.01 of the console's sum of its writes in eye space (sonarlib's `sl_ninja_model_check_skin`), with `preburst_models_test skin` the same over every file, the full sweep; `preburst_ninja_bml_disc`, `preburst_ninja_shapes_disc` and `preburst_ninja_afs_disc`, the BMLs at the disc's root (the character maker's, the town's notice boards and the lock-on cursors), the shape samples and AFS archive, and the items' models, as the importer converts them, read by the game's own relocators and types and checked against the console's bytes, skipped without the disc; `preburst_ninja_parts_disc`, the players' parts read by `read_ninja_chunk` into a slot of the character arena, each object, model and list checked against the console's bytes, and each class's parts within the slot on the console and the host, skipped without the disc; `preburst_ninja_objects_disc`, `Effect_nt.rel` and the NPCs' models relocated by `apply_rel_relocations`, the tree and the texture list checked against the console's bytes, skipped without the disc; `preburst_scene_files`, every scene, collision, radar map and texture wave file the importer converts, the scenes' tables, the GSLs, the set data tables, the field's and the boss rooms' camera banks and the ending's credit lines, as the importer converts them, read by the game's own types and readers and checked against the console's bytes, skipped without the disc; `preburst_scene_fixture`, an `fmt2` scene the test builds, of an object's indirect record, a UV scroll of 0x18 bytes and a quaternion motion, converted and read the same, and four changes to it `rel.scene` refuses; `preburst_item_files`, the item tables and drop tables as the importer converts them, read by the game's own types and readers, each pointer inside its file, each count within it and each field checked against the console's bytes, and `ItemKT.afs`'s partition record measured, skipped without the disc; `preburst_counter_files`, Pioneer 2's counters' files the same way, the shops' stock tables, the tekker's rules and the counters' text of five languages, and the values the game's readers return from them, alike on the console and the host, skipped without the disc; `preburst_item_registry`, the item registry's 1024 pointers filled through `TItem::insert_sorted_by_id`, each new entry going inside the table, and emptied through `TItem::unregister_item`, which must hold exactly the items in it, in order and each found by its id, after every step, as it does only where the counts of bytes that move its entries are the host's; `preburst_table_files`, the tables the town reads, `ChatSensor.prs` deciphered and relocated by the game and read by its `ChatSensorTable`, each text inside its file and the console's, and `fogentry.dat`, `fogentry_a.dat`, `symbolchatcolli.prs`, `indinfo.dat`, `lightentry.bin`, `BattleParamEntry*.dat`, `ItemMagMotion.dat`, `ItemShieldEntry.dat` and `indirect.dat` read by the game's types and swaps, each field the console's, each in the order the importer takes it, skipped without the disc; `preburst_word_files`, the five word select files as the importer converts them, deciphered and relocated by the game and read by its `WordSelectDataUS` and `WordSelectDataEU`, each list's values below the counts the formatters index them by, each string inside its file and the console's, and each pointer inside its file, skipped without the disc; `preburst_set_rows`, Pioneer 2's set files as a quest's set records through the game's readers and ARAM, and every decoration file, stepped into the host's rows with the counts and fields the console's had, skipped without the disc; `preburst_area_scripts`, Pioneer 2's dialogue scripts read by `init_quest_script_context` with all 256 of the host's registers after each cleared and no byte past them written, skipped without the disc; `preburst_motion_files`, the players', the town NPCs' and the ending's motions as the importer converts them, deciphered by the game's own cipher into the cell the game decodes them into and relocated, each list, motion, row and key checked against the console's bytes, skipped without the disc; `preburst_integrity`, the integrity check on the importer's record, of a disc the test writes and of each change to it a player's disc could hold, and of the package when there is one; `preburst_view_clear_stretch`, `preburst_view_scene_before_2d`, `preburst_view_ids_stable`, `preburst_view_split_tiles`, `preburst_view_hor_plus`, `preburst_view_no_empty`, `preburst_view_hud_anchors` and `preburst_view_particles_unordered`, the scene's views on the null sink through the game's camera seams: the clear stretched with its id, the scene's view before the 2D as the effects' scene, the ids the same from frame to frame, each split screen's tile at the console's rectangle, the full-width scene stretched, no view without a draw, the HUD's windows at their layout points anchored to the corners they rest in at 21:9, and a block of windows reaching past the frame's upper third, and a view drawn in it, at its first window's corner, and the particle tree's sprites, drawn at swapped places the next tick, a run that pairs with none while the run after them pairs; `preburst_light_world_space`, `preburst_light_object_owners`, `preburst_light_spot_attn_kept` and `preburst_fog_from_scene`, the lights and the fog the draws on the kits take, through the game's own light and fog functions on the null sink: the scene's light and a point light in the world where the game put them, from either camera, and a light changed between draws one light for each of its values; two objects' lights, taken in the other order the next tick, each blending with its own; the scene light's own spot and attenuation over those its slot held, and the SDK's coefficients; and the scene's fog as core's, starting and ending at the scene's distances, with its range adjustment's table in core's order; with the package, `preburst_boot`, the boot to the title headless twice, with no draw dropped, untextured or stale and no function the screen's seam takes reaching GX's stubs, `preburst_calendar`, YES to the time set's question whether to return to the console's calendar, which ends the program cleanly once instead of launching the game again, `preburst_window`, the window's path with its settings and its log's file, whose first line names the port's version, `preburst_goldens`, six of the title's frames drawn on lavapipe, the same on two runs (`tests/goldens.scenes`), `preburst_maker`, the menus and the character maker headless to a character saved on the card in memory, with text drawn, twice with the same line and card, and once before the save, whose card the save changes, `preburst_city`, from the boot into Pioneer 2 offline and a walk there, twice with the same lines and card, the offline game's phase to the end, and once before the walk, from where the walk moves the player at least 50 units, and `preburst_chat`, the same walk and then `tests/chat_input.txt`, which opens the chat on each of its input modes, the word select among them, and the main menu, twice with the same lines and card, the offline game's phase to the end, and more texts drawn than by the walk alone (`tests/chat_test.cmake`), `preburst_forest`, Forest 1's first room fought, its pickups, the way back, the item pack and End game's save by `tests/forest_fight_input.txt`'s presses, twice with the same lines and card, and three shorter runs whose items lines show what the fight, the pickups and the pack changed (`tests/forest_test.cmake`), each failure naming a package older than the importer when it is one (`preburst_fail`, `tests/run_port.cmake`, which the shared headless run of the boot's, the maker's, the city's, the chat's, the floors' and the bind tests fails through as well), `preburst_menus`, twelve frames of the menus past the title through the maker to the episode select, the same way as `preburst_goldens` (`tests/menus.scenes`), and `preburst_pioneer2`, a frame of Pioneer 2 with the player's status, the same way (`tests/pioneer2.scenes`); `preburst_goldens_16x9` and `preburst_menus_21x9`, the same scenes once at 854x480 and 1120x480, each the 4:3 run's in its middle within a threshold of 8 (sonarlib's `sl-capture compare --port-reference`), the menus' with up to 3 pixels of a scene past it (`--share 0.00001`), as the maker's preview is 3D in the scene's view, which the wider display widens, and its other projection's floats can cover an edge's pixel the 4:3 run's does not, each row of the columns beside it one color, the clear's or a rule's (`--uniform-rows`), but in a scene whose line gives `sides=any`, the title's, whose sparkles reach the sides, and the maker's from the class select to the confirmation, where the wall's right strip fades along its rows, and in the game mode's scene the rules under its headers, rows 32 on the right and 43 on the left, their colors to the display's edges, and in the class select's the wall's right strip at row 240 within 8 of its color to the display's right edge; `preburst_load_wide`, the boot into the floor's load into Pioneer 2 by `tests/city_input.txt` at 1120x480, its pictures of the loads written and not compared, as the particles' frames move with the host's load times (`tests/load.scenes`), and its screen line with draws anchored right, the compass's, and drawn over the scene, the warp's; `preburst_menus_ui150`, the menus' scenes at a UI scale of 150, the 4:3 run's byte for byte, as only a corner's HUD grows past 100; `preburst_menus_smooth_text`, the menus' scenes with smooth text on, the same on two runs and at least one differing from the 4:3 run's, as the menus' scaled glyphs are smoothed; `preburst_hud_corners`, Forest 1 at 1120x480, the player's status, the radar, the action palette and the flash of its pressed entry, and then the main menu's windows at the frame's edges as at 4:3, its two regions within 8 at their anchors' places of `preburst_hud_corners_4x3`'s, a run at 640x480 (`sl-capture compare --region`), both with the scene's 3D hidden (`sonar.video.hidden_classes`), as the wider frame shows more of the scene behind the windows; `preburst_class_hidden`, Pioneer 2 with `sonar.video.hidden_classes=character`, its picture changed, the player's status region the 4:3 run's byte for byte, the 4:3 run's CHARACTER draws classed by the kit and its draws and classes the 4:3 run's; `preburst_bind_unbind`, `Effect_nt.rel` from the package copied into a block of the game's heap and relocated by `apply_rel_relocations`, its trees and models bound and each node's model drawn found, then freed by `free_to_sys_heap` with nothing left bound, loaded again into another block and bound from the models read the first time without a second read, and a load of other bytes over that block unbinding it as a miss, its bindings of its file's class, `EFFECT`, and a class set over the draws theirs until the one before is set again; `preburst_chunk_one_call_per_tree`, `preburst_chunk_hidden_node`, `preburst_chunk_nested_draw`, `preburst_chunk_ids_stable`, `preburst_chunk_object_owners` and `preburst_chunk_no_cpu_vertices`, the chunk draws' seam on the null sink through the game's `draw_chunk_object`, its walk and its leaf on trees the test compiles and binds, with poisoned models: one kit call a tree, a hidden node left out, a nested draw, stable ids, two of the game's objects that draw one tree each blending with its own draws when the game's walk takes them in the other order, and no vertex summed on the CPU; `preburst_ginja_queue_one_call`, `preburst_ginja_texture_matrix4`, `preburst_ginja_lists_mask`, `preburst_ginja_ids_stable` and `preburst_ginja_lights_fog`, the Ginja draws' seam on the null sink through the game's own entry points on trees the test compiles and binds: twelve nodes through the queue drawn by one kit call with no GX call, texture matrix 4 each node's environment matrix under `model_render_flags` 0x100000, left the last node's, and the one the game loaded without it, the lists masks 0 to 3 drawing no section, both lists, the secondary and both, the ids the same from frame to frame, and a lit record's triangle lit by the scene's light the game's `gjLight` functions set up and its ambient, by the ambient alone with the light's mask bit clear, and unlit and unfogged in the shadow pass, with the scene's fog and the class set over the draws; `preburst_ginja_radar_view`, the radar's marker drawn through the game's `TRaderMapCore` between two scene draws on the null sink, in a view of the radar's viewport and scissor in each of its three modes, the draws around it in the whole screen's, with no leak of GX's state; `preburst_chunk_written_values` and `preburst_ginja_written_values`, the game's writes into a model as values on the null sink (step 17g): a tree whose list `scroll_chunk_plist_uvs` scrolls, and one whose model `scroll_ginja_mesh_uvs` scrolls and `set_ginja_model_texture_slot` re-textures, each drawn by one kit call as a tree compiled from the bytes the console's writes leave draws, with the list and the model's arrays poison and unwritten, a texture the model lacks or a list no model has moving nothing, and a free over the model forgetting its values; `preburst_bind_every_draw`, the boot into Pioneer 2 by `tests/city_input.txt` and into Forest 1 by `tests/forest_input.txt` (9,400 ticks) with `--models-report`, in each the offline game to the end, files found in the package and models bound, no entry that failed to read and no model drawn that no load bound (`unbound 0`), and more files relocated in Forest 1; `preburst_floor_episode1` and `preburst_floor_episode2`, by `--start-floor 1:1` and `tests/episode1_input.txt` and by `--start-floor 2:14` and `tests/episode2_input.txt` (4,500 ticks each) with `--models-report`, twice: the offline game to the end, standing on Forest 1, area 1, and in Barba Ray's room, area 32, where the boss spawns its crawfish, with no entry that failed to read and no model drawn unbound, the two runs' lines, view, player, floor and card the same (`tests/floor_test.cmake`); `preburst_floor_cave1`, the same by `--start-floor 1:3` on Cave 1, area 3, whose scene holds gaps (The scenes' gaps); `preburst_floor_jungle`, the same by `--start-floor 2:7`, area 25, the floor that holds the most models while standing, past core's default capacities, which the adapter's `sl_render_desc` raises to the fullest runs' counts (`adapter/preburst_port.c`); each floor test also with no draw the Ninja kit failed and no blend that could not be made (`failures 0`, `shape_failures 0`), which is what a model bound past the capacities gives; `preburst_floor_cave2`, `preburst_floor_cave3`, `preburst_floor_volopt` and `preburst_floor_seabed_upper`, the same by `--start-floor 1:4`, `1:5`, `1:13` and `2:10` on Cave 2, Cave 3, Vol Opt's room and the Seabed's upper floor, areas 4, 5, 13 and 28, the floors that load the jellyfish's, the slimes', the door's and the dolphin's archives (The importer, a shape motion and `bml-dolphin.ninja`); the Seabed's lower floor, `2:11`, loads the dolphin's too and stands, but has no test while it draws a terminal's screen unbound, a tree's child drawn as a tree of its own (`TObjComputer::draw_model`, `TObjComputer.cpp:172`); `preburst_pending_file`, by `--start-floor 1:15`, that a run to the online lobby, whose scene `Scene/map_lobby_06n.rel` the package leaves out until step 16, ends there and not with 0, naming the file and the step, and that the abort's crash report names the port's version, the importer's, the stack's functions and the adapter's lines of the run, its phase and its floor (`tests/pending_test.cmake`); `preburst_replay`, that a run recorded with `--record` past the title replays by `--replay` to the same saves and card, that the run to the lobby's stop, recorded, replays to a stop in the same tick with the same lines, and that a recording cut to its half replays to its end and says so (`tests/replay_test.cmake`); and `preburst_format`, that the adapter's, the seams', the importer's and the tests' sources are as clang-format writes them. Planned: replays, the frame-rate sweep, GPU and CPU profiles, and the goldens compared with the original running in Dolphin. |

## Steps

The port is built in steps, each specified before it starts beside sonarlib's own, because sonarlib is where the
porting rules live. Each step's generic work lands in sonarlib and its game-specific work here.

| Step | Work |
|---|---|
| 1 to 8 (done) | The repository; the host's headers; the console's math; the Dolphin SDK on `kits/dolphin_sdk`; C for the game's assembly; the `host64` and `layout` rewrite passes; CodeWarrior's runtime; GX stubbed. Every unit compiles and the whole game links. |
| 9 to 12 (done) | The middleware's kits: MusyX on `kits/musyx`, weighted skinning in core, Ninja's and Ginja's models and textures on `kits/ninja`, and AVE-TCP on `kits/avetcp` with core's network. |
| 13 (done) | The importer, `preburst-import`, which writes `preburst.pkg` from the player's disc: the files the boot and the title read, each converted, copied or left out by a rule, their relocatable trees laid out again at the host's sizes. |
| 14 (done) | The boot: `preburst_port` runs the game's `main` from the package, in a window or headless, through its logos, agreement and time set to the title and its opening movie, with its sound and the pad. |
| 15 (done) | The title's draws: the logos' and the title's screen draws moved to seams on `kits/ninja`, so the window shows the game. |
| 16 | The rest of the disc: every other file the game reads, its scenes, archives, tables, BMLs and motions, converted or copied. |
| 17 | The draws: every other unit that calls GX moved to a seam on `kits/ninja` and core, with no translation layer and nothing interpreted, the stubs deleted with the last call, and Ninja's and Ginja's models compiled at import into core models in the package. With them, the measures Animal Crossing's port has: `--measure` from a pipeline list at 144 and 360 Hz, state hashes along a replay, the GPU's own time by timestamps, the instructions a tick, the profile-guided build's training, and the seam audit. |
| 18 | Input and saves: the ASCII keyboard, the memory card on `kits/card`, a Dolphin card's saves imported and exported as GCI files, and input recorded and replayed. |
| 19 | Movies: a reader of Sofdec's SFD files in sonarlib, answering the game's hooks into `movie.rel`, which is neither decompiled nor loaded. |
| 20 (done) | Fusion: the fused multiply-adds of the units CodeWarrior built with `-fp_contract on` written as such. The decompilation spells each as CodeWarrior's intrinsic, `__fmadds` and its kin (its `include/fused.h`), which sonarlib's `sonar/legacy/compiler.h` rounds once, inline, as the console's instruction did; every other multiply and add rounds twice, as the console's did, by `-ffp-contract=off`. |
| 21 | Against the original, then sonarlib's features: goldens and replays compared with Dolphin, then every feature sonarlib gives Animal Crossing's port brought to parity here, each with its off switch and each measured as step 17 measures the draws. A feature the port can take earlier is taken earlier. |
