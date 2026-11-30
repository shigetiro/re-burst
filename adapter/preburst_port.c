// SPDX-License-Identifier: GPL-3.0-or-later
// preburst_port --package <file> --headless --ticks <n> [--input-script <script>]
//          [--goldens <scenes> <dir> [--display <width>x<height> [--set <key>=<value>]...]] [--check-texels]
//          [--models-report] [--start-floor <episode>:<floor>]
// preburst_port --package <file> [--ticks <n>] [--virtual] [--user-dir <dir>] [--set <key>=<value>]... [--check-texels]
//          [--models-report]
//
// Phantasy Star Online Episode I & II Plus on sonarlib: the program's main, and the only file of it that is not the
// game's, a seam's or an override's (docs/architecture.md, The adapter). It starts sonarlib in the order Animal
// Crossing's port does, mounts the package `./preburst import` wrote as game:, sets up the kits the game's SDK, MusyX
// and AVE-TCP calls run on, and creates the game thread "main", which starts the runtime and runs the game's main
// (seam/boot.cpp), which never returns.
//
// - The player's window, the default: in real time, on the GPU sink, with the game's pads on the keyboard and
//   gamepads, its sound on the audio device and its network on the host's. The main thread presents until the window
//   is closed, or until --ticks's limit when it is given. It mounts the player's user directories, or every one under
//   --user-dir's directory, keeps the settings in config:settings.toml with each --set over them for the run, and
//   shows sonarlib's overlay on F1. Its log is also a file, user:logs/log-<time>-<process>.log, the last five runs'
//   kept, and a crash report is written beside it (sonarlib's docs/logging.md). --virtual makes the window virtual
//   (SL_WINDOW_VIRTUAL): it opens nothing on the desktop, and presents as a shown one, for the tests.
// - --headless: deterministic, on the null sinks, each frame hashed, with no network and no user directory, so its
//   log and a crash report go to stderr only. It needs --ticks: the run ends at the retrace where the runtime has
//   begun the limit's ticks. No device connects, unless --input-script loads a device script
//   (sonar/dev/input_script.h), whose devices reach the game's pads through input's GameCube profile at the retraces
//   it gives, as a player's would.
// - --goldens, headless: the same run, but on the GPU sink with no window, writing the frames the scenes file names
//   into the directory (sonar/dev/goldens.h). Each frame's keys are `phase`, the main loop's phase it was drawn in,
//   and `frame`, its number from 1 (seam/frame.c). The main thread serves the captures until every scene is written,
//   prints "preburst_port: goldens scenes <S>", the scenes written, and the run ends, exit 0. When the limit comes
//   first, the captures stop, the log names the scenes left, and the run ends, exit 1.
// - --display, with --goldens: the goldens' display, of that size in pixels, a virtual window the goldens make and
//   bind to the video settings (sl_goldens_display), so the frames are those a player's window of that shape shows,
//   with the columns a wider display adds. Each --set overrides a setting for the run; no settings file is read.
// - --check-texels, in any run: each texture the game draws has its texels hashed again at each bind, and a bind whose
//   texels changed without the seam hearing of it counts as stale (preburst_seam.h, preburst_texture_check).
// - --models-report, in any run: after the lines below, the compiled models' counts, "preburst_models:" lines, with
//   the files each relocator missed and the models drawn unbound (preburst_seam.h, preburst_models_print), then the
//   chunk draws' counts, "preburst_chunk:" lines (preburst_chunk_print).
// - --start-floor, headless, for the tests: once the menus have opened Pioneer 2 of episode 1 or 2, the game is asked
//   for floor 0 to 17 of that episode as its quests' go_floor opcode asks, and loads it as its teleporter does
//   (preburst_seam.h, The floors). Without it nothing is asked.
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
// "preburst_view: scenes <S> after_screen <A> tiles <T> refused <R> cuts <C> gx_draws <G>": the scene's views the
// frames took, those of them opened after a screen draw in their frame, a split screen's tiles, the views core refused,
// the frames begun in a new phase, and the 3D draws GX's stubs counted (preburst_seam.h, The scene's view). Then
// "preburst_screen: left <L> right <R> edges <E> over <O>": of the screen's draws the kit took, those anchored against
// the display's left edge and its right, those whose content reaches the frame's edges and those drawn over the scene
// (preburst_seam.h, preburst_draw_anchor and preburst_draw_kind), which a run with --goldens prints too, after its
// goldens line. Then "preburst_lights: inits <I> loads <L> changed <C> held <H> between <B> values <V> fogs <F> fog_set
// <S> ranges <R> colors <K> draws <D> lights <N> refused <X>": the calls of GXInitLight*, of GXLoadLightObjImm and
// those of them that changed their slot, the frames' slots drawn with one light, those drawn with more and the lights
// those were drawn with, the calls of GXSetFog, those that changed the fog, the calls of GXSetFogRangeAdj, and those of
// GXSetChanAmbColor and GXSetChanMatColor (preburst_seam.h, preburst_gx_light_counts); then the draws on the kits that
// took the lights, the frames' lights they made and those refused (preburst_lights_counts). Then "preburst_strip:
// particle <P> trail <T> line <L> fan <F> stubs <S> dropped <X> refused <R> untextured <U>": the game's 3D strips drawn
// as frame meshes, by family, those left on GX's stubs for their two TEV stages, those dropped, those core refused and
// those drawn untextured (preburst_seam.h, The game's 3D strips). Then "preburst_player: <x> <y> <z>", where the game's
// player in slot 0 stands, to two decimals, or "preburst_player: -" with none (preburst_seam.h, The players). Then
// "preburst_gx_census: leaks <L> viewport <calls>/<changes>/<leaks> ...": the census of GX's state stubs by family,
// the calls of GX's stubs of the family, those that set another value than the draws' state held, and those a draw on
// the seams read before it was set again, and the leaks of every family together (preburst_seam.h, The census of GX's
// state); --models-report adds a "preburst_gx_census_caller:" line for each caller and family. Then "preburst_floor:
// <episode>:<floor> area <a> asked <t> arrived <t> tick <t>": the episode the menus chose and the floor the game stands
// on, its area, and the game's updates since boot at --start-floor's ask, at the first update on its floor loaded, "-"
// for none, and at the end (preburst_seam.h, The floors). A headless run without --goldens then prints the card in slot
// A, which is in memory headless, as "preburst_card: <name> <bytes> <time> <hash>...": each of its files in directory
// order, by its name, its bytes, the time of its last change as the card keeps it (seconds since 2000), and an FNV-1a
// hash of its bytes as 16 hex digits; "preburst_card: -" for an empty card, and "preburst_card: busy" when a call of
// the game's on the slot is still pending. The process exits 0, or 1 when a submitted frame had a problem, the card
// could not be read or a call failed, or 2 on a usage error.
//
// The log's first line names the port's version, the checkout's commit with "+" for changes not committed
// (cmake/version.cmake), and the importer's, "preburst <version>". A crash report (sonarlib's docs/logging.md) names
// both, the functions on the crashed thread's stack, the log's last lines and the settings, and ends with the port's
// own lines under "port:": "run: <headless or window>, ticks <T>", "phase: <P>", the main loop's phase entered last,
// and "floor: <episode>:<floor> area <a> asked <t> arrived <t> tick <t>", as the run's "preburst_floor:" line with -1
// for "-" (crash_lines). The game stops this way, by an abort, when it opens a file of the disc the package leaves out
// for a later step: the line before the report names the file and the step (README.md, Importing the disc).
#include "preburst_seam.h"
#include "preburst_version.h"

