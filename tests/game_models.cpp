// SPDX-License-Identifier: GPL-3.0-or-later
// The compiled models bound at load (seam/models.cpp), on the package ./preburst import wrote, mounted as the port
// mounts it. Effect_nt.rel, the boot's effect models, is the fixture: the package's file copied into a block of the
// game's heap, relocated by the game's apply_rel_relocations (with the port's override, as create_named_object
// relocates it) and freed by free_to_sys_heap, the game's heap's free. Each check runs in a process of its own and is
// skipped (77) without the package.
//
// preburst_bind_unbind: loaded, its compiles are bound and each node's model drawn is found; freed, nothing is bound.
// Loaded again into another block, the models read the first time are bound again, from the same entry, which is not
// read again; then a load of other bytes over part of that block, as a reused buffer is loaded, unbinds it, and those
// bytes, of no entry, are a miss. Each binding is of its file's class, which the importer's class table gives
// Effect_nt.rel's, EFFECT (step 17f), and a class a seam sets over the draws is the draws' until it sets the one before
// again.
//
// preburst_bind_reads_nothing: with core's render module on the null sink, its first tree is drawn by the game's
// draw_chunk_object through the chunk draws' seam (seam/chunk.cpp, step 17d), with a texture list as the game loads
// one; then every byte of the block but the tree's NJS_OBJECTs, which the game's walk reads, is poisoned, and the tree
// draws the same frame: its hash, draws, kit calls, nodes and sections.
#include "types.h"
#include "pso/item/TRelDataFile.h"
#include "pso/render/ChunkMaterialState.h"
#include "pso/render/ChunkModelDraw.h"
#include "pso/render/GinjaMaterialState.h"
#include "pso/render/GinjaView.h"
#include "pso/render/RenderSbssGlobals.h"
#include "pso/system/AllocatorCallbacks.h"
#include "pso/system/MallocLoadFilePrc.h"
#include "pso/system/NinjaTypes.h"
#include "pso/system/memory.h"
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <dolphin/os/OSArena.h>
#include <dolphin/mtx.h>

#include "preburst_import.hpp"
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/fs.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/os.h>
#include <sonar/dev/render.h>
#include <sonar/render.h>
#include <sonar/render/present.h>
#include <sonar/sonar.h>

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_models.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

constexpr const char* fixture = "game:files/Effect_nt.rel";

preburst_models_counts counts() {
    preburst_models_counts c{};
    preburst_models_get_counts(&c);
    return c;
}

// Each node's model of the tree at object, in the order the draws walk it.
void tree_models(const NJS_OBJECT* object, std::vector<const void*>& models) {
    for (; object != nullptr; object = object->sibling) {
        if (object->model != nullptr)
            models.push_back(object->model);
        if (object->child != nullptr)
            tree_models(object->child, models);
    }
}

// The models drawn, as the game's draws would draw them: the draws of models nothing bound.
uint64_t draw(const std::vector<const void*>& models) {
    const uint64_t before = counts().unbound_draws;
    for (const void* model : models)
        preburst_models_drawn(model, 0);
    return counts().unbound_draws - before;
}

// The fixture's bytes copied into a block of the game's heap, relocated as create_named_object relocates them. The
// block, and in root the file's root.
void* load(const std::vector<uint8_t>& bytes, void*& root) {
    void* block = sys_alloc(static_cast<u32>(bytes.size()));
    CHECK(block != nullptr && preburst_heap_owns(block));
    if (block == nullptr)
        return nullptr;
    std::memcpy(block, bytes.data(), bytes.size());
    TRelDataFile file;
    file.data = static_cast<u8*>(block);
    file.size = static_cast<s32>(bytes.size());
    root = apply_rel_relocations(&file);
    return block;
}

