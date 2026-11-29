// The game's own code the importer's tests check it against (tests/import_game.cpp): SubtractiveRng, as the port
// overrides its xor_buffer, and OpeningMovie's integrity check and table, linked into preburst_import_test from
// preburst_import_units. In the host's plain types, so the tests' other files need none of the game's headers.
#pragma once

#include <cstddef>
#include <cstdint>

namespace preburst_import_game {

// count samples of SubtractiveRng(seed)'s next.
void rng_samples(uint32_t seed, uint32_t* out, size_t count);
// SubtractiveRng(seed).xor_buffer(data, size).
void rng_xor(uint32_t seed, void* data, int32_t size);

// The game's file_integrity_table.
struct IntegrityRow {
    const char* file;
    uint32_t size;
    uint32_t crc;
};
size_t integrity_row_count();
IntegrityRow integrity_row(size_t index);

// What verify_game_file_integrity reads a disc file through: get_disc_file_size and load_disc_file, whose buffer the
// game frees with safe_free, here std::free.
struct DiscReader {
    int32_t (*size)(void* user, const char* file);
    uint8_t* (*load)(void* user, const char* file); // std::malloc's; nullptr for none
    void* user;
};
// verify_game_file_integrity on reader's files: its result, and game_files_modified_flag into *flag.
int32_t verify_integrity(const DiscReader& reader, int32_t* flag);

} // namespace preburst_import_game
