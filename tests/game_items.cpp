// SPDX-License-Identifier: GPL-3.0-or-later
// The item tables as the game reads them (preburst_item_files). ItemPMT.prs and ItemMagEdit.prs, laid out for the host
// by the importer (host_item_pmt, host_mag_edit), are decoded by the game's prs_decompress_alloc into a block of the
// size RelocatedFile gives each, 0x10000 and 0x1000 (item_pmt.cpp:507, TItemMag.cpp:438), and relocated by its
// apply_rel_relocations, as RelocatedFile does (TItemLoad.cpp:287-304); each ItemPT*.rel of itempt.gsl and ItemRT*.rel
// of itemrt.gsl, laid out by host_item_drop and host_item_rare_drop, is relocated in a block of 0xC00 bytes, as
// load_relocatable_file relocates them into TItemDrop's buffers (MallocLoadFilePrc.cpp:1123-1133,
// TItemDrop.cpp:329-340, :884-885). The decompilation's own types then read each host tree, ItemPmt, MagEditData,
// ItemDropTable and ItemDropRareTable down to every record, and every value they read is checked against the console's
// bytes, read big-endian, field by field as the types lay them out. Each pointer must land in its data, with its
// count's records or, for an array the file gives no count for, as many as fit before the console's next object, one
// console offset must become one host address wherever it is pointed at, and every byte of the console's data must be
// read, or be zero. Then the game's own readers of ItemPMT run on the host's table (item_pmt.cpp:335-491), and what
// each returns must be in the host's data and hold the console's bytes; a record one past a list's count must be the
// host's address of the console object it reads. Skipped (77) without the disc. Pioneer 2's counters' files are read
// the same way, by their own check (preburst_counter_files, at its entry below).
//
// The item registry (preburst_item_registry): the game's table of every live item, 1024 pointers sorted by id
// (init_item_system, TItem.cpp:316-318), which TItem::insert_sorted_by_id fills and TItem::unregister_item empties,
// each moving the entries past a slot by a count of the console's bytes, four an entry (TItem.cpp:708, :735), and
// find_item_by_id searches. A host's entry is 8 bytes, so the console's count moves half of them and the table loses
// and doubles items; sonarlib's layout pass writes each such count by sizeof for the build (sonarlib's docs/porting.md,
// The layout pass). Here the game's functions fill every slot, twice the 512 host pointers the console's bytes of the
// table hold, each new entry going inside the table, and empty it in another order, and after each step the table must
// hold exactly the items in it, in order, each found by its id, and at the end no entry at all. The items are storage
// of TItem's size with the id set, which is all of an item the three functions read; a TItem's constructor needs the
// game's item tables, pools and tasks. Its first word is TItem's table of virtual functions where the host's C++ ABI is
// the Itanium one, so a build with UndefinedBehaviorSanitizer, which checks an object's type by that word at each use,
// takes the storage as an item too. The table is the test's, allocated and cleared as init_item_system does: that
// function also loads the items' models, so its own clear, a count of the same kind, is not run here.
#include "types.h"
#include "cri/adx/Adxf.h"
#include "pso/item/TItem.h"
#include "pso/item/TItemData.h"
#include "pso/item/TItemDisconnectCtrl.h"
#include "pso/item/TItemObject.h"
#include "pso/item/TLoadInfo.h"
#include "pso/item/armor/TItemProArmor.h"
#include "pso/item/armor/TItemProUnit.h"
#include "pso/item/drop/TItemDrop.h"
#include "pso/item/item_param.h"
#include "pso/item/item_pmt.h"
#include "pso/item/mag/TItemMag.h"
#include "pso/item/mag/TItemMagSub.h"
#include "pso/item/shop/ShopArmorStock.h"
#include "pso/item/shop/ShopToolStock.h"
#include "pso/item/shop/ShopWeaponStock.h"
#include "pso/system/MallocLoadFilePrc.h"
#include "pso/system/NinjaTypes.h"
#include "pso/system/prs.h"
#include "pso/technique/TechniqueBoost.h"
#include "pso/ui/CounterTextLookup.h"
#include "pso/ui/city/JudgeItem.h"
#include "pso/weapon/TItemWeapon.h"
#include "pso/weapon/WeaponAttackActions.h"

#include "disc_image.hpp"
#include "preburst_import.hpp"
#include "walk_roots.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

// The counters' text the game reads (CounterTextLookup.cpp:16), which no header declares.
extern const char**** shop_text_groups;

// TItem's table of virtual functions by its name in the Itanium C++ ABI, where the offset to the object's top and its
// type come before the first function: the word an item's storage begins with (preburst_item_registry). Assembly labels
// omit the target's C symbol prefix, so Mach-O (where __USER_LABEL_PREFIX__ is '_') needs __ZTV5TItem.
#if defined(__GXX_ABI_VERSION)
#define PREBURST_ASM_STR_(x) #x
#define PREBURST_ASM_STR(x) PREBURST_ASM_STR_(x)
#if defined(__USER_LABEL_PREFIX__)
extern void* const preburst_titem_vtable[] __asm__(PREBURST_ASM_STR(__USER_LABEL_PREFIX__) "_ZTV5TItem");
#else
extern void* const preburst_titem_vtable[] __asm__("_ZTV5TItem");
#endif
#undef PREBURST_ASM_STR
#undef PREBURST_ASM_STR_
#endif

namespace {

using preburst_import::Order;

int failures = 0;
std::string where;
// The check whose lines fail prints: preburst_item_files, preburst_item_registry or preburst_counter_files.
const char* check = "preburst_item_files";

void fail(const std::string& what) {
    if (++failures <= 50)
        std::printf("%s: %s: %s\n", check, where.c_str(), what.c_str());
}

std::string hex(uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof text, "0x%llX", static_cast<unsigned long long>(value));
    return text;
}

uint32_t be32(const uint8_t* p) { return preburst_import::load32(p, Order::console); }
uint16_t be16(const uint8_t* p) { return preburst_import::load16(p, Order::console); }

// One scalar field of a type, or an array of them: its offset, its element's size and its elements.
struct Field {
    uint32_t offset, size, count;
};
using Layout = std::vector<Field>;

template <class M>
Field field(size_t offset) {
    using E = std::remove_all_extents_t<M>;
    static_assert(std::is_arithmetic_v<E>, "a field of scalars");
    return {static_cast<uint32_t>(offset), sizeof(E), sizeof(M) / sizeof(E)};
}
#define FIELD(T, m) field<decltype(T::m)>(offsetof(T, m))

// A layout of count records of stride bytes of inner, from offset.
Layout nested(const Layout& inner, size_t offset, size_t stride = 0, size_t count = 1) {
    Layout out;
    for (size_t i = 0; i < count; ++i)
        for (const Field& f : inner)
            out.push_back({static_cast<uint32_t>(offset + i * stride + f.offset), f.size, f.count});
    return out;
}

Layout join(std::initializer_list<Layout> parts) {
    Layout out;
    for (const Layout& part : parts)
        out.insert(out.end(), part.begin(), part.end());
    return out;
}

// The records the tables hold, by the decompilation's types: a weapon's, an armor's and a mag's start with their
// ItemPmtHeader (item_pmt.h; importer/preburst.schema, ItemPmtHeader).
const Layout header_layout = {FIELD(ItemPmtHeader, id), FIELD(ItemPmtHeader, model), FIELD(ItemPmtHeader, texture)};
const Layout weapon_layout =
    join({header_layout,
          {FIELD(WeaponParams, class_flags), FIELD(WeaponParams, atp_min), FIELD(WeaponParams, atp_max),
           FIELD(WeaponParams, atp_required), FIELD(WeaponParams, mst_required), FIELD(WeaponParams, ata_required),
           FIELD(WeaponParams, mst), FIELD(WeaponParams, max_grind), FIELD(WeaponParams, photon_color),
           FIELD(WeaponParams, special), FIELD(WeaponParams, ata), FIELD(WeaponParams, stat_boost),
           FIELD(WeaponParams, gun_point_joint), FIELD(WeaponParams, trail_joints), FIELD(WeaponParams, color_node),
           FIELD(WeaponParams, effect_nodes), FIELD(WeaponParams, pad_24), FIELD(WeaponParams, technique_boost),
           FIELD(WeaponParams, flags)}});
const Layout armor_layout =
    join({header_layout,
          {FIELD(ArmorPmtEntry, dfp), FIELD(ArmorPmtEntry, evp), FIELD(ArmorPmtEntry, block_particle),
           FIELD(ArmorPmtEntry, block_effect), FIELD(ArmorPmtEntry, class_flags), FIELD(ArmorPmtEntry, required_level),
           FIELD(ArmorPmtEntry, efr), FIELD(ArmorPmtEntry, eth), FIELD(ArmorPmtEntry, eic), FIELD(ArmorPmtEntry, edk),
           FIELD(ArmorPmtEntry, elt), FIELD(ArmorPmtEntry, dfp_range), FIELD(ArmorPmtEntry, evp_range),
           FIELD(ArmorPmtEntry, stat_boost), FIELD(ArmorPmtEntry, pad_19), FIELD(ArmorPmtEntry, model_type)}});
