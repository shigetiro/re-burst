// SPDX-License-Identifier: GPL-3.0-or-later
// The player's disc for the tests that read it (preburst_adx_disc, preburst_prs_disc, preburst_ninja_disc): the first
// regular file in a folder that sonarlib's formats/disc reads as a GameCube image of GPOE8P, read in place.
#pragma once

#include <sonar/fmt/disc/disc.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace preburst_test {

class DiscImage {
  public:
    DiscImage() = default;
    DiscImage(const DiscImage&) = delete;
    DiscImage& operator=(const DiscImage&) = delete;
    ~DiscImage();

    // Opens the image in dir; false, with the reason in why, when the folder holds none.
    bool open(const char* dir, std::string& why);
    // The file at path, its bytes followed by padding zero bytes; false when the disc has no such file or the read
    // fails.
    bool read(const char* path, std::vector<uint8_t>& bytes, size_t padding = 0) const;
    // The paths of the disc's files, in the order of its file table.
    std::vector<std::string> files() const;

  private:
    static int read_host(void* user, uint64_t offset, void* buffer, size_t size);

    std::FILE* file_ = nullptr;
    sl_disc_source source_{};
    sl_disc* disc_ = nullptr;
};

// Whether a path matches a pattern of `*` and `?`, in ASCII case as the console's DVD library compared names.
bool path_matches(const char* pattern, const char* path);

} // namespace preburst_test
