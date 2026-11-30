// SPDX-License-Identifier: GPL-3.0-or-later
// The game's relocatable data: the words its loaders add the data's base address to, as a table of steps and a
// 32-byte trailer (RelFileTrailer, pso/item/TRelDataFile.h). Each step is a u16 count of 4-byte words from the slot
// before, the first from the data's start. The trailer ends the file in the inline form (cpt files and the .rel data
// files, apply_rel_relocations, MallocLoadFilePrc.cpp:1320) and begins the table in the split form (a text pair's
// .pr3, apply_pointer_relocations, MallocLoadFilePrc.cpp:1306). A host file in the inline form may list gaps, the runs
// of its data that its root does not reach (RelGap, preburst_import.hpp), in a table the trailer's pad_14 names: the
// game reads neither, and the port's relocator reads them only in a build with AddressSanitizer.
#include "preburst_import.hpp"

#include <algorithm>

namespace preburst_import {

namespace {

RelTrailer read_trailer(const uint8_t* p, Order order) {
    RelTrailer t;
    t.reloc_offset = load32(p, order);
    t.reloc_count = load32(p + 4, order);
    std::memcpy(t.pad_08, p + 8, sizeof t.pad_08);
    t.root_offset = load32(p + 0x10, order);
    std::memcpy(t.pad_14, p + 0x14, sizeof t.pad_14);
    return t;
}

void write_trailer(uint8_t* p, const RelTrailer& t, Order order) {
    store32(p, t.reloc_offset, order);
    store32(p + 4, t.reloc_count, order);
    std::memcpy(p + 8, t.pad_08, sizeof t.pad_08);
    store32(p + 0x10, t.root_offset, order);
    std::memcpy(p + 0x14, t.pad_14, sizeof t.pad_14);
}

// The slots of count steps at steps, for data of data_size bytes. A step after the first that is 0 would add the
// base to a word twice, which no loader means, so it is refused.
bool read_steps(const uint8_t* steps, uint32_t count, uint64_t data_size, Order order, Relocatable& out,
                std::string& error) {
    out.slots.clear();
    out.slots.reserve(count);
    uint64_t cur = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint16_t step = load16(steps + i * 2u, order);
        if (step == 0 && i != 0) {
            error = "relocation " + std::to_string(i) + " steps 0 words, to the slot before it again";
            return false;
        }
        cur += uint64_t{step} * 4;
        if (cur + 4 > data_size) {
            error = "relocation " + std::to_string(i) + " is past the data, at byte " + std::to_string(cur);
            return false;
        }
        out.slots.push_back(cur);
    }
    if (uint64_t{out.trailer.root_offset} >= data_size) {
        error = "the root, at byte " + std::to_string(out.trailer.root_offset) + ", is past the data";
        return false;
    }
    return true;
}

// Whether gaps are ones a file may list for data of data_size bytes with slots: none empty, ascending without
// touching, inside the data, and no slot in one.
bool check_gaps(const std::vector<RelGap>& gaps, const std::vector<uint64_t>& slots, uint64_t data_size,
                std::string& error) {
    uint64_t end = 0;
    for (size_t i = 0; i < gaps.size(); ++i) {
        const RelGap& gap = gaps[i];
        if (gap.size == 0 || gap.offset > data_size || data_size - gap.offset < gap.size ||
            (i != 0 && gap.offset <= end)) {
            error = "gap " + std::to_string(i) + ", " + std::to_string(gap.size) + " bytes at byte " +
                    std::to_string(gap.offset) + ", is empty, past the data or not after the gap before it";
            return false;
        }
        end = gap.offset + gap.size;
        const auto slot = std::lower_bound(slots.begin(), slots.end(), gap.offset < 3 ? 0 : gap.offset - 3);
        if (slot != slots.end() && *slot < end) {
            error = "gap " + std::to_string(i) + ", at byte " + std::to_string(gap.offset) +
                    ", holds a byte of the slot at byte " + std::to_string(*slot);
            return false;
        }
    }
    return true;
}

} // namespace

bool read_inline(const uint8_t* file, size_t size, Order order, Relocatable& out, std::string& error) {
    if (size < rel_trailer_size) {
        error = "shorter than the relocation trailer of 32 bytes";
        return false;
    }
    const uint8_t* trailer = file + size - rel_trailer_size;
    out.trailer = read_trailer(trailer, order);
    const uint64_t table_end = uint64_t{out.trailer.reloc_offset} + uint64_t{out.trailer.reloc_count} * 2;
    if (table_end > size - rel_trailer_size) {
        error = "the relocation table runs past the trailer";
        return false;
    }
    if (!read_steps(file + out.trailer.reloc_offset, out.trailer.reloc_count, out.trailer.reloc_offset, order, out,
                    error))
        return false;
    out.gaps.clear();
    if (std::memcmp(out.trailer.pad_14, rel_gap_mark, sizeof rel_gap_mark) != 0)
        return true;
    // The two words after the mark: the table's offset in the file and its count.
    const uint64_t at = load32(trailer + rel_gap_table_at, order);
    const uint64_t count = load32(trailer + rel_gap_table_at + 4, order);
    if (at % 4 != 0 || at < table_end || at > size - rel_trailer_size || (size - rel_trailer_size - at) / 8 < count) {
        error = "the table of " + std::to_string(count) + " gaps at byte " + std::to_string(at) +
                " is not between the relocation table and the trailer";
        return false;
    }
    out.gaps.reserve(count);
    for (uint64_t i = 0; i < count; ++i)
        out.gaps.push_back(RelGap{load32(file + at + i * 8, order), load32(file + at + i * 8 + 4, order)});
    return check_gaps(out.gaps, out.slots, out.trailer.reloc_offset, error);
}