const Layout unit_layout = {FIELD(UnitPmtEntry, id),          FIELD(UnitPmtEntry, type),
                            FIELD(UnitPmtEntry, skin),        FIELD(UnitPmtEntry, stat),
                            FIELD(UnitPmtEntry, stat_amount), FIELD(UnitPmtEntry, modifier_amount)};
const Layout tool_layout = {FIELD(ItemToolPmt, id),     FIELD(ItemToolPmt, type),      FIELD(ItemToolPmt, skin),
                            FIELD(ItemToolPmt, amount), FIELD(ItemToolPmt, technique), FIELD(ItemToolPmt, cost),
                            FIELD(ItemToolPmt, flags)};
const Layout mag_layout = join(
    {header_layout,
     {FIELD(MagPmtRecord, feed_table), FIELD(MagPmtRecord, photon_blast), FIELD(MagPmtRecord, activation_rate),
      FIELD(MagPmtRecord, trigger_actions), FIELD(MagPmtRecord, trigger_modes), FIELD(MagPmtRecord, class_flags)}});
const Layout argb_layout = {FIELD(NJS_ARGB, a), FIELD(NJS_ARGB, r), FIELD(NJS_ARGB, g), FIELD(NJS_ARGB, b)};
const Layout color_layout = join({{FIELD(WeaponColorDescriptor, mode)},
                                  nested(argb_layout, offsetof(WeaponColorDescriptor, first)),
                                  nested(argb_layout, offsetof(WeaponColorDescriptor, second))});
const Layout range_layout = {FIELD(WeaponRangeRecord, reach), FIELD(WeaponRangeRecord, apex_offset),
                             FIELD(WeaponRangeRecord, horizontal_angle), FIELD(WeaponRangeRecord, vertical_angle),
                             FIELD(WeaponRangeRecord, max_targets)};
const Layout f32_layout = {field<f32>(0)};
const Layout s32_layout = {field<s32>(0)};
const Layout u16_layout = {field<u16>(0)};
const Layout special_layout = {FIELD(WeaponSpecialParam, type), FIELD(WeaponSpecialParam, amount)};
const Layout cue_layout = {FIELD(ItemSoundCue, key), FIELD(ItemSoundCue, pitch)};
const Layout sound_set_layout = join({nested(cue_layout, offsetof(WeaponSoundSet, owner), sizeof(ItemSoundCue), 2),
                                      nested(cue_layout, offsetof(WeaponSoundSet, target), sizeof(ItemSoundCue), 2)});
const Layout stat_boost_layout = {FIELD(ItemStatBoost, stat), FIELD(ItemStatBoost, pad_1), FIELD(ItemStatBoost, amount),
                                  FIELD(ItemStatBoost, pad_4)};
const Layout combination_layout = {FIELD(ItemCombination, use_item),    FIELD(ItemCombination, equipped_item),
                                   FIELD(ItemCombination, result_item), FIELD(ItemCombination, mag_level),
                                   FIELD(ItemCombination, grind),       FIELD(ItemCombination, level),
                                   FIELD(ItemCombination, section_id),  FIELD(ItemCombination, pad_D)};
const Layout boost_layout = {FIELD(TechniqueBoostParam, technique), FIELD(TechniqueBoostParam, flags),
                             FIELD(TechniqueBoostParam, amount)};
const Layout choice_layout = {FIELD(ItemChoice, code), FIELD(ItemChoice, weight)};
const Layout code_layout = {FIELD(ItemPmtCode, code), FIELD(ItemPmtCode, pad_3)};
const Layout rule_layout = {FIELD(WeaponRangeRule, group), FIELD(WeaponRangeRule, index),
                            FIELD(WeaponRangeRule, record), FIELD(WeaponRangeRule, mode)};
const Layout oscillation_layout = {FIELD(MagNodeOscillationState, flags), FIELD(MagNodeOscillationState, speed),
                                   FIELD(MagNodeOscillationState, value), FIELD(MagNodeOscillationState, minimum),
                                   FIELD(MagNodeOscillationState, maximum)};
const Layout meseta_layout = {FIELD(ItemDropMesetaRange, lo), FIELD(ItemDropMesetaRange, hi)};
const Layout level_layout = {FIELD(ItemDropLevelRange, lo), FIELD(ItemDropLevelRange, hi)};
const Layout rare_layout = {FIELD(ItemDropRareEntry, chance), FIELD(ItemDropRareEntry, type)};

// What the run read.
struct Totals {
    size_t files = 0, pointers = 0, records = 0, fields = 0, bytes = 0, readers = 0, past_count = 0, unread = 0;
};
Totals totals;

// A relocated host copy of a console tree, read back by its types and compared with the console's bytes.
class Tree {
  public:
    // The console's decoded file and the host's block the game relocated, with the host's file as it was before.
    bool load(const preburst_import::Bytes& console, const preburst_import::Bytes& host_file, const uint8_t* block) {
        std::string why;
        if (!preburst_import::read_inline(console.data(), console.size(), Order::console, console_, why)) {
            fail("the disc's file cannot be read as relocatable data: " + why);
            return false;
        }
        preburst_import::Relocatable host;
        if (!preburst_import::read_inline(host_file.data(), host_file.size(), Order::host, host, why)) {
            fail("the host's file cannot be read back: " + why);
            return false;
        }
        bytes_ = console.data();
        size_ = console_.trailer.reloc_offset;
        read_.assign(size_, false);
        block_ = block;
        host_size_ = host.trailer.reloc_offset;
        host_root_ = block + host.trailer.root_offset;
        // An object the file gives no count for runs up to the next a pointer or the root reaches, or the data's end.
        for (const uint64_t slot : console_.slots) {
            slots_.insert(static_cast<uint32_t>(slot));
            starts_.insert(be32(bytes_ + slot));
        }
        starts_.insert(console_.trailer.root_offset);
        starts_.insert(size_);
        return true;
    }

    uint32_t root() const { return console_.trailer.root_offset; }
    // The host's address of the console's object at offset, where a pointer reaches it; NULL where none does.
    const void* host_of(uint32_t offset) const {
        const auto found = addresses_.find(offset);
        return found == addresses_.end() ? nullptr : found->second;
    }
    const void* host_root() const { return host_root_; }
    const uint8_t* at(uint32_t offset) const { return bytes_ + offset; }
    bool in_host(const void* p, size_t size) const {
        const auto* b = static_cast<const uint8_t*>(p);
        return b >= block_ && b <= block_ + host_size_ && static_cast<size_t>(block_ + host_size_ - b) >= size;
    }

    // The console's bytes from offset up to the next object.
    uint32_t extent(uint32_t offset) const { return *starts_.upper_bound(offset) - offset; }

    void mark(uint32_t offset, size_t size) {
        for (size_t i = offset; i < offset + size && i < size_; ++i)
            read_[i] = true;
    }

    // A pointer at the console's offset, and the host's for it: NULL for a slot the table does not list; else size
    // console bytes and host_size host bytes where they point, one host address for one console offset. to is the
    // console's offset when it points.
    bool link(uint32_t offset, const void* host, size_t size, size_t host_size, const char* what, uint32_t& to) {
        mark(offset, 4);
        if (slots_.count(offset) == 0) {
            if (be32(at(offset)) != 0 || host != nullptr)
                fail(std::string(what) + " at " + hex(offset) + " is not a pointer of the console's and the host's");
            return false;
        }
        to = be32(at(offset));
        ++totals.pointers;
        if (to > size_ || size_ - to < size) {
            fail(std::string(what) + " at " + hex(offset) + " points past the console's data");
            return false;
        }
        if (!in_host(host, host_size)) {
            fail(std::string(what) + " at " + hex(offset) + " does not point at " + std::to_string(host_size) +
                 " bytes of the host's data");
            return false;
        }
        const auto [known, added] = addresses_.try_emplace(to, host);
        if (!added && known->second != host) {
            fail(std::string(what) + " at " + hex(offset) + " points at console " + hex(to) +
                 ", which another pointer makes another host address");
            return false;
        }
        return true;
    }

    // A pointer to an array the file gives no count for: as many elements of size bytes on the console and
    // host_size on the host as fit before the console's next object, in count.
    bool extent_link(uint32_t offset, const void* host, uint32_t size, size_t host_size, const char* what, uint32_t& to,
                     uint32_t& count) {
        if (slots_.count(offset) == 0)
            return link(offset, host, 0, 0, what, to);
        count = extent(be32(at(offset))) / size;
        if (count == 0) {
            fail(std::string(what) + " at " + hex(offset) + " points at less than one element");
            return false;
        }
        return link(offset, host, size_t{count} * size, size_t{count} * host_size, what, to);
    }

    // A scalar of size bytes the host holds, against the console's at offset.
    bool scalar(const void* host, uint32_t offset, uint32_t size) {
        uint32_t h = 0, c = 0;
        switch (size) {
        case 1:
            h = *static_cast<const uint8_t*>(host);
            c = *at(offset);
            break;
        case 2: {
            uint16_t v;
            std::memcpy(&v, host, 2);
            h = v;
            c = be16(at(offset));
            break;
        }
        default:
            std::memcpy(&h, host, 4);
            c = be32(at(offset));
            break;
        }
        mark(offset, size);
        return h == c;
    }

    void word(s32 host, uint32_t offset, const char* what) {
        if (!scalar(&host, offset, 4))
            fail(std::string(what) + " at " + hex(offset) + " is " + hex(static_cast<uint32_t>(host)) +
                 ", not the console's " + hex(be32(at(offset))));
    }

