// SPDX-License-Identifier: GPL-3.0-or-later
// The compiled models (step 17b; docs/architecture.md, The importer): each tree and model a converter lays out,
// compiled by sonarlib's Ninja kit from the console's bytes, and the store that keeps them by the hash of the host's
// bytes they were laid out in, with the host offsets of each root and node model that the load binds (step 17c).
//
// The store's bytes, every field little-endian at a fixed place:
//
//   header, 40 bytes: the bytes "PBMS"; u32 store_version (1); u32 compile_version (sl_ninja_compile_version); u32
//     pointer_size, the host's that the offsets are for; u32 counts of units, compiles, nodes and models; u32 the
//     store's total size; u32 0.
//   units, 24 bytes each: u64 the host unit's xxh3 (seed 0); u32 its size; u32 its UnitKind; u32 its first compile
//     and u32 its compiles' count.
//   compiles, 24 bytes each: u32 the root's or model's host offset; u32 ModelWalk; u32 ModelFormat; u32 its model's
//     index; u32 its first node and u32 its nodes' count.
//   nodes, 8 bytes each: u32 the NJS_OBJECT's host offset and u32 its model's, 0xFFFFFFFF for none.
//   models, 16 bytes each: u64 sl_ninja_model_key; u32 the offset of its bytes from the store's start; u32 their size.
//   each model's bytes, sl_ninja_model_write's, at an offset a multiple of 8, zeros between.
#include "preburst_import.hpp"

#include "preburst.schema.h"

#include <sonar/hash.h>
#include <sonar/sonar.h>

#include <algorithm>
#include <chrono>
#include <map>

namespace preburst_import {

namespace {

thread_local ModelSink* current_sink = nullptr;

} // namespace

ModelSinkScope::ModelSinkScope(ModelSink* sink) : previous_(current_sink) { current_sink = sink; }
ModelSinkScope::~ModelSinkScope() { current_sink = previous_; }
ModelSink* model_sink() { return current_sink; }

bool is_model_node(const sl_schema_type* type) {
    return type == &preburst_NjsChunkObject_type || type == &preburst_GinjaObject_type;
}
bool is_model_body(const sl_schema_type* type) {
    return type == &preburst_NjsCnkModel_type || type == &preburst_SceneModel_type;
}

sl_result compile_console_model(const uint8_t* data, size_t size, uint32_t address, ModelFormat format, uint32_t flags,
                                sl_ninja_model** out) {
    sl_ninja_buffer buffer{data, size, model_data_base};
    sl_ninja_source source{};
    source.struct_size = sizeof source;
    source.memory = sl_ninja_buffer_memory;
    source.user = &buffer;
    return format == ModelFormat::ginja ? sl_ninja_compile_ginja(&source, address, flags, out)
                                        : sl_ninja_compile_chunk(&source, address, flags, out);
}

namespace {

constexpr uint8_t store_magic[4] = {'P', 'B', 'M', 'S'};
constexpr uint32_t store_version = 1;
constexpr size_t header_size = 40, unit_size = 24, compile_size = 24, node_size = 8, model_size = 16;

std::string hex(uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof text, "0x%llx", static_cast<unsigned long long>(value));
    return text;
}

const char* walk_name(ModelWalk walk) {
    switch (walk) {
    case ModelWalk::tree_static: return "static walk";
    case ModelWalk::tree_motion: return "motion walk";
    case ModelWalk::model: return "the model alone";
    }
    return "?";
}

// One element of the walk's objects the compiles read: a tree's node or a model.
struct Element {
    uint64_t console;
    size_t host;
    const sl_schema_type* type;
};

ModelFormat format_of(const sl_schema_type* type) {
    return type == &preburst_GinjaObject_type || type == &preburst_SceneModel_type ? ModelFormat::ginja
                                                                                   : ModelFormat::chunk;
}

// The nodes' child and sibling pointers (NjsChunkObject and GinjaObject in importer/preburst.schema).
constexpr uint64_t child_offset = 0x2C, sibling_offset = 0x30;

class CompileSink final : public ModelSink {
  public:
    CompileSink(ModelStore& store, std::vector<std::pair<std::string, ModelTally>>& tallies,
                std::vector<ModelNote>* notes)
        : tallies_(tallies), notes_(notes) {
        use(store);
    }

