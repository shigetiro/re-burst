// SPDX-License-Identifier: GPL-3.0-or-later
// The integrity record, preburst/integrity.txt: what the game's integrity check (verify_game_file_integrity,
// pso/ui/frontend/OpeningMovie.cpp:56) would have found on the player's disc, for the port's check to compare with
// file_integrity_table as the game did (override/verify_game_file_integrity.cpp, through seam/integrity.c). The package
// holds the four files it checks by CRC converted, so the record keeps their console sizes and CRCs.
//
// The record is text: comment lines that begin with '#', then a line for each row of the table, in its order:
//   <file> <size> <crc>
// size is the file's console size in decimal, or "package" when the package's file of that name, files/<file>, is
// the console's bytes, whose size is the console's: the seven movies, which are copies, so the import reads none of
// them. crc is the CRC-32 the check computes, eight lower-case hexadecimal digits, for a file of at most 1,000,000
// bytes, and "-" for the others, which the check sizes only.
#include "preburst_import.hpp"

#include <cinttypes>

namespace preburst_import {

// file_integrity_table (OpeningMovie.cpp:35-47); preburst_import_rules checks it against the game's, linked into the
// test.
const IntegrityFile integrity_files[integrity_file_count] = {
    {"ending_normal.sfd", 0x75C7800, 0},
    {"psogc_j.sfd", 0x35FC7D8, 0},
    {"psogc_j2.sfd", 0x512229E, 0},
    {"ult01.sfd", 0x15FA000, 0},
    {"ult02.sfd", 0x1940000, 0},
    {"ult03.sfd", 0x1973000, 0},
    {"ult04.sfd", 0x541000, 0},
    {"ItemPMT.prs", 0x3D39, 0x67F7CD63},
    {"itemrt.gsl", 0x3F000, 0x55A2BDA0},
    {"itempt.gsl", 0xA3000, 0x976CE1D9},
    {"PlyLevelTbl.cpt", 0x2DFE, 0x4A62F666},
};

// OpeningMovie.cpp:73-85.
uint32_t integrity_crc(const uint8_t* data, size_t size) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t j = 0; j < size; ++j) {
        crc ^= uint32_t{data[j]} << 24;
        for (int k = 0; k < 8; ++k)
            crc = (crc & 0x80000000u) != 0 ? (crc << 1) ^ 0x04C11DB7u : crc << 1;
    }
    return ~crc;
}

// The inputs are the table's files of at most integrity_crc_limit bytes, in its order: whole, so each one's size is
// its console size and the key changes with its bytes. The others are the package's copies (see above).
sl_result convert_integrity(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    std::string text =
        "# What the game's integrity check (verify_game_file_integrity) would find on the disc:\n"
        "# file, console size or \"package\", and CRC-32 or \"-\" (preburst-import, importer/integrity.cpp).\n";
    size_t input = 0;
    for (const IntegrityFile& file : integrity_files) {
        char line[96];
        if (file.size > integrity_crc_limit) {
            std::snprintf(line, sizeof line, "%s package -\n", file.file);
        } else {
            const size_t size = sizes[input];
            const uint32_t crc = integrity_crc(static_cast<const uint8_t*>(inputs[input]), size);
            ++input;
            std::snprintf(line, sizeof line, "%s %zu %08" PRIx32 "\n", file.file, size, crc);
        }
        text += line;
    }
    (void)user;
    return sl_import_write(out, text.data(), text.size());
}

} // namespace preburst_import
