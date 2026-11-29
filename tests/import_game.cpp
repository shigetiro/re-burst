// The game's code for the importer's tests (import_game.hpp), and the stand-ins for the functions of other units its
// integrity check calls: get_disc_file_size and load_disc_file (pso/system/ResourceFile.h) and safe_free
// (pso/system/memory.h).
#include "import_game.hpp"

#include "pso/system/ResourceFile.h"
#include "pso/system/SubtractiveRng.h"
#include "pso/system/memory.h"
#include "pso/ui/frontend/OpeningMovie.h"

#include <cstdlib>

// OpeningMovie.cpp:35, which no header declares.
extern FileIntegrityEntry file_integrity_table[11];

namespace {
const preburst_import_game::DiscReader* reader;
}

s32 get_disc_file_size(const char* filename) { return reader->size(reader->user, filename); }
u8* load_disc_file(const char* filename) { return reader->load(reader->user, filename); }
void safe_free(void* allocation) { std::free(allocation); }

namespace preburst_import_game {

void rng_samples(uint32_t seed, uint32_t* out, size_t count) {
    SubtractiveRng rng(seed);
    for (size_t i = 0; i < count; ++i)
        out[i] = rng.next();
}

void rng_xor(uint32_t seed, void* data, int32_t size) {
    SubtractiveRng rng(seed);
    rng.xor_buffer(data, size);
}

size_t integrity_row_count() { return sizeof file_integrity_table / sizeof file_integrity_table[0]; }

IntegrityRow integrity_row(size_t index) {
    const FileIntegrityEntry& row = file_integrity_table[index];
    return IntegrityRow{row.file, row.size, row.crc};
}

int32_t verify_integrity(const DiscReader& disc, int32_t* flag) {
    reader = &disc;
    game_files_modified_flag = -1;
    const int32_t result = verify_game_file_integrity();
    *flag = game_files_modified_flag;
    reader = nullptr;
    return result;
}

} // namespace preburst_import_game
