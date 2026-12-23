// SPDX-License-Identifier: GPL-3.0-or-later
// preburst_port --package <file> --headless (--ticks <n> | --replay <recording> [--ticks <n>])
//          [--input-script <script>] [--start-floor <episode>:<floor> [--rooms | --fights]]
//          [--record <recording>] [--goldens <scenes> <dir> [--display <width>x<height> [--set <key>=<value>]...]]
//          [--measure [--measure-from <tick>] [--present-hz <n>] [--pipeline-list <file>] [--render-scale <n>]
//           [--fps]]
//          [--check-texels] [--check-models] [--models-report] [--state-hashes <file>] [--state-trace <file>]
//          [--watchdog <seconds>] [--network [--set <key>=<value>]...]
// preburst_port --package <file> [--record <recording> [--input-script <script>] | --replay <recording>]
//          [--ticks <n>] [--virtual] [--size <width>x<height>] [--user-dir <dir>] [--set <key>=<value>]... [--fps]
//          [--check-texels] [--check-models] [--models-report] [--state-hashes <file>] [--state-trace <file>]
//
// Phantasy Star Online Episode I & II Plus on sonarlib: the program's main, and the only file of it that is not the
// game's, a seam's or an override's (docs/architecture.md, The adapter). It starts sonarlib in the order Animal
// Crossing's port does, mounts the package `./preburst import` wrote as game:, sets up the kits the game's SDK, MusyX
// and AVE-TCP calls run on, and creates the game thread "main", which starts the runtime and runs the game's main
// (seam/boot.cpp), which never returns.
//
// - The player's window, the default: on the GPU sink, in real time, with the game's pads on the keyboard and gamepads,
//   its sound on the audio device and its network on the host's (kits/avetcp). The main thread presents until the
//   window is closed, or until --ticks's limit when it is given. It mounts the player's user directories, or every one
//   under --user-dir's directory, keeps the settings in config:settings.toml with each --set over them for the run, and
//   shows sonarlib's overlay on F1. A setting the player changes is in the file once it has held for
//   PREBURST_SETTINGS_SETTLE_NS, written on sonarlib's own thread so that no frame waits for the disk
//   (sl_settings_autosave), and at once when the run ends in any way but a crash or a kill: its window closed, the
//   game's end, or the disc booting again. A run that changes none leaves the file as it is. The window opens where the
//   player left it, at its size, place, maximized state, display and mode (sonarlib's SL_WINDOW_REMEMBER, kept in the
//   file's sonar.window table). Its log is also a file, user:logs/log-<time>-<process>.log, the last five runs' kept,
//   and a crash report is written beside it (sonarlib's docs/logging.md). --virtual makes the window virtual
//   (SL_WINDOW_VIRTUAL): it opens nothing on the desktop, and presents as a shown one, for the tests. --size opens the
//   window at that size in pixels instead of 1280x960, as a measure at a player's size wants. Either leaves the
//   remembered window as it is.
// - --record: writes what the game takes of the pads and of the settings into the file, behind the cards' saves and
//   the calendar as the run found them (sonarlib's sl_input_record_start), so that a run that fails can be run again
//   (--replay). The run is deterministic, in a window too: there the game's time is virtual, paced by the host's clock
//   (sonarlib's runtime.h, a paced run), and the game finds no broadband adapter, as no recording holds what a server
//   sends. Each tick's bytes are in the file as the tick begins, so a run that crashes, hangs or is killed leaves a
//   recording that replays up to the tick it stopped in. A window that is closed, and --ticks's limit, end the
//   recording first, at the next tick. --input-script, with --record in a window, loads a device script once the
//   window's settings are registered, so its set steps may name every setting the overlay shows and its size steps
//   resize the window, for the tests.
// - --replay: runs a recording again, headless or in a window. Os starts at the recorded calendar, the cards are a
//   store in memory with the recorded saves, never the player's, the start floor is the recorded run's, and the game
//   takes the recorded pads and settings (sl_input_replay_start). The run ends where the recording does, or at
//   --ticks's limit when that comes first. A recording another package made is refused. A replay that comes to the
//   end of a recording cut short begins its lines with "preburst_replay: cut short after <T> ticks: the recorded run
//   stopped there and this one did not". A replay is of the game's own run: a failure of the window's presents, of the
//   GPU sink or of online play is not in a recording.
// - --headless: deterministic, on the null sinks, each frame hashed, with no network (but --network's) and no user
//   directory, so its log and a crash report go to stderr only. It needs --ticks, or --replay: the run ends at the
//   retrace where the runtime has begun the limit's ticks. No device connects, unless --input-script loads a device
//   script (sonar/dev/input_script.h), whose devices reach the game's pads through input's GameCube profile at the
//   retraces it gives, as a player's would.
// - --network, headless: the same run, but with the broadband adapter on the host's network (kits/avetcp, its network
//   live though the run's time is virtual, SL_NET_INIT_LIVE) and paced by the host's clock, so a server's answers
//   come in time; for the test against a local server (tests/online_test.py). Each --set overrides a setting for the
//   run, port.online.server the server's (seam/online.cpp); no settings file is read, and with no user directory a
//   license made for a server is kept in memory for the run only. Not with --replay, --record, --goldens or --measure:
//   what a server sends is in no recording. The run's lines add "preburst_online: connects <c> refused <r> connected
//   <n> made <m> given <g> result <x> lobby <l> <lobby> block <b>": the game's connects given a server and those given
//   none, those the server answered, the licenses made and given, the last connect's result (0 connected, 1 no answer,
//   2 not found, -1 none), and 1 with the lobby's and block's numbers once the game is in a lobby, else 0.
// - --goldens, headless: the same run, but on the GPU sink with no window, writing the frames the scenes file names
//   into the directory (sonar/dev/goldens.h). Each frame's keys are `phase`, the main loop's phase it was drawn in,
//   and `frame`, its number from 1 (seam/frame.c). The main thread serves the captures until every scene is written,
//   prints "preburst_port: goldens scenes <S>", the scenes written, and the run ends, exit 0. When the limit comes
//   first, the captures stop, the log names the scenes left, and the run ends, exit 1.
// - --display, with --goldens: the goldens' display, of that size in pixels, a virtual window the goldens make and
//   bind to the video settings (sl_goldens_display), so the frames are those a player's window of that shape shows,
//   with the columns a wider display adds. Each --set overrides a setting for the run; no settings file is read.
// - --measure, headless, with --ticks: the same run, but on the GPU sink with no window, timing each frame the game
//   submits from --measure-from's tick on, else from the first (sonar/dev/measure.h). The game's thread hands each such
//   frame over after its submit (seam/frame.c) and waits while the main thread presents it: once at alpha 1, or with
//   --present-hz at each of the display's times at that rate in the frame's tick, at the clock's alpha. The run draws
//   with the specialized shaders, as a player's window does, each made before the frame that first needs it is
//   presented. The first such frame prints "preburst_measure: start tick <t>" on stderr, for a tool that times the
//   measured part by the host's clock (tests/measure.py). --pipeline-list keeps the GPU sink's pipeline list in that
//   host file (sonar/render.h, sl_render_desc's pipeline_cache): read at the start, whose pipelines are made before the
//   game's thread starts, and written during the run and at its end, so a run started from the list the same run wrote
//   makes no pipeline at a submit; without it the run keeps no list. --render-scale draws at that render scale, 1 to
//   16, else at 1x. At the limit, at the retrace on the game's thread, where no present runs, the measured run stops
//   and its two lines come first: "preburst_measure: frames <F> ticks <T> game <median> <max> <total> prepare ...
//   present ... gpu ... draws <D> calls <C> pipelines <P> buffers <B> textures <X> storage <S> pushes <U>", the frames
//   timed, the ticks from the first's to the last's, each time's median, maximum and total in nanoseconds, then what
//   the render module counted at the presents, which are all the measured ones (sl_render_stats); and
//   "preburst_presents: <hz> count <n> held <h> late <l> dropped <d> backward <b> pairs <p> unexplained <u>", the
//   display's rate, 0 without one, the presents, those held at alpha 1, the display times late, the frames dropped, the
//   presents going backward, the frames with one before to blend from and the snaps only the library's checks found,
//   then "<cause> <n>" for each snap cause in sl_snap_cause's order, at each such frame's first present
//   (sl_measure_stats). The run's lines below follow, then "preburst_pipelines: made <m> warmed <w> specialized <s>
//   specialized-warmed <x> lists <l> draws-specialized <d> draws-unspecialized <u>": the GPU sink's general pipelines
//   made and those made from the list at the start, its specialized ones made and those the list named, the lists
//   written, and the draws drawn by specialized pipelines and by the general shader while specialized shaders were on;
//   with --render-scale, "preburst_resolution: draw-scale <s> changes <c> timed <t> over <o> target-ns <n> gpu-ns <g>"
//   (sl_render_stats). The items' and the card's lines end it, as headless.
// - --fps, in a window or with --measure: a line "fps <n> tick <t>" on stderr once a second of the host's clock, the
//   frames a second since the line before and the ticks the runtime has begun: a window counts its presents, a
//   measured run the frames handed to it. sonarlib's tools/gpu_timestamps reads them (docs/development.md, Measures).
// - --check-texels, in any run: each texture the game draws has its texels hashed again at each bind, and a bind whose
//   texels changed without the seam hearing of it counts as stale (preburst_seam.h, preburst_texture_check).
// - --check-models, in any run: each draw of a bound tree hashes the bytes of its models, and a change since a model's
//   last draw that no seam reported counts as unreported (preburst_seam.h, preburst_model_check). After the lines
//   below, a "preburst_model_check:" line and one for each of the first models with an unreported change
//   (preburst_model_check_print); with any unreported change, the run ends with exit 1.
// - --models-report, in any run: after the lines below, the compiled models' counts, "preburst_models:" lines, with
//   the files each relocator missed and the models drawn unbound (preburst_seam.h, preburst_models_print), then the
//   chunk draws' counts, "preburst_chunk:" lines (preburst_chunk_print).
// - --state-hashes, in any run: at each tick boundary a line "<tick> <hash>" into the file, the tick and the state hash
//   (sonar/dev/state.h) of every live block of the game's pools, its objects, items and particles, with the host's
//   pointers left out (seam/distance.cpp, hash_pools), and of rand's state (preburst_seam.h, The draw distance), so
//   that two runs of the same presses, a deterministic run's script or recording, can be compared tick by tick, as a
//   run with sonar.video.draw_distance on and one without are (the draws a run makes, which differ, are in no pool).
//   Runs with the host's address randomization compare: the game's own uses of an address read the console's, main
//   memory being placed at them (sonarlib's dolphin_os kit) on a 64-bit host (tests/state_hashes_test.cmake).
// - --state-trace, in any run: the game's state the console comparison reads (preburst_seam.h,
//   preburst_state_trace_line), a header line, then a line for each game tick, of its last tick boundary, written as
//   the tick moves on: sonarlib's sl-capture trace plays its pad into Dolphin and reads the same columns there
//   (tests/console_state.watch), and its compare-trace compares the two (docs/architecture.md, The console's state).
// - --start-floor, for the tests: once the menus have opened Pioneer 2 of episode 1 or 2, the game is asked
//   for floor 0 to 17 of that episode as its quests' go_floor opcode asks, and loads it as its teleporter does
//   (preburst_seam.h, The floors). Without it nothing is asked.
// - --rooms, with --start-floor, for a run under the sanitizer: once that floor has settled, the player is put at each
//   of its object rows, rooms and enemy rows in turn, as a quest's p_setpos opcode puts it, and the waves no event of
//   the floor made are made as a quest's unhide opcodes make them (preburst_seam.h, preburst_floor_rooms). The run ends
//   when the pass does, or at --ticks's limit when that comes first. Such a run is not recorded and has no goldens.
// - --fights, with --start-floor, for a run whose input script fights: once that floor has settled, the player is put
//   at each room and wave of its enemy rows in turn, the same way, and stays until each of its rows is gone for good or
//   a limit, kept on its feet as a quest's restore_hp opcode keeps it, and put at the group's nearest enemy when it
//   comes no nearer to it (preburst_seam.h, preburst_floor_fights). The run ends as with --rooms, and is likewise not
//   recorded and has no goldens. --fights-level <level> (1 to 200) sets the player to that level first, as a battle's
//   char_level rule sets it, so the character can clear the floor's groups, and --fights-limit <updates> is the
//   updates the pass stays at a group at most (5400 unless given, 3 minutes), so a boss can be fought down.
//   --fights-exit has the pass then go on as a party leaves a boss's arena: it puts the player at the floor's area warp
//   once one lives, the script's A confirms the warp's own window, and the pass ends on the floor the game sends the
//   player to, or as the game leaves the offline game for an ending (preburst_seam.h, preburst_floor_fights_exit).
// - --watchdog, headless without --goldens, for the soak (tests/soak.py): when the runtime begins no tick for that many
//   seconds of the host's time, the game is hung: a line "preburst_watchdog: no tick in <s> s after tick <T>", and the
//   run ends by SIGABRT on the game thread "main", so the crash report names the code that thread runs, with its phase
//   and floor. On a host without POSIX threads the run ends after the line, exit 3.
//
// A headless run and a window's end by printing one line on stdout, "preburst: ticks <T> frames <F> audio <A> loud <L>
// draws <D> text <G> dropped <X> refused <R> untextured <U> stale <S> unbound <B> phases <P> hash <H>": the ticks the
// runtime began, the frames the game submitted, the audio frames mixed and those of them with a sample at or above
// 1/256 of full scale (sonar/dev/audio.h), the screen's draws the Ninja kit took and those of them that were a font's
// glyphs, those dropped for want of a frame, a primitive or memory, the runs core refused, the textured draws drawn
// untextured as their texels made no texture, and the stale binds --check-texels found (preburst_seam.h,
// preburst_screen_counts), the draws of a model no load bound a compiled model to (preburst_seam.h, The models), the
// phases of main_phase_table the game's main loop entered, in order ("-" for none, and "+<n>" for those past the
// PREBURST_PHASES_KEPT it keeps), and the last frame's hash as 16 hex digits, 0 in a window. A line follows it,
// "preburst_view: scenes <S> after_screen <A> tiles <T> refused <R> cuts <C> undrawn <U> shadow_passes <P>
// shadow_copies <Y> captures <K> capture_copies <Q>": the scene's views the frames took, those of them opened after a
// screen draw in their frame, a split screen's tiles, the views core refused, the frames begun in a new phase, the 3D
// chunk strips left undrawn, the game's shadow passes and their copies to the shadow map core took, and the game's
// captures of the scene and their copies core took (preburst_seam.h, The scene's view). Then
// "preburst_screen: left <L> right <R> edges <E> over <O> in_scene <I> backdrops <K>": of the screen's draws the kit
// took, those anchored against the display's left edge and its right, those whose content reaches the frame's edges,
// those drawn over the scene, those at a point of the scene and the backdrops' (preburst_seam.h, preburst_draw_anchor,
// preburst_draw_kind and preburst_draw_scene_point), which a run with --goldens prints too, after its goldens line.
// Then "preburst_lights: inits <I> loads <L> changed <C> held <H> between <B> values <V> fogs <F> fog_set <S> ranges
// <R> colors <K> draws <D> lights <N> refused <X>": the inits of the game's light objects, the loads into the light
// slots and those of them that changed their slot, the frames' slots drawn with one light, those drawn with more and
// the lights those were drawn with (preburst_seam.h, preburst_lights_counts), the scene's fogs set, those that changed
// the fog, the range adjustments set (preburst_fog_counts), and the channels' color writes; then the draws on the kits
// that took the lights, the frames' lights they made and those refused. Then "preburst_strip: particle <P> trail <T>
// line <L> fan <F> tev <V> dropped <X> refused <R> untextured <U>": the game's 3D strips drawn as frame meshes, by
// family, those of them drawn through TEV past one stage, those dropped, those core refused and those drawn untextured
// (preburst_seam.h, The game's 3D strips). Then "preburst_player: <x> <y> <z>", where the game's player in slot 0
// stands, to two decimals, or "preburst_player: -" with none (preburst_seam.h, The players). Then "preburst_floor:
// <episode>:<floor> area <a> asked <t> arrived <t> tick <t>": the episode the menus chose and the floor the game stands
// on, its area, and the game's updates since boot at --start-floor's ask, at the first update on its floor loaded, "-"
// for none, and at the end (preburst_seam.h, The floors). Then "preburst_render: presents <P> draws <D> calls <C>
// specialized <S> general <G>": the render module's presents that handed a frame to the sink, its draws, its draw
// commands, and the draws drawn by shaders made for their material and by the general shader (sl_render_stats in
// sonar/render/present.h), all 0 on the null sinks. While a texture pack is in use (sonar.video.texture_packs),
// "preburst_packs: files <f> found <n> replaced <r> refused <x>": the files the packs hold, the game's textures a pack
// holds, those drawn from it, and the files refused, each logged with why. With
// --rooms, "preburst_rooms: <state> rooms <r>/<n> missed <id> stops <s> objects <m>/<n> enemies <m>/<n> groups <g>
// unhidden <o>+<e> events <b>/<n>" follows: the pass's state, waiting, running, done, or left when the game took the
// player off the floor; the scene's rooms the game found the player in of all of them, and the lowest room's id it did
// not, or "-"; the stays; the floor's object rows and enemy rows seen with an object of all of them; the room-and-wave
// groups the pass had the game make, with the objects and enemies made for them; and the floor's events begun of all of
// them (preburst_seam.h, preburst_rooms_state). With --fights, "preburst_fights: <state> groups <g>/<n> enemies
// <d>/<m>/<n> stops <s> cleared <c> timed-out <t> unhidden <u> restored <r> reached <e> revived <v>": the pass's state;
// the group it is at, counted from 0, of all of them; the enemy rows gone for good, made and of all of them; the stays;
// the groups left with every row gone and at the limit; the rows it made; the times it restored the player, put it at
// an enemy and revived it (preburst_seam.h, preburst_fights_state); with --fights-exit, "preburst_fights_exit: warp
// <type>/<n> to <floor> after <u> landed <floor> phase <p>" follows: the set row type of the area warp the pass took of
// the floor's n live ones, its destination floor, the updates from the pass's leaving the last group to the first an
// area warp lived (0 or less: it lived by then), the floor the player landed on, -1 for none, and the main phase the
// game went to instead (an ending's), -1 for none; or "preburst_fights_exit: no warp" when none lived. A recorded run
// that ends and a replay then print "preburst_saves: <n> hash <H>": the saves in the cards' store, and sl_hash_xxh3
// over each one's name, with its terminating zero, and its bytes as sl_save_export gives them, in sl_save_list's order,
// each seeded with the hash before; those two runs' lines are taken at the same retrace, the one after the recording's
// last tick, so a replay's are its record run's. A headless run without --goldens then prints the floor and what the
// player has, its HP, TP, level, experience, meseta and items, as "preburst_items: ..." (report_items), and the card in
// slot A, which is in memory headless, as "preburst_card: <name> <bytes> <time> <hash>...": each of its files in
// directory order, by its name, its bytes, the time of its last change as the card keeps it (seconds since 2000), and
// an FNV-1a hash of its bytes as 16 hex digits; "preburst_card: -" for an empty card, and "preburst_card: busy" when a
// call of the game's on the slot is still pending. The process exits 0, or 1 when a submitted frame had a problem, the
// card could not be read, a recording could not be written or a call failed, or 2 on a usage error.
//
// The log's first line names the port's version, the checkout's commit with "+" for changes not committed
// (cmake/version.cmake), and the importer's, "preburst <version>". A crash report (sonarlib's docs/logging.md) names
// both, the functions on the crashed thread's stack, the log's last lines and the settings, and ends with the port's
// own lines under "port:": "run: <headless or window>, ticks <T>", "recording: <file>" or "replay: <file>" in such a
// run, "phase: <P>", the main loop's phase entered last, and "floor: <episode>:<floor> area <a> asked <t> arrived <t>
// tick <t>", as the run's "preburst_floor:" line with -1 for "-" (crash_lines). The game stops this way, by an abort,
// when it opens a file of the disc the package leaves out for a later step: the line before the report names the file
// and the step (README.md, Importing the disc).

