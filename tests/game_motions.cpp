// SPDX-License-Identifier: GPL-3.0-or-later
// The players' motions and the town NPCs' as the game reads them on the host (step 16b, preburst_motion_files).
// PlyMotionData.rlc is an RLC archive whose chunks are each an enciphered motion list of one entry; the game uploads it
// whole to ARAM and decodes a chunk at a time into a motion cell of 0x4000 bytes with QuestDownloadFile::decrypt, which
// returns 0 for a chunk whose header gives more, and relocates it with relocate_rel_data (PlayerActionProvider.cpp:
// 54-99). PlyMotionNpcTown.cpt is one enciphered list the game decodes into a block of its header's size
// (load_encrypted_archive_data, TObjNpcBase.cpp:493). The importer's archive (host_rlc_motions) must read back to the
// console's directory, chunk for chunk, and the console's archive must write back to its own bytes. Each host chunk is
// decoded and relocated by the game's own functions into a cell, and the importer's list (host_cpt_motions) the same
// way into its block; the decompilation's types then read each entry, its motion and each row's keys, the angle keys
// packed as the game samples these motions, and every value is checked against the console's bytes, read big-endian.
// PlyEndingMotionData.rel, the ending's, is one list read unenciphered (create_named_object), checked the same way.
// The test prints the measure that decides E8: the largest host list against the cell's 0x4000 bytes. Skipped (77)
// without the disc.
#include "types.h"
#include "pso/quest/TQuestListVM.h"
#include "pso/system/BmlResource.h"
#include "pso/system/MallocLoadFilePrc.h"
#include "pso/system/NinjaTypes.h"

#include "disc_image.hpp"
#include "preburst_import.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(_WIN32)
#include <malloc.h>
#endif
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

using preburst_import::Order;

int failures = 0;
std::string where;

#if defined(_WIN32)
uint8_t* alloc_aligned32(size_t size) { return static_cast<uint8_t*>(_aligned_malloc((size + 31) / 32 * 32, 32)); }
void free_aligned32(void* p) { _aligned_free(p); }
#else
uint8_t* alloc_aligned32(size_t size) { return static_cast<uint8_t*>(std::aligned_alloc(32, (size + 31) / 32 * 32)); }
void free_aligned32(void* p) { std::free(p); }
#endif

void fail(const std::string& what) {
    if (++failures <= 50)
        std::printf("preburst_motion_files: %s: %s\n", where.c_str(), what.c_str());
}

std::string hex(uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof text, "0x%llX", static_cast<unsigned long long>(value));
    return text;
}

uint32_t be32(const uint8_t* p) { return preburst_import::load32(p, Order::console); }
uint16_t be16(const uint8_t* p) { return preburst_import::load16(p, Order::console); }

// What the run read.
struct Totals {
    size_t chunks = 0, lists = 0, entries = 0, motions = 0, rows = 0, keys = 0;
    uint32_t console_most = 0, host_most = 0, host_most_chunk = 0;
    size_t console_archive = 0, host_archive = 0;
};
Totals totals;