    // A record of size bytes by its layout, the bytes no field covers as they are.
    void record(const void* host, uint32_t offset, const Layout& layout, uint32_t size, const char* what) {
        const auto* h = static_cast<const uint8_t*>(host);
        std::vector<bool> covered(size, false);
        for (const Field& f : layout) {
            for (uint32_t i = 0; i < f.count; ++i) {
                const uint32_t o = f.offset + i * f.size;
                if (!scalar(h + o, offset + o, f.size)) {
                    fail(std::string(what) + " at " + hex(offset) + ": its field at " + hex(o) +
                         " differs from the console's");
                    return;
                }
                std::fill(covered.begin() + o, covered.begin() + o + f.size, true);
                ++totals.fields;
            }
        }
        for (uint32_t o = 0; o < size; ++o) {
            if (!covered[o] && !scalar(h + o, offset + o, 1)) {
                fail(std::string(what) + " at " + hex(offset) + ": its byte at " + hex(o) +
                     ", which no field holds, differs from the console's");
                return;
            }
        }
        ++totals.records;
    }

    void records(const void* host, uint32_t offset, uint32_t count, const Layout& layout, uint32_t size,
                 const char* what) {
        for (uint32_t i = 0; i < count; ++i)
            record(static_cast<const uint8_t*>(host) + size_t{i} * size, offset + i * size, layout, size, what);
    }

    void bytes(const void* host, uint32_t offset, uint32_t size, const char* what) {
        mark(offset, size);
        totals.bytes += size;
        if (std::memcmp(host, at(offset), size) != 0)
            fail(std::string(what) + " at " + hex(offset) + " differs from the console's bytes");
    }

    // Every byte of the console's data from the lowest object a pointer or the root reaches is read, or is zero,
    // which the leading bytes before it no reader reaches.
    void all_read() {
        const uint32_t lowest = *starts_.begin();
        size_t unread = 0;
        for (uint32_t i = lowest; i < size_; ++i) {
            if (read_[i])
                continue;
            if (*at(i) != 0) {
                fail("the console's byte at " + hex(i) + " is not zero and no type reads it");
                return;
            }
            ++unread;
        }
        totals.unread += unread;
    }

  private:
    preburst_import::Relocatable console_;
    const uint8_t* bytes_ = nullptr;
    uint32_t size_ = 0;
    std::vector<bool> read_;
    const uint8_t* block_ = nullptr;
    uint32_t host_size_ = 0;
    const void* host_root_ = nullptr;
    std::set<uint32_t> slots_, starts_;
    std::map<uint32_t, const void*> addresses_;
};

// A {count, records} list and the records its count gives, of size bytes by their layout.
template <class List>
void list(Tree& tree, uint32_t offset, const List& host, const Layout& layout, uint32_t size, const char* what) {
    tree.word(host.count, offset, "a list's count");
    uint32_t to = 0;
    const auto count = static_cast<uint32_t>(std::max<s32>(host.count, 0));
    if (tree.link(offset + 4, host.records, size_t{count} * size, size_t{count} * size, what, to))
        tree.records(host.records, to, count, layout, size, what);
}

// An array the file gives no count for, of records of size bytes by their layout.
void extent_records(Tree& tree, uint32_t offset, const void* host, const Layout& layout, uint32_t size,
                    const char* what, uint32_t* to_out = nullptr, uint32_t* count_out = nullptr) {
    uint32_t to = 0, count = 0;
    if (tree.extent_link(offset, host, size, size, what, to, count))
        tree.records(host, to, count, layout, size, what);
    if (to_out != nullptr)
        *to_out = to;
    if (count_out != nullptr)
        *count_out = count;
}

void extent_bytes(Tree& tree, uint32_t offset, const void* host, const char* what, uint32_t* to_out = nullptr,
                  uint32_t* count_out = nullptr) {
    uint32_t to = 0, count = 0;
    if (tree.extent_link(offset, host, 1, 1, what, to, count))
        tree.bytes(host, to, count, what);
    if (to_out != nullptr)
        *to_out = to;
    if (count_out != nullptr)
        *count_out = count;
}

// An array of pointers the file gives no count for, each to bytes it gives none for.
template <class T>
void extent_tables(Tree& tree, uint32_t offset, T* const* host, const char* what) {
    uint32_t to = 0, count = 0;
    if (!tree.extent_link(offset, host, 4, sizeof(T*), what, to, count))
        return;
    for (uint32_t i = 0; i < count; ++i)
        extent_bytes(tree, to + 4 * i, host[i], what);
}

// ---- ItemPMT.prs ----

struct PmtOffsets {
    uint32_t weapons = 0, armors = 0, units = 0, tools = 0, mags = 0, motion_types = 0, colors = 0, ranges = 0,
             weapon_prices = 0, prices = 0, feed_tables = 0, stars = 0;
    uint32_t weapon_lists = 0, armor_lists = 0, tool_lists = 0, star_count = 0, range_count = 0, color_count = 0,
             motion_type_count = 0, weapon_price_count = 0, price_count = 0;
};

void compare_item_pmt(Tree& tree, const ItemPmt& pmt, PmtOffsets& o) {
    const uint32_t r = tree.root();
    if (tree.extent_link(r + 0x00, pmt.weapons, 8, sizeof(ItemPmtWeaponList), "the weapons' lists", o.weapons,
                         o.weapon_lists))
        for (uint32_t i = 0; i < o.weapon_lists; ++i)
            list(tree, o.weapons + 8 * i, pmt.weapons[i], weapon_layout, 0x28, "a weapon list's records");
    if (tree.extent_link(r + 0x04, pmt.armors, 8, sizeof(ItemPmtArmorList), "the armors' lists", o.armors,
                         o.armor_lists))
        for (uint32_t i = 0; i < o.armor_lists; ++i)
            list(tree, o.armors + 8 * i, pmt.armors[i], armor_layout, 0x1C, "an armor list's records");
    if (tree.link(r + 0x08, pmt.units, 8, sizeof(ItemPmtUnitList), "the units' list", o.units))
        list(tree, o.units, *pmt.units, unit_layout, 0x10, "the units' records");
    if (tree.extent_link(r + 0x0C, pmt.tools, 8, sizeof(ItemPmtToolList), "the tools' lists", o.tools, o.tool_lists))
        for (uint32_t i = 0; i < o.tool_lists; ++i)
            list(tree, o.tools + 8 * i, pmt.tools[i], tool_layout, 0x14, "a tool list's records");
    if (tree.link(r + 0x10, pmt.mags, 8, sizeof(ItemPmtMagList), "the mags' list", o.mags))
        list(tree, o.mags, *pmt.mags, mag_layout, 0x18, "the mags' records");
    extent_bytes(tree, r + 0x14, pmt.weapon_motion_types, "the weapon motion types", &o.motion_types,
                 &o.motion_type_count);
    extent_records(tree, r + 0x18, pmt.photon_colors, color_layout, 0x24, "the photon colors", &o.colors,
                   &o.color_count);
    extent_records(tree, r + 0x1C, pmt.weapon_ranges, range_layout, 0x14, "the weapon ranges", &o.ranges,
                   &o.range_count);
    extent_records(tree, r + 0x20, pmt.weapon_price_coefficients, f32_layout, 4, "the weapon price coefficients",
                   &o.weapon_prices, &o.weapon_price_count);
    extent_records(tree, r + 0x24, pmt.price_coefficients, f32_layout, 4, "the price coefficients", &o.prices,
                   &o.price_count);
    extent_tables(tree, r + 0x28, pmt.mag_feed_tables, "the mag feed tables");
    extent_bytes(tree, r + 0x2C, pmt.star_counts, "the star counts", &o.stars, &o.star_count);
    extent_records(tree, r + 0x30, pmt.weapon_specials, special_layout, 4, "the weapon specials");
    extent_records(tree, r + 0x34, pmt.weapon_sounds, sound_set_layout, 0x20, "the weapon sounds");
    extent_records(tree, r + 0x38, pmt.stat_boosts, stat_boost_layout, 6, "the stat boosts");
    extent_records(tree, r + 0x3C, pmt.shield_sounds, cue_layout, 8, "the shield sounds");
    extent_bytes(tree, r + 0x40, pmt.technique_limits, "the technique limits");
    uint32_t to = 0;
    if (tree.link(r + 0x44, pmt.combinations, 8, sizeof(ItemCombinationList), "the combinations' list", to)) {
        const ItemCombinationList& l = *pmt.combinations;
        tree.word(l.count, to, "a list's count");
        uint32_t at = 0;
        const auto count = static_cast<uint32_t>(std::max<s32>(l.count, 0));
        if (tree.link(to + 4, l.recipes, 0x10u * count, 0x10u * count, "the combinations", at))
            tree.records(l.recipes, at, count, combination_layout, 0x10, "a combination");
    }
    if (tree.link(r + 0x48, pmt.sound_remaps, 8, sizeof(ItemSoundRemapList), "the sound remaps' list", to)) {
        const ItemSoundRemapList& l = *pmt.sound_remaps;
        tree.word(l.count, to, "a list's count");
        uint32_t at = 0;
        const auto count = static_cast<uint32_t>(std::max<s32>(l.count, 0));
        if (tree.link(to + 4, l.entries, 0xCu * count, sizeof(ItemSoundRemap) * count, "the sound remaps", at)) {
            for (uint32_t i = 0; i < count; ++i) {
                const ItemSoundRemap& e = l.entries[i];
                tree.word(e.key, at + 0xC * i, "a sound remap's key");
                extent_records(tree, at + 0xC * i + 4, e.by_target_type, s32_layout, 4, "a remap by target type");
                extent_records(tree, at + 0xC * i + 8, e.by_class, s32_layout, 4, "a remap by class");
                ++totals.records;
            }
        }
    }
    extent_records(tree, r + 0x4C, pmt.technique_boosts, boost_layout, 8, "the technique boosts");
    if (tree.link(r + 0x50, pmt.random_items, 8, sizeof(ItemChoiceListTable), "the random items' table", to)) {
        const ItemChoiceListTable& t = *pmt.random_items;
        tree.word(t.count, to, "a table's count");
        uint32_t at = 0;
        const auto count = static_cast<uint32_t>(std::max<s32>(t.count, 0));
        if (tree.link(to + 4, t.lists, 8u * count, sizeof(ItemChoiceList) * count, "the random items' lists", at)) {
            for (uint32_t i = 0; i < count; ++i) {
                const ItemChoiceList& l = t.lists[i];
                tree.word(l.count, at + 8 * i, "a list's count");
                uint32_t c = 0;
                const auto n = static_cast<uint32_t>(std::max<s32>(l.count, 0));
                if (tree.link(at + 8 * i + 4, l.choices, 4u * n, 4u * n, "a random item's choices", c))
                    tree.records(l.choices, c, n, choice_layout, 4, "a choice");
            }
        }
    }
    if (tree.link(r + 0x54, pmt.unsealable_items, 8, sizeof(ItemPmtCodeList), "the unsealable items' list", to)) {
        const ItemPmtCodeList& l = *pmt.unsealable_items;
        tree.word(l.count, to, "a list's count");
        uint32_t at = 0;
        const auto count = static_cast<uint32_t>(std::max<s32>(l.count, 0));
        if (tree.link(to + 4, l.codes, 4u * count, 4u * count, "the unsealable items", at))
            tree.records(l.codes, at, count, code_layout, 4, "an item code");
    }
    if (tree.link(r + 0x58, pmt.weapon_range_rules, 8, sizeof(WeaponRangeRuleList), "the range rules' list", to)) {
        const WeaponRangeRuleList& l = *pmt.weapon_range_rules;
        tree.word(l.count, to, "a list's count");
        uint32_t at = 0;
        const auto count = static_cast<uint32_t>(std::max<s32>(l.count, 0));
        if (tree.link(to + 4, l.rules, 4u * count, 4u * count, "the range rules", at))
            tree.records(l.rules, at, count, rule_layout, 4, "a range rule");
    }
}

