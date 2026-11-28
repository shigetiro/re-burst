// SPDX-License-Identifier: GPL-3.0-or-later
// AFS archives of Ninja resources, read with sonarlib's formats/afs. The character maker's, plZsmpnj.afs, has its
// partition loaded at the boot (TCharaMaking.cpp:567, override/request_chara_making_archives.cpp); TChCrLoadAfs reads
// a member into a buffer of its sectors (TChCrLoadAfs.cpp:65-78), and load_preview_models reads its NJTL and then its
// NJCM from it with read_ninja_chunk (TChCrLoadReq.cpp:293-311). ADXF finds a member at the first member's sector
// plus the sectors of those before it, so the archive is written again packed, as the disc's tools wrote it.
#include "osp_import.hpp"

#include <sonar/fmt/afs/afs.h>
#include <sonar/sonar.h>

#include <cstdint>

namespace osp_import {

bool host_afs_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error) {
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
    std::vector<NinjaChunks> members(archive.count);
    std::vector<sl_afs_name> names(archive.names != SL_AFS_NAMES_NONE ? archive.count : 0);
    std::vector<sl_afs_entry> entries(archive.count);
    for (uint32_t i = 0; i < archive.count; ++i) {
        sl_afs_member member{};
        sl_afs_get_member(file, &archive, i, &member);
        std::string why;
        if (!host_ninja_chunks(file + member.offset, member.size, member.size, SIZE_MAX, members[i], why)) {
            error = "member " + std::to_string(i) + " " + why;
            return false;
        }
        entries[i].data = members[i].data.data();
        entries[i].size = members[i].data.size();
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

sl_result convert_afs_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    Bytes host;
    std::string error;
    if (!host_afs_ninja(static_cast<const uint8_t*>(inputs[0]), sizes[0], host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

} // namespace osp_import
