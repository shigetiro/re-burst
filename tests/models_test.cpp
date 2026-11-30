// SPDX-License-Identifier: GPL-3.0-or-later
// The importer's compile pass (importer/models.cpp) on the player's disc: every file a model converter converts, and
// every GSL, whose members' converters run in turn, compiled as the import compiles them. Four tests, by the first
// argument:
//
//   compiles  every tree and model compiles, and maps to the host offsets of the walk's objects; none has bad
//             parameters or unset vertex state but those named in allowed_notes. Prints each converter's counts, the
//             compile's time, the stores' sizes and what the Ginja models' kept bytes come to.
//   roundtrip each file's store, written and read, writes the same bytes again, and each of its models read back has
//             the key and the counts its compile gave and writes the same bytes.
//   offsets   each stored offset is one of an element of the walk whose host bytes are its console bytes converted
//             (the type's from_console), the pointers aside, and each node's host model pointer the model's offset.
//   classes   no unit is held by two files of different classes (importer/rules.cpp's classes, step 17f), whose
//             entries would differ at one path. Prints the files and members, the units and the distinct units by
//             class. Runs the walks alone, with no compile.
//   skin      each chunk model, far from the origin and seen from near it, at rest and in random poses: its GPU
//             vertices as core's skinning draws them, against the console's sum of their cache entries' writes
//             (sl_ninja_model_check_skin), within skin_tolerance. Prints each model off by more, and the most nodes one
//             vertex sums. skin-short does the same for every eighth file and the files of skin_files.
//
// Skipped (77) when the folder holds no image.
#include "disc_image.hpp"
#include "preburst_import.hpp"

#include <sonar/endian.h>
#include <sonar/hash.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/sonar.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using preburst_import::Bytes;
using preburst_import::ModelStore;
using preburst_import::ModelTally;

int failures = 0;

void fail(const std::string& what) {
    std::printf("preburst_models: %s\n", what.c_str());
    ++failures;
}

// The compiles whose bad parameters or unset vertex state the console's draw has too, each by its ModelNote::what:
// none on the disc.
const std::vector<std::string> allowed_notes = {};

bool allowed(const std::string& what) {
    for (const std::string& name : allowed_notes)
        if (what == name)
            return true;
    return false;
}

const preburst_import::Converter* model_converter(const char* path) {
    const preburst_import::Rule* rule = preburst_import::match(path);
    if (rule == nullptr || rule->kind != preburst_import::Kind::convert)
        return nullptr;
    const preburst_import::Converter* converter = preburst_import::find_converter(rule->recipe);
    return converter != nullptr && preburst_import::lays_out_models(*converter) ? converter : nullptr;
}

// One unit as the converter reported it, copied.
struct Captured {
    preburst_import::UnitKind kind;
    Bytes console;
    std::vector<sl_schema_walk_object> objects;
    Bytes host;
};

class CaptureSink final : public preburst_import::ModelSink {
  public:
    void unit(const preburst_import::ModelUnit& unit) override {
        units.push_back(
            Captured{unit.kind, Bytes(unit.console, unit.console + unit.console_size), *unit.objects, *unit.host});
    }
    void source(const char*, const char*) override {}
    std::vector<Captured> units;
};

// The element of the walk whose host bytes start at host, of a node's type or a model's: its console offset and type.
bool element_at(const Captured& unit, uint32_t host, bool node, uint64_t& console, const sl_schema_type*& type) {
    for (const sl_schema_walk_object& o : unit.objects) {
        if (o.kind != SL_SCHEMA_TARGET_STRUCT || host < o.host || host >= o.host + o.host_size)
            continue;
        if ((node ? !preburst_import::is_model_node(o.type) : !preburst_import::is_model_body(o.type)) ||
            (host - o.host) % o.type->host_size != 0)
            return false;
        console = o.console + (host - o.host) / o.type->host_size * o.type->console_size;
        type = o.type;
        return true;
    }
    return false;
}

struct Pointers {
    std::vector<sl_schema_ptr> ptrs;
};
int collect(void* user, const sl_schema_ptr* ptr) {
    static_cast<Pointers*>(user)->ptrs.push_back(*ptr);
    return 1;
}