// The record a reader returns, which must hold size bytes of the host's data and the console's record at offset.
void returned(Tree& tree, const void* host, uint32_t offset, const Layout& layout, uint32_t size, const char* what) {
    ++totals.readers;
    if (!tree.in_host(host, size)) {
        fail(std::string(what) + " returns a record outside the host's data");
        return;
    }
    tree.record(host, offset, layout, size, what);
}

// The record a reader returns past a list's count. On the console it is the bytes after the list's last record,
// which are the next list's records, of another type; the host's types lay those out apart, so the reader must
// return the host's address of the same console object, which the comparison of that object checked.
void past_count(Tree& tree, const void* host, uint32_t offset, const char* what) {
    ++totals.readers;
    ++totals.past_count;
    const void* object = tree.host_of(offset);
    if (object == nullptr)
        fail(std::string(what) + " past the count reads console " + hex(offset) + ", which no pointer reaches");
    else if (host != object)
        fail(std::string(what) + " past the count does not return the host's address of console " + hex(offset));
}

// The game's readers of ItemPMT (item_pmt.cpp:335-491), on the host's table, against the console's records each
// reads: by index within each list's count, and one past it, where the readers that step past a list's last record
// read the console object after it, which on the host is that object's own host address.
void run_pmt_readers(Tree& tree, const ItemPmt& pmt, const PmtOffsets& o) {
    if (pmt.weapons == nullptr || pmt.armors == nullptr || pmt.units == nullptr || pmt.tools == nullptr ||
        pmt.mags == nullptr || pmt.weapon_ranges == nullptr || pmt.weapon_range_rules == nullptr) {
        fail("a list the readers read is not there");
        return;
    }
    // get_item_pmt_record: the weapons' 170 lists by group, and the fallback list's first record past a count.
    if (o.weapon_lists < 171) {
        fail("the weapons' lists are " + std::to_string(o.weapon_lists) + ", not 170 and the fallback");
    } else {
        const uint32_t fallback = be32(tree.at(o.weapons + 8 * 170 + 4));
        for (int type = 1; type < 170; ++type) {
            const s32 count = pmt.weapons[type].count;
            const uint32_t records = be32(tree.at(o.weapons + 8 * type + 4));
            for (int id = 0; id <= count; ++id) {
                const uint32_t at = id < count ? records + 0x28 * id : fallback;
                returned(tree, get_item_pmt_record(type, id), at, weapon_layout, 0x28, "get_item_pmt_record");
            }
        }
        returned(tree, get_item_pmt_record(170, 0), fallback, weapon_layout, 0x28, "get_item_pmt_record");
    }
    // get_armor_pmt_record: armors and shields, and the record after each list's last.
    for (int type = 1; type < 3 && static_cast<uint32_t>(type) <= o.armor_lists; ++type) {
        const s32 count = pmt.armors[type - 1].count;
        const uint32_t records = be32(tree.at(o.armors + 8 * (type - 1) + 4));
        for (int id = 0; id < count; ++id)
            returned(tree, get_armor_pmt_record(type, id), records + 0x1C * id, armor_layout, 0x1C,
                     "get_armor_pmt_record");
        past_count(tree, get_armor_pmt_record(type, count), records + 0x1C * count, "get_armor_pmt_record");
    }
    // get_pmt_record_by_type_id: the tools' 24 lists, and the fallback list's first record.
    if (o.tool_lists < 25) {
        fail("the tools' lists are " + std::to_string(o.tool_lists) + ", not 24 and the fallback");
    } else {
        const uint32_t fallback = be32(tree.at(o.tools + 8 * 24 + 4));
        for (int type = 0; type < 24; ++type) {
            const s32 count = pmt.tools[type].count;
            const uint32_t records = be32(tree.at(o.tools + 8 * type + 4));
            for (int id = 0; id <= count; ++id) {
                const uint32_t at = id < count ? records + 0x14 * id : fallback;
                returned(tree, get_pmt_record_by_type_id(type, id), at, tool_layout, 0x14, "get_pmt_record_by_type_id");
            }
        }
    }
    // get_pmt_record_by_index and get_pmt_record: the units' and the mags' records, and the one after the last.
    {
        const s32 count = pmt.units->count;
        const uint32_t records = be32(tree.at(o.units + 4));
        for (int i = 0; i < count; ++i)
            returned(tree, get_pmt_record_by_index(i), records + 0x10 * i, unit_layout, 0x10,
                     "get_pmt_record_by_index");
        past_count(tree, get_pmt_record_by_index(count), records + 0x10 * count, "get_pmt_record_by_index");
    }
    {
        const s32 count = pmt.mags->count;
        const uint32_t records = be32(tree.at(o.mags + 4));
        for (int i = 0; i < count; ++i)
            returned(tree, get_pmt_record(i), records + 0x18 * i, mag_layout, 0x18, "get_pmt_record");
        past_count(tree, get_pmt_record(count), records + 0x18 * count, "get_pmt_record");
    }
    // get_item_star_count: ids 0x94 to 0x2F6.
    if (o.star_count < 0x2F7 - 0x94)
        fail("the star counts hold " + std::to_string(o.star_count) + " bytes, fewer than the reader's 0x263");
    else
        for (s32 id = 0x94; id < 0x2F7; ++id, ++totals.readers)
            if (get_item_star_count(id) != *tree.at(o.stars + (id - 0x94)))
                fail("get_item_star_count(" + hex(id) + ") is not the console's");
    // get_mag_feed_result: the 8 tables of 11 results of 8 bytes.
    if (pmt.mag_feed_tables != nullptr) {
        const uint32_t tables = be32(tree.at(tree.root() + 0x28));
        for (s32 table = 0; table < 8; ++table) {
            const uint32_t at = be32(tree.at(tables + 4 * table));
            if (tree.extent(at) < 11 * 8) {
                fail("mag feed table " + std::to_string(table) + " holds fewer than 11 results of 8 bytes");
                continue;
            }
            for (s32 food = 0; food < 11; ++food, ++totals.readers) {
                const auto* p = reinterpret_cast<const uint8_t*>(get_mag_feed_result(table, food));
                if (!tree.in_host(p, 8) || std::memcmp(p, tree.at(at + 8 * food), 8) != 0)
                    fail("get_mag_feed_result(" + std::to_string(table) + ", " + std::to_string(food) +
                         ") is not the console's");
            }
        }
    }
    // get_item_price_coefficient and get_weapon_class_motion_type: by group, and the four of the rest. The console
    // holds 165 weapon price coefficients for the 170 groups; the reader's last groups read the four price
    // coefficients after them, floats as well, which the host lays out after them too, and the last group the word
    // after those.
    if (o.prices != o.weapon_prices + 4 * o.weapon_price_count || o.motion_type_count < 0xAA || o.price_count < 4) {
        fail("the price coefficients do not follow the weapons', or the motion types are fewer than 170, or the "
             "rest's price coefficients fewer than 4");
    } else {
        for (uint32_t group = 0; group < 0xAA; ++group, totals.readers += 2) {
            const f32 price = get_item_price_coefficient(0, static_cast<u8>(group));
            const uint32_t at = o.weapon_prices + 4 * group;
            if (at >= o.prices + 4 * o.price_count) {
                // Past the price coefficients too: the console reads the next object's first word, the first mag
                // feed table's bytes, as a float, and the host its own copy of those bytes.
                ++totals.past_count;
                const void* object = tree.host_of(at);
                if (object == nullptr || std::memcmp(object, &price, 4) != 0)
                    fail("get_item_price_coefficient(0, " + std::to_string(group) +
                         ") does not read the host's copy of console " + hex(at));
            } else if (!tree.scalar(&price, at, 4)) {
                fail("get_item_price_coefficient(0, " + std::to_string(group) + ") is not the console's");
            }
            if (get_weapon_class_motion_type(static_cast<u8>(group)) != *tree.at(o.motion_types + group))
                fail("get_weapon_class_motion_type(" + std::to_string(group) + ") is not the console's");
        }
        for (u8 sub = 1; sub < 4; ++sub, ++totals.readers) {
            const f32 price = get_item_price_coefficient(1, sub);
            if (!tree.scalar(&price, o.prices + 4 * (sub - 1), 4))
                fail("get_item_price_coefficient(1, " + std::to_string(sub) + ") is not the console's");
        }
        const f32 price = get_item_price_coefficient(2, 0);
        ++totals.readers;
        if (!tree.scalar(&price, o.prices + 12, 4))
            fail("get_item_price_coefficient(2, 0) is not the console's");
    }
    // get_photon_color_record: 32 records. The console holds 20; the reader's last read the weapon ranges after them,
    // words as the colors are, which the host lays out after them too.
    if (o.ranges != o.colors + 0x24 * o.color_count || o.color_count * 0x24 + o.range_count * 0x14 < 32 * 0x24)
        fail("the photon colors are " + std::to_string(o.color_count) +
             ", and the weapon ranges after them do not hold the reader's 32");
    else
        for (int i = 0; i < 32; ++i)
            returned(tree, get_photon_color_record(i), o.colors + 0x24 * i, color_layout, 0x24,
                     "get_photon_color_record");
    // get_weapon_range_record: the groups' 0xAA records, then the specials each rule names.
    const WeaponRangeRuleList& rules = *pmt.weapon_range_rules;
    uint32_t most = 0;
    for (s32 i = 0; i < rules.count; ++i)
        most = std::max<uint32_t>(most, rules.rules[i].record);
    if (o.range_count < 0xAA + most + 1)
        fail("the weapon ranges are " + std::to_string(o.range_count) + ", fewer than the 170 groups' and the " +
             std::to_string(most + 1) + " specials the rules name");
    else
        for (uint32_t i = 0; i <= most; ++i)
            returned(tree, reinterpret_cast<const WeaponRangeRecord*>(pmt.weapon_ranges) + 0xAA + i,
                     o.ranges + 0x14 * (0xAA + i), range_layout, 0x14, "a range rule's special");
    std::printf("preburst_item_files: ItemPMT.prs: %u weapon lists, %u armor lists, %u tool lists, %u star counts, "
                "%u weapon ranges (170 groups' and %u specials the rules name)\n",
                o.weapon_lists, o.armor_lists, o.tool_lists, o.star_count, o.range_count, most + 1);
}

