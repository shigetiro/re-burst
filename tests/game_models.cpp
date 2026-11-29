// SPDX-License-Identifier: GPL-3.0-or-later
// preburst_bind_unbind: the compiled models bound at load and unbound on free (seam/models.cpp), on the package
// ./preburst import wrote, mounted as the port mounts it. Effect_nt.rel, the boot's effect models, is the fixture: the
// package's file copied into a block of the game's heap, relocated by the game's apply_rel_relocations (with the
// port's override, as create_named_object relocates it) and freed by free_to_sys_heap, the game's heap's free. Loaded,
// its compiles are bound and each node's model drawn is found; freed, nothing is bound. Loaded again into another
// block, the models read the first time are bound again, from the same entry, which is not read again; then a load of
// other bytes over part of that block, as a reused buffer is loaded, unbinds it, and those bytes, of no entry, are a
// miss. Skipped (77) without the package.
#include "types.h"
#include "pso/item/TRelDataFile.h"
#include "pso/system/AllocatorCallbacks.h"
#include "pso/system/MallocLoadFilePrc.h"
#include "pso/system/NinjaTypes.h"
#include "pso/system/memory.h"
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <dolphin/os/OSArena.h>

#include "preburst_import.hpp"
#include "preburst_seam.h"

#include <sonar/fs.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/os.h>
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
    std::printf("preburst_bind_unbind: freed, %" PRIu64 " bound; loaded again, %" PRIu64 " bindings from the models "
                "read once; loaded over, %" PRIu64 " bound and a miss\n",
                freed.bindings, reloaded.bindings, over.bindings);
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

} // namespace

int preburst_check_bind_unbind(const char* package) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(package, ec)) {
        std::printf("preburst_bind_unbind: %s: no package: skipped\n", package);
        return 77;
    }
    sl_init_desc init{};
    init.log_level = SL_LOG_WARN;
    init.flags = SL_INIT_NO_LOG_FILE;
    CHECK(sl_init(&init) == SL_OK);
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
        std::printf("preburst_bind_unbind: %s cannot be read from the package\n", fixture);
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
        bind_and_unbind(bytes);
    }
    sl_dolphin_sdk_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    CHECK(sl_fs_unmount(mount) == SL_OK);
    sl_fs_shutdown();
    sl_shutdown();
    if (failures != 0)
        std::printf("preburst_bind_unbind: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
