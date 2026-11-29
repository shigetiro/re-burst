// SPDX-License-Identifier: GPL-3.0-or-later
// The release the importer supports: importer/disc.txt, which the build puts in the program as release_text
// (CMakeLists.txt). Each line is a path, its size in bytes, and its SHA-1 or "-"; a line that begins with '#' is a
// comment.
#include "preburst_import.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace preburst_import {

extern const char release_text[];

namespace {

std::vector<ReleaseFile> parse() {
    std::vector<ReleaseFile> files;
    const char* p = release_text;
    int line = 0;
    while (*p != '\0') {
        const char* end = std::strchr(p, '\n');
        if (end == nullptr)
            end = p + std::strlen(p);
        ++line;
        std::string text(p, end);
        p = *end == '\n' ? end + 1 : end;
        if (text.empty() || text[0] == '#')
            continue;
        const size_t a = text.find(' ');
        const size_t b = a == std::string::npos ? a : text.find(' ', a + 1);
        if (b == std::string::npos || text.find(' ', b + 1) != std::string::npos) {
            std::fprintf(stderr, "preburst-import: importer/disc.txt:%d: not a path, a size and a SHA-1\n", line);
            std::abort();
        }
        ReleaseFile file;
        file.path = text.substr(0, a);
        char* size_end = nullptr;
        const std::string size = text.substr(a + 1, b - a - 1);
        file.size = std::strtoull(size.c_str(), &size_end, 10);
        const std::string sha1 = text.substr(b + 1);
        if (size.empty() || *size_end != '\0' || (sha1 != "-" && sha1.size() != 40) ||
            (!files.empty() && !(files.back().path < file.path))) {
            std::fprintf(stderr, "preburst-import: importer/disc.txt:%d: a bad size or SHA-1, or out of order\n", line);
            std::abort();
        }
        if (sha1 != "-")
            file.sha1 = sha1;
        files.push_back(std::move(file));
    }
    return files;
}

} // namespace

const std::vector<ReleaseFile>& release_files() {
    static const std::vector<ReleaseFile> files = parse();
    return files;
}

const ReleaseFile* find_release_file(const char* path) {
    if (path == nullptr)
        return nullptr;
    const std::vector<ReleaseFile>& files = release_files();
    size_t lo = 0, hi = files.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const int c = std::strcmp(files[mid].path.c_str(), path);
        if (c == 0)
            return &files[mid];
        if (c < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return nullptr;
}

} // namespace preburst_import