void bind_and_unbind(const std::vector<uint8_t>& bytes) {
    const preburst_models_counts start = counts();
    CHECK(start.bindings == 0);

    void* root = nullptr;
    void* block = load(bytes, root);
    if (block == nullptr)
        return;
    const preburst_models_counts loaded = counts();
    const preburst_models_relocator_counts& rel = loaded.relocators[PREBURST_RELOCATOR_REL];
    CHECK(rel.files == start.relocators[PREBURST_RELOCATOR_REL].files + 1);
    CHECK(rel.found == start.relocators[PREBURST_RELOCATOR_REL].found + 1);
    CHECK(rel.misses == start.relocators[PREBURST_RELOCATOR_REL].misses);
    CHECK(loaded.reads == start.reads + 1);
    CHECK(loaded.failures == 0);
    CHECK(loaded.bindings > 0);
    CHECK(loaded.models > 0 && loaded.entry_bytes > 0);
    // Its bindings are of the class of its file, the boot's effects.
    for (uint32_t cls = 0; cls < PREBURST_DRAW_CLASSES; ++cls)
        CHECK(loaded.class_bindings[cls] ==
              start.class_bindings[cls] + (cls == SL_DRAW_CLASS_EFFECT ? loaded.bindings : 0));
    std::vector<const void*> models;
    CHECK(root != nullptr);
    if (root != nullptr)
        tree_models(*static_cast<NJS_OBJECT* const*>(root), models);
    CHECK(!models.empty());
    CHECK(draw(models) == 0);
    std::printf("preburst_bind_unbind: %s, %zu bytes at its block: %" PRIu64 " bindings, %" PRIu64 " trees and %" PRIu64
                " models bound, %zu of its nodes' models drawn, none unbound\n",
                fixture, bytes.size(), loaded.bindings, rel.trees - start.relocators[PREBURST_RELOCATOR_REL].trees,
                rel.models - start.relocators[PREBURST_RELOCATOR_REL].models, models.size());

    free_to_sys_heap(block);
    const preburst_models_counts freed = counts();
    CHECK(freed.bindings == 0);
    CHECK(freed.unbinds == loaded.unbinds + loaded.bindings);
    for (const uint64_t held : freed.class_bindings)
        CHECK(held == 0);
    // Drawn now, at the addresses they had, its models are unbound: the block is gone.
    CHECK(draw(models) == models.size());

    // Again, into another block: the models read already are bound, and the entry is not read again.
    void* other_block = sys_alloc(64); // keeps the next block from the freed one's place
    void* again = load(bytes, root);
    if (again == nullptr)
        return;
    const preburst_models_counts reloaded = counts();
    CHECK(reloaded.reads == loaded.reads);
    CHECK(reloaded.reused == loaded.reused + 1);
    CHECK(reloaded.bindings == loaded.bindings);
    std::vector<const void*> again_models;
    if (root != nullptr)
        tree_models(*static_cast<NJS_OBJECT* const*>(root), again_models);
    CHECK(again_models.size() == models.size());
    CHECK(draw(again_models) == 0);

    // Bytes of no entry loaded over the block's start, as a reused buffer is: everything the block bound is unbound,
    // and the load is a miss.
    std::vector<uint8_t> zeros(256, 0);
    std::memcpy(again, zeros.data(), zeros.size());
    preburst_models_load(PREBURST_RELOCATOR_DATA_BLOCK, again, static_cast<uint32_t>(zeros.size()), nullptr);
    const preburst_models_counts over = counts();
    CHECK(over.bindings == 0);
    CHECK(over.relocators[PREBURST_RELOCATOR_DATA_BLOCK].misses ==
          reloaded.relocators[PREBURST_RELOCATOR_DATA_BLOCK].misses + 1);
    free_to_sys_heap(again);
    free_to_sys_heap(other_block);
    const preburst_models_counts end = counts();
    CHECK(end.bindings == 0);
    CHECK(end.failures == 0);
    for (const uint64_t held : end.class_bindings)
        CHECK(held == 0);
    std::printf("preburst_bind_unbind: freed, %" PRIu64 " bound; loaded again, %" PRIu64 " bindings from the models "
                "read once; loaded over, %" PRIu64 " bound and a miss\n",
                freed.bindings, reloaded.bindings, over.bindings);
}

