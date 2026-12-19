// SPDX-License-Identifier: GPL-3.0-or-later
// The tables the areas read, as the game reads them (preburst_table_files). ChatSensor.prs, at the disc's root and in
// each area's archive, gsl_*.gsl but the floors' set files, laid out for the host by the importer (host_chat_sensor),
// is decoded by the game's QuestDownloadFile::decrypt into a block of its header's size and relocated by its
// apply_rel_relocations, as load_chat_sensor reads it through load_encrypted_archive_data (TOChatSensor.cpp:79,
// MallocLoadFilePrc.cpp:1204-1257); the decompilation's ChatSensorTable then reads it, its texts inside the file and
// its count within it, each text the console's. fogentry.dat and the online game's fogentry_a.dat, converted by
// host_fog_entries, are read whole as FogEntry records as init_scene_fog_system reads them (TFogCtrl.cpp:73-76), each
// field the console's read big-endian. The tables the importer copies are read by the game's types and swapped by the
// game's own functions, each field the console's read little-endian, the order the game's swaps read on the console:
// symbolchatcolli.prs, decoded by prs_decompress_buffer into 24 SymbolChatPreset and swapped by bswap_entry
// (TOSymbolchatColli.cpp:144-159); indinfo.dat, TEffIndirectRecipe records of bytes alone (TEffIndirectCtrl.cpp:48-66);
// indirect.dat, converted by host_indirect_sources, eight TEffIndirectSource records whose texture_id is the console's
// read big-endian (TEffIndirectCtrl.cpp:86-141); lightentry.bin, LightEntry records swapped by bswap_data
// (TObjLight_SceneLights.cpp:278-310); BattleParamEntry*.dat, a BattleParameterFile whose records are swapped by
// player_stats::bswap, AttackParams::byteswap_packet, ActorParamBlock::swap_endian and the movement words' bswap_32
// (BattleParamTables.cpp:44-130); ItemMagMotion.dat, 90 MagFollowParameters swapped by TItemMag::load_data_files'
// bswap_32 (TItemMag.cpp:415-436); and ItemShieldEntry.dat, 50 ShieldEffectEntry swapped by TItemProShield::load_data's
// bswap_32 (TItemProShield.cpp:41-63). Each copied file's values must also be plausible read in the order taken and not
// in the other, which is how its order was checked. Skipped (77) without the disc.
#include "types.h"
#include "pso/effect/TEffIndirectCtrl.h"
#include "pso/enemy/BattleParameters.h"
#include "pso/item/TLoadInfo.h"
#include "pso/item/armor/TItemProShield.h"
#include "pso/item/mag/TItemMagSub.h"
#include "pso/object/ambient/TObjLight_SceneLights.h"
#include "pso/object/switch/TOChatSensor.h"
#include "pso/player/PlayerAttackParams.h"
#include "pso/player/PlayerStats.h"
#include "pso/quest/TQuestListVM.h"
#include "pso/render/TFogCtrl.h"
#include "pso/system/MallocLoadFilePrc.h"
#include "pso/system/byteswap.h"
#include "pso/system/prs.h"
#include "pso/ui/chat/SymbolChatPreset.h"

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
#include <memory>
#include <string>
#include <vector>

namespace {

using preburst_import::Order;

int failures = 0;
std::string where;

void fail(const std::string& what) {
    if (++failures <= 50)
        std::printf("preburst_table_files: %s: %s\n", where.c_str(), what.c_str());
}

uint32_t be32(const uint8_t* p) { return preburst_import::load32(p, Order::console); }
uint32_t le32(const uint8_t* p) { return preburst_import::load32(p, Order::host); }
uint16_t le16(const uint8_t* p) { return preburst_import::load16(p, Order::host); }

float as_float(uint32_t bits) {
    float value;
    std::memcpy(&value, &bits, sizeof value);
    return value;
}

uint32_t bits_of(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof bits);
    return bits;
}

// A float a table plausibly holds: zero, or of a magnitude from 1e-6 to 1e6.
bool plausible(float value) {
    const float size = value < 0 ? -value : value;
    return value == 0 || (size >= 1e-6f && size <= 1e6f);
}

// The game's <libc/math.h> takes isfinite's name, so by the exponent's bits.
bool finite(float value) { return (bits_of(value) & 0x7F800000u) != 0x7F800000u; }

struct Totals {
    size_t files = 0, records = 0, fields = 0, texts = 0, pointers = 0;
};
Totals totals;