// The watchdog (--watchdog) stops a hung game thread by pthread_kill, which is POSIX: a strict C11 build hides it.
#if (defined(__unix__) || defined(__APPLE__)) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "preburst_seam.h"
#include "preburst_version.h"

#include <sonar/audio.h>
#include <sonar/dev/audio.h>
#include <sonar/dev/goldens.h>
#include <sonar/dev/input_script.h>
#include <sonar/dev/measure.h>
#include <sonar/dev/state.h>
#include <sonar/fs.h>
#include <sonar/hash.h>
#include <sonar/input.h>
#include <sonar/kit/avetcp/avetcp.h>
#include <sonar/kit/card/card.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/kit/newsyx/newsyx.h>
#include <sonar/mods.h>
#include <sonar/net.h>
#include <sonar/os.h>
#include <sonar/render.h>
#include <sonar/runtime.h>
#include <sonar/save.h>
#include <sonar/settings.h>
#include <sonar/sonar.h>
#include <sonar/time.h>
#include <sonar/ui.h>
#include <sonar/window.h>

#if !defined(__DREAMCAST__)
#include "preburst_desktop.h"
#endif

#include <errno.h>
#include <inttypes.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__DREAMCAST__)
#pragma push_macro("sqrtf")
#undef sqrtf
#include <kos.h>
#pragma pop_macro("sqrtf")
KOS_INIT_FLAGS(INIT_DEFAULT);
#endif

#if defined(__unix__) || defined(__APPLE__)
#include <pthread.h>
#include <signal.h>
#define PREBURST_WATCHDOG_SIGNAL 1
#endif

// The sanitize build's functions reached (CMakePresets.json's asan: -fsanitize-coverage=func), which its runtime writes
// at exit when ASAN_OPTIONS has coverage=1 (tests/soak.py): the port ends by _Exit, so end_run writes them first.
#if defined(__has_feature)
#if __has_feature(address_sanitizer) && __has_include(<sanitizer/coverage_interface.h>)
#include <sanitizer/coverage_interface.h>
#define PREBURST_COVERAGE_DUMP 1
#endif
#endif

// The disc's game ID: the game's code, P O E, and Sega's maker code, 8P. Sonarlib's texture packs are in a folder of
// that name (sonarlib's docs/rendering.md, Texture replacement).
#define PREBURST_GAME_ID "GPOE8P"
// The importer that writes the package (importer/), by its ID and version: the mount refuses a package another version
// wrote.
#define PREBURST_IMPORTER_ID "preburst"
#define PREBURST_IMPORTER_VERSION 2u
// The console's main memory for the game: the SDK kit's largest on desktop, as the game's structures take more room
// at 64-bit host sizes than at the console's; budgeted for Dreamcast's 16 MB total main RAM.
#if defined(__DREAMCAST__)
#define PREBURST_MAIN_MEMORY (3u * 1024u * 1024u)
#define PREBURST_ARAM_MEMORY (512u * 1024u)
#else
#define PREBURST_MAIN_MEMORY (64u * 1024u * 1024u)
#define PREBURST_ARAM_MEMORY 0u
#endif
// The audio interface's frames, as NewSyX runs them (sonar/kit/newsyx/newsyx.h): 160 samples at the console's
// 32,029 Hz (5 ms). Desktop budgets 64 core voices; Dreamcast budgets 32.
#define PREBURST_AUDIO_RATE 32029u
#define PREBURST_AUDIO_FRAME 160u
#if defined(__DREAMCAST__)
#define PREBURST_AUDIO_VOICES 32u
#else
#define PREBURST_AUDIO_VOICES 64u
#endif
// EXI channel 0, device 2's type, which the game reads for the broadband adapter: the adapter's, which kits/avetcp
// stands in for, or the type a game takes for no adapter.
#define PREBURST_EXI_BROADBAND 0x04020200u
#define PREBURST_EXI_NONE 0xFFFFFFFFu
// A recording's port data: this version, then the start floor's episode, 0 for none, and its floor.
#define PREBURST_RECORD_DATA_VERSION 1u
// How long a closed window waits for the game's side to end its recording, in nanoseconds.
#define PREBURST_CLOSE_WAIT_NS 2000000000u
// How long a setting's change holds before sonarlib's autosave writes the settings file, in nanoseconds: a slider's
// drag or the window's resize is one write when it stops, and a crash loses no change older than this.
#define PREBURST_SETTINGS_SETTLE_NS 250000000u

static int headless;             // --headless
static int network;              // --network: the broadband adapter on the host's network, headless
static int ticks_given;          // --ticks
static uint64_t tick_limit;      // and its limit
static const char* input_script; // --input-script
static const char* goldens;      // --goldens's scenes file
static const char* goldens_dir;  // and its directory
static int display_given;        // --display: the goldens' display
static uint32_t display_width;   // and its size in pixels
static uint32_t display_height;
static int measure;                // --measure
static uint64_t measure_from;      // --measure-from: the tick the measured frames begin at; 0, the first
static uint32_t present_hz;        // --present-hz: the measured run's display rate; 0, each frame presented once
static const char* pipeline_list;  // --pipeline-list: the measured run's pipeline list, a host file
static uint64_t render_scale;      // --render-scale: the measured run's render scale; 0, 1x
static sl_gpu_backend gpu_backend; // --backend: auto, sdlgpu, gl or gl1
static int gpu_backend_given;
static uint64_t measured;        // the frames handed to the measured run
static uint64_t measured_first;  // the tick of the first
static uint64_t measured_last;   // and of the latest
static int fps_given;            // --fps
static int check_texels;         // --check-texels
static int check_models;         // --check-models
static int models_report;        // --models-report
static const char* state_hashes; // --state-hashes
static FILE* state_hashes_file;  // and its file
static const char* state_trace;  // --state-trace
static FILE* state_trace_file;   // and its file
#if defined(__DREAMCAST__)
static char state_trace_held[64];
#else
static char state_trace_held[8192]; // the latest boundary's line, written once the game's tick moves on
#endif
static int32_t state_trace_tick;  // and its tick
static int state_trace_holding;   // a line is held
static int start_episode;         // --start-floor's episode, 1 or 2, or 0 for none
static int start_floor;           // and its floor, 0 to 17
static int rooms_pass;            // --rooms
static int fights_pass;           // --fights
static uint32_t watchdog_seconds; // --watchdog's, or 0
static int fights_level;          // --fights-level, else 0
static int fights_limit;          // --fights-limit, else 0
static int fights_exit;           // --fights-exit
static int virtual_window;        // --virtual
static int size_given;            // --size
static uint32_t window_width;     // and the window's size in pixels
static uint32_t window_height;
static const char* user_dir;    // --user-dir
static const char* import_disc; // --import-disc
static int portable_mode;       // <exe_dir>/preburst.portable is present
static char portable_user_dir[4096];
static char resolved_package[4096];
static const char** assignments; // each --set's key=value, in order
static int assignment_count;     // and how many
static char settings_path[4096]; // the settings file's host path
static char user_path[4096];     // and user:'s
static int settings_broken;      // the file did not load, so it is never saved
static int deterministic;        // the run is on virtual time: headless, recorded or a replay
static const char* record_path;  // --record
static FILE* record_file;        // its file while it is written, unbuffered
static int record_stopping;      // the game's side asked the recording to end
static uint8_t record_data[3];   // the recording's port data (PREBURST_RECORD_DATA_VERSION)
static const char* replay_path;  // --replay
static uint8_t* replay_bytes;    // its recording, whole, kept for the run
static size_t replay_size;
static sl_input_replay_info replay_info = {SL_SIZE(sl_input_replay_info)}; // and what it says of its start
static sl_save_store card_store;                                           // the cards' store (start_cards)
static atomic_int close_asked;                                             // a deterministic run's window was closed
static atomic_int run_ended; // the game's side printed the run's lines in a window, with this exit code
static atomic_int run_code;
#ifdef PREBURST_WATCHDOG_SIGNAL
static pthread_t game_thread;        // the game thread "main", for --watchdog's signal
static atomic_int game_thread_known; // once game_main has set it
#endif

static int usage_error(void) {
    fputs("usage: preburst_port --package <file> [--headless (--ticks <n> | --replay <recording> [--ticks <n>])\n"
          "                                  [--input-script <script>]\n"
          "                                  [--start-floor <episode>:<floor> [--rooms | --fights\n"
          "                                     [--fights-level <level>] [--fights-limit <updates>]\n"
          "                                     [--fights-exit]]]\n"
          "                                  [--record <recording>] [--watchdog <seconds>]\n"
          "                                  [--network [--set <key>=<value>]...]\n"
          "                                  [--goldens <scenes> <dir>\n"
          "                                   [--display <width>x<height> [--set <key>=<value>]...]]\n"
          "                                  [--measure [--measure-from <tick>] [--present-hz <n>]\n"
          "                                   [--pipeline-list <file>] [--render-scale <n>] [--fps]]\n"
          "                                 | [--record <recording> [--input-script <script>]\n"
          "                                    | --replay <recording>] [--ticks <n>]\n"
          "                                   [--virtual] [--size <width>x<height>] [--user-dir <dir>]\n"
          "                                   [--set <key>=<value>]... [--fps]]\n"
          "                                [--backend auto|sdlgpu|gl|gl1]\n"
          "                                [--check-texels] [--check-models] [--models-report]\n"
          "                                [--state-hashes <file>] [--state-trace <file>]\n",
          stderr);
    return 2;
}

