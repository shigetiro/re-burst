// SPDX-License-Identifier: GPL-3.0-or-later
// The word select data as the game reads it (preburst_word_files). Each of the five ws_data_<language>.bin, laid out
// for the host by the importer (host_word_select), is decoded by the game's QuestDownloadFile::decrypt into a block of
// its header's size and relocated by its apply_rel_relocations, as ws_data_load reads it through
// load_encrypted_archive_data (TWindowDD_WordSelect.cpp:1497-1569, MallocLoadFilePrc.cpp:1204-1257). The
// decompilation's WordSelectDataUS and WordSelectDataEU then read the tables the language's case of ws_data_load takes:
// the base's 0x11A to 0x127 lists and the table's 0x12 or 0x13, which ws_data_load gives the game as their counts; the
// strings and their index; and, but in Japanese, the variant lists the formatters read (2), the form lists (3 to 5),
// the form index (650 entries, for word ids 0x2C9 to 0x552) and in Spanish the prefix categories (137, for word ids
// 0x5FA to 0x682). Each pointer must be inside the file, each count within it, and each value, string and count the
// console's; each string index must name one of the file's strings, each base value one of the index's words, and each
// table value below the base's count. Skipped (77) without the disc.
#include "types.h"
#include "pso/item/TLoadInfo.h"
#include "pso/quest/TQuestListVM.h"
#include "pso/system/MallocLoadFilePrc.h"
#include "pso/ui/window/TWindowDD.h"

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
#include <set>
#include <string>
#include <vector>

