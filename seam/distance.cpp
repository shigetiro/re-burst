// SPDX-License-Identifier: GPL-3.0-or-later
// The draw distance (preburst_seam.h, The draw distance): sonarlib's sonar.video.draw_distance on the game's own hiding
// by distance, and the display's wider sides (sl_render_get_widening) on its hiding at the screen's 4:3 edges, in the
// drawing alone (sonarlib's docs/rendering.md, Distance and detail, and Culling at the wider
// edges). The game decides what it hides inside each object's render, which also writes the object: the stored
// visibility, a flag that defers its draw, a box's in-view mark the lock-on reads, a fade's alpha. So an object whose
// hooks would answer the drawing otherwise than the game is drawn twice in one pass: first for the drawing, its pool
// block and the game's rand state saved, with the hooks answering by the setting, then, those bytes put back, again as
// the game draws it with every draw muted, so what the game keeps is what its own run writes. The drawing's bytes of
// the block are kept for the frame's later passes (the deferred pass reads the flag the first pass set) and dropped as
// the next frame begins, when the game has updated the object again. An object the game alone would draw the same is
// drawn once.
//
// The game's draw state is put back with them (seam/draw_state.cpp): what the model draws read, such as the render
// flags and the material colour, which a render sets for the draws after it and which carry from one object to the
// next, so that an object the game hides, drawn for the drawing alone, leaves the next object's render what the game's
// run leaves it. The values the run writes to the models, a scroll's sums and a texture's index (seam/models.cpp), are
// logged; when the run changed one, the run is tried again from the game's bytes, its draws muted, and a model written
// again gets back its values from before the run, as its write came from state the put back undoes and the next run
// would add it again (the gate console's scroll, by the step its block sums each tick, TLazerFenceSw); a write not made
// again was gated by state outside the block, which stays, and keeps the run's value (the light shafts' scroll, once a
// tick for all of them, TKomorebi). What a render writes elsewhere outside its own block is not put back: the run's
// state hashes (--state-hashes, preburst_distance_state_add) hash every live pool block, its pointers left out, rand's
// state and the draw state, so a replay with the setting and one without show whether the drawing wrote anything the
// game keeps there. A render that takes or frees a pool block while it draws for the drawing cannot be undone: its
// drawing's bytes are kept, and the log says so once. The seam's own containers take the host's heap (a host scope: the
// game's operator new takes the game's heap on its thread, seam/heap.c) and are never destroyed, as a pool may free a
// block as the process ends. The game's thread.
#include "preburst_seam_internal.h"

#include <sonar/alloc.h>
#include <sonar/dev/state.h>
#include <sonar/log.h>
#include <sonar/render.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <unordered_map>
#include <vector>