// A console list, deciphered, and the host's, decoded and relocated in place by the game, read back by its types.
class List {
  public:
    // The console's enciphered list and the host's, decoded by QuestDownloadFile::decrypt into a block of capacity
    // bytes, or of the header's size when capacity is 0, and relocated by relocate_rel_data.
    bool load(const preburst_import::Bytes& console_file, const preburst_import::Bytes& host_file, uint32_t capacity) {
        std::string why;
        if (!preburst_import::decipher(console_file.data(), console_file.size(), Order::console, plain_, why) ||
            !preburst_import::read_inline(plain_.plain.data(), plain_.plain.size(), Order::console, console_, why)) {
            fail("the disc's list cannot be read: " + why);
            return false;
        }
        console_size_ = console_.trailer.reloc_offset;
        slots_.insert(console_.slots.begin(), console_.slots.end());
        if (host_file.size() < 8) {
            fail("the host's list is shorter than its header");
            return false;
        }
        // The file as read_player_motion copies it from ARAM, in whole 32-byte blocks (PlayerActionProvider.cpp:57-61).
        file_ = alloc_aligned32(host_file.size());
        std::memcpy(file_, host_file.data(), host_file.size());
        const uint32_t header = preburst_import::load32(host_file.data(), Order::host);
        block_size_ = capacity != 0 ? capacity : header;
        block_ = alloc_aligned32(block_size_);
        const uint32_t decoded = reinterpret_cast<QuestDownloadFile*>(file_)->decrypt(
            static_cast<s32>(host_file.size()), block_, block_size_);
        if (decoded == 0) {
            fail("the host's list, of " + std::to_string(header) + " bytes, does not decode into " +
                 std::to_string(block_size_));
            return false;
        }
        preburst_import::Relocatable host;
        if (!preburst_import::read_inline(block_, decoded, Order::host, host, why)) {
            fail("the host's list cannot be read back: " + why);
            return false;
        }
        host_size_ = host.trailer.reloc_offset;
        decoded_ = decoded;
        root_ = relocate_rel_data(block_, static_cast<s32>(decoded));
        if (root_ != block_ + host.trailer.root_offset) {
            fail("the relocator's root is not the host trailer's");
            return false;
        }
        return index();
    }

    // A list read unenciphered, as create_named_object reads PlyEndingMotionData.rel, the host's relocated in place
    // by relocate_rel_data.
    bool load_plain(const preburst_import::Bytes& console_file, const preburst_import::Bytes& host_file) {
        std::string why;
        plain_.plain = console_file;
        if (!preburst_import::read_inline(plain_.plain.data(), plain_.plain.size(), Order::console, console_, why)) {
            fail("the disc's list cannot be read: " + why);
            return false;
        }
        console_size_ = console_.trailer.reloc_offset;
        slots_.insert(console_.slots.begin(), console_.slots.end());
        preburst_import::Relocatable host;
        if (!preburst_import::read_inline(host_file.data(), host_file.size(), Order::host, host, why)) {
            fail("the host's list cannot be read back: " + why);
            return false;
        }
        block_size_ = static_cast<uint32_t>(host_file.size());
        block_ = alloc_aligned32(block_size_);
        std::memcpy(block_, host_file.data(), host_file.size());
        host_size_ = host.trailer.reloc_offset;
        decoded_ = block_size_;
        root_ = relocate_rel_data(block_, static_cast<s32>(block_size_));
        if (root_ != block_ + host.trailer.root_offset) {
            fail("the relocator's root is not the host trailer's");
            return false;
        }
        return index();
    }

    // Where each structure the console's data points at starts, which ends a motion's rows before it.
    bool index() {
        starts_.insert(console_size_);
        starts_.insert(console_.trailer.root_offset);
        for (const uint64_t slot : console_.slots)
            starts_.insert(be32(at(static_cast<uint32_t>(slot))));
        return true;
    }

    ~List() {
        free_aligned32(file_);
        free_aligned32(block_);
    }

    uint32_t root() const { return console_.trailer.root_offset; }
    const void* host_root() const { return root_; }
    const uint8_t* at(uint32_t offset) const { return plain_.plain.data() + offset; }
    uint32_t console_plain() const { return static_cast<uint32_t>(plain_.plain.size()); }
    uint32_t host_plain() const { return decoded_; }
    bool listed(uint32_t offset) const { return slots_.count(offset) != 0; }

    // The first structure's start after offset, or the data's end.
    uint32_t next_start(uint32_t offset) const { return static_cast<uint32_t>(*starts_.upper_bound(offset)); }