// One field the game reads, against the console's word: equal, counted.
void same(uint32_t host, uint32_t console, const char* what, size_t record) {
    ++totals.fields;
    if (host != console)
        fail(std::string(what) + " of record " + std::to_string(record) + " is not the console's");
}

std::string folded(const std::string& name) {
    std::string out(name);
    for (char& c : out)
        c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    return out;
}

struct Aligned {
#if defined(_WIN32)
    void operator()(uint8_t* p) const { _aligned_free(p); }
#else
    void operator()(uint8_t* p) const { std::free(p); }
#endif
};
using Block = std::unique_ptr<uint8_t, Aligned>;

Block aligned(size_t size) {
#if defined(_WIN32)
    return Block(static_cast<uint8_t*>(_aligned_malloc((size + 31) / 32 * 32, 32)));
#else
    return Block(static_cast<uint8_t*>(std::aligned_alloc(32, (size + 31) / 32 * 32)));
#endif
}

// ChatSensor.prs: the console's deciphered table, and the host's file as load_encrypted_archive_data reads it.
void check_chat_sensor(const std::vector<uint8_t>& file) {
    std::string why;
    preburst_import::Enciphered console;
    preburst_import::Relocatable console_rel;
    if (!preburst_import::decipher(file.data(), file.size(), Order::console, console, why) ||
        !preburst_import::read_inline(console.plain.data(), console.plain.size(), Order::console, console_rel, why)) {
        fail("the disc's file cannot be read: " + why);
        return;
    }
    preburst_import::Bytes host;
    if (!preburst_import::host_chat_sensor(file.data(), file.size(), host, why)) {
        fail("the importer refuses it: " + why);
        return;
    }
    if (host.size() < preburst_import::cipher_header_size) {
        fail("the host's file is shorter than its header");
        return;
    }
    const Block copy = aligned(host.size());
    std::memcpy(copy.get(), host.data(), host.size());
    const uint32_t header = preburst_import::load32(host.data(), Order::host);
    const Block block = aligned(header);
    const uint32_t decoded =
        reinterpret_cast<QuestDownloadFile*>(copy.get())->decrypt(static_cast<s32>(host.size()), block.get(), header);
    preburst_import::Relocatable host_rel;
    if (decoded == 0 || !preburst_import::read_inline(block.get(), decoded, Order::host, host_rel, why)) {
        fail("the host's file does not decode into its header's " + std::to_string(header) + " bytes " + why);
        return;
    }
    TLoadInfo rel;
    rel.data = block.get();
    rel.size = static_cast<s32>(decoded);
    const void* const root = apply_rel_relocations(&rel);
    if (root != block.get() + host_rel.trailer.root_offset) {
        fail("apply_rel_relocations's root is not the host trailer's");
        return;
    }
    const uint8_t* const data = block.get();
    const size_t data_size = host_rel.trailer.reloc_offset;
    const auto inside = [&](const void* p, size_t size) {
        const auto* at = static_cast<const uint8_t*>(p);
        ++totals.pointers;
        return at >= data && size <= data_size && static_cast<size_t>(at - data) <= data_size - size;
    };
    const auto& table = *static_cast<const ChatSensorTable*>(root);
    const uint8_t* const plain = console.plain.data();
    const uint32_t console_root = console_rel.trailer.root_offset;
    const uint32_t count = be32(plain + console_root), console_texts = be32(plain + console_root + 4);
    ++totals.files;
    ++totals.records;
    same(static_cast<uint32_t>(table.count), count, "the count", 0);
    if (!inside(&table, sizeof table) || table.count < 0 ||
        !inside(table.texts, static_cast<size_t>(table.count) * sizeof(char*))) {
        fail("the table or its texts are not inside the file");
        return;
    }
    for (s32 i = 0; i < table.count; ++i) {
        const char* const text = table.texts[i];
        if (!inside(text, 1)) {
            fail("text " + std::to_string(i) + " is not inside the file");
            continue;
        }
        const size_t room = data_size - static_cast<size_t>(reinterpret_cast<const uint8_t*>(text) - data);
        const size_t length = strnlen(text, room);
        const char* const console_text = reinterpret_cast<const char*>(plain + be32(plain + console_texts + 4 * i));
        ++totals.texts;
        if (length == room || std::strcmp(text, console_text) != 0)
            fail("text " + std::to_string(i) + " is not the console's \"" + console_text + "\"");
    }
    std::printf("preburst_table_files: %s: %zu bytes on the host, %u decoded, %d texts:", where.c_str(), host.size(),
                decoded, table.count);
    for (s32 i = 0; i < table.count; ++i)
        std::printf(" \"%s\"", table.texts[i]);
    std::printf("\n");
}