// A class set over the draws is theirs, a binding's or none's, until the one before it is set again.
void class_over() {
    CHECK(preburst_models_draw_class(nullptr) == SL_DRAW_CLASS_UNKNOWN);
    const sl_draw_class was = preburst_draw_class_over(SL_DRAW_CLASS_CHARACTER);
    CHECK(was == SL_DRAW_CLASS_UNKNOWN);
    CHECK(preburst_models_draw_class(nullptr) == SL_DRAW_CLASS_CHARACTER);
    const sl_draw_class inner = preburst_draw_class_over(SL_DRAW_CLASS_HUD);
    CHECK(inner == SL_DRAW_CLASS_CHARACTER);
    CHECK(preburst_models_draw_class(nullptr) == SL_DRAW_CLASS_HUD);
    CHECK(preburst_draw_class_over(inner) == SL_DRAW_CLASS_HUD);
    CHECK(preburst_models_draw_class(nullptr) == SL_DRAW_CLASS_CHARACTER);
    CHECK(preburst_draw_class_over(was) == SL_DRAW_CLASS_CHARACTER);
    CHECK(preburst_models_draw_class(nullptr) == SL_DRAW_CLASS_UNKNOWN);
    std::printf("preburst_bind_unbind: a class set over the draws holds until the one before is set again\n");
}

// The fixture's bytes from the package.
bool read_fixture(std::vector<uint8_t>& bytes) {
    sl_file file{};
    if (sl_fs_open(fixture, 0, &file) != SL_OK)
        return false;
    uint64_t size = 0;
    size_t got = 0;
    bool ok = sl_fs_size(file, &size) == SL_OK && size > 0;
    if (ok) {
        bytes.resize(static_cast<size_t>(size));
        ok = sl_fs_read(file, 0, bytes.data(), bytes.size(), &got) == SL_OK && got == bytes.size();
    }
    sl_fs_close(file);
    return ok;
}

// --- preburst_bind_reads_nothing ---------------------------------------------------------------------------------

// The game's matrix stack, GX's perspective at 4:3, the whole screen, and a camera back from the origin, through the
// game's seams, as game_chunk.cpp sets them.
void scene() {
    init_matrix_stack(nullptr, 32);
    const float n = 1.0f, f = 21000.0f, y = 1.7320508f, x = y / (4.0f / 3.0f);
    float m[4][4] = {{x, 0, 0, 0}, {0, y, 0, 0}, {0, 0, -n / (f - n), -(f * n) / (f - n)}, {0, 0, -1, 0}};
    preburst_draw_projection(m, 0);
    preburst_draw_viewport(0, 0, 640, 480, 0, 1);
    preburst_draw_scissor(0, 0, 640, 480);
    preburst_draw_scissor_offset(0, 0);
    const Vec eye = {0.0f, 10.0f, 60.0f}, target = {0.0f, 0.0f, 0.0f}, up = {0.0f, 1.0f, 0.0f};
    set_camera_look_at(&eye, &target, &up);
}

// What a frame drew: its hash, the resolved draws, and the chunk draws' counts across it.
struct Drawn {
    uint64_t hash = 0;
    uint32_t draws = 0;
    uint64_t calls = 0, nodes = 0, sections = 0, missing_textures = 0, unbound_draws = 0, failures = 0, gx_calls = 0;
    uint64_t cuts =
        0; // the view's cuts: a phase's first frame snaps every transform (seam/view.c), which its hash holds
};

// A frame of the tree at object drawn by the game's draw_chunk_object, ended as the game's copy ends it.
Drawn frame(NJS_OBJECT* object) {
    preburst_chunk_counts before{}, after{};
    preburst_view_counts view_before{}, view_after{};
    preburst_chunk_get_counts(&before);
    preburst_view_get_counts(&view_before);
    draw_chunk_object(object);
    preburst_chunk_get_counts(&after);
    preburst_frame_end();
    preburst_view_get_counts(&view_after);
    sl_resolved_frame resolved{};
    CHECK(sl_render_present_resolved(1.0f, &resolved) == SL_OK);
    Drawn d;
    d.hash = sl_render_frame_hash();
    d.draws = resolved.draw_count;
    d.calls = after.calls - before.calls;
    d.nodes = after.nodes - before.nodes;
    d.sections = after.sections - before.sections;
    d.missing_textures = after.missing_textures - before.missing_textures;
    d.unbound_draws = after.unbound_draws - before.unbound_draws;
    d.failures = after.failures - before.failures;
    d.gx_calls = after.gx_calls - before.gx_calls;
    d.cuts = view_after.cuts - view_before.cuts;
    return d;
}