    // Whether a host pointer is the console's at offset: NULL for one the table does not list, in the host's data
    // for one it does, the same host address for every pointer at one console offset, and size console bytes there.
    // to is the console's offset when it points.
    bool link(uint32_t offset, const void* host, uint32_t size, const char* what, uint32_t& to) {
        if (!listed(offset)) {
            if (host != nullptr)
                fail(std::string(what) + " at " + hex(offset) + " points where the console's does not");
            return false;
        }
        to = be32(at(offset));
        const auto* p = static_cast<const uint8_t*>(host);
        if (to > console_size_ || console_size_ - to < size) {
            fail(std::string(what) + " at " + hex(offset) + " points past the console's data");
            return false;
        }
        if (p < block_ || p >= block_ + host_size_) {
            fail(std::string(what) + " at " + hex(offset) + " does not point into the host's data");
            return false;
        }
        const auto [known, added] = addresses_.try_emplace(to, p);
        if (!added && known->second != p) {
            fail(std::string(what) + " at " + hex(offset) + " points at console " + hex(to) +
                 ", which another pointer makes another host address");
            return false;
        }
        return true;
    }

    // Whether this is the first time the console's offset is read, for lists that share motions.
    bool first_visit(uint32_t offset) { return visited_.insert(offset).second; }

    void word(uint32_t host, uint32_t offset, const char* what) {
        if (host != be32(at(offset)))
            fail(std::string(what) + " at " + hex(offset) + " is " + hex(host) + ", not the console's " +
                 hex(be32(at(offset))));
    }
    void half(uint32_t host, uint32_t offset, const char* what) {
        if (host != be16(at(offset)))
            fail(std::string(what) + " at " + hex(offset) + " is " + hex(host) + ", not the console's " +
                 hex(be16(at(offset))));
    }

  private:
    preburst_import::Enciphered plain_;
    preburst_import::Relocatable console_;
    uint32_t console_size_ = 0;
    std::set<uint64_t> slots_;
    std::set<uint64_t> starts_;
    uint8_t* file_ = nullptr;
    uint8_t* block_ = nullptr;
    uint32_t block_size_ = 0, host_size_ = 0, decoded_ = 0;
    const void* root_ = nullptr;
    std::map<uint32_t, const uint8_t*> addresses_;
    std::set<uint32_t> visited_;
};

// A motion of type 3, as the game samples it with packed rotation: its rows, which run up to the next structure of the
// console's data, a node's row each, with NJS_MKEY_F position keys and NJS_MKEY_SA angle keys (PackedMotionRow,
// importer/walk_roots.h), read through NJS_MDATA2 as select_motion_sampler steps them (MotionContext.cpp:137-150).
void compare_motion(List& list, uint32_t at, const NJS_MOTION* motion) {
    if (!list.first_visit(at))
        return;
    ++totals.motions;
    list.word(motion->nbFrame, at + 4, "a motion's nbFrame");
    list.half(motion->type, at + 8, "a motion's type");
    list.half(motion->inp_fn, at + 0xA, "a motion's inp_fn");
    if (motion->type != 3 || (motion->inp_fn & ~0xC0u) != 2) {
        fail("the motion at " + hex(at) + " is of type " + std::to_string(motion->type) + " with inp_fn " +
             hex(motion->inp_fn));
        return;
    }
    constexpr uint32_t row_size = 0x10;
    uint32_t rows = 0;
    if (!list.link(at, motion->mdata, row_size, "a motion's rows", rows))
        return;
    const uint32_t extent = list.next_start(rows) - rows;
    if (extent % row_size != 0) {
        fail("the motion at " + hex(at) + " has rows of " + std::to_string(extent) + " bytes, not whole rows");
        return;
    }
    const auto* row = static_cast<const NJS_MDATA2*>(motion->mdata);
    for (uint32_t node = 0; node < extent / row_size; ++node, ++row) {
        const uint32_t c = rows + row_size * node;
        ++totals.rows;
        for (uint32_t channel = 0; channel < 2; ++channel) {
            const uint32_t nb = row->nb[channel];
            list.word(nb, c + 8 + 4 * channel, "a row's nb");
            uint32_t keys = 0;
            if (!list.link(c + 4 * channel, row->p[channel], (channel == 0 ? 16 : 8) * nb, "a row's keys", keys))
                continue;
            if (channel == 0) {
                // A frame and three floats (NJS_MKEY_F).
                const auto* key = static_cast<const NJS_MKEY_F*>(row->p[0]);
                for (uint32_t k = 0; k < nb; ++k) {
                    list.word(key[k].keyframe, keys + 16 * k, "a position key's frame");
                    for (uint32_t i = 0; i < 3; ++i) {
                        uint32_t bits;
                        std::memcpy(&bits, &key[k].key[i], sizeof bits);
                        list.word(bits, keys + 16 * k + 4 + 4 * i, "a position key's value");
                    }
                }
            } else {
                // A 16-bit frame and three 16-bit angles (NJS_MKEY_SA).
                const auto* key = static_cast<const NJS_MKEY_SA*>(row->p[1]);
                for (uint32_t k = 0; k < nb; ++k) {
                    list.half(key[k].keyframe, keys + 8 * k, "an angle key's frame");
                    for (uint32_t i = 0; i < 3; ++i)
                        list.half(static_cast<u16>(key[k].key[i]), keys + 8 * k + 2 + 2 * i, "an angle key's angle");
                }
            }
            totals.keys += nb;
        }
    }
}