#include <sonar/audio.h>
#include <sonar/dev/audio.h>
#include <sonar/dev/goldens.h>
#include <sonar/dev/input_script.h>
#include <sonar/fs.h>
#include <sonar/input.h>
#include <sonar/kit/avetcp/avetcp.h>
#include <sonar/kit/card/card.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/kit/musyx/musyx.h>
#include <sonar/os.h>
#include <sonar/render.h>
#include <sonar/runtime.h>
#include <sonar/settings.h>
#include <sonar/sonar.h>
#include <sonar/ui.h>
#include <sonar/window.h>

#include <errno.h>
#include <inttypes.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The disc's game ID: the game's code, P O E, and Sega's maker code, 8P. Sonarlib's texture packs are in a folder of
// that name (sonarlib's docs/rendering.md, Texture replacement).
#define PREBURST_GAME_ID "GPOE8P"
// The importer that writes the package (importer/), by its ID and version: the mount refuses a package another version
// wrote.
#define PREBURST_IMPORTER_ID "preburst"
#define PREBURST_IMPORTER_VERSION 2u
// The console's main memory for the game: the SDK kit's largest, as the game's structures take more room at the
// host's sizes than at the console's.
#define PREBURST_MAIN_MEMORY (64u * 1024u * 1024u)
// The audio interface's frames, as MusyX's hardware layer ran them (sonar/kit/musyx/musyx.h): 160 samples at the
// console's 32,029 Hz, 5 ms. The voices: the most the kit sorts, as its own audio start asks for, past the 255 that
// sndInit's 8-bit count allows; the game asks for 48.
#define PREBURST_AUDIO_RATE 32029u
#define PREBURST_AUDIO_FRAME 160u
#define PREBURST_AUDIO_VOICES 256u
// EXI channel 0, device 2's type, which the game reads for the broadband adapter: the adapter's, which kits/avetcp
// stands in for, or the type a game takes for no adapter.
#define PREBURST_EXI_BROADBAND 0x04020200u
#define PREBURST_EXI_NONE 0xFFFFFFFFu