// Whether the host bytes at host are the console's at console converted, each pointer member aside; model, where it
// is not null, gets the host's model pointer of a node.
bool converted(const Captured& unit, uint64_t console, uint32_t host, const sl_schema_type* type, uint64_t* model) {
    if (console + type->console_size > unit.console.size() || host + type->host_size > unit.host.size())
        return false;
    Bytes expected(type->host_size, 0), actual(unit.host.begin() + host, unit.host.begin() + host + type->host_size);
    type->from_console(expected.data(), unit.console.data() + console);
    Pointers pointers;
    if (type->visit != nullptr)
        type->visit(actual.data(), collect, &pointers);
    for (const sl_schema_ptr& p : pointers.ptrs) {
        if (model != nullptr && p.console_offset == 4) {
            uintptr_t value = 0;
            std::memcpy(&value, actual.data() + p.host_offset, sizeof value);
            *model = value;
        }
        std::memset(expected.data() + p.host_offset, 0, sizeof(void*));
        std::memset(actual.data() + p.host_offset, 0, sizeof(void*));
    }
    return expected == actual;
}

void check_offsets(const char* path, const preburst_import::Converter& converter, const Bytes& file,
                   const ModelStore& store, uint64_t& checked) {
    CaptureSink sink;
    std::string error;
    {
        const preburst_import::ModelSinkScope scope(&sink);
        Bytes host;
        if (!preburst_import::run_host(converter, path, file.data(), file.size(), host, error)) {
            fail(std::string(path) + ": " + error);
            return;
        }
    }
    if (sink.units.size() != store.units.size()) {
        fail(std::string(path) + ": " + std::to_string(sink.units.size()) + " units, the store " +
             std::to_string(store.units.size()));
        return;
    }
    for (size_t u = 0; u < store.units.size(); ++u) {
        const Captured& unit = sink.units[u];
        const preburst_import::StoredUnit& stored = store.units[u];
        const std::string where = std::string(path) + " unit " + std::to_string(u);
        if (stored.hash != sl_hash_xxh3(unit.host.data(), unit.host.size(), 0) || stored.size != unit.host.size()) {
            fail(where + ": the stored hash or size is not the host unit's");
            continue;
        }
        for (uint32_t c = stored.first_compile; c < stored.first_compile + stored.compile_count; ++c) {
            const preburst_import::StoredCompile& compile = store.compiles[c];
            const bool tree = compile.walk != preburst_import::ModelWalk::model;
            uint64_t console = 0;
            const sl_schema_type* type = nullptr;
            if (!element_at(unit, compile.host, tree, console, type) ||
                !converted(unit, console, compile.host, type, nullptr)) {
                fail(where + ": compile " + std::to_string(c) + "'s offset " + std::to_string(compile.host) +
                     " is not a converted element");
                continue;
            }
            ++checked;
            for (uint32_t n = compile.first_node; n < compile.first_node + compile.node_count; ++n) {
                const preburst_import::StoredNode& node = store.nodes[n];
                uint64_t host_model = 0;
                if (node.object != preburst_import::no_offset) {
                    if (!element_at(unit, node.object, true, console, type) ||
                        !converted(unit, console, node.object, type, &host_model)) {
                        fail(where + ": node " + std::to_string(n) + "'s offset " + std::to_string(node.object) +
                             " is not a converted node");
                        continue;
                    }
                    ++checked;
                    if (node.model != preburst_import::no_offset && host_model != node.model)
                        fail(where + ": node " + std::to_string(n) + "'s host model pointer is " +
                             std::to_string(host_model) + ", the stored offset " + std::to_string(node.model));
                }
                if (node.model != preburst_import::no_offset) {
                    if (!element_at(unit, node.model, false, console, type) ||
                        !converted(unit, console, node.model, type, nullptr)) {
                        fail(where + ": node " + std::to_string(n) + "'s model offset " + std::to_string(node.model) +
                             " is not a converted model");
                        continue;
                    }
                    ++checked;
                }
            }
        }
    }
}

