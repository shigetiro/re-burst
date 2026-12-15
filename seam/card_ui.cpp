// SPDX-License-Identifier: GPL-3.0-or-later
// Connects sonarlib's memory card manager UI (sl_memcard_ui_register) and PSO's single-character browser/importer
// section (sl_ui_add_page_section on "Saves"), supporting both cards in the save store and external GameCube
// .raw / .gcp memory card images.
#include "preburst_seam_internal.h"

#include <sonar/endian.h>
#include <sonar/fmt/card/card.h>
#include <sonar/kit/card/card.h>

#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace {

constexpr size_t pso_card_header_size = 0x2048;
constexpr size_t pso_sys_payload_size = 0x11C;
constexpr size_t pso_sys_seed_offset = 0x118;
constexpr size_t pso_char_payload_size = 0x1156C;
constexpr size_t pso_char_cipher_seed_offset = 0x11568;
constexpr size_t pso_guild_payload_size = 0xE28C;
constexpr size_t pso_guild_cipher_seed_offset = 0xE288;

constexpr const char* pso_sys_file = "PSO_SYSTEM";
constexpr const char* pso_char_file = "PSO_CHARACTER";

constexpr size_t pso_codec_seed_cap = 8;
constexpr size_t pso_sys_codec_header_size = 4;
constexpr size_t pso_payload_codec_header_size = 16;

struct PsoSeedEntry {
    int32_t serial_seed = 0;
    bool big_endian = false;
};

std::mutex g_seed_mutex;
PsoSeedEntry g_seed_ring[pso_codec_seed_cap] = {};
size_t g_seed_count = 0;

void remember_seed(int32_t serial_seed, bool big_endian) {
    const std::lock_guard<std::mutex> lock(g_seed_mutex);
    for (size_t i = 0; i < g_seed_count; ++i) {
        if (g_seed_ring[i].serial_seed == serial_seed && g_seed_ring[i].big_endian == big_endian) {
            for (size_t j = i; j > 0; --j)
                g_seed_ring[j] = g_seed_ring[j - 1];
            g_seed_ring[0] = PsoSeedEntry{serial_seed, big_endian};
            return;
        }
    }
    const size_t limit = g_seed_count < pso_codec_seed_cap ? g_seed_count : pso_codec_seed_cap - 1;
    for (size_t j = limit; j > 0; --j)
        g_seed_ring[j] = g_seed_ring[j - 1];
    g_seed_ring[0] = PsoSeedEntry{serial_seed, big_endian};
    if (g_seed_count < pso_codec_seed_cap)
        ++g_seed_count;
}

size_t snapshot_seeds(PsoSeedEntry (&out)[pso_codec_seed_cap]) {
    const std::lock_guard<std::mutex> lock(g_seed_mutex);
    for (size_t i = 0; i < g_seed_count; ++i)
        out[i] = g_seed_ring[i];
    return g_seed_count;
}

uint32_t crc32_bitwise(const uint8_t* data, size_t size) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int j = 0; j < 8; ++j)
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; ++i)
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

// PSO's 55-word lagged subtractive RNG, matching decomp:src/pso/system/SubtractiveRng.cpp and the host BE32 cipher.
struct PsoRng {
    int32_t pos = 55;
    uint32_t table[56] = {};
    uint8_t shuf[256] = {};
    uint8_t unshuf[256] = {};

    void refill() {
        for (int i = 1; i < 25; ++i)
            table[i] -= table[i + 31];
        for (int i = 25; i < 56; ++i)
            table[i] -= table[i - 24];
    }

    void set_seed(int32_t s) {
        uint32_t seed = static_cast<uint32_t>(s);
        table[55] = seed;
        uint32_t prev = 1;
        for (int i = 1; i < 55; ++i) {
            const int idx = (21 * i) % 55;
            table[idx] = prev;
            prev = seed - prev;
            seed = table[idx];
        }
        for (int k = 0; k < 4; ++k)
            refill();
        pos = 55;
    }

    uint32_t next() {
        if (++pos > 55) {
            refill();
            pos = 1;
        }
        return table[pos];
    }

    uint16_t range(uint16_t x) { return static_cast<uint16_t>((uint32_t{x} * (next() >> 16)) >> 16); }

    void make_shuffle() {
        for (int i = 0; i < 256; ++i)
            shuf[i] = static_cast<uint8_t>(i);
        for (int i = 255; i >= 0; --i) {
            const uint16_t idx = range(static_cast<uint16_t>(i + 1));
            const uint8_t val = shuf[idx];
            shuf[idx] = shuf[i];
            unshuf[val] = static_cast<uint8_t>(i);
            shuf[i] = val;
        }
    }