static int headless;             // --headless
static int ticks_given;          // --ticks
static uint64_t tick_limit;      // and its limit
static const char* input_script; // --input-script
static const char* goldens;      // --goldens's scenes file
static const char* goldens_dir;  // and its directory
static int display_given;        // --display: the goldens' display
static uint32_t display_width;   // and its size in pixels
static uint32_t display_height;
static int check_texels;            // --check-texels
static int models_report;           // --models-report
static int start_episode;           // --start-floor's episode, 1 or 2, or 0 for none
static int start_floor;             // and its floor, 0 to 17
static int virtual_window;          // --virtual
static const char* user_dir;        // --user-dir
static const char** assignments;    // each --set's key=value, in order
static int assignment_count;        // and how many
static char settings_path[4096];    // the settings file's host path
static char user_path[4096];        // and user:'s
static int settings_broken;         // the file did not load, so it is never saved
static atomic_int settings_changed; // a setting's value in effect changed since the last save

static int usage_error(void) {
    fputs("usage: preburst_port --package <file> [--headless --ticks <n> [--input-script <script>]\n"
          "                                  [--goldens <scenes> <dir>\n"
          "                                   [--display <width>x<height> [--set <key>=<value>]...]]\n"
          "                                 | [--ticks <n>] [--virtual] [--user-dir <dir>] [--set <key>=<value>]...]\n"
          "                                [--check-texels] [--models-report] [--start-floor <episode>:<floor>]\n",
          stderr);
    return 2;
}

static int failed(const char* call, sl_result result) {
    fprintf(stderr, "preburst_port: %s: %s\n", call, sl_result_string(result));
    return 1;
}