// ---- ItemMagEdit.prs ----

void compare_mag_edit(Tree& tree, const MagEditData& edit) {
    const uint32_t r = tree.root();
    extent_tables(tree, r + 0x00, edit.motion_tables, "the motion tables");
    extent_bytes(tree, r + 0x04, edit.oscillation_ids, "the oscillation ids");
    extent_records(tree, r + 0x08, edit.oscillations, oscillation_layout, 8, "the oscillations");
    extent_bytes(tree, r + 0x0C, edit.material_nodes, "the material nodes");
    extent_records(tree, r + 0x10, edit.colors, argb_layout, 0x10, "the colors");
    extent_bytes(tree, r + 0x14, edit.evolution_stages, "the evolution stages");
}

// ---- The drop tables ----

void compare_drop(Tree& tree, const ItemDropTable& t) {
    const uint32_t r = tree.root();
    extent_bytes(tree, r + 0x00, t.weapon_kind_weights, "weapon_kind_weights");
    extent_bytes(tree, r + 0x04, t.weapon_tier_bases, "weapon_tier_bases");
    extent_bytes(tree, r + 0x08, t.weapon_tier_lengths, "weapon_tier_lengths");
    extent_bytes(tree, r + 0x0C, t.grind_weights, "grind_weights");
    extent_bytes(tree, r + 0x10, t.armor_level_weights, "armor_level_weights");
    extent_bytes(tree, r + 0x14, t.slot_count_weights, "slot_count_weights");
    extent_records(tree, r + 0x18, t.enemy_meseta, meseta_layout, 4, "enemy_meseta");
    extent_bytes(tree, r + 0x1C, t.enemy_drop_chance, "enemy_drop_chance");
    extent_bytes(tree, r + 0x20, t.enemy_drop_kind, "enemy_drop_kind");
    extent_records(tree, r + 0x24, t.box_meseta, meseta_layout, 4, "box_meseta");
    extent_records(tree, r + 0x28, t.attribute_value_weights, u16_layout, 2, "attribute_value_weights");
    extent_bytes(tree, r + 0x2C, t.attribute_rows, "attribute_rows");
    extent_bytes(tree, r + 0x30, t.attribute_kind_weights, "attribute_kind_weights");
    extent_bytes(tree, r + 0x34, t.special_stars, "special_stars");
    extent_bytes(tree, r + 0x38, t.special_chance, "special_chance");
    extent_records(tree, r + 0x3C, t.tool_weights, u16_layout, 2, "tool_weights");
    extent_bytes(tree, r + 0x40, t.technique_weights, "technique_weights");
    extent_records(tree, r + 0x44, t.technique_levels, level_layout, 2, "technique_levels");
    if (!tree.scalar(&t.armor_level_bias, r + 0x48, 1))
        fail("armor_level_bias is not the console's");
    tree.mark(r + 0x49, 3);
    if (std::memcmp(tree.at(r + 0x49), "\0\0\0", 3) != 0)
        fail("the console's bytes after armor_level_bias are not zero");
    extent_bytes(tree, r + 0x4C, t.unit_max_stars, "unit_max_stars");
    extent_bytes(tree, r + 0x50, t.box_kind_weights, "box_kind_weights");
}

void compare_rare_drop(Tree& tree, const ItemDropRareTable& t) {
    const uint32_t r = tree.root();
    extent_records(tree, r + 0x00, t.enemy_items, rare_layout, 4, "enemy_items");
    tree.word(t.box_count, r + 0x04, "box_count");
    const auto count = static_cast<uint32_t>(std::max<s32>(t.box_count, 0));
    uint32_t to = 0;
    if (tree.link(r + 0x08, t.box_areas, count, count, "box_areas", to))
        tree.bytes(t.box_areas, to, count, "box_areas");
    if (tree.link(r + 0x0C, t.box_items, 4u * count, 4u * count, "box_items", to))
        tree.records(t.box_items, to, count, rare_layout, 4, "a box item");
}

// A host file in the block the game reads it into, its bytes before relocation and its relocated root.
struct Loaded {
    std::vector<uint64_t> block;
    preburst_import::Bytes plain;
    const void* root = nullptr;
};

bool relocate(Loaded& loaded) {
    TLoadInfo file;
    file.data = reinterpret_cast<u8*>(loaded.block.data());
    file.size = static_cast<s32>(loaded.plain.size());
    loaded.root = apply_rel_relocations(&file);
    preburst_import::Relocatable host;
    std::string why;
    if (!preburst_import::read_inline(loaded.plain.data(), loaded.plain.size(), Order::host, host, why)) {
        fail("the host's file cannot be read back: " + why);
        return false;
    }
    if (loaded.root != reinterpret_cast<const uint8_t*>(loaded.block.data()) + host.trailer.root_offset) {
        fail("apply_rel_relocations's root is not the host trailer's");
        return false;
    }
    return true;
}

// A PRS-compressed file as RelocatedFile reads it (TItemLoad.cpp:287-304): decoded by prs_decompress_alloc into
// size bytes, then relocated.
bool load_prs(const preburst_import::Bytes& host, size_t size, Loaded& loaded) {
    std::string why;
    preburst_import::Bytes plain;
    if (!preburst_import::prs_decode(host.data(), host.size(), plain, why)) {
        fail("the host's file cannot be decoded: " + why);
        return false;
    }
    std::printf("preburst_item_files: %s: %zu bytes compressed, %zu decoded, of RelocatedFile's %zu\n", where.c_str(),
                host.size(), plain.size(), size);
    if (plain.size() > size) {
        fail("the host's file decodes past RelocatedFile's block");
        return false;
    }
    loaded.block.assign(size / 8, 0);
    const s32 decoded = prs_decompress_alloc(host.data(), loaded.block.data(), static_cast<s32>(size));
    if (decoded != static_cast<s32>(plain.size()) ||
        std::memcmp(loaded.block.data(), plain.data(), plain.size()) != 0) {
        fail("prs_decompress_alloc does not decode the host's file to the importer's bytes");
        return false;
    }
    loaded.plain = std::move(plain);
    return relocate(loaded);
}