    // Adds the units after this to store, whose models are kept apart from the stores' before it.
    void use(ModelStore& store) {
        store_ = &store;
        keys_.clear();
        for (uint32_t i = 0; i < store.models.size(); ++i)
            keys_.emplace(store.models[i].key, i);
    }

    void source(const char* recipe, const char* path) override {
        tally_ = &tally(recipe);
        path_ = path;
        unit_ = 0;
    }

    void unit(const ModelUnit& unit) override {
        ModelTally& t = *tally_;
        ++t.units;
        const std::string what = path_ + " unit " + std::to_string(unit_++) +
                                 (unit.kind == UnitKind::chunk ? " (a chunk's body)" : " (the file)");
        if (unit.host->size() > UINT32_MAX || unit.console_size > UINT32_MAX) {
            t.failures.push_back(what + ": larger than the store's offsets hold");
            return;
        }
        // The console's bytes as the game's loader leaves them: the data's address added to every slot.
        Bytes data(unit.console, unit.console + unit.console_size);
        for (const uint32_t slot : *unit.slots)
            if (uint64_t{slot} + 4 <= data.size())
                sl_store_be32(data.data() + slot, sl_load_be32(data.data() + slot) + model_data_base);
        elements_.clear();
        for (const sl_schema_walk_object& object : *unit.objects) {
            if (object.kind != SL_SCHEMA_TARGET_STRUCT || !(is_model_node(object.type) || is_model_body(object.type)))
                continue;
            const uint64_t step = object.type->console_size;
            for (uint64_t i = 0; i * step < object.console_size; ++i)
                elements_.push_back(
                    Element{object.console + i * step, object.host + i * object.type->host_size, object.type});
        }
        std::sort(elements_.begin(), elements_.end(),
                  [](const Element& a, const Element& b) { return a.console < b.console; });
        slots_.assign(unit.slots->begin(), unit.slots->end());
        std::sort(slots_.begin(), slots_.end());
        const auto listed = [&](uint64_t at) {
            return at <= UINT32_MAX && std::binary_search(slots_.begin(), slots_.end(), static_cast<uint32_t>(at));
        };
        std::vector<uint64_t> reached;
        for (const Element& e : elements_) {
            if (!is_model_node(e.type))
                continue;
            for (const uint64_t field : {child_offset, sibling_offset})
                if (listed(e.console + field) && e.console + field + 4 <= unit.console_size)
                    reached.push_back(sl_load_be32(unit.console + e.console + field));
        }
        std::sort(reached.begin(), reached.end());
        StoredUnit stored{sl_hash_xxh3(unit.host->data(), unit.host->size(), 0),
                          static_cast<uint32_t>(unit.host->size()), unit.kind,
                          static_cast<uint32_t>(store_->compiles.size()), 0};
        for (const Element& e : elements_) {
            if (is_model_node(e.type)) {
                if (std::binary_search(reached.begin(), reached.end(), e.console))
                    continue;
                ++t.trees;
                compile(t, what, data, e, ModelWalk::tree_static);
                compile(t, what, data, e, ModelWalk::tree_motion);
            } else {
                ++t.singles;
                compile(t, what, data, e, ModelWalk::model);
            }
        }
        stored.compile_count = static_cast<uint32_t>(store_->compiles.size()) - stored.first_compile;
        store_->units.push_back(stored);
    }

    ModelTally& tally(const char* recipe) {
        for (auto& [name, tally] : tallies_)
            if (name == recipe)
                return tally;
        tallies_.emplace_back(recipe, ModelTally{});
        return tallies_.back().second;
    }