// symbolchatcolli.prs, copied: the console's presets as load_symbol_chat_data reads them.
void check_symbol_chat(const std::vector<uint8_t>& file) {
    std::string why;
    preburst_import::Bytes plain;
    if (!preburst_import::prs_decode(file.data(), file.size(), plain, why)) {
        fail("the disc's file cannot be decoded: " + why);
        return;
    }
    constexpr size_t presets = 24;
    if (plain.size() != presets * sizeof(SymbolChatPreset)) {
        fail("the file decodes to " + std::to_string(plain.size()) + " bytes, not 24 SymbolChatPreset");
        return;
    }
    const std::unique_ptr<SymbolChatPreset[]> entries(new SymbolChatPreset[presets]);
    const u32 decoded = prs_decompress_buffer(file.data(), entries.get());
    if (decoded != plain.size() || std::memcmp(entries.get(), plain.data(), plain.size()) != 0) {
        fail("prs_decompress_buffer does not decode the file to its bytes");
        return;
    }
    uint32_t most_flags = 0, most_flags_be = 0;
    for (size_t i = 0; i < presets; ++i) {
        SymbolChatPreset& entry = entries[i];
        entry.bswap_entry();
        const uint8_t* const record = plain.data() + i * sizeof(SymbolChatPreset);
        ++totals.records;
        same(entry.flags, le32(record), "flags", i);
        same(entry.payload.appearance, le32(record + 0x1C), "appearance", i);
        for (size_t k = 0; k < 4; ++k)
            same(entry.payload.object_parts[k], le16(record + 0x20 + 2 * k), "a facial part", i);
        ++totals.fields;
        if (std::memcmp(entry.name, record + 4, sizeof entry.name) != 0 ||
            std::memcmp(entry.payload.parts, record + 0x28, sizeof entry.payload.parts) != 0)
            fail("the name or the parts of preset " + std::to_string(i) + " are not the console's bytes");
        most_flags = std::max(most_flags, le32(record));
        most_flags_be = std::max(most_flags_be, be32(record));
    }
    ++totals.files;
    std::printf("preburst_table_files: %s: 24 presets, their largest flags 0x%X read little-endian, 0x%X big-endian\n",
                where.c_str(), most_flags, most_flags_be);
    if (most_flags > 0xFFFF || most_flags_be <= 0xFFFF)
        fail("the presets' flags do not read as little-endian words");
}

// fogentry.dat or fogentry_a.dat, converted: the host's records as init_scene_fog_system reads them, against the
// console's big-endian.
void check_fog(const std::vector<uint8_t>& file) {
    std::string why;
    preburst_import::Bytes host;
    if (!preburst_import::host_fog_entries(file.data(), file.size(), host, why)) {
        fail("the importer refuses it: " + why);
        return;
    }
    if (host.size() != file.size() || host.size() % sizeof(FogEntry) != 0 ||
        host.size() > preburst_import::fog_entry_count * sizeof(FogEntry)) {
        fail("the host's file is not whole FogEntry records within the game's 128");
        return;
    }
    std::vector<FogEntry> entries(preburst_import::fog_entry_count);
    std::memcpy(entries.data(), host.data(), host.size());
    const size_t count = host.size() / sizeof(FogEntry);
    float most_end = 0, most_rate = 0;
    for (size_t i = 0; i < count; ++i) {
        const FogEntry& entry = entries[i];
        const uint8_t* const record = file.data() + i * sizeof(FogEntry);
        ++totals.records;
        same(entry.flags, be32(record + 0x00), "flags", i);
        same(entry.color, be32(record + 0x04), "the colour", i);
        same(bits_of(entry.end), be32(record + 0x08), "the end", i);
        same(bits_of(entry.start), be32(record + 0x0C), "the start", i);
        same(bits_of(entry.rate), be32(record + 0x10), "the rate", i);
        same(entry.pad_14, be32(record + 0x14), "pad_14", i);
        for (size_t k = 0; k < 8; ++k)
            same(bits_of(entry.waves[k]), be32(record + 0x18 + 4 * k), "a wave", i);
        ++totals.fields;
        if (std::memcmp(entry.wave_phases, record + 0x38, sizeof entry.wave_phases) != 0)
            fail("the wave phases of entry " + std::to_string(i) + " are not the console's");
        if (entry.flags > 7 || !finite(entry.end) || !finite(entry.start) || !(entry.rate >= 0) || entry.rate > 1)
            fail("entry " + std::to_string(i) + " does not read as a fog entry big-endian");
        most_end = std::max(most_end, entry.end);
        most_rate = std::max(most_rate, entry.rate);
    }
    ++totals.files;
    std::printf("preburst_table_files: %s: %zu fog entries, the farthest end %g, the largest rate %g\n", where.c_str(),
                count, most_end, most_rate);
}

