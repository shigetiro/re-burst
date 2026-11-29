// SPDX-License-Identifier: GPL-3.0-or-later
// The disc's Ninja models through sonarlib's Ninja kit (preburst_ninja_disc), as the console's memory holds them once
// the game has loaded them: the chunk models of Effect_nt.rel, the 14 npc_*_data.rel and the 19 pl?smp.rel, and the
// Ginja models of the 101 Scene/map_*s.gj skies. A .rel file is relocated as apply_rel_relocations relocates it
// (MallocLoadFilePrc.cpp:1320), the data's address added to every slot its table gives, read by the importer's own
// reader (importer/relocs.cpp); an s.gj model as init_bin_model_request relocates it, the address added to each slot
// of the POF0 after its GJCM chunk whose word is not 0. Each tree compiles under the walks the game draws it with, the
// static walk and the motion walks, and the test prints what each compile left out, by the kit's counts. A tree with
// polygon lists that compiles to no triangles fails.
#include "disc_image.hpp"
#include "preburst_import.hpp"

#include <sonar/endian.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/sonar.h>

#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace {

using Bytes = std::vector<uint8_t>;

int failures = 0;

// Where the test puts each file's data: an address in the console's main memory, as the game's heap gives.
constexpr uint32_t data_base = 0x80800000u;

// What a file's compiles came to, summed.
struct Total {
    uint32_t trees = 0, nodes = 0, models = 0, triangles = 0;
};

// The counts of what a compile left out, by name, those not 0.
std::string left_out(const sl_ninja_model_counts& c) {
    const struct {
        const char* name;
        uint32_t value;
    } counts[] = {
        {"cpu_vertices", c.cpu_vertices},
        {"scrambled_vertices", c.scrambled_vertices},
        {"unwritten_reads", c.unwritten_reads},
        {"uncolored_reads", c.uncolored_reads},
        {"ignored_vertex_chunks", c.ignored_vertex_chunks},
        {"ignored_strip_chunks", c.ignored_strip_chunks},
        {"volume_chunks", c.volume_chunks},
        {"env_uv_strips", c.env_uv_strips},
        {"cp_overflows", c.cp_overflows},
        {"uncached_draws", c.uncached_draws},
        {"unreadable", c.unreadable},
        {"null_reads", c.null_reads},
        {"bad_parameters", c.bad_parameters},
        {"unset_vertex_state", c.unset_vertex_state},
        {"unset_material_state", c.unset_material_state},
        {"dropped_draws", c.dropped_draws},
        {"dropped_attributes", c.dropped_attributes},
        {"list_writes", c.list_writes},
    };
    std::string out;
    for (const auto& count : counts)
        if (count.value != 0)
            out += std::string(" ") + count.name + " " + std::to_string(count.value);
    return out.empty() ? " nothing" : out;
}

// The tree at address in data, compiled by compile with flags; one line printed for it.
void compile_tree(const char* path, const char* what, const Bytes& data, uint32_t address, bool ginja, uint32_t flags,
                  Total& total) {
    sl_ninja_buffer buffer{data.data(), data.size(), data_base};
    sl_ninja_source source{};
    source.struct_size = sizeof source;
    source.memory = sl_ninja_buffer_memory;
    source.user = &buffer;
    sl_ninja_model* model = nullptr;
    const sl_result result = ginja ? sl_ninja_compile_ginja(&source, address, flags, &model)
                                   : sl_ninja_compile_chunk(&source, address, flags, &model);
    const char* walk = (flags & SL_NINJA_COMPILE_MOTION) != 0 ? "motion" : "static";
    sl_ninja_model_counts counts{};
    counts.struct_size = sizeof counts;
    if (result != SL_OK || sl_ninja_model_get_counts(model, &counts) != SL_OK) {
        std::printf("preburst_ninja_disc: %s %s (%s walk): the compile fails, %s\n", path, what, walk,
                    sl_result_string(result));
        ++failures;
        sl_ninja_model_release(model);
        return;
    }
    const sl_ninja_model_node* nodes = nullptr;
    const uint32_t node_count = sl_ninja_model_nodes(model, &nodes);
    // A chunk model's polygon list is the pointer at its byte 4 (NJS_CNK_MODEL); a model without one only writes the
    // vertex cache, or is a shape key the shape motion blends from.
    uint32_t models = 0, polygon_lists = 0;
    for (uint32_t i = 0; i < node_count; ++i) {
        if (nodes[i].model == 0)
            continue;
        ++models;
        const uint64_t at = uint64_t{nodes[i].model} - data_base + 4;
        polygon_lists += !ginja && at + 4 <= data.size() && sl_load_be32(data.data() + at) != 0;
    }
    std::printf("  %s %s, %s walk: %u nodes, %u with models", path, what, walk, counts.nodes, models);
    if (!ginja)
        std::printf(", %u with polygon lists", polygon_lists);
    std::printf(", %u vertices, %u triangles, %u sections; left out:%s\n", counts.vertices, counts.triangles,
                counts.sections, left_out(counts).c_str());
    if (!ginja && polygon_lists != 0 && counts.triangles == 0) {
        std::printf("preburst_ninja_disc: %s %s (%s walk): polygon lists, and no triangles\n", path, what, walk);
        ++failures;
    }
    ++total.trees;
    total.models += models;
    total.nodes += counts.nodes;
    total.triangles += counts.triangles;
    sl_ninja_model_release(model);
}

