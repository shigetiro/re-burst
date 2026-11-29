// SPDX-License-Identifier: GPL-3.0-or-later
// preburst_integrity: the game's integrity check (override/verify_game_file_integrity.cpp) on the importer's record
// (seam/integrity.c). First on a disc the test writes under the build tree, its seven movies as sparse files of the
// table's sizes and its record of the table's sizes and CRCs: the flag clear, then set by each change a player's disc
// could hold, a CRC, a size, a movie's length, a file the record lacks, and no record. Then on the package
// ./preburst import wrote, when there is one: the flag clear, though the package's converted files are not the
// console's in size or CRC, which it prints.
#include "types.h"
#include "pso/ui/frontend/OpeningMovie.h"

#include "preburst_import.hpp"
#include "preburst_seam.h"

#include <sonar/fs.h>
#include <sonar/sonar.h>

#include <cinttypes>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using preburst_import::integrity_files;

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_integrity.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

// The record as the importer writes it, from the table's console sizes and CRCs, with `changed` given `line`, or left
// out when `line` is empty.
std::string record(const char* changed = nullptr, const std::string& line = "") {
    std::string text = "# a comment, which the reader skips\n";
    for (const preburst_import::IntegrityFile& file : integrity_files) {
        char row[96];
        if (file.size > preburst_import::integrity_crc_limit)
            std::snprintf(row, sizeof row, "%s package -\n", file.file);
        else
            std::snprintf(row, sizeof row, "%s %" PRIu32 " %08" PRIx32 "\n", file.file, file.size, file.crc);
        if (changed != nullptr && std::string(changed) == file.file)
            text += line.empty() ? std::string() : line + "\n";
        else
            text += row;
    }
    return text;
}

void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
}

// The check's result and its flag, which must agree.
int verify() {
    game_files_modified_flag = -1;
    const s32 result = verify_game_file_integrity();
    CHECK(result == game_files_modified_flag);
    return result;
}

// The check on a disc of the table's files as the record and the movies' sizes give them.
void written_disc(const fs::path& dir) {
    const fs::path record_path = dir / "preburst" / "integrity.txt";
    for (const preburst_import::IntegrityFile& file : integrity_files)
        if (file.size > preburst_import::integrity_crc_limit) {
            write(dir / "files" / file.file, "");
            fs::resize_file(dir / "files" / file.file, file.size);
        }
    write(record_path, record());
    CHECK(verify() == 0);
    write(record_path, record("ItemPMT.prs", "ItemPMT.prs 15673 67f7cd64"));
    CHECK(verify() == 1);
    write(record_path, record("PlyLevelTbl.cpt", "PlyLevelTbl.cpt 11775 4a62f666"));
    CHECK(verify() == 1);
    write(record_path, record("itempt.gsl"));
    CHECK(verify() == 1);
    write(record_path, record("itemrt.gsl", "itemrt.gsl 258048 -"));
    CHECK(verify() == 1);
    write(record_path, record());
    fs::resize_file(dir / "files" / "ult04.sfd", 0x541001);
    CHECK(verify() == 1);
    fs::resize_file(dir / "files" / "ult04.sfd", 0x541000);
    CHECK(verify() == 0);
    fs::remove(record_path);
    CHECK(verify() == 1);
}

// The check on the package, whose converted files differ from the console's: the game's lines would set the flag.
void package(const char* path) {
    sl_mount_desc desc{};
    desc.name = "game";
    desc.host_path = path;
    desc.flags = SL_MOUNT_PACKAGE | SL_MOUNT_CASE_INSENSITIVE;
    desc.importer = preburst_import::importer_name;
    desc.importer_version = preburst_import::importer_version;
    sl_mount mount{};
    const sl_result mounted = sl_fs_mount(&desc, &mount);
    CHECK(mounted == SL_OK);
    if (mounted != SL_OK)
        return;
    size_t differ = 0;
    for (const preburst_import::IntegrityFile& file : integrity_files) {
        if (file.size > preburst_import::integrity_crc_limit)
            continue;
        sl_file_info info{};
        info.struct_size = sizeof info;
        const std::string name = std::string(PREBURST_INTEGRITY_FILES) + file.file;
        CHECK(sl_fs_stat(name.c_str(), &info) == SL_OK);
        std::vector<uint8_t> bytes(static_cast<size_t>(info.size));
        sl_file opened{};
        size_t read = 0;
        CHECK(sl_fs_open(name.c_str(), 0, &opened) == SL_OK);
        CHECK(sl_fs_read(opened, 0, bytes.data(), bytes.size(), &read) == SL_OK && read == bytes.size());
        CHECK(sl_fs_close(opened) == SL_OK);
        const uint32_t crc = preburst_import::integrity_crc(bytes.data(), bytes.size());
        std::printf("preburst_integrity: the package's %s is %" PRIu64 " bytes of CRC %08" PRIx32
                    ", the console's %" PRIu32 " of %08" PRIx32 "\n",
                    file.file, info.size, crc, file.size, file.crc);
        differ += info.size != file.size || crc != file.crc ? 1 : 0;
    }
    CHECK(differ != 0);
    CHECK(verify() == 0);
    std::printf("preburst_integrity: the package: %zu of the 4 files checked by CRC differ from the console's, and the "
                "check on the record clears the flag\n",
                differ);
    CHECK(sl_fs_unmount(mount) == SL_OK);
}

} // namespace

int preburst_check_integrity(const char* package_path) {
    sl_init_desc init{};
    init.log_level = SL_LOG_OFF;
    init.flags = SL_INIT_NO_LOG_FILE;
    CHECK(sl_init(&init) == SL_OK);
    sl_fs_desc fs_desc{};
    fs_desc.io_threads = 1;
    fs_desc.flags = SL_FS_INIT_NO_USER_MOUNT;
    CHECK(sl_fs_init(&fs_desc) == SL_OK);
    const fs::path dir = fs::path(PREBURST_INTEGRITY_DIR);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    if (failures == 0) {
        sl_mount_desc desc{};
        desc.name = "game";
        const std::string root = dir.string();
        desc.host_path = root.c_str();
        sl_mount mount{};
        CHECK(sl_fs_mount(&desc, &mount) == SL_OK);
        written_disc(dir);
        CHECK(sl_fs_unmount(mount) == SL_OK);
    }
    const bool have_package = fs::is_regular_file(package_path, ec);
    if (failures == 0 && have_package)
        package(package_path);
    else if (!have_package)
        std::printf("preburst_integrity: %s: no package, skipped its part\n", package_path);
    sl_fs_shutdown();
    sl_shutdown();
    fs::remove_all(dir, ec);
    if (failures != 0)
        std::printf("preburst_integrity: %d failed\n", failures);
    else
        std::printf("preburst_integrity: the written disc's record and its 6 changes%s\n",
                    have_package ? ", and the package's record" : "");
    return failures == 0 ? 0 : 1;
}
