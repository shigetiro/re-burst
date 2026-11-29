// SPDX-License-Identifier: GPL-3.0-or-later
// The import: the disc checked, each of its files given the first row of the rules that matches it, and the package
// written. The package holds each copied or converted file at files/<path>, the disc's path as the source spells it,
// sys/boot.bin, and the integrity record, preburst/integrity.txt: the layout sonarlib's SDK kit's DVD reads a package
// in, files/ as the disc's root and sys/boot.bin's first 32 bytes as its ID (kits/dolphin_sdk/src/dvd.c).
#include "preburst_import.hpp"

#include <sonar/sonar.h>

#include <map>

namespace preburst_import {

namespace {

constexpr char disc_id[] = "GPOE8P";
constexpr uint8_t disc_revision = 2;
constexpr char integrity_recipe[] = "integrity";
constexpr uint32_t integrity_recipe_version = 1;
// The files checked against the release's SHA-1s besides the converted ones: the boot program, which the
// decompilation's main configuration matches (decomp/config/GPOE8P/config.yml), and the game's executable, which its
// psov3 configuration matches and the port's units are the code of (config/GPOE8P/psov3/config.yml).
const char* const executables[] = {"sys/main.dol", "PsoV3.dol"};
// A SHA-1 no file has, to learn an unknown file's own from sl_import_verify's result.
constexpr char no_sha1[] = "0000000000000000000000000000000000000000";

struct File {
    std::string path;
    uint64_t size;
    const Rule* rule;
};

std::string package_path(const std::string& disc_path) {
    return disc_path.rfind("sys/", 0) == 0 ? disc_path : "files/" + disc_path;
}

// The other half of a text pair: Text<Language>.pr2 and .pr3.
std::string partner(const std::string& path) {
    std::string other = path;
    char& last = other.back();
    last = last == '2' ? '3' : '2';
    return other;
}

class Import {
  public:
    Import(const Options& options) : o_(options), log_(options.log != nullptr ? options.log : stderr) {}

    Result run() {
        const sl_import_desc desc{o_.source, o_.package, o_.cache, importer_name, importer_version};
        sl_result r = sl_import_begin(&desc, &imp_);
        if (r != SL_OK) {
            std::fprintf(log_, "preburst-import: cannot read the disc at %s: %s\n", o_.source, sl_result_string(r));
            return result_;
        }
        if (check_disc() && list_files() && check_files())
            add_entries();
        if (failed_) {
            sl_import_abort(imp_);
            std::fprintf(log_, "preburst-import: nothing written\n");
            return result_;
        }
        r = sl_import_finish(imp_, &result_.stats);
        imp_ = nullptr;
        if (r != SL_OK) {
            std::fprintf(log_, "preburst-import: cannot write %s: %s\n", o_.package, sl_result_string(r));
            return result_;
        }
        summary();
        result_.ok = true;
        return result_;
    }

  private:
    // Prints "preburst-import: " and message, and fails the import.
    bool fail(const std::string& message) {
        std::fprintf(log_, "preburst-import: %s\n", message.c_str());
        failed_ = true;
        return false;
    }

    bool check_disc() {
        sl_import_source_info info;
        sl_import_get_source_info(imp_, &info);
        if (std::strcmp(info.id, disc_id) != 0 || info.disc_number != 0 || info.revision != disc_revision)
            return fail(std::string(o_.source) + " is the disc " + info.id + ", disc " +
                        std::to_string(info.disc_number) + ", revision " + std::to_string(info.revision) +
                        "; the importer reads GPOE8P, disc 0, revision 2 (Phantasy Star Online Episode I & II Plus, "
                        "USA)");
        return true;
    }

    bool list_files() {
        const uint32_t count = sl_import_source_count(imp_);
        files_.reserve(count);
        bool ok = true;
        for (uint32_t i = 0; i < count; ++i) {
            sl_import_file file;
            if (sl_import_source_file(imp_, i, &file) != SL_OK)
                return fail("cannot list the disc's file " + std::to_string(i));
            const Rule* rule = match(file.path);
            if (rule == nullptr)
                ok = fail(std::string("no rule matches ") + file.path + "; importer/rules.cpp has to give it one");
            files_.push_back(File{file.path, file.size, rule});
        }
        return ok;
    }