// A file as load_relocatable_file reads it into a buffer of size bytes (MallocLoadFilePrc.cpp:1123-1133).
bool load_plain(const preburst_import::Bytes& host, size_t size, Loaded& loaded) {
    if (host.size() > size) {
        fail("the host's file takes " + std::to_string(host.size()) + " bytes of its buffer's " + std::to_string(size));
        return false;
    }
    loaded.block.assign(size / 8, 0);
    std::memcpy(loaded.block.data(), host.data(), host.size());
    loaded.plain = host;
    return relocate(loaded);
}

std::string folded(const std::string& name) {
    std::string out(name);
    for (char& c : out)
        c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    return out;
}

// ---- Pioneer 2's counters (preburst_counter_files) ----

const Layout stock_entry_layout = {FIELD(ShopStockEntry, id), FIELD(ShopStockEntry, count)};
const Layout pool_entry_layout = {FIELD(ShopPoolEntry, id), FIELD(ShopPoolEntry, weight)};
const Layout roll_range_layout = {FIELD(ShopRollRange, min), FIELD(ShopRollRange, max)};
const Layout armor_kind_layout = {FIELD(ArmorRandomKind, kind), FIELD(ArmorRandomKind, weight)};
const Layout tool_pool_layout = {FIELD(ShopToolPoolEntry, id), FIELD(ShopToolPoolEntry, weight)};
const Layout technique_level_layout = {FIELD(ShopTechniqueLevelEntry, kind), FIELD(ShopTechniqueLevelEntry, base),
                                       FIELD(ShopTechniqueLevelEntry, range)};
const Layout roll_entry_layout = {FIELD(AppraisalRollEntry, adjustment), FIELD(AppraisalRollEntry, weight),
                                  FIELD(AppraisalRollEntry, favored_weight)};
const Layout score_layout = {FIELD(AppraisalScoreEntry, roll), FIELD(AppraisalScoreEntry, score)};

// The u8 count that follows a pointer in the counters' tables, at the console's offset.
void count_byte(Tree& tree, u8 host, uint32_t offset, const char* what) {
    if (!tree.scalar(&host, offset, 1))
        fail(std::string(what) + " at " + hex(offset) + " is " + std::to_string(host) + ", not the console's " +
             std::to_string(*tree.at(offset)));
}

// An array the file gives no count for of records that hold pointers, console_size bytes each on the console and
// sizeof(T) on the host: each record is read by each with its console offset.
template <class T, class F>
void extent_structs(Tree& tree, uint32_t offset, const T* host, uint32_t console_size, const char* what, F each) {
    uint32_t to = 0, count = 0;
    if (!tree.extent_link(offset, host, console_size, sizeof(T), what, to, count))
        return;
    for (uint32_t i = 0; i < count; ++i)
        each(to + i * console_size, host[i]);
}

// One record that holds pointers, console_size bytes on the console: read by each with its console offset.
template <class T, class F>
void one_struct(Tree& tree, uint32_t offset, const T* host, uint32_t console_size, const char* what, F each) {
    uint32_t to = 0;
    if (tree.link(offset, host, console_size, sizeof(T), what, to))
        each(to, *host);
}

// WeaponRandom*.rel by ShopWeaponRandomTables (ShopWeaponStock.h): every array runs to the next object, the tiers'
// rows of entries too.
void compare_weapon_random(Tree& tree, const ShopWeaponRandomTables& t) {
    const uint32_t r = tree.root();
    extent_structs(tree, r + 0x00, t.stock_tiers, 8, "stock_tiers", [&](uint32_t o, const ShopStockTier& tier) {
        extent_records(tree, o, tier.ents, stock_entry_layout, 2, "a stock tier's entries");
        count_byte(tree, tier.count, o + 4, "a stock tier's count");
    });
    extent_records(tree, r + 0x04, t.first_bonus_ents, pool_entry_layout, 8, "first_bonus_ents");
    extent_records(tree, r + 0x08, t.second_bonus_ents, pool_entry_layout, 8, "second_bonus_ents");
    extent_records(tree, r + 0x0C, t.first_bonus_ranges, roll_range_layout, 8, "first_bonus_ranges");
    extent_records(tree, r + 0x10, t.second_bonus_ranges, roll_range_layout, 8, "second_bonus_ranges");
    extent_records(tree, r + 0x14, t.special_ents, pool_entry_layout, 8, "special_ents");
    extent_records(tree, r + 0x18, t.grind_ranges, roll_range_layout, 8, "grind_ranges");
    extent_records(tree, r + 0x1C, t.favored_grind_ranges, roll_range_layout, 8, "favored_grind_ranges");
}

// ArmorRandom.rel by ArmorRandomTables (ShopArmorStock.h): its three pools, frames, shields and units.
void compare_armor_random(Tree& tree, const ArmorRandomTables& t) {
    uint32_t to = 0;
    if (!tree.link(tree.root(), t.pools, 3 * 8, 3 * sizeof(ArmorRandomPool), "pools", to))
        return;
    for (uint32_t i = 0; i < 3; ++i) {
        extent_records(tree, to + 8 * i, t.pools[i].kinds, armor_kind_layout, 2, "a pool's kinds");
        count_byte(tree, t.pools[i].count, to + 8 * i + 4, "a pool's count");
    }
}

// ToolRandom.rel by ShopToolRandomTables (ShopToolStock.h).
void compare_tool_random(Tree& tree, const ShopToolRandomTables& t) {
    const uint32_t r = tree.root();
    one_struct(tree, r + 0x00, t.common, 8, "common", [&](uint32_t o, const ShopToolCommonTable& common) {
        extent_bytes(tree, o, common.ids, "the common tools' ids");
        count_byte(tree, common.count, o + 4, "the common tools' count");
    });
    one_struct(tree, r + 0x04, t.pools, 0x10, "pools", [&](uint32_t o, const ShopToolPoolTable& pools) {
        extent_records(tree, o, pools.rare_ents, tool_pool_layout, 2, "rare_ents");
        count_byte(tree, pools.rare_count, o + 4, "rare_count");
        extent_records(tree, o + 8, pools.technique_ents, tool_pool_layout, 2, "technique_ents");
        count_byte(tree, pools.technique_count, o + 0xC, "technique_count");
    });
    one_struct(tree, r + 0x08, t.technique_levels, 8, "technique_levels",
               [&](uint32_t o, const ShopTechniqueLevelTable& levels) {
                   extent_records(tree, o, levels.ents, technique_level_layout, 3, "the techniques' levels");
                   count_byte(tree, levels.count, o + 4, "the techniques' levels' count");
               });
}

// A score list of JudgeItem.rel, which ends at the entry whose roll is -1 (JudgeItem.cpp:19-39); its console offset in
// to.
void compare_scores(Tree& tree, uint32_t offset, const AppraisalScoreEntry* host, const char* what, uint32_t& to) {
    uint32_t count = 0;
    while (host != nullptr && tree.in_host(host + count, sizeof *host) && host[count].roll != -1)
        ++count;
    ++count;
    if (tree.link(offset, host, 2 * count, 2 * count, what, to))
        tree.records(host, to, count, score_layout, 2, what);
}

// The score a list gives a roll on the console, as lookup_appraisal_score reads it.
u8 console_score(const Tree& tree, uint32_t offset, s8 roll) {
    for (; static_cast<s8>(*tree.at(offset)) != -1; offset += 2)
        if (static_cast<s8>(*tree.at(offset)) == roll)
            return *tree.at(offset + 1);
    return 0;
}

// JudgeItem.rel by JudgeItemFile (importer/walk_roots.h), ItemAppraisalRules and the list after it no code reads.
// Each roll table holds count entries for each of the ten section IDs, which the tekker reads at
// entries[count * shop_section_id] (JudgeItem.cpp:48-49,93-95,131-133). Then lookup_appraisal_score and
// lookup_appraisal_grind_score read the host's rules for every roll and must give the console's score.
void compare_judge_item(Tree& tree, const JudgeItemFile& f) {
    const uint32_t r = tree.root();
    AppraisalRollTable* const tables[] = {f.special_rolls, f.grind_rolls, f.percentage_rolls};
    for (uint32_t i = 0; i < 3; ++i) {
        one_struct(tree, r + 4 * i, tables[i], 8, "a roll table", [&](uint32_t o, const AppraisalRollTable& table) {
            uint32_t entries = 0;
            extent_records(tree, o, table.entries, roll_entry_layout, 3, "a roll table's entries", nullptr, &entries);
            tree.word(table.count, o + 4, "a roll table's count");
            if (table.count <= 0 || entries < static_cast<uint32_t>(table.count) * 10)
                fail("the roll table at " + hex(o) + " holds " + std::to_string(entries) + " entries, not " +
                     std::to_string(table.count) + " for each of the ten section IDs");
        });
    }
    uint32_t scores = 0, grind_scores = 0, unread = 0;
    compare_scores(tree, r + 0x0C, f.special_and_percentage_scores, "special_and_percentage_scores", scores);
    compare_scores(tree, r + 0x10, f.grind_scores, "grind_scores", grind_scores);
    compare_scores(tree, r + 0x14, f.unread_scores, "the scores no code reads", unread);
    if (failures != 0)
        return;
    ItemAppraisalRules* const game_rules = item_appraisal_rules;
    item_appraisal_rules = reinterpret_cast<ItemAppraisalRules*>(const_cast<JudgeItemFile*>(&f));
    for (int roll = -128; roll < 128; ++roll) {
        const auto s = static_cast<s8>(roll);
        if (lookup_appraisal_score(s) != console_score(tree, scores, s) ||
            lookup_appraisal_grind_score(s) != console_score(tree, grind_scores, s))
            fail("the host's rules score the roll " + std::to_string(roll) + " not as the console's");
        totals.readers += 2;
    }
    item_appraisal_rules = game_rules;
}