namespace {

enum class Mode { idle, draw, game };

struct HostScope {
    HostScope() { sl_mem_host_scope_begin(); }
    ~HostScope() { sl_mem_host_scope_end(); }
    HostScope(const HostScope&) = delete;
    HostScope& operator=(const HostScope&) = delete;
};

// A block a drawing run put on the undo log, and where its bytes before the run are in `saved`.
struct Logged {
    unsigned char* block;
    size_t size;
    size_t at;
};

// The seam's containers, made on the host's heap and never destroyed. Every drawn object of a run looks up `blocks` and
// logs its block, so `blocks` is hashed and the log is reserved as it is made: a run takes the host's heap only when
// the log must grow.
struct Containers {
    std::vector<Logged> logged;                     // the open drawing run's blocks, in the order saved
    std::vector<unsigned char> saved;               // their bytes before it
    std::unordered_map<const void*, size_t> blocks; // every live block of the game's pools, and its size
    std::unordered_map<const void*, size_t> copies; // a block's drawing bytes this frame, at their offset in copy_bytes
    std::vector<unsigned char> copy_bytes;
    std::vector<unsigned char> drawn;                // the run's blocks' bytes as it left them, while its trial runs
    std::vector<std::pair<uintptr_t, size_t>> order; // hash_pools's blocks in address order
    std::vector<uint64_t> words;                     // and a block's words
    std::vector<const void*> unseen;                 // the objects preburst_distance_near kept by the reach alone
};

Containers& made() {
    static Containers* const containers = [] {
        const HostScope scope;
        auto* made = new Containers;
        made->logged.reserve(64);
        made->saved.reserve(64 * 1024);
        made->blocks.reserve(4096);
        made->unseen.reserve(64);
        return made;
    }();
    return *containers;
}

float factor = 1.0f;    // sl_render_get_draw_distance, read as each frame ends, for the next
float widening = 1.0f;  // sl_render_get_widening, read as each frame ends, for the next
bool lit;               // the next frame's shadows or added lights reach outside the view (sl_render_get_reach)
Mode mode = Mode::idle; // the run preburst_distance_render has open
int muted;              // the game's run of a drawn object: its draws are dropped
bool diverged;          // the open drawing run differs from the game's
bool broken;            // the open drawing run took or freed a pool block
bool broken_told;
unsigned long saved_rand; // rand's state as the open drawing run began
bool marked;              // the draws are recorded unseen (sl_frame_unseen) from now on
// preburst_distance_set_reach's, for the tests; lights below 0: sonarlib's (sl_render_get_reach).
float test_lights = -1.0f, test_share = 0.0f;
std::vector<Logged>& logged = made().logged;
std::vector<unsigned char>& saved = made().saved;
std::unordered_map<const void*, size_t>& blocks = made().blocks;
std::unordered_map<const void*, size_t>& copies = made().copies;
std::vector<unsigned char>& copy_bytes = made().copy_bytes;
std::vector<unsigned char>& drawn = made().drawn;
// This frame's objects preburst_distance_near kept for the reach alone: each of their drawing runs, in every pass of
// the frame, records its draws unseen.
std::vector<const void*>& unseen = made().unseen;

// The logged block that holds `at`, or NULL.
const Logged* logged_holding(const void* at) {
    const auto* byte = static_cast<const unsigned char*>(at);
    for (const Logged& entry : logged) {
        if (byte >= entry.block && byte < entry.block + entry.size)
            return &entry;
    }
    return nullptr;
}

// Whether a hook asks for the object being drawn for the drawing: one whose bytes hold `member`, or with NULL, for a
// test that writes nothing and that only a render calls, the open run's.
bool drawing(const void* member) {
    return mode == Mode::draw && (member == nullptr || logged_holding(member) != nullptr);
}

// Keeps the block's bytes as the drawing left them, `bytes`, for the frame's later passes.
void keep_copy(const unsigned char* block, const unsigned char* bytes, size_t size) {
    const HostScope scope;
    const auto found = copies.find(block);
    if (found != copies.end()) {
        std::memcpy(copy_bytes.data() + found->second, bytes, size);
        return;
    }
    const size_t at = copy_bytes.size();
    copy_bytes.insert(copy_bytes.end(), bytes, bytes + size);
    copies.emplace(block, at);
}

// Puts back the open run's blocks, rand's state and the draw state as they were when the run began.
void put_back_run() {
    for (auto entry = logged.rbegin(); entry != logged.rend(); ++entry)
        std::memcpy(entry->block, saved.data() + entry->at, entry->size);
    *preburst_rand_state() = saved_rand;
    preburst_draw_state_put_back();
}

// Starts the block as a drawing run of it does: from the drawing's bytes when it changed it earlier in the frame.
// Whether it had them.
bool from_copy(unsigned char* block, size_t size) {
    const auto copy = copies.empty() ? copies.end() : copies.find(block);
    if (copy == copies.end())
        return false;
    std::memcpy(block, copy_bytes.data() + copy->second, size);
    return true;
}

void tell_broken(const void* object) {
    if (broken_told)
        return;
    const HostScope scope;
    broken_told = true;
    SL_WARN("preburst.distance",
            "a render at %p took or freed a pool block while it drew for sonar.video.draw_distance or the wider "
            "display: its drawing's state is kept",
            object);
}

// Whether a word of a block is likely one of the host's pointers: x86-64 Linux puts the program, its brk heap and its
// maps in these ranges, with or without address randomization. Elsewhere no word is taken for one.
bool host_pointer(uint64_t word) {
#if defined(__x86_64__) && defined(__linux__)
    return (word >= 0x550000000000u && word < 0x570000000000u) || (word >= 0x7f0000000000u && word < 0x800000000000u);
#else
    (void)word;
    return false;
#endif
}

// The stack guard the host's compiler puts in the game's stack frames (-fstack-protector, on by default on many Linux
// toolchains), random in each process: the game copies stack bytes it never reads, as on the console, where they are
// the same in every run (AsyncFileRead's entries take eight words of context from a smaller struct on the caller's
// stack, BmlResource's model loads), and the guard lies among them. x86-64 Linux keeps it at %fs:0x28 for every
// thread; elsewhere none is known and 0 is taken for it, a value no word is masked for.
uint64_t stack_guard() {
#if defined(__x86_64__) && defined(__linux__)
    uint64_t guard;
    __asm__("movq %%fs:0x28, %0" : "=r"(guard));
    return guard;
#else
    return 0;
#endif
}

// The state hashes' "pools" entry: each live block's size and bytes, in address order, with its pointers left out
// as their values. The host's pointers move with what the host allocated before, which the drawing changes (the
// draws it records, the seam's own copies) though the game's state is the same; so a word that points into a live
// block is hashed as that block's rank and the offset, and any other word that is likely a host pointer
// (host_pointer) or is the stack guard (stack_guard) as one mark. Two words of game data that together look like one
// lose their values.
void hash_pools(void*, sl_state_hasher* hasher) {
    const HostScope scope;
    auto& order = made().order;
    auto& words = made().words;
    order.clear();
    for (const auto& [block, size] : blocks)
        order.emplace_back(reinterpret_cast<uintptr_t>(block), size);
    std::sort(order.begin(), order.end());
    const uint64_t guard = stack_guard();
    for (const auto& [address, size] : order) {
        const auto* bytes = reinterpret_cast<const unsigned char*>(address);
        const size_t whole = size / sizeof(uint64_t);
        words.resize(whole);
        std::memcpy(words.data(), bytes, whole * sizeof(uint64_t));
        for (uint64_t& word : words) {
            if (guard != 0 && word == guard) {
                word = ~static_cast<uint64_t>(0);
                continue;
            }
            if (!host_pointer(word))
                continue;
            const auto next = std::upper_bound(order.begin(), order.end(),
                                               std::pair{static_cast<uintptr_t>(word), ~static_cast<size_t>(0)});
            const auto held = next == order.begin() ? order.end() : std::prev(next);
            word = held != order.end() && word <= held->first + held->second
                       ? static_cast<uint64_t>(held - order.begin()) << 32 | (word - held->first)
                       : ~static_cast<uint64_t>(0);
        }
        sl_state_hash_bytes(hasher, &size, sizeof size);
        sl_state_hash_bytes(hasher, words.data(), whole * sizeof(uint64_t));
        sl_state_hash_bytes(hasher, bytes + whole * sizeof(uint64_t), size - whole * sizeof(uint64_t));
    }
}

// How far outside the view a thing of `radius` may still light it or cast a shadow into it (sl_render_get_reach).
float reach_of(float radius) {
    return test_lights < 0.0f ? sl_render_get_reach(radius) : std::max(test_lights, radius * test_share);
}

// Whether the hooks keep for the drawing what lies near the view (preburst_distance_near): beside the game's 4:3, or
// within the shadows' and the added lights' reach of the view.
bool reaching() { return widening > 1.0f || lit; }

// Records the draws from now on unseen or not (sl_frame_unseen) in the open frame, if any, where it changes; each
// frame starts seen.
void mark(bool to) {
    if (to == marked)
        return;
    marked = to;
    if (sl_frame* const frame = preburst_frame_open(); frame != nullptr)
        sl_frame_unseen(frame, to ? 1 : 0);
}

bool listed_unseen(const void* object) {
    return !unseen.empty() && std::find(unseen.begin(), unseen.end(), object) != unseen.end();
}

} // namespace