    void unshuffle(const uint8_t* src, uint8_t* dst, size_t size) const {
        std::memcpy(dst, src, size);
        for (size_t blk = 0; blk < (size >> 8); ++blk)
            for (size_t i = 0; i < 256; ++i)
                dst[(blk << 8) + unshuf[i]] = src[(blk << 8) + i];
    }

    void permute(const uint8_t* src, uint8_t* dst, size_t size) const {
        std::memcpy(dst, src, size);
        for (size_t blk = 0; blk < (size >> 8); ++blk)
            for (size_t i = 0; i < 256; ++i)
                dst[(blk << 8) + shuf[i]] = src[(blk << 8) + i];
    }

    void apply_sub_be(uint8_t* buf, size_t len) {
        const size_t n = (len + 3) / 4;
        for (size_t i = 0; i < n; ++i)
            sl_store_be32(buf + i * 4, next() - sl_load_be32(buf + i * 4));
    }

    void xor_be(uint8_t* buf, size_t len) {
        const size_t n = (len + 3) / 4;
        for (size_t i = 0; i < n; ++i)
            sl_store_be32(buf + i * 4, sl_load_be32(buf + i * 4) ^ next());
    }
};

uint32_t load_u32(const uint8_t* p, bool big_endian) { return big_endian ? sl_load_be32(p) : sl_load_le32(p); }
void store_u32(uint8_t* p, uint32_t v, bool big_endian) {
    if (big_endian)
        sl_store_be32(p, v);
    else
        sl_store_le32(p, v);
}

bool entry_name_equals(const sl_card_dir_entry& e, const char* target) {
    char name[SL_CARD_NAME_MAX_LEN + 1];
    std::memcpy(name, e.file_name, SL_CARD_NAME_MAX_LEN);
    name[SL_CARD_NAME_MAX_LEN] = '\0';
    return std::strcmp(name, target) == 0;
}

bool entry_name_starts_with(const sl_card_dir_entry& e, const char* prefix) {
    char name[SL_CARD_NAME_MAX_LEN + 1];
    std::memcpy(name, e.file_name, SL_CARD_NAME_MAX_LEN);
    name[SL_CARD_NAME_MAX_LEN] = '\0';
    return std::strncmp(name, prefix, std::strlen(prefix)) == 0;
}

bool parse_system_seed(const uint8_t* blocks, size_t size, int32_t& seed_out, bool& big_endian_out) {
    if (size < pso_card_header_size + pso_sys_payload_size)
        return false;
    uint8_t sys[pso_sys_payload_size];
    std::memcpy(sys, blocks + pso_card_header_size, sizeof sys);
    const uint32_t stored_le = sl_load_le32(sys);
    const uint32_t stored_be = sl_load_be32(sys);
    std::memset(sys, 0, 4);
    const uint32_t actual = crc32_bitwise(sys, sizeof sys);
    if (actual == stored_le) {
        big_endian_out = false;
        seed_out = static_cast<int32_t>(sl_load_le32(sys + pso_sys_seed_offset));
        return true;
    }
    if (actual == stored_be) {
        big_endian_out = true;
        seed_out = static_cast<int32_t>(sl_load_be32(sys + pso_sys_seed_offset));
        return true;
    }
    return false;
}