// Ends the process with `code`, as every run does once the game's thread runs, since that thread never returns: what
// stdout, stderr and a window's log file still hold is written first.
static _Noreturn void end_run(int code) {
    fflush(stdout);
    fflush(stderr);
    sl_log_flush();
    _Exit(code);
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
// the runtime began, the main loop's phase the game entered last, -1 before the first, and the floor as the run's
// "preburst_floor:" line gives it, with -1 for no tick. It runs in the crash handler, so it makes no call but
// info->write and reads of a moment's values; those read through the game's own data come last, so a crash in one
// leaves the lines before it in the report.
static void crash_lines(void* user, const sl_crash_info* info) {
    char line[192];
    size_t length;
    preburst_floor_state floor;
    (void)user;
    length = crash_text(line, 0, sizeof line, headless ? "run: headless, ticks " : "run: window, ticks ");
    length = crash_number(line, length, sizeof line, (int64_t)sl_tick_count());
    length = crash_text(line, length, sizeof line, "\nphase: ");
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

// --input-script's device script, read whole and loaded on the main thread before the game thread starts the runtime.
// A file that cannot be read, or a line the library refuses, is printed with why. Returns 0, or main's exit code.
static int load_input_script(void) {
    sl_input_script_desc desc;
    sl_input_script_error error;
    FILE* file = fopen(input_script, "rb");
    char* text = NULL;
    long length = -1;
    sl_result result;
    if (file != NULL && fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) >= 0 && fseek(file, 0, SEEK_SET) == 0) {
        text = malloc(length != 0 ? (size_t)length : 1u);
        if (text != NULL && fread(text, 1, (size_t)length, file) != (size_t)length) {
            free(text);
            text = NULL;
        }
    }
    if (file != NULL)
        fclose(file);
    if (text == NULL) {
        fprintf(stderr, "preburst_port: %s: cannot be read\n", input_script);
        return 1;
    }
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
    printf("preburst_screen: left %" PRIu64 " right %" PRIu64 " edges %" PRIu64 " over %" PRIu64 "\n", screen.left,
           screen.right, screen.edges, screen.over);
}

// Prints the run's line (the file's head) and returns the exit code: 1 when a submitted frame had a problem, which the
// render module logged, else 0. Any thread: the game thread's retrace headless, the main thread in a window.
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
           " cuts %" PRIu64 " gx_draws %" PRIu64 "\n",
           view.scenes, view.after_screen, view.tiles, view.refused, view.cuts, preburst_gx_draws());
    report_screen();
    preburst_gx_light_counts lights;
    preburst_gx_light_get_counts(&lights);
    preburst_lights_counts taken;
    preburst_lights_get_counts(&taken);
    printf("preburst_lights: inits %" PRIu64 " loads %" PRIu64 " changed %" PRIu64 " held %" PRIu64 " between %" PRIu64
           " values %" PRIu64 " fogs %" PRIu64 " fog_set %" PRIu64 " ranges %" PRIu64 " colors %" PRIu64
           " draws %" PRIu64 " lights %" PRIu64 " refused %" PRIu64 "\n",
           lights.inits, lights.loads, lights.changed, lights.held, lights.between, lights.values, lights.fogs,
           lights.fog_set, lights.ranges, lights.colors, taken.draws, taken.lights, taken.refused);
    preburst_strip_counts strip;
    preburst_strip_get_counts(&strip);
    printf("preburst_strip: particle %" PRIu64 " trail %" PRIu64 " line %" PRIu64 " fan %" PRIu64 " stubs %" PRIu64
           " dropped %" PRIu64 " refused %" PRIu64 " untextured %" PRIu64 "\n",
           strip.particle, strip.trail, strip.line, strip.fan, strip.stubs, strip.dropped, strip.refused,
           strip.untextured);
    float position[3];
    if (preburst_player_position(0, position))
        printf("preburst_player: %.2f %.2f %.2f\n", (double)position[0], (double)position[1], (double)position[2]);
    else
        puts("preburst_player: -");
    preburst_gx_census_counts census;
    preburst_gx_census_get_counts(&census);
    uint64_t leaks = 0;
    for (uint32_t f = 0; f < PREBURST_GX_CENSUS_FAMILIES; f++)
        leaks += census.leaks[f];
    printf("preburst_gx_census: leaks %" PRIu64, leaks);
    for (uint32_t f = 0; f < PREBURST_GX_CENSUS_FAMILIES; f++)
        printf(" %s %" PRIu64 "/%" PRIu64 "/%" PRIu64, preburst_gx_census_family(f), census.calls[f], census.changes[f],
               census.leaks[f]);
    putchar('\n');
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
    fflush(stdout);
    if (models_report) {
        preburst_models_print();
        preburst_chunk_print();
        preburst_gx_census_print();
    }
    if (stats.frames_invalid == 0)
        return 0;
    fprintf(stderr, "preburst_port: %" PRIu64 " of the frames had problems, which the log names\n",
            stats.frames_invalid);
    return 1;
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
    return 0;
}