    bool present(const std::string& path) {
        uint32_t index = 0;
        return sl_import_source_find(imp_, path.c_str(), &index) == SL_OK;
    }

    // The executables and every file converted, against the release's SHA-1s; a file the release does not list is
    // checked against no_sha1, so the failure gives its own.
    bool check_files() {
        std::vector<std::string> paths;
        for (const char* path : executables) {
            if (!present(path))
                return fail(std::string("the disc has no ") + path + ", which every GPOE8P has");
            paths.push_back(path);
        }
        for (const File& file : files_) {
            if (file.rule->kind == Kind::convert)
                paths.push_back(file.path);
        }
        std::vector<sl_import_check> checks;
        checks.reserve(paths.size());
        for (const std::string& path : paths) {
            const ReleaseFile* release = find_release_file(path.c_str());
            checks.push_back(sl_import_check{
                path.c_str(), release != nullptr && !release->sha1.empty() ? release->sha1.c_str() : no_sha1});
        }
        std::vector<sl_import_check_result> results(checks.size());
        const sl_result r = sl_import_verify(imp_, checks.data(), static_cast<uint32_t>(checks.size()), results.data());
        if (r == SL_OK)
            return true;
        if (r != SL_ERROR_VERSION_MISMATCH && r != SL_ERROR_IO && r != SL_ERROR_NOT_FOUND)
            return fail(std::string("cannot check the disc's files: ") + sl_result_string(r));
        for (size_t i = 0; i < checks.size(); ++i) {
            const sl_import_check_result& got = results[i];
            if (got.result == SL_OK)
                continue;
            if (got.result != SL_ERROR_VERSION_MISMATCH) {
                fail("cannot read " + paths[i] + " from the disc: " + sl_result_string(got.result));
            } else if (std::strcmp(checks[i].sha1, no_sha1) == 0) {
                fail(paths[i] + ", SHA-1 " + got.sha1 +
                     ", is not a file of GPOE8P revision 2's, which the importer reads; it knows no such file");
            } else {
                fail(paths[i] + " has the SHA-1 " + got.sha1 + ", not " + checks[i].sha1 +
                     ", GPOE8P revision 2's, which the importer reads");
            }
        }
        return false;
    }

    void add_copy(const File& file) {
        const sl_import_input input{file.path.c_str(), 0, 0};
        const std::string path = package_path(file.path);
        const sl_result r = sl_import_add_copy(imp_, path.c_str(), &input);
        if (r != SL_OK) {
            fail("cannot copy " + file.path + ": " + sl_result_string(r));
            return;
        }
        ++result_.copied;
    }

    void add_convert(const File& file) {
        const Converter* converter = find_converter(file.rule->recipe);
        if (converter == nullptr) {
            fail(file.path + "'s recipe, " + file.rule->recipe + ", has no converter in importer/converters.cpp");
            return;
        }
        if (converter->convert == nullptr) {
            if (o_.leave_out_unconverted) {
                ++result_.unconverted;
                return;
            }
            fail(file.path + ": its converter, " + converter->recipe + ", is not written yet; it waits for " +
                 converter->waits_for + " (--leave-out-unconverted leaves such files out of the package)");
            return;
        }
        std::vector<std::string> paths{file.path};
        if (converter->inputs == Inputs::text_pair) {
            const std::string other = partner(file.path);
            if (!present(other)) {
                fail("the disc has " + file.path + " but not " + other + ", the other half of its text");
                return;
            }
            paths = file.path.back() == '2' ? std::vector<std::string>{file.path, other}
                                            : std::vector<std::string>{other, file.path};
        }
        ConvertContext context;
        uint32_t version = converter->version;
        if (converter->convert == convert_gsl) {
            if (!decide_members(file))
                return;
            context.archive = file.path;
            version = gsl_version(file.path.c_str());
        }
        if (lays_out_models(*converter))
            version = model_entry_version(version);
        std::vector<sl_import_input> inputs;
        for (const std::string& path : paths)
            inputs.push_back(sl_import_input{path.c_str(), 0, 0});
        const std::string path = package_path(file.path);
        ModelEntries models{converter, &context, file.path.c_str(), &result_.models, &result_.model_notes};
        const sl_import_entry entry{
            path.c_str(),        inputs.data(), static_cast<uint32_t>(inputs.size()), converter->recipe, version,
            convert_with_models, &models};
        const sl_result r = sl_import_add(imp_, &entry);
        if (r != SL_OK)
            fail("cannot convert " + file.path + " by " + converter->recipe + ": " +
                 (context.error.empty() ? std::string(sl_result_string(r)) : context.error));
    }