int codec_encode(void*, const sl_card_dir_entry* entry, const uint8_t* raw, size_t raw_size, uint8_t* out,
                 size_t out_cap, size_t* out_size) {
    if (!entry || !raw || !out || !out_size)
        return 0;
    if (entry_name_equals(*entry, pso_sys_file)) {
        int32_t seed = 0;
        bool be = false;
        if (!parse_system_seed(raw, raw_size, seed, be) || pso_sys_codec_header_size + raw_size > out_cap)
            return 0;
        remember_seed(seed, be);
        std::memcpy(out, "PSOS", pso_sys_codec_header_size);
        std::memcpy(out + pso_sys_codec_header_size, raw, raw_size);
        *out_size = pso_sys_codec_header_size + raw_size;
        return 1;
    }

    size_t payload_size = 0;
    size_t cipher_seed_offset = 0;
    if (entry_name_equals(*entry, pso_char_file)) {
        payload_size = pso_char_payload_size;
        cipher_seed_offset = pso_char_cipher_seed_offset;
    } else if (entry_name_starts_with(*entry, "PSO_GUILD")) {
        payload_size = pso_guild_payload_size;
        cipher_seed_offset = pso_guild_cipher_seed_offset;
    } else {
        return 0;
    }

    if (raw_size < pso_card_header_size + payload_size || pso_payload_codec_header_size + raw_size > out_cap)
        return 0;

    PsoSeedEntry candidates[pso_codec_seed_cap];
    const size_t cand_count = snapshot_seeds(candidates);
    uint8_t* dst_payload = out + pso_payload_codec_header_size + pso_card_header_size;
    PsoRng rng;
    for (size_t i = 0; i < cand_count; ++i) {
        const int32_t seed = candidates[i].serial_seed;
        const bool be = candidates[i].big_endian;
        rng.set_seed(seed);
        rng.make_shuffle();
        rng.unshuffle(raw + pso_card_header_size, dst_payload, payload_size);
        rng.set_seed(seed);
        rng.apply_sub_be(dst_payload, payload_size);
        const int32_t cipher_seed = static_cast<int32_t>(load_u32(dst_payload + cipher_seed_offset, be));
        rng.set_seed(cipher_seed);
        rng.xor_be(dst_payload, cipher_seed_offset);

        const uint32_t stored_crc = load_u32(dst_payload, be);
        std::memset(dst_payload, 0, 4);
        const uint32_t actual_crc = crc32_bitwise(dst_payload, payload_size);
        store_u32(dst_payload, stored_crc, be);
        if (actual_crc != stored_crc)
            continue;

        std::memcpy(out, "PSOP", 4);
        sl_store_le32(out + 4, static_cast<uint32_t>(seed));
        sl_store_le32(out + 8, static_cast<uint32_t>(payload_size));
        out[12] = be ? 1u : 0u;
        out[13] = 0;
        out[14] = 0;
        out[15] = 0;
        std::memcpy(out + pso_payload_codec_header_size, raw, pso_card_header_size);
        const size_t tail_off = pso_card_header_size + payload_size;
        if (raw_size > tail_off)
            std::memcpy(out + pso_payload_codec_header_size + tail_off, raw + tail_off, raw_size - tail_off);
        *out_size = pso_payload_codec_header_size + raw_size;
        return 1;
    }
    return 0;
}

int codec_decode(void*, const sl_card_dir_entry*, const uint8_t* stored, size_t stored_size, uint8_t* out,
                 size_t out_size) {
    if (!stored || !out)
        return 0;
    if (stored_size == pso_sys_codec_header_size + out_size &&
        std::memcmp(stored, "PSOS", pso_sys_codec_header_size) == 0) {
        std::memcpy(out, stored + pso_sys_codec_header_size, out_size);
        int32_t seed = 0;
        bool be = false;
        if (parse_system_seed(out, out_size, seed, be))
            remember_seed(seed, be);
        return 1;
    }

    if (stored_size == pso_payload_codec_header_size + out_size && std::memcmp(stored, "PSOP", 4) == 0 &&
        stored[13] == 0 && stored[14] == 0 && stored[15] == 0) {
        const int32_t serial_seed = static_cast<int32_t>(sl_load_le32(stored + 4));
        const size_t payload_size = sl_load_le32(stored + 8);
        const bool big_endian = stored[12] != 0;
        if (payload_size < 8 || payload_size > out_size || pso_card_header_size + payload_size > out_size)
            return 0;

        remember_seed(serial_seed, big_endian);
        std::memcpy(out, stored + pso_payload_codec_header_size, pso_card_header_size);
        const size_t tail_off = pso_card_header_size + payload_size;
        if (out_size > tail_off)
            std::memcpy(out + tail_off, stored + pso_payload_codec_header_size + tail_off, out_size - tail_off);

        std::vector<uint8_t> work(stored + pso_payload_codec_header_size + pso_card_header_size,
                                  stored + pso_payload_codec_header_size + pso_card_header_size + payload_size);
        const size_t cipher_seed_offset = payload_size - 4;
        const int32_t cipher_seed = static_cast<int32_t>(load_u32(work.data() + cipher_seed_offset, big_endian));
        PsoRng rng;
        rng.set_seed(cipher_seed);
        rng.xor_be(work.data(), cipher_seed_offset);
        rng.set_seed(serial_seed);
        rng.apply_sub_be(work.data(), payload_size);
        rng.set_seed(serial_seed);
        rng.make_shuffle();
        rng.permute(work.data(), out + pso_card_header_size, payload_size);
        return 1;
    }
    return 0;
}

} // namespace

extern "C" void preburst_card_codec_register(void) {
    sl_memcard_storage_codec codec{};
    codec.user = nullptr;
    codec.encode = codec_encode;
    codec.decode = codec_decode;
    sl_memcard_set_storage_codec(&codec);
}