  private:
    // The host offset of the element at a console address, or no_offset when no element of the walk's starts there.
    uint32_t host_of(uint32_t address, bool node) const {
        if (address < model_data_base)
            return no_offset;
        const uint64_t at = address - model_data_base;
        const auto it = std::lower_bound(elements_.begin(), elements_.end(), at,
                                         [](const Element& e, uint64_t v) { return e.console < v; });
        if (it == elements_.end() || it->console != at || is_model_node(it->type) != node)
            return no_offset;
        return static_cast<uint32_t>(it->host);
    }

    void compile(ModelTally& t, const std::string& unit, const Bytes& data, const Element& e, ModelWalk walk) {
        const auto start = std::chrono::steady_clock::now();
        uint32_t flags = SL_NINJA_COMPILE_ALL_NODES;
        if (walk == ModelWalk::tree_motion)
            flags |= SL_NINJA_COMPILE_MOTION;
        else if (walk == ModelWalk::model)
            flags |= SL_NINJA_COMPILE_MODEL;
        const ModelFormat format = format_of(e.type);
        const std::string what = unit + ", the " + (format == ModelFormat::ginja ? "Ginja " : "chunk ") +
                                 (walk == ModelWalk::model ? "model" : "tree") + " at " + hex(e.console) + ", " +
                                 walk_name(walk);
        sl_ninja_model* model = nullptr;
        const sl_result result = compile_console_model(
            data.data(), data.size(), model_data_base + static_cast<uint32_t>(e.console), format, flags, &model);
        sl_ninja_model_counts counts{};
        counts.struct_size = sizeof counts;
        if (result != SL_OK || sl_ninja_model_get_counts(model, &counts) != SL_OK) {
            t.failures.push_back(what + ": the compile fails, " + sl_result_string(result));
            sl_ninja_model_release(model);
            return;
        }
        const sl_ninja_model_node* nodes = nullptr;
        const uint32_t node_count = sl_ninja_model_nodes(model, &nodes);
        StoredCompile stored{
            static_cast<uint32_t>(e.host), walk, format, 0, static_cast<uint32_t>(store_->nodes.size()), node_count};
        std::vector<StoredNode> offsets;
        offsets.reserve(node_count);
        for (uint32_t i = 0; i < node_count; ++i) {
            StoredNode node{no_offset, no_offset};
            if (nodes[i].address != 0 && (node.object = host_of(nodes[i].address, true)) == no_offset) {
                t.failures.push_back(what + ": node " + std::to_string(i) + "'s NJS_OBJECT at " +
                                     hex(nodes[i].address - model_data_base) + " is not one the walk laid out");
                sl_ninja_model_release(model);
                return;
            }
            if (nodes[i].model != 0 && (node.model = host_of(nodes[i].model, false)) == no_offset) {
                t.failures.push_back(what + ": node " + std::to_string(i) + "'s model at " +
                                     hex(nodes[i].model - model_data_base) + " is not one the walk laid out");
                sl_ninja_model_release(model);
                return;
            }
            offsets.push_back(node);
        }
        const uint64_t key = sl_ninja_model_key(model);
        if (const auto it = keys_.find(key); it != keys_.end()) {
            stored.model = it->second;
        } else {
            StoredModel kept{key, Bytes(sl_ninja_model_write(model, nullptr, 0)), counts};
            if (kept.bytes.empty() ||
                sl_ninja_model_write(model, kept.bytes.data(), kept.bytes.size()) != kept.bytes.size()) {
                t.failures.push_back(what + ": the model cannot be written");
                sl_ninja_model_release(model);
                return;
            }
            stored.model = static_cast<uint32_t>(store_->models.size());
            keys_.emplace(key, stored.model);
            ++t.kept;
            t.sections += counts.sections;
            t.triangles += counts.triangles;
            t.model_bytes += kept.bytes.size();
            store_->models.push_back(std::move(kept));
        }
        sl_ninja_model_release(model);
        store_->nodes.insert(store_->nodes.end(), offsets.begin(), offsets.end());
        store_->compiles.push_back(stored);
        ++t.compiles;
        t.bad_parameters += counts.bad_parameters;
        t.unset_vertex_state += counts.unset_vertex_state;
        t.unset_material_state += counts.unset_material_state;
        t.hidden_reads += counts.hidden_reads;
        if (notes_ != nullptr && (counts.bad_parameters != 0 || counts.unset_vertex_state != 0))
            notes_->push_back(ModelNote{what, counts});
        t.seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }

    ModelStore* store_ = nullptr;
    std::vector<std::pair<std::string, ModelTally>>& tallies_;
    std::vector<ModelNote>* notes_;
    std::map<uint64_t, uint32_t> keys_;
    ModelTally* tally_ = nullptr;
    std::string path_;
    uint32_t unit_ = 0;
    std::vector<Element> elements_;
    std::vector<uint32_t> slots_;
};

// Each unit's models compiled into a store of that unit alone, and written as its entry beside the converted file.
class EntrySink final : public ModelSink {
  public:
    EntrySink(sl_import_output* out, std::vector<std::pair<std::string, ModelTally>>& tallies,
              std::vector<ModelNote>* notes)
        : out_(out), compile_(store_, tallies, notes) {}

    void source(const char* recipe, const char* path) override { compile_.source(recipe, path); }

    void unit(const ModelUnit& unit) override {
        if (failure_ != SL_OK)
            return;
        store_ = ModelStore{};
        store_.compile_version = sl_ninja_compile_version();
        store_.pointer_size = sizeof(void*);
        compile_.use(store_);
        compile_.unit(unit);
        if (store_.units.empty())
            return; // too large for the store, which the tally's failures name
        write_model_store(store_, bytes_);
        const std::string path = model_entry_path(store_.units.front().hash);
        const sl_result r = sl_import_write_entry(out_, path.c_str(), bytes_.data(), bytes_.size());
        if (r != SL_OK) {
            failure_ = r;
            error_ = "cannot add " + path + ", the models of a unit it lays out: " + sl_result_string(r);
        }
    }

    sl_result failure() const { return failure_; }
    const std::string& error() const { return error_; }

  private:
    sl_import_output* out_;
    ModelStore store_;
    CompileSink compile_;
    Bytes bytes_;
    sl_result failure_ = SL_OK;
    std::string error_;
};

// The sink of a converter that does not lay out models: a unit it reports is a converter lays_out_models leaves out.
class NoModelsSink final : public ModelSink {
  public:
    void source(const char*, const char*) override {}
    void unit(const ModelUnit&) override { reported_ = true; }
    bool reported() const { return reported_; }

  private:
    bool reported_ = false;
};

// The recipes whose converters lay out models (importer/converters.cpp), and gsl, whose members' converters do.
constexpr const char* model_recipes[] = {"rel.njs_object",   "ninja.chunks",      "bml.ninja", "bml-packed.ninja",
                                         "bml-sector.ninja", "rel.shape_samples", "afs.ninja", "afs-prs.ninja",
                                         "rel.scene",        "rel.radar",         "gsl"};

void fnv(uint32_t& hash, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        hash ^= (value >> (8 * i)) & 0xFF;
        hash *= 16777619u;
    }
}

void put32(Bytes& out, uint32_t value) {
    const size_t at = out.size();
    out.resize(at + 4);
    sl_store_le32(out.data() + at, value);
}
void put64(Bytes& out, uint64_t value) {
    put32(out, static_cast<uint32_t>(value));
    put32(out, static_cast<uint32_t>(value >> 32));
}
uint64_t get64(const uint8_t* p) { return sl_load_le32(p) | uint64_t{sl_load_le32(p + 4)} << 32; }

} // namespace

