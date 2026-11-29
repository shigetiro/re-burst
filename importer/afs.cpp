// SPDX-License-Identifier: GPL-3.0-or-later
// AFS archives of Ninja resources, read with sonarlib's formats/afs. The character maker's, plZsmpnj.afs, has its
// partition loaded at the boot (TCharaMaking.cpp:549-573); TChCrLoadAfs reads a member into a buffer of its sectors
// (TChCrLoadAfs.cpp:65-78), and load_preview_models reads its NJTL and then its NJCM from it with read_ninja_chunk
// (TChCrLoadReq.cpp:293-311). ADXF finds a member at the first member's sector plus the sectors of those before it,
// so the archive is written again packed, as the disc's tools wrote it. The items' models, ItemModel.afs, hold
// PRS-compressed members that ItemModelChunkLoader decompresses before it reads their chunks (TItemLoad.cpp:456-497).
#include "preburst_import.hpp"

#include <sonar/fmt/afs/afs.h>
#include <sonar/sonar.h>

#include <cstdint>
#include <utility>

namespace preburst_import {

namespace {

// An archive written again packed, each member converted by host_member, its layout and names kept.
template <typename HostMember>
bool host_afs_members(const uint8_t* file, size_t size, HostMember host_member, Bytes& out, std::string& error) {
    sl_afs_archive archive{};
    const sl_afs_result read = sl_afs_read(file, size, &archive);
    if (read != SL_AFS_OK) {
        error = std::string("the archive: ") + sl_afs_result_string(read);
        return false;
    }
    if (!archive.packed) {
        error = "members that are not packed, which ADXF reads from other sectors than the table's";
        return false;
    }
    std::vector<Bytes> members(archive.count);
    std::vector<sl_afs_name> names(archive.names != SL_AFS_NAMES_NONE ? archive.count : 0);
    std::vector<sl_afs_entry> entries(archive.count);
    for (uint32_t i = 0; i < archive.count; ++i) {
        sl_afs_member member{};
        sl_afs_get_member(file, &archive, i, &member);
        std::string why;
        if (!host_member(file + member.offset, member.size, members[i], why)) {
            error = "member " + std::to_string(i) + " " + why;
            return false;
        }
        entries[i].data = members[i].data();
        entries[i].size = members[i].size();
        if (!names.empty()) {
            sl_afs_get_name(file, &archive, i, &names[i]);
            entries[i].name = &names[i];
        }
    }
    sl_afs_layout layout{};
    layout.data_start = archive.data_start;
    layout.names = archive.names;
    size_t written = 0;
    sl_afs_result write = sl_afs_write_size(&layout, entries.data(), archive.count, &written);
    if (write == SL_AFS_OK) {
        out.resize(written);
        write = sl_afs_write(&layout, entries.data(), archive.count, out.data(), out.size(), &written);
    }
    if (write != SL_AFS_OK) {
        error = std::string("the host's archive: ") + sl_afs_result_string(write);
        return false;
    }
    return true;
}

// AfsFileLoader reads a member's whole sectors, ADXF_ReadNw(handle, size_sectors, ...), into
// item_load_compressed_work_buffer, new u8[0x6000] (TItemLoad.cpp:311, :346-349, :287-289).
constexpr size_t item_load_compressed_bytes = 0x6000;
constexpr size_t adxf_sector_bytes = 0x800;

} // namespace

bool host_afs_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_afs_members(
        file, size,
        [](const uint8_t* member, size_t member_size, Bytes& host, std::string& why) {
            NinjaChunks chunks;
            if (!host_ninja_chunks(member, member_size, member_size, SIZE_MAX, chunks, why))
                return false;
            host = std::move(chunks.data);
            return true;
        },
        out, error);
}

bool host_afs_prs_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    return host_afs_members(
        file, size,
        [](const uint8_t* member, size_t member_size, Bytes& host, std::string& why) {
            // ItemModelChunkLoader::on_loaded decompresses the member and reads chunks with read_ninja_chunk while
            // one starts before the decompressed size (TItemLoad.cpp:456-497). Its NMDM is a mag's motion, which
            // TItemEquipBase hands TItemMag (TItemEquipBase.cpp:57, TItemMag.cpp:1523-1525) and TItemMagSub draws
            // with packed rotation (TItemMagSub.cpp:259-263, :293-297); nothing else reads it.
            Bytes plain;
            NinjaChunks chunks;
            if (!prs_decode(member, member_size, plain, why) ||
                !host_ninja_chunks(plain.data(), plain.size(), plain.size(), SIZE_MAX, chunks, why,
                                   NinjaMotions::packed) ||
                !prs_encode(chunks.data.data(), chunks.data.size(), host, why))
                return false;
            const size_t sectors = (host.size() + adxf_sector_bytes - 1) / adxf_sector_bytes;
            if (sectors * adxf_sector_bytes > item_load_compressed_bytes) {
                why = "is " + std::to_string(host.size()) + " bytes compressed on the host, " +
                      std::to_string(sectors) + " sectors, past item_load_compressed_work_buffer's 0x6000";
                return false;
            }
            return true;
        },
        out, error);
}

sl_result convert_afs_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_afs_ninja(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

sl_result convert_afs_prs_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_afs_prs_ninja(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

} // namespace preburst_import