// A string the file points at, its bytes to its NUL the console's.
void compare_string(Tree& tree, uint32_t offset, const char* host, const char* what) {
    size_t length = 0;
    while (host != nullptr && tree.in_host(host + length, 1) && host[length] != 0)
        ++length;
    uint32_t to = 0;
    if (tree.link(offset, host, length + 1, length + 1, what, to))
        tree.bytes(host, to, static_cast<uint32_t>(length + 1), what);
}

// A TextShop*.rel by TextShopFile (importer/walk_roots.h): its groups, each a table of strings, both as many as run to
// the next object. Then the counters' readers (CounterTextLookup.cpp:21-49) read the host's groups and must give the
// host's strings that the console's pointed at.
void compare_text_shop(Tree& tree, const TextShopFile& f, size_t& strings) {
    uint32_t to = 0, groups = 0;
    if (!tree.extent_link(tree.root(), f.groups, 4, sizeof(char**), "the groups", to, groups))
        return;
    std::vector<uint32_t> counts(groups, 0);
    for (uint32_t g = 0; g < groups; ++g) {
        uint32_t group = 0;
        if (!tree.extent_link(to + 4 * g, f.groups[g], 4, sizeof(char*), "a group", group, counts[g]))
            continue;
        for (uint32_t i = 0; i < counts[g]; ++i)
            compare_string(tree, group + 4 * i, f.groups[g][i], "a string");
        strings += counts[g];
    }
    if (failures != 0)
        return;
    const char**** const game_groups = shop_text_groups;
    shop_text_groups = reinterpret_cast<const char****>(const_cast<TextShopFile*>(&f));
    for (uint32_t g = 0; g < groups; ++g) {
        for (uint32_t i = 0; i < counts[g]; ++i) {
            if (get_quest_list_text(static_cast<s32>(g), static_cast<s32>(i)) != f.groups[g][i] ||
                (g == 0 && get_shop_text(static_cast<s32>(i)) != f.groups[0][i]))
                fail("the counters' readers do not give the host's string " + std::to_string(i) + " of group " +
                     std::to_string(g));
            totals.readers += g == 0 ? 2 : 1;
        }
    }
    shop_text_groups = game_groups;
}

// The registry's slots, as init_item_system allocates them.
constexpr int registry_slots = 1024;

// The storage that stands for item `index`, and its id: ids are spread, so one a step apart is no other item's.
unsigned char* registry_storage = nullptr;
TItem* registry_item(int index) {
    return reinterpret_cast<TItem*>(registry_storage + static_cast<size_t>(index) * sizeof(TItem));
}
s32 registry_id(int index) { return 0x00210000 + index * 3; }

// Makes cleared storage of TItem's size stand for the item of `id`.
TItem* registry_stand_in(unsigned char* storage, s32 id) {
#if defined(__GXX_ABI_VERSION)
    void* const functions = const_cast<void**>(&preburst_titem_vtable[2]);
    std::memcpy(storage, &functions, sizeof(functions));
#endif
    TItem* const item = reinterpret_cast<TItem*>(storage);
    item->item_id = static_cast<u32>(id);
    return item;
}

// Whether the game's table holds exactly the items `in` marks, in the order of their ids, each found by its id, the
// others not found, and nothing in the slots past its count.
bool registry_holds(const std::vector<bool>& in) {
    int at = 0;
    for (int index = 0; index < registry_slots; ++index) {
        TItem* const item = registry_item(index);
        if (!in[static_cast<size_t>(index)]) {
            if (find_item_by_id(registry_id(index)) == item)
                return false;
            continue;
        }
        if (at >= get_item_registry_count() || get_sorted_item_registry_entry(at) != item ||
            find_item_by_id(registry_id(index)) != item)
            return false;
        ++at;
    }
    if (at != get_item_registry_count())
        return false;
    for (int slot = at; slot < registry_slots; ++slot)
        if (item_registry_sorted_entries[slot] != nullptr)
            return false;
    return true;
}

} // namespace

