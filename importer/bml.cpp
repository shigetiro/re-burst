// SPDX-License-Identifier: GPL-3.0-or-later
// BML archives, as the game's two readers read them: BmlResource's constructor (pso/system/BmlResource.cpp:578-735)
// and LoadBmlExec (:152-358). A header of whole 2,048-byte sectors holds 64 bytes of its own and a record for each
// model and motion, then the members follow, PRS streams when the header's byte 8 is 0x50. The constructor aligns
// each to 32 bytes in a small archive and to 2,048 otherwise; LoadBmlExec reads each in whole sectors. The records'
// fields are importer/preburst.schema's BmlArchiveEntry. The converters bml.ninja and bml-sector.ninja lay each
// member's Ninja chunks out for the host (importer/ninja.cpp) and write the archive again for its reader.
#include "preburst_import.hpp"

#include "preburst.schema.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>

namespace preburst_import {

namespace {

void read_record(const uint8_t* p, Order order, BmlArchiveEntry& entry) {
    static_assert(sizeof(BmlArchiveEntry) == PREBURST_BMLARCHIVEENTRY_CONSOLE_SIZE);
    if (order == Order::console)
        preburst_BmlArchiveEntry_from_console(&entry, p);
    else
        std::memcpy(&entry, p, sizeof entry);
}

void write_record(uint8_t* p, const BmlArchiveEntry& entry, Order order) {
    if (order == Order::console)
        preburst_BmlArchiveEntry_to_console(p, &entry);
    else
        std::memcpy(p, &entry, sizeof entry);
}

size_t align(size_t at, size_t block) { return (at + block - 1) / block * block; }

bool compressed(const uint8_t* head) { return head[8] == bml_compressed_prs; }
bool small(const uint8_t* head) { return head[9] != 0; }
// The constructor's by the small flag (BmlResource.cpp:637-641); LoadBmlExec's whole sectors (:202, :251).
size_t block_of(const uint8_t* head, BmlReader reader) {
    return reader == BmlReader::constructor && small(head) ? 0x20 : 0x800;
}
// Whether the reader reads a model's textures after it: the constructor in a small archive (:670-690).
bool inline_textures(const uint8_t* head, BmlReader reader) { return reader == BmlReader::constructor && small(head); }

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

bool read_bml(const uint8_t* file, size_t size, uint32_t models, uint32_t motions, BmlReader reader, Order order,
              Bml& out, std::string& error) {
    const size_t count = size_t{models} + motions;
    const size_t header = bml_header_size(count);
    if (size < header) {
        error = "shorter than its header of " + std::to_string(header) + " bytes, for " + std::to_string(models) +
                " models and " + std::to_string(motions) + " motions";
        return false;
    }
    std::memcpy(out.head, file, sizeof out.head);
    out.reader = reader;
    const bool prs = compressed(out.head);
    const size_t block = block_of(out.head, reader);
    const bool textures = inline_textures(out.head, reader);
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
        m.size = static_cast<uint32_t>(stored);
        if (reader == BmlReader::sectors && texture != 0) {
            error = "member " + std::to_string(i) + " gives a texSize of " + std::to_string(texture) +
                    ", but LoadBmlExec reads no textures in the archive";
            return false;
        }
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
        if (textures && i < models && texture != 0) {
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
    const size_t block = block_of(bml.head, bml.reader);
    const bool textures = inline_textures(bml.head, bml.reader);
    out.assign(bml_header_size(count), 0);
    std::memcpy(out.data(), bml.head, sizeof bml.head);
    for (size_t i = 0; i < count; ++i) {
        const BmlMember& m = bml.members[i];
        if (!m.texture.empty() && (i >= models || !textures)) {
            error = "member " + std::to_string(i) +
                    " has textures, which only a small archive's model holds, for BmlResource's constructor";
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
        if (stored.size() < m.stored_min)
            stored.resize(m.stored_min, 0);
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

namespace {

// resource_decompress_buffer's bytes (pso/ui/keyboard/SystemBootInit.cpp:286): BmlResource's constructor reads or
// decompresses each member there.
constexpr size_t decompress_buffer_size = 0x80000;
// lobby_download_buffer's bytes (BmlResource.cpp:371-373): LoadBmlExec reads each member's whole sectors there.
constexpr size_t sector_buffer_size = 0x40000;

size_t sectors(size_t bytes) { return align(bytes, 0x800); }

bool tag_is(const uint8_t* data, size_t size, const char* tag) { return size >= 4 && std::memcmp(data, tag, 4) == 0; }

std::string member_text(const BmlMember& m, size_t index) {
    const char* name = reinterpret_cast<const char*>(m.name);
    return "member " + std::to_string(index) + ", " + std::string(name, strnlen(name, sizeof m.name)) + ",";
}

// Whether a member is a motion: a node motion (NMDM) or a shape motion (NSSM).
bool motion_member(const BmlMember& m) {
    return tag_is(m.data.data(), m.data.size(), "NMDM") || tag_is(m.data.data(), m.data.size(), "NSSM");
}

// Whether names, a null-terminated list, holds a member's name.
bool named(const BmlMember& m, const char* const* names) {
    const char* name = reinterpret_cast<const char*>(m.name);
    const std::string text(name, strnlen(name, sizeof m.name));
    for (; *names != nullptr; ++names)
        if (text == *names)
            return true;
    return false;
}

// A member's chunks laid out for the host, which reader reads alike: its m.data replaced, and the stored size checked
// against the buffer the reader reads it into. A motion is read as motions says its reader samples it.
bool host_member(const Bml& bml, size_t index, BmlMember& m, NinjaMotions motions, std::string& error) {
    const bool prs = compressed(bml.head);
    const std::string who = member_text(m, index);
    NinjaChunks chunks;
    std::string why;
    if (motion_member(m)) {
        // LoadBinMotionSub reads the first chunk, whatever its tag (BmlResource.cpp:453-466), and LoadBinModelSub would
        // read every one (:468-490): a member that holds only its motion reads alike as either, whichever the
        // descriptor makes it.
        if (bml.reader == BmlReader::sectors && prs) {
            error = who + " a motion, is in a compressed archive LoadBmlExec reads, which stores the motion past its "
                          "motions and never counts it read (BmlResource.cpp:282)";
            return false;
        }
        if (!m.texture.empty()) {
            error = who + " a motion, has textures after it, which BmlResource's constructor never reads";
            return false;
        }
        if (!host_ninja_chunks(m.data.data(), m.data.size(), m.data.size(), 1, chunks, why, motions)) {
            error = who + " " + why;
            return false;
        }
        if (chunks.chunks.back().console_end != m.data.size()) {
            error = who + " a motion, holds " + std::to_string(m.data.size() - chunks.chunks.back().console_end) +
                    " bytes after its POF0, which a model's reader would read as chunks";
            return false;
        }
    } else {
        // LoadBinModelSub reads chunks while one starts before the size it is given (:475): the constructor gives a
        // compressed member's stored size, not its decompressed one (:658), and the disc's members were written to
        // that, so only the chunks starting before it are read. Every other read gives the member's bytes.
        const size_t bound = bml.reader == BmlReader::constructor && prs ? m.size : m.data.size();
        if (!host_ninja_chunks(m.data.data(), m.data.size(), bound, SIZE_MAX, chunks, why)) {
            error = who + " " + why;
            return false;
        }
        if (chunks.chunks.empty()) {
            error = who + " holds no chunk its reader reads";
            return false;
        }
        // The constructor reads a small archive's model's textures only once it has a texture list (:670-672), which
        // the relocator gives an NJTL or a GJTL (TextureLoad.cpp:478-595); without one it reads them as the next
        // member.
        bool texture_list = false;
        for (const NinjaChunk& chunk : chunks.chunks)
            texture_list =
                texture_list || std::memcmp(chunk.tag, "NJTL", 4) == 0 || std::memcmp(chunk.tag, "GJTL", 4) == 0;
        if (!m.texture.empty() && !texture_list) {
            error = who + " has textures after it, but no texture list among the chunks the constructor reads, so it "
                          "would read them as the next member";
            return false;
        }
        if (bml.reader == BmlReader::constructor && prs) {
            // The host's member must read the same chunks to its own stored size: each read chunk starting before it,
            // and none after the last (:475).
            Bytes stored;
            if (!prs_encode(chunks.data.data(), chunks.data.size(), stored, why)) {
                error = who + " " + why;
                return false;
            }
            // One that compresses to no further than its last chunk's start is stored padded to past it (write_bml).
            const size_t last = chunks.chunks.back().host;
            if (stored.size() <= last)
                m.stored_min = static_cast<uint32_t>(last + 1);
            if (stored.size() > chunks.data.size()) {
                error = who + " compresses to " + std::to_string(stored.size()) + " bytes on the host, more than " +
                        "its " + std::to_string(chunks.chunks.size()) + " chunks' " +
                        std::to_string(chunks.data.size()) + ", so the constructor would read past them";
                return false;
            }
        }
    }
    m.data = std::move(chunks.data);
    // Where each reader puts the member: the constructor decompresses or reads it into resource_decompress_buffer
    // (:652-667); LoadBmlExec reads its whole sectors, compressed when the archive is, into lobby_download_buffer
    // (:202-206) and decompresses them into alloc(rawSize) (:227).
    if (bml.reader == BmlReader::constructor) {
        if (m.data.size() > decompress_buffer_size) {
            error = who + " takes " + std::to_string(m.data.size()) + " bytes on the host, more than the " +
                    std::to_string(decompress_buffer_size) + " of resource_decompress_buffer";
            return false;
        }
    } else {
        size_t stored = m.data.size();
        if (prs) {
            Bytes encoded;
            if (!prs_encode(m.data.data(), m.data.size(), encoded, why)) {
                error = who + " " + why;
                return false;
            }
            stored = encoded.size();
        }
        if (sectors(stored) > sector_buffer_size) {
            error = who + " takes " + std::to_string(sectors(stored)) +
                    " bytes of sectors on the host, more than the " + std::to_string(sector_buffer_size) +
                    " of lobby_download_buffer";
            return false;
        }
    }
    return true;
}

sl_result convert_bml(void* user, const void* const* inputs, const size_t* sizes, BmlReader reader,
                      sl_import_output* out, NinjaMotions motions = NinjaMotions::full,
                      const char* const* packed = nullptr) {
    std::string error;
    Bytes host;
    if (!host_bml(static_cast<const uint8_t*>(inputs[0]), sizes[0], reader, host, error, motions, packed))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

// The dolphin's one motion its draw samples with packed rotation (TObjPathObj.cpp:197 and 246-248).
constexpr const char* dolphin_packed[] = {"d_dolf.njm", nullptr};

} // namespace

uint32_t bml_count(const uint8_t* file) { return load32(file + 4, Order::console); }

bool host_bml(const uint8_t* file, size_t size, BmlReader reader, Bytes& out, std::string& error, NinjaMotions motions,
              const char* const* packed) {
    if (size < 8) {
        error = "shorter than a BML header's count";
        return false;
    }
    const uint32_t count = bml_count(file);
    Bml bml;
    if (!read_bml(file, size, count, 0, reader, Order::console, bml, error))
        return false;
    size_t found = 0;
    for (size_t i = 0; i < bml.members.size(); ++i) {
        BmlMember& m = bml.members[i];
        NinjaMotions as = motions;
        if (packed != nullptr && named(m, packed)) {
            if (!tag_is(m.data.data(), m.data.size(), "NMDM")) {
                error = member_text(m, i) + " named as a motion sampled with packed rotation, is not an NMDM";
                return false;
            }
            as = NinjaMotions::packed;
            ++found;
        }
        if (!host_member(bml, i, m, as, error))
            return false;
    }
    size_t names = 0;
    while (packed != nullptr && packed[names] != nullptr)
        ++names;
    if (found != names) {
        error = "holds " + std::to_string(found) + " of the " + std::to_string(names) +
                " members named as motions sampled with packed rotation";
        return false;
    }
    return write_bml(bml, count, Order::host, out, error);
}

bool host_bml_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_bml(file, size, BmlReader::constructor, out, error);
}

bool host_bml_sector_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_bml(file, size, BmlReader::sectors, out, error);
}

sl_result convert_bml_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_bml(user, inputs, sizes, BmlReader::constructor, out);
}

bool host_bml_packed_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_bml(file, size, BmlReader::constructor, out, error, NinjaMotions::packed);
}

sl_result convert_bml_packed_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_bml(user, inputs, sizes, BmlReader::constructor, out, NinjaMotions::packed);
}

bool host_bml_dolphin_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_bml(file, size, BmlReader::constructor, out, error, NinjaMotions::full, dolphin_packed);
}

sl_result convert_bml_dolphin_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_bml(user, inputs, sizes, BmlReader::constructor, out, NinjaMotions::full, dolphin_packed);
}

sl_result convert_bml_sector_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    return convert_bml(user, inputs, sizes, BmlReader::sectors, out);
}

} // namespace preburst_import