// The state listener at each tick boundary: --state-hashes's line, the tick and its state hash; --state-trace's, the
// game's state, the line of the boundary before written when the game's tick has moved on since, so a tick's line is
// its last boundary's, as the console's last field of the tick is.
static void write_state(void* user, uint64_t tick, uint64_t hash) {
    (void)user;
    if (state_hashes_file != NULL) {
        fprintf(state_hashes_file, "%" PRIu64 " %016" PRIx64 "\n", tick, hash);
        fflush(state_hashes_file);
    }
    if (state_trace_file != NULL) {
        char line[sizeof state_trace_held];
        const int32_t game_tick = preburst_state_trace_line(line, sizeof line, 0);
        if (state_trace_holding && game_tick != state_trace_tick) {
            fputs(state_trace_held, state_trace_file);
            fflush(state_trace_file);
        }
        memcpy(state_trace_held, line, sizeof line);
        state_trace_tick = game_tick;
        state_trace_holding = 1;
    }
}

// --state-trace's entry: nothing, so that the boundaries call the listener without hashing the pools.
static void hash_nothing(void* user, sl_state_hasher* hasher) {
    (void)user;
    (void)hasher;
}

static int failed(const char* call, sl_result result) {
    fprintf(stderr, "preburst_port: %s: %s\n", call, sl_result_string(result));
    return 1;
}

// Ends the process with `code` at once: what stdout, stderr and a window's log file still hold is written first.
static _Noreturn void exit_run(int code) {
    fflush(stdout);
    fflush(stderr);
    sl_log_flush();
#ifdef PREBURST_COVERAGE_DUMP
    __sanitizer_cov_dump();
#endif
    _Exit(code);
}

// Ends the process with `code`, as every run does once the game's thread runs, since that thread never returns: a
// setting the player changed that still settles, and the renderer's pipeline list and cache, which sl_shutdown and
// sl_render_shutdown would write, are written first.
static _Noreturn void end_run(int code) {
    (void)sl_settings_autosave_flush();
    (void)sl_render_save_pipelines();
    exit_run(code);
}

// --fps's line on stderr, "fps <n> tick <t>", once a second of the host's monotonic clock: the frames counted since the
// line before over the time since it, and the ticks the runtime has begun. A window's loop gives its presents, and a
// measured run, on the game's thread, the frames handed to it; a run has one or the other.
static void fps_line(uint64_t frames) {
    static int started;
    static uint64_t at_ns;
    static uint64_t at_frames;
    const uint64_t now = sl_time_now_ns();
    if (!started) {
        started = 1;
        at_ns = now;
        at_frames = frames;
    } else if (now - at_ns >= 1000000000u) {
        fprintf(stderr, "fps %.1f tick %" PRIu64 "\n", (double)(frames - at_frames) * 1e9 / (double)(now - at_ns),
                sl_tick_count());
        at_ns = now;
        at_frames = frames;
    }
}

// --measure's hand-over, after each frame's submit on the game's thread (preburst_frame_on_submit): from
// --measure-from's tick on, the frame is handed to the measured run, which returns once the main thread has presented
// it.
static void measure_frame(void) {
    const uint64_t tick = sl_tick_count();
    sl_result result;
    if (tick < measure_from)
        return;
    if (measured++ == 0) {
        measured_first = tick;
        fprintf(stderr, "preburst_measure: start tick %" PRIu64 "\n", tick);
    }
    measured_last = tick;
    result = sl_measure_frame();
    if (result != SL_OK)
        exit_run(failed("sl_measure_frame", result));
    if (fps_given)
        fps_line(measured);
}

// The measure line (the file's head, --measure), at the run's end on the game's thread after sl_measure_stop.
static void measure_report(void) {
    static const char* const names[4] = {"game", "prepare", "present", "gpu"};
    sl_measure_stats stats;
    sl_render_stats render = {SL_SIZE(sl_render_stats)};
    memset(&stats, 0, sizeof stats);
    (void)sl_measure_get_stats(&stats);
    (void)sl_render_get_stats(&render);
    const sl_measure_time* times[4] = {&stats.game, &stats.prepare, &stats.present, &stats.gpu};
    printf("preburst_measure: frames %" PRIu64 " ticks %" PRIu64, stats.frames, measured_last - measured_first);
    for (int i = 0; i < 4; i++)
        printf(" %s %" PRIu64 " %" PRIu64 " %" PRIu64, names[i], times[i]->median_ns, times[i]->max_ns,
               times[i]->total_ns);
    printf(" draws %" PRIu64 " calls %" PRIu64 " pipelines %" PRIu64 " buffers %" PRIu64 " textures %" PRIu64
           " storage %" PRIu64 " pushes %" PRIu64 "\n",
           render.draws, render.draw_calls, render.pipeline_binds, render.buffer_binds, render.texture_binds,
           render.storage_binds, render.uniform_pushes);
}

// The presents line (the file's head, --measure), after the measure line.
static void presents_report(void) {
    static const char* const causes[SL_SNAP_CAUSE_COUNT] = {"none",     "unmatched", "explicit",  "forget",
                                                            "cut",      "all",       "duplicate", "rotation",
                                                            "distance", "gap",       "auto-cut"};
    sl_measure_stats stats;
    memset(&stats, 0, sizeof stats);
    (void)sl_measure_get_stats(&stats);
    printf("preburst_presents: %" PRIu32 " count %" PRIu64 " held %" PRIu64 " late %" PRIu64 " dropped %" PRIu64
           " backward %" PRIu64 " pairs %" PRIu64 " unexplained %" PRIu64,
           present_hz, stats.presents, stats.held, stats.late, stats.dropped, stats.backward, stats.pairs,
           stats.unexplained);
    for (int i = 0; i < SL_SNAP_CAUSE_COUNT; i++)
        printf(" %s %" PRIu64, causes[i], stats.snaps[i]);
    printf("\n");
    fflush(stdout);
}

// The pipelines line and, with --render-scale, the resolution line (the file's head, --measure), after the run's lines.
static void pipelines_report(void) {
    sl_render_stats render = {SL_SIZE(sl_render_stats)};
    (void)sl_render_get_stats(&render);
    printf("preburst_pipelines: made %" PRIu32 " warmed %" PRIu32 " specialized %" PRIu32 " specialized-warmed %" PRIu32
           " lists %" PRIu32 " draws-specialized %" PRIu64 " draws-unspecialized %" PRIu64 "\n",
           render.pipelines, render.pipelines_warmed, render.pipelines_specialized, render.pipelines_specialized_warmed,
           render.pipeline_lists_written, render.draws_specialized, render.draws_unspecialized);
    if (render_scale != 0)
        printf("preburst_resolution: draw-scale %" PRIu32 " changes %" PRIu64 " timed %" PRIu64 " over %" PRIu64
               " target-ns %" PRIu64 " gpu-ns %" PRIu64 "\n",
               render.draw_scale, render.draw_scale_changes, render.presents_timed, render.presents_over,
               render.resolution_target_ns, render.gpu_present_ns);
    fflush(stdout);
}

// A crash report's line, built without the C library's formatting, which a crash handler may not call: appends `text`,
// or `value` in decimal, to the `length` bytes of `line`, cut at its `size`, and returns the new length.
static size_t crash_text(char* line, size_t length, size_t size, const char* text) {
    while (*text != 0 && length + 1 < size)
        line[length++] = *text++;
    line[length] = 0;
    return length;
}

static size_t crash_number(char* line, size_t length, size_t size, int64_t value) {
    char digits[20];
    size_t count = 0;
    uint64_t magnitude = value < 0 ? 0u - (uint64_t)value : (uint64_t)value;
    if (value < 0)
        length = crash_text(line, length, size, "-");
    do {
        digits[count++] = (char)('0' + magnitude % 10u);
        magnitude /= 10u;
    } while (magnitude != 0);
    while (count != 0 && length + 1 < size)
        line[length++] = digits[--count];
    line[length] = 0;
    return length;
}

// The port's lines of a crash report (sl_init_desc.crash_fn), under the report's "port:": the run's kind and the ticks
// the runtime began, the file of a recorded run or a replay, the main loop's phase the game entered last, -1 before
// the first, and the floor as the run's "preburst_floor:" line gives it, with -1 for no tick. It runs in the crash
// handler, so it makes no call but info->write and reads of a moment's values; those read through the game's own data
// come last, so a crash in one leaves the lines before it in the report.
static void crash_lines(void* user, const sl_crash_info* info) {
    char line[192];
    size_t length;
    preburst_floor_state floor;
    (void)user;
    length = crash_text(line, 0, sizeof line, headless ? "run: headless, ticks " : "run: window, ticks ");
    length = crash_number(line, length, sizeof line, (int64_t)sl_tick_count());
    (void)crash_text(line, length, sizeof line, "\n");
    info->write(info->writer, line);
    if (record_path != NULL || replay_path != NULL) {
        // The file's name may be longer than a line here, so it is written as it is.
        info->write(info->writer, record_path != NULL ? "recording: " : "replay: ");
        info->write(info->writer, record_path != NULL ? record_path : replay_path);
        info->write(info->writer, "\n");
    }
    length = crash_text(line, 0, sizeof line, "phase: ");
    length = crash_number(line, length, sizeof line, preburst_phase_current());
    (void)crash_text(line, length, sizeof line, "\n");
    info->write(info->writer, line);
    preburst_floor_get(&floor);
    length = crash_text(line, 0, sizeof line, "floor: ");
    length = crash_number(line, length, sizeof line, floor.episode);
    length = crash_text(line, length, sizeof line, ":");
    length = crash_number(line, length, sizeof line, floor.floor);
    length = crash_text(line, length, sizeof line, " area ");
    length = crash_number(line, length, sizeof line, floor.area);
    length = crash_text(line, length, sizeof line, " asked ");
    length = crash_number(line, length, sizeof line, floor.asked_tick);
    length = crash_text(line, length, sizeof line, " arrived ");
    length = crash_number(line, length, sizeof line, floor.arrived_tick);
    length = crash_text(line, length, sizeof line, " tick ");
    length = crash_number(line, length, sizeof line, floor.tick);
    (void)crash_text(line, length, sizeof line, "\n");
    info->write(info->writer, line);
}

// --ticks's limit: a whole number from 1.
static int parse_ticks(const char* text, uint64_t* ticks) {
    char* end = NULL;
    unsigned long long value;
    if (text[0] < '0' || text[0] > '9')
        return 0;
    errno = 0;
    value = strtoull(text, &end, 10);
    if (errno != 0 || *end != '\0' || value == 0)
        return 0;
    *ticks = (uint64_t)value;
    return 1;
}

// --start-floor's <episode>:<floor>: episode 1 or 2, floor 0 to 17, the floors of floor_map_registry.
static int parse_floor(const char* text, int* episode, int* floor) {
    char* end = NULL;
    long value;
    if (text[0] != '1' && text[0] != '2')
        return 0;
    if (text[1] != ':' || text[2] < '0' || text[2] > '9')
        return 0;
    errno = 0;
    value = strtol(text + 2, &end, 10);
    if (errno != 0 || *end != '\0' || value > 17)
        return 0;
    *episode = text[0] - '0';
    *floor = (int)value;
    return 1;
}

// --display's size, <width>x<height>: each a whole number from 1 to 16384.
static int parse_size(const char* text, uint32_t* width, uint32_t* height) {
    uint32_t* const sides[2] = {width, height};
    for (int side = 0; side < 2; side++) {
        char* end = NULL;
        unsigned long long value;
        if (text[0] < '0' || text[0] > '9')
            return 0;
        errno = 0;
        value = strtoull(text, &end, 10);
        if (errno != 0 || value < 1 || value > 16384 || *end != (side == 0 ? 'x' : '\0'))
            return 0;
        *sides[side] = (uint32_t)value;
        text = end + 1;
    }
    return 1;
}

// Reads a file whole, --input-script's script or --replay's recording: its bytes, for free, and their count in *size;
// or NULL, after naming the file on stderr.
static void* read_file(const char* path, size_t* size) {
    FILE* file = fopen(path, "rb");
    void* bytes = NULL;
    long length = -1;
    if (file != NULL && fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) >= 0 && fseek(file, 0, SEEK_SET) == 0) {
        bytes = malloc(length != 0 ? (size_t)length : 1u);
        if (bytes != NULL && fread(bytes, 1, (size_t)length, file) != (size_t)length) {
            free(bytes);
            bytes = NULL;
        }
    }
    if (file != NULL)
        fclose(file);
    if (bytes == NULL) {
        fprintf(stderr, "preburst_port: %s: cannot be read\n", path);
        return NULL;
    }
    *size = (size_t)length;
    return bytes;
}

// --input-script's device script, read whole and loaded on the main thread before the game thread starts the runtime.
// A file that cannot be read, or a line the library refuses, is printed with why. Returns 0, or main's exit code.
static int load_input_script(void) {
    sl_input_script_desc desc;
    sl_input_script_error error;
    size_t length = 0;
    char* text = read_file(input_script, &length);
    sl_result result;
    if (text == NULL)
        return 1;
    memset(&desc, 0, sizeof desc);
    desc.text = text;
    desc.size = (size_t)length;
    // the video rate's zero, NTSC, as the runtime's
    memset(&error, 0, sizeof error);
    result = sl_input_script_load(&desc, &error); // copies the text
    free(text);
    if (result == SL_OK)
        return 0;
    if (error.line != 0)
        fprintf(stderr, "preburst_port: %s:%" PRIu32 ": %s\n", input_script, error.line,
                error.message != NULL ? error.message : sl_result_string(result));
    else
        fprintf(stderr, "preburst_port: %s: %s\n", input_script,
                error.message != NULL ? error.message : sl_result_string(result));
    return 1;
}

// Prints the screen's line of anchors and kinds (the file's head).
static void report_screen(void) {
    preburst_screen_counts screen;
    preburst_screen_get_counts(&screen);
    printf("preburst_screen: left %" PRIu64 " right %" PRIu64 " edges %" PRIu64 " over %" PRIu64 " in_scene %" PRIu64
           " backdrops %" PRIu64 "\n",
           screen.left, screen.right, screen.edges, screen.over, screen.in_scene, screen.backdrops);
}

