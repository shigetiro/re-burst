// SPDX-License-Identifier: GPL-3.0-or-later
// The store of compiled models (steps 17b and 17c; docs/architecture.md, The importer and The models): its types, its
// bytes, and the package's entry a unit's store is at. The importer writes the stores (importer/models.cpp) and the
// load reads them (seam/models.cpp): both link this one unit, preburst_model_store, so the form of the bytes and of the
// entry's path has one definition. It needs only the standard library and sonarlib's headers.
#ifndef PREBURST_MODEL_STORE_HPP
#define PREBURST_MODEL_STORE_HPP

#include <sonar/kit/ninja/ninja.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace preburst_import {

using Bytes = std::vector<uint8_t>;

// What one relocator of the game's relocates as a whole, laid out for the host by a converter's walk: a chunk's body,
// which read_ninja_chunk and load_nj_chunk_model_resource relocate by its POF0, init_bin_model_request's loads among
// them (UnitKind::chunk), or a relocatable file, which apply_rel_relocations and relocate_data_block_pointers relocate
// by its table (UnitKind::rel).
enum class UnitKind : uint32_t { chunk = 0, rel = 1 };

// The walks a tree is compiled under: the static walk's, which transform_chunk_object_tree and the Ginja draws take,
// and the motion walk's (SL_NINJA_COMPILE_MOTION); and one model on its own (SL_NINJA_COMPILE_MODEL).
enum class ModelWalk : uint32_t { tree_static = 0, tree_motion = 1, model = 2 };
// A tree's or a model's format.
enum class ModelFormat : uint32_t { chunk = 0, ginja = 1 };

// One compile of the store: a tree's root, or one model, at its host offset in its unit, the walk, and its model.
struct StoredCompile {
    uint32_t host; // the NJS_OBJECT's, or with ModelWalk::model the model's, offset in the host's unit
    ModelWalk walk;
    ModelFormat format;
    uint32_t model;      // the index of its model in the store's models
    uint32_t first_node; // its nodes in the store's nodes, as many as the model has
    uint32_t node_count;
};

// One node of a compile, in the model's order: its NJS_OBJECT's host offset and its model's, no_offset for none
// (and for ModelWalk::model's node, which has no NJS_OBJECT).
struct StoredNode {
    uint32_t object;
    uint32_t model;
};
inline constexpr uint32_t no_offset = 0xFFFFFFFFu;

struct StoredUnit {
    uint64_t hash; // sl_hash_xxh3 of the host's unit, seed 0
    uint32_t size; // the host unit's bytes
    UnitKind kind;
    uint32_t first_compile, compile_count;
    // The class of its models' draws: its file's, by the importer's class table (importer/rules.cpp, step 17f).
    sl_draw_class cls = SL_DRAW_CLASS_UNKNOWN;
};

struct StoredModel {
    uint64_t key; // sl_ninja_model_key
    Bytes bytes;  // sl_ninja_model_write's
    // What its compile counted. Not written: the bytes hold them, and read_model_store leaves them 0.
    sl_ninja_model_counts counts{};
};

// The models of one converted file, as the store holds them: each unit by its host bytes' hash, the trees and models
// compiled in it, and the compiled models, one kept of those whose keys are equal. compile_version is
// sl_ninja_compile_version's and pointer_size the host's sizeof(void*), which the host offsets are for.
struct ModelStore {
    uint32_t compile_version = 0;
    uint32_t pointer_size = 0;
    std::vector<StoredUnit> units;
    std::vector<StoredCompile> compiles;
    std::vector<StoredNode> nodes;
    std::vector<StoredModel> models;
};

// The store's version, which its bytes begin with (model_store.cpp has the layout).
inline constexpr uint32_t model_store_version = 2;

// The store's bytes: the same store gives the same bytes on every host.
void write_model_store(const ModelStore& store, Bytes& out);
// A store write_model_store wrote. false, with error set, for bytes of another magic or version, truncated, of
// another size than their header's, or holding an index or range out of bounds.
bool read_model_store(const uint8_t* data, size_t size, ModelStore& out, std::string& error);

// The package's entry of the models compiled in a unit, by its host bytes' hash: preburst/models/ and the hash in 16
// lowercase hexadecimal digits, which the import writes for each unit a converter lays out and the load opens for
// each unit it relocates (seam/models.cpp, through the package mounted as game:).
std::string model_entry_path(uint64_t unit_hash);

// A class's name, as core's rule files spell it: "unknown", "world", "character", ...; "?" past the classes.
const char* class_name(sl_draw_class cls);

} // namespace preburst_import

#endif