// Headless, at each retrace: ends the run once the runtime has begun the limit's ticks. With --goldens, stops the
// captures there instead, once, and the main thread ends the run (serve).
static void stop_at_limit(void* user, uint64_t retrace) {
    static int stopped;
    (void)user;
    (void)retrace;
    if (sl_tick_count() < tick_limit)
        return;
    if (goldens == NULL) {
        const int code = report();
        end_run(report_card() | code);
    }
    if (!stopped) {
        stopped = 1;
        sl_goldens_stop(); // serve names the scenes left
    }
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

// The game thread "main": the runtime, at fixed ticks at the video rate, NTSC (the rates' zeros), deterministic
// headless, then the game's main, which the console's reset ends (preburst_seam.h, preburst_game_run).
static void* game_main(void* arg) {
    sl_runtime_desc desc = {SL_SIZE(sl_runtime_desc)};
    sl_result result;
    (void)arg;
    desc.tick_mode = SL_TICK_FIXED;
    desc.deterministic = headless;
    result = sl_runtime_start(&desc);
    if (result != SL_OK)
        end_run(failed("sl_runtime_start", result));
    if (headless) {
        result = sl_retrace_add_callback(stop_at_limit, NULL);
        if (result != SL_OK)
            end_run(failed("sl_retrace_add_callback", result));
    }
    preburst_game_run();
    fputs("preburst_port: the game's main returned: the console's reset failed\n", stderr);
    end_run(1);
}

// The audio interface's frame: MusyX's hardware layer, in the frame callback's context (sl_musyx_frame).
static void audio_frame(void* user, uint64_t frame) {
    (void)user;
    (void)frame;
    sl_musyx_frame();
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

// Marks the settings changed, on whichever thread applied the change: the main loop saves them. A setting never
// written to the file (SL_SETTING_TRANSIENT) changes nothing there, as the video preset does when it follows a --set
// of one of its settings, so it marks nothing.
static void settings_changed_watch(void* user, sl_setting setting) {
    sl_setting_info info = {SL_SIZE(sl_setting_info)};
    (void)user;
    if (sl_settings_get_info(setting, &info) == SL_OK && (info.flags & SL_SETTING_TRANSIENT) != 0)
        return;
    atomic_store(&settings_changed, 1);
}

// Writes the settings file when a setting changed since the last save, unless the file did not load, so a run that
// changes nothing leaves the player's text as it is. A failure is printed and the run goes on. Main thread.
static void save_settings(void) {
    sl_result result;
    if (settings_broken || !atomic_load(&settings_changed))
        return;
    atomic_store(&settings_changed, 0);
    result = sl_settings_save_file(NULL);
    if (result != SL_OK)
        fprintf(stderr, "preburst_port: cannot save the settings: %s\n", sl_result_string(result));
}

// A window mounts user: and config:, the player's directories or every one under --user-dir's, for the settings file,
// and the GPU sink keeps its pipeline list in their cache. Headless mounts none, so the run reads and writes nothing
// of the player's.
static sl_result start_fs(void) {
    sl_fs_desc desc = {SL_SIZE(sl_fs_desc)};
    if (headless) {
        desc.app_name = "preburst_port";
        desc.flags = SL_FS_INIT_NO_USER_MOUNT;
    } else {
        desc.org_name = "sonarlib";
        desc.app_name = "preburst";
        desc.user_root = user_dir;
    }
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
// over it for the run, watches the settings to save them, and binds os's system settings before os starts, so the game
// boots with the stored ones. A file that does not load is left as it is: the run goes on at the defaults and never
// saves it. Returns 0, or main's exit code.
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
    result = sl_settings_add_watch(settings_changed_watch, NULL);
    if (result != SL_OK)
        return failed("sl_settings_add_watch", result);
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
// the controls as input's GameCube profile binds them by default, and the files' host paths. Returns 0, or main's exit
// code.
static int start_overlay(void) {
    static char settings_line[sizeof settings_path + 32];
    static char user_line[sizeof user_path + 32];
    sl_ui_item items[12];
    sl_ui_page_desc page = {SL_SIZE(sl_ui_page_desc)};
    uint32_t count = 0;
    sl_result result;
    snprintf(settings_line, sizeof settings_line, "Settings file: %s", settings_path);
    snprintf(user_line, sizeof user_line, "User directory: %s", user_path);
    items[count].type = SL_UI_ITEM_SECTION;
    items[count++].text = "Controls";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "The keyboard is controller 1. Each gamepad takes the next free controller.";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "W A S D: control stick. I J K L: C-stick.";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "Space: A. Left Shift: B. E: X. Q: Y. R: Z. Return: Start.";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "Arrow keys: D-pad. 1 and 3: L and R.";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "F1: shows or hides this overlay.";
    items[count].type = SL_UI_ITEM_TEXT;
    items[count++].text = "F11 or Alt+Enter: switches between a window and fullscreen.";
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
    return 0;
}

// A window's main loop: presents the latest submitted frame at the window's alpha for the image's presentation time,
// with the overlay over it, until the window is closed or, with --ticks, the runtime has begun the limit's ticks. The
// pump updates input. The settings are saved when they changed, while the overlay is hidden and at the end. Returns the
// exit code, after the run's line.
static int present(sl_window shown) {
    uint64_t last = 0;
    for (;;) {
        sl_window_info info = {SL_SIZE(sl_window_info)};
        sl_ui_frame_desc overlay = {SL_SIZE(sl_ui_frame_desc)};
        uint64_t now;
        float alpha;
        (void)sl_window_pump();
        if (sl_window_quit_requested() || (sl_window_get_info(shown, &info) == SL_OK && info.close_requested))
            break;
        if (ticks_given && sl_tick_count() >= tick_limit)
            break;
        now = sl_window_frame_begin(shown);
        alpha = sl_window_alpha(shown, now);
        // SL_ERROR_NOT_FOUND until the game submits its first frame.
        (void)sl_render_present(alpha);
        overlay.delta_seconds = last != 0 && now > last ? (float)((double)(now - last) * 1e-9) : 0.0f;
        overlay.window = shown; // the window's size and pixel density
        (void)sl_ui_frame(&overlay);
        last = now;
        (void)sl_window_present(shown, alpha);
        if (!sl_ui_is_visible())
            save_settings();
    }
    save_settings();
    return report();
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
        } else if (strcmp(argv[i], "--check-texels") == 0) {
            check_texels = 1;
        } else if (strcmp(argv[i], "--models-report") == 0) {
            models_report = 1;
        } else if (strcmp(argv[i], "--start-floor") == 0 && i + 1 < argc && start_episode == 0) {
            if (!parse_floor(argv[++i], &start_episode, &start_floor))
                return usage_error();
        } else if (strcmp(argv[i], "--virtual") == 0) {
            virtual_window = 1;
        } else if (strcmp(argv[i], "--user-dir") == 0 && i + 1 < argc && user_dir == NULL) {
            user_dir = argv[++i];
        } else if (strcmp(argv[i], "--set") == 0 && i + 1 < argc) {
            assignments[assignment_count++] = argv[++i];
        } else {
            return usage_error();
        }
    }
    if (package == NULL)
        return usage_error();
    if (headless && (!ticks_given || virtual_window || user_dir != NULL))
        return usage_error(); // a headless run ends at its limit, and has no window or user directory
    if (display_given && goldens == NULL)
        return usage_error(); // the display is the goldens'
    if (headless && assignment_count != 0 && !display_given)
        return usage_error(); // headless, only the goldens' display binds a setting a --set can name
    if (!headless && (input_script != NULL || goldens != NULL || start_episode != 0))
        return usage_error(); // a script, the goldens and a start floor are the tests'; a window's is step 18's replay

    {
        // The library, with the port's version and its importer's, which the log's first line and a crash report name,
        // and the port's own lines for a crash report. A window keeps its log in a file under user:logs, where a crash
        // report goes beside it; headless, where no user directory is mounted, both go to stderr.
        char package_version[64];
        sl_init_desc desc = {SL_SIZE(sl_init_desc)};
        snprintf(package_version, sizeof package_version, "%s %u", PREBURST_IMPORTER_ID, PREBURST_IMPORTER_VERSION);
        desc.app_name = "preburst_port";
        desc.game_id = PREBURST_GAME_ID;
        desc.port_version = PREBURST_VERSION;
        desc.package_version = package_version;
        desc.flags = headless ? SL_INIT_NO_LOG_FILE : 0u;
        desc.crash_fn = crash_lines;
        result = sl_init(&desc);
        if (result != SL_OK)
            return failed("sl_init", result);
    }
    if (!headless) {
        // The player's files before the render module, which finds the GPU sink's pipeline list in their cache; the
        // settings; then the window system, so the GPU sink's device shares its video driver.
        int code;
        result = start_fs();
        if (result != SL_OK)
            return failed("sl_fs_init", result);
        code = start_settings();
        if (code != 0)
            return code;
        result = sl_window_init(NULL);
        if (result != SL_OK)
            return failed("sl_window_init", result);
    } else if (display_given) {
        // The window system before the render module, as in a window: --display's window is virtual, and shows
        // nowhere.
        result = sl_window_init(NULL);
        if (result != SL_OK)
            return failed("sl_window_init", result);
    }
    {
        // The game's 640 x 480 frame (the main target's default): on the GPU sink in a window and with --goldens, and
        // headless on the null sink. Headless, each frame is checked and hashed. The screen kit's draws go into frame
        // meshes, a quad as 6 vertices of 24 bytes: the character maker's class text draws each of its 7 lines with 40
        // faint copies as it fades in (TChCrTagInformationStr::render), and while one class's text fades out under the
        // next's, the page draws 10,957 quads a frame, 1.58 MB. 4 MiB holds 29,127; core's default, 1 MiB, refuses
        // them.
        sl_render_desc desc = {SL_SIZE(sl_render_desc)};
        desc.sink = headless && goldens == NULL ? SL_RENDER_SINK_NULL : SL_RENDER_SINK_GPU;
        desc.flags = headless ? SL_RENDER_HASH_FRAMES : 0u;
        desc.max_frame_mesh_bytes = 4u << 20;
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
    if (display_given) {
        // The goldens' display, whose bind registers the video settings: each --set overrides one for the run, and the
        // main target follows the display through them from the first capture, as it follows a player's window. No
        // settings file is read and none is written. The --sets are checked once the card's bind has registered its
        // settings too.
        const int code = override_assignments();
        if (code != 0)
            return code;
        result = sl_goldens_display(display_width, display_height);
        if (result != SL_OK)
            return failed("sl_goldens_display", result);
    }
    preburst_texture_check(check_texels);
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
    }
    {
        // Input's four GameCube ports, the GameCube profile with its default bindings: the keyboard on port 0, each
        // gamepad on the first free one, as the window's pump reports them. Headless, no device connects but a device
        // script's, whose steps are all queued at its load, so input then has room for 65536 events.
        sl_input_desc desc = {SL_SIZE(sl_input_desc)};
        desc.event_capacity = input_script != NULL ? 1u << 16 : 0u;
        result = sl_input_init(&desc);
        if (result != SL_OK)
            return failed("sl_input_init", result);
        if (input_script != NULL) {
            const int code = load_input_script();
            if (code != 0)
                return code;
        }
    }
    {
        // Headless: 2001-12-14 12:00:00.000, a Friday, the year's 348th day, deterministic. A window: the host's
        // clock.
        sl_os_calendar start;
        sl_os_desc desc = {SL_SIZE(sl_os_desc)};
        memset(&start, 0, sizeof start);
        start.year = 2001;
        start.month = 12;
        start.day = 14;
        start.hour = 12;
        start.weekday = 5;
        start.year_day = 347;
        desc.deterministic = headless;
        if (headless)
            desc.start_calendar = &start;
        result = sl_os_start(&desc);
        if (result != SL_OK)
            return failed("sl_os_start", result);
    }
    // The card in each slot, which CARDInit puts in: card-a in slot A and none in B unless the settings or --set name
    // others. In a window the cards persist in the player's saves; headless, where there is no user directory, CARDInit
    // keeps them in memory, so each run starts on a newly formatted card.
    result = sl_memcard_settings_bind("card-a", NULL);
    if (result != SL_OK)
        return failed("sl_memcard_settings_bind", result);
    if (display_given) {
        const int code = check_assignments(); // every setting --set can name headless is registered now
        if (code != 0)
            return code;
    }
    result = start_audio();
    if (result != SL_OK)
        return failed("sl_audio_init", result);
    if (!headless) {
        // The window, whose pump adds the host's keyboard and gamepads to input; then its mode, pacing and limiter,
        // the volume and the rumble strength as the settings hold them, and the overlay.
        sl_window_desc desc = {SL_SIZE(sl_window_desc)};
        int code;
        desc.title = "Phantasy Star Online";
        desc.width = 1280;
        desc.height = 960;
        desc.pacing = SL_WINDOW_PACING_VSYNC;
        if (virtual_window)
            desc.flags |= SL_WINDOW_VIRTUAL; // nothing on the desktop
        shown = sl_window_create(&desc);
        if (shown.id == 0)
            return failed("sl_window_create", SL_ERROR_UNSUPPORTED);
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
        if (code != 0)
            return code;
    }
    {
        // The SDK's set-up for its init functions, which the game calls: main memory and the disc. Then MusyX's
        // hardware layer on the SDK's ARAM, so the game's ARQ transfers and MusyX's samples are in one memory.
        sl_dolphin_sdk_desc sdk = {SL_SIZE(sl_dolphin_sdk_desc)};
        sl_musyx_desc musyx = {SL_SIZE(sl_musyx_desc)};
        sdk.main_memory_size = PREBURST_MAIN_MEMORY;
        sdk.disc = "game:";
        result = sl_dolphin_sdk_init(&sdk);
        if (result != SL_OK)
            return failed("sl_dolphin_sdk_init", result);
        result = sl_dolphin_sdk_get_aram(&musyx.aram, &musyx.aram_size);
        if (result != SL_OK)
            return failed("sl_dolphin_sdk_get_aram", result);
        result = sl_musyx_init(&musyx);
        if (result != SL_OK)
            return failed("sl_musyx_init", result);
    }
    {
        // The broadband adapter, which kits/avetcp stands in for on the host's network, in a window. Headless, and on
        // a host without sockets, the game finds no adapter, as on a console without one.
        uint32_t type = PREBURST_EXI_NONE;
        if (!headless) {
            result = sl_avetcp_init(NULL);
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
    {
        // The game's main on a game thread of its own, at the default priority and stack.
        sl_os_thread_desc desc = {SL_SIZE(sl_os_thread_desc)};
        sl_os_thread game;
        desc.entry = game_main;
        desc.name = "main";
        game = sl_os_thread_create(&desc);
        if (game.id == 0)
            return failed("sl_os_thread_create", SL_ERROR_OUT_OF_MEMORY);
        result = sl_os_thread_start(game);
        if (result != SL_OK)
            return failed("sl_os_thread_start", result);
        if (!headless) {
            end_run(present(shown)); // the game's thread never returns
        }
        if (goldens != NULL)
            serve();
        // "main" never returns: the limit ends the run (stop_at_limit).
        (void)sl_os_thread_join(game, NULL);
    }
    return 1;
}