    // Each member of an archive whose members are converted one by one, as importer/members.txt lists them, decided
    // as convert_gsl decides it: a member whose converter is not written fails the import, as such a file does,
    // unless the import leaves such members out. The archive's SHA-1, which check_files checked, gives its members.
    bool decide_members(const File& archive) {
        const std::string prefix = archive.path + "/";
        unsigned members = 0;
        for (const ReleaseFile& member : release_members()) {
            if (member.path.compare(0, prefix.size(), prefix) != 0)
                continue;
            ++members;
            MemberFate fate;
            const Converter* converter = nullptr;
            std::string error;
            if (!decide_member(member.path, fate, converter, error))
                return fail(error);
            const Rule* rule = match(member.path.c_str());
            ++per_rule_[rule];
            if (o_.list)
                std::fprintf(log_, "%-7s %s%s%s\n", kind_name(rule->kind), member.path.c_str(),
                             rule->recipe != nullptr ? "  " : "", rule->recipe != nullptr ? rule->recipe : "");
            switch (fate) {
            case MemberFate::copied: ++result_.members_copied; break;
            case MemberFate::converted: ++result_.members_converted; break;
            case MemberFate::later: ++result_.members_later; break;
            case MemberFate::left: ++result_.members_left; break;
            case MemberFate::unconverted:
                if (!o_.leave_out_unconverted)
                    return fail(member.path + ": its converter, " + converter->recipe +
                                ", is not written yet; it waits for " + converter->waits_for +
                                " (--leave-out-unconverted leaves such members out of the archive)");
                ++result_.members_unconverted;
                break;
            }
        }
        if (members == 0)
            return fail(archive.path +
                        " is converted member by member, but importer/members.txt lists none of its members");
        return true;
    }

    // The integrity record, from the table's files the game checks the CRC of.
    void add_integrity() {
        std::vector<sl_import_input> inputs;
        for (const IntegrityFile& file : integrity_files) {
            if (file.size > integrity_crc_limit)
                continue;
            if (!present(file.file)) {
                fail(std::string("the disc has no ") + file.file + ", which the game's integrity check reads");
                return;
            }
            inputs.push_back(sl_import_input{file.file, 0, 0});
        }
        ConvertContext context;
        const sl_import_entry entry{integrity_path,
                                    inputs.data(),
                                    static_cast<uint32_t>(inputs.size()),
                                    integrity_recipe,
                                    integrity_recipe_version,
                                    convert_integrity,
                                    &context};
        const sl_result r = sl_import_add(imp_, &entry);
        if (r != SL_OK)
            fail(std::string("cannot write ") + integrity_path + ": " +
                 (context.error.empty() ? std::string(sl_result_string(r)) : context.error));
    }