// The same draws, counted alike.
bool same_draws(const Drawn& a, const Drawn& b) {
    return a.draws == b.draws && a.calls == b.calls && a.nodes == b.nodes && a.sections == b.sections &&
           a.missing_textures == b.missing_textures && a.unbound_draws == b.unbound_draws;
}

// The same frame: its draws and its hash.
bool same(const Drawn& a, const Drawn& b) { return a.hash == b.hash && same_draws(a, b); }

// The NJS_OBJECTs of the tree at object, which the game's walk reads.
void tree_objects(const NJS_OBJECT* object, std::vector<const NJS_OBJECT*>& objects) {
    for (; object != nullptr; object = object->sibling) {
        objects.push_back(object);
        if (object->child != nullptr)
            tree_objects(object->child, objects);
    }
}

// One 8 x 8 I8 texture for every entry of a list, as the game loads a list's textures: the chunk draws' seam reads
// the game's list, not the model.
constexpr uint32_t list_entries = 256;
u32 texels[16];
GinjaSurfaceState surface;
GinjaTextureState texture;
NJS_TEXNAME names[list_entries];
NJS_TEXLIST list;
GinjaSceneState context;

void textures() {
    std::memset(texels, 0x80, sizeof texels);
    surface.header.format = 1; // GX_TF_I8
    surface.header.width = 8;
    surface.header.height = 8;
    surface.header.size = sizeof texels;
    surface.header.pixels = texels;
    texture.surface = &surface;
    for (NJS_TEXNAME& name : names)
        name.texture = &texture;
    list.textures = names;
    list.nbTexture = list_entries;
    context.textures = &list;
    current_render_context = &context;
}

// The fixture loaded and bound, its first tree drawn twice, then every byte of its block the walk does not read, all
// but its tree's NJS_OBJECTs, poisoned: the tree draws the same frame, as nothing of its models is read once bound.
void reads_nothing(const std::vector<uint8_t>& bytes) {
    void* root = nullptr;
    void* block = load(bytes, root);
    if (block == nullptr || root == nullptr)
        return;
    NJS_OBJECT* object = *static_cast<NJS_OBJECT* const*>(root);
    CHECK(object != nullptr);
    if (object == nullptr)
        return;
    CHECK(preburst_models_find(object, 0) != nullptr);
    scene();
    textures();
    // The first frame is the phase's first, a cut, whose hash holds its snaps; the second is the one the poisoned
    // bodies must draw again.
    const Drawn first = frame(object);
    const Drawn second = frame(object);
    CHECK(first.calls >= 1);
    CHECK(first.nodes > 0);
    CHECK(first.sections > 0);
    CHECK(first.draws > 0);
    CHECK(first.unbound_draws == 0);
    CHECK(first.failures == 0);
    CHECK(first.gx_calls == 0);
    CHECK(first.hash != 0);
    CHECK(same_draws(first, second));
    CHECK(first.cuts != 0 || first.hash == second.hash);
    CHECK(second.cuts == 0);
    std::vector<const NJS_OBJECT*> objects;
    tree_objects(object, objects);
    u8* const start = static_cast<u8*>(block);
    std::vector<bool> keep(bytes.size(), false);
    for (const NJS_OBJECT* o : objects) {
        const size_t at = static_cast<size_t>(reinterpret_cast<const u8*>(o) - start);
        CHECK(at + sizeof(NJS_OBJECT) <= bytes.size());
        for (size_t i = at; i < at + sizeof(NJS_OBJECT) && i < bytes.size(); ++i)
            keep[i] = true;
    }
    size_t poisoned = 0;
    for (size_t i = 0; i < bytes.size(); ++i)
        if (!keep[i]) {
            start[i] = 0xA5;
            ++poisoned;
        }
    const Drawn third = frame(object);
    CHECK(same(second, third));
    CHECK(third.unbound_draws == 0);
    CHECK(third.failures == 0);
    CHECK(third.gx_calls == 0);
    CHECK(third.cuts == 0);
    std::printf("preburst_bind_reads_nothing: %s's first tree, %zu nodes: %" PRIu64 " kit calls, %" PRIu64
                " nodes, %" PRIu64 " sections, %u draws, %" PRIu64 " textures missing, frame %016" PRIx64
                "; %zu of its block's %zu bytes poisoned: frame %016" PRIx64 ", %" PRIu64 " sections\n",
                fixture, objects.size(), second.calls, second.nodes, second.sections, second.draws,
                second.missing_textures, second.hash, poisoned, bytes.size(), third.hash, third.sections);
    current_render_context = nullptr;
    free_to_sys_heap(block);
}