bool compile_models(const Converter& converter, const char* path, const uint8_t* file, size_t size, ModelStore& store,
                    std::vector<std::pair<std::string, ModelTally>>& tallies, std::vector<ModelNote>* notes,
                    std::string& error) {
    store.compile_version = sl_ninja_compile_version();
    store.pointer_size = sizeof(void*);
    CompileSink sink(store, tallies, notes);
    sink.source(converter.recipe, path);
    const ModelSinkScope scope(&sink);
    Bytes host;
    return run_host(converter, path, file, size, host, error);
}

bool lays_out_models(const Converter& converter) {
    for (const char* recipe : model_recipes)
        if (std::strcmp(converter.recipe, recipe) == 0)
            return true;
    return false;
}

std::string model_entry_path(uint64_t unit_hash) {
    char text[40];
    std::snprintf(text, sizeof text, "preburst/models/%016llx", static_cast<unsigned long long>(unit_hash));
    return text;
}

uint32_t model_entry_version(uint32_t version) {
    uint32_t hash = 2166136261u;
    fnv(hash, version);
    fnv(hash, store_version);
    fnv(hash, sl_ninja_compile_version());
    return hash;
}

sl_result convert_with_models(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    const ModelEntries& entries = *static_cast<const ModelEntries*>(user);
    const Converter& converter = *entries.converter;
    if (!lays_out_models(converter)) {
        NoModelsSink sink;
        const ModelSinkScope scope(&sink);
        const sl_result r = converter.convert(entries.user, inputs, sizes, out);
        if (r == SL_OK && sink.reported())
            return convert_failed(entries.user, SL_ERROR_INVALID_ARGUMENT,
                                  std::string("the converter ") + converter.recipe +
                                      " lays out models, which lays_out_models (importer/models.cpp) has to name");
        return r;
    }
    EntrySink sink(out, *entries.tallies, entries.notes);
    sink.source(converter.recipe, entries.path);
    const ModelSinkScope scope(&sink);
    const sl_result r = converter.convert(entries.user, inputs, sizes, out);
    if (r == SL_OK && sink.failure() != SL_OK)
        return convert_failed(entries.user, sink.failure(), sink.error());
    return r;
}

bool run_host(const Converter& converter, const char* path, const uint8_t* file, size_t size, Bytes& out,
              std::string& error) {
    if (converter.convert == convert_gsl)
        return host_gsl(path, file, size, out, error);
    if (converter.host == nullptr) {
        error = std::string("the converter ") + converter.recipe + " has no work to run on its own";
        return false;
    }
    return converter.host(file, size, out, error);
}

void write_model_store(const ModelStore& store, Bytes& out) {
    out.clear();
    out.insert(out.end(), store_magic, store_magic + 4);
    put32(out, store_version);
    put32(out, store.compile_version);
    put32(out, store.pointer_size);
    put32(out, static_cast<uint32_t>(store.units.size()));
    put32(out, static_cast<uint32_t>(store.compiles.size()));
    put32(out, static_cast<uint32_t>(store.nodes.size()));
    put32(out, static_cast<uint32_t>(store.models.size()));
    put32(out, 0); // the total size, written last
    put32(out, 0);
    for (const StoredUnit& u : store.units) {
        put64(out, u.hash);
        put32(out, u.size);
        put32(out, static_cast<uint32_t>(u.kind));
        put32(out, u.first_compile);
        put32(out, u.compile_count);
    }
    for (const StoredCompile& c : store.compiles) {
        put32(out, c.host);
        put32(out, static_cast<uint32_t>(c.walk));
        put32(out, static_cast<uint32_t>(c.format));
        put32(out, c.model);
        put32(out, c.first_node);
        put32(out, c.node_count);
    }
    for (const StoredNode& n : store.nodes) {
        put32(out, n.object);
        put32(out, n.model);
    }
    size_t at = out.size() + model_size * store.models.size();
    for (const StoredModel& m : store.models) {
        at = (at + 7) / 8 * 8;
        put64(out, m.key);
        put32(out, static_cast<uint32_t>(at));
        put32(out, static_cast<uint32_t>(m.bytes.size()));
        at += m.bytes.size();
    }
    for (const StoredModel& m : store.models) {
        out.resize((out.size() + 7) / 8 * 8, 0);
        out.insert(out.end(), m.bytes.begin(), m.bytes.end());
    }
    sl_store_le32(out.data() + 32, static_cast<uint32_t>(out.size()));
}