// indinfo.dat, copied: TEffIndirectRecipe records of bytes alone, the 64 TEffIndirectCtrl reads.
void check_indirect(const std::vector<uint8_t>& file) {
    static_assert(sizeof(TEffIndirectRecipe) == 8, "the recipe is 8 bytes");
    if (file.size() != 64 * sizeof(TEffIndirectRecipe))
        fail("the file is " + std::to_string(file.size()) + " bytes, not 64 recipes");
    ++totals.files;
    totals.records += file.size() / sizeof(TEffIndirectRecipe);
    std::printf("preburst_table_files: %s: %zu recipes of bytes alone, which no order changes\n", where.c_str(),
                file.size() / sizeof(TEffIndirectRecipe));
}

// indirect.dat, converted: the eight TEffIndirectSource records load_indirect_dat copies (TEffIndirectCtrl.cpp:
// 86-120), each a GVR's header and its I8 texels, as bytes, and its texture_id, which get_indirect_source_id reads
// (:141), the console's read big-endian: ascending ids, which read little-endian would not be.
void check_indirect_sources(const std::vector<uint8_t>& file) {
    std::string why;
    preburst_import::Bytes host;
    if (!preburst_import::host_indirect_sources(file.data(), file.size(), host, why)) {
        fail("the importer refuses it: " + why);
        return;
    }
    constexpr size_t count = 8;
    if (host.size() != count * sizeof(TEffIndirectSource) || file.size() != host.size()) {
        fail("the host's file is not the eight TEffIndirectSource records load_indirect_dat copies");
        return;
    }
    uint32_t last = 0;
    for (size_t i = 0; i < count; ++i) {
        TEffIndirectSource source;
        std::memcpy(&source, host.data() + i * sizeof source, sizeof source);
        const uint8_t* const record = file.data() + i * sizeof source;
        ++totals.records;
        same(static_cast<uint32_t>(source.texture_id), be32(record + 8), "texture_id", i);
        ++totals.fields;
        if (std::memcmp(source.header, record, sizeof source.header) != 0 ||
            std::memcmp(source.header_tail, record + 0xC, sizeof source.header_tail) != 0 ||
            std::memcmp(source.pixels, record + 0x20, sizeof source.pixels) != 0)
            fail("source " + std::to_string(i) + "'s header or texels are not the console's bytes");
        if (i != 0 && static_cast<uint32_t>(source.texture_id) != last + 1)
            fail("source " + std::to_string(i) + "'s texture_id does not follow the one before");
        last = static_cast<uint32_t>(source.texture_id);
    }
    ++totals.files;
    std::printf("preburst_table_files: %s: %zu indirect sources, texture ids %#x to %#x\n", where.c_str(), count,
                be32(file.data() + 8), last);
}

