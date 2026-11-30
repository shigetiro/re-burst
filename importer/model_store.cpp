// SPDX-License-Identifier: GPL-3.0-or-later
// The store of compiled models (model_store.hpp): its bytes and its entry's path, for the importer and the load alike.
//
// The store's bytes, every field little-endian at a fixed place:
//
//   header, 40 bytes: the bytes "PBMS"; u32 model_store_version (2); u32 compile_version
//     (sl_ninja_compile_version); u32 pointer_size, the host's that the offsets are for; u32 counts of units,
//     compiles, nodes and models; u32 the store's total size; u32 0.
//   units, 28 bytes each: u64 the host unit's xxh3 (seed 0); u32 its size; u32 its UnitKind; u32 its first compile;
//     u32 its compiles' count; u32 its models' sl_draw_class (version 2, step 17f).
//   compiles, 24 bytes each: u32 the root's or model's host offset; u32 ModelWalk; u32 ModelFormat; u32 its model's
//     index; u32 its first node and u32 its nodes' count.
//   nodes, 8 bytes each: u32 the NJS_OBJECT's host offset and u32 its model's, 0xFFFFFFFF for none.
//   models, 16 bytes each: u64 sl_ninja_model_key; u32 the offset of its bytes from the store's start; u32 their size.
//   each model's bytes, sl_ninja_model_write's, at an offset a multiple of 8, zeros between.
#include "model_store.hpp"

#include <sonar/endian.h>

#include <cstdio>
#include <cstring>

namespace preburst_import {

namespace {

constexpr uint8_t store_magic[4] = {'P', 'B', 'M', 'S'};
constexpr size_t header_size = 40, unit_size = 28, compile_size = 24, node_size = 8, model_size = 16;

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

std::string model_entry_path(uint64_t unit_hash) {
    char text[40];
    std::snprintf(text, sizeof text, "preburst/models/%016llx", static_cast<unsigned long long>(unit_hash));
    return text;
}

void write_model_store(const ModelStore& store, Bytes& out) {
    out.clear();
    out.insert(out.end(), store_magic, store_magic + 4);
    put32(out, model_store_version);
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
        put32(out, static_cast<uint32_t>(u.cls));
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
    if (sl_load_le32(data + 4) != model_store_version) {
        error = "a model store of version " + std::to_string(sl_load_le32(data + 4)) + ", not " +
                std::to_string(model_store_version);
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
        StoredUnit u{get64(p),
                     sl_load_le32(p + 8),
                     static_cast<UnitKind>(sl_load_le32(p + 12)),
                     sl_load_le32(p + 16),
                     sl_load_le32(p + 20),
                     static_cast<sl_draw_class>(sl_load_le32(p + 24))};
        if (sl_load_le32(p + 12) > 1 || u.first_compile > compiles || u.compile_count > compiles - u.first_compile ||
            sl_load_le32(p + 24) > SL_DRAW_CLASS_HUD) {
            error = "unit " + std::to_string(i) + " holds a kind, a range of compiles or a class out of bounds";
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

const char* class_name(sl_draw_class cls) {
    // core's names (src/core/render/classes.cpp), as its rule files spell them.
    static constexpr const char* names[] = {"unknown", "world",  "character",   "sky",
                                            "water",   "effect", "blob_shadow", "hud"};
    const auto at = static_cast<uint32_t>(cls);
    return at < sizeof names / sizeof names[0] ? names[at] : "?";
}

} // namespace preburst_import