// Prints the run's line (the file's head) and returns the exit code: 1 when a submitted frame had a problem, which the
// render module logged, or --check-models found a change no seam reported, else 0. Any thread: the game thread's
// retrace headless, the main thread in a window.
static int report(void) {
    int32_t phases[PREBURST_PHASES_KEPT];
    sl_render_stats stats = {SL_SIZE(sl_render_stats)};
    sl_audio_mix_stats audio;
    preburst_screen_counts screen;
    preburst_models_counts models;
    const uint32_t entered = preburst_phases(phases, PREBURST_PHASES_KEPT);
    const uint32_t kept = entered < PREBURST_PHASES_KEPT ? entered : PREBURST_PHASES_KEPT;
    (void)sl_render_get_stats(&stats);
    memset(&audio, 0, sizeof audio);
    sl_audio_get_mix_stats(&audio);
    preburst_screen_get_counts(&screen);
    preburst_models_get_counts(&models);
    printf("preburst: ticks %" PRIu64 " frames %" PRIu64 " audio %" PRIu64 " loud %" PRIu64 " draws %" PRIu64
           " text %" PRIu64 " dropped %" PRIu64 " refused %" PRIu64 " untextured %" PRIu64 " stale %" PRIu64
           " unbound %" PRIu64 " phases",
           sl_tick_count(), stats.frames_submitted, audio.frames, audio.loud_frames, screen.draws, screen.text,
           screen.dropped, screen.refused, screen.untextured, screen.stale, models.unbound_draws);
    if (entered == 0)
        printf(" -");
    for (uint32_t i = 0; i < kept; i++)
        printf(" %" PRId32, phases[i]);
    if (entered > kept)
        printf(" +%" PRIu32, entered - kept);
    printf(" hash %016" PRIx64 "\n", sl_render_frame_hash());
    preburst_view_counts view;
    preburst_view_get_counts(&view);
    printf("preburst_view: scenes %" PRIu64 " after_screen %" PRIu64 " tiles %" PRIu64 " refused %" PRIu64
           " cuts %" PRIu64 " undrawn %" PRIu64 " shadow_passes %" PRIu64 " shadow_copies %" PRIu64 " captures %" PRIu64
           " capture_copies %" PRIu64 "\n",
           view.scenes, view.after_screen, view.tiles, view.refused, view.cuts, preburst_draws_left(),
           view.shadow_passes, view.shadow_copies, view.captures, view.capture_copies);
    report_screen();
    preburst_lights_counts lights;
    preburst_lights_get_counts(&lights);
    preburst_fog_counts fog;
    preburst_fog_get_counts(&fog);
    printf("preburst_lights: inits %" PRIu64 " loads %" PRIu64 " changed %" PRIu64 " held %" PRIu64 " between %" PRIu64
           " values %" PRIu64 " fogs %" PRIu64 " fog_set %" PRIu64 " ranges %" PRIu64 " colors %" PRIu64
           " draws %" PRIu64 " lights %" PRIu64 " refused %" PRIu64 "\n",
           lights.inits, lights.loads, lights.changed, lights.held, lights.between, lights.values, fog.fogs,
           fog.fog_set, fog.ranges, lights.colors, lights.draws, lights.lights, lights.refused);
    preburst_strip_counts strip;
    preburst_strip_get_counts(&strip);
    printf("preburst_strip: particle %" PRIu64 " trail %" PRIu64 " line %" PRIu64 " fan %" PRIu64 " tev %" PRIu64
           " dropped %" PRIu64 " refused %" PRIu64 " untextured %" PRIu64 "\n",
           strip.particle, strip.trail, strip.line, strip.fan, strip.tev, strip.dropped, strip.refused,
           strip.untextured);
    float position[3];
    if (preburst_player_position(0, position))
        printf("preburst_player: %.2f %.2f %.2f\n", (double)position[0], (double)position[1], (double)position[2]);
    else
        puts("preburst_player: -");
    {
        uint32_t active_players = 0;
        for (uint32_t slot = 0; slot < 4; slot++)
            if (preburst_player_position(slot, position))
                active_players++;
        if (active_players > 1) {
            printf("preburst_players: %" PRIu32, active_players);
            for (uint32_t slot = 0; slot < 4; slot++) {
                if (preburst_player_position(slot, position))
                    printf(" %" PRIu32 ":%.2f,%.2f,%.2f", slot, (double)position[0], (double)position[1],
                           (double)position[2]);
            }
            putchar('\n');
        }
    }
    preburst_floor_state floor;
    preburst_floor_get(&floor);
    printf("preburst_floor: %" PRId32 ":%" PRId32 " area %" PRId32, floor.episode, floor.floor, floor.area);
    const int32_t ticks[2] = {floor.asked_tick, floor.arrived_tick};
    const char* const names[2] = {"asked", "arrived"};
    for (int i = 0; i < 2; i++) {
        if (ticks[i] < 0)
            printf(" %s -", names[i]);
        else
            printf(" %s %" PRId32, names[i], ticks[i]);
    }
    printf(" tick %" PRId32 "\n", floor.tick);
    printf("preburst_render: presents %" PRIu64 " draws %" PRIu64 " calls %" PRIu64 " specialized %" PRIu64
           " general %" PRIu64 "\n",
           stats.frames_presented, stats.draws, stats.draw_calls, stats.draws_specialized, stats.draws_unspecialized);
    if (stats.pack_files != 0)
        printf("preburst_packs: files %" PRIu32 " found %" PRIu64 " replaced %" PRIu64 " refused %" PRIu64 "\n",
               stats.pack_files, stats.pack_textures_found, stats.pack_textures_replaced, stats.pack_loads_refused);
    if (rooms_pass) {
        static const char* const states[] = {"off", "waiting", "running", "done", "left"};
        preburst_rooms_state rooms;
        preburst_floor_rooms_get(&rooms);
        printf("preburst_rooms: %s rooms %" PRId32 "/%" PRId32 " missed ", states[rooms.state], rooms.reached,
               rooms.rooms);
        if (rooms.missed < 0)
            printf("-");
        else
            printf("%" PRId32, rooms.missed);
        printf(" stops %" PRId32 " objects %" PRId32 "/%" PRId32 " enemies %" PRId32 "/%" PRId32 " groups %" PRId32
               " unhidden %" PRId32 "+%" PRId32 " events %" PRId32 "/%" PRId32 "\n",
               rooms.stops, rooms.objects_made, rooms.objects, rooms.enemies_made, rooms.enemies, rooms.groups,
               rooms.unhidden_objects, rooms.unhidden_enemies, rooms.events_begun, rooms.events);
    }
    if (fights_pass) {
        static const char* const states[] = {"off", "waiting", "running", "done", "left"};
        preburst_fights_state fights;
        preburst_floor_fights_get(&fights);
        printf("preburst_fights: %s groups %" PRId32 "/%" PRId32 " enemies %" PRId32 "/%" PRId32 "/%" PRId32
               " stops %" PRId32 " cleared %" PRId32 " timed-out %" PRId32 " unhidden %" PRId32 " restored %" PRId32
               " reached %" PRId32 " revived %" PRId32 "\n",
               states[fights.state], fights.group, fights.groups, fights.defeated, fights.made, fights.enemies,
               fights.stops, fights.cleared, fights.timed_out, fights.unhidden, fights.restored, fights.reached,
               fights.revived);
        if (fights_exit && fights.warp < 0)
            printf("preburst_fights_exit: no warp\n");
        else if (fights_exit)
            printf("preburst_fights_exit: warp %" PRId32 "/%" PRId32 " to %" PRId32 " after %" PRId32 " landed %" PRId32
                   " phase %" PRId32 "\n",
                   fights.warp, fights.warps, fights.warp_to, fights.warp_after, fights.landed, fights.phase);
    }
    if (network) {
        preburst_online_counts online;
        preburst_online_split_state split;
        int32_t lobby = -1;
        int32_t block = -1;
        preburst_online_get_counts(&online);
        const int32_t entered_lobby = preburst_online_lobby(&lobby, &block);
        printf("preburst_online: connects %" PRIu32 " refused %" PRIu32 " connected %" PRIu32 " made %" PRIu32
               " given %" PRIu32 " result %" PRId32 " lobby %" PRId32 " %" PRId32 " block %" PRId32 "\n",
               online.connects, online.refused, online.connected, online.licenses_made, online.licenses_given,
               online.last_result, entered_lobby, lobby, block);
        preburst_online_split_get_state(&split);
        if (split.active != 0 || split.games_entered != 0 || split.capacity_refusals != 0) {
            printf("preburst_online_split: active %" PRId32 " in_game %" PRId32 " seats %" PRId32 " views %" PRId32
                   " comp_conn %" PRId32 " comp_lobby %" PRId32 " comp_game %" PRId32 " games %" PRId32
                   " refusals %" PRId32 " echoes %" PRIu32 " dups %" PRIu32 " cids %" PRId32 ",%" PRId32 ",%" PRId32
                   ",%" PRId32 " floors %" PRId32 ",%" PRId32 ",%" PRId32 ",%" PRId32 " out6x %" PRIu32 ",%" PRIu32
                   ",%" PRIu32 ",%" PRIu32 "\n",
                   split.active, split.in_game, split.seat_count, split.view_count, split.companions_connected,
                   split.companions_in_lobby, split.companions_in_game, split.games_entered, split.capacity_refusals,
                   split.inbound_6x_dropped_echoes, split.inbound_6x_dropped_dups, split.seat_clients[0],
                   split.seat_clients[1], split.seat_clients[2], split.seat_clients[3], split.seat_floors[0],
                   split.seat_floors[1], split.seat_floors[2], split.seat_floors[3], split.outbound_6x_by_seat[0],
                   split.outbound_6x_by_seat[1], split.outbound_6x_by_seat[2], split.outbound_6x_by_seat[3]);
        }
    }
    fflush(stdout);
    if (models_report) {
        preburst_models_print();
        preburst_chunk_print();
    }
    int code = 0;
    if (check_models) {
        preburst_model_check_counts checked;
        preburst_model_check_print();
        preburst_model_check_get_counts(&checked);
        if (checked.unreported != 0) {
            fprintf(stderr, "preburst_port: %" PRIu64 " changes of bound models' bytes no seam reported\n",
                    checked.unreported);
            code = 1;
        }
    }
    if (stats.frames_invalid == 0)
        return code;
    fprintf(stderr, "preburst_port: %" PRIu64 " of the frames had problems, which the log names\n",
            stats.frames_invalid);
    return 1;
}

// Headless, after the run's line, at the retrace that ends the run, on the game's thread (watch_run): the line of
// the floor and what the game's player in slot 0 has (preburst_player_state_get), "preburst_items: floor <F> hp
// <H>/<HM> tp <T>/<TM> level <L> exp <E> meseta <M> items <N>" and each item as its data1 bytes and its data2 word
// in hex, the word high byte first as the console holds it, "<24 digits>:<8 digits>", with "*" after an equipped
// one; "preburst_items: -" with no player.
static void report_items(void) {
    static preburst_player_state state;
    if (!preburst_player_state_get(0, &state)) {
        puts("preburst_items: -");
        fflush(stdout);
        return;
    }
    printf("preburst_items: floor %" PRId32 " hp %" PRId32 "/%" PRId32 " tp %" PRId32 "/%" PRId32 " level %" PRId32
           " exp %" PRId32 " meseta %" PRId32 " items %" PRIu32,
           state.floor, state.hp, state.hp_max, state.tp, state.tp_max, state.level, state.exp, state.meseta,
           state.item_count);
    for (uint32_t i = 0; i < state.item_count; i++) {
        const preburst_player_item* item = &state.items[i];
        putchar(' ');
        for (uint32_t j = 0; j < sizeof item->data1; j++)
            printf("%02x", item->data1[j]);
        printf(":%08" PRIx32, item->data2);
        if (item->flags & 8u)
            putchar('*');
    }
    putchar('\n');
    fflush(stdout);
}

// Headless, after the run's line: the line of the card in slot A, the card in memory (the file's head). The game's
// card code may have unmounted it, so this mounts it again, which the run's end allows. Returns 1 when the card cannot
// be mounted or a file read, which stderr names, else 0.
static int report_card(void) {
    const uint32_t slot = 0; // A
    int listed = 0;
    sl_memcard_result result = sl_memcard_mount(slot, NULL, NULL, NULL, NULL);
    if (result == SL_MEMCARD_BUSY) {
        puts("preburst_card: busy");
        fflush(stdout);
        return 0;
    }
    if (result != SL_MEMCARD_READY) {
        fprintf(stderr, "preburst_port: sl_memcard_mount: %s\n", sl_memcard_result_string(result));
        return 1;
    }
    fputs("preburst_card:", stdout);
    for (uint32_t file_no = 0; file_no < SL_CARD_MAX_FILES; file_no++) {
        sl_memcard_file file;
        sl_card_dir_entry entry;
        uint8_t* bytes;
        uint64_t hash = 0xCBF29CE484222325u; // FNV-1a, 64 bits
        size_t length = 0;
        if (sl_memcard_open_slot(slot, file_no, &file) != SL_MEMCARD_READY)
            continue; // a free slot
        bytes = malloc(file.length != 0 ? file.length : 1u);
        result = bytes == NULL ? SL_MEMCARD_FATAL_ERROR : sl_memcard_get_entry(slot, file_no, &entry);
        if (result == SL_MEMCARD_READY)
            result = sl_memcard_read(&file, bytes, file.length, 0, NULL, NULL);
        if (result != SL_MEMCARD_READY) {
            free(bytes);
            fputs("\n", stdout);
            fflush(stdout);
            fprintf(stderr, "preburst_port: the card's file %" PRIu32 ": %s\n", file_no,
                    sl_memcard_result_string(result));
            return 1;
        }
        for (uint32_t i = 0; i < file.length; i++)
            hash = (hash ^ bytes[i]) * 0x100000001B3u;
        free(bytes);
        while (length < SL_CARD_NAME_MAX_LEN && entry.file_name[length] != 0)
            length++;
        printf(" %.*s %" PRIu32 " %" PRIu32 " %016" PRIx64, (int)length, (const char*)entry.file_name, file.length,
               entry.time, hash);
        listed = 1;
    }
    puts(listed ? "" : " -");
    fflush(stdout);
    {
        char slot_b_name[64];
        if (sl_memcard_get_card(1, slot_b_name, sizeof slot_b_name) == SL_MEMCARD_READY && slot_b_name[0] != '\0') {
            const sl_memcard_result bres = sl_memcard_mount(1, NULL, NULL, NULL, NULL);
            if (bres == SL_MEMCARD_READY) {
                int listed_b = 0;
                fputs("preburst_card_b:", stdout);
                for (uint32_t file_no = 0; file_no < SL_CARD_MAX_FILES; file_no++) {
                    sl_memcard_file file;
                    sl_card_dir_entry entry;
                    uint8_t* bytes;
                    uint64_t hash = 0xCBF29CE484222325u;
                    size_t length = 0;
                    if (sl_memcard_open_slot(1, file_no, &file) != SL_MEMCARD_READY)
                        continue;
                    bytes = malloc(file.length != 0 ? file.length : 1u);
                    sl_memcard_result rr =
                        bytes == NULL ? SL_MEMCARD_FATAL_ERROR : sl_memcard_get_entry(1, file_no, &entry);
                    if (rr == SL_MEMCARD_READY)
                        rr = sl_memcard_read(&file, bytes, file.length, 0, NULL, NULL);
                    if (rr == SL_MEMCARD_READY) {
                        for (uint32_t i = 0; i < file.length; i++)
                            hash = (hash ^ bytes[i]) * 0x100000001B3u;
                        while (length < SL_CARD_NAME_MAX_LEN && entry.file_name[length] != 0)
                            length++;
                        printf(" %.*s %" PRIu32 " %" PRIu32 " %016" PRIx64, (int)length, (const char*)entry.file_name,
                               file.length, entry.time, hash);
                        listed_b = 1;
                    }
                    free(bytes);
                }
                puts(listed_b ? "" : " -");
                fflush(stdout);
            }
        }
    }
    return 0;
}