namespace {

using preburst_import::Order;
using preburst_import::WordSelectLanguage;

int failures = 0;
std::string where;

void fail(const std::string& what) {
    if (++failures <= 50)
        std::printf("preburst_word_files: %s: %s\n", where.c_str(), what.c_str());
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

// A language's file and what its case of ws_data_load reads (TWindowDD_WordSelect.cpp:1504-1566).
struct Language {
    const char* file;
    const char* recipe;
    WordSelectLanguage language;
    s32 element_count, entry_count; // window_dd_element_count and twindowdd_entry_count
    bool eu;                        // read as WordSelectDataEU
    int form_lists;                 // the form lists its formatter reads; 0 for none of the later tables
    bool spanish;
};

// The form lists each formatter reads: English 0-2 (TWindowDD_WordSelect.cpp:1064-1089), German 0-4 (:648-698),
// French 0-3 (:438-470), Spanish 0-2 (:925-929).
const Language languages[] = {
    {"ws_data_jp.bin", "cpt.word_select_jp", WordSelectLanguage::jp, 0x11A, 0x12, false, 0, false},
    {"ws_data_us.bin", "cpt.word_select_us", WordSelectLanguage::us, 0x126, 0x13, false, 3, false},
    {"ws_data_de.bin", "cpt.word_select_defr", WordSelectLanguage::de_fr, 0x126, 0x13, true, 5, false},
    {"ws_data_fr.bin", "cpt.word_select_defr", WordSelectLanguage::de_fr, 0x127, 0x13, true, 4, false},
    {"ws_data_es.bin", "cpt.word_select_es", WordSelectLanguage::es, 0x126, 0x13, true, 3, true},
};

// The variant lists the formatters read (TWindowDD_WordSelect.cpp:371-373, 565-567, 734-736).
constexpr int variant_lists = 2;
// The form index's entries, for word ids 0x2C9 to 0x552 (clamp_range_2C9_552), and the Spanish prefix categories', for
// word ids 0x5FA to 0x682 (clamp_range_5FA_682).
constexpr size_t form_index_entries = 0x552 - 0x2C9 + 1;
constexpr size_t spanish_entries = 0x682 - 0x5FA + 1;

struct Totals {
    size_t files = 0, lists = 0, values = 0, strings = 0, shared = 0, indices = 0, bytes = 0, pointers = 0;
};
Totals totals;

// The console's plain bytes, read big-endian at console offsets.
struct Console {
    const uint8_t* data;
    uint32_t u32(uint32_t at) const { return preburst_import::load32(data + at, Order::console); }
    s16 s16_at(uint32_t at) const { return static_cast<s16>(preburst_import::load16(data + at, Order::console)); }
};

// The host's relocated block: the bytes up to its relocation table.
struct Host {
    const uint8_t* data;
    size_t size;
    bool inside(const void* p, size_t bytes) const {
        const auto* at = static_cast<const uint8_t*>(p);
        ++totals.pointers;
        return at >= data && bytes <= size && static_cast<size_t>(at - data) <= size - bytes;
    }
};

// count lists at host, against the console's at console_offset: each count and value the console's, and each value
// below limit (when not 0) and at or above floor. The lists' value offsets on the console go into starts.
bool check_lists(const Host& host, const Console& console, const TWindowDDValueList* lists, uint32_t console_offset,
                 s32 count, const char* what, s32 floor, s32 limit, std::set<uint32_t>& starts) {
    if (!host.inside(lists, static_cast<size_t>(count) * sizeof(TWindowDDValueList))) {
        fail(std::string("the ") + what + "'s " + std::to_string(count) + " lists are not inside the file");
        return false;
    }
    starts.insert(console_offset);
    bool ok = true;
    for (s32 i = 0; i < count; ++i) {
        const TWindowDDValueList& list = lists[i];
        const uint32_t at = console_offset + 8 * static_cast<uint32_t>(i);
        const uint32_t values = console.u32(at);
        const s32 console_count = static_cast<s32>(console.u32(at + 4));
        starts.insert(values);
        ++totals.lists;
        const std::string name = std::string(what) + " " + std::to_string(i);
        if (list.count != console_count || list.count < 0) {
            fail(name + "'s count " + std::to_string(list.count) + " is not the console's " +
                 std::to_string(console_count));
            ok = false;
            continue;
        }
        if (!host.inside(list.values, static_cast<size_t>(list.count) * sizeof(s16))) {
            fail(name + "'s values are not inside the file");
            ok = false;
            continue;
        }
        for (s32 k = 0; k < list.count; ++k) {
            const s16 value = list.values[k];
            ++totals.values;
            if (value != console.s16_at(values + 2 * static_cast<uint32_t>(k))) {
                fail(name + "'s value " + std::to_string(k) + " is not the console's");
                ok = false;
            } else if (value < floor || (limit != 0 && value >= limit)) {
                fail(name + "'s value " + std::to_string(k) + ", " + std::to_string(value) + ", is not from " +
                     std::to_string(floor) + " to below " + std::to_string(limit));
                ok = false;
            }
        }
    }
    return ok;
}

// bytes u8 entries at host against the console's at console_offset.
void check_bytes(const Host& host, const Console& console, const u8* entries, uint32_t console_offset, size_t bytes,
                 const char* what) {
    if (!host.inside(entries, bytes)) {
        fail(std::string("the ") + what + " is not inside the file");
        return;
    }
    totals.bytes += bytes;
    if (std::memcmp(entries, console.data + console_offset, bytes) != 0)
        fail(std::string("the ") + what + " is not the console's");
}

// The root's tables, read through WordSelectDataUS or WordSelectDataEU as the language's case of ws_data_load does.
struct Tables {
    char** word_strings = nullptr;
    TWindowDDValueList* base = nullptr;
    TWindowDDValueList* table = nullptr;
    s16* word_string_index = nullptr;
    TWindowDDValueList* word_variant_lists = nullptr;
    TWindowDDValueList* word_form_lists = nullptr;
    u8* word_form_index = nullptr;
    u8* spanish_prefix_categories = nullptr;
};

// The console's word offsets of the same tables, in the root's order: WordSelectDataUS's for jp and us,
// WordSelectDataEU's for the others.
struct Offsets {
    uint32_t word_strings, base, table, word_string_index, variants = 0, forms = 0, form_index = 0, spanish = 0;
};

void check_language(const Language& language, const std::vector<uint8_t>& file) {
    std::string why;
    preburst_import::Enciphered console_plain;
    preburst_import::Relocatable console_rel;
    if (!preburst_import::decipher(file.data(), file.size(), Order::console, console_plain, why) ||
        !preburst_import::read_inline(console_plain.plain.data(), console_plain.plain.size(), Order::console,
                                      console_rel, why)) {
        fail("the disc's file cannot be read: " + why);
        return;
    }
    preburst_import::Bytes host_file;
    if (!preburst_import::host_word_select(language.language, file.data(), file.size(), host_file, why)) {
        fail("the importer refuses it: " + why);
        return;
    }
    if (host_file.size() < preburst_import::cipher_header_size) {
        fail("the host's file is shorter than its header");
        return;
    }
    const Block copy = aligned(host_file.size());
    std::memcpy(copy.get(), host_file.data(), host_file.size());
    const uint32_t header = preburst_import::load32(host_file.data(), Order::host);
    const Block block = aligned(header);
    const uint32_t decoded = reinterpret_cast<QuestDownloadFile*>(copy.get())
                                 ->decrypt(static_cast<s32>(host_file.size()), block.get(), header);
    preburst_import::Relocatable host_rel;
    if (decoded == 0 || !preburst_import::read_inline(block.get(), decoded, Order::host, host_rel, why)) {
        fail("the host's file does not decode into its header's " + std::to_string(header) + " bytes " + why);
        return;
    }
    TLoadInfo rel;
    rel.data = block.get();
    rel.size = static_cast<s32>(decoded);
    void* const root = apply_rel_relocations(&rel);
    if (root != block.get() + host_rel.trailer.root_offset) {
        fail("apply_rel_relocations's root is not the host trailer's");
        return;
    }
    const Host host{block.get(), host_rel.trailer.reloc_offset};
    const Console console{console_plain.plain.data()};
    const uint32_t console_root = console_rel.trailer.root_offset;
    ++totals.files;

    // The root, as ws_data_load reads it: the Japanese case reads WordSelectDataUS's first four words alone.
    Tables tables;
    Offsets offsets{};
    offsets.word_strings = console.u32(console_root);
    offsets.base = console.u32(console_root + 4);
    offsets.table = console.u32(console_root + 8);
    offsets.word_string_index = console.u32(console_root + 12);
    if (!language.eu) {
        const auto* data = static_cast<const WordSelectDataUS*>(root);
        const size_t read =
            language.form_lists == 0 ? offsetof(WordSelectDataUS, word_variant_lists) : sizeof(WordSelectDataUS);
        if (!host.inside(data, read)) {
            fail("the root is not inside the file");
            return;
        }
        tables.word_strings = data->word_strings;
        tables.base = data->base;
        tables.table = data->table;
        tables.word_string_index = data->word_string_index;
        if (language.form_lists != 0) {
            tables.word_variant_lists = data->word_variant_lists;
            tables.word_form_index = data->word_form_index;
            tables.word_form_lists = data->word_form_lists;
            offsets.variants = console.u32(console_root + 0x10);
            offsets.form_index = console.u32(console_root + 0x14);
            offsets.forms = console.u32(console_root + 0x18);
        }
    } else {
        const auto* data = static_cast<const WordSelectDataEU*>(root);
        const size_t read = language.spanish ? sizeof(WordSelectDataEU) : sizeof(WordSelectDataDEFR);
        if (!host.inside(data, read)) {
            fail("the root is not inside the file");
            return;
        }
        tables.word_strings = data->word_strings;
        tables.base = data->base;
        tables.table = data->table;
        tables.word_string_index = data->word_string_index;
        tables.word_variant_lists = data->word_variant_lists;
        tables.word_form_lists = data->word_form_lists;
        tables.word_form_index = data->word_form_index;
        offsets.variants = console.u32(console_root + 0x10);
        offsets.forms = console.u32(console_root + 0x14);
        offsets.form_index = console.u32(console_root + 0x18);
        if (language.spanish) {
            tables.spanish_prefix_categories = data->spanish_prefix_categories;
            offsets.spanish = console.u32(console_root + 0x20);
        }
    }

    // The strings' pointers run up to the root on the console.
    if (offsets.word_strings >= console_root || (console_root - offsets.word_strings) % 4 != 0) {
        fail("the console's strings' pointers do not end at the root");
        return;
    }
    const s32 strings = static_cast<s32>((console_root - offsets.word_strings) / 4);
    if (!host.inside(tables.word_strings, static_cast<size_t>(strings) * sizeof(char*))) {
        fail("the " + std::to_string(strings) + " strings' pointers are not inside the file");
        return;
    }
    std::set<uint32_t> starts{offsets.word_strings, offsets.base, offsets.table, offsets.word_string_index,
                              console_root};
    uint32_t first_string = console_root;
    std::set<const char*> ends;
    for (s32 i = 0; i < strings; ++i) {
        const char* const text = tables.word_strings[i];
        const uint32_t console_text = console.u32(offsets.word_strings + 4 * static_cast<uint32_t>(i));
        first_string = std::min(first_string, console_text);
        ++totals.strings;
        if (!host.inside(text, 1)) {
            fail("string " + std::to_string(i) + " is not inside the file");
            continue;
        }
        const size_t room = host.size - static_cast<size_t>(reinterpret_cast<const uint8_t*>(text) - host.data);
        const size_t length = strnlen(text, room);
        if (length == room || console_text >= console_root ||
            std::strcmp(text, reinterpret_cast<const char*>(console.data + console_text)) != 0) {
            fail("string " + std::to_string(i) + " is not the console's");
            continue;
        }
        ends.insert(text + length);
    }
    // Strings whose end another string shares, as the console's tool shared tails: fewer ends than strings.
    starts.insert(first_string);

    const s32 element_count = language.element_count;
    bool ok = check_lists(host, console, tables.base, offsets.base, element_count, "base", 0, 0, starts);
    ok = check_lists(host, console, tables.table, offsets.table, language.entry_count, "table", INT16_MIN,
                     element_count, starts) &&
         ok;
    if (language.form_lists != 0) {
        ok = check_lists(host, console, tables.word_variant_lists, offsets.variants, variant_lists, "variant list", 0,
                         strings, starts) &&
             ok;
        ok = check_lists(host, console, tables.word_form_lists, offsets.forms, language.form_lists, "form list", 0,
                         strings, starts) &&
             ok;
        starts.insert(offsets.form_index);
        check_bytes(host, console, tables.word_form_index, offsets.form_index, form_index_entries, "form index");
    }
    if (language.spanish) {
        starts.insert(offsets.spanish);
        check_bytes(host, console, tables.spanish_prefix_categories, offsets.spanish, spanish_entries,
                    "Spanish prefix categories");
    }

    // The index runs to the next table on the console; each entry names a string.
    const auto next = starts.upper_bound(offsets.word_string_index);
    const s32 indices = static_cast<s32>((*next - offsets.word_string_index) / 2);
    if (!host.inside(tables.word_string_index, static_cast<size_t>(indices) * sizeof(s16))) {
        fail("the " + std::to_string(indices) + " string indices are not inside the file");
        return;
    }
    for (s32 i = 0; i < indices; ++i) {
        const s16 index = tables.word_string_index[i];
        ++totals.indices;
        if (index != console.s16_at(offsets.word_string_index + 2 * static_cast<uint32_t>(i)) || index < 0 ||
            index >= strings)
            fail("string index " + std::to_string(i) + ", " + std::to_string(index) +
                 ", is not the console's or names no string");
    }
    // Each base value is a word id of the index's (get_word_select_string, TWindowDD_WordSelect.cpp:2602).
    for (s32 i = 0; ok && i < element_count; ++i)
        for (s32 k = 0; k < tables.base[i].count; ++k)
            if (tables.base[i].values[k] >= indices)
                fail("base " + std::to_string(i) + "'s value " + std::to_string(k) + " is past the index");
    const size_t shared = static_cast<size_t>(strings) - ends.size();
    totals.shared += shared;
    std::printf("preburst_word_files: %s: %zu bytes on the host, %u decoded, of the console's %zu; %d strings, %zu "
                "sharing another's end, %d indices, %d base lists, %d table lists",
                where.c_str(), host_file.size(), decoded, console_plain.plain.size(), strings, shared, indices,
                element_count, language.entry_count);
    if (language.form_lists != 0)
        std::printf(", %d variant lists, %d form lists", variant_lists, language.form_lists);
    std::printf("\n");
}

std::string folded(const std::string& name) {
    std::string out(name);
    for (char& c : out)
        c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    return out;
}

// What the importer's rules decide for the file, which must be its language's recipe, with a converter.
bool decided(const std::string& path, const Language& language) {
    const preburst_import::Rule* const rule = preburst_import::match(path.c_str());
    const preburst_import::Converter* const converter =
        rule != nullptr && rule->recipe != nullptr ? preburst_import::find_converter(rule->recipe) : nullptr;
    if (rule == nullptr || rule->kind != preburst_import::Kind::convert || converter == nullptr ||
        converter->convert == nullptr || std::strcmp(converter->recipe, language.recipe) != 0) {
        fail(std::string("the importer's rules do not convert it by ") + language.recipe);
        return false;
    }
    return true;
}

} // namespace

int preburst_check_word_files(const char* dir) {
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_word_files: %s: skipped\n", why.c_str());
        return 77;
    }
    size_t read = 0;
    for (const std::string& path : disc.files()) {
        const std::string name = folded(path);
        for (const Language& language : languages) {
            if (name != language.file)
                continue;
            where = path;
            std::vector<uint8_t> file;
            if (!disc.read(path.c_str(), file)) {
                fail("the disc's file cannot be read");
                continue;
            }
            if (decided(path, language)) {
                check_language(language, file);
                ++read;
            }
        }
    }
    where = "the disc";
    std::printf(
        "preburst_word_files: %zu files read by their types: %zu lists of %zu values, %zu strings (%zu sharing "
        "another's end), %zu string indices, %zu bytes of form and prefix tables, %zu pointers inside their files\n",
        read, totals.lists, totals.values, totals.strings, totals.shared, totals.indices, totals.bytes,
        totals.pointers);
    if (read != 5)
        fail("not every word select file of the disc is read");
    if (failures != 0)
        std::printf("preburst_word_files: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
