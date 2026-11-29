// SPDX-License-Identifier: GPL-3.0-or-later
// GSL archives, as open_gsl_archive and TGStream read them (pso/system/TGStream.cpp:208-268, :340-361): a header of
// six 2,048-byte sectors, the records of GslArchiveEntry (pso/system/GslArchive.h) up to the first whose name begins
// with a zero byte, then the members, each at the sector its record gives. The game finds a member by its name with
// strcmp (find_gsl_entry, :208), seeks to its sector and reads its file_size bytes in whole sectors; a record whose
// decoded_size is not 0 holds a PRS stream that gsSctLoadFile decodes (:171-180). It reads each record's fields
// natively, so the host's archive holds them in the host's order. The converter gsl decides each member by the first
// row of the rules that matches the archive's path, a '/' and the member's name, as the import decides a file.
#include "preburst_import.hpp"

#include <cstring>

namespace preburst_import {

namespace {

// The game's records are 0x30 bytes in the header's 0x3000; open_gsl_archive counts them up to the first of index
// below 0xFF whose name begins with 0, and finds none in a header that has no such record (TGStream.cpp:258-264).
constexpr size_t record_size = 0x30;
constexpr size_t first_sector = gsl_header_size / gsl_sector;

std::string member_name(const GslMember& member) {
    const void* end = std::memchr(member.name, 0, sizeof member.name);
    const size_t length = end != nullptr ? static_cast<const uint8_t*>(end) - member.name : sizeof member.name;
    return std::string(reinterpret_cast<const char*>(member.name), length);
}

void fnv(uint32_t& hash, const void* data, size_t size) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= p[i];
        hash *= 16777619u;
    }
}

void fnv(uint32_t& hash, const char* text) {
    fnv(hash, text != nullptr ? text : "", text != nullptr ? std::strlen(text) + 1 : 1);
}

void fnv(uint32_t& hash, uint32_t value) { fnv(hash, &value, sizeof value); }

} // namespace

bool read_gsl(const uint8_t* file, size_t size, Order order, Gsl& out, std::string& error) {
    out = Gsl{};
    if (size < gsl_header_size) {
        error = "shorter than a GSL's header of " + std::to_string(gsl_header_size) + " bytes";
        return false;
    }
    size_t count = 0;
    while (count < gsl_most_members + 1 && file[count * record_size] != 0)
        ++count;
    if (count > gsl_most_members) {
        error = "a header with no record that ends its list among its first " + std::to_string(gsl_most_members + 1) +
                ", which the game reads as no members";
        return false;
    }
    out.members.resize(count);
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* record = file + i * record_size;
        GslMember& member = out.members[i];
        std::memcpy(member.name, record, sizeof member.name);
        const auto sector = static_cast<int32_t>(load32(record + 0x20, order));
        const auto file_size = static_cast<int32_t>(load32(record + 0x24, order));
        member.decoded_size = static_cast<int32_t>(load32(record + 0x28, order));
        std::memcpy(member.pad_2C, record + 0x2C, sizeof member.pad_2C);
        if (sector < static_cast<int32_t>(first_sector) || file_size < 0 ||
            uint64_t(sector) * gsl_sector + uint64_t(file_size) > size) {
            error = "member " + std::to_string(i) + ", " + member_name(member) + ", at sector " +
                    std::to_string(sector) + " with " + std::to_string(file_size) +
                    " bytes, outside the archive's members of " + std::to_string(size) + " bytes";
            return false;
        }
        const uint8_t* data = file + size_t(sector) * gsl_sector;
        member.data.assign(data, data + file_size);
    }
    return true;
}

bool write_gsl(const Gsl& gsl, Order order, Bytes& out, std::string& error) {
    if (gsl.members.size() > gsl_most_members) {
        error = std::to_string(gsl.members.size()) + " members, more than the " + std::to_string(gsl_most_members) +
                " a GSL's header lists";
        return false;
    }
    out.assign(gsl_header_size, 0);
    for (size_t i = 0; i < gsl.members.size(); ++i) {
        const GslMember& member = gsl.members[i];
        if (member.name[0] == 0 || member.data.size() > INT32_MAX) {
            error = "member " + std::to_string(i) + " has no name or more bytes than a record's s32 holds";
            return false;
        }
        const size_t at = out.size();
        if (at / gsl_sector > INT32_MAX) {
            error = "member " + std::to_string(i) + " starts past the sectors a record's s32 holds";
            return false;
        }
        uint8_t* record = out.data() + i * record_size;
        std::memcpy(record, member.name, sizeof member.name);
        store32(record + 0x20, static_cast<uint32_t>(at / gsl_sector), order);
        store32(record + 0x24, static_cast<uint32_t>(member.data.size()), order);
        store32(record + 0x28, static_cast<uint32_t>(member.decoded_size), order);
        std::memcpy(record + 0x2C, member.pad_2C, sizeof member.pad_2C);
        out.insert(out.end(), member.data.begin(), member.data.end());
        out.resize((out.size() + gsl_sector - 1) / gsl_sector * gsl_sector, 0);
    }
    return true;
}