bool read_split(const uint8_t* table, size_t size, size_t data_size, Order order, Relocatable& out,
                std::string& error) {
    if (size < rel_trailer_size) {
        error = "shorter than the relocation trailer of 32 bytes";
        return false;
    }
    out.trailer = read_trailer(table, order);
    if (uint64_t{out.trailer.reloc_count} * 2 > size - rel_trailer_size) {
        error = "the relocation table is shorter than its count of " + std::to_string(out.trailer.reloc_count);
        return false;
    }
    return read_steps(table + rel_trailer_size, out.trailer.reloc_count, data_size, order, out, error);
}

bool write_steps(const std::vector<uint64_t>& slots, Order order, Bytes& out, std::string& error) {
    out.assign(slots.size() * 2, 0);
    uint64_t prev = 0;
    for (size_t i = 0; i < slots.size(); ++i) {
        const uint64_t slot = slots[i];
        if (slot % 4 != 0) {
            error = "slot " + std::to_string(i) + ", at byte " + std::to_string(slot) + ", is not word-aligned";
            return false;
        }
        if (i != 0 && slot <= prev) {
            error = "slot " + std::to_string(i) + " is not after the slot before it";
            return false;
        }
        const uint64_t step = (slot - prev) / 4;
        if (step > 0xFFFF) {
            error = "slot " + std::to_string(i) + " is " + std::to_string(step) +
                    " words past the slot before it, more than a step holds";
            return false;
        }
        store16(out.data() + i * 2, static_cast<uint16_t>(step), order);
        prev = slot;
    }
    return true;
}

bool write_inline(const uint8_t* data, size_t size, const std::vector<uint64_t>& slots, uint64_t root,
                  const RelTrailer& console, Order order, Bytes& out, std::string& error) {
    return write_inline(data, size, slots, root, console, {}, order, out, error);
}

bool write_inline(const uint8_t* data, size_t size, const std::vector<uint64_t>& slots, uint64_t root,
                  const RelTrailer& console, const std::vector<RelGap>& gaps, Order order, Bytes& out,
                  std::string& error) {
    if (!slots.empty() && slots.back() + 4 > size) {
        error = "a slot is past the data";
        return false;
    }
    if (root >= size) {
        error = "the root is past the data";
        return false;
    }
    Bytes steps;
    if (!write_steps(slots, order, steps, error))
        return false;
    // The table starts on a word, for the loaders' u16 reads.
    const size_t table = (size + 3) & ~size_t{3};
    if (table > UINT32_MAX || slots.size() > UINT32_MAX) {
        error = "more data than the trailer's offsets hold";
        return false;
    }
    out.assign(data, data + size);
    out.resize(table, 0);
    out.insert(out.end(), steps.begin(), steps.end());
    RelTrailer t = console;
    size_t gap_table = 0;
    if (!gaps.empty()) {
        if (!check_gaps(gaps, slots, size, error))
            return false;
        if (std::any_of(std::begin(console.pad_14), std::end(console.pad_14), [](uint8_t b) { return b != 0; })) {
            error = "the console's trailer holds bytes where the host's names its gaps";
            return false;
        }
        out.resize((out.size() + 3) & ~size_t{3}, 0);
        const size_t at = out.size();
        if (at > UINT32_MAX || gaps.size() > UINT32_MAX) {
            error = "more data than the trailer's offsets hold";
            return false;
        }
        out.resize(at + gaps.size() * 8, 0);
        for (size_t i = 0; i < gaps.size(); ++i) {
            store32(out.data() + at + i * 8, static_cast<uint32_t>(gaps[i].offset), order);
            store32(out.data() + at + i * 8 + 4, static_cast<uint32_t>(gaps[i].size), order);
        }
        std::memcpy(t.pad_14, rel_gap_mark, sizeof rel_gap_mark);
        gap_table = at;
    }
    out.resize((out.size() + 31) & ~size_t{31}, 0);
    t.reloc_offset = static_cast<uint32_t>(table);
    t.reloc_count = static_cast<uint32_t>(slots.size());
    t.root_offset = static_cast<uint32_t>(root);
    out.resize(out.size() + rel_trailer_size, 0);
    uint8_t* trailer = out.data() + out.size() - rel_trailer_size;
    write_trailer(trailer, t, order);
    if (!gaps.empty()) {
        // After the mark, the table's offset in the file and its count.
        store32(trailer + rel_gap_table_at, static_cast<uint32_t>(gap_table), order);
        store32(trailer + rel_gap_table_at + 4, static_cast<uint32_t>(gaps.size()), order);
    }
    return true;
}

bool write_split(const std::vector<uint64_t>& slots, uint64_t root, const RelTrailer& console, Order order, Bytes& out,
                 std::string& error) {
    if (root > UINT32_MAX || slots.size() > UINT32_MAX) {
        error = "more data than the trailer's offsets hold";
        return false;
    }
    Bytes steps;
    if (!write_steps(slots, order, steps, error))
        return false;
    RelTrailer t = console;
    t.reloc_count = static_cast<uint32_t>(slots.size());
    t.root_offset = static_cast<uint32_t>(root);
    out.assign(rel_trailer_size, 0);
    write_trailer(out.data(), t, order);
    out.insert(out.end(), steps.begin(), steps.end());
    return true;
}

} // namespace preburst_import