// lightentry.bin, copied: each LightEntry as init_area_lights copies and swaps it.
void check_lights(const std::vector<uint8_t>& file) {
    constexpr size_t words = sizeof(LightEntry) / 4;
    if (file.size() % sizeof(LightEntry) != 0 || file.size() == 0) {
        fail("the file is not whole LightEntry records");
        return;
    }
    const size_t count = file.size() / sizeof(LightEntry);
    size_t implausible_be = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* const record = file.data() + i * sizeof(LightEntry);
        LightEntry entry;
        std::memcpy(&entry, record, sizeof entry);
        entry.bswap_data();
        uint32_t host[words];
        std::memcpy(host, &entry, sizeof entry);
        ++totals.records;
        for (size_t k = 0; k < words; ++k)
            same(host[k], le32(record + 4 * k), "a word", i);
        const float colours[] = {entry.color.a,         entry.color.r,         entry.color.g,
                                 entry.color.b,         entry.ambient_color.a, entry.ambient_color.r,
                                 entry.ambient_color.g, entry.ambient_color.b};
        for (const float c : colours)
            if (!(c >= 0 && c <= 1))
                fail("entry " + std::to_string(i) + "'s colours are not in [0, 1] read little-endian");
        for (size_t k = 0; k < words; ++k)
            if (!finite(as_float(le32(record + 4 * k))))
                fail("entry " + std::to_string(i) + " holds a word that is no finite float read little-endian");
        for (size_t k = 0x24 / 4; k < words; ++k) {
            const float c = as_float(be32(record + 4 * k));
            if (!(c >= 0 && c <= 1)) {
                ++implausible_be;
                break;
            }
        }
    }
    ++totals.files;
    std::printf("preburst_table_files: %s: %zu light entries, %zu of them with a colour outside [0, 1] read "
                "big-endian\n",
                where.c_str(), count, implausible_be);
    if (implausible_be == 0)
        fail("the entries read as plausibly big-endian as little-endian");
}

// BattleParamEntry*.dat, copied: the file read whole as a BattleParameterFile, each record swapped as
// load_battle_param_entry swaps the difficulty's bank.
void check_battle(const std::vector<uint8_t>& file) {
    static_assert(sizeof(player_stats) == 0x24 && sizeof(AttackParams) == 0x30 && sizeof(ActorParamBlock) == 0x20 &&
                      sizeof(BattleMovementParams) == 0x30 && sizeof(BattleParameterFile) == 0xF600,
                  "the console's layouts");
    if (file.size() != sizeof(BattleParameterFile)) {
        fail("the file is " + std::to_string(file.size()) + " bytes, not a BattleParameterFile");
        return;
    }
    const auto params = std::make_unique<BattleParameterFile>();
    std::memcpy(static_cast<void*>(params.get()), file.data(), file.size());
    const uint8_t* const base = file.data();
    // The floats' words that are not zero, and how many read as a float of 1e-6 to 1e6 in each order.
    size_t floats = 0, plausible_le = 0, plausible_be = 0;
    const auto weigh = [&](const uint8_t* word) {
        if (le32(word) == 0)
            return;
        ++floats;
        plausible_le += plausible(as_float(le32(word))) ? 1 : 0;
        plausible_be += plausible(as_float(be32(word))) ? 1 : 0;
    };
    for (size_t d = 0; d < 4; ++d)
        for (size_t i = 0; i < 96; ++i) {
            const size_t r = d * 96 + i;
            player_stats& stats = params->stats[d][i];
            stats.bswap();
            const uint8_t* p = base + offsetof(BattleParameterFile, stats) + r * sizeof(player_stats);
            const s16 values[] = {stats.stats.atp, stats.stats.mst, stats.stats.evp, stats.stats.hp,
                                  stats.stats.dfp, stats.stats.ata, stats.stats.lck, stats.esp};
            for (size_t k = 0; k < 8; ++k)
                same(static_cast<u16>(values[k]), le16(p + 2 * k), "a stat", r);
            same(bits_of(stats.proportions), le32(p + 0x10), "the proportions", r);
            same(bits_of(stats.knockback_resist), le32(p + 0x14), "the knockback resistance", r);
            same(static_cast<uint32_t>(stats.level), le32(p + 0x18), "the level", r);
            same(static_cast<uint32_t>(stats.exp), le32(p + 0x1C), "the experience", r);
            same(static_cast<uint32_t>(stats.meseta), le32(p + 0x20), "the meseta", r);
            weigh(p + 0x10);
            weigh(p + 0x14);

            AttackParams& attack = params->attacks[d][i];
            attack.byteswap_packet();
            p = base + offsetof(BattleParameterFile, attacks) + r * sizeof(AttackParams);
            same(static_cast<u16>(attack.atp_min), le16(p + 0), "atp_min", r);
            same(static_cast<u16>(attack.atp_max), le16(p + 2), "atp_max", r);
            same(static_cast<u16>(attack.ata), le16(p + 4), "ata", r);
            same(bits_of(attack.attack_range), le32(p + 8), "the attack range", r);
            same(static_cast<uint32_t>(attack.attack_angle), le32(p + 0xC), "the attack angle", r);
            same(bits_of(attack.damage_radius), le32(p + 0x10), "the damage radius", r);
            weigh(p + 8);
            weigh(p + 0x10);

            ActorParamBlock& resist = params->resistances[d][i];
            resist.swap_endian();
            p = base + offsetof(BattleParameterFile, resistances) + r * sizeof(ActorParamBlock);
            for (size_t k = 0; k < 6; ++k)
                same(static_cast<u16>(resist.values[k]), le16(p + 2 * k), "a resistance", r);
            same(static_cast<uint32_t>(resist.value_1c), le32(p + 0x1C), "value_1c", r);

            BattleMovementParams& movement = params->movement[d][i];
            for (size_t k = 0; k < 6; ++k) {
                bswap_32(&movement.words.floats[k]);
                bswap_32(&movement.words.integers[k]);
            }
            p = base + offsetof(BattleParameterFile, movement) + r * sizeof(BattleMovementParams);
            for (size_t k = 0; k < 6; ++k) {
                same(bits_of(movement.values.floats[k]), le32(p + 4 * k), "a movement float", r);
                same(static_cast<uint32_t>(movement.values.integers[k]), le32(p + 0x18 + 4 * k), "a movement integer",
                     r);
                weigh(p + 4 * k);
            }
            totals.records += 4;
        }
    ++totals.files;
    std::printf("preburst_table_files: %s: 4 banks of 96 records of each kind; of their %zu floats not zero, %zu are "
                "of 1e-6 to 1e6 read little-endian, %zu big-endian\n",
                where.c_str(), floats, plausible_le, plausible_be);
    if (floats == 0 || plausible_le != floats || plausible_be * 2 > floats)
        fail("the floats do not read as little-endian words");
}