bool read_model_store(const uint8_t* data, size_t size, ModelStore& out, std::string& error) {
    out = ModelStore{};
    if (size < header_size || std::memcmp(data, store_magic, 4) != 0) {
        error = "not a model store";
        return false;
    }
    if (sl_load_le32(data + 4) != store_version) {
        error = "a model store of version " + std::to_string(sl_load_le32(data + 4)) + ", not " +
                std::to_string(store_version);
        return false;
    }
    if (sl_load_le32(data + 32) != size || sl_load_le32(data + 36) != 0) {
        error = "a model store of " + std::to_string(size) + " bytes, whose header gives " +
                std::to_string(sl_load_le32(data + 32));
        return false;
    }
    out.compile_version = sl_load_le32(data + 8);
    out.pointer_size = sl_load_le32(data + 12);
    const uint64_t units = sl_load_le32(data + 16), compiles = sl_load_le32(data + 20), nodes = sl_load_le32(data + 24),
                   models = sl_load_le32(data + 28);
    const uint64_t tables =
        header_size + units * unit_size + compiles * compile_size + nodes * node_size + models * model_size;
    if (tables > size) {
        error = "a model store whose tables pass its end";
        return false;
    }
    const uint8_t* p = data + header_size;
    for (uint64_t i = 0; i < units; ++i, p += unit_size) {
        StoredUnit u{get64(p), sl_load_le32(p + 8), static_cast<UnitKind>(sl_load_le32(p + 12)), sl_load_le32(p + 16),
                     sl_load_le32(p + 20)};
        if (sl_load_le32(p + 12) > 1 || u.first_compile > compiles || u.compile_count > compiles - u.first_compile) {
            error = "unit " + std::to_string(i) + " holds a kind or a range of compiles out of bounds";
            return false;
        }
        out.units.push_back(u);
    }
    for (uint64_t i = 0; i < compiles; ++i, p += compile_size) {
        StoredCompile c{sl_load_le32(p),
                        static_cast<ModelWalk>(sl_load_le32(p + 4)),
                        static_cast<ModelFormat>(sl_load_le32(p + 8)),
                        sl_load_le32(p + 12),
                        sl_load_le32(p + 16),
                        sl_load_le32(p + 20)};
        if (sl_load_le32(p + 4) > 2 || sl_load_le32(p + 8) > 1 || c.model >= models || c.first_node > nodes ||
            c.node_count > nodes - c.first_node) {
            error = "compile " + std::to_string(i) + " holds a walk, format, model or range of nodes out of bounds";
            return false;
        }
        out.compiles.push_back(c);
    }
    for (uint64_t i = 0; i < nodes; ++i, p += node_size)
        out.nodes.push_back(StoredNode{sl_load_le32(p), sl_load_le32(p + 4)});
    uint64_t end = tables;
    for (uint64_t i = 0; i < models; ++i, p += model_size) {
        const uint64_t at = sl_load_le32(p + 8), bytes = sl_load_le32(p + 12);
        if (at % 8 != 0 || at < end || at > size || bytes > size - at) {
            error = "model " + std::to_string(i) + "'s bytes are out of bounds";
            return false;
        }
        out.models.push_back(StoredModel{get64(p), Bytes(data + at, data + at + bytes)});
        end = at + bytes;
    }
    if (end != size) {
        error = "a model store with bytes after its last model";
        return false;
    }
    return true;
}

} // namespace preburst_import