// A list's entries, which run from where the root points up to the root's word; the game reads the first of a
// chunk's (PlayerActionProvider.cpp:97) and a town NPC's by its action table (TObjMotion.cpp:418-426). Returns the
// entries' motions' types, in order.
std::vector<uint16_t> compare_list(List& list, size_t want) {
    std::vector<uint16_t> types;
    ++totals.lists;
    const auto* root = static_cast<BmlMotionEntry* const*>(list.host_root());
    uint32_t entries = 0;
    if (!list.link(list.root(), *root, 8, "the root", entries))
        return types;
    if (entries >= list.root() || (list.root() - entries) % 8 != 0) {
        fail("the root points at " + hex(entries) + ", not at whole entries before it");
        return types;
    }
    const size_t count = (list.root() - entries) / 8;
    if (want != 0 && count != want)
        fail("the list has " + std::to_string(count) + " entries, not " + std::to_string(want));
    for (size_t i = 0; i < count; ++i) {
        const uint32_t c = entries + 8 * static_cast<uint32_t>(i);
        const BmlMotionEntry& entry = (*root)[i];
        ++totals.entries;
        list.word(entry.unknown, c, "an entry's unknown");
        uint32_t motion = 0;
        if (!list.link(c + 4, entry.motion, 0xC, "an entry's motion", motion)) {
            fail("the entry at " + hex(c) + " has no motion");
            continue;
        }
        types.push_back(entry.motion->type);
        compare_motion(list, motion, entry.motion);
    }
    return types;
}

bool read_disc_file(preburst_test::DiscImage& disc, const char* name, preburst_import::Bytes& file) {
    std::string path;
    for (const std::string& p : disc.files())
        if (p == name || (p.size() > 1 && p[0] == '/' && p.compare(1, std::string::npos, name) == 0))
            path = p;
    std::vector<uint8_t> bytes;
    if (path.empty() || !disc.read(path.c_str(), bytes)) {
        fail("the disc's file cannot be read");
        return false;
    }
    file.assign(bytes.begin(), bytes.end());
    return true;
}