void check_roundtrip(const char* path, const ModelStore& store, uint64_t& checked) {
    Bytes bytes, again;
    preburst_import::write_model_store(store, bytes);
    ModelStore read;
    std::string error;
    if (!preburst_import::read_model_store(bytes.data(), bytes.size(), read, error)) {
        fail(std::string(path) + ": the store does not read back: " + error);
        return;
    }
    preburst_import::write_model_store(read, again);
    if (again != bytes || read.compile_version != store.compile_version || read.pointer_size != store.pointer_size ||
        read.units.size() != store.units.size() || read.compiles.size() != store.compiles.size() ||
        read.nodes.size() != store.nodes.size() || read.models.size() != store.models.size())
        fail(std::string(path) + ": the store read back is not the one written");
    // The store's bytes cut short are refused.
    if (bytes.size() > 40 && preburst_import::read_model_store(bytes.data(), bytes.size() - 8, read, error))
        fail(std::string(path) + ": the store less its last 8 bytes reads");
    for (size_t i = 0; i < store.models.size(); ++i) {
        const preburst_import::StoredModel& kept = store.models[i];
        sl_ninja_model* model = nullptr;
        const sl_result result = sl_ninja_model_read(kept.bytes.data(), kept.bytes.size(), &model);
        sl_ninja_model_counts counts{};
        counts.struct_size = sizeof counts;
        if (result != SL_OK || sl_ninja_model_get_counts(model, &counts) != SL_OK) {
            fail(std::string(path) + ": model " + std::to_string(i) + " does not read: " + sl_result_string(result));
            sl_ninja_model_release(model);
            continue;
        }
        Bytes written(sl_ninja_model_write(model, nullptr, 0));
        sl_ninja_model_write(model, written.data(), written.size());
        if (sl_ninja_model_key(model) != kept.key || std::memcmp(&counts, &kept.counts, sizeof counts) != 0 ||
            written != kept.bytes)
            fail(std::string(path) + ": model " + std::to_string(i) + " read back has another key, counts or bytes");
        else
            ++checked;
        sl_ninja_model_release(model);
    }
}

// The units each model file's walk reports, by the class of the file (preburst_import::model_class), for the classes
// test: a unit two files of different classes hold would have two entries at one path, which the import refuses.
class ClassSink final : public preburst_import::ModelSink {
  public:
    void source(const char*, const char* path) override {
        path_ = path;
        cls_ = preburst_import::model_class(path);
    }
    void unit(const preburst_import::ModelUnit& unit) override {
        if (seen_.insert(path_).second)
            ++files[cls_];
        ++units[cls_];
        const uint64_t hash = sl_hash_xxh3(unit.host->data(), unit.host->size(), 0);
        const auto [at, added] = held_.emplace(hash, std::make_pair(cls_, path_));
        if (added)
            ++distinct[cls_];
        else if (at->second.first != cls_)
            fail(path_ + " and " + at->second.second + " hold the same unit, " + std::to_string(unit.host->size()) +
                 " bytes, in files of the classes " + preburst_import::class_name(cls_) + " and " +
                 preburst_import::class_name(at->second.first));
    }
    uint64_t files[SL_DRAW_CLASS_HUD + 1] = {}, units[SL_DRAW_CLASS_HUD + 1] = {}, distinct[SL_DRAW_CLASS_HUD + 1] = {};

  private:
    std::string path_;
    sl_draw_class cls_ = SL_DRAW_CLASS_UNKNOWN;
    std::set<std::string> seen_; // the files and members that reported a unit
    std::map<uint64_t, std::pair<sl_draw_class, std::string>> held_;
};

