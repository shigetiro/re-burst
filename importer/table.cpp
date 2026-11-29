// SPDX-License-Identifier: GPL-3.0-or-later
// The tables of plain records, which the game reads in place: each record converted from the console's bytes by
// importer/preburst.schema's functions into the port's type, whose bytes the package holds.
#include "preburst_import.hpp"

#include "preburst.schema.h"

#include <memory>

namespace preburst_import {

sl_result convert_failed(void* user, sl_result result, const std::string& error) {
    if (user != nullptr)
        static_cast<ConvertContext*>(user)->error = error;
    return result;
}

// table.particle_param: a whole number of ParticleParam records, each converted; a file that ends inside a record is
// refused, as the game would read the record's missing bytes.
sl_result convert_particle_table(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    const size_t size = sizes[0];
    if (size % PREBURST_PARTICLEPARAM_CONSOLE_SIZE != 0)
        return convert_failed(user, SL_ERROR_IO,
                              std::to_string(size) + " bytes, not a whole number of 152-byte ParticleParam records");
    const uint8_t* in = static_cast<const uint8_t*>(inputs[0]);
    static_assert(sizeof(ParticleParam) == PREBURST_PARTICLEPARAM_CONSOLE_SIZE);
    for (size_t at = 0; at < size; at += PREBURST_PARTICLEPARAM_CONSOLE_SIZE) {
        ParticleParam record;
        preburst_ParticleParam_from_console(&record, in + at);
        const sl_result r = sl_import_write(out, &record, sizeof record);
        if (r != SL_OK)
            return r;
    }
    return SL_OK;
}

// table.screen_snapshot: a ScreenSnapshot's first bytes, as many as the disc's file holds, the rest zeros as
// load_data_buffers leaves them (TObjBoss2Tunnel_Snapshot.cpp:1061-1070); the package's file is as long as the
// disc's. A file longer than a ScreenSnapshot, which the game would not load, is refused.
sl_result convert_screen_snapshot(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    const size_t size = sizes[0];
    static_assert(sizeof(ScreenSnapshot) == PREBURST_SCREENSNAPSHOT_CONSOLE_SIZE);
    if (size > PREBURST_SCREENSNAPSHOT_CONSOLE_SIZE)
        return convert_failed(user, SL_ERROR_IO,
                              std::to_string(size) + " bytes, more than a ScreenSnapshot's " +
                                  std::to_string(PREBURST_SCREENSNAPSHOT_CONSOLE_SIZE) +
                                  ", which the game does not load");
    Bytes console(PREBURST_SCREENSNAPSHOT_CONSOLE_SIZE, 0);
    if (size != 0)
        std::memcpy(console.data(), inputs[0], size);
    const std::unique_ptr<ScreenSnapshot> snapshot(new ScreenSnapshot);
    preburst_ScreenSnapshot_from_console(snapshot.get(), console.data());
    return sl_import_write(out, snapshot.get(), size);
}

} // namespace preburst_import