// A .rel file in memory as apply_rel_relocations leaves it: its data with the address added to each slot, whatever
// the word holds, as the loader adds it; the slots, and the root's offset.
bool relocate_rel(const char* path, const Bytes& file, Bytes& data, std::set<uint64_t>& slots, uint32_t& root) {
    preburst_import::Relocatable rel;
    std::string error;
    if (!preburst_import::read_inline(file.data(), file.size(), preburst_import::Order::console, rel, error)) {
        std::printf("preburst_ninja_disc: %s: %s\n", path, error.c_str());
        ++failures;
        return false;
    }
    data.assign(file.begin(), file.begin() + rel.trailer.reloc_offset);
    for (uint64_t slot : rel.slots)
        sl_store_be32(data.data() + slot, sl_load_be32(data.data() + slot) + data_base);
    slots.insert(rel.slots.begin(), rel.slots.end());
    root = rel.trailer.root_offset;
    return true;
}

// The pointer at offset in relocated data, as an offset: false for a word no slot relocated, which is no pointer.
bool pointer_at(const Bytes& data, const std::set<uint64_t>& slots, uint64_t offset, uint32_t& address) {
    if (slots.count(offset) == 0 || offset + 4 > data.size())
        return false;
    address = sl_load_be32(data.data() + offset);
    return address >= data_base && address - data_base < data.size();
}

void check_total(const char* path, const Total& total, bool needs_triangles) {
    if (total.trees == 0 || (needs_triangles && total.triangles == 0)) {
        std::printf("preburst_ninja_disc: %s: %u trees compiled, %u triangles\n", path, total.trees, total.triangles);
        ++failures;
    }
}

// Effect_nt.rel: its root holds NJS_OBJECT *, the tree TEffClitical draws by the static walk
// (draw_chunk_object(*effect_rel), TEffClitical.cpp:53). An npc_*_data.rel's root holds its NJS_OBJECT *, which
// TObjNpcBase::render draws by the static walk or poses by its motion. Both walks for each.
void chunk_root_object(const char* path, const Bytes& file) {
    Bytes data;
    std::set<uint64_t> slots;
    uint32_t root = 0, object = 0;
    if (!relocate_rel(path, file, data, slots, root))
        return;
    if (!pointer_at(data, slots, root, object)) {
        std::printf("preburst_ninja_disc: %s: the root at byte %u holds no pointer\n", path, root);
        ++failures;
        return;
    }
    Total total;
    for (uint32_t flags : {0u, (uint32_t)SL_NINJA_COMPILE_MOTION})
        compile_tree(path, "the root's object", data, object, false, flags, total);
    check_total(path, total, true);
}