void preburst_distance_frame(void) {
    factor = sl_render_get_draw_distance();
    // Read once a frame, so that all of the frame's objects answer alike (it changes only as a window frame begins).
    widening = sl_render_get_widening();
    // The reach changes only as a frame begins, so all of a frame's hooks answer alike; one read here may be a frame
    // late, which only keeps a frame's objects drawn once more or once less.
    lit = reach_of(1.0f) > 0.0f;
    copies.clear();
    copy_bytes.clear();
    unseen.clear();
    marked = false;
}

void preburst_distance_block(const void* block, uintptr_t size) {
    const HostScope scope;
    if (mode == Mode::draw)
        broken = true;
    if (!copies.empty())
        copies.erase(block);
    if (size != 0)
        blocks[block] = static_cast<size_t>(size);
    else
        blocks.erase(block);
}

void preburst_distance_render(void* object, int game, int draw, void (*fn)(void*)) {
    const bool hooked = factor != 1.0f || reaching();
    const auto found = mode == Mode::game || !hooked ? blocks.end() : blocks.find(object);
    if (found == blocks.end()) {
        // The settings' defaults, the game's own run of a drawn object, or no pool block to put back: the game's.
        if (game)
            fn(object);
        return;
    }
    auto* block = static_cast<unsigned char*>(object);
    const size_t size = found->second;
    const bool top = mode == Mode::idle;
    if (top) {
        mode = Mode::draw;
        diverged = false;
        broken = false;
        saved_rand = *preburst_rand_state();
        preburst_draw_state_keep();
        preburst_models_keep();
        logged.clear();
        saved.clear();
    }
    // An object drawn again inside the run keeps the bytes it had first.
    if (logged_holding(block) == nullptr) {
        if (logged.size() == logged.capacity() || saved.capacity() - saved.size() < size) {
            const HostScope scope;
            if (logged.size() == logged.capacity())
                logged.reserve(2 * logged.capacity());
            if (saved.capacity() - saved.size() < size)
                saved.reserve(2 * (saved.size() + size));
        }
        logged.push_back({block, size, saved.size()});
        saved.insert(saved.end(), block, block + size);
    }
    // An object kept for the reach alone earlier in the frame draws unseen in its later passes too. A run gives back
    // the mark it found, a call inside a call the outer one's and the top one the frame's, once its trial and the
    // game's run, which ask the tests again, are done: what the run marked does not reach the draws after it.
    const bool outer = marked;
    if (listed_unseen(block))
        mark(true);
    // A block the drawing changed earlier in the frame is drawn from the drawing's bytes (a frame has none until its
    // first difference).
    const bool copied = from_copy(block, size);
    const bool run = copied ? draw != 0 : game != 0;
    diverged = diverged || copied;
    if (run)
        fn(object);
    if (!top) {
        mark(outer);
        return;
    }
    if (diverged && !broken) {
        // The models' values the run changed are tried: the run again from the game's bytes, its draws muted, tells the
        // writes made again, which come from state the put back undoes (preburst_models_keep).
        const bool trial = run && preburst_models_changed() != 0;
        const size_t first = logged.size();
        if (trial) {
            const HostScope scope;
            drawn.clear();
            for (const Logged& entry : logged)
                drawn.insert(drawn.end(), entry.block, entry.block + entry.size);
        } else {
            for (const Logged& entry : logged)
                keep_copy(entry.block, entry.block, entry.size);
        }
        put_back_run();
        if (trial) {
            preburst_models_again();
            from_copy(block, size);
            ++muted;
            fn(object);
            --muted;
            if (broken)
                tell_broken(object);
            else
                put_back_run();
            size_t at = 0;
            for (size_t i = 0; i < first; ++i) {
                keep_copy(logged[i].block, drawn.data() + at, logged[i].size);
                at += logged[i].size;
            }
        }
        preburst_models_put_back();
        if (!broken) {
            mode = Mode::game;
            ++muted;
            if (game)
                fn(object);
            --muted;
        }
    } else {
        preburst_models_put_back();
        if (diverged)
            tell_broken(object);
    }
    mode = Mode::idle;
    logged.clear();
    saved.clear();
    mark(outer);
}