int preburst_check_item_registry() {
    check = "preburst_item_registry";
    where = "the item registry";
    TItem** const game_entries = item_registry_sorted_entries;
    const int game_count = item_registry_count;
    const s32 game_desync = item_desync_detected;
    std::vector<unsigned char> storage(static_cast<size_t>(registry_slots) * sizeof(TItem) + alignof(TItem));
    registry_storage = storage.data();
    while (reinterpret_cast<uintptr_t>(registry_storage) % alignof(TItem) != 0)
        ++registry_storage;
    for (int index = 0; index < registry_slots; ++index)
        registry_stand_in(registry_storage + static_cast<size_t>(index) * sizeof(TItem), registry_id(index));
    item_registry_count = 0;
    item_registry_sorted_entries = new TItem*[registry_slots];
    std::fill_n(item_registry_sorted_entries, registry_slots, nullptr);
    item_desync_detected = 0;

    // Filled: 389 and 1024 share no factor, so the order names each item once, and all but the first few go inside
    // the table, moving the entries past them.
    std::vector<bool> in(registry_slots, false);
    int moved = 0, bad_step = -1;
    for (int step = 0; step < registry_slots && bad_step < 0; ++step) {
        const int index = (step * 389 + 17) % registry_slots;
        const int count = get_item_registry_count();
        if (count > 0 && registry_id(index) < static_cast<s32>(get_sorted_item_registry_entry(count - 1)->item_id))
            ++moved;
        const s32 id = registry_item(index)->insert_sorted_by_id();
        in[static_cast<size_t>(index)] = true;
        if (id != registry_id(index) || get_item_registry_count() != step + 1 || !registry_holds(in))
            bad_step = step;
    }
    if (bad_step >= 0)
        fail("after insert " + std::to_string(bad_step + 1) + " the table is not the items inserted, in order");
    if (get_item_registry_count() != registry_slots || moved < registry_slots / 2)
        fail("the table was not filled past the console's bytes of it, with entries moved");
    // An item that is not in the table is not taken out of it.
    alignas(TItem) static unsigned char other_storage[sizeof(TItem)];
    TItem* const other = registry_stand_in(other_storage, registry_id(500));
    if (other->unregister_item() != -1 || get_item_registry_count() != registry_slots || !registry_holds(in))
        fail("an item the table does not hold was taken out of it");

    // Emptied, in another order: 621 shares no factor with 1024 either.
    bad_step = -1;
    for (int step = 0; step < registry_slots && bad_step < 0; ++step) {
        const int index = (step * 621 + 300) % registry_slots;
        const s32 id = registry_item(index)->unregister_item();
        in[static_cast<size_t>(index)] = false;
        if (id != registry_id(index) || get_item_registry_count() != registry_slots - step - 1 || !registry_holds(in))
            bad_step = step;
    }
    if (bad_step >= 0)
        fail("after removal " + std::to_string(bad_step + 1) + " the table is not the items left, in order");
    if (item_desync_detected != 0)
        fail("the game saw two items of one id");
    std::printf("preburst_item_registry: %d items of %zu-byte entries inserted, %d inside the table, and removed\n",
                registry_slots, sizeof(TItem*), moved);

    delete[] item_registry_sorted_entries;
    item_registry_sorted_entries = game_entries;
    item_registry_count = game_count;
    item_desync_detected = game_desync;
    registry_storage = nullptr;
    if (failures != 0)
        std::printf("preburst_item_registry: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

int preburst_check_item_files(const char* dir) {
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_item_files: %s: skipped\n", why.c_str());
        return 77;
    }
    size_t drops = 0, rare_drops = 0, most_drop = 0, most_rare = 0;
    for (const std::string& path : disc.files()) {
        const std::string name = folded(path);
        const bool pmt = name == "itempmt.prs", edit = name == "itemmagedit.prs";
        const bool gsl = name == "itempt.gsl" || name == "itemrt.gsl";
        if (!pmt && !edit && !gsl && name != "itemkt.afs")
            continue;
        where = path;
        std::vector<uint8_t> file;
        if (!disc.read(path.c_str(), file)) {
            fail("the disc's file cannot be read");
            continue;
        }
        if (name == "itemkt.afs") {
            // E5: load_item_kt_afs's record, ADXF_CALC_PTINFO_SIZE(0x17B) (TItemTexLoad.cpp:140), for the archive's
            // members, the console's 0x40C the console's size of a record of 379.
            // An AFS table of contents is little-endian.
            const uint32_t members = file.size() < 8 ? 0
                                                     : uint32_t{file[4]} | uint32_t{file[5]} << 8 |
                                                           uint32_t{file[6]} << 16 | uint32_t{file[7]} << 24;
            std::printf("preburst_item_files: ItemKT.afs: %u members, a record of %zu bytes on the host, of the "
                        "console's 0x40C\n",
                        members, size_t{ADXF_CALC_PTINFO_SIZE(members)});
            if (members != 0x17B || ADXF_CALC_PTINFO_SIZE(0x17B) <= 0x40C)
                fail("the archive is not the 379 members whose host record passes the console's 0x40C");
            continue;
        }
        if (pmt || edit) {
            preburst_import::Bytes console, host;
            if (!preburst_import::prs_decode(file.data(), file.size(), console, why)) {
                fail("the disc's file cannot be decoded: " + why);
                continue;
            }
            if (!(pmt ? preburst_import::host_item_pmt : preburst_import::host_mag_edit)(file.data(), file.size(), host,
                                                                                         why)) {
                fail("the importer refuses it: " + why);
                continue;
            }
            Loaded loaded;
            Tree tree;
            const size_t size = pmt ? 0x10000 : 0x1000;
            std::printf("preburst_item_files: %s: %zu bytes decoded on the console\n", path.c_str(), console.size());
            if (!load_prs(host, size, loaded) ||
                !tree.load(console, loaded.plain, reinterpret_cast<const uint8_t*>(loaded.block.data())))
                continue;
            ++totals.files;
            if (pmt) {
                const auto& table = *static_cast<const ItemPmt*>(loaded.root);
                PmtOffsets offsets;
                compare_item_pmt(tree, table, offsets);
                ItemPmt* const game_table = item_pmt_tbl;
                item_pmt_tbl = const_cast<ItemPmt*>(&table);
                run_pmt_readers(tree, table, offsets);
                item_pmt_tbl = game_table;
            } else {
                compare_mag_edit(tree, *static_cast<const MagEditData*>(loaded.root));
            }
            tree.all_read();
            continue;
        }
        preburst_import::Gsl archive;
        if (!preburst_import::read_gsl(file.data(), file.size(), Order::console, archive, why)) {
            fail("the disc's archive cannot be read: " + why);
            continue;
        }
        for (const preburst_import::GslMember& member : archive.members) {
            const std::string member_path = preburst_import::gsl_member_path(path.c_str(), member);
            where = member_path;
            preburst_import::MemberFate fate{};
            const preburst_import::Converter* converter = nullptr;
            if (!preburst_import::decide_member(member_path, fate, converter, why)) {
                fail(why);
                continue;
            }
            if (fate != preburst_import::MemberFate::converted)
                continue;
            const bool rare = std::strcmp(converter->recipe, "rel.item_rare_drop") == 0;
            if (!rare && std::strcmp(converter->recipe, "rel.item_drop") != 0)
                continue;
            preburst_import::Bytes host;
            if (!(rare ? preburst_import::host_item_rare_drop
                       : preburst_import::host_item_drop)(member.data.data(), member.data.size(), host, why)) {
                fail("the importer refuses it: " + why);
                continue;
            }
            Loaded loaded;
            Tree tree;
            if (!load_plain(host, 0xC00, loaded) ||
                !tree.load(member.data, loaded.plain, reinterpret_cast<const uint8_t*>(loaded.block.data())))
                continue;
            ++totals.files;
            if (rare) {
                compare_rare_drop(tree, *static_cast<const ItemDropRareTable*>(loaded.root));
                ++rare_drops;
                most_rare = std::max(most_rare, host.size());
            } else {
                compare_drop(tree, *static_cast<const ItemDropTable*>(loaded.root));
                ++drops;
                most_drop = std::max(most_drop, host.size());
            }
            tree.all_read();
        }
    }
    where = "the disc";
    std::printf("preburst_item_files: %zu drop tables, the largest %zu bytes of its buffer's 3072, and %zu rare drop "
                "tables, the largest %zu\n",
                drops, most_drop, rare_drops, most_rare);
    std::printf("preburst_item_files: %zu files read by their types: %zu pointers, %zu records of %zu fields, %zu "
                "bytes; %zu values the game's readers return, %zu of them past a list's count, alike on the console "
                "and the host; %zu zero bytes of the console's data no type reads\n",
                totals.files, totals.pointers, totals.records, totals.fields, totals.bytes, totals.readers,
                totals.past_count, totals.unread);
    if (drops == 0 || rare_drops == 0 || totals.files != drops + rare_drops + 2)
        fail("not every item table of the disc is converted");
    if (failures != 0)
        std::printf("preburst_item_files: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

// Pioneer 2's counters' files as the game reads them (preburst_counter_files). Each WeaponRandom*.rel,
// ArmorRandom.rel, ToolRandom.rel, JudgeItem.rel and TextShop*.rel of the disc, laid out for the host by the converter
// its rule names (importer/rules.cpp), is relocated where it lies by apply_rel_relocations, as create_named_object
// loads such a file whole and relocates it (MallocLoadFilePrc.cpp:1287-1301). The decompilation's types then read each
// host tree, ShopWeaponRandomTables, ArmorRandomTables, ShopToolRandomTables, ItemAppraisalRules with the list after
// it (importer/walk_roots.h, JudgeItemFile) and the counters' groups of strings (TextShopFile), down to every record
// and string, and every value they read is checked against the console's bytes as preburst_item_files checks its
// tables: each pointer must land in its data, one console offset must become one host address, and every byte of the
// console's data must be read, or be zero. Then the tekker's lookup_appraisal_score and lookup_appraisal_grind_score
// and the counters' get_quest_list_text and get_shop_text read the host's trees. Skipped (77) without the disc.
int preburst_check_counter_files(const char* dir) {
    check = "preburst_counter_files";
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_counter_files: %s: skipped\n", why.c_str());
        return 77;
    }
    static const char* const recipes[] = {"rel.weapon_random", "rel.armor_random", "rel.tool_random", "rel.judge_item",
                                          "rel.text_shop"};
    constexpr size_t kinds = sizeof recipes / sizeof recipes[0];
    size_t files[kinds] = {}, strings = 0;
    for (const std::string& path : disc.files()) {
        const preburst_import::Rule* rule = preburst_import::match(path.c_str());
        if (rule == nullptr || rule->recipe == nullptr)
            continue;
        size_t kind = 0;
        while (kind < kinds && std::strcmp(rule->recipe, recipes[kind]) != 0)
            ++kind;
        if (kind == kinds)
            continue;
        where = path;
        std::vector<uint8_t> file;
        if (!disc.read(path.c_str(), file)) {
            fail("the disc's file cannot be read");
            continue;
        }
        const preburst_import::Converter* converter = preburst_import::find_converter(rule->recipe);
        preburst_import::Bytes host;
        if (converter == nullptr || converter->host == nullptr ||
            !converter->host(file.data(), file.size(), host, why)) {
            fail("the importer refuses it: " + why);
            continue;
        }
        Loaded loaded;
        Tree tree;
        if (!load_plain(host, (host.size() + 7) & ~size_t{7}, loaded) ||
            !tree.load(file, loaded.plain, reinterpret_cast<const uint8_t*>(loaded.block.data())))
            continue;
        ++totals.files;
        ++files[kind];
        switch (kind) {
        case 0: compare_weapon_random(tree, *static_cast<const ShopWeaponRandomTables*>(loaded.root)); break;
        case 1: compare_armor_random(tree, *static_cast<const ArmorRandomTables*>(loaded.root)); break;
        case 2: compare_tool_random(tree, *static_cast<const ShopToolRandomTables*>(loaded.root)); break;
        case 3: compare_judge_item(tree, *static_cast<const JudgeItemFile*>(loaded.root)); break;
        default: compare_text_shop(tree, *static_cast<const TextShopFile*>(loaded.root), strings); break;
        }
        tree.all_read();
        std::printf("preburst_counter_files: %s: %zu bytes on the console, %zu on the host\n", path.c_str(),
                    file.size(), host.size());
    }
    where = "the disc";
    std::printf("preburst_counter_files: %zu weapon shop tables, %zu armor, %zu tool, %zu tekker's rules and %zu "
                "languages' counter text of %zu strings\n",
                files[0], files[1], files[2], files[3], files[4], strings);
    std::printf("preburst_counter_files: %zu files read by their types: %zu pointers, %zu records of %zu fields, %zu "
                "bytes; %zu values the game's readers return, alike on the console and the host; %zu zero bytes of "
                "the console's data no type reads\n",
                totals.files, totals.pointers, totals.records, totals.fields, totals.bytes, totals.readers,
                totals.unread);
    // The disc's counters' files: the four difficulties' weapon tables, one armor, one tool and one tekker's file, and
    // five languages' text (ShopWeaponStock.cpp:564-576, CounterTextLookup.cpp:13).
    if (files[0] != 4 || files[1] != 1 || files[2] != 1 || files[3] != 1 || files[4] != 5)
        fail("not every counter file of the disc is converted");
    if (failures != 0)
        std::printf("preburst_counter_files: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