// ItemMagMotion.dat, copied: the mags' 90 follow motions as TItemMag::load_data_files reads them, every word but the
// bytes at 4 and 12 swapped by the game's bswap_32 (TItemMag.cpp:415-436).
void check_mag_motion(const std::vector<uint8_t>& file) {
    constexpr size_t motions = 90;
    static_assert(sizeof(MagFollowParameters) == 0x64, "MagFollowParameters is the console's 0x64 bytes on the host");
    if (file.size() != motions * sizeof(MagFollowParameters)) {
        fail("the file is not 90 MagFollowParameters");
        return;
    }
    std::vector<MagFollowParameters> entries(motions);
    std::memcpy(entries.data(), file.data(), file.size());
    size_t joints_be = 0, floats = 0, plausible_le = 0;
    for (size_t i = 0; i < motions; ++i) {
        MagFollowParameters& motion = entries[i];
        bswap_32(reinterpret_cast<u32*>(&motion.joint_index));
        bswap_32(reinterpret_cast<u32*>(&motion.follow_scale));
        for (size_t k = 0; k < 3; ++k) {
            bswap_32(reinterpret_cast<u32*>(&motion.drift_amplitude[k]));
            bswap_32(reinterpret_cast<u32*>(&motion.base_rotation[k]));
            bswap_32(reinterpret_cast<u32*>(&motion.drift_velocity[k]));
        }
        for (MagAxisOscillationParameters& axis : motion.translation) {
            bswap_32(reinterpret_cast<u32*>(&axis.amplitude));
            bswap_32(&axis.pad_04);
            bswap_32(reinterpret_cast<u32*>(&axis.phase_offset));
            bswap_32(reinterpret_cast<u32*>(&axis.phase_velocity));
        }
        const uint8_t* const record = file.data() + i * sizeof(MagFollowParameters);
        uint32_t host[sizeof(MagFollowParameters) / 4];
        std::memcpy(host, &motion, sizeof motion);
        ++totals.records;
        for (size_t k = 0; k < sizeof(MagFollowParameters) / 4; ++k)
            if (k != 1 && k != 3)
                same(host[k], le32(record + 4 * k), "a word", i);
        ++totals.fields;
        if (std::memcmp(&motion.pad_04, record + 4, 4) != 0 || std::memcmp(&motion.moving_pitch, record + 12, 4) != 0)
            fail("the bytes at 4 and 12 of motion " + std::to_string(i) + " are not the console's");
        if (motion.joint_index < -1 || motion.joint_index > 127)
            fail("motion " + std::to_string(i) + "'s joint is not -1 or a node's index read little-endian");
        // A joint of -1 reads alike in either order, so only the others tell the order.
        const int32_t joint_be = static_cast<int32_t>(be32(record));
        joints_be += joint_be != motion.joint_index && joint_be >= -1 && joint_be <= 127;
        const float values[] = {motion.follow_scale,
                                motion.drift_amplitude[0],
                                motion.drift_amplitude[1],
                                motion.drift_amplitude[2],
                                motion.translation[0].amplitude,
                                motion.translation[1].amplitude,
                                motion.translation[2].amplitude};
        for (const float value : values) {
            floats += value != 0;
            plausible_le += value != 0 && plausible(value) && finite(value);
        }
    }
    ++totals.files;
    std::printf("preburst_table_files: %s: 90 mag motions; of their joints not alike in both orders, %zu are of -1 to "
                "127 read big-endian; of their %zu floats not zero, %zu are of 1e-6 to 1e6 read little-endian\n",
                where.c_str(), joints_be, floats, plausible_le);
    if (joints_be != 0 || floats == 0 || plausible_le != floats)
        fail("the motions do not read as little-endian words");
}