std::string gsl_member_path(const char* archive, const GslMember& member) {
    return std::string(archive) + "/" + member_name(member);
}

uint32_t gsl_version(const char* archive) {
    uint32_t hash = 2166136261u;
    fnv(hash, gsl_recipe_version);
    fnv(hash, archive);
    for (const Rule& rule : rules()) {
        fnv(hash, rule.pattern);
        fnv(hash, static_cast<uint32_t>(rule.kind));
        fnv(hash, rule.recipe);
        fnv(hash, static_cast<uint32_t>(rule.later_step));
        fnv(hash, static_cast<uint32_t>(rule.boot_bytes));
    }
    for (const Converter& converter : converters()) {
        fnv(hash, converter.recipe);
        fnv(hash, converter.version);
        fnv(hash, static_cast<uint32_t>(converter.convert != nullptr) | static_cast<uint32_t>(converter.host != nullptr)
                                                                            << 1);
    }
    return hash;
}

bool decide_member(const std::string& path, MemberFate& fate, const Converter*& converter, std::string& error) {
    converter = nullptr;
    const Rule* rule = match(path.c_str());
    if (rule == nullptr) {
        error = "no rule matches " + path + "; importer/rules.cpp has to give it one";
        return false;
    }
    switch (rule->kind) {
    case Kind::copy: fate = MemberFate::copied; return true;
    case Kind::later: fate = rule->boot_bytes ? MemberFate::copied : MemberFate::later; return true;
    case Kind::leave: fate = MemberFate::left; return true;
    case Kind::convert: break;
    }
    converter = find_converter(rule->recipe);
    if (converter == nullptr) {
        error = path + "'s recipe, " + rule->recipe + ", has no converter in importer/converters.cpp";
        return false;
    }
    if (converter->convert == nullptr) {
        fate = MemberFate::unconverted;
        return true;
    }
    if (converter->inputs != Inputs::file || converter->host == nullptr) {
        error = path + "'s recipe, " + rule->recipe + ", converts no member of an archive";
        return false;
    }
    fate = MemberFate::converted;
    return true;
}

bool host_gsl(const char* archive, const uint8_t* file, size_t size, Bytes& out, std::string& error) {
    Gsl console;
    if (!read_gsl(file, size, Order::console, console, error))
        return false;
    Gsl host;
    for (const GslMember& member : console.members) {
        const std::string path = gsl_member_path(archive, member);
        const ReleaseFile* release = find_release_member(path.c_str());
        if (release == nullptr || release->size != member.data.size()) {
            error =
                path + ", " + std::to_string(member.data.size()) + " bytes, is not a member importer/members.txt lists";
            return false;
        }
        if (member.decoded_size != 0) {
            error = path + " is PRS-compressed in the archive, which no member of the release is";
            return false;
        }
        MemberFate fate;
        const Converter* converter = nullptr;
        if (!decide_member(path, fate, converter, error))
            return false;
        if (fate == MemberFate::copied) {
            host.members.push_back(member);
        } else if (fate == MemberFate::converted) {
            GslMember converted = member;
            std::string why;
            // The member's models are its converter's (importer/models.cpp).
            if (ModelSink* sink = model_sink())
                sink->source(converter->recipe, path.c_str());
            if (!converter->host(member.data.data(), member.data.size(), converted.data, why)) {
                error = path + " by " + converter->recipe + ": " + why;
                return false;
            }
            host.members.push_back(std::move(converted));
        }
        // A member left for a later step or for want of its converter is not in the host's archive, as such a file
        // is not in the package: the game finds no member of its name.
    }
    return write_gsl(host, Order::host, out, error);
}

sl_result convert_gsl(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    if (user == nullptr || static_cast<ConvertContext*>(user)->archive.empty())
        return SL_ERROR_INVALID_ARGUMENT;
    Bytes host;
    std::string error;
    if (!host_gsl(static_cast<ConvertContext*>(user)->archive.c_str(), static_cast<const uint8_t*>(inputs[0]), sizes[0],
                  host, error))
        return convert_failed(user, SL_ERROR_IO, error);
    return sl_import_write(out, host.data(), host.size());
}

} // namespace preburst_import