float preburst_distance_factor(const void* member) {
    return mode == Mode::draw && logged_holding(member) != nullptr ? factor : 1.0f;
}

void preburst_distance_differs(void) {
    if (mode == Mode::draw)
        diverged = true;
}

int preburst_distance_within(const void* member, float distance, float limit, int squared) {
    if (factor == 1.0f || !(limit > 0.0f) || !drawing(member))
        return 0;
    const float reach = squared ? limit * factor * factor : limit * factor;
    if (!(distance < reach))
        return 0;
    diverged = true;
    return 1;
}

int preburst_distance_on_screen(const void* member, float x, float left, float right) {
    if (!(widening > 1.0f) || !drawing(member))
        return 0;
    // The game's screen is 640 wide; the display shows its middle widened by `widening` about its centre.
    const float added = 320.0f * (widening - 1.0f);
    if (!(x >= left - added && x <= right + added))
        return 0;
    diverged = true;
    return 1;
}

int preburst_distance_reaches(const void* member) { return reaching() && drawing(member); }

int preburst_distance_lit(const void* member) { return lit && drawing(member); }

int preburst_distance_nearness(const void* member, const float view[3], float radius) {
    float p[4][4];
    if (!reaching() || !drawing(member) || !preburst_draw_held_projection(p))
        return 0;
    const float r = radius > 0.0f && std::isfinite(radius) ? radius : 0.0f;
    const float within = r + reach_of(r);
    // The planes of the display's sides, |clip x| <= widening * clip w, of its top and bottom, |clip y| <= clip w,
    // and of the eye, clip w >= 0, in the eye's space, each by its distance outside: the sphere is near while it lies
    // within `within` of each, and may show while it lies within its radius of each.
    const float wide = std::max(widening, 1.0f);
    bool shows = true;
    for (int side = 0; side < 5; ++side) {
        const int axis = side < 2 ? 0 : 1;
        const float sign = side % 2 == 0 ? 1.0f : -1.0f;
        const float edge = side < 2 ? wide : side < 4 ? 1.0f : 0.0f;
        float plane[4];
        for (int k = 0; k < 4; ++k)
            plane[k] = side < 4 ? sign * p[axis][k] - edge * p[3][k] : -p[3][k];
        const float length = std::sqrt(plane[0] * plane[0] + plane[1] * plane[1] + plane[2] * plane[2]);
        const float outside = plane[0] * view[0] + plane[1] * view[1] + plane[2] * view[2] + plane[3];
        if (!(length > 0.0f) || !(outside <= within * length))
            return 0;
        shows = shows && outside <= r * length;
    }
    return shows ? 1 : 2;
}