// ItemShieldEntry.dat, copied: the shields' 50 block effects as TItemProShield::load_data reads them, each of an
// entry's 11 words swapped by the game's bswap_32 (TItemProShield.cpp:41-63).
void check_shield_entries(const std::vector<uint8_t>& file) {
    constexpr size_t effects = 50;
    static_assert(sizeof(ShieldEffectEntry) == 0x2C, "ShieldEffectEntry is the console's 0x2C bytes on the host");
    if (file.size() != effects * sizeof(ShieldEffectEntry)) {
        fail("the file is not 50 ShieldEffectEntry");
        return;
    }
    std::vector<ShieldEffectEntry> entries(effects);
    std::memcpy(entries.data(), file.data(), file.size());
    // The words that read differently in the two orders, and how many of them are of -1 to 4095 in each order: a
    // particle's id (-1 for none) or a count of frames or bursts.
    size_t differing = 0, small_le = 0, small_be = 0, particles = 0;
    const auto small = [](int32_t value) { return value >= -1 && value <= 4095; };
    for (size_t i = 0; i < effects; ++i) {
        ShieldEffectEntry& entry = entries[i];
        for (s32& id : entry.particle_ids)
            bswap_32(reinterpret_cast<u32*>(&id));
        bswap_32(reinterpret_cast<u32*>(&entry.first_delay));
        bswap_32(reinterpret_cast<u32*>(&entry.interval));
        bswap_32(reinterpret_cast<u32*>(&entry.burst_count));
        const uint8_t* const record = file.data() + i * sizeof(ShieldEffectEntry);
        int32_t host[sizeof(ShieldEffectEntry) / 4];
        std::memcpy(host, &entry, sizeof entry);
        ++totals.records;
        for (size_t k = 0; k < sizeof(ShieldEffectEntry) / 4; ++k) {
            same(static_cast<uint32_t>(host[k]), le32(record + 4 * k), "a word", i);
            ++totals.fields;
            if (le32(record + 4 * k) == be32(record + 4 * k))
                continue;
            ++differing;
            small_le += small(host[k]);
            small_be += small(static_cast<int32_t>(be32(record + 4 * k)));
        }
        for (const s32 id : entry.particle_ids)
            particles += id != -1;
        if (!small(entry.first_delay) || !small(entry.interval) || !small(entry.burst_count))
            fail("effect " + std::to_string(i) + "'s delay, interval or count is not of -1 to 4095 read little-endian");
    }
    ++totals.files;
    std::printf("preburst_table_files: %s: 50 shield effects, %zu particles; of their words not alike in both orders "
                "(%zu), %zu are of -1 to 4095 read little-endian, %zu big-endian\n",
                where.c_str(), particles, differing, small_le, small_be);
    if (differing == 0 || small_le != differing || small_be != 0)
        fail("the effects do not read as little-endian words");
}

enum class Kind { none, chat_sensor, symbol_chat, fog, indirect, indirect_sources, lights, battle, mag_motion, shield };

Kind kind_of(const std::string& path) {
    const std::string name = folded(path.substr(path.find_last_of('/') + 1));
    if (name == "chatsensor.prs")
        return Kind::chat_sensor;
    if (name == "symbolchatcolli.prs")
        return Kind::symbol_chat;
    if (name == "fogentry.dat" || name == "fogentry_a.dat")
        return Kind::fog;
    if (name == "indinfo.dat")
        return Kind::indirect;
    if (name == "indirect.dat")
        return Kind::indirect_sources;
    if (name == "lightentry.bin")
        return Kind::lights;
    if (preburst_test::path_matches("battleparamentry*.dat", name.c_str()))
        return Kind::battle;
    if (name == "itemmagmotion.dat")
        return Kind::mag_motion;
    if (name == "itemshieldentry.dat")
        return Kind::shield;
    return Kind::none;
}