// A save's name, and the names sl_save_list gives (report_saves).
typedef char save_name[SL_SAVE_NAME_MAX_LEN + 1];
typedef struct save_names {
    save_name* names;
    uint32_t count;
    uint32_t capacity;
    int out_of_memory;
} save_names;

static int list_save(void* user, const char* name) {
    save_names* list = user;
    if (list->count == list->capacity) {
        const uint32_t capacity = list->capacity != 0 ? list->capacity * 2u : 8u;
        save_name* grown = realloc(list->names, capacity * sizeof *grown);
        if (grown == NULL) {
            list->out_of_memory = 1;
            return 1;
        }
        list->names = grown;
        list->capacity = capacity;
    }
    snprintf(list->names[list->count++], sizeof(save_name), "%s", name);
    return 0;
}

// A recorded run's and a replay's line of the saves (the file's head), on the game thread at a retrace, where no card
// call runs. Returns 1 when the store cannot be listed or a save exported, which stderr names, else 0.
static int report_saves(void) {
    save_names list = {0};
    uint8_t* bytes = NULL;
    size_t capacity = 0;
    uint64_t hash = 0;
    sl_result result = sl_save_list(card_store, list_save, &list);
    if (result == SL_OK && list.out_of_memory)
        result = SL_ERROR_OUT_OF_MEMORY;
    for (uint32_t i = 0; result == SL_OK && i < list.count; i++) {
        size_t size = 0;
        result = sl_save_export(card_store, list.names[i], NULL, 0, &size);
        if (result == SL_OK && size > capacity) {
            uint8_t* grown = realloc(bytes, size);
            if (grown == NULL) {
                result = SL_ERROR_OUT_OF_MEMORY;
            } else {
                bytes = grown;
                capacity = size;
            }
        }
        if (result == SL_OK)
            result = sl_save_export(card_store, list.names[i], bytes, capacity, &size);
        if (result == SL_OK) {
            hash = sl_hash_xxh3(list.names[i], strlen(list.names[i]) + 1, hash);
            hash = sl_hash_xxh3(bytes, size, hash);
        }
    }
    if (result == SL_OK)
        printf("preburst_saves: %" PRIu32 " hash %016" PRIx64 "\n", list.count, hash);
    else
        fprintf(stderr, "preburst_port: the saves line: %s\n", sl_result_string(result));
    fflush(stdout);
    free(bytes);
    free(list.names);
    return result != SL_OK;
}

// Ends the run with the exit code, after its lines, on the game thread: headless at once; in a window the main
// thread, which presents, ends it (present).
static void finish_run(int code) {
    if (headless)
        end_run(code);
    atomic_store(&run_code, code);
    atomic_store(&run_ended, 1);
}

// With --measure, at the run's end on the game's thread, where no present runs (the thread waits in sl_measure_frame
// for each frame's): stops the measured run, whose main thread then presents no more, and prints the measure and
// presents lines.
static void measure_end(void) {
    if (!measure)
        return;
    sl_measure_stop();
    measure_report();
    presents_report();
}

// Whether --rooms's or --fights's pass has ended: its last stay is over, or the game took the player off the floor.
static int rooms_ended(void) {
    if (rooms_pass) {
        preburst_rooms_state rooms;
        preburst_floor_rooms_get(&rooms);
        return rooms.state == PREBURST_ROOMS_DONE || rooms.state == PREBURST_ROOMS_LEFT;
    }
    if (fights_pass) {
        preburst_fights_state fights;
        preburst_floor_fights_get(&fights);
        return fights.state == PREBURST_ROOMS_DONE || fights.state == PREBURST_ROOMS_LEFT;
    }
    return 0;
}

// A deterministic run's end, at each retrace on the game thread. The run ends once the runtime has begun --ticks's
// limit's ticks, its window was closed or --rooms's or --fights's pass has ended, and a replay also once its recording
// has ended; a replay of a recording cut short that comes to its end says so first, since the recorded run stopped in
// that tick. A recorded run first ends its recording, which takes until the next tick begins, then closes the file. The
// run's lines follow, a recorded run's and a replay's with the saves' line, a headless run's with the items' and the
// card's, and a measured run's begin with the measure and presents lines and add the pipelines line after the run's.
// With --goldens, the limit stops the captures instead, once, and the main thread ends the run (serve).
static void watch_run(void* user, uint64_t retrace) {
    static int stopped;
    const int closing = (ticks_given && sl_tick_count() >= tick_limit) || atomic_load(&close_asked) || rooms_ended();
    int code;
    (void)user;
    (void)retrace;
    if (atomic_load(&run_ended))
        return;
    if (replay_bytes != NULL) {
        const int ended = !sl_input_replay_is_active();
        if (!ended && !closing)
            return;
        if (ended && !replay_info.complete)
            printf("preburst_replay: cut short after %" PRIu64
                   " ticks: the recorded run stopped there and this one did not\n",
                   replay_info.tick_count);
        measure_end();
        code = report();
        code |= report_saves();
    } else if (record_file != NULL) {
        sl_input_record_state state;
        if (!record_stopping) {
            if (closing) {
                (void)sl_input_record_stop(); // it ends as the next tick begins
                record_stopping = 1;
            }
            return;
        }
        state = sl_input_record_get_state();
        if (state == SL_INPUT_RECORD_ENDING)
            return;
        code = state == SL_INPUT_RECORD_DONE ? 0 : 1;
        if (fclose(record_file) != 0)
            code = 1;
        record_file = NULL;
        if (code != 0)
            fprintf(stderr, "preburst_port: %s: the recording could not be written\n", record_path);
        code |= report();
        code |= report_saves();
    } else {
        if (!closing)
            return;
        if (goldens != NULL) {
            if (!stopped) {
                stopped = 1;
                sl_goldens_stop(); // serve names the scenes left
            }
            return;
        }
        measure_end();
        code = report();
    }
    if (measure)
        pipelines_report();
    if (headless) {
        report_items();
        code |= report_card();
    }
    finish_run(code);
}

// The scenes the goldens wrote: scenes.tsv's lines, after sl_goldens_close.
static uint32_t scenes_written(void) {
    char path[4096];
    uint32_t lines = 0;
    int c;
    FILE* file;
    snprintf(path, sizeof path, "%s/scenes.tsv", goldens_dir);
    file = fopen(path, "rb");
    if (file == NULL)
        return 0;
    while ((c = fgetc(file)) != EOF)
        lines += c == '\n';
    fclose(file);
    return lines;
}

// --goldens's main loop: serves the captures until every scene is written, then prints the goldens line and ends the
// run, exit 0; or until the limit stops them, and the run ends, exit 1. Never returns.
static void serve(void) {
    const sl_result result = sl_goldens_serve();
    if (result != SL_OK) {
        fprintf(stderr, "preburst_port: sl_goldens_serve: %s\n", sl_result_string(result));
        end_run(1);
    }
    sl_goldens_close();
    printf("preburst_port: goldens scenes %" PRIu32 "\n", scenes_written());
    report_screen();
    end_run(0);
}

// A recording's bytes, as the library gives them (sl_input_record_desc.write): straight into the file.
static int write_record(void* user, const void* data, size_t size) {
    (void)user;
    return fwrite(data, 1, size, record_file) == size;
}

// --watchdog's wait, on the main thread of a headless run in place of the join: the runtime's ticks are looked at four
// times a second, and when none began for the watchdog's seconds the game is hung. The line names the tick, and
// SIGABRT on the game thread "main" ends the run through the crash report (crash_lines), which names what that thread
// runs. A run that is not hung ends at its limit by watch_run, on the game's side, as without the watchdog.
static _Noreturn void watch_ticks(void) {
    uint64_t last = sl_tick_count();
    uint64_t since = sl_time_now_ns();
    for (;;) {
        uint64_t ticks;
        uint64_t now;
        sl_time_sleep_ns(250000000u);
        ticks = sl_tick_count();
        now = sl_time_now_ns();
        if (ticks != last) {
            last = ticks;
            since = now;
            continue;
        }
        if (now - since < (uint64_t)watchdog_seconds * 1000000000u)
            continue;
        fprintf(stderr, "preburst_watchdog: no tick in %" PRIu32 " s after tick %" PRIu64 "\n", watchdog_seconds,
                ticks);
        fflush(stderr);
#ifdef PREBURST_WATCHDOG_SIGNAL
        if (atomic_load(&game_thread_known)) {
            (void)pthread_kill(game_thread, SIGABRT);
            sl_time_sleep_ns(30000000000u); // the report's time: the signal ends the process
        }
#endif
        exit_run(3); // a hung game may hold the renderer: nothing of it is written
    }
}

// The game thread "main": --record's recording, from before the first tick, behind the cards' saves; the runtime, at
// fixed ticks at the video rate, NTSC (the rates' zeros), deterministic headless, recorded or a replay, and then
// paced by the host's clock in a window; then the game's main, which the console's reset ends (preburst_seam.h,
// preburst_game_run).
static void* game_main(void* arg) {
    sl_runtime_desc desc = {SL_SIZE(sl_runtime_desc)};
    sl_result result;
    (void)arg;
#ifdef PREBURST_WATCHDOG_SIGNAL
    game_thread = pthread_self();
    atomic_store(&game_thread_known, 1);
#endif
    if (record_file != NULL) {
        sl_input_record_desc record = {SL_SIZE(sl_input_record_desc)};
        record.write = write_record;
        record.port_data = record_data;
        record.port_data_size = sizeof record_data;
        record.saves = card_store;
        result = sl_input_record_start(&record);
        if (result != SL_OK) {
            fprintf(stderr, "preburst_port: %s: sl_input_record_start: %s\n", record_path, sl_result_string(result));
            end_run(1);
        }
    }
    desc.tick_mode = SL_TICK_FIXED;
    desc.deterministic = deterministic;
    desc.paced = deterministic && (!headless || network); // a server's answers come in its time, not the run's
    result = sl_runtime_start(&desc);
    if (result != SL_OK)
        end_run(failed("sl_runtime_start", result));
    if (deterministic) {
        result = sl_retrace_add_callback(watch_run, NULL);
        if (result != SL_OK)
            end_run(failed("sl_retrace_add_callback", result));
    }
    preburst_game_run();
    fputs("preburst_port: the game's main returned: the console's reset failed\n", stderr);
    end_run(1);
}

// The audio interface's frame: NewSyX, in the frame callback's context (sl_newsyx_frame).
static void audio_frame(void* user, uint64_t frame) {
    (void)user;
    (void)frame;
    sl_newsyx_frame();
}

// Audio, started here on the main thread rather than by MusyX's hwInit on the game's: frames on os alarms at the
// console's rate, through the audio device in a window, the null sink headless and when no device starts, so the
// game's sound is mixed and counted but not heard.
static sl_result start_audio(void) {
    sl_audio_desc desc = {SL_SIZE(sl_audio_desc)};
    sl_result result;
    desc.sink = headless ? SL_AUDIO_SINK_NULL : SL_AUDIO_SINK_DEVICE;
    desc.tier = SL_AUDIO_TIER_EXACT;
    desc.pacing = SL_AUDIO_PACE_ALARM;
    desc.console_rate = PREBURST_AUDIO_RATE;
#if defined(__DREAMCAST__)
    // AICA hardware supports 32,029 Hz natively, avoiding software sinc resampling and ~250 KiB of table RAM.
    desc.output_rate = PREBURST_AUDIO_RATE;
#endif
    desc.frame_samples = PREBURST_AUDIO_FRAME;
    desc.max_voices = PREBURST_AUDIO_VOICES;
    desc.frame_fn = audio_frame;
    result = sl_audio_init(&desc);
    if (result != SL_OK && desc.sink == SL_AUDIO_SINK_DEVICE) {
        fprintf(stderr, "preburst_port: no audio device (%s); the game plays unheard\n", sl_result_string(result));
        desc.sink = SL_AUDIO_SINK_NULL;
        result = sl_audio_init(&desc);
    }
    return result;
}

// Ends the settings' autosave, which first writes a change that is still to hold, unless the file did not load and it
// never started. A failure is printed and the run goes on. Main thread.
static void save_settings(void) {
    const sl_result result = sl_settings_autosave_stop();
    if (result != SL_OK)
        fprintf(stderr, "preburst_port: cannot save the settings: %s\n", sl_result_string(result));
}

// A window mounts user: and config:, the player's directories or every one under --user-dir's, for the settings file,
// and the GPU sink keeps its pipeline list in their cache. Headless mounts none, so the run reads and writes nothing
// of the player's.
static sl_result start_fs(void) {
    sl_fs_desc desc = {SL_SIZE(sl_fs_desc)};
    if (headless) {
        preburst_movie_set_auto_end(1);
    }
    if (headless && !(network && user_dir != NULL)) {
        desc.app_name = "preburst_port";
        desc.flags = SL_FS_INIT_NO_USER_MOUNT;
    } else {
        desc.org_name = "reburst";
        desc.app_name = "preburst";
        desc.user_root = user_dir;
    }
#if defined(__DREAMCAST__)
    desc.io_threads = 1;
#endif
    return sl_fs_init(&desc);
}

// Takes each --set as an override for the run, before the binds that register the settings, which take it as they
// register. A malformed one is a usage error; a key or value no setting takes is found after the binds
// (check_assignments). Returns 0, or main's exit code.
static int override_assignments(void) {
    for (int i = 0; i < assignment_count; i++) {
        const sl_result result = sl_settings_override(assignments[i]);
        if (result == SL_ERROR_INVALID_ARGUMENT) {
            fprintf(stderr, "preburst_port: --set %s: malformed\n", assignments[i]);
            return usage_error();
        }
        if (result != SL_OK)
            return failed("sl_settings_override", result);
    }
    return 0;
}