// The setup the checks share: the package mounted as the port mounts it, this thread the game's, the system heap on
// the arena as the game's boot makes it, and core's render module on the null sink when render is set; then body on
// the fixture's bytes, and everything stopped again.
int run(const char* package, const char* name, bool render, void (*body)(const std::vector<uint8_t>&)) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(package, ec)) {
        std::printf("preburst_%s: %s: no package: skipped\n", name, package);
        return 77;
    }
    sl_init_desc init{};
    init.log_level = SL_LOG_WARN;
    init.flags = SL_INIT_NO_LOG_FILE;
    CHECK(sl_init(&init) == SL_OK);
    if (render) {
        sl_render_desc render_desc{};
        render_desc.struct_size = sizeof render_desc;
        render_desc.sink = SL_RENDER_SINK_NULL;
        render_desc.width = 640;
        render_desc.height = 480;
        render_desc.flags = SL_RENDER_HASH_FRAMES;
        CHECK(sl_render_init(&render_desc) == SL_OK);
    }
    sl_fs_desc fs_desc{};
    fs_desc.io_threads = 1;
    fs_desc.flags = SL_FS_INIT_NO_USER_MOUNT;
    CHECK(sl_fs_init(&fs_desc) == SL_OK);
    sl_mount_desc desc{};
    desc.name = "game";
    desc.host_path = package;
    desc.flags = SL_MOUNT_PACKAGE | SL_MOUNT_CASE_INSENSITIVE;
    desc.importer = preburst_import::importer_name;
    desc.importer_version = preburst_import::importer_version;
    sl_mount mount{};
    CHECK(sl_fs_mount(&desc, &mount) == SL_OK);
    sl_os_desc os{};
    CHECK(sl_os_start(&os) == SL_OK);
    // This thread is the game's, as the port's "main" is.
    sl_os_thread_desc main_thread{};
    main_thread.name = "main";
    sl_os_thread self{};
    CHECK(sl_os_thread_attach(&main_thread, &self) == SL_OK);
    sl_dolphin_sdk_desc sdk{};
    CHECK(sl_dolphin_sdk_init(&sdk) == SL_OK);
    std::vector<uint8_t> bytes;
    if (failures == 0 && !read_fixture(bytes)) {
        std::printf("preburst_%s: %s cannot be read from the package\n", name, fixture);
        ++failures;
    }
    if (failures == 0) {
        OSInit();
        // The system heap on the arena, as the game's boot makes it.
        void* lo = OSGetArenaLo();
        u8* hi = static_cast<u8*>(OSGetArenaHi());
        u8* start = static_cast<u8*>(OSInitAlloc(lo, hi, 1));
        init_system_heap_and_global_allocator(start, static_cast<s32>(hi - start));
        CHECK(global_allocator != nullptr);
        body(bytes);
    }
    if (render)
        preburst_chunk_release();
    sl_dolphin_sdk_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    CHECK(sl_fs_unmount(mount) == SL_OK);
    sl_fs_shutdown();
    sl_shutdown();
    if (failures != 0)
        std::printf("preburst_%s: %d failed\n", name, failures);
    else
        std::printf("preburst_%s: passed\n", name);
    return failures == 0 ? 0 : 1;
}

} // namespace

int preburst_check_bind_unbind(const char* package) {
    return run(package, "bind_unbind", false, [](const std::vector<uint8_t>& bytes) {
        bind_and_unbind(bytes);
        class_over();
    });
}

int preburst_check_bind_reads_nothing(const char* package) {
    return run(package, "bind_reads_nothing", true, reads_nothing);
}