// The classes test: every model file's walk, with the units it reports counted by class.
int classes_mode(const preburst_test::DiscImage& disc) {
    ClassSink sink;
    uint64_t files = 0;
    for (const std::string& path : disc.files()) {
        const preburst_import::Converter* converter = model_converter(path.c_str());
        if (converter == nullptr)
            continue;
        Bytes file, host;
        std::string error;
        if (!disc.read(path.c_str(), file)) {
            fail(path + " could not be read");
            continue;
        }
        ++files;
        const preburst_import::ModelSinkScope scope(&sink);
        sink.source(converter->recipe, path.c_str());
        if (!preburst_import::run_host(*converter, path.c_str(), file.data(), file.size(), host, error))
            fail(path + ": " + error);
    }
    for (uint32_t c = 0; c <= SL_DRAW_CLASS_HUD; ++c)
        if (sink.files[c] != 0)
            std::printf("preburst_models: class %s: %llu files and members with units, %llu units, %llu distinct\n",
                        preburst_import::class_name(static_cast<sl_draw_class>(c)),
                        static_cast<unsigned long long>(sink.files[c]), static_cast<unsigned long long>(sink.units[c]),
                        static_cast<unsigned long long>(sink.distinct[c]));
    std::printf("preburst_models: %llu files of model converters\n", static_cast<unsigned long long>(files));
    if (files == 0)
        fail("no file of a model converter on the disc");
    if (failures != 0)
        std::printf("preburst_models: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

// ---- The skin sweep ----

// How far, in eye space, a vertex core skins may be from the console's sum: its floats' rounding, far from the origin.
constexpr float skin_tolerance = 0.01f;
// Random poses each chunk model is checked in, past its rest pose.
constexpr uint32_t skin_poses = 3;
// The files skin-short checks besides every eighth: the city's people and the principal (gsl_city.gsl's model 629),
// the forest's, the players' sample parts and the maker's.
const std::vector<std::string> skin_files = {"gsl_city.gsl", "gsl_forest01.gsl", "plZsmpnj.afs", "pm_mdl.bml"};

struct SkinTotals {
    uint64_t models = 0, vertices = 0, over_models = 0, partial = 0;
    float position = 0.0f, normal = 0.0f;
    std::string worst;
    uint32_t most_nodes[10] = {}; // models by the most nodes one of their vertices sums, 9 for 9 or more
};

sl_mat34 multiply(const sl_mat34& a, const sl_mat34& b) {
    sl_mat34 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j)
            r.m[i][j] =
                a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + (j == 3 ? a.m[i][3] : 0.0f);
    return r;
}

uint64_t next_random(uint64_t& state) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

// Each chunk model of the store checked at rest and in skin_poses random poses: every node turned by up to 45 degrees
// about each axis, the root at a town's distance from the origin, the eye near it and turned.
void check_skin(const std::string& path, const ModelStore& store, SkinTotals& totals) {
    const float c = std::cos(0.6f), s = std::sin(0.6f);
    const float at[3] = {2400.0f, 30.0f, -3600.0f}, eye[3] = {2420.0f, 45.0f, -3530.0f};
    sl_mat34 turn = {{{c, 0.0f, -s, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {s, 0.0f, c, 0.0f}}};
    sl_mat34 back = {{{1.0f, 0.0f, 0.0f, -eye[0]}, {0.0f, 1.0f, 0.0f, -eye[1]}, {0.0f, 0.0f, 1.0f, -eye[2]}}};
    const sl_mat34 view = multiply(turn, back);
    const sl_mat34 place = {{{1.0f, 0.0f, 0.0f, at[0]}, {0.0f, 1.0f, 0.0f, at[1]}, {0.0f, 0.0f, 1.0f, at[2]}}};
    const sl_mat34 root = multiply(view, place);
    for (const preburst_import::StoredCompile& compile : store.compiles) {
        if (compile.format != preburst_import::ModelFormat::chunk)
            continue;
        bool first = true;
        for (const preburst_import::StoredCompile& other : store.compiles)
            if (&other != &compile && other.model == compile.model && &other < &compile)
                first = false;
        if (!first) // a model several compiles share is checked once
            continue;
        const preburst_import::StoredModel& kept = store.models[compile.model];
        sl_ninja_model* model = nullptr;
        if (sl_ninja_model_read(kept.bytes.data(), kept.bytes.size(), &model) != SL_OK) {
            fail(path + ": model " + std::to_string(compile.model) + " does not read");
            continue;
        }
        const sl_ninja_model_node* nodes = nullptr;
        const uint32_t count = sl_ninja_model_nodes(model, &nodes);
        std::vector<sl_ninja_node> pose(count);
        std::vector<sl_mat34> matrices(count);
        sl_ninja_skin_check worst{};
        uint32_t over = 0;
        uint64_t state = kept.key | 1u;
        bool ok = true;
        for (uint32_t p = 0; ok && p <= skin_poses; ++p) {
            for (uint32_t n = 0; n < count; ++n) {
                pose[n] = nodes[n].node;
                if (p == 0 || (pose[n].flags & SL_NINJA_EVAL_QUATERNION))
                    continue;
                pose[n].flags &= ~SL_NINJA_EVAL_UNIT_ANG;
                for (int a = 0; a < 3; ++a)
                    pose[n].angles[a] += static_cast<int32_t>(next_random(state) % 0x4001u) - 0x2000;
            }
            sl_ninja_pose(model, pose.data(), &root, matrices.data(), count);
            sl_ninja_skin_check check{};
            check.struct_size = sizeof check;
            if (sl_ninja_model_check_skin(model, matrices.data(), count, &view, skin_tolerance, &check) != SL_OK) {
                fail(path + ": model " + std::to_string(compile.model) + " could not be checked");
                ok = false;
                break;
            }
            if (p == 0)
                worst = check;
            over = std::max(over, check.over);
            worst.position = std::max(worst.position, check.position);
            worst.normal = std::max(worst.normal, check.normal);
        }
        sl_ninja_model_counts counts{};
        counts.struct_size = sizeof counts;
        sl_ninja_model_get_counts(model, &counts);
        sl_ninja_model_release(model);
        if (!ok)
            continue;
        ++totals.models;
        totals.vertices += worst.vertices;
        totals.partial += worst.partial;
        ++totals.most_nodes[std::min(worst.most_nodes, 9u)];
        char line[512];
        std::snprintf(line, sizeof line,
                      "%s model %u key %016llx: %u nodes, %u GPU vertices, %u CPU, position off %.4f, normal off "
                      "%.4f, %u over, most nodes %u, partial weights %u, terms %u",
                      path.c_str(), compile.model, static_cast<unsigned long long>(kept.key), count, worst.vertices,
                      counts.cpu_vertices, worst.position, worst.normal, over, worst.most_nodes, worst.partial,
                      counts.term_vertices);
        if (worst.position > totals.position) {
            totals.position = worst.position;
            totals.worst = line;
        }
        totals.normal = std::max(totals.normal, worst.normal);
        if (over != 0) {
            ++totals.over_models;
            std::printf("preburst_models: skin: %s\n", line);
        }
    }
}

// The bytes of a Ginja model that are not its layouts' (sl_ninja_model_write's layout, kits/ninja): what a load that
// takes the layouts from the package's host bytes would keep of it. Its header is 32 bytes and its counts 25 words;
// then come its nodes, snapshots, three lists of visits, the visits' sections, its sections, the nodes' coordinate
// arrays and the arrays' count (compile version 4).
uint64_t ginja_kept_bytes(const Bytes& b, bool& ok) {
    ok = false;
    size_t at = 32 + 100;
    const auto count = [&](size_t each) {
        if (at + 4 > b.size())
            return false;
        const uint64_t n = sl_load_le32(b.data() + at);
        at += 4 + n * each;
        return at <= b.size();
    };
    if (!count(72) || !count(168) || !count(24) || !count(24) || !count(24) || !count(4) || !count(20) || !count(8))
        return 0;
    at += 4;
    if (at > b.size())
        return 0;
    ok = true;
    return at;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr,
                     "usage: preburst_models_test compiles|roundtrip|offsets|classes|skin|skin-short <the disc's "
                     "folder>\n");
        return 2;
    }
    const std::string mode = argv[1];
    const bool skin = mode == "skin" || mode == "skin-short";
    if (mode != "compiles" && mode != "roundtrip" && mode != "offsets" && mode != "classes" && !skin) {
        std::fprintf(stderr, "preburst_models_test: no test %s\n", mode.c_str());
        return 2;
    }
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(argv[2], why)) {
        std::printf("preburst_models: %s: skipped\n", why.c_str());
        return 77;
    }
    if (mode == "classes")
        return classes_mode(disc);
    std::vector<std::pair<std::string, ModelTally>> tallies;
    std::vector<preburst_import::ModelNote> notes;
    uint64_t files = 0, store_bytes = 0, checked = 0, ginja_bytes = 0, ginja_kept = 0, ginja_models = 0;
    SkinTotals skin_totals;
    uint64_t model_files = 0;
    const auto start = std::chrono::steady_clock::now();
    for (const std::string& path : disc.files()) {
        const preburst_import::Converter* converter = model_converter(path.c_str());
        if (converter == nullptr)
            continue;
        if (mode == "skin-short" && model_files++ % 8 != 0 &&
            std::find(skin_files.begin(), skin_files.end(), path) == skin_files.end())
            continue;
        Bytes file;
        if (!disc.read(path.c_str(), file)) {
            fail(path + " could not be read");
            continue;
        }
        ++files;
        ModelStore store;
        std::string error;
        if (!preburst_import::compile_models(*converter, path.c_str(), file.data(), file.size(), store, tallies, &notes,
                                             error)) {
            fail(path + ": " + error);
            continue;
        }
        Bytes bytes;
        preburst_import::write_model_store(store, bytes);
        store_bytes += bytes.size();
        for (size_t i = 0; i < store.models.size(); ++i) {
            bool ginja = false;
            for (const preburst_import::StoredCompile& compile : store.compiles)
                if (compile.model == i) {
                    ginja = compile.format == preburst_import::ModelFormat::ginja;
                    break;
                }
            if (!ginja)
                continue;
            bool ok = false;
            const uint64_t kept = ginja_kept_bytes(store.models[i].bytes, ok);
            if (!ok) {
                fail(path + ": Ginja model " + std::to_string(i) + "'s bytes do not hold the layout read");
                continue;
            }
            ++ginja_models;
            ginja_bytes += store.models[i].bytes.size();
            ginja_kept += kept;
        }
        if (mode == "roundtrip")
            check_roundtrip(path.c_str(), store, checked);
        else if (mode == "offsets")
            check_offsets(path.c_str(), *converter, file, store, checked);
        else if (skin)
            check_skin(path, store, skin_totals);
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    uint64_t compiles = 0;
    for (const auto& [recipe, t] : tallies) {
        if (t.units == 0)
            continue;
        compiles += t.compiles;
        std::printf("preburst_models: %s: %u units, %u trees, %u models alone, %u compiles, %u kept (%llu bytes), %u "
                    "sections, %u triangles, bad_parameters %u, unset_vertex_state %u, unset_material_state %u, "
                    "hidden_reads %u, %zu failures, %.3f s\n",
                    recipe.c_str(), t.units, t.trees, t.singles, t.compiles, t.kept,
                    static_cast<unsigned long long>(t.model_bytes), t.sections, t.triangles, t.bad_parameters,
                    t.unset_vertex_state, t.unset_material_state, t.hidden_reads, t.failures.size(), t.seconds);
        for (const std::string& failure : t.failures)
            fail(failure);
    }
    if (mode == "compiles") {
        for (const preburst_import::ModelNote& note : notes) {
            if (allowed(note.what))
                continue;
            fail(note.what + ": bad_parameters " + std::to_string(note.counts.bad_parameters) +
                 ", unset_vertex_state " + std::to_string(note.counts.unset_vertex_state));
        }
    }
    std::printf("preburst_models: %llu files, %llu compiles, stores %llu bytes, %.3f s in all\n",
                static_cast<unsigned long long>(files), static_cast<unsigned long long>(compiles),
                static_cast<unsigned long long>(store_bytes), seconds);
    std::printf("preburst_models: %llu Ginja models kept, %llu bytes, of which %llu not their layouts\n",
                static_cast<unsigned long long>(ginja_models), static_cast<unsigned long long>(ginja_bytes),
                static_cast<unsigned long long>(ginja_kept));
    if (skin) {
        checked = skin_totals.models;
        std::printf("preburst_models: skin: %llu chunk models, %llu GPU vertices, %llu of partial weights; %llu off by "
                    "more than %.3f; at most %.4f off, normals %.4f\n",
                    static_cast<unsigned long long>(skin_totals.models),
                    static_cast<unsigned long long>(skin_totals.vertices),
                    static_cast<unsigned long long>(skin_totals.partial),
                    static_cast<unsigned long long>(skin_totals.over_models), skin_tolerance, skin_totals.position,
                    skin_totals.normal);
        if (!skin_totals.worst.empty())
            std::printf("preburst_models: skin: the worst: %s\n", skin_totals.worst.c_str());
        std::printf("preburst_models: skin: models by the most nodes one vertex sums:");
        for (uint32_t n = 0; n < 10; ++n)
            std::printf(" %u%s: %u", n, n == 9 ? "+" : "", skin_totals.most_nodes[n]);
        std::printf("\n");
        if (skin_totals.over_models != 0)
            fail(std::to_string(skin_totals.over_models) + " chunk models skinned off the console's sum");
    }
    if (mode != "compiles")
        std::printf("preburst_models: %s: %llu checked\n", mode.c_str(), static_cast<unsigned long long>(checked));
    if (files == 0)
        fail("no file of a model converter on the disc");
    if (mode != "compiles" && checked == 0)
        fail("nothing checked");
    if (failures != 0)
        std::printf("preburst_models: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
