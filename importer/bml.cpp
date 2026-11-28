// SPDX-License-Identifier: GPL-3.0-or-later
// BML archives' containers, as BmlResource's constructor reads them (pso/system/BmlResource.cpp:578-704): a header of
// whole 2,048-byte sectors holding 64 bytes of its own and a record for each model and motion, then the members, PRS
// streams when the header's byte 8 is 0x50, each aligned to 32 bytes in a small archive and to 2,048 otherwise. The
// records' fields are importer/osp.schema's BmlArchiveEntry. The members' contents, Ninja chunks and motions, are the
// converters' that use sonarlib's schema walker.
#include "osp_import.hpp"

#include "osp.schema.h"

#include <algorithm>
#include <climits>

namespace osp_import {

namespace {

void read_record(const uint8_t* p, Order order, BmlArchiveEntry& entry) {
    static_assert(sizeof(BmlArchiveEntry) == OSP_BMLARCHIVEENTRY_CONSOLE_SIZE);
    if (order == Order::console)
        osp_BmlArchiveEntry_from_console(&entry, p);
    else
        std::memcpy(&entry, p, sizeof entry);
}

void write_record(uint8_t* p, const BmlArchiveEntry& entry, Order order) {
    if (order == Order::console)
        osp_BmlArchiveEntry_to_console(p, &entry);
    else
        std::memcpy(p, &entry, sizeof entry);
}

size_t align(size_t at, size_t block) { return (at + block - 1) / block * block; }

bool compressed(const uint8_t* head) { return head[8] == bml_compressed_prs; }
// BmlResource.cpp:637-641.
size_t block_of(const uint8_t* head) { return head[9] != 0 ? 0x20 : 0x800; }

// A record's s32 size, refused when negative.
bool record_size(int32_t value, const char* what, size_t index, std::string& error, size_t& out) {
    if (value < 0) {
        error = "member " + std::to_string(index) + "'s " + what + " is negative, " + std::to_string(value);
        return false;
    }
    out = static_cast<size_t>(value);
    return true;
}

} // namespace

bool read_bml(const uint8_t* file, size_t size, uint32_t models, uint32_t motions, Order order, Bml& out,
              std::string& error) {
    const size_t count = size_t{models} + motions;
    const size_t header = bml_header_size(count);
    if (size < header) {
        error = "shorter than its header of " + std::to_string(header) + " bytes, for " + std::to_string(models) +
                " models and " + std::to_string(motions) + " motions";
        return false;
    }
    std::memcpy(out.head, file, sizeof out.head);
    const bool prs = compressed(out.head);
    const size_t block = block_of(out.head);
    const bool small = out.head[9] != 0;
    out.members.assign(count, BmlMember{});
    size_t at = header;
    for (size_t i = 0; i < count; ++i) {
        BmlArchiveEntry entry;
        read_record(file + (i + 1) * bml_record_size, order, entry);
        BmlMember& m = out.members[i];
        std::memcpy(m.name, entry.name, sizeof m.name);
        std::memcpy(m.pad24, entry.pad24, sizeof m.pad24);
        std::memcpy(m.pad30, entry.pad30, sizeof m.pad30);
        m.raw_size = static_cast<uint32_t>(entry.rawSize);
        size_t stored = 0, texture = 0;
        if (!record_size(entry.size, "size", i, error, stored) ||
            !record_size(entry.texSize, "texSize", i, error, texture))
            return false;
        if (stored > size - at) {
            error = "member " + std::to_string(i) + ", " + std::to_string(stored) + " bytes at byte " +
                    std::to_string(at) + ", runs past the archive's " + std::to_string(size) + " bytes";
            return false;
        }
        if (prs) {
            std::string why;
            if (!prs_decode(file + at, stored, m.data, why)) {
                error = "member " + std::to_string(i) + ": " + why;
                return false;
            }
            if (entry.rawSize < 0 || m.data.size() != static_cast<size_t>(entry.rawSize)) {
                error = "member " + std::to_string(i) + " decodes to " + std::to_string(m.data.size()) +
                        " bytes, not its record's rawSize of " + std::to_string(entry.rawSize);
                return false;
            }
        } else {
            m.data.assign(file + at, file + at + stored);
        }
        at = std::min(size, align(at + stored, block));
        if (small && i < models && texture != 0) {
            if (texture > size - at) {
                error = "member " + std::to_string(i) + "'s textures, " + std::to_string(texture) + " bytes at byte " +
                        std::to_string(at) + ", run past the archive's " + std::to_string(size) + " bytes";
                return false;
            }
            m.texture.assign(file + at, file + at + texture);
            at = std::min(size, align(at + texture, block));
        }
    }
    return true;
}

bool write_bml(const Bml& bml, uint32_t models, Order order, Bytes& out, std::string& error) {
    const size_t count = bml.members.size();
    if (models > count) {
        error = "more models, " + std::to_string(models) + ", than members, " + std::to_string(count);
        return false;
    }
    const bool prs = compressed(bml.head);
    const size_t block = block_of(bml.head);
    const bool small = bml.head[9] != 0;
    out.assign(bml_header_size(count), 0);
    std::memcpy(out.data(), bml.head, sizeof bml.head);
    for (size_t i = 0; i < count; ++i) {
        const BmlMember& m = bml.members[i];
        if (!m.texture.empty() && (i >= models || !small)) {
            error = "member " + std::to_string(i) + " has textures, which only a small archive's model holds";
            return false;
        }
        Bytes stored;
        if (prs) {
            std::string why;
            if (!prs_encode(m.data.data(), m.data.size(), stored, why)) {
                error = "member " + std::to_string(i) + ": " + why;
                return false;
            }
        } else {
            stored = m.data;
        }
        if (stored.size() > INT32_MAX || m.data.size() > INT32_MAX || m.texture.size() > INT32_MAX) {
            error = "member " + std::to_string(i) + " is larger than a record's sizes hold";
            return false;
        }
        BmlArchiveEntry entry;
        std::memset(&entry, 0, sizeof entry);
        std::memcpy(entry.name, m.name, sizeof entry.name);
        std::memcpy(entry.pad24, m.pad24, sizeof entry.pad24);
        std::memcpy(entry.pad30, m.pad30, sizeof entry.pad30);
        entry.size = static_cast<int32_t>(stored.size());
        entry.rawSize = prs ? static_cast<int32_t>(m.data.size()) : static_cast<int32_t>(m.raw_size);
        entry.texSize = static_cast<int32_t>(m.texture.size());
        write_record(out.data() + (i + 1) * bml_record_size, entry, order);
        out.insert(out.end(), stored.begin(), stored.end());
        out.resize(align(out.size(), block), 0);
        if (!m.texture.empty()) {
            out.insert(out.end(), m.texture.begin(), m.texture.end());
            out.resize(align(out.size(), block), 0);
        }
    }
    return true;
}

} // namespace osp_import