extern "C" void preburst_card_codec_unregister(void) {
    sl_memcard_set_storage_codec(nullptr);
    const std::lock_guard<std::mutex> lock(g_seed_mutex);
    g_seed_count = 0;
    std::memset(g_seed_ring, 0, sizeof g_seed_ring);
}

#if defined(SONAR_WITH_UI)

#include <sonar/fs.h>
#include <sonar/kit/card/store.h>
#include <sonar/log.h>
#include <sonar/ui.h>

#include <cstdio>
#include <cstdlib>

namespace {

constexpr size_t pso_card_header_crc_offset = 0x2044;
constexpr size_t pso_char_slot_stride = 0x2798;
constexpr size_t pso_char_slots_offset = 4;
constexpr uint32_t pso_playable_slots = 4;
constexpr size_t pso_slot_level_offset = 0x364;
constexpr size_t pso_slot_name_offset = 0x370;
constexpr size_t pso_slot_section_id_offset = 0x3A0;
constexpr size_t pso_slot_class_offset = 0x3A1;
constexpr size_t pso_slot_creation_seconds_offset = 0x420;
constexpr size_t pso_char_save_count_offset = 0x11564;

constexpr const char* class_names[12] = {
    "HUmar",  "HUnewearl", "HUcast",    "RAmar",    "RAcast", "RAcaseal",
    "FOmarl", "FOnewm",    "FOnewearl", "HUcaseal", "FOmar",  "RAmarl",
};

constexpr const char* section_id_names[10] = {
    "Viridia", "Greenill", "Skyly", "Bluefull", "Purplenum", "Pinkal", "Redria", "Oran", "Yellowboze", "Whitill",
};

sl_save_store g_store{0};
sl_ui_section g_char_section{0};
char g_char_source[SL_FS_PATH_SIZE] = {};
preburst_character_entry g_characters[pso_playable_slots]{};
uint32_t g_character_count = 0;

bool read_all_bytes(const char* path, std::vector<uint8_t>& out) {
    out.clear();
    if (!path || !path[0])
        return false;
    // Virtual path when a colon appears after index 1 (e.g. user:saves/card.raw).
    const char* colon = std::strchr(path, ':');
    if (colon && colon - path > 1) {
        sl_file f{0};
        if (sl_fs_open(path, 0, &f) != SL_OK)
            return false;
        uint64_t sz = 0;
        if (sl_fs_size(f, &sz) != SL_OK || sz == 0 || sz > 32u * 1024u * 1024u) {
            (void)sl_fs_close(f);
            return false;
        }
        out.resize(static_cast<size_t>(sz));
        size_t done = 0;
        while (done < out.size()) {
            size_t got = 0;
            if (sl_fs_read(f, done, out.data() + done, out.size() - done, &got) != SL_OK || got == 0) {
                (void)sl_fs_close(f);
                out.clear();
                return false;
            }
            done += got;
        }
        (void)sl_fs_close(f);
        return true;
    }
    std::FILE* fp = std::fopen(path, "rb");
    if (!fp)
        return false;
    if (std::fseek(fp, 0, SEEK_END) != 0) {
        std::fclose(fp);
        return false;
    }
    const long sz = std::ftell(fp);
    if (sz <= 0 || sz > 32L * 1024L * 1024L || std::fseek(fp, 0, SEEK_SET) != 0) {
        std::fclose(fp);
        return false;
    }
    out.resize(static_cast<size_t>(sz));
    const size_t got = std::fread(out.data(), 1, out.size(), fp);
    std::fclose(fp);
    if (got != out.size()) {
        out.clear();
        return false;
    }
    return true;
}

struct LoadedPsoCard {
    std::vector<uint8_t> char_gci; // full GCI (64-byte header + blocks) when loaded from store
    std::vector<uint8_t> char_blocks;
    std::vector<uint8_t> decrypted; // 0x1156C bytes
    int32_t serial_seed = 0;
    bool big_endian = false;
};

bool decrypt_character_payload(const uint8_t* blocks, size_t size, int32_t serial_seed, bool big_endian,
                               std::vector<uint8_t>& out) {
    if (size < pso_card_header_size + pso_char_payload_size)
        return false;
    std::vector<uint8_t> tmp(pso_char_payload_size);
    PsoRng rng;
    rng.set_seed(serial_seed);
    rng.make_shuffle();
    rng.unshuffle(blocks + pso_card_header_size, tmp.data(), pso_char_payload_size);
    rng.set_seed(serial_seed);
    rng.apply_sub_be(tmp.data(), pso_char_payload_size);
    const int32_t cipher_seed = static_cast<int32_t>(load_u32(tmp.data() + pso_char_cipher_seed_offset, big_endian));
    rng.set_seed(cipher_seed);
    rng.xor_be(tmp.data(), pso_char_cipher_seed_offset);

    const uint32_t stored_crc = load_u32(tmp.data(), big_endian);
    std::vector<uint8_t> check = tmp;
    std::memset(check.data(), 0, 4);
    if (crc32_bitwise(check.data(), pso_char_payload_size) != stored_crc)
        return false;
    out = std::move(tmp);
    return true;
}

void encrypt_character_payload(const std::vector<uint8_t>& plain, int32_t serial_seed, bool big_endian,
                               uint8_t* dst_blocks) {
    std::vector<uint8_t> work = plain;
    PsoRng rng;
    // Derive a deterministic non-zero cipher seed from existing seed + save_count.
    uint32_t new_seed = load_u32(work.data() + pso_char_cipher_seed_offset, big_endian) ^
                        (load_u32(work.data() + pso_char_save_count_offset, big_endian) * 2654435761u) ^ 0x5A3C9E17u;
    if (new_seed == 0)
        new_seed = 0x13579BDFu;
    store_u32(work.data() + pso_char_cipher_seed_offset, new_seed, big_endian);
    std::memset(work.data(), 0, 4);
    const uint32_t crc = crc32_bitwise(work.data(), pso_char_payload_size);
    store_u32(work.data(), crc, big_endian);

    rng.set_seed(static_cast<int32_t>(new_seed));
    rng.xor_be(work.data(), pso_char_cipher_seed_offset);
    rng.set_seed(serial_seed);
    rng.apply_sub_be(work.data(), pso_char_payload_size);

    std::vector<uint8_t> permuted(pso_char_payload_size);
    rng.set_seed(serial_seed);
    rng.make_shuffle();
    rng.permute(work.data(), permuted.data(), pso_char_payload_size);

    std::memcpy(dst_blocks + pso_card_header_size, permuted.data(), pso_char_payload_size);
    // Refresh CardSaveHeader CRC32 (bytes 0..0x2047 with crc field zeroed).
    std::memset(dst_blocks + pso_card_header_crc_offset, 0, 4);
    const uint32_t hdr_crc = crc32_bitwise(dst_blocks, pso_card_header_size);
    store_u32(dst_blocks + pso_card_header_crc_offset, hdr_crc, big_endian);
}

bool load_from_store_card(const char* card_name, LoadedPsoCard& out) {
    if (!g_store.id || !card_name || !card_name[0])
        return false;
    struct Collect {
        std::vector<uint8_t> sys_gci;
        std::vector<uint8_t> char_gci;
    } ctx;
    const sl_memcard_result r = sl_memcard_store_files(
        g_store, card_name,
        [](void* user, uint32_t, const sl_card_dir_entry* entry, const void* gci, size_t size) -> int {
            auto* c = static_cast<Collect*>(user);
            if (!entry || !gci || size <= SL_CARD_GCI_HEADER_SIZE)
                return 0;
            const auto* bytes = static_cast<const uint8_t*>(gci);
            if (entry_name_equals(*entry, pso_sys_file))
                c->sys_gci.assign(bytes, bytes + size);
            else if (entry_name_equals(*entry, pso_char_file))
                c->char_gci.assign(bytes, bytes + size);
            return (!c->sys_gci.empty() && !c->char_gci.empty()) ? 1 : 0;
        },
        &ctx);
    if (r != SL_MEMCARD_READY || ctx.sys_gci.size() <= SL_CARD_GCI_HEADER_SIZE ||
        ctx.char_gci.size() <= SL_CARD_GCI_HEADER_SIZE)
        return false;

    if (!parse_system_seed(ctx.sys_gci.data() + SL_CARD_GCI_HEADER_SIZE, ctx.sys_gci.size() - SL_CARD_GCI_HEADER_SIZE,
                           out.serial_seed, out.big_endian))
        return false;

    out.char_gci = std::move(ctx.char_gci);
    out.char_blocks.assign(out.char_gci.begin() + SL_CARD_GCI_HEADER_SIZE, out.char_gci.end());
    return decrypt_character_payload(out.char_blocks.data(), out.char_blocks.size(), out.serial_seed, out.big_endian,
                                     out.decrypted);
}

bool load_from_image_file(const char* path, LoadedPsoCard& out) {
    std::vector<uint8_t> raw;
    if (!read_all_bytes(path, raw))
        return false;
    sl_card_image* img = nullptr;
    if (sl_card_image_open(raw.data(), raw.size(), &img) != SL_CARD_OK || !img)
        return false;
    int32_t sys_slot = -1, char_slot = -1;
    uint32_t sys_blocks = 0, char_blocks = 0;
    for (uint32_t slot = 0; slot < SL_CARD_MAX_FILES; ++slot) {
        sl_card_dir_entry e{};
        if (sl_card_image_entry(img, slot, &e) != SL_CARD_OK)
            continue;
        if (entry_name_equals(e, pso_sys_file)) {
            sys_slot = static_cast<int32_t>(slot);
            sys_blocks = e.block_count;
        } else if (entry_name_equals(e, pso_char_file)) {
            char_slot = static_cast<int32_t>(slot);
            char_blocks = e.block_count;
        }
    }
    bool ok = false;
    if (sys_slot >= 0 && char_slot >= 0) {
        std::vector<uint8_t> sys_buf(size_t{sys_blocks} * SL_CARD_BLOCK_SIZE);
        out.char_blocks.resize(size_t{char_blocks} * SL_CARD_BLOCK_SIZE);
        if (sl_card_image_read_file(img, static_cast<uint32_t>(sys_slot), sys_buf.data(), sys_buf.size()) ==
                SL_CARD_OK &&
            sl_card_image_read_file(img, static_cast<uint32_t>(char_slot), out.char_blocks.data(),
                                    out.char_blocks.size()) == SL_CARD_OK &&
            parse_system_seed(sys_buf.data(), sys_buf.size(), out.serial_seed, out.big_endian)) {
            ok = decrypt_character_payload(out.char_blocks.data(), out.char_blocks.size(), out.serial_seed,
                                           out.big_endian, out.decrypted);
        }
    }
    sl_card_image_close(img);
    return ok;
}

bool load_source(const char* source, LoadedPsoCard& out) {
    if (!source || !source[0])
        return false;
    if (load_from_store_card(source, out))
        return true;
    return load_from_image_file(source, out);
}

void format_char_name(const uint8_t* raw, char* out, size_t cap) {
    size_t start = 0;
    // PSO prefixes character names with "\tE" or "\tJ" (2-byte language tag).
    if (raw[0] == '\t' && raw[1] != 0)
        start = 2;
    size_t n = 0;
    for (size_t i = start; i < 16 && n + 1 < cap; ++i) {
        const uint8_t c = raw[i];
        if (c == 0)
            break;
        out[n++] = (c >= 0x20 && c <= 0x7E) ? static_cast<char>(c) : '?';
    }
    out[n] = '\0';
    if (n == 0)
        std::snprintf(out, cap, "Hunter");
}

uint32_t list_characters(const char* source, preburst_character_entry* out, uint32_t capacity) {
    LoadedPsoCard card;
    if (!load_source(source, card))
        return 0;
    uint32_t total = 0;
    for (uint32_t slot = 0; slot < pso_playable_slots; ++slot) {
        const uint8_t* base = card.decrypted.data() + pso_char_slots_offset + size_t{slot} * pso_char_slot_stride;
        if (load_u32(base + pso_slot_creation_seconds_offset, card.big_endian) == 0)
            continue;
        if (out && total < capacity) {
            preburst_character_entry entry{};
            entry.slot = slot;
            format_char_name(base + pso_slot_name_offset, entry.name, sizeof entry.name);
            const uint32_t level = load_u32(base + pso_slot_level_offset, card.big_endian) + 1;
            const uint8_t cls = base[pso_slot_class_offset];
            const uint8_t sid = base[pso_slot_section_id_offset];
            const char* cls_str = cls < 12 ? class_names[cls] : "Hunter";
            const char* sid_str = sid < 10 ? section_id_names[sid] : "Unknown";
            std::snprintf(entry.summary, sizeof entry.summary, "%s | Lv %u | %s", cls_str, level, sid_str);
            out[total] = entry;
        }
        ++total;
    }
    return total;
}

sl_result import_character(const char* src_source, uint32_t src_slot, const char* dst_card, uint32_t dst_slot) {
    if (!g_store.id || !src_source || !src_source[0] || !dst_card || !dst_card[0] || src_slot >= pso_playable_slots ||
        dst_slot >= pso_playable_slots)
        return SL_ERROR_INVALID_ARGUMENT;

    LoadedPsoCard src, dst;
    if (!load_source(src_source, src))
        return SL_ERROR_NOT_FOUND;
    if (!load_from_store_card(dst_card, dst))
        return SL_ERROR_NOT_FOUND;
    if (src.big_endian != dst.big_endian) {
        SL_WARN("preburst.card", "cannot mix big-endian and native character save formats directly");
        return SL_ERROR_UNSUPPORTED;
    }

    const uint8_t* src_base = src.decrypted.data() + pso_char_slots_offset + size_t{src_slot} * pso_char_slot_stride;
    if (load_u32(src_base + pso_slot_creation_seconds_offset, src.big_endian) == 0)
        return SL_ERROR_NOT_FOUND;

    uint8_t* dst_base = dst.decrypted.data() + pso_char_slots_offset + size_t{dst_slot} * pso_char_slot_stride;
    std::memcpy(dst_base, src_base, pso_char_slot_stride);

    // Bump save_count so the game accepts the updated character file.
    const uint32_t sc = load_u32(dst.decrypted.data() + pso_char_save_count_offset, dst.big_endian) + 1;
    store_u32(dst.decrypted.data() + pso_char_save_count_offset, sc, dst.big_endian);

    encrypt_character_payload(dst.decrypted, dst.serial_seed, dst.big_endian,
                              dst.char_gci.data() + SL_CARD_GCI_HEADER_SIZE);

    // Temporarily eject dst_card if currently inserted in Slot A/B, update it in the store, then re-insert.
    int mounted_slot = -1;
    char slot_name[64] = {};
    for (uint32_t s = 0; s < 2; ++s) {
        if (sl_memcard_get_card(s, slot_name, sizeof slot_name) == SL_MEMCARD_READY &&
            std::strcmp(slot_name, dst_card) == 0) {
            mounted_slot = static_cast<int>(s);
            (void)sl_memcard_eject(s);
            break;
        }
    }

    const sl_memcard_result mr = sl_memcard_store_add_gci(g_store, dst_card, dst.char_gci.data(), dst.char_gci.size(),
                                                          SL_MEMCARD_STORE_REPLACE, nullptr);

    if (mounted_slot >= 0) {
        sl_memcard_card_desc desc{};
        desc.name = dst_card;
        (void)sl_memcard_insert(static_cast<uint32_t>(mounted_slot), &desc);
    }

    return mr == SL_MEMCARD_READY ? SL_OK : SL_ERROR_IO;
}

void default_char_source() {
    if (g_char_source[0])
        return;
    char card[64] = {};
    if (sl_memcard_get_card(0, card, sizeof card) == SL_MEMCARD_READY && card[0]) {
        std::snprintf(g_char_source, sizeof g_char_source, "%s", card);
        return;
    }
    if (!g_store.id)
        return;
    (void)sl_memcard_store_cards(
        g_store,
        [](void* user, const char* name) -> int {
            auto* dst = static_cast<char*>(user);
            std::snprintf(dst, SL_FS_PATH_SIZE, "%s", name);
            return 1;
        },
        g_char_source);
}

void refresh_characters() {
    g_character_count = 0;
    if (!g_char_source[0])
        return;
    g_character_count = list_characters(g_char_source, g_characters, pso_playable_slots);
}

void write_character_section(void*, sl_ui_writer* w, int opened) {
    if (opened) {
        default_char_source();
        refresh_characters();
    }
    sl_ui_write_open(w, "div", "ch-section", "section");
    sl_ui_write_leaf(w, "h2", nullptr, nullptr);
    sl_ui_write_text(w, "Import single character");
    sl_ui_write_open(w, "div", "ch-src-box", "rows");
    sl_ui_write_field(w, "ch-source", "Card or file", g_char_source);
    sl_ui_write_close(w);
    sl_ui_write_open(w, "div", "ch-src-btns", "btns");
    sl_ui_write_stop(w, "div", "ch-scan-btn", "btn primary", "");
    sl_ui_write_text(w, "Load Characters");
    sl_ui_write_close(w);
    if (g_character_count > 0) {
        sl_ui_write_open(w, "div", "ch-list-box", "box");
        sl_ui_write_open(w, "table", "ch-table", "t");
        sl_ui_write_leaf(w, "tr", "ch-head", nullptr);
        sl_ui_write_markup(w, "<th>Slot</th><th>Character</th><th>Details</th><th>Import to Slot A</th>");
        char id[32], val[16], label[16], cell[48];
        for (uint32_t i = 0; i < g_character_count; ++i) {
            const preburst_character_entry& ch = g_characters[i];
            std::snprintf(id, sizeof id, "ch-r%u", i);
            sl_ui_write_leaf(w, "tr", id, nullptr);
            std::snprintf(cell, sizeof cell, "<td class=\"n\">%u</td><td><b>", ch.slot + 1);
            sl_ui_write_markup(w, cell);
            sl_ui_write_text(w, ch.name);
            sl_ui_write_markup(w, "</b></td><td class=\"dim\">");
            sl_ui_write_text(w, ch.summary);
            sl_ui_write_markup(w, "</td><td><span class=\"btns\">");
            for (uint32_t dst = 0; dst < pso_playable_slots; ++dst) {
                std::snprintf(id, sizeof id, "ch-imp-%u-%u", ch.slot, dst);
                std::snprintf(val, sizeof val, "%u:%u", ch.slot, dst);
                std::snprintf(label, sizeof label, "Slot %u", dst + 1);
                sl_ui_write_inline_button(w, id, label, val, nullptr);
            }
            sl_ui_write_markup(w, "</span></td>");
        }
        sl_ui_write_close(w);
        sl_ui_write_close(w);
    }
    sl_ui_write_close(w);
}

void on_character_field(void*, const char* id, const char* text) {
    if (std::strcmp(id, "ch-source") == 0)
        std::snprintf(g_char_source, sizeof g_char_source, "%s", text ? text : "");
}

void on_character_act(void*, const char* id, const char* value) {
    if (std::strcmp(id, "ch-scan-btn") == 0) {
        default_char_source();
        refresh_characters();
        if (g_character_count == 0)
            (void)sl_ui_notify("No characters found in that source", 1);
        return;
    }
    if (std::strncmp(id, "ch-imp-", 7) == 0 && value) {
        const char* colon = std::strchr(value, ':');
        if (!colon)
            return;
        const uint32_t src_slot = static_cast<uint32_t>(std::strtoul(value, nullptr, 10));
        const uint32_t dst_slot = static_cast<uint32_t>(std::strtoul(colon + 1, nullptr, 10));
        char dst_card[64] = "card-a";
        char mounted[64] = {};
        if (sl_memcard_get_card(0, mounted, sizeof mounted) == SL_MEMCARD_READY && mounted[0])
            std::snprintf(dst_card, sizeof dst_card, "%s", mounted);
        const sl_result r = import_character(g_char_source, src_slot, dst_card, dst_slot);
        char msg[160];
        if (r == SL_OK)
            std::snprintf(msg, sizeof msg, "Imported character into %s slot %u", dst_card, dst_slot + 1);
        else
            std::snprintf(msg, sizeof msg, "Import failed: %s", sl_result_string(r));
        (void)sl_ui_notify(msg, r != SL_OK);
        refresh_characters();
    }
}

} // namespace

