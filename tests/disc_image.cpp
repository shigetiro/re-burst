// SPDX-License-Identifier: GPL-3.0-or-later
#include "disc_image.hpp"

#include <cstring>
#include <filesystem>
#include <system_error>

#include <sys/types.h>

namespace preburst_test {

namespace {

const char* format_name(sl_disc_format format) {
    static const char* const names[] = {"unknown", "GCM", "Wii", "RVZ", "WIA", "GCZ", "CISO", "WBFS", "TGC"};
    return (unsigned)format < sizeof names / sizeof names[0] ? names[format] : "unknown";
}

char fold(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

} // namespace

DiscImage::~DiscImage() {
    if (disc_ != nullptr)
        sl_disc_close(disc_);
    if (file_ != nullptr)
        std::fclose(file_);
}

int DiscImage::read_host(void* user, uint64_t offset, void* buffer, size_t size) {
    std::FILE* f = static_cast<DiscImage*>(user)->file_;
#if defined(_WIN32)
    return _fseeki64(f, static_cast<long long>(offset), SEEK_SET) == 0 && std::fread(buffer, 1, size, f) == size;
#else
    return fseeko(f, (off_t)offset, SEEK_SET) == 0 && std::fread(buffer, 1, size, f) == size;
#endif
}

bool DiscImage::open(const char* dir, std::string& why) {
    namespace fs = std::filesystem;
    std::error_code ec;
    why = std::string("no GameCube image of GPOE8P in ") + dir;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        if (!it->is_regular_file(e))
            continue;
        const uintmax_t size = it->file_size(e);
        if (e || size < 0x440)
            continue;
        const std::string path = it->path().string();
        file_ = std::fopen(path.c_str(), "rb");
        if (file_ == nullptr)
            continue;
        source_.read = read_host;
        source_.user = this;
        source_.size = size;
        sl_disc_format format = SL_DISC_FORMAT_UNKNOWN;
        if (sl_disc_identify(&source_, &format) == SL_DISC_OK && format != SL_DISC_FORMAT_GCM) {
            why += "; " + path + " is a " + format_name(format) + " image, which formats/disc does not read";
        } else if (format == SL_DISC_FORMAT_GCM && sl_disc_open(&source_, &disc_) == SL_DISC_OK) {
            if (std::strcmp(sl_disc_get_info(disc_)->id, "GPOE8P") == 0)
                return true;
            sl_disc_close(disc_);
            disc_ = nullptr;
        }
        std::fclose(file_);
        file_ = nullptr;
    }
    return false;
}

bool DiscImage::read(const char* path, std::vector<uint8_t>& bytes, size_t padding) const {
    uint32_t index = 0;
    sl_disc_entry entry;
    if (disc_ == nullptr || sl_disc_find(disc_, path, &index) != SL_DISC_OK ||
        sl_disc_entry_get(disc_, index, &entry) != SL_DISC_OK || entry.is_directory != 0)
        return false;
    const size_t size = (size_t)entry.size;
    bytes.assign(size + padding, 0);
    size_t got = 0;
    return sl_disc_read_file(disc_, index, 0, bytes.data(), size, &got) == SL_DISC_OK && got == size;
}

std::vector<std::string> DiscImage::files() const {
    std::vector<std::string> paths;
    if (disc_ == nullptr)
        return paths;
    const uint32_t count = sl_disc_get_info(disc_)->entry_count;
    for (uint32_t i = 1; i < count; ++i) {
        sl_disc_entry entry;
        size_t length = 0;
        if (sl_disc_entry_get(disc_, i, &entry) != SL_DISC_OK || entry.is_directory != 0)
            continue;
        sl_disc_entry_path(disc_, i, nullptr, 0, &length);
        std::string path(length, '\0');
        if (sl_disc_entry_path(disc_, i, path.data(), length + 1, nullptr) == SL_DISC_OK)
            paths.push_back(path);
    }
    return paths;
}

bool path_matches(const char* pattern, const char* path) {
    for (; *pattern != '\0'; ++pattern, ++path) {
        if (*pattern == '*') {
            for (const char* rest = path;; ++rest) {
                if (path_matches(pattern + 1, rest))
                    return true;
                if (*rest == '\0' || *rest == '/')
                    return false;
            }
        }
        if (*path == '\0' || (*pattern != '?' && fold(*pattern) != fold(*path)) || (*pattern == '?' && *path == '/'))
            return false;
    }
    return *path == '\0';
}

} // namespace preburst_test