void check_archive(preburst_test::DiscImage& disc) {
    where = "PlyMotionData.rlc";
    preburst_import::Bytes file, host_file, again;
    if (!read_disc_file(disc, "PlyMotionData.rlc", file))
        return;
    std::string why;
    preburst_import::Rlc console, host;
    if (!preburst_import::read_rlc(file.data(), file.size(), console, why)) {
        fail("the disc's archive cannot be read: " + why);
        return;
    }
    // The console's archive writes back to its own bytes: the reader and the writer agree with its tools.
    if (!preburst_import::write_rlc(console, again, why) || again != file)
        fail("the disc's archive does not write back to its bytes");
    if (!preburst_import::host_rlc_motions(file.data(), file.size(), host_file, why)) {
        fail("the importer refuses it: " + why);
        return;
    }
    totals.console_archive = file.size();
    totals.host_archive = host_file.size();
    if (!preburst_import::read_rlc(host_file.data(), host_file.size(), host, why)) {
        fail("the host's archive cannot be read back: " + why);
        return;
    }
    if (std::memcmp(host.head, console.head, sizeof host.head) != 0)
        fail("the host's header differs from the console's");
    if (host.chunks.size() != console.chunks.size()) {
        fail("the host's archive has " + std::to_string(host.chunks.size()) + " chunks, not the console's " +
             std::to_string(console.chunks.size()));
        return;
    }
    for (size_t i = 0; i < console.chunks.size(); ++i) {
        where = "PlyMotionData.rlc chunk " + std::to_string(i);
        ++totals.chunks;
        List list;
        if (!list.load(console.chunks[i].data, host.chunks[i].data,
                       static_cast<uint32_t>(preburst_import::motion_cell_size)))
            continue;
        totals.console_most = std::max(totals.console_most, list.console_plain());
        if (list.host_plain() > totals.host_most) {
            totals.host_most = list.host_plain();
            totals.host_most_chunk = static_cast<uint32_t>(i);
        }
        compare_list(list, 1);
    }
}

void check_town_list(preburst_test::DiscImage& disc) {
    where = "PlyMotionNpcTown.cpt";
    preburst_import::Bytes file, host_file;
    if (!read_disc_file(disc, "PlyMotionNpcTown.cpt", file))
        return;
    std::string why;
    if (!preburst_import::host_cpt_motions(file.data(), file.size(), host_file, why)) {
        fail("the importer refuses it: " + why);
        return;
    }
    List list;
    if (!list.load(file, host_file, 0))
        return;
    const std::vector<uint16_t> types = compare_list(list, 0);
    std::printf("preburst_motion_files: PlyMotionNpcTown.cpt: %zu entries, %u bytes on the console and %u on the "
                "host, of types",
                types.size(), list.console_plain(), list.host_plain());
    for (const uint16_t type : types)
        std::printf(" %u", type);
    std::printf("\n");
    if (types.empty())
        fail("no entry was read");
}

// PlyEndingMotionData.rel, the ending's players' motions, a list the game reads unenciphered by create_named_object
// and whose first entry's motion TObjEndingPlayer plays (TObjEndingPlayer.cpp:132-145).
void check_ending_list(preburst_test::DiscImage& disc) {
    where = "PlyEndingMotionData.rel";
    preburst_import::Bytes file, host_file;
    if (!read_disc_file(disc, "PlyEndingMotionData.rel", file))
        return;
    std::string why;
    if (!preburst_import::host_motion_list(file.data(), file.size(), host_file, why)) {
        fail("the importer refuses it: " + why);
        return;
    }
    List list;
    if (!list.load_plain(file, host_file))
        return;
    const std::vector<uint16_t> types = compare_list(list, 0);
    std::printf("preburst_motion_files: PlyEndingMotionData.rel: %zu entries, %u bytes on the console and %u on the "
                "host\n",
                types.size(), list.console_plain(), list.host_plain());
    if (types.empty())
        fail("no entry was read");
}

} // namespace

int preburst_check_motion_files(const char* dir) {
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_motion_files: %s: skipped\n", why.c_str());
        return 77;
    }
    check_archive(disc);
    check_town_list(disc);
    check_ending_list(disc);
    // The archive's size is what alloc_player_motion_aram takes of ARAM (TWindowSnapShot.cpp:32-36).
    std::printf("preburst_motion_files: %zu chunks, %zu lists, %zu entries, %zu motions, %zu rows, %zu keys; the "
                "archive takes %zu bytes on the console and %zu on the host; the largest chunk's list takes %u bytes "
                "on the console and %u on the host (chunk %u), against the motion cell's %zu\n",
                totals.chunks, totals.lists, totals.entries, totals.motions, totals.rows, totals.keys,
                totals.console_archive, totals.host_archive, totals.console_most, totals.host_most,
                totals.host_most_chunk, preburst_import::motion_cell_size);
    if (totals.chunks == 0)
        fail("no chunk was checked");
    if (failures != 0)
        std::printf("preburst_motion_files: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
