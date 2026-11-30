// SPDX-License-Identifier: GPL-3.0-or-later
// The players' motions and the town NPCs': PlyMotionData.rlc, an RLC archive whose chunks are each an enciphered
// motion list of one entry, which the game uploads whole to ARAM at the boot and decodes chunk by chunk into a cell
// of 0x4000 bytes (TWindowSnapShot.cpp:28-36; PlayerActionProvider.cpp:54-99), and PlyMotionNpcTown.cpt, one
// enciphered motion list (TObjNpcBase.cpp:493). Each list is laid out for the host by host_motion_list (ninja.cpp)
// and enciphered again with its seed; the archive is written again with the host's chunks.
#include "preburst_import.hpp"

namespace preburst_import {

namespace {

size_t align(size_t value, size_t to) { return (value + to - 1) / to * to; }

// A list laid out for the host, enciphered again with the seed of the console's file.
bool host_enciphered_list(const uint8_t* file, size_t size, size_t most, Bytes& out, std::string& error) {
    Enciphered console;
    Bytes host;
    if (!decipher(file, size, Order::console, console, error) ||
        !host_motion_list(console.plain.data(), console.plain.size(), host, error))
        return false;
    if (host.size() > most) {
        error = "the host's list takes " + std::to_string(host.size()) + " bytes, more than the " +
                std::to_string(most) + " the game decodes it into";
        return false;
    }
    return encipher(host.data(), host.size(), console.seed, out, error);
}

} // namespace

bool read_rlc(const uint8_t* file, size_t size, Rlc& out, std::string& error) {
    out = Rlc{};
    if (size < rlc_header_size) {
        error = "shorter than an RLC's header of 32 bytes";
        return false;
    }
    std::memcpy(out.head, file, rlc_header_size);
    const uint32_t count = sl_load_be32(file + 0x10);
    const uint32_t directory = sl_load_be32(file + 0x14);
    if (directory < rlc_header_size || directory > size || (size - directory) / rlc_entry_size < count) {
        error = "a directory of " + std::to_string(count) + " chunks at " + std::to_string(directory) +
                ", outside the archive of " + std::to_string(size) + " bytes";
        return false;
    }
    const size_t directory_end = directory + size_t{count} * rlc_entry_size;
    size_t previous_end = directory_end;
    out.chunks.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* entry = file + directory + size_t{i} * rlc_entry_size;
        const uint32_t offset = sl_load_be32(entry);
        const uint32_t chunk_size = sl_load_be32(entry + 4);
        if (offset < previous_end || offset > size || size - offset < chunk_size) {
            error = "chunk " + std::to_string(i) + ", at " + std::to_string(offset) + " of " +
                    std::to_string(chunk_size) + " bytes, is outside the archive, in its directory or before the " +
                    "chunk before it";
            return false;
        }
        out.chunks.push_back({Bytes(file + offset, file + offset + chunk_size)});
        previous_end = size_t{offset} + chunk_size;
    }
    return true;
}

bool write_rlc(const Rlc& rlc, Bytes& out, std::string& error) {
    const uint32_t directory = sl_load_be32(rlc.head + 0x14);
    if (directory < rlc_header_size) {
        error = "a directory inside the header";
        return false;
    }
    const size_t directory_end = directory + rlc.chunks.size() * rlc_entry_size;
    size_t end = align(directory_end, rlc_alignment);
    for (const RlcChunk& chunk : rlc.chunks)
        end = align(end + chunk.data.size(), rlc_alignment);
    if (end > UINT32_MAX || rlc.chunks.size() > UINT32_MAX) {
        error = "an archive of " + std::to_string(end) + " bytes, past the directory's 32-bit words";
        return false;
    }
    out.assign(end, 0);
    std::memcpy(out.data(), rlc.head, rlc_header_size);
    sl_store_be32(out.data() + 0x10, static_cast<uint32_t>(rlc.chunks.size()));
    size_t at = align(directory_end, rlc_alignment);
    for (size_t i = 0; i < rlc.chunks.size(); ++i) {
        const Bytes& data = rlc.chunks[i].data;
        uint8_t* entry = out.data() + directory + i * rlc_entry_size;
        sl_store_be32(entry, static_cast<uint32_t>(at));
        sl_store_be32(entry + 4, static_cast<uint32_t>(data.size()));
        if (!data.empty())
            std::memcpy(out.data() + at, data.data(), data.size());
        at = align(at + data.size(), rlc_alignment);
    }
    return true;
}

bool host_rlc_motions(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    Rlc rlc;
    if (!read_rlc(file, size, rlc, error))
        return false;
    for (size_t i = 0; i < rlc.chunks.size(); ++i) {
        Bytes host;
        if (!host_enciphered_list(rlc.chunks[i].data.data(), rlc.chunks[i].data.size(), motion_cell_size, host,
                                  error)) {
            error = "chunk " + std::to_string(i) + ": " + error;
            return false;
        }
        rlc.chunks[i].data = std::move(host);
    }
    return write_rlc(rlc, out, error);
}

bool host_cpt_motions(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_enciphered_list(file, size, UINT32_MAX, out, error);
}

sl_result convert_rlc_motions(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_rlc_motions(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

sl_result convert_cpt_motions(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_cpt_motions(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

sl_result convert_rel_motions(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_motion_list(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

} // namespace preburst_import