    void add_entries() {
        for (const File& file : files_) {
            const Rule& rule = *file.rule;
            ++per_rule_[&rule];
            if (o_.list) {
                std::string what = rule.recipe != nullptr ? rule.recipe : "";
                if (rule.kind == Kind::later)
                    what = "step " + std::to_string(rule.later_step) + (rule.boot_bytes ? ", copied until then" : "");
                else if (rule.kind == Kind::leave)
                    what = rule.why;
                std::fprintf(log_, "%-7s %s%s%s\n", kind_name(rule.kind), file.path.c_str(), what.empty() ? "" : "  ",
                             what.c_str());
            }
            switch (rule.kind) {
            case Kind::copy: add_copy(file); break;
            case Kind::convert: add_convert(file); break;
            case Kind::later:
                if (rule.boot_bytes)
                    add_copy(file);
                else
                    ++result_.left_later;
                break;
            case Kind::leave: ++result_.left; break;
            }
        }
        add_integrity();
    }

    void summary() {
        const sl_import_stats& s = result_.stats;
        std::fprintf(log_, "preburst-import: wrote %s, %llu bytes: %u entries, %u converted, %u reused, %u copied\n",
                     o_.package, static_cast<unsigned long long>(s.package_size), s.entries, s.converted, s.reused,
                     result_.copied);
        std::fprintf(log_, "preburst-import: of the disc's %zu files, %u left for later steps and %u left out",
                     files_.size(), result_.left_later, result_.left);
        if (result_.unconverted != 0)
            std::fprintf(log_, "; %u left out for want of %s (--leave-out-unconverted)", result_.unconverted,
                         result_.unconverted == 1 ? "its converter" : "their converters");
        std::fprintf(log_, "\n");
        const unsigned members = result_.members_converted + result_.members_copied + result_.members_later +
                                 result_.members_left + result_.members_unconverted;
        if (members != 0) {
            std::fprintf(log_,
                         "preburst-import: of their archives' %u members, %u converted, %u copied, %u left for later "
                         "steps and %u left out",
                         members, result_.members_converted, result_.members_copied, result_.members_later,
                         result_.members_left);
            if (result_.members_unconverted != 0)
                std::fprintf(log_, "; %u left out for want of their converters (--leave-out-unconverted)",
                             result_.members_unconverted);
            std::fprintf(log_, "\n");
        }
        for (const auto& [recipe, t] : result_.models) {
            if (t.units == 0)
                continue; // a GSL's member that lays out none
            std::fprintf(log_,
                         "preburst-import: models of %s: %u units, %u trees and %u models alone, %u compiles, %u "
                         "models kept, %u failures\n",
                         recipe.c_str(), t.units, t.trees, t.singles, t.compiles, t.kept,
                         static_cast<unsigned>(t.failures.size()));
            for (const std::string& failure : t.failures)
                std::fprintf(log_, "  %s\n", failure.c_str());
        }
        for (const ModelNote& note : result_.model_notes)
            std::fprintf(log_, "preburst-import: %s: %u bad parameters, %u reads of unset vertex state\n",
                         note.what.c_str(), note.counts.bad_parameters, note.counts.unset_vertex_state);
        for (const Rule& rule : rules()) {
            const auto it = per_rule_.find(&rule);
            const unsigned n = it == per_rule_.end() ? 0 : it->second;
            std::string what = rule.recipe != nullptr ? rule.recipe : "";
            if (rule.kind == Kind::later)
                what = "step " + std::to_string(rule.later_step) + (rule.boot_bytes ? ", copied until then" : "");
            std::fprintf(log_, "  %5u  %-7s %-22s %s\n", n, kind_name(rule.kind), rule.pattern, what.c_str());
        }
    }

    const Options& o_;
    FILE* log_;
    sl_import* imp_ = nullptr;
    Result result_;
    std::vector<File> files_;
    std::map<const Rule*, unsigned> per_rule_;
    bool failed_ = false;
};

} // namespace

Result run_import(const Options& options) {
    if (options.source == nullptr || options.package == nullptr || options.cache == nullptr) {
        std::fprintf(options.log != nullptr ? options.log : stderr, "preburst-import: a source, package and cache\n");
        return Result{};
    }
    Import import(options);
    return import.run();
}

} // namespace preburst_import