// A window's settings, after sl_fs_init: prints the file's host path, loads config:settings.toml, takes each --set
// over it for the run, and binds os's system settings before os starts, so the game boots with the stored ones. A file
// that does not load is left as it is: the run goes on at the defaults and never saves it. Returns 0, or main's exit
// code.
static int start_settings(void) {
    static const char file[] = "/settings.toml";
    sl_settings_error error;
    size_t length = 0;
    sl_result result;
    int code;
    result = sl_fs_user_dir(SL_USER_DIR_CONFIG, settings_path, sizeof settings_path - (sizeof file - 1), &length);
    if (result != SL_OK)
        return failed("sl_fs_user_dir", result);
    memcpy(settings_path + length, file, sizeof file);
    result = sl_fs_user_dir(SL_USER_DIR_DATA, user_path, sizeof user_path, NULL);
    if (result != SL_OK)
        return failed("sl_fs_user_dir", result);
    printf("preburst_port: settings %s\n", settings_path);
    fflush(stdout);
    memset(&error, 0, sizeof error);
    result = sl_settings_load_file(NULL, &error);
    if (result != SL_OK && result != SL_ERROR_NOT_FOUND) { // no file is a first run
        const char* message = error.message != NULL ? error.message : sl_result_string(result);
        settings_broken = 1;
        if (error.line != 0)
            fprintf(stderr, "preburst_port: %s:%" PRIu32 ":%" PRIu32 ": %s; it is left as it is\n", settings_path,
                    error.line, error.column, message);
        else
            fprintf(stderr, "preburst_port: %s: %s; it is left as it is\n", settings_path, message);
    }
    code = override_assignments();
    if (code != 0)
        return code;
    result = sl_os_settings_bind();
    if (result != SL_OK)
        return failed("sl_os_settings_bind", result);
    return 0;
}

// After the last bind, each --set must name a registered setting that holds its override: one naming a key nothing
// registers, or with a value its setting refused at registration (logged then), is a usage error naming the
// assignment. Returns 0, or main's exit code.
static int check_assignments(void) {
    for (int i = 0; i < assignment_count; i++) {
        // sl_settings_override took it, so it has an '=' and a key of at most SL_SETTINGS_KEY_SIZE - 1 bytes, which
        // it read with spaces and tabs trimmed
        const char* text = assignments[i];
        const char* equals = strchr(text, '=');
        char key[SL_SETTINGS_KEY_SIZE];
        size_t begin = 0;
        size_t end = equals != NULL ? (size_t)(equals - text) : 0;
        sl_setting setting;
        while (begin < end && (text[begin] == ' ' || text[begin] == '\t'))
            begin++;
        while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t'))
            end--;
        if (end - begin >= sizeof key)
            end = begin; // none
        memcpy(key, text + begin, end - begin);
        key[end - begin] = '\0';
        setting = sl_settings_find(key);
        if (setting.id == 0) {
            fprintf(stderr, "preburst_port: --set %s: no setting has the key \"%s\"\n", text, key);
            return usage_error();
        }
        if (!sl_settings_is_overridden(setting)) {
            fprintf(stderr, "preburst_port: --set %s: the setting refused the value\n", text);
            return usage_error();
        }
    }
    return 0;
}

// A window's overlay, after the window's, audio's and input's binds: sonarlib's pages and a page for the game, with
// the controls as input's GameCube profile binds them by default, the port's setting and the files' host paths. Returns
// 0, or main's exit code.
static int start_overlay(void) {
#if !defined(SONAR_WITH_UI)
    return 0;
#else
    static char settings_line[sizeof settings_path + 32];
    static char user_line[sizeof user_path + 32];
    sl_ui_item items[20];
    sl_ui_page_desc page = {SL_SIZE(sl_ui_page_desc)};
    uint32_t count = 0;
    sl_result result;
    snprintf(settings_line, sizeof settings_line, "Settings file: %s", settings_path);
    snprintf(user_line, sizeof user_line, "User directory: %s", user_path);
    items[count].type = SL_UI_ITEM_SECTION;
    items[count++].text = "Controls";
    items[count].type = SL_UI_ITEM_SETTING;
    items[count++].text = "port.input.free_camera";
    items[count].type = SL_UI_ITEM_SETTING;
    items[count++].text = "port.input.stick_sensitivity";
    items[count].type = SL_UI_ITEM_SETTING;
    items[count++].text = "port.input.mouse_controls";
    items[count].type = SL_UI_ITEM_SETTING;
    items[count++].text = "port.input.mouse_sensitivity";
    items[count].type = SL_UI_ITEM_SETTING;
    items[count++].text = "port.input.camera_invert_y";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "Keyboard and Controller 1 share Player 1; extra controllers auto-join local co-op.";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "PSO PC keyboard defaults: WASD move, Left/Down/Right Arrows action palette (B/A/X), Up "
                          "Arrow camera look (L), Ctrl back palette (R), Esc menu / back, Enter confirm, Backspace "
                          "cancel, End quick menu, Tab soft chat, Space or / chat bar.";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text =
        "Open the Players tab to switch controllers, change controller type, remap any button or key, or load presets.";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "F1: shows or hides this overlay. Drag the top bar to move it over live gameplay.";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "F11 or Alt+Enter: switches between a window and fullscreen.";
    items[count].type = SL_UI_ITEM_SECTION;
    items[count++].text = "Boot";
    items[count].type = SL_UI_ITEM_SETTING;
    items[count++].text = "port.skip_logos";
    items[count].type = SL_UI_ITEM_SECTION;
    items[count++].text = "Files";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = settings_line;
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = user_line;
    result = sl_ui_init(NULL); // F1 toggles it
    if (result != SL_OK)
        return failed("sl_ui_init", result);
    page.title = "Phantasy Star Online";
    page.items = items;
    page.item_count = count;
    result = sl_ui_add_page(&page, NULL);
    if (result != SL_OK)
        return failed("sl_ui_add_page", result);
    if (card_store.id != 0) {
        (void)sl_ui_set_save_store(card_store);
        preburst_card_ui_register(card_store.id);
    }
    preburst_online_ui_register();
    return 0;
#endif
}

// The cards' store, which CARDInit puts the settings' cards in (sl_dolphin_sdk_desc.card_store), and a recording
// carries the saves of: the player's saves, user:saves, in a window; and in memory headless, where no user directory
// is mounted, and in a replay, which starts on its recording's saves and never reads or changes the player's. Such a
// run without recorded saves starts on a newly formatted card. A window whose user:saves cannot be opened keeps its
// cards in memory too, after saying so. Returns 0, or main's exit code.
static int start_cards(void) {
    sl_save_store_desc desc = {SL_SIZE(sl_save_store_desc)};
    sl_result result;
    if ((!headless || (network && user_dir != NULL)) && replay_path == NULL) {
        result = sl_save_store_open(NULL, &card_store);
        if (result == SL_OK) {
#if defined(__DREAMCAST__)
            preburst_card_codec_register();
#endif
            return 0;
        }
        fprintf(stderr, "preburst_port: user:saves cannot hold the cards (%s); they are kept in memory only\n",
                sl_result_string(result));
    }
    desc.flags = SL_SAVE_STORE_MEMORY | SL_SAVE_STORE_NO_BACKUPS;
    result = sl_save_store_open(&desc, &card_store);
    if (result != SL_OK)
        return failed("sl_save_store_open", result);
#if defined(__DREAMCAST__)
    preburst_card_codec_register();
#endif
    return 0;
}

// --replay's start, on the main thread after the mount, sl_input_init and start_cards and before os starts: reads the
// recording whole, takes the start floor from its port data, binds os's settings headless, as a window's
// start_settings did, puts the recorded saves in the cards' store, and starts the replay, which checks the recorded
// package against the one mounted and puts the recorded settings in effect at once, so os starts with them and the
// replay holds every partition from tick 0. Returns 0, or main's exit code.
static int start_replay(void) {
    const uint8_t* data;
    sl_result result;
    replay_bytes = read_file(replay_path, &replay_size);
    if (replay_bytes == NULL)
        return 1;
    result = sl_input_replay_read_info(replay_bytes, replay_size, &replay_info);
    if (result != SL_OK) {
        fprintf(stderr, "preburst_port: %s: not a recording this build reads: %s\n", replay_path,
                sl_result_string(result));
        return 1;
    }
    data = replay_info.port_data;
    if (data == NULL || replay_info.port_data_size != sizeof record_data || data[0] != PREBURST_RECORD_DATA_VERSION ||
        data[1] > 2 || data[2] > 17) {
        fprintf(stderr, "preburst_port: %s: not a recording of this port's\n", replay_path);
        return 1;
    }
    start_episode = data[1];
    start_floor = data[2];
    if (headless) {
        result = sl_os_settings_bind();
        if (result != SL_OK)
            return failed("sl_os_settings_bind", result);
    }
    if (replay_info.has_saves) {
        result = sl_input_replay_import_saves(replay_bytes, replay_size, card_store);
        if (result != SL_OK) {
            fprintf(stderr, "preburst_port: %s: sl_input_replay_import_saves: %s\n", replay_path,
                    sl_result_string(result));
            return 1;
        }
    }
    result = sl_input_replay_start(replay_bytes, replay_size);
    if (result == SL_ERROR_VERSION_MISMATCH) {
        fprintf(stderr, "preburst_port: %s was recorded with another package; import the disc it was recorded from\n",
                replay_path);
        return 1;
    }
    if (result != SL_OK) {
        fprintf(stderr, "preburst_port: %s: sl_input_replay_start: %s\n", replay_path, sl_result_string(result));
        return 1;
    }
    return 0;
}

// --record's file, opened on the main thread right before the game thread, which starts the recording (game_main):
// unbuffered, so each tick's bytes are in the file as the tick begins, whatever ends the process. The port's data is
// the start floor. Returns 0, or main's exit code.
static int start_record(void) {
    record_file = fopen(record_path, "wb");
    if (record_file == NULL) {
        fprintf(stderr, "preburst_port: %s: cannot be written: %s\n", record_path, strerror(errno));
        return 1;
    }
    setvbuf(record_file, NULL, _IONBF, 0);
    record_data[0] = PREBURST_RECORD_DATA_VERSION;
    record_data[1] = (uint8_t)start_episode;
    record_data[2] = (uint8_t)start_floor;
    return 0;
}

// A window's main loop: presents the latest submitted frame at the window's alpha for the image's presentation time,
// with the overlay over it. The pump updates input. The settings are saved on sonarlib's thread once a change has held,
// and here at the end. The player's own window ends when it is closed or, with --ticks, when the runtime has begun the
// limit's ticks, and its line is printed here. A deterministic window, recorded or a replay, ends on the game's side,
// which prints the lines (watch_run): a close asks it to, and when the game does not come to a retrace within
// PREBURST_CLOSE_WAIT_NS, as one that hangs, the run ends here with 1; its recording holds it up to its last tick.
// Returns the exit code.
static int present(sl_window shown) {
    uint64_t presents = 0;
    uint64_t last = 0;
    uint64_t closed_at = 0;
    int closing = 0;
    for (;;) {
        sl_window_info info = {SL_SIZE(sl_window_info)};
        sl_ui_frame_desc overlay = {SL_SIZE(sl_ui_frame_desc)};
        uint64_t now;
        float alpha;
        (void)sl_window_pump();
        preburst_mouse_update_window();
        if (atomic_load(&run_ended))
            break;
        if (sl_window_quit_requested() || (sl_window_get_info(shown, &info) == SL_OK && info.close_requested)) {
            if (!deterministic)
                break;
            if (!closing) {
                closing = 1;
                closed_at = sl_time_now_ns();
                atomic_store(&close_asked, 1);
            }
        }
        if (closing && sl_time_now_ns() - closed_at >= PREBURST_CLOSE_WAIT_NS) {
            save_settings();
            fputs("preburst_port: the game did not end its run after the window's close\n", stderr);
            return 1;
        }
        if (!deterministic && ticks_given && sl_tick_count() >= tick_limit)
            break;
        now = sl_window_frame_begin(shown);
        alpha = sl_window_alpha(shown, now);
        // SL_ERROR_NOT_FOUND until the game submits its first frame.
        (void)sl_render_present(alpha);
        preburst_coop_poll_main();
#if defined(SONAR_WITH_UI)
        overlay.delta_seconds = last != 0 && now > last ? (float)((double)(now - last) * 1e-9) : 0.0f;
        overlay.window = shown; // the window's size and pixel density
        preburst_ui_poll_main(overlay.delta_seconds);
        (void)sl_ui_frame(&overlay);
        last = now;
#else
        (void)overlay;
        (void)last;
#endif
        (void)sl_window_present(shown, alpha);
        if (fps_given)
            fps_line(++presents);
    }
    save_settings();
    return deterministic ? atomic_load(&run_code) : report();
}