// A pl?smp.rel's root is char_creation_data_block (TCMCharacter.cpp:531): rows of 7 NJS_OBJECT *, the body's shape
// samples in row 0 and each head's in the rows after (bind_body_shape_nodes, bind_head_shape_nodes). The rows are the
// root's words that are pointers, up to the first that is not. Each sample is a tree of chunk models that the shape
// motion reads as the motion walks do, so they compile under that walk. Their models are vertex lists alone, the
// shape keys the motion blends from, and draw no triangles.
void chunk_shape_rows(const char* path, const Bytes& file) {
    Bytes data;
    std::set<uint64_t> slots;
    uint32_t root = 0, row = 0;
    if (!relocate_rel(path, file, data, slots, root))
        return;
    Total total;
    uint32_t rows = 0;
    for (; pointer_at(data, slots, root + rows * 4ull, row); ++rows) {
        for (uint32_t i = 0; i < 7; ++i) {
            uint32_t object = 0;
            if (!pointer_at(data, slots, row - data_base + i * 4ull, object)) {
                std::printf("preburst_ninja_disc: %s: row %u's sample %u is no pointer\n", path, rows, i);
                ++failures;
                continue;
            }
            const std::string what = "row " + std::to_string(rows) + " sample " + std::to_string(i);
            compile_tree(path, what.c_str(), data, object, false, SL_NINJA_COMPILE_MOTION, total);
        }
    }
    if (rows < 2) {
        std::printf("preburst_ninja_disc: %s: %u rows of shape samples, not a body's and a head's\n", path, rows);
        ++failures;
    }
    check_total(path, total, false);
}

// An s.gj file: a GJTL chunk, the texture list, and a GJCM chunk, the model, its NJS_OBJECT at the body's start,
// each followed by its POF0. The GJCM body is relocated by its POF0 and compiled under the static walk the sky's
// draw takes.
void ginja_sky(const char* path, const Bytes& file) {
    sl_ninja_chunk gjcm{}, pof0{};
    if (sl_ninja_find_chunk(file.data(), file.size(), "GJCM", &gjcm) == 0 ||
        sl_ninja_chunk_at(file.data(), file.size(), gjcm.next, &pof0) == 0 || std::string(pof0.tag, 4) != "POF0") {
        std::printf("preburst_ninja_disc: %s has no GJCM chunk with a POF0 after it\n", path);
        ++failures;
        return;
    }
    const uint8_t* body = static_cast<const uint8_t*>(gjcm.body);
    Bytes data(body, body + gjcm.size);
    uint32_t count = 0;
    std::vector<uint32_t> slots;
    const uint8_t* table = file.data() + gjcm.next;
    const size_t table_size = file.size() - gjcm.next;
    if (sl_ninja_pof0_read(table, table_size, nullptr, 0, &count) == SL_OK) {
        slots.resize(count);
        sl_ninja_pof0_read(table, table_size, slots.data(), count, &count);
    }
    if (slots.empty() || uint64_t{slots.back()} + 4 > data.size()) {
        std::printf("preburst_ninja_disc: %s: its POF0 holds %u slots for %zu bytes\n", path, count, data.size());
        ++failures;
        return;
    }
    for (uint32_t slot : slots)
        if (const uint32_t word = sl_load_be32(data.data() + slot); word != 0)
            sl_store_be32(data.data() + slot, word + data_base);
    Total total;
    compile_tree(path, "the model", data, data_base, true, 0, total);
    check_total(path, total, true);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: preburst_ninja_disc <the disc's folder>\n");
        return 2;
    }
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(argv[1], why)) {
        std::printf("preburst_ninja_disc: %s: skipped\n", why.c_str());
        return 77;
    }
    const struct {
        const char* pattern;
        void (*check)(const char*, const Bytes&);
        size_t files;
    } kinds[] = {
        {"Effect_nt.rel", chunk_root_object, 1},
        {"npc_*_data.rel", chunk_root_object, 14},
        {"pl?smp.rel", chunk_shape_rows, 19},
        {"Scene/map_*s.gj", ginja_sky, 101},
    };
    const std::vector<std::string> paths = disc.files();
    for (const auto& kind : kinds) {
        size_t files = 0;
        for (const std::string& path : paths) {
            if (!preburst_test::path_matches(kind.pattern, path.c_str()))
                continue;
            ++files;
            Bytes file;
            if (!disc.read(path.c_str(), file)) {
                std::printf("preburst_ninja_disc: %s could not be read\n", path.c_str());
                ++failures;
                continue;
            }
            kind.check(path.c_str(), file);
        }
        std::printf("preburst_ninja_disc: %zu files of %s\n", files, kind.pattern);
        if (files != kind.files) {
            std::printf("preburst_ninja_disc: %s: %zu files, not %zu\n", kind.pattern, files, kind.files);
            ++failures;
        }
    }
    if (failures != 0)
        std::printf("preburst_ninja_disc: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