extern "C" uint32_t preburst_card_ui_list_characters(const char* source, preburst_character_entry* out,
                                                     uint32_t capacity) {
    return list_characters(source, out, capacity);
}

extern "C" sl_result preburst_card_ui_import_character(const char* src_source, uint32_t src_slot, const char* dst_card,
                                                       uint32_t dst_slot) {
    return import_character(src_source, src_slot, dst_card, dst_slot);
}

extern "C" void preburst_card_ui_register(uint32_t save_store_id) {
    if (!sl_ui_is_initialized() || !save_store_id)
        return;
    const sl_save_store store{save_store_id};
    g_store = store;
    (void)sl_memcard_ui_register(store);
    if (g_char_section.id) {
        (void)sl_ui_remove_page_section(g_char_section);
        g_char_section = sl_ui_section{0};
    }
    g_char_source[0] = '\0';
    g_character_count = 0;
    const sl_ui_page saves = sl_ui_find_page("Saves");
    if (saves.id) {
        sl_ui_section_desc desc{};
        desc.flags = SL_UI_SECTION_BEFORE;
        desc.order = 100;
        desc.write = write_character_section;
        desc.act = on_character_act;
        desc.field = on_character_field;
        (void)sl_ui_add_page_section(saves, &desc, &g_char_section);
    }
}

extern "C" void preburst_card_ui_unregister(void) {
    if (sl_ui_is_initialized()) {
        if (g_char_section.id)
            (void)sl_ui_remove_page_section(g_char_section);
        sl_memcard_ui_unregister();
    }
    g_char_section = sl_ui_section{0};
    g_char_source[0] = '\0';
    g_character_count = 0;
    g_store = sl_save_store{0};
}

#else

extern "C" void preburst_card_ui_register(uint32_t save_store_id) { (void)save_store_id; }
extern "C" void preburst_card_ui_unregister(void) {}

#endif