int main(int argc, char** argv) {
    const char* package = NULL;
    sl_window shown = {0};
    sl_result result;
    assignments = calloc((size_t)argc, sizeof *assignments);
    if (assignments == NULL)
        return failed("calloc", SL_ERROR_OUT_OF_MEMORY);
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--package") == 0 && i + 1 < argc && package == NULL) {
            package = argv[++i];
        } else if (strcmp(argv[i], "--headless") == 0) {
            headless = 1;
        } else if (strcmp(argv[i], "--network") == 0) {
            network = 1;
        } else if (strcmp(argv[i], "--ticks") == 0 && i + 1 < argc && !ticks_given) {
            if (!parse_ticks(argv[++i], &tick_limit))
                return usage_error();
            ticks_given = 1;
        } else if (strcmp(argv[i], "--input-script") == 0 && i + 1 < argc && input_script == NULL) {
            input_script = argv[++i];
        } else if (strcmp(argv[i], "--goldens") == 0 && i + 2 < argc && goldens == NULL) {
            goldens = argv[++i];
            goldens_dir = argv[++i];
        } else if (strcmp(argv[i], "--display") == 0 && i + 1 < argc && !display_given) {
            if (!parse_size(argv[++i], &display_width, &display_height))
                return usage_error();
            display_given = 1;
        } else if (strcmp(argv[i], "--measure") == 0) {
            measure = 1;
        } else if (strcmp(argv[i], "--measure-from") == 0 && i + 1 < argc && measure_from == 0) {
            if (!parse_ticks(argv[++i], &measure_from))
                return usage_error();
        } else if (strcmp(argv[i], "--present-hz") == 0 && i + 1 < argc && present_hz == 0) {
            uint64_t hz = 0;
            if (!parse_ticks(argv[++i], &hz) || hz > 1000)
                return usage_error();
            present_hz = (uint32_t)hz;
        } else if (strcmp(argv[i], "--pipeline-list") == 0 && i + 1 < argc && pipeline_list == NULL) {
            pipeline_list = argv[++i];
        } else if (strcmp(argv[i], "--render-scale") == 0 && i + 1 < argc && render_scale == 0) {
            if (!parse_ticks(argv[++i], &render_scale) || render_scale > 16)
                return usage_error();
        } else if (strcmp(argv[i], "--fps") == 0) {
            fps_given = 1;
        } else if (strcmp(argv[i], "--check-texels") == 0) {
            check_texels = 1;
        } else if (strcmp(argv[i], "--check-models") == 0) {
            check_models = 1;
        } else if (strcmp(argv[i], "--state-hashes") == 0 && i + 1 < argc && state_hashes == NULL) {
            state_hashes = argv[++i];
        } else if (strcmp(argv[i], "--state-trace") == 0 && i + 1 < argc && state_trace == NULL) {
            state_trace = argv[++i];
        } else if (strcmp(argv[i], "--models-report") == 0) {
            models_report = 1;
        } else if (strcmp(argv[i], "--start-floor") == 0 && i + 1 < argc && start_episode == 0) {
            if (!parse_floor(argv[++i], &start_episode, &start_floor))
                return usage_error();
        } else if (strcmp(argv[i], "--rooms") == 0) {
            rooms_pass = 1;
        } else if (strcmp(argv[i], "--fights") == 0) {
            fights_pass = 1;
        } else if (strcmp(argv[i], "--watchdog") == 0 && i + 1 < argc && watchdog_seconds == 0) {
            uint64_t seconds = 0;
            if (!parse_ticks(argv[++i], &seconds) || seconds > 86400u)
                return usage_error();
            watchdog_seconds = (uint32_t)seconds;
        } else if (strcmp(argv[i], "--fights-level") == 0 && i + 1 < argc && fights_level == 0) {
            uint64_t level = 0;
            if (!parse_ticks(argv[++i], &level) || level > 200)
                return usage_error();
            fights_level = (int)level;
        } else if (strcmp(argv[i], "--fights-limit") == 0 && i + 1 < argc && fights_limit == 0) {
            uint64_t limit = 0;
            if (!parse_ticks(argv[++i], &limit) || limit == 0 || limit > 1000000)
                return usage_error();
            fights_limit = (int)limit;
        } else if (strcmp(argv[i], "--fights-exit") == 0) {
            fights_exit = 1;
        } else if (strcmp(argv[i], "--virtual") == 0) {
            virtual_window = 1;
        } else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc && !size_given) {
            if (!parse_size(argv[++i], &window_width, &window_height))
                return usage_error();
            size_given = 1;
        } else if (strcmp(argv[i], "--user-dir") == 0 && i + 1 < argc && user_dir == NULL) {
            user_dir = argv[++i];
        } else if (strcmp(argv[i], "--import-disc") == 0 && i + 1 < argc && import_disc == NULL) {
            import_disc = argv[++i];
        } else if (strcmp(argv[i], "--set") == 0 && i + 1 < argc) {
            assignments[assignment_count++] = argv[++i];
        } else if (strcmp(argv[i], "--record") == 0 && i + 1 < argc && record_path == NULL) {
            record_path = argv[++i];
        } else if (strcmp(argv[i], "--replay") == 0 && i + 1 < argc && replay_path == NULL) {
            replay_path = argv[++i];
        } else if (strcmp(argv[i], "--backend") == 0 && i + 1 < argc && !gpu_backend_given) {
            const char* name = argv[++i];
            if (strcmp(name, "auto") == 0)
                gpu_backend = SL_GPU_BACKEND_AUTO;
            else if (strcmp(name, "sdlgpu") == 0)
                gpu_backend = SL_GPU_BACKEND_SDLGPU;
            else if (strcmp(name, "gl") == 0)
                gpu_backend = SL_GPU_BACKEND_GL;
            else if (strcmp(name, "gl1") == 0)
                gpu_backend = SL_GPU_BACKEND_GL1;
            else
                return usage_error();
            gpu_backend_given = 1;
        } else {
            return usage_error();
        }
    }
#if defined(__DREAMCAST__)
    if (package == NULL)
        package = "/cd/preburst.pkg";
    if (!gpu_backend_given)
        gpu_backend = SL_GPU_BACKEND_GL1;
#endif
#if !defined(__DREAMCAST__)
    if (!headless && preburst_desktop_portable_user_dir(portable_user_dir, sizeof portable_user_dir)) {
        portable_mode = 1;
        if (user_dir == NULL)
            user_dir = portable_user_dir;
    }
    if (package == NULL &&
        (headless || virtual_window || record_path != NULL || replay_path != NULL || goldens != NULL || measure ||
         state_hashes != NULL || state_trace != NULL || start_episode != 0)) {
        return usage_error();
    }
#else
    if (package == NULL)
        return usage_error();
