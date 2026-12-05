# Architecture

pre:burst, re:burst's GameCube sub-build ([README](../README.md)), compiles Phantasy Star Online Episode I & II
Plus's own code for PC and runs it on sonarlib. The code comes from the decompilation, which the port never edits.
sonarlib replaces the console under it. The porting rules are
[sonarlib's](https://github.com/zeroz41/sonarlib/blob/master/docs/porting.md); this page says how they apply here.

## Aims

- **The whole game, playable.** Driven until every floor plays, then compared with the original running in Dolphin.
- **Every draw at a seam, nothing translated.** The game's draws reach sonarlib's core through seams on `kits/ninja`
  and core's own API. There is no GX translation layer, no TEV or lighting interpreter and no GX state machine.
- **Models compiled once.** Ninja's and Ginja's models are compiled at import and bound where the game loads them. A
  draw hands core the compiled model, the node matrices from the game's own walk and the values that change. It never
  reads the game's display lists again. Animal Crossing's port could not do this, as its emu64 kit walks the game's
  display lists every frame.
- **Less CPU and GPU a frame.** The draws go into core's retained, batched pipeline, not drawn the way the console
  drew them, and each step that touches a frame measures its cost.
- **Every sonarlib feature, each with an off switch.** Any frame rate, resolution and aspect, the post chain, texture
  packs, lighting and effects, the overlay and replays. Off, each gives the original.
- **64-bit optional, 32-bit open.** The `host64` pass widens addresses for modern hosts; without it a 32-bit build
  stays possible, for a later port to the Dreamcast or another 32-bit host.
- **Only the overrides that are needed.** Each override exists because the decompilation, as it is, cannot run on the
  host, and it goes once pso-decomp fixes the cause. The decompilation is never edited, so its updates come in
  cleanly.

## The layers

```
decomp/          the game's code, as pso-decomp has it; never edited
include/         headers the port shadows, each at the include path of the one it replaces
override/        functions the port overrides, one a file, found by their address
seam/            the port's own units: the frame, the screen, the views, the models and their draws, the lights,
                 the textures, the heap, the draws' owners, the boot, and the few names of MSL's the game uses
adapter/         the program's main (preburst_port): it starts sonarlib and the kits and runs the game's main
importer/        preburst-import, which reads the player's disc and writes the package the game reads its files from
sonarlib         fetched by the build: core (drawing, audio, input, saves, settings, frame pacing) and the kits
                 (one for each SDK module or middleware, for any game that uses it)
```

The game's code calls the SDK and its middleware by their original names, as it did on the GameCube. sonarlib's kits
define those names on its core. The game never calls sonarlib, and nothing in sonarlib knows about this game.

The game's `main` returns nothing, and C++ on the host would take it for the program's. Every game unit is compiled
with `main=preburst_game_main`, which the adapter calls.

## The adapter

`adapter/preburst_port.c` is the program's `main`, and the only file of the port that is not the game's, a seam's or
an override's. Its options are in [development.md](development.md#play-options). It starts sonarlib in the order
Animal Crossing's port does:

1. sonarlib itself, with the port's and the importer's versions for the log and the crash report; in a window, the
   player's directories, the log file and `settings.toml` with each `--set` over it;
2. the renderer (the GPU in a window, the null sink headless), the package mounted as `game:`, input, the memory
   cards' save store and the clock, which is deterministic headless, recorded or in a replay;
3. audio, with MusyX's frame of 160 samples at 32,029 Hz, and the window, its settings and the overlay;
4. the Dolphin SDK kit on the console's main memory and the disc on `game:`, the MusyX kit on the SDK's ARAM, and in a
   window the network kit, `kits/avetcp`;
5. the game thread, which runs the game's `main` at fixed ticks (`seam/boot.cpp`). The main thread presents the
   frames the game submits until the window closes.

The run ends at `--ticks` or when the window closes, and prints a line of ticks, frames, audio and the phases the
game's main loop entered, with a hash of the last frame headless.

**When it fails.** The port's version is the checkout's commit, with `+` for uncommitted changes, and the log's first
line names it and the importer's. A window's log is also a file in `user:logs/`, the last five runs kept. A crash
writes sonarlib's crash report beside it, or to stderr headless: the cause, both versions, the crashed thread's stack
by name, the log's last lines, the settings, and the adapter's own lines (the run's kind, its tick, its recording, the
main loop's phase and the floor). Those lines are built without the C library, as a crash handler must. The game
stops this way when it opens a file the package leaves out (The importer).

`--record <file>` records the pads each tick, the calendar, the cards' saves and the start floor, writing each tick as
it begins, so a crash or a kill leaves the recording up to that tick. `--replay <file>` runs it again on the recorded
saves, in memory; `./preburst replay --sanitize <file>` puts the sanitizers' build on the very run that failed. A hang
is a crash too: with `--watchdog <s>` the main thread aborts the game's thread when no tick has passed for that long,
so the crash report shows where the game was. The soak runs every floor of both episodes so.

A setting changes during a headless run as a player's change in the overlay does: a `set <key>=<value>` line of the
input script takes effect at that tick. `preburst_live_settings` checks that each video setting changed live draws as
a run started with it does.

## The seams

The seams are this repository's units in `seam/` and the overrides that call them. An override keeps the game's own
lines where it can and hands sonarlib values, never GX's commands. `seam/preburst_seam.h` lists their calls.

### The frame

`seam/frame.c`. The game's frame begin, its copy to the display, its present interval and its frame end begin one of
sonarlib's frames, cleared to the game's clear color, submit it and wait for the next tick. The wait is the runtime's,
not the console's count of retraces with interrupts off: each of the game's frames is one tick, 30 a second at the
game's interval of 2, and after a long frame the runtime catches the game up to the clock.

### The screen

`seam/screen.c`. The game's 2D, the logos, the agreement, the time set, the title, the menus and the HUD, is drawn on
the Ninja kit's screen (`kits/ninja/screen.h`). The overrides of the functions that drew it with `GXBegin` hand the
screen their vertices, and those of the game's state calls hand it their blend, depth, alpha test, cull, viewport,
scissor, matrices, the one TEV stage's mode and GX's swap tables, which a particle strip uses to read alpha in every
channel. The full-screen quads over the scene's capture, the motion blur's overlay and De Rol Le's tunnel, are drawn
here too.

Between two ticks the screen's runs blend: each run has an id of what it draws and its place among the frame's runs,
so with smooth motion on a chat balloon moves into place and its name plate fades in. A run whose id changed pairs by
place with one drawn alike, so a balloon that the game re-crops each tick while it opens opens smoothly, and text that
types out keeps its glyphs. The particle tree's sprites, which the game rebuilds in an order of its own each tick, are
marked unordered and pair with nothing. A sprite the game placed from the world is marked as placed by the tick's
camera, so sonarlib shows it between ticks through the blended camera, as the world.

### The windows and the HUD

`seam/windows.cpp`. The game's windows, the field's HUD and the in-game menus, are laid out on any display and at any
UI scale by sonarlib's panel layout (`sl_panel_layout_run`). The override of `TWindowCtrlScreen::render`, the one place
each viewport's windows are drawn, hands each window to it, and the seam only marks what each one is: where it rests
on the console's frame, a menu or the HUD (`window_flags` 0x20), shown or closing, and a speech balloon, which belongs
to the scene. Windows that touch are one block, anchored where its first window rests, so a block in a corner keeps
to the display's corner and a menu moves with its sub-windows. The HUD follows `sonar.video.ui_scale`; the menus are
drawn at their own scale, between the console's 100 and 150, as large as each finds a place clear of the HUD. At the
game's own 100 the console's frame is kept on any display.

The menu's backdrop strips stretch across the display, with their inner edges where the windows beside them are
drawn. The 2D the game places at a point of the scene it projects, a speech balloon over its speaker, an item's name,
a damage number, a help text, keeps to that point on any display (`SL_NINJA_SCREEN_IN_SCENE`). The menus' rules and
the character maker's walls reach the display's edges, the loading compass keeps to the bottom right corner, and the
effects the game draws in its 2D at places it projects, the particle tree, glares, lens flares, are drawn over the
scene after its bloom. The title's windows and every phase outside play stay centered.

### The scene's views

`seam/view.c`. The game's 3D is drawn in views of its own in each frame, before the 2D, so sonarlib's effects find
the scene and widescreen widens it. A view's state is the projection, viewport, scissor, the camera
`set_camera_look_at` makes and the split screen's tile. A view opens at the first 3D draw after the state changed, so
a set-up that draws nothing makes none. Views get stable ids by kind (`sl_view_ids`), and a frame begun in another
phase than the last blends nothing.

The radar draws in a view of its window: the overrides of `TRaderMapCore`'s viewport and scissor calls hand the
screen the radar's box, so its map keeps to the HUD's corner at the HUD's size, and no effect or added light reaches
it.

### The lights and the fog

`seam/lights.c`. GX's light objects are the lights' seam: the game's own light functions set them up, the values are
computed as the SDK computes them, and each of GX's eight slots keeps its light. A draw on the kits takes the lights
of its channel's mask, each placed back in the world by the inverse of the draw's view, so a light held through a
frame is one light of the frame and one changed between draws is one for each value. A light's id is the game object
that takes it first, so it pairs with the same light next frame whatever was drawn before it. The fog is taken the
same way from `GXSetFog` and `GXSetFogRangeAdj`, and the shadow pass's draws take none, as on the console.

The actors' light objects (`TActorLight`), a technique's charge, a weapon's glow, a hit's flash, are handed to
sonarlib as moving lights of their actor alone, at a transform sonarlib blends between ticks (`seam/scene_lights.cpp`).
With sonarlib's added lights off, nothing of them is read. The adapter gives `world_meter` 10, the game's units in a
meter.

### The textures

`seam/texture.c`. The overrides of the game's texture and palette binds hand their texels, format and palette to the
seam, which makes core's texture through sonarlib's `formats/gx` and keeps it by its texels' hash. The functions that
write or free texels the game has drawn with tell it, so a texture is made again only when its texels change. A
texture loaded into a slot is made then, under the load, so no draw decodes it. `--check-texels` hashes every bind
again and counts the stale ones.

### The heap

`seam/heap.c`. The game's global `operator new` and `delete` replace the process's, so sonarlib's C++ code, RmlUi and
the GPU driver reach them too. A block for a thread that is not the game's, for code inside sonarlib, or from before
the game's heap exists comes from the host's heap, and every block goes back to the heap it lies in. The forms C++
adds go through the game's (`seam/new_delete.cpp`), so a sanitizer's runtime takes no block from one heap that
another gives back.

### The models

`seam/models.cpp`. The game's relocators are seams: `apply_rel_relocations`, `apply_pointer_relocations`,
`relocate_data_block_pointers`, `read_ninja_chunk` and `load_nj_chunk_model_resource`. Each hands the seam the loaded
bytes before it adds the base, the same bytes the importer hashed. The seam hashes them once, opens the package's
entry `preburst/models/<hash>` and binds each compiled tree and model at the address the game loaded it to, in
`kits/ninja`'s table. The same bytes loaded again bind without a read. A load over a bound block unbinds it first,
and every free of the game's system heap passes `free_to_sys_heap`, whose override unbinds the block's range.

Each entry carries its file's class from the importer's class table (world, character, sky, effect, HUD), so a class
hidden by `sonar.video.hidden_classes` hides its draws. `--models-report` prints the bindings, the misses and any
model drawn that no load bound.

### The chunk draws

`seam/chunk.cpp`. The game's chunk models are drawn on the Ninja kit from the models bound at load, with nothing of a
model read at a draw. The overrides of the game's five draw entries open a draw of their tree's binding, and the
game's walk runs as on the console: it multiplies its matrices, hides nodes and calls its nodes' callbacks. Its leaf,
`draw_chunk_vertices_cached`, hands each node's model, matrix and draw state to the seam in place of reading the
model, and the close draws the tree by one `sl_ninja_draw_chunk` call. A callback that draws another tree opens a draw
over the open one; the open draws are a stack.

Blends draw on the GPU. The character maker's proportions become a morph of the tree's compiled model whose keys are
the samples' models (`sl_ninja_morph_create`), and a shape motion, the jellyfish's, the slimes' and Vol Opt's door's,
a morph whose keys are the motion's keys (`sl_ninja_shape_create`). A leaf whose model the open tree does not hold
draws that model alone by its own binding. A tree the game keeps in its own code, such as a debug cylinder, is
compiled from its host structures at its first draw. Only a model nothing bound draws nothing, and is counted.

### The Ginja draws

`seam/chunk.cpp`. The game's Ginja models are drawn the same way, on the chunk draws' stack. The five entry points open
a draw of their root, and the walk's leaves, `queue_model_draw_matrix` for the model queue and `draw_ginja_model_lists`
for the rest, hand each node's model, matrix and state to the seam; the close draws a run of leaves in one state by one
`sl_ninja_draw_ginja` call. A queued node draws in the state the console's queue would have drawn it in. Of the game's
texture list, which runs to hundreds of textures, a call makes only those the model binds.

### The game's writes into a model

The game writes into a model's own data. `scroll_chunk_plist_uvs` and `scroll_ginja_mesh_uvs` scroll its texture
coordinates (water, light shafts, warps, screens). A `UvScrollBuffer` scrolls an fmt2 scene's flagged models (runs
measure them on Cave 2, Ruins 1 and the Seabed's upper floor, the lobby's by its code; Forest 1 and Pioneer 2 make none)
and a jungle door's: `collect_scroll_uv_entries` sets the wraps to repeat, and `UvScrollBuffer::apply_uv_offset` sets
the coordinates. A `StripBufferPair` scrolls a chunk list's strips of one texture from a copy it took (Olga Flow's, the
city's seasons'). `set_ginja_model_texture_slot` changes a model's texture (doors' and switches' states). And bosses and
enemies store bytes into a chunk model's polygon list, most of them material colours (Vol Opt's flashes and fades,
Epsilon's guard, De Rol Le's pulses): their overrides keep the game's lines and store and load through
`preburst_models_store8` and `preburst_models_load8` (and their 16 and 32), which keep the console's bytes beside the
model, never in it, and hand them to the draw as the kit's list writes. A bound model's bytes are never read by a draw,
so each is a seam that hands the change to the models' seam as a value, the console's 16-bit sum or the console's bytes,
and the draw gives the kit a texture transform, which sonarlib blends between ticks, another texture, or the bytes a
list write names. A load or free over a model forgets its values. `--check-models` (`seam/model_check.cpp`) hashes each
bound model's bytes at its draws, and fails the run when they changed with no seam's report; the floor tests run with
it.