int preburst_distance_near(const void* member, const float view[3], float radius) {
    const int near = preburst_distance_nearness(member, view, radius);
    if (near == 0)
        return 0;
    // The object the test is for: the one whose bytes hold member, or the run's.
    const Logged* const held = member != nullptr ? logged_holding(member) : nullptr;
    const void* const object = held != nullptr ? held->block : logged.front().block;
    const auto at = std::find(unseen.begin(), unseen.end(), object);
    if (near == 2 && at == unseen.end()) {
        const HostScope scope;
        unseen.push_back(object);
    } else if (near == 1 && at != unseen.end()) {
        unseen.erase(at);
    }
    mark(near == 2);
    return near;
}

void preburst_distance_unseen(int unseen_from_now) { mark(unseen_from_now != 0); }

void preburst_distance_set_widening(float value) { widening = value; }

void preburst_distance_set_reach(float lights, float share) {
    test_lights = lights;
    test_share = share;
    lit = reach_of(1.0f) > 0.0f;
}

int preburst_distance_muted(void) { return muted > 0; }

int preburst_distance_marked(void) { return marked ? 1 : 0; }

void preburst_distance_drawn(const void* object, const void* member, void* out, uintptr_t size) {
    const auto copy = copies.empty() ? copies.end() : copies.find(object);
    const auto offset =
        static_cast<size_t>(static_cast<const unsigned char*>(member) - static_cast<const unsigned char*>(object));
    std::memcpy(out, copy != copies.end() ? copy_bytes.data() + copy->second + offset : member, size);
}

int preburst_distance_state_add(void) {
    const sl_state_desc pools = {"preburst_pools", nullptr, 0, hash_pools, nullptr};
    const sl_state_desc rand_state = {"preburst_rand", preburst_rand_state(), sizeof(unsigned long), nullptr, nullptr};
    return sl_state_add(&pools) == SL_OK && sl_state_add(&rand_state) == SL_OK && preburst_draw_state_state_add() != 0;
}