// The file at path, as its rule decides it: converted by recipe, or copied when recipe is null.
void check(const std::string& path, Kind kind, const std::vector<uint8_t>& bytes) {
    where = path;
    switch (kind) {
    case Kind::chat_sensor: check_chat_sensor(bytes); break;
    case Kind::symbol_chat: check_symbol_chat(bytes); break;
    case Kind::fog: check_fog(bytes); break;
    case Kind::indirect: check_indirect(bytes); break;
    case Kind::indirect_sources: check_indirect_sources(bytes); break;
    case Kind::lights: check_lights(bytes); break;
    case Kind::battle: check_battle(bytes); break;
    case Kind::mag_motion: check_mag_motion(bytes); break;
    case Kind::shield: check_shield_entries(bytes); break;
    case Kind::none: break;
    }
}

// What the importer's rules decide for the file, which must be the fate the test reads it by.
bool decided(const std::string& path, Kind kind) {
    const bool converted = kind == Kind::chat_sensor || kind == Kind::fog || kind == Kind::indirect_sources;
    const char* const recipe = kind == Kind::chat_sensor        ? "cpt.chat_sensor_table"
                               : kind == Kind::indirect_sources ? "table.indirect_source"
                                                                : "table.fog_entry";
    preburst_import::MemberFate fate{};
    const preburst_import::Converter* converter = nullptr;
    std::string why;
    if (!preburst_import::decide_member(path, fate, converter, why)) {
        fail(why);
        return false;
    }
    if (converted ? fate != preburst_import::MemberFate::converted || std::strcmp(converter->recipe, recipe) != 0
                  : fate != preburst_import::MemberFate::copied) {
        fail(std::string("the importer's rules do not ") + (converted ? "convert it by " : "copy it") +
             (converted ? recipe : ""));
        return false;
    }
    return true;
}

} // namespace

int preburst_check_table_files(const char* dir) {
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_table_files: %s: skipped\n", why.c_str());
        return 77;
    }
    size_t root_files = 0, members = 0, archives = 0;
    for (const std::string& path : disc.files()) {
        where = path;
        const Kind kind = kind_of(path);
        const std::string name = folded(path);
        const bool gsl = preburst_test::path_matches("gsl_*.gsl", name.c_str()) &&
                         !preburst_test::path_matches("gsl_set_*.gsl", name.c_str());
        archives += gsl;
        if (kind == Kind::none && !gsl)
            continue;
        std::vector<uint8_t> file;
        if (!disc.read(path.c_str(), file)) {
            fail("the disc's file cannot be read");
            continue;
        }
        if (!gsl) {
            if (decided(path, kind)) {
                check(path, kind, file);
                ++root_files;
            }
            continue;
        }
        preburst_import::Gsl archive;
        if (!preburst_import::read_gsl(file.data(), file.size(), Order::console, archive, why)) {
            fail("the disc's archive cannot be read: " + why);
            continue;
        }
        for (const preburst_import::GslMember& member : archive.members) {
            const std::string member_path = preburst_import::gsl_member_path(path.c_str(), member);
            const Kind member_kind = kind_of(member_path);
            where = member_path;
            if (member_kind == Kind::none || !decided(member_path, member_kind))
                continue;
            check(member_path, member_kind, member.data);
            ++members;
        }
    }
    where = "the disc";
    std::printf(
        "preburst_table_files: %zu files at the root and %zu members of %zu areas' archives read by their types: "
        "%zu records, %zu fields the console's, %zu texts, %zu pointers inside their files\n",
        root_files, members, archives, totals.records, totals.fields, totals.texts, totals.pointers);
    // ChatSensor.prs, symbolchatcolli.prs, fogentry.dat, fogentry_a.dat, indinfo.dat, indirect.dat, lightentry.bin,
    // four BattleParamEntry files, ItemMagMotion.dat and ItemShieldEntry.dat, and the ChatSensor.prs and
    // symbolchatcolli.prs members of the 46 areas' archives, 30 and 26 of them.
    if (root_files != 13 || archives != 46 || members != 56)
        fail("not every table of the disc is read");
    if (failures != 0)
        std::printf("preburst_table_files: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