### Captures, shadows and water

The game draws its shadow casters from a light above the camera into a corner of the frame and copies them to its
shadow map; its telepipe and refracting particles read the scene's capture through two TEV stages and an indirect
lookup; its water and floor reflections read a capture or a render target the same way. The overrides of those set-ups
keep the game's lines and hand their stages, generators and indirect state to the draws' state as GX holds them, and
the kit draws them through core's combiner. A capture becomes core's copy of the view, made only when something reads
it. With `sonar.video.shadows` on, core hides the game's own shadow pass and draws its shadows instead.

### The 3D strips

`seam/strip.cpp`. The particle strips, trails, lines and fans the game writes with `GXBegin` each frame keep the
game's arithmetic and write their vertices into the seam's buffer, which draws each strip as one mesh in the scene's
view, with no GX call. A line's width is drawn as quads that wide. Each strip's id is its object's, its family and its
place, so the presenter blends it with its last frame.

### The draws' ids

`seam/objects.cpp`. The presenter blends a draw between two ticks with the draw of the same id in the last, so each id
belongs to one of the game's objects. The overrides of the game's object walks, `TObject::render_nodes`,
`render_deferred_nodes` and `render_shadows_for_each_node`, mark each object's render, and every chunk or Ginja draw,
strip and light inside takes an id from the innermost object, the key of what it draws and a count of that pair in
the frame (core's keyed owners, `sl_owner_begin_keyed`). The shadow pass and each split-screen tile count apart. An
object is its place in the console's memory, retired when `TObject`'s destructor runs, so an object made where another
ended never blends with it. The model's owner alone would blend one object with another's matrices whenever the frame's
order changed.

### No GX

`include/dolphin/gx/GXVert.h`, `seam-policy.toml`. The port links nothing of GX: each GX call the game makes is in an
override that hands its values to a seam on the kits, and the SDK arithmetic those values come from (render modes,
buffer sizes, fog, light attenuation, projection) is sonarlib's, tested against the SDK's own. The seams keep the game's
values in the console's terms, `formats/gx`'s, and nothing stands in for GX under its names. The shadow of GX's vertex
header leaves out the write-gather FIFO and declares the vertex writes without defining them, so a unit that writes a
vertex fails to build or link. `preburst_no_gx` fails when an object or library the program links defines or uses a GX
name, and `preburst_seam_audit` when a file that names GX is missing from the seam policy or calls it.

### The draw distance

`seam/distance.cpp`. sonarlib's `sonar.video.draw_distance` on the game's hiding by distance, for the drawing alone. At
`game`, the default, every hook gives the game's answer. At `far_plane` the game's distance tests, its objects' view
depth, the boxes' fade, the corpse marks, the doors, the lens flares, the map's cull radius, answer out to the view's
far plane, while the game keeps its own answer. A display wider than 4:3 also widens the game's screen-edge tests, and
shows a thing the game hides by its centre behind the eye whose sphere reaches into the view, so objects at the sides no
longer pop in and out as the camera turns. While shadows or added lights are drawn, a thing the game hides beside or
behind the view is drawn too, marked unseen (`sl_frame_unseen`), where its light may reach the view (within its radius
and the lights' reach, sonarlib's `sl_render_get_reach`) or its shadow may fall into it (its sphere swept along the key
light's way, `sl_render_get_shadow_throw`): sonarlib casts its shadow and takes its light, and leaves it out of the
view's own pass, so a shadow or a light reaching into the view does not leave with its thing, and a caster whose shadow
falls away from the view is not drawn. An object's test gives a sphere about where it stands, not one that holds its
drawing, so an object is kept within its shadow's throw of the view whichever way the light falls; the map's objects
are kept one by one by their drawings' spheres (their models' spheres placed by their nodes, learned once a section),
so only those whose shadow falls into the view are drawn (`override/TScene_render.cpp`). A thing within the lights'
reach alone is drawn for its light alone (`sl_frame_unseen_light`), of which sonarlib keeps only the draws that may
give light; one that gave none, most of the map, is left out after its first try and tried again once every 64 frames.
With both off the reach is 0, and nothing is drawn for it.

The game decides visibility inside an object's render, and the render writes the object: its visibility flags, a
fade's alpha, `rand()`. So the walks draw each object for the drawing first, with its pool block, `rand()`'s state and
the draw state saved, and when a hook answered differently from the game they put them back and run the render again,
its draws muted, so the game keeps what its own render writes. `--state-hashes` proves it: two runs of the same
presses, one at `far_plane` and one at `game`, write the same hashes of the game's state each tick.

### The boot and the logos

`seam/boot.cpp` and `seam/logos.cpp`. `main`'s override records each phase of the main loop the game enters. The
setting `port.skip_logos`, on by default, lets Start or A end a boot logo, which then fades out by its own code; off,
each holds its full time, as on the console. The title's WEBSITE and the network setup start another program of the
disc; its seam hands the start to the Dolphin SDK kit, which boots the disc again at its logos, as the console did when
the browser ended.

### The players and the floors

`seam/player.cpp` and `seam/floor.cpp`. The run's report reads the player's place, stats and inventory through the
game's own headers, which the tests compare between runs. `--start-floor <episode>:<floor>` asks the game for a floor
the way its quest opcode `go_floor` does, once Pioneer 2 stands, so a headless run can reach any floor. `--rooms` and
`--fights` then visit each room and wave in turn, for the soak.

### The console's state

`seam/player.cpp` and `tests/console_state.watch`. The original in Dolphin is the measure of the game's behavior.
`--state-trace <file>` writes a row each game tick: the phase, the floor, the pad the game read, `rand()`'s state, the
player and the first entities, and the story flags. `tests/console_state.watch` names the same values at the console's
addresses. sonarlib's `sl-capture trace` plays the port's pads into Dolphin and reads the watches each tick, and
`sl-capture compare-trace` names the first tick where each value parts. The rows count game ticks, not time, so loads
line up on both sides.

### Sound and movies

`seam/musyx.c`. The game's push of a sound group hands `kits/musyx` its project, pool and sample directory, converted
to the host's order; its pop frees them. CRI's ADX middleware compiles as the game's own code. `TMovie` makes no player
until step 19 reads the game's SFD movies, so the movie phase ends before its first frame, the game's own path for a
player that failed.

### Online play

`seam/online.cpp`, `seam/online_lobby.cpp`, `seam/online_scenes.cpp` and five `change` overrides. The title's ONLINE
GAME connects to a server the player chooses in place of Sega's, through the game's own scenes. `kits/avetcp` is the
broadband adapter, so there is no modem, PPP or `switcher.dol`. The rest, ships, blocks, lobbies, games and downloads,
is the server's.

- **The network's settings** (`override/load_network_info.cpp`). There is no settings file on the card. Broadband by
  DHCP fills `ntInf`, as its load does for a file it cannot read. The DNS servers are the lease's, which the kit
  answers by the host's lookup.
- **The server** (`override/TProtocol_set_server_info.cpp`). The game's one connect goes to the chosen host and port,
  not to `game04.st-pso.games.sega.net`. With no server chosen it answers the game's 2, "cannot resolve", and looks
  nothing up: Sega's names never leave the host.
- **The server list** (`override/TAdMultiChgGameModeGC_open_enter_serial_access_scene.cpp`,
  `override/TAdMultiChgGameModeGC_create_mode_scene.cpp`, `seam/online_scenes.cpp`). After the license agreement,
  where the console asks for the Hunter's License, the game lists the servers: the entries of `servers.toml` and the
  chosen one, with the chosen one selected and "Add a server" last. The list is made of the game's own windows, as
  the scene states 30 and 31 that `create_mode_scene` adds after the console's 0 to 29. A on a server chooses it and
  connects. "Add a server" opens the game's keyboard, as the PPP password's screen does, for an address, `host[:port]`.
  The address is saved to `servers.toml` as an entry named `host:port` and chosen, and the list opens again. B goes
  back. The game's keyboard takes the pad, as on the console.
- **The Hunter's License** (`seam/online_scenes.cpp`). The chosen server's license fills the serial number, the
  access key and the password, and the online phase follows. The screens that ask for them are not shown. With none,
  the console's screens take the character's license or ask for one.
- **The character's save** (`override/store_serial_access_key.cpp`). While a server's license is in use, the game
  stores none of it in the character, which keeps its own.

The setting `port.online.server` chooses the server. It is either the name of an entry in `config:servers.toml` or
`host[:port]`, and the port is 9103 when left out. It is empty by default, which means none. An entry looks like this:

```toml
[[server]]
name = "Home"
host = "192.168.1.20"   # a name or an IPv4 address, at most 31 characters
port = 9103             # optional
license = "made"        # optional: "made", "save" or "fixed"
```

Each `license` value takes the license from a different place:

- **`made`**, the default. The port makes the license on the server's first connect, from the host's random source:
  a serial of 8 hexadecimal digits, an access key of 12 digits and a password of 8 letters and digits. It is kept for
  that server.
- **`save`**. The character's own, a console's imported with `sl-card` among them.
- **`fixed`**. The serial, access key and password the player writes in the license file.

A server named by `host:port` that has no entry gets a made license, kept under `<host>_<port>`.

The entries hold no secret, so they live in the config folder with the settings. A license is a server's account key,
which cannot be fetched again once lost. It lives in the data folder, in `user:servers/<entry>/license.toml`, with the
keys `serial`, `access_key` and `password`:

- it is written atomically;
- on POSIX hosts its folder is 0700 and the file 0600;
- it never goes in `settings.toml`, the log or a recording.

A headless run has no user folders, so it keeps a made license in memory for that run alone.

`--network` is a headless run with the network on (adapter/preburst_port.c). It is paced, since a server answers in
its own time and not as recorded, and its report adds a line of the seam's counts and the lobby the game is in.
`preburst_online_store` and `preburst_online_overrides` test the store and the overrides without a server.
`preburst_online` (tests/online_test.py) runs the whole path against a newserv on 127.0.0.1. It is registered only
when `PREBURST_NEWSERV` names one at configure time.

## The rules

- **The decompilation is never edited.** `./preburst check` proves it at every configure. A change that keeps the
  match goes upstream to pso-decomp. The build's rewrite passes (`host64`, `layout`, `convert`) edit copies in the
  build directory. Anything else is an override, a shadowed header or a replaced unit, each tagged with its kind.
- **Only the seams call sonarlib.** The seams and the adapter are the only code that includes sonarlib's headers,
  apart from a few that every unit needs: `sonar/legacy/types.h` in the shadowed type headers, `sonar/legacy/compiler.h`
  and `sonar/legacy/libm.h`, which `sonar::legacy` forces into each unit, the console's instructions for the C
  fallbacks of the game's assembly, and `sonar/endian.h` in the overrides that read a given byte order.
- **Generic in sonarlib.** Whatever another GameCube game could use is built in sonarlib, never here: the Dolphin SDK,
  the kits for MusyX, Ninja and Ginja and AVE-TCP, the formats and the enhancements. This repository keeps what only
  this game has.
- **sonarlib's public API only.** The port uses the headers and targets sonarlib exports, and `SonarPort.cmake`. It
  never names a path inside sonarlib's sources. Today the build pins a sonarlib commit; from sonarlib 1.0 it will pin
  a release.
- **One command.** `./preburst` is the entry point for everything.

## Keeping up with the decompilation

pso-decomp keeps changing after it is matched: cleaner sources, folded units, renamed functions. `./preburst update`
takes all of it. Each override is found again by its function's address, so a rename or a move does not lose it; each
original that changed is merged into the port's copy three ways; the gate runs; and if anything fails, nothing
changes. A conflict is left in `.sl_port/update/` to resolve.

### What the overrides are

There are 396 overrides and 11 shadowed headers. By kind, `./preburst status` counts:

| Kind | Overrides | What they are |
|---|---|---|
| `seam` | 233 | The port itself: the frame, the screen, the views, the relocators, the draws' entries and leaves, the shadow pass, captures and TEV set-ups, the strips, the windows' layout, the integrity check, and the start of the disc's other programs |
| `portability` | 133 | What the decompilation, as it is, cannot run on a 64-bit little-endian host |
| `enhancement` | 19 | The draw distance's hooks |
| `interpolation` | 4 | The object walks and `TObject`'s destructor, which own the draws' ids |
| `change` | 7 | `TMovie`'s constructor until step 19, the skippable logos, and online play's five: the network's settings, the server, the server list's two and the license's save (Online play) |

The seams stay: they are the port. The portability overrides each name the decompilation's change that retires them,
and are reported to pso-decomp, never fixed here. By cause they are:

- **C for the game's assembly.** Paired-single math and MusyX's DSP effects, until pso-decomp writes them in C.
- **Byte order.** CRI's ADX reads its streams in place, big-endian; the game's swaps, the network's ports and
  addresses and `SubtractiveRng`'s words; values the console laid out in its byte order that the game reads a byte at
  a time, found by `preburst_puns` (Byte-order puns); and the materials' colors in Ninja's chunks, which the importer
  lays out as 16-bit words in the host's order.
- **Sizes in the console's bytes.** Strides and counts that assume a 4-byte pointer: Ninja's motion rows, the item
  registry's pointers, the floors' set rows and the quest VM's context, whose values hold pointers.
- **Objects read through another type.** Members reached at a console offset, views laid over another record, and
  variables the console's linker placed side by side that the game reaches as neighbors.
- **Declarations that disagree** with their definitions in a way that changes a value on the host (below).
- **The game's pools,** which count the console's bytes and zero their blocks (below), and its `operator new` and
  `delete`.
- **One-offs:** the console's locked cache at a literal address, a thread that polls without blocking, and a few more.

The two shadowed headers that are not the C library's or the SDK's types size the character arena's slots and the
item loader's model slots for the host, 0xB000 and 0x3000 bytes, since the host's models are larger than the
console's. `preburst_rewrite_faults` runs the `layout` pass's census and fails on a read past a variable, an object
read as another type, or a byte count over host-sized objects that no override, pass or listed review accounts for.

#### Declarations that disagree

A unit of the decompilation declares what it uses from another unit itself, and its declaration can disagree with the
definition: a parameter left out, a byte's result read as a word, a `Vec` by value declared as its address. On the
console most changed nothing; on the host some change a value, and no compiler of one unit sees them.
`preburst_declarations` compiles the game's units with GCC's LTO objects and links them with `-Wlto-type-mismatch`
and `-Wodr`. Each warning must be listed in `tests/declarations.toml` with why it changes nothing or which override
fixes it, and an entry that matches no warning fails too. Under Clang the test is skipped, as only GCC writes the
bytecode it reads.

A call through a cast of a function to another type is the same problem inside one unit, and no link sees it. On the
host only a narrow result's low bits are defined, so `TWindowSubMag::create_action_menu`, which reads `is_mag_full`'s
`bool` as an `s32`, grayed the mag's feed entry on Clang and not on GCC. Its override calls the function by its own
type.

#### Byte-order puns

The decompilation reads some values' bytes at another width than it wrote them: a word's bytes through a `u8 *`, a
union's bytes against its word, a copy from one type into another. The console laid a word high byte first and the
host lays it low byte first, so such a read gives the host another value. `preburst_puns` walks every unit the build
compiles, the game's with each override in its original's place and the port's own, and lists each such read. Each
must be in `tests/puns.toml` with the reason it reads the console's value. A defect is fixed by a portability override,
never listed. An entry whose reason starts `UNTRIAGED:` is a library family past the triage's cap, read once and left
for its own pass: listed so the test guards everything else, with no claim that it is safe.

#### The pools count the console's bytes

The game takes its objects from pools, `THeap`s, each a fixed size in the console's bytes: `obj_heap` for every
`TObject`, `alt_heap` and the particles' own pool for particles, and smaller ones for area events, file reads, set rows,
the radar and the message log. A full pool refuses, and the game makes no particle, no enemy, no message. On a 64-bit
host the records are larger, a `TParticle` 248 bytes against 196, so a pool that counted the host's bytes filled
sooner than the console's, and the load's tunnel to Pioneer 2 lost a third of its streaks.

So the pools count the console's bytes:

- sonarlib's `layout` pass finds every allocation from a pool of a record the host sizes otherwise and says the
  console's size just before it (`sl_mem_console_size_next`).
- `heap_alloc`'s override counts the block as the console did, with the console's 8-byte header and alignment.
- The arena is `PREBURST_POOL_SCALE` times the pool's size, the pointer's size over 4, and each node lies at its
  console offset scaled. A record whose node cannot hold it is logged and fails the tests.

A pool takes the blocks the console's took and refuses those it refused, and its free list has the console's shape. On
a host of 4-byte pointers the scale is 1. `preburst_heap` checks the counts and places at each alignment.

#### The pools under AddressSanitizer

A pool is one block of the system heap with the game's free list inside it, so to AddressSanitizer a read past one
object into the next was a read inside one live block. In the sanitized build, `THeap`'s two overrides mark the pools'
bytes (`seam/pool_marks.c`): `heap_alloc` poisons a pool's header and free nodes and unpoisons exactly the bytes asked
for, and `heap_free` poisons the block again. A free of something that is not a live block is reported at
`seam/pool_marks.c`, under its caller. Without the sanitizer the marks compile to nothing, and they change no node,
address or size.

The game's walk to a pool's first free node after a block has no test for the list's end, because the console's
8-byte header always leaves a node there in a pool of alignment 16 or 32. The message log's pool, of alignment 8, can
take its last node whole, and so could every pool of alignment 16 before the pools counted the console's bytes, which
crashed Episode II's floor 14. `heap_free`'s override stops the walk at the list's end.

## 64-bit and the host

The game was written for a 32-bit big-endian PowerPC. The port is this repository's own files, in this order of
preference:

1. **The types, the C library and the compiler.** Each is fixed once, for every unit. The type headers are shadowed
   onto `sonar/legacy/types.h`, so `u32` is 32 bits everywhere. The host's C library replaces the decompilation's
   stand-ins, and `preburst_headers` proves no unit reaches one. CodeWarrior's extensions, intrinsics and runtime
   helpers come from `sonar::legacy`. The game's math is MSL's own, built as `preburst_msl` under names of its own, so
   the host's math library computes none of it; so is `rand()`, so the game draws MSL's sequence. The network is
   `kits/avetcp` on the host's sockets: the AVE-TCP stack's units are left out, and the game's own network code calls
   the kit by AVE-TCP's names. No adapter is emulated and no packet is built.
2. **The rewrite passes.** pso-decomp's `uaddr` and `saddr` are 32-bit on the console and pointer-wide here. On a
   64-bit host the `host64` pass types every integer that holds an address as one of them and spells each cast through
   them. The `layout` pass names the field at each raw offset the code reads and the record at each allocation of its
   console size, and rewrites byte counts over host-sized objects by `sizeof`. The `convert` pass makes each
   float-to-integer conversion give what the console's did, where the host's is undefined. All three edit copies in
   the build directory and list their edits and the sites they leave in `build/sl_port/rewrite/`.
   [development.md](development.md#rewrite-passes) says how to turn them off.
3. **Overrides of kind `portability`.** Whatever is left, one function at a time. The game's swaps of little-endian
   data, `bswap_16` and `bswap_32`, are `sl_load_le16` and `sl_load_le32`, which do nothing on a little-endian host.
   The cipher's words, a GVM header's fields and CRI's ADX streams and ACX tables are read big-endian, as the
   console's CPU read them, since the importer copies those files as the disc has them. The textures stay the console's
   bytes, which `kits/ninja` reads. What the console kept at literal addresses, PRS's window and the matrix stack in
   the locked cache, is the port's own memory. pso-decomp lays the bytes of `NJS_COLOR` and `RgbaColor` in the CPU's
   order, so most colors the game writes byte by byte need no override.
4. **Data from the disc is converted at import.** A file the game relocates in place is laid out again at the host's
   sizes, each pointer pointer-wide and its records in the host's order. The files the kits read in the console's
   formats, textures, sounds and movies, are copied as they are.

## The importer

`preburst-import <source> <package> <cache>`, which `./preburst import` runs, writes the package the game reads its
files from, on sonarlib's `sonar::import`. Only it and the tests read the disc (`importer/import.cpp`):

1. **The disc.** An ISO or GCM image, or a directory with the disc's `sys/` and `files/`. Its header must say
   `GPOE8P`, disc 0, revision 2, and every file it converts must have the release's SHA-1, which `importer/disc.txt`
   lists. Anything else stops the import with the file's name, and nothing is written.
2. **The rules.** `importer/rules.cpp` is one ordered table; the first row whose pattern matches a file decides what
   the package holds of it: `convert` by a recipe, `copy` as it is, `later` for the step that converts it, or `leave`
   with its reason. A file no row matches stops the import. The same goes for each member of a GSL archive, by its
   archive's path and name.
3. **The package.** Each file at `files/<path>`, the disc's header at `sys/boot.bin`, and a record of the sizes and
   CRC-32s of the files the game's integrity check reads, so the check passes on converted files as it did on the
   disc.
4. **What it leaves out.** The package records each file it does not hold and why, so the game's file system can tell
   a file the port left out from one the disc never had. Opening a file left for a later step would stop the game with
   the file's name and the step, as a game that went on without it would crash somewhere else; no file waits for a
   later step now. `./preburst status` counts the release's files by what the package holds of each.

The converters lay each relocatable file out again at the host's sizes with sonarlib's schema walker and the game's own
structures in `importer/preburst.schema` and `importer/walk_roots.h`, then write it in the game's form, enciphered or
compressed again. The layers under them are the game's cipher (`importer/cipher.cpp`), PRS, the relocation tables
(`importer/relocs.cpp`) and the BML, GSL, RLC and AFS containers. By family:

- **Ninja and Ginja resources,** in BMLs, `.nj` and `.gj` files and AFS archives, chunk by chunk
  (`importer/ninja.cpp`), each chunk's body laid out by the walker and a new POF0 written after it. Motions are laid
  out packed or full as their readers sample them, and a shape motion's rows as the host's `NJS_MDATA2`.
- **Scenes,** `rel.scene` from the scene's root down to each Ginja model's arrays and draw records, its motions and
  textures; collision, radar maps, texture waves and camera banks by their own recipes.
- **Tables,** the items', the shops', the tekker's, the drop tables, the word select data and the chat sensors, each by
  a root walker over the game's own types. Tables the game reads in place big-endian are written in the host's order;
  those it swaps as it reads are copied.
- **Motions,** the players' and the town NPCs', laid out packed in the cell of 0x4000 bytes the game decodes them into.
- **Scripts and set rows,** copied: the quest VM reads scripts as bytes, and the game's readers step the console's set
  rows into the host's.

Where the host's layout is larger than a buffer the game reads it into, the converter checks the fit: `ItemPMT`, the
drop tables and the motion cells keep the console's sizes. The character arena's and the item loader's slots are
larger, by the shadowed headers.

**The models' compile.** The converters that lay out models report each unit the game's loader relocates whole, a
chunk's body or a `.rel` file, to the compile pass (`importer/models.cpp`). It compiles every tree and model from the
console's bytes on sonarlib's Ninja kit and writes them as the entry `preburst/models/<hash>`, the unit's xxh3 in 16
hexadecimal digits, the name the port's load opens (The models). The store's reader is shared by the importer and the
port (`importer/model_store.cpp`), so the entry the load opens is the one the import wrote. A unit held by several files
is one entry. A change of the store's or the kit's compile version compiles again, and a cached import gives the
entries without compiling. A compile that fails is printed in the import's summary and does not fail the import.

**The class table** (`importer/rules.cpp`) gives the class of each file's models, by ordered patterns: a scene's rooms
and the area objects are `WORLD`, its sky `SKY`, players, NPCs, enemies and bosses `CHARACTER`, effects `EFFECT`, and
the radar and lock-on cursors `HUD`. The items and a few rooms that mix kinds are `UNKNOWN`, for core to class draw by
draw. `preburst_import_rules` checks that every model file of the release has a row and every row classes one.

### The scenes' gaps

156 of the disc's 198 scenes hold bytes their root does not reach: 21,014,616 bytes in 1,266 runs. The walker lays a
file out from its root and types each object it reaches, since a pointer is 8 bytes on the host, so bytes it does not
reach have no layout. By each file's relocation table, every one of those bytes was classed: no reached object points
into a run, and nearly all of them are whole trees of Ginja models and motions that only other bytes inside the runs
point at, most likely left in the file by an exporter. The game reads a scene only from its root, so it never reads
them.

`rel.scene` walks a scene with `sl_schema_walk_gaps`: the bytes between two reached objects that are not padding
become a gap, kept at its place and size in the host's file as bytes of 0xDD with no relocated word, and listed in a
table after the relocations. A file without gaps is byte for byte what it was. In the sanitized build the relocator's
override poisons each gap, so a read of one is a report that names the reader. In any build a pointer read from a gap
is 0xDDDDDDDDDDDDDDDD, no canonical address on x86-64, so a read through it faults at once. `preburst_scene_files`
checks every scene's gaps and the totals above, so a schema change that cut a pointer off fails there.

## Files

| Path | What it is |
|---|---|
| `preburst` | The commands, a Python script for Linux, macOS and Windows ([development.md](development.md#hosts)). |
| `preburst.cmd` | `.\preburst` on Windows: runs `preburst` with Python. |
| `port.toml` | The manifest: the decompilation's config, include roots, stand-ins for the host's headers, the units replaced or left out, the rewrite passes' settings and the gate. |
| `port.lock` | The pin: the decompilation's commit and each edit's base. Written by `./preburst`, never by hand. |
| `decomp/` | The decompilation, a submodule. |
| `include/`, `override/`, `seam/` | The edits, as above. |
| `adapter/` | `preburst_port.c`, the program's `main` (The adapter). |
| `importer/` | `preburst-import`: the rules and the class table, the release's files and SHA-1s, the converters and the layers under them, the models' compile pass and store, and `preburst.schema`. |
| `cmake/` | `version.cmake`, which writes the checkout's commit into a header at each build. |
| `tests/` | The tests: the game's units, math, SDK calls, MusyX and network on the kits; the declarations, puns and rewrite census; the importer and every converted file against the disc's bytes; the seams on the null sink; runs from the boot to the title, the menus, Pioneer 2, Forest 1, every episode's floors and the replays; and pictures on lavapipe at 4:3, 16:9 and 21:9. Each test's entry in `CMakeLists.txt` says what it checks. |

## Steps

The port is built in steps, each specified before it starts. Each step's generic work lands in sonarlib and its
game-specific work here.

| Step | Work |
|---|---|
| 1 to 8 (done) | The repository, the host's headers, the console's math, the Dolphin SDK on `kits/dolphin_sdk`, C for the game's assembly, the `host64` and `layout` passes, CodeWarrior's runtime. Every unit compiles and the whole game links. |
| 9 to 12 (done) | The middleware's kits: MusyX, weighted skinning in core, Ninja's and Ginja's models and textures, and AVE-TCP on core's network. |
| 13 (done) | The importer, which writes `preburst.pkg` from the player's disc. |
| 14 (done) | The boot: the game's `main` from the package, through its logos and title, with sound and the pad. |
| 15 (done) | The title's draws on `kits/ninja`. |
| 16 (done) | The rest of the disc: every file the game reads converted or copied, the online lobby's scenes last. |
| 17 | The draws: every unit that calls GX moved to a seam on the kits, with nothing translated or interpreted, and the stubs deleted with the last call; with the measures Animal Crossing's port has. |
| 18 | Input and saves: the ASCII keyboard, the memory card on `kits/card`, a Dolphin card's saves imported and exported as GCI files. |
| 19 | Movies: a reader of Sofdec's SFD files in sonarlib, answering the game's hooks into `movie.rel`. |
| 20 (done) | Fusion: the fused multiply-adds of the units CodeWarrior built with `-fp_contract on`, written as such by the decompilation and rounded once by `sonar/legacy/compiler.h`; every other multiply and add rounds twice, as on the console. |
| 21 | Against the original, then sonarlib's features: goldens and replays compared with Dolphin, then every feature Animal Crossing's port has brought to parity here, each with its off switch and measured. |