#endif
    if (headless &&
        ((!ticks_given && replay_path == NULL) || virtual_window || size_given || (user_dir != NULL && !network)))
        return usage_error(); // a headless run ends at its limit or its recording's end; no window, no user directory
    if (display_given && goldens == NULL && !measure)
        return usage_error(); // the display is the goldens' or a measured run's
    if (headless && assignment_count != 0 && !display_given && !network)
        return usage_error(); // headless, only the goldens' display and the network bind a setting a --set can name
    if (network && (!headless || replay_path != NULL || record_path != NULL || goldens != NULL || measure))
        return usage_error(); // the network is a headless test's, whose server answers as it will, not as recorded
    if (!headless && ((input_script != NULL && record_path == NULL) || goldens != NULL || start_episode != 0))
        return usage_error(); // a script, the goldens and a start floor are the tests'; a window's script is recorded
    if (replay_path != NULL && (record_path != NULL || input_script != NULL || start_episode != 0))
        return usage_error(); // a replay starts as its recording says, and the game takes the recorded pads
    if (goldens != NULL && (record_path != NULL || replay_path != NULL))
        return usage_error(); // the goldens' runs are neither recorded nor replays
    if (rooms_pass && (start_episode == 0 || record_path != NULL || goldens != NULL))
        return usage_error(); // the rooms' pass is a start floor's, and neither recorded nor the goldens'
    if (fights_pass && (start_episode == 0 || rooms_pass || record_path != NULL || goldens != NULL))
        return usage_error(); // and so is the fights' pass, which is not the rooms'
    if (watchdog_seconds != 0 && (!headless || goldens != NULL))
        return usage_error(); // the watchdog is a headless run's, whose main thread waits for the game's
    if ((fights_level != 0 || fights_limit != 0 || fights_exit) && !fights_pass)
        return usage_error(); // a level, a limit and the way off are the fights' pass's
    if (measure && (!headless || !ticks_given || measure_from >= tick_limit || goldens != NULL || record_path != NULL ||
                    watchdog_seconds != 0))
        return usage_error(); // headless to a limit past its first measured tick, its main thread the presents'
    if ((measure_from != 0 || present_hz != 0 || pipeline_list != NULL || render_scale != 0) && !measure)
        return usage_error(); // the tick, the rate, the list and the scale are a measured run's
    if (fps_given && headless && !measure)
        return usage_error(); // the fps line counts a window's presents or a measured run's frames
    deterministic = headless || record_path != NULL || replay_path != NULL;

    {
        // The library, with the port's version and its importer's, which the log's first line and a crash report name,
        // and the port's own lines for a crash report. A window keeps its log in a file under user:logs, where a crash
        // report goes beside it; headless, where no user directory is mounted, both go to stderr.
        char package_version[64];
        sl_init_desc desc = {SL_SIZE(sl_init_desc)};
        snprintf(package_version, sizeof package_version, "%s %u", PREBURST_IMPORTER_ID, PREBURST_IMPORTER_VERSION);
        desc.app_name = "preburst_port";
        desc.app_id = "io.github.teamosp.reburst";
        desc.game_id = PREBURST_GAME_ID;
        desc.port_version = PREBURST_VERSION;
        desc.package_version = package_version;
#if defined(__DREAMCAST__)
        desc.flags = SL_INIT_NO_LOG_FILE;
#else
        desc.flags = headless ? SL_INIT_NO_LOG_FILE : 0u;
#endif
        desc.crash_fn = crash_lines;
        result = sl_init(&desc);
        if (result != SL_OK)
            return failed("sl_init", result);
    }
    if (state_hashes != NULL || state_trace != NULL) {
        // The state hashes' and the trace's files, a line a boundary or a tick, flushed as written: the port ends
        // through _Exit.
        if (state_hashes != NULL) {
            state_hashes_file = fopen(state_hashes, "w");
            if (state_hashes_file == NULL) {
                fprintf(stderr, "preburst_port: %s: %s\n", state_hashes, strerror(errno));
                return 1;
            }
            if (!preburst_distance_state_add())
                return failed("sl_state_add", SL_ERROR_INVALID_ARGUMENT);
        }
        if (state_trace != NULL) {
            const sl_state_desc nothing = {"preburst_trace", NULL, 0, hash_nothing, NULL};
            char header[sizeof state_trace_held];
            state_trace_file = fopen(state_trace, "w");
            if (state_trace_file == NULL) {
                fprintf(stderr, "preburst_port: %s: %s\n", state_trace, strerror(errno));
                return 1;
            }
            preburst_state_trace_line(header, sizeof header, 1);
            fputs(header, state_trace_file);
            fflush(state_trace_file);
            result = sl_state_add(&nothing);
            if (result != SL_OK)
                return failed("sl_state_add", result);
        }
        result = sl_state_listen(write_state, NULL);
        if (result != SL_OK)
            return failed("sl_state_listen", result);
    }
    if (!headless) {
        // The player's files before the render module, which finds the GPU sink's pipeline list in their cache; the
        // settings; then the window system, so the GPU sink's device shares its video driver.
        int code;
        result = start_fs();
        if (result != SL_OK)
            return failed("sl_fs_init", result);
#if !defined(__DREAMCAST__)
        if (package == NULL) {
            const int found =
                preburst_desktop_resolve_package(portable_mode, import_disc, !virtual_window && !deterministic,
                                                 resolved_package, sizeof resolved_package);
            if (found < 0)
                return 1;
            if (found == 0)
                return 0;
            package = resolved_package;
        }
#endif
        code = start_settings();
        if (code != 0)
            return code;
        result = sl_window_init(NULL);
        if (result != SL_OK)
            return failed("sl_window_init", result);
    } else if (display_given || network) {
        // Each --set before the window system and the render module, where a window's settings file and --sets are
        // taken, so what they decide as they start (the GPU sink's scene of rays) is what a window launched with
        // those values starts with; the goldens' display's bind registers the video settings, which take them, and
        // the port's online setting takes --network's server. Then the window system before the render module, as in
        // a window: --display's window is virtual, and shows nowhere.
        const int code = override_assignments();
        if (code != 0)
            return code;
        if (display_given) {
            result = sl_window_init(NULL);
            if (result != SL_OK)
                return failed("sl_window_init", result);
        }
    }
    {
        // The game's 640 x 480 frame (the main target's default): on the GPU sink in a window, with --goldens and with
        // --measure, and headless otherwise on the null sink. Headless, each frame is checked and hashed. The GPU
        // sink's pipeline list is --pipeline-list's headless, where start_fs comes after, and none without it. The
        // screen kit's draws go into frame meshes, a quad as 6 vertices of 24 bytes: the character maker's class text
        // draws each of its 7 lines with 40 faint copies as it fades in (TChCrTagInformationStr::render), and while one
        // class's text fades out under the next's, the page draws 10,957 quads a frame, 1.58 MB. 4 MiB holds 29,127;
        // core's default, 1 MiB, refuses them.
        sl_render_desc desc = {SL_SIZE(sl_render_desc)};
        desc.sink = headless && goldens == NULL && !measure ? SL_RENDER_SINK_NULL : SL_RENDER_SINK_GPU;
        desc.backend = gpu_backend;
        desc.flags = headless ? SL_RENDER_HASH_FRAMES : 0u;
        desc.pipeline_cache = pipeline_list;
        desc.render_scale = (uint32_t)render_scale; // 0: 1x
#if defined(__DREAMCAST__)
        // Stock 16 MB Dreamcast (8 MB PowerVR2 VRAM via KOS PvrDriver, 2 MB AICA SPU RAM): 2-slot direct-present
        // Renderer right-sized from profiled Pioneer 2 / Forest / Caves / Mines / Dragon / Character Creation peaks
        // (max ~150-350 draws, ~350 xforms, <64 KiB frame meshes) to maximize Main RAM headroom for stages.
        desc.max_frame_mesh_bytes = 64u << 10;
        desc.max_meshes = 640;
        desc.max_models = 640;
        desc.max_materials = 256;
        desc.max_textures = 768;
        desc.max_frame_meshes = 96;
        desc.max_views = 18;
        desc.max_draws = 640;
        desc.max_xforms = 768;
        desc.max_xform_refs = 2048;
        desc.max_texture_refs = 1024;
        desc.max_lights = 16;
        desc.max_light_refs = 640;
        desc.max_snaps = 8;
        desc.max_copies = 4;
        desc.max_morph_weights = 512;
#else
        desc.max_frame_mesh_bytes = 8u << 20;
        // The capacities past core's defaults, each from the fullest of the runs of the 30 floors that load (standing
        // 4,500 ticks, and 12,000 on a random walk), with room for the floors that do not load yet and for four
        // players. 4,939 meshes and 4,799 models were alive at the end of the walk of 1:7: core's 4,096 left the models
        // bound last on that walk, on 2:8's and on 2:7 without a core model, so the kit refused their draws and 2:7's
        // players could not be blended. A frame of 2:12 holds 284 frame meshes, each streak of its rain one: core's
        // 256 refused the rest. A frame of the walk of 2:5 holds 23 views: core's 16 refused the HUD's last.
        // Draws and transforms from the floors at sonar.video.draw_distance = far_plane (each of the 33 floors standing
        // 4,500 ticks, 3 late frames each): Ruins 2 (1:9) draws 6,555 a frame in 1P and 15,713 idle in 4P split-screen,
        // leaving almost no headroom at 16,384 when all four players fight, cast techniques, or open menus. 32,768
        // draws/xforms, 128 views, 2,048 frame meshes, 512 lights, and 512 snaps give clean 4P worst-case headroom.
        desc.max_meshes = 8192;
        desc.max_models = 8192;
        desc.max_frame_meshes = 2048;
        desc.max_views = 128;
        desc.max_draws = 32768;
        desc.max_xforms = 32768;
        desc.max_lights = 512;
        desc.max_snaps = 512;
#endif
        // 10 units a meter: core then gives a map's lamps 110 units of light and a glow that moves, a Foie or a
        // photon blast, 50, the radii pso-rewritten's lights use (SceneLights.hpp, defaultEmitterRadius and
        // defaultParticleLightRadius).
        desc.world_meter = 10.0f;
        // Promote compact unskinned floating companions (Mags) hovering within 1.5 m of a casting character.
        desc.companion_shadow_reach = 1.5f;
        result = sl_render_init(&desc);
        if (result != SL_OK)
            return failed("sl_render_init", result);
    }
    if (headless) {
        result = start_fs();
        if (result != SL_OK)
            return failed("sl_fs_init", result);
    }
    if (goldens != NULL) {
        result = sl_goldens_open(goldens, goldens_dir);
        if (result != SL_OK)
            return failed("sl_goldens_open", result);
        preburst_frame_goldens();
    }
    if (measure) {
        // A median from every frame: at most one a tick. --present-hz's rate, {n, 1}, else {0, 0}: each frame
        // presented once. It returns once the list's pipelines are made.
        sl_measure_desc desc;
        memset(&desc, 0, sizeof desc);
        desc.max_frames = tick_limit < UINT32_MAX ? (uint32_t)tick_limit : UINT32_MAX;
        desc.present_rate.num = present_hz;
        desc.present_rate.den = present_hz != 0 ? 1u : 0u;
        result = sl_measure_open(&desc);
        if (result != SL_OK)
            return failed("sl_measure_open", result);
        preburst_frame_on_submit(measure_frame);
    }
    if (display_given) {
        // The goldens' or measured run's display, whose bind registers the video settings: each --set, taken above,
        // overrides one for the run, and the main target follows the display through them, as it follows a player's
        // window. No settings file is read and none is written. The --sets are checked once the card's bind has
        // registered its settings too.
        result = measure ? sl_measure_display(display_width, display_height)
                         : sl_goldens_display(display_width, display_height);
        if (result != SL_OK)
            return failed(measure ? "sl_measure_display" : "sl_goldens_display", result);
    }
    preburst_texture_check(check_texels);
    preburst_model_check(check_models);
    {
        sl_mount_desc desc = {SL_SIZE(sl_mount_desc)};
        sl_mount mount;
        desc.name = "game";
        desc.host_path = package;
        desc.flags = SL_MOUNT_PACKAGE | SL_MOUNT_CASE_INSENSITIVE;
        desc.importer = PREBURST_IMPORTER_ID;
        desc.importer_version = PREBURST_IMPORTER_VERSION;
        result = sl_fs_mount(&desc, &mount);
        if (result == SL_ERROR_VERSION_MISMATCH) {
            fprintf(stderr, "preburst_port: %s is from another version of the importer; run ./preburst import again\n",
                    package);
            return 1;
        }
        if (result != SL_OK) {
            fprintf(stderr, "preburst_port: %s: %s\n", package, sl_result_string(result));
            return 1;
        }
        if (!headless && !deterministic)
            (void)sl_mods_scan();
        preburst_load_dol_assets();
    }
    // The port's setting, port.skip_logos (seam/logos.cpp), with the settings file's value or a --set over it, before a
    // device script, whose set steps may name it, and before a replay puts the recorded settings in effect.
    result = (sl_result)preburst_logo_skip_register();
    if (result != SL_OK)
        return failed("sl_settings_register", result);
    // And port.online.server (seam/online.cpp), the server the game's online path reaches in place of Sega's.
    result = (sl_result)preburst_online_register();
    if (result != SL_OK)
        return failed("sl_settings_register", result);
    // Optional modern right-stick camera and single main mouse toggle (seam/camera_mouse.cpp).
    result = (sl_result)preburst_controls_register();
    if (result != SL_OK)
        return failed("sl_settings_register", result);
    // The card in each slot, registered before a device script or replay loads so set steps and replays can name
    // kit.card.slot_a and kit.card.slot_b: card-a in slot A and none in B unless settings or a script name others.
    result = sl_memcard_settings_bind("card-a", NULL);
    if (result != SL_OK)
        return failed("sl_memcard_settings_bind", result);
    {
        // Input's four GameCube ports, the GameCube profile with its default bindings: the keyboard on port 0, each
        // gamepad on the first free one, as the window's pump reports them. Headless, no device connects but a device
        // script's, whose steps are all queued at its load, so input then has room for 65536 events. A window's script
        // loads once the window's settings are registered.
        sl_input_desc desc = {SL_SIZE(sl_input_desc)};
        desc.event_capacity = input_script != NULL ? 1u << 16 : 0u;
        result = sl_input_init(&desc);
        if (result != SL_OK)
            return failed("sl_input_init", result);
        if (input_script != NULL && headless) {
            const int code = load_input_script();
            if (code != 0)
                return code;
        }
    }
    {
        // The cards' store, and a replay's start on it, before os starts with the recorded settings.
        int code = start_cards();
        if (code == 0 && replay_path != NULL)
            code = start_replay();
        if (code != 0)
            return code;
    }
    {
        // A replay starts at its recording's calendar. Else headless: 2001-12-14 12:00:00.000, a Friday, the year's
        // 348th day; and a window: the host's clock, which a recorded window reads once, at the start. Time is virtual
        // in every run but the player's own window.
        sl_os_calendar start;
        sl_os_desc desc = {SL_SIZE(sl_os_desc)};
        memset(&start, 0, sizeof start);
        start.year = 2001;
        start.month = 12;
        start.day = 14;
        start.hour = 12;
        start.weekday = 5;
        start.year_day = 347;
        desc.deterministic = deterministic;
        if (replay_path != NULL && replay_info.has_calendar)
            desc.start_calendar = &replay_info.calendar;
        else if (headless)
            desc.start_calendar = &start;
        result = sl_os_start(&desc);
        if (result != SL_OK)
            return failed("sl_os_start", result);
    }
    if (display_given || network) {
        const int code = check_assignments(); // every setting --set can name headless is registered now
        if (code != 0)
            return code;
    }
    result = start_audio();
    if (result != SL_OK)
        return failed("sl_audio_init", result);
    if (!headless) {
        // The window, whose pump adds the host's keyboard and gamepads to input, where the player left it unless
        // --size or --virtual asks otherwise; then its mode, pacing and limiter, the volume and the rumble strength as
        // the settings hold them, the overlay, and a recorded window's device script.
        sl_window_desc desc = {SL_SIZE(sl_window_desc)};
        int code;
        desc.title = "pre:burst";
#if defined(__DREAMCAST__)
        desc.width = size_given ? window_width : 640;
        desc.height = size_given ? window_height : 480;
#else
        desc.width = size_given ? window_width : 1280;
        desc.height = size_given ? window_height : 960;
#endif
        desc.pacing = SL_WINDOW_PACING_VSYNC;
        if (virtual_window)
            desc.flags |= SL_WINDOW_VIRTUAL; // nothing on the desktop
        else if (!size_given)
            desc.flags |= SL_WINDOW_REMEMBER;
        shown = sl_window_create(&desc);
        if (shown.id == 0)
            return failed("sl_window_create", SL_ERROR_UNSUPPORTED);
#if !defined(__DREAMCAST__)
        if (!virtual_window)
            preburst_desktop_set_icon(shown);
#endif
        result = sl_window_settings_bind(shown);
        if (result != SL_OK)
            return failed("sl_window_settings_bind", result);
        result = sl_audio_settings_bind();
        if (result != SL_OK)
            return failed("sl_audio_settings_bind", result);
        result = sl_input_settings_bind();
        if (result != SL_OK)
            return failed("sl_input_settings_bind", result);
        code = check_assignments(); // every setting --set can name is registered now
        if (code == 0)
            code = start_overlay();
        if (code == 0 && input_script != NULL)
            code = load_input_script();
        if (code != 0)
            return code;
    }
    {
        // The SDK's set-up for its init functions, which the game calls: main memory, the disc and the cards' store.
        // Then NewSyX for MusyX 2.0 audio (native core voices/effects on desktop; aux-RAM + VFS streaming, 32 voices,
        // and no aux effects on Dreamcast).
        sl_dolphin_sdk_desc sdk = {SL_SIZE(sl_dolphin_sdk_desc)};
        sl_newsyx_desc newsyx = {SL_SIZE(sl_newsyx_desc)};
#if defined(__DREAMCAST__)
        {
            const uintptr_t cur_brk = (uintptr_t)sbrk(0);
            const uintptr_t mem_top = (uintptr_t)_arch_mem_top;
            const struct mallinfo mi = mallinfo();
            const size_t free_top = mem_top > cur_brk ? (size_t)(mem_top - cur_brk) : 0u;
            // Stock 16 MB Dreamcast spec (16 MB Main RAM, 8 MB PowerVR2 VRAM, 2 MB AICA Sound RAM):
            //   - 3.0 MiB dedicated coalescing large-block arena (OSAllocFromHeap >= 64 KiB) keeps permanent large
            //     allocations (~1.74 MiB) plus heavy stage loads (711 KiB Forest 1, 964 KiB Mines 1, Caves, Ruins,
            //     Seabed, bosses) coalescing cleanly across area transitions without small objects or C++ allocations
            //     fragmenting them, while leaving ~5.4 MiB of C heap for smaller allocations, sonarlib, and spillover.
            //   - Dreamcast only has 2 MiB of physical AICA Sound RAM (unlike GameCube's 16 MiB ARAM): kits/newsyx
            //     claims ~1.4-1.5 MiB of AICA Sound RAM for hot SFX + streams overflow from VFS, while Dolphin SDK
            //     maps GameCube's 16 MiB virtual AR* address space via VFS windows + lazy 16 KiB pages (0 KiB upfront).
            const size_t main_budget = 2816u * 1024u;
            const size_t aram_budget = 16u * 1024u * 1024u;
            fprintf(stderr,
                    "preburst_port: dreamcast ram top=0x%lx brk=0x%lx free_top=%u KiB mallfree=%u KiB -> hybrid heap "
                    "(arena=%u KiB) tiered_aram=%u KiB\n",
                    (unsigned long)mem_top, (unsigned long)cur_brk, (unsigned)(free_top >> 10),
                    (unsigned)((size_t)mi.fordblks >> 10), (unsigned)(main_budget >> 10),
                    (unsigned)(aram_budget >> 10));
            sdk.main_memory_size = (uint32_t)main_budget;
            sdk.aram_size = (uint32_t)aram_budget;
        }
#else
        sdk.main_memory_size = PREBURST_MAIN_MEMORY;
        sdk.aram_size = PREBURST_ARAM_MEMORY;
#endif
        sdk.disc = "game:";
        sdk.card_store = card_store;
        result = sl_dolphin_sdk_init(&sdk);
        if (result != SL_OK)
            return failed("sl_dolphin_sdk_init", result);
#if defined(__DREAMCAST__)
        sl_dolphin_sdk_set_oom_reclaim(preburst_models_reclaim_ram, NULL);
#endif
        if (!headless && !deterministic && !virtual_window) {
            preburst_keyboard_init();
            preburst_mouse_init(shown.id);
        }
#if defined(__DREAMCAST__)
        newsyx.flags = SL_NEWSYX_NO_AUX | SL_NEWSYX_USE_AUX_RAM;
        newsyx.max_voices = 32;
        newsyx.max_studios = 1;
#endif
        result = sl_newsyx_init(&newsyx);
        if (result != SL_OK)
            return failed("sl_newsyx_init", result);
    }
    {
        // The broadband adapter, which kits/avetcp stands in for on the host's network, in a window and in a
        // --network run, whose network is live though its time is virtual. In another deterministic run, headless,
        // recorded or a replay, and on a host without sockets, the game finds no adapter, as on a console without one.
        uint32_t type = PREBURST_EXI_NONE;
        if (!deterministic || network) {
            sl_net_desc net = {SL_SIZE(sl_net_desc)};
            sl_avetcp_desc avetcp = {SL_SIZE(sl_avetcp_desc)};
            net.flags = network ? SL_NET_INIT_LIVE : 0u;
#if defined(__DREAMCAST__)
            net.max_sockets = 16;
            net.max_lookups = 4;
#endif
            avetcp.net = &net;
            result = sl_avetcp_init(&avetcp);
            if (result == SL_OK)
                type = PREBURST_EXI_BROADBAND;
            else if (result == SL_ERROR_UNSUPPORTED)
                fputs("preburst_port: the host has no network for the broadband adapter; the game finds none\n",
                      stderr);
            else
                return failed("sl_avetcp_init", result);
        }
        result = sl_dolphin_sdk_set_exi_type(0, 2, &type);
        if (result != SL_OK)
            return failed("sl_dolphin_sdk_set_exi_type", result);
    }
    if (start_episode != 0)
        preburst_floor_start(start_episode, start_floor);
    if (rooms_pass)
        preburst_floor_rooms();
    if (fights_pass)
        preburst_floor_fights(fights_level, fights_limit);
    if (fights_exit)
        preburst_floor_fights_exit();
    if (record_path != NULL) {
        const int code = start_record();
        if (code != 0)
            return code;
    }
    if (!headless && !settings_broken) {
        // The settings saved as the player changes them, on sonarlib's thread, and only when the file would change:
        // a run that changes nothing leaves the player's text as it is.
        result = sl_settings_autosave(NULL, PREBURST_SETTINGS_SETTLE_NS);
        if (result != SL_OK)
            return failed("sl_settings_autosave", result);
    }
    {
        // The game's main on a game thread of its own, at the default priority and stack.
        sl_os_thread_desc desc = {SL_SIZE(sl_os_thread_desc)};
        sl_os_thread game;
        desc.entry = game_main;
        desc.name = "main";
#if defined(__DREAMCAST__)
        // Deep PSO call chains (main_loop -> CARDCreate -> DreamcastVmuStorage -> KOS VMU DMA) need >32 KiB stack.
        desc.stack_size = 64u * 1024u;
#endif
        game = sl_os_thread_create(&desc);
        if (game.id == 0)
            return failed("sl_os_thread_create", SL_ERROR_OUT_OF_MEMORY);
        preburst_coop_set_windowed(!headless ? 1 : 0);
        result = sl_os_thread_start(game);
        if (result != SL_OK)
            return failed("sl_os_thread_start", result);
        if (!headless) {
            end_run(present(shown)); // the game's thread never returns
        }
        if (goldens != NULL)
            serve();
        if (measure) {
            // Presents each frame handed over until the game's thread stops the run at its limit (watch_run).
            result = sl_measure_serve();
            if (result != SL_OK)
                exit_run(failed("sl_measure_serve", result));
        }
        if (watchdog_seconds != 0)
            watch_ticks(); // never returns
        // "main" never returns: the limit, or a recording's end, ends the run (watch_run).
        (void)sl_os_thread_join(game, NULL);
    }
    return 1;
}
