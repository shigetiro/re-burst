// SPDX-License-Identifier: GPL-3.0-or-later
// preburst-import's tests (CMakeLists.txt), one program in four modes:
//   units <work>          the rules' matching, the converters' registry, each converter and layer on inputs built
//                         here, the converters run through sonar::import on discs built here, and the import's refusals
//   rules                 the rules against the release's every file (importer/disc.txt), and the importer's integrity
//                         list against the game's file_integrity_table, linked in
//   cipher                the importer's cipher against the game's own SubtractiveRng, linked in
//   disc <source> <work>  the player's disc imported twice into packages in <work>, and the packages read back;
//                         exits 77 when <source> holds no image
// <work> is a directory in the build's tree, emptied at the start and removed when the mode passes.
#include "import_game.hpp"
#include "preburst_import.hpp"

#include <sonar/endian.h>
#include <sonar/fs.h>
#include <sonar/hash.h>
#include <sonar/sonar.h>

#include <algorithm>
#include <bit>
#include <cinttypes>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <utility>

namespace fs = std::filesystem;
using namespace preburst_import;

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("import_test.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)
// Checks x, and returns from the void function when it fails, as the checks after it would read what it guards.
#define REQUIRE(x)                                                                                                     \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            check(false, #x, __LINE__);                                                                                \
            return;                                                                                                    \
        }                                                                                                              \
    } while (0)
// The same, in a function that returns its mode's result.
#define REQUIRE_RET(x)                                                                                                 \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            check(false, #x, __LINE__);                                                                                \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (0)

// Prints a note for the check that follows, which says what failed.
void note(const std::string& text) { std::printf("  %s\n", text.c_str()); }

bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::string lower(std::string text) {
    for (char& c : text)
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    return text;
}

// size bytes that differ with seed, so no two inputs of a test are alike.
Bytes pattern(size_t size, uint32_t seed) {
    Bytes bytes(size);
    uint32_t x = seed * 2654435761u + 1;
    for (uint8_t& b : bytes) {
        x = x * 1103515245u + 12345u;
        b = static_cast<uint8_t>(x >> 16);
    }
    return bytes;
}

void write_file(const fs::path& path, const Bytes& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

Bytes read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string text_of(const Bytes& bytes) { return std::string(bytes.begin(), bytes.end()); }

// What a run of the import prints, in a file of the work directory.
class Log {
  public:
    explicit Log(const fs::path& path) : path_(path.string()), file_(std::fopen(path_.c_str(), "w")) {}
    ~Log() {
        if (file_ != nullptr)
            std::fclose(file_);
    }
    FILE* file() const { return file_; }
    std::string text() {
        std::fflush(file_);
        return text_of(read_file(path_));
    }

  private:
    std::string path_;
    FILE* file_;
};

// ---- Packages, read through sonarlib's file system as the port reads them ----

class Package {
  public:
    explicit Package(const fs::path& file) : name_("pkg" + std::to_string(++count_)), file_(file.string()) {
        sl_mount_desc desc{};
        desc.name = name_.c_str();
        desc.host_path = file_.c_str();
        desc.flags = SL_MOUNT_PACKAGE;
        desc.importer = importer_name;
        desc.importer_version = importer_version;
        result_ = sl_fs_mount(&desc, &mount_);
    }
    ~Package() {
        if (result_ == SL_OK)
            sl_fs_unmount(mount_);
    }
    sl_result result() const { return result_; }
    std::string virtual_path(const std::string& path) const { return name_ + ":" + path; }
    bool has(const std::string& path) const {
        sl_file_info info{};
        return sl_fs_stat(virtual_path(path).c_str(), &info) == SL_OK && info.is_directory == 0;
    }
    bool read(const std::string& path, Bytes& out) const {
        sl_file file;
        if (sl_fs_open(virtual_path(path).c_str(), 0, &file) != SL_OK)
            return false;
        uint64_t size = 0;
        size_t got = 0;
        bool ok = sl_fs_size(file, &size) == SL_OK;
        if (ok) {
            out.assign(static_cast<size_t>(size), 0);
            ok = sl_fs_read(file, 0, out.data(), out.size(), &got) == SL_OK && got == size;
        }
        sl_fs_close(file);
        return ok;
    }
    // The package's record of a path it leaves out (sl_fs_left_out): false when it has none.
    bool left_out(const std::string& path, Left& out) const {
        sl_fs_left_info info{};
        info.struct_size = sizeof info;
        if (sl_fs_left_out(virtual_path(path).c_str(), &info) != SL_OK)
            return false;
        out.kind = info.pending == 0    ? SL_IMPORT_LEFT_UNUSED
                   : info.deferred != 0 ? SL_IMPORT_LEFT_DEFERRED
                                        : SL_IMPORT_LEFT_PENDING;
        out.reason = info.reason;
        return true;
    }
    // Every file of the package, by its path.
    std::set<std::string> files() const {
        std::set<std::string> out;
        list("", out);
        return out;
    }

  private:
    struct Names {
        std::vector<std::pair<std::string, bool>> names;
        static int add(void* user, const char* name, int is_directory) {
            static_cast<Names*>(user)->names.emplace_back(name, is_directory != 0);
            return 0;
        }
    };
    void list(const std::string& dir, std::set<std::string>& out) const {
        Names names;
        if (sl_fs_list(virtual_path(dir).c_str(), &Names::add, &names) != SL_OK)
            return;
        for (const auto& [name, is_directory] : names.names) {
            const std::string path = dir.empty() ? name : dir + "/" + name;
            if (is_directory)
                list(path, out);
            else
                out.insert(path);
        }
    }

    static inline int count_ = 0;
    std::string name_;
    std::string file_;
    sl_mount mount_{};
    sl_result result_ = SL_ERROR_INVALID_ARGUMENT;
};

// The file system for the packages, its user directories in the work directory and not mounted.
bool start_fs(const fs::path& work) {
    static std::string root;
    root = (work / "user").string();
    sl_fs_desc desc{};
    desc.user_root = root.c_str();
    desc.flags = SL_FS_INIT_NO_USER_MOUNT;
    const sl_result r = sl_fs_init(&desc);
    if (r != SL_OK)
        std::printf("preburst_import_test: sl_fs_init: %s\n", sl_result_string(r));
    return r == SL_OK;
}

// ---- Discs built here: a directory in sl-disc's layout ----

// A GameCube disc header: the ID, the disc number, the version byte and the magic word at 0x1C that sonarlib's disc
// format knows a GameCube disc by.
Bytes boot_header(const char* id, uint8_t disc_number, uint8_t revision) {
    Bytes boot(0x440, 0);
    std::memcpy(boot.data(), id, std::strlen(id));
    boot[6] = disc_number;
    boot[7] = revision;
    sl_store_be32(boot.data() + 0x1C, 0xC2339F3Du);
    return boot;
}

using Files = std::vector<std::pair<std::string, Bytes>>;

// A disc at root with boot.bin's ID, disc number and revision, and files: "sys/..." in sys/, the others in files/.
fs::path make_disc(const fs::path& root, const char* id, uint8_t disc_number, uint8_t revision, const Files& files) {
    fs::remove_all(root);
    write_file(root / "sys/boot.bin", boot_header(id, disc_number, revision));
    for (const auto& [path, bytes] : files)
        write_file(path.rfind("sys/", 0) == 0 ? root / path : root / "files" / path, bytes);
    return root;
}

struct Converted {
    sl_result result = SL_ERROR_INVALID_ARGUMENT;
    std::string error; // the converter's, through its ConvertContext
    Bytes bytes;       // the entry, read back from the package
    Files derived;     // the package's other files, which the convert derived, read back
};

// One entry converted by convert from inputs, the files of a disc built here, through sonar::import into a package,
// and read back through the file system. With models, the convert is convert_with_models over that converter.
Converted convert_on_disc(const fs::path& work, const std::string& name, const Files& files,
                          const std::vector<std::string>& inputs, sl_import_convert_fn convert, const char* recipe,
                          const Converter* models = nullptr) {
    Converted out;
    const std::string disc = make_disc(work / (name + "-disc"), "GPOE8P", 0, 2, files).string();
    const std::string package = (work / (name + ".pkg")).string();
    const std::string cache = (work / (name + "-cache")).string();
    const sl_import_desc desc{disc.c_str(), package.c_str(), cache.c_str(), importer_name, importer_version};
    sl_import* imp = nullptr;
    out.result = sl_import_begin(&desc, &imp);
    if (out.result != SL_OK)
        return out;
    std::vector<sl_import_input> in;
    for (const std::string& path : inputs)
        in.push_back(sl_import_input{path.c_str(), 0, 0});
    ConvertContext context;
    std::vector<std::pair<std::string, ModelTally>> tallies;
    ModelEntries entries{models, &context, name.c_str(), &tallies, nullptr};
    const std::string entry_path = "out/" + name;
    const sl_import_entry entry{entry_path.c_str(),
                                in.data(),
                                static_cast<uint32_t>(in.size()),
                                recipe,
                                1,
                                models != nullptr ? convert_with_models : convert,
                                models != nullptr ? static_cast<void*>(&entries) : &context};
    out.result = sl_import_add(imp, &entry);
    out.error = context.error;
    if (out.result != SL_OK) {
        sl_import_abort(imp);
        return out;
    }
    out.result = sl_import_finish(imp, nullptr);
    if (out.result != SL_OK)
        return out;
    const Package read(package);
    if (read.result() != SL_OK || !read.read(entry_path, out.bytes))
        out.result = SL_ERROR_IO;
    for (const std::string& path : read.files()) {
        if (path == entry_path)
            continue;
        out.derived.emplace_back(path, Bytes{});
        if (!read.read(path, out.derived.back().second))
            out.result = SL_ERROR_IO;
    }
    return out;
}

// ---- The layouts, as the tests read them apart from the schema ----

constexpr bool host_little = std::endian::native == std::endian::little;

// A ParticleParam record as the host's type holds it: each 4-byte field, 0x10 to 0x78 and 0x7C to 0x88, in the host's
// order; the pads and the flags byte as they are.
Bytes particle_host(const uint8_t* console) {
    Bytes host(console, console + 0x98);
    for (size_t at = 0x10; at < 0x88; at += 4) {
        if (at != 0x78)
            store32(host.data() + at, load32(console + at, Order::console), Order::host);
    }
    return host;
}

// A ScreenSnapshot's first size bytes as the host's type holds them, from the console's first size bytes.
Bytes screen_host(const uint8_t* console, size_t size) {
    Bytes full(0x1818C, 0);
    if (size != 0)
        std::memcpy(full.data(), console, size);
    Bytes host = full;
    store32(host.data(), load32(full.data(), Order::console), Order::host);
    for (size_t at : {size_t{4}, size_t{6}, size_t{0x1800A}})
        store16(host.data() + at, load16(full.data() + at, Order::console), Order::host);
    for (size_t at = 0x1800C; at < 0x1806C; at += 4)
        store32(host.data() + at, load32(full.data() + at, Order::console), Order::host);
    host.resize(size);
    return host;
}

// ============================================================================================================== units

void glob_edges() {
    CHECK(glob_match("*.prs", "Logo_e.PRS"));
    CHECK(glob_match("Ask_n.dic", "ASK_N.DIC"));
    CHECK(!glob_match("Ask_n.dic", "Ask_n.dicx"));
    CHECK(!glob_match("Ask_n.dic", "Ask_n.di"));
    CHECK(glob_match("pl?tex.afs", "plAtex.afs"));
    CHECK(!glob_match("pl?tex.afs", "pltex.afs"));
    CHECK(!glob_match("pl?tex.afs", "plABtex.afs"));
    CHECK(!glob_match("a?b", "a/b"));
    CHECK(glob_match("*.adx", ".adx"));
    CHECK(glob_match("judgemes?_*.rel", "judgemesA_x_y.rel"));
    CHECK(!glob_match("judgemes?_*.rel", "judgemes_x.rel"));
    // `*` stays within one name.
    CHECK(!glob_match("*.gvm", "dir/a.gvm"));
    CHECK(!glob_match("a*b", "a/b"));
    CHECK(glob_match("sys/*", "sys/boot.bin"));
    CHECK(!glob_match("sys/*", "sys"));
    CHECK(!glob_match("sys/*", "sys/a/b"));
    // `**` is any number of whole names, none included, but alone at the end at least one.
    CHECK(glob_match("**/*.gvm", "a.gvm"));
    CHECK(glob_match("**/*.gvm", "dir/a.gvm"));
    CHECK(glob_match("**/*.GVM", "a/b/c.gvm"));
    CHECK(!glob_match("**/*.gvm", "a/b/c.gvmx"));
    CHECK(glob_match("browser/**", "browser/a.html"));
    CHECK(glob_match("browser/**", "browser/x/y/z"));
    CHECK(!glob_match("browser/**", "browser"));
    CHECK(!glob_match("browser/**", "browser/"));
    CHECK(!glob_match("browser/**", "browserx/a"));
    CHECK(glob_match("a/**/b", "a/b"));
    CHECK(glob_match("a/**/b", "a/x/y/b"));
    CHECK(!glob_match("a/**/b", "a/x/yb"));
    CHECK(glob_match("**", "a"));
    CHECK(glob_match("**", "a/b"));
    CHECK(!glob_match("**", ""));
    CHECK(!glob_match("", "a"));
    CHECK(glob_match("", ""));
    CHECK(!glob_match(nullptr, "a"));
    CHECK(!glob_match("a", nullptr));
}

void first_match() {
    const auto kind_of = [](const char* path) -> std::string {
        const Rule* rule = match(path);
        return rule != nullptr ? kind_name(rule->kind) : "none";
    };
    CHECK(kind_of("sys/boot.bin") == "copy");
    CHECK(kind_of("sys/main.dol") == "leave");
    CHECK(kind_of("sys/BI2.BIN") == "leave");
    CHECK(kind_of("switcher.prs") == "leave");
    CHECK(kind_of("SWITCHER.PRS") == "leave");
    CHECK(kind_of("ItemPMT.prs") == "convert");
    CHECK(kind_of("ChatSensor.prs") == "convert");
    CHECK(std::strcmp(match("CHATSENSOR.PRS")->recipe, "cpt.chat_sensor_table") == 0);
    CHECK(std::strcmp(match("fogentry.dat")->recipe, "table.fog_entry") == 0);
    CHECK(std::strcmp(match("WS_DATA_US.BIN")->recipe, "cpt.word_select_us") == 0);
    CHECK(std::strcmp(match("ws_data_de.bin")->recipe, match("ws_data_fr.bin")->recipe) == 0);
    CHECK(std::strcmp(match("bm_obj_city_board_normal.bml")->recipe, "bml.ninja") == 0);
    CHECK(std::strcmp(match("bm_ply_lock_on_cursor.bml")->recipe, "bml.ninja") == 0);
    CHECK(std::strcmp(match("fogentry_a.dat")->recipe, "table.fog_entry") == 0);
    CHECK(kind_of("symbolchatcolli.prs") == "copy" && kind_of("indinfo.dat") == "copy");
    CHECK(kind_of("lightentry.bin") == "copy" && kind_of("BattleParamEntry_lab_on.dat") == "copy");
    CHECK(kind_of("ItemMagMotion.dat") == "copy" && kind_of("ItemShieldEntry.dat") == "copy");
    CHECK(kind_of("Logo_e.prs") == "copy");
    CHECK(kind_of("movie.rel") == "leave");
    CHECK(kind_of("Quest/x/y.scc") == "leave");
    CHECK(kind_of("PsoV3.dol") == "leave");
    CHECK(kind_of("browser/x/y.html") == "leave");
    CHECK(std::strcmp(match("PlyMotionData.rlc")->recipe, "rlc.motion_list") == 0);
    CHECK(std::strcmp(match("PlyMotionNpcTown.cpt")->recipe, "cpt.motion_list") == 0);
    CHECK(kind_of("Scene/a/b.gvm") == "copy");
    REQUIRE(match("AdDrawLineTask.prs") != nullptr && match("AdDrawLineTask.prs")->recipe != nullptr);
    CHECK(std::strcmp(match("AdDrawLineTask.prs")->recipe, "prs-rel.draw_line_group") == 0);
    CHECK(std::strcmp(match("TextEnglish.pr2")->recipe, "text.pr2") == 0);
    CHECK(std::strcmp(match("textenglish.PR3")->recipe, "text.pr3") == 0);
    CHECK(std::strcmp(match("particleentrya07.dat")->recipe, "table.particle_param") == 0);
    CHECK(kind_of("map_city00d.dat") == "copy" && kind_of("map_forest01_00ad.dat") == "copy");
    CHECK(std::strcmp(match("SetDataTableOnUlti.rel")->recipe, "rel.set_data_table") == 0);
    // The maps' scene files by their suffix, the scenes with objects their root does not reach among them and the
    // online lobby's (E11), but the boss room's files no code names.
    CHECK(std::strcmp(match("Scene/map_forest02n.rel")->recipe, "rel.scene") == 0);
    CHECK(std::strcmp(match("Scene/map_jungle02_00nm.rel")->recipe, "rel.scene") == 0);
    CHECK(std::strcmp(match("Scene/map_cave01_00c.rel")->recipe, "rel.collision") == 0);
    CHECK(std::strcmp(match("Scene/map_labo00_00r.rel")->recipe, "rel.radar") == 0);
    CHECK(std::strcmp(match("Scene/map_forest02s.gj")->recipe, "ninja.chunks") == 0);
    CHECK(std::strcmp(match("Scene/map_lobby_01n.rel")->recipe, "rel.scene") == 0);
    CHECK(std::strcmp(match("Scene/map_soccer11c.rel")->recipe, "rel.collision") == 0);
    CHECK(std::strcmp(match("Scene/map_cave01_00n.rel")->recipe, "rel.scene") == 0);
    CHECK(std::strcmp(match("Scene/map_machine01_00nm.rel")->recipe, "rel.scene") == 0);
    CHECK(kind_of("Scene/map_jungle02_00n.rel") == "convert" && kind_of("Scene/map_vs02_00n.rel") == "convert");
    CHECK(kind_of("Scene/map_boss01swn.rel") == "leave" && kind_of("Scene/map_boss01n.rel") == "convert");
    // The rest of the files at the disc's root and in Quest/ by their readers.
    CHECK(std::strcmp(match("Bo01OpCam.rel")->recipe, "rel.camera_bank") == 0);
    CHECK(std::strcmp(match("npc_a00_data.rel")->recipe, "rel.njs_object") == 0);
    CHECK(std::strcmp(match("AdEnding.rel")->recipe, "rel.credit_lines") == 0);
    CHECK(std::strcmp(match("PlyEndingMotionData.rel")->recipe, "rel.motion_list") == 0);
    CHECK(kind_of("map_forest_e.bin") == "copy" && kind_of("map_boss05jme.dat") == "copy");
    CHECK(kind_of("Quest/quest01_e.bin") == "copy" && kind_of("quest01_j.dat") == "copy");
    CHECK(kind_of("npcplayerchar.dat") == "copy" && kind_of("gameshowchar.dat") == "leave");
    CHECK(kind_of("SET/map_lobby_01o.dat") == "copy" && kind_of("SET/vssver.scc") == "leave");
    CHECK(std::strcmp(match("bm_obj_lobby_main.bml")->recipe, "bml.ninja") == 0);
    // Pioneer 2's counters' files, each converted by its root's recipe (tests/game_items.cpp, preburst_counter_files).
    CHECK(std::strcmp(match("WeaponRandomVeryHard.rel")->recipe, "rel.weapon_random") == 0);
    CHECK(std::strcmp(match("armorrandom.rel")->recipe, "rel.armor_random") == 0);
    CHECK(std::strcmp(match("ToolRandom.rel")->recipe, "rel.tool_random") == 0);
    CHECK(std::strcmp(match("JudgeItem.rel")->recipe, "rel.judge_item") == 0);
    CHECK(std::strcmp(match("TextShopSpanish.rel")->recipe, "rel.text_shop") == 0);
    CHECK(kind_of("judgemes0_e.rel") == "leave" && kind_of("ShopMes_e.rel") == "leave");
    // No row names a file no reader reads: the import refuses it.
    CHECK(match("Scene/map_xyz.unknown") == nullptr);
    CHECK(match("xyz.rel") == nullptr);
    CHECK(match("") == nullptr);
    CHECK(match(nullptr) == nullptr);
    CHECK(std::strcmp(kind_name(Kind::convert), "convert") == 0);
    CHECK(std::strcmp(kind_name(Kind::copy), "copy") == 0);
    CHECK(std::strcmp(kind_name(Kind::later), "later") == 0);
    CHECK(std::strcmp(kind_name(Kind::leave), "leave") == 0);
}

// Each row's fields are those of its kind, and the registry has a converter for each recipe the rows name and none
// that no row names.
void rows_and_registry() {
    std::set<std::string> named;
    for (const Rule& rule : rules()) {
        CHECK(rule.pattern != nullptr && rule.why != nullptr);
        // Step 13 wrote the table; step 16 adds the character maker's archives, which it converts, the symbol chat's
        // presets, which it copies, and Pioneer 2's archives, whose members it converts, copies or leaves for later.
        CHECK(rule.step == 13 || rule.step == 16);
        CHECK((rule.kind == Kind::convert) == (rule.recipe != nullptr));
        CHECK((rule.kind == Kind::later) == (rule.later_step != 0));
        CHECK(!rule.boot_bytes || rule.kind == Kind::later);
        CHECK(!rule.ahead || (rule.kind == Kind::later && !rule.boot_bytes));
        if (rule.kind == Kind::later)
            CHECK(rule.later_step == 16);
        if (rule.kind == Kind::convert) {
            named.insert(rule.recipe);
            const Converter* converter = find_converter(rule.recipe);
            CHECK(converter != nullptr);
        }
    }
    // No row is left for later: the online lobby's, the last, are converted (E11).
    for (const Rule& rule : rules()) {
        if (rule.kind == Kind::later)
            std::fprintf(stderr, "import_test: %s is left for later\n", rule.pattern);
        CHECK(rule.kind != Kind::later);
    }
    std::set<std::string> recipes;
    for (const Converter& converter : converters()) {
        CHECK(recipes.insert(converter.recipe).second);
        CHECK(named.count(converter.recipe) == 1);
        CHECK(converter.version >= 1);
        CHECK((converter.convert == nullptr) == (converter.waits_for != nullptr));
        CHECK(find_converter(converter.recipe) == &converter);
    }
    CHECK(find_converter("text.pr4") == nullptr);
    CHECK(find_converter(nullptr) == nullptr);
    CHECK(find_converter("text.pr2")->inputs == Inputs::text_pair);
    CHECK(find_converter("text.pr3")->inputs == Inputs::text_pair);
    CHECK(find_converter("table.particle_param")->inputs == Inputs::file);
    // No converter waits for a later step: rel.njs_object lays out its trees, and step 17b compiles them.
    std::set<std::string> waiting;
    for (const Converter& converter : converters()) {
        if (converter.convert == nullptr)
            waiting.insert(converter.recipe);
    }
    CHECK(waiting.empty());
    CHECK(find_converter("rel.njs_object")->convert == convert_njs_object);
    CHECK(find_converter("ninja.chunks")->convert == convert_ninja_file);
    CHECK(find_converter("bml.ninja")->convert == convert_bml_ninja);
    CHECK(find_converter("bml-sector.ninja")->convert == convert_bml_sector_ninja);
    CHECK(find_converter("bml-dolphin.ninja")->convert == convert_bml_dolphin_ninja);
    CHECK(find_converter("rel.shape_samples")->convert == convert_shape_samples);
    CHECK(find_converter("afs.ninja")->convert == convert_afs_ninja);
    // A converter of files alone converts a GSL's members, by its host function.
    for (const char* recipe :
         {"bml.ninja", "bml-packed.ninja", "bml-dolphin.ninja", "bml-sector.ninja", "rel.shape_samples", "afs.ninja",
          "rel.scene", "rel.collision", "table.texture_animation", "table.room_visibility", "table.material_info",
          "rel.set_data_table", "rel.njs_object", "ninja.chunks", "cpt.chat_sensor_table", "table.fog_entry",
          "rel.camera_bank", "rel.credit_lines", "rel.motion_list"})
        CHECK(find_converter(recipe)->host != nullptr && find_converter(recipe)->inputs == Inputs::file);
    CHECK(find_converter("gsl")->convert == convert_gsl && find_converter("gsl")->host == nullptr);
}

void release_table() {
    const std::vector<ReleaseFile>& files = release_files();
    CHECK(files.size() == 3515);
    for (size_t i = 1; i < files.size(); ++i)
        CHECK(files[i - 1].path < files[i].path);
    const ReleaseFile* dol = find_release_file("PsoV3.dol");
    REQUIRE(dol != nullptr);
    CHECK(dol->sha1.size() == 40);
    CHECK(find_release_file("psov3.dol") == nullptr);
    CHECK(find_release_file("PsoV3.dolx") == nullptr);
    CHECK(find_release_file("") == nullptr);
    CHECK(find_release_file(nullptr) == nullptr);
    REQUIRE(find_release_file("ADVR.adx") != nullptr);
    CHECK(find_release_file("ADVR.adx")->sha1.empty());
    CHECK(find_release_file(files.front().path.c_str()) == &files.front());
    CHECK(find_release_file(files.back().path.c_str()) == &files.back());
}

void prs_layer() {
    for (size_t size : {size_t{0}, size_t{1}, size_t{7}, size_t{300}, size_t{70000}}) {
        Bytes plain = pattern(size, static_cast<uint32_t>(size));
        // Runs the encoder can copy, as the game's files have.
        for (size_t i = 64; i < plain.size(); ++i) {
            if (i % 97 < 40)
                plain[i] = plain[i - 64];
        }
        Bytes stream, back;
        std::string error;
        CHECK(prs_encode(plain.data(), plain.size(), stream, error));
        CHECK(prs_decode(stream.data(), stream.size(), back, error));
        CHECK(back == plain);
        // Bytes past the stream's end are ignored.
        stream.push_back(0xAB);
        CHECK(prs_decode(stream.data(), stream.size(), back, error) && back == plain);
    }
    Bytes stream, back;
    std::string error;
    const Bytes plain = pattern(1000, 3);
    CHECK(prs_encode(plain.data(), plain.size(), stream, error));
    CHECK(!prs_decode(stream.data(), stream.size() / 2, back, error));
    CHECK(contains(error, "does not decode"));
    error.clear();
    CHECK(!prs_decode(stream.data(), 0, back, error));
    CHECK(!error.empty());
}

void cipher_layer() {
    // xor_words: whole words, big-endian, the bytes past the last whole word left as they are.
    Bytes data = pattern(10, 1);
    const Bytes before = data;
    xor_words(data.data(), data.size(), 1234);
    Rng rng(1234);
    const uint32_t first = rng.next(), second = rng.next();
    CHECK(sl_load_be32(data.data()) == (sl_load_be32(before.data()) ^ first));
    CHECK(sl_load_be32(data.data() + 4) == (sl_load_be32(before.data() + 4) ^ second));
    CHECK(data[8] == before[8] && data[9] == before[9]);
    xor_words(data.data(), data.size(), 1234);
    CHECK(data == before);

    for (size_t size : {size_t{0}, size_t{1}, size_t{5}, size_t{4096}, size_t{11774}}) {
        const Bytes plain = pattern(size, 7 + static_cast<uint32_t>(size));
        for (uint32_t seed : {0u, 1u, 0x4A62F666u, 0xFFFFFFFFu}) {
            Bytes file;
            std::string error;
            REQUIRE(encipher(plain.data(), plain.size(), seed, file, error));
            CHECK(file.size() % 4 == 0);
            CHECK(load32(file.data(), Order::host) == size);
            CHECK(load32(file.data() + 4, Order::host) == seed);
            Enciphered back;
            CHECK(decipher(file.data(), file.size(), Order::host, back, error));
            CHECK(back.plain == plain && back.plain_size == size && back.seed == seed);
            // The console's file: the same stream with its header big-endian.
            Bytes console = file;
            sl_store_be32(console.data(), static_cast<uint32_t>(size));
            sl_store_be32(console.data() + 4, seed);
            Enciphered from_console;
            CHECK(decipher(console.data(), console.size(), Order::console, from_console, error));
            CHECK(from_console.plain == plain && from_console.seed == seed);
            // A file whose stream is not whole words, as the disc's are: the game deciphers the last word with the
            // bytes past the file's end, which follow the stream's end.
            Bytes stream;
            REQUIRE(prs_encode(plain.data(), plain.size(), stream, error));
            if (stream.size() % 4 != 0) {
                Bytes cut(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(cipher_header_size + stream.size()));
                Enciphered from_cut;
                CHECK(decipher(cut.data(), cut.size(), Order::host, from_cut, error) && from_cut.plain == plain);
            }
        }
    }
    Bytes file;
    std::string error;
    const Bytes plain = pattern(500, 9);
    REQUIRE(encipher(plain.data(), plain.size(), 77, file, error));
    Enciphered out;
    CHECK(!decipher(file.data(), 7, Order::host, out, error));
    CHECK(contains(error, "shorter than the cipher's header"));
    CHECK(!decipher(file.data(), 0, Order::host, out, error));
    // The header's size another than the stream's.
    Bytes wrong = file;
    store32(wrong.data(), 501, Order::host);
    CHECK(!decipher(wrong.data(), wrong.size(), Order::host, out, error));
    CHECK(contains(error, "decodes to 500 bytes, not the header's 501"));
    // A stream cut in half, and one deciphered with another seed.
    CHECK(!decipher(file.data(), cipher_header_size + (file.size() - cipher_header_size) / 2, Order::host, out, error));
    CHECK(contains(error, "does not decode"));
    wrong = file;
    store32(wrong.data() + 4, 78, Order::host);
    CHECK(!decipher(wrong.data(), wrong.size(), Order::host, out, error));
    // The header read in the other order: another size and seed.
    if (host_little)
        CHECK(!decipher(file.data(), file.size(), Order::console, out, error));
}

RelTrailer trailer_with_pads() {
    RelTrailer t{};
    for (size_t i = 0; i < sizeof t.pad_08; ++i)
        t.pad_08[i] = static_cast<uint8_t>(0x80 + i);
    for (size_t i = 0; i < sizeof t.pad_14; ++i)
        t.pad_14[i] = static_cast<uint8_t>(0x90 + i);
    return t;
}

void relocation_layer() {
    const Bytes data = pattern(37, 5);
    const std::vector<uint64_t> slots{0, 8, 32};
    const RelTrailer pads = trailer_with_pads();
    for (Order order : {Order::console, Order::host}) {
        Bytes file;
        std::string error;
        REQUIRE(write_inline(data.data(), data.size(), slots, 4, pads, order, file, error));
        // The data, the steps from byte 40, zeros to 64, the trailer.
        CHECK(file.size() == 96);
        CHECK(std::equal(data.begin(), data.end(), file.begin()));
        CHECK(file[37] == 0 && file[38] == 0 && file[39] == 0);
        CHECK(load16(file.data() + 40, order) == 0 && load16(file.data() + 42, order) == 2 &&
              load16(file.data() + 44, order) == 6);
        CHECK(std::all_of(file.begin() + 46, file.begin() + 64, [](uint8_t b) { return b == 0; }));
        CHECK(load32(file.data() + 64, order) == 40 && load32(file.data() + 68, order) == 3 &&
              load32(file.data() + 80, order) == 4);
        Relocatable rel;
        REQUIRE(read_inline(file.data(), file.size(), order, rel, error));
        CHECK(rel.slots == slots);
        CHECK(rel.trailer.root_offset == 4 && rel.trailer.reloc_offset == 40 && rel.trailer.reloc_count == 3);
        CHECK(std::memcmp(rel.trailer.pad_08, pads.pad_08, sizeof pads.pad_08) == 0);
        CHECK(std::memcmp(rel.trailer.pad_14, pads.pad_14, sizeof pads.pad_14) == 0);

        // The split form: the trailer, then the steps, for data held apart.
        Bytes table;
        RelTrailer console = pads;
        console.reloc_offset = 0x1234;
        REQUIRE(write_split(slots, 4, console, order, table, error));
        CHECK(table.size() == rel_trailer_size + 6);
        CHECK(load32(table.data(), order) == 0x1234);
        Relocatable split;
        REQUIRE(read_split(table.data(), table.size(), data.size(), order, split, error));
        CHECK(split.slots == slots && split.trailer.root_offset == 4 && split.trailer.reloc_offset == 0x1234);
        CHECK(!read_split(table.data(), table.size() - 1, data.size(), order, split, error));
        CHECK(contains(error, "shorter than its count of 3"));
        CHECK(!read_split(table.data(), 31, data.size(), order, split, error));
        CHECK(contains(error, "shorter than the relocation trailer"));
        // A slot past data of 35 bytes: slot 32's word ends at 36.
        CHECK(!read_split(table.data(), table.size(), 35, order, split, error));
        CHECK(contains(error, "relocation 2 is past the data, at byte 32"));
        // The root past the data.
        REQUIRE(write_split(slots, 36, console, order, table, error));
        CHECK(read_split(table.data(), table.size(), 37, order, split, error));
        CHECK(!read_split(table.data(), table.size(), 36, order, split, error));
        CHECK(contains(error, "the root, at byte 36, is past the data"));
    }

    // A host file's gaps: their table on a word after the steps, which the trailer's pad_14 names, in a file that is
    // otherwise the same; a file without gaps holds no table and its trailer the console's pads.
    for (Order order : {Order::console, Order::host}) {
        const std::vector<RelGap> gaps{{12, 4}, {17, 15}};
        Bytes file;
        Bytes plain;
        std::string error;
        REQUIRE(write_inline(data.data(), data.size(), slots, 4, RelTrailer{}, gaps, order, file, error));
        REQUIRE(write_inline(data.data(), data.size(), slots, 4, RelTrailer{}, order, plain, error));
        // The data, the steps from byte 40, the table from byte 48, the trailer at 64.
        CHECK(file.size() == 96 && plain.size() == 96);
        CHECK(std::equal(file.begin(), file.begin() + 46, plain.begin()));
        CHECK(load32(file.data() + 48, order) == 12 && load32(file.data() + 52, order) == 4 &&
              load32(file.data() + 56, order) == 17 && load32(file.data() + 60, order) == 15);
        CHECK(std::equal(file.begin() + 64, file.begin() + 84, plain.begin() + 64));
        CHECK(std::memcmp(file.data() + 84, rel_gap_mark, 4) == 0);
        CHECK(load32(file.data() + 88, order) == 48 && load32(file.data() + 92, order) == 2);
        CHECK(std::all_of(plain.begin() + 46, plain.begin() + 64, [](uint8_t b) { return b == 0; }));
        CHECK(std::all_of(plain.begin() + 84, plain.end(), [](uint8_t b) { return b == 0; }));
        Relocatable rel;
        REQUIRE(read_inline(file.data(), file.size(), order, rel, error));
        CHECK(rel.slots == slots && rel.trailer.root_offset == 4 && rel.gaps.size() == 2);
        if (rel.gaps.size() == 2)
            CHECK(rel.gaps[0].offset == 12 && rel.gaps[0].size == 4 && rel.gaps[1].offset == 17 &&
                  rel.gaps[1].size == 15);
        REQUIRE(read_inline(plain.data(), plain.size(), order, rel, error));
        CHECK(rel.slots == slots && rel.gaps.empty());
        // The gaps a file may not list: one that holds a byte of a slot, an empty one, one that touches the gap
        // before it or is not after it, one past the data; and none beside a console's trailer that holds bytes there.
        Bytes refused;
        CHECK(!write_inline(data.data(), data.size(), slots, 4, RelTrailer{}, {{9, 2}}, order, refused, error));
        CHECK(contains(error, "gap 0, at byte 9, holds a byte of the slot at byte 8"));
        CHECK(!write_inline(data.data(), data.size(), slots, 4, RelTrailer{}, {{12, 21}}, order, refused, error));
        CHECK(contains(error, "holds a byte of the slot at byte 32"));
        CHECK(!write_inline(data.data(), data.size(), slots, 4, RelTrailer{}, {{12, 0}}, order, refused, error));
        CHECK(contains(error, "is empty, past the data or not after the gap before it"));
        CHECK(
            !write_inline(data.data(), data.size(), slots, 4, RelTrailer{}, {{12, 4}, {16, 4}}, order, refused, error));
        CHECK(contains(error, "gap 1, 4 bytes at byte 16"));
        CHECK(
            !write_inline(data.data(), data.size(), slots, 4, RelTrailer{}, {{20, 4}, {12, 4}}, order, refused, error));
        CHECK(!write_inline(data.data(), data.size(), slots, 4, RelTrailer{}, {{36, 2}}, order, refused, error));
        CHECK(contains(error, "gap 0, 2 bytes at byte 36"));
        CHECK(write_inline(data.data(), data.size(), slots, 4, RelTrailer{}, {{36, 1}}, order, refused, error));
        CHECK(!write_inline(data.data(), data.size(), slots, 4, pads, gaps, order, refused, error));
        CHECK(contains(error, "the console's trailer holds bytes where the host's names its gaps"));
        // A table that is not between the steps and the trailer, or holds more gaps than lie there.
        Bytes bad = file;
        store32(bad.data() + 88, 44, order);
        CHECK(!read_inline(bad.data(), bad.size(), order, rel, error));
        CHECK(contains(error, "the table of 2 gaps at byte 44 is not between the relocation table and the trailer"));
        bad = file;
        store32(bad.data() + 88, 50, order);
        CHECK(!read_inline(bad.data(), bad.size(), order, rel, error));
        bad = file;
        store32(bad.data() + 92, 3, order);
        CHECK(!read_inline(bad.data(), bad.size(), order, rel, error));
        CHECK(contains(error, "the table of 3 gaps at byte 48"));
        bad = file;
        store32(bad.data() + 88, 68, order);
        CHECK(!read_inline(bad.data(), bad.size(), order, rel, error));
        // A table whose gap holds a slot.
        bad = file;
        store32(bad.data() + 48, 9, order);
        CHECK(!read_inline(bad.data(), bad.size(), order, rel, error));
        CHECK(contains(error, "holds a byte of the slot at byte 8"));
    }

    std::string error;
    Bytes out;
    // No slots: the data, padding and the trailer.
    REQUIRE(write_inline(data.data(), data.size(), {}, 0, RelTrailer{}, Order::console, out, error));
    CHECK(out.size() == 64 + rel_trailer_size);
    Relocatable none;
    CHECK(read_inline(out.data(), out.size(), Order::console, none, error) && none.slots.empty());
    // The first step may be 0, the data's first word; a later 0 would relocate a word twice.
    REQUIRE(write_steps({0, 4}, Order::console, out, error));
    CHECK(load16(out.data(), Order::console) == 0 && load16(out.data() + 2, Order::console) == 1);
    CHECK(!write_steps({0, 0}, Order::console, out, error));
    CHECK(contains(error, "slot 1 is not after the slot before it"));
    CHECK(!write_steps({8, 4}, Order::console, out, error));
    CHECK(!write_steps({6}, Order::console, out, error));
    CHECK(contains(error, "is not word-aligned"));
    CHECK(write_steps({0xFFFFull * 4}, Order::console, out, error));
    CHECK(!write_steps({0x10000ull * 4}, Order::console, out, error));
    CHECK(contains(error, "more than a step holds"));
    CHECK(!write_inline(data.data(), data.size(), {36}, 0, RelTrailer{}, Order::console, out, error));
    CHECK(contains(error, "a slot is past the data"));
    CHECK(!write_inline(data.data(), data.size(), {0}, 37, RelTrailer{}, Order::console, out, error));
    CHECK(contains(error, "the root is past the data"));

    // read_inline's refusals, on files built by hand: data of 16 bytes, the table at 16, the trailer at 32.
    const auto inline_file = [](std::vector<uint16_t> steps, uint32_t offset, uint32_t count, uint32_t root) {
        Bytes file(64, 0);
        for (size_t i = 0; i < steps.size(); ++i)
            sl_store_be16(file.data() + 16 + 2 * i, steps[i]);
        sl_store_be32(file.data() + 32, offset);
        sl_store_be32(file.data() + 36, count);
        sl_store_be32(file.data() + 48, root);
        return file;
    };
    Relocatable rel;
    Bytes file = inline_file({1, 2}, 16, 2, 8);
    CHECK(read_inline(file.data(), file.size(), Order::console, rel, error));
    CHECK((rel.slots == std::vector<uint64_t>{4, 12}));
    file = inline_file({1, 0}, 16, 2, 8);
    CHECK(!read_inline(file.data(), file.size(), Order::console, rel, error));
    CHECK(contains(error, "relocation 1 steps 0 words"));
    file = inline_file({1, 3}, 16, 2, 8);
    CHECK(!read_inline(file.data(), file.size(), Order::console, rel, error));
    CHECK(contains(error, "relocation 1 is past the data, at byte 16"));
    file = inline_file({1}, 16, 1, 16);
    CHECK(!read_inline(file.data(), file.size(), Order::console, rel, error));
    CHECK(contains(error, "the root, at byte 16, is past the data"));
    file = inline_file({}, 16, 9, 0);
    CHECK(!read_inline(file.data(), file.size(), Order::console, rel, error));
    CHECK(contains(error, "runs past the trailer"));
    file = inline_file({}, 0xFFFFFFFFu, 0xFFFFFFFFu, 0);
    CHECK(!read_inline(file.data(), file.size(), Order::console, rel, error));
    CHECK(!read_inline(file.data(), 31, Order::console, rel, error));
    CHECK(contains(error, "shorter than the relocation trailer"));
}

BmlMember member(const char* name, size_t size, uint32_t seed, size_t texture) {
    BmlMember m{};
    std::memcpy(m.name, name, std::strlen(name));
    m.pad24[1] = 0x24;
    m.pad30[3] = 0x30;
    m.data = pattern(size, seed);
    for (size_t i = 32; i < m.data.size(); ++i) {
        if (i % 50 < 20)
            m.data[i] = m.data[i - 32];
    }
    m.raw_size = static_cast<uint32_t>(size);
    m.texture = pattern(texture, seed + 100);
    return m;
}

bool same_members(const Bml& a, const Bml& b) {
    if (a.members.size() != b.members.size() || std::memcmp(a.head, b.head, sizeof a.head) != 0)
        return false;
    for (size_t i = 0; i < a.members.size(); ++i) {
        const BmlMember &x = a.members[i], &y = b.members[i];
        if (std::memcmp(x.name, y.name, sizeof x.name) != 0 || std::memcmp(x.pad24, y.pad24, sizeof x.pad24) != 0 ||
            std::memcmp(x.pad30, y.pad30, sizeof x.pad30) != 0 || x.data != y.data || x.texture != y.texture)
            return false;
    }
    return true;
}

void bml_layer() {
    for (Order order : {Order::console, Order::host}) {
        // A small, compressed archive: two models, the first with textures, and a motion.
        Bml bml{};
        bml.head[4] = 3;
        bml.head[8] = bml_compressed_prs;
        bml.head[9] = 1;
        bml.members = {member("model_a.nj", 3000, 1, 777), member("model_b.nj", 100, 2, 0),
                       member("motion.njm", 4000, 3, 0)};
        Bytes file;
        std::string error;
        REQUIRE(write_bml(bml, 2, order, file, error));
        CHECK(file.size() % 0x20 == 0);
        CHECK(std::memcmp(file.data(), bml.head, sizeof bml.head) == 0);
        // The first record: its sizes in the given order, the decompressed size in rawSize.
        CHECK(load32(file.data() + 0x40 + 0x28, order) == 3000);
        CHECK(load32(file.data() + 0x40 + 0x2C, order) == 777);
        CHECK(std::memcmp(file.data() + 0x40, "model_a.nj", 10) == 0);
        CHECK(file[0x40 + 0x25] == 0x24 && file[0x40 + 0x33] == 0x30);
        Bml back;
        REQUIRE(read_bml(file.data(), file.size(), 2, 1, BmlReader::constructor, order, back, error));
        CHECK(same_members(bml, back));
        CHECK(back.members[0].raw_size == 3000);
        // Read as motions only, the first model's textures go unread and the next member is read from them.
        Bml wrong;
        CHECK(!read_bml(file.data(), file.size(), 0, 3, BmlReader::constructor, order, wrong, error));

        // A large, uncompressed archive: members on 2,048-byte boundaries, rawSize kept as read.
        Bml plain{};
        plain.members = {member("a", 10, 4, 0), member("b", 3000, 5, 0)};
        plain.members[0].raw_size = 0x12345;
        REQUIRE(write_bml(plain, 1, order, file, error));
        CHECK(file.size() == 0x800 + 0x800 + 0x1000);
        CHECK(load32(file.data() + 0x40 + 0x20, order) == 10);
        CHECK(load32(file.data() + 0x40 + 0x28, order) == 0x12345);
        REQUIRE(read_bml(file.data(), file.size(), 1, 1, BmlReader::constructor, order, back, error));
        CHECK(same_members(plain, back));
        CHECK(back.members[0].raw_size == 0x12345);

        // Textures only on a small archive's model.
        Bml bad = bml;
        bad.members[2].texture = pattern(10, 1);
        CHECK(!write_bml(bad, 2, order, file, error));
        CHECK(contains(error, "member 2 has textures"));
        bad = plain;
        bad.members[0].texture = pattern(10, 1);
        CHECK(!write_bml(bad, 1, order, file, error));
        CHECK(!write_bml(plain, 3, order, file, error));
        CHECK(contains(error, "more models, 3, than members, 2"));
    }

    // LoadBmlExec's archive: each member in whole sectors whatever byte 9 says, and no textures among them.
    {
        Bml sectors{};
        sectors.head[8] = bml_compressed_prs;
        sectors.head[9] = 1;
        sectors.reader = BmlReader::sectors;
        sectors.members = {member("a.nj", 100, 8, 0), member("b.nj", 1000, 9, 0)};
        Bytes file;
        std::string error;
        REQUIRE(write_bml(sectors, 2, Order::host, file, error));
        CHECK(file.size() == 0x800 * 3);
        CHECK(load32(file.data() + 0x40 + 0x28, Order::host) == 100);
        Bml back;
        REQUIRE(read_bml(file.data(), file.size(), 2, 0, BmlReader::sectors, Order::host, back, error));
        CHECK(same_members(sectors, back));
        CHECK(back.reader == BmlReader::sectors &&
              back.members[1].size == load32(file.data() + 0x80 + 0x20, Order::host));
        // The constructor steps 32 bytes in a small archive, so it reads the second member from the first's padding.
        Bml wrong;
        CHECK(!read_bml(file.data(), file.size(), 2, 0, BmlReader::constructor, Order::host, wrong, error));
        Bml textured = sectors;
        textured.members[0].texture = pattern(10, 1);
        CHECK(!write_bml(textured, 2, Order::host, file, error));
        CHECK(contains(error, "member 0 has textures"));
        REQUIRE(write_bml(sectors, 2, Order::host, file, error));
        store32(file.data() + 0x40 + 0x2C, 64, Order::host);
        CHECK(!read_bml(file.data(), file.size(), 2, 0, BmlReader::sectors, Order::host, back, error));
        CHECK(contains(error, "member 0 gives a texSize of 64, but LoadBmlExec reads no textures"));
        // The header's count, and an archive too short to give it.
        sectors.head[7] = 2;
        REQUIRE(write_bml(sectors, 2, Order::host, file, error));
        CHECK(bml_count(file.data()) == 2);
        Bytes host;
        CHECK(!host_bml(file.data(), 7, BmlReader::sectors, host, error));
        CHECK(contains(error, "shorter than a BML header's count"));
    }

    // read_bml's refusals, on the console's order.
    Bml bml{};
    bml.head[8] = bml_compressed_prs;
    bml.head[9] = 1;
    bml.members = {member("m", 500, 6, 64), member("n", 300, 7, 0)};
    Bytes file;
    std::string error;
    REQUIRE(write_bml(bml, 1, Order::console, file, error));
    Bml out;
    CHECK(!read_bml(file.data(), 0x7FF, 1, 1, BmlReader::constructor, Order::console, out, error));
    CHECK(contains(error, "shorter than its header of 2048 bytes"));
    // 32 members and the head need two sectors.
    CHECK(bml_header_size(31) == 0x800 && bml_header_size(32) == 0x1000);
    CHECK(!read_bml(file.data(), file.size() - 0x20, 1, 1, BmlReader::constructor, Order::console, out, error));
    CHECK(contains(error, "runs past the archive's"));
    Bytes changed = file;
    sl_store_be32(changed.data() + 0x40 + 0x20, 0xFFFFFFFFu);
    CHECK(!read_bml(changed.data(), changed.size(), 1, 1, BmlReader::constructor, Order::console, out, error));
    CHECK(contains(error, "member 0's size is negative, -1"));
    changed = file;
    sl_store_be32(changed.data() + 0x40 + 0x2C, 0x80000000u);
    CHECK(!read_bml(changed.data(), changed.size(), 1, 1, BmlReader::constructor, Order::console, out, error));
    CHECK(contains(error, "member 0's texSize is negative"));
    changed = file;
    sl_store_be32(changed.data() + 0x40 + 0x28, 499);
    CHECK(!read_bml(changed.data(), changed.size(), 1, 1, BmlReader::constructor, Order::console, out, error));
    CHECK(contains(error, "member 0 decodes to 500 bytes, not its record's rawSize of 499"));
    changed = file;
    sl_store_be32(changed.data() + 0x40 + 0x2C, 0x100000);
    CHECK(!read_bml(changed.data(), changed.size(), 1, 1, BmlReader::constructor, Order::console, out, error));
    CHECK(contains(error, "member 0's textures"));
}

// A Ninja chunk of tag and body, big-endian as the console's tools wrote it, and its POF0 of slots after it.
Bytes ninja_chunk(const char tag[4], const Bytes& body, const std::vector<uint32_t>& slots) {
    Bytes out(tag, tag + 4);
    out.resize(8);
    sl_store_le32(out.data() + 4, static_cast<uint32_t>(body.size()));
    out.insert(out.end(), body.begin(), body.end());
    size_t size = 0;
    if (sl_ninja_pof0_write(slots.data(), static_cast<uint32_t>(slots.size()), nullptr, 0, &size) != SL_OK)
        return {};
    const size_t at = out.size();
    out.resize(at + size);
    if (sl_ninja_pof0_write(slots.data(), static_cast<uint32_t>(slots.size()), out.data() + at, size, &size) != SL_OK)
        return {};
    return out;
}

// host_ninja_chunks on two quirks of the disc's chunks. An NJTL of no textures whose pointer is its body's end, as
// fe_obj_monitor_dai.gj's GJTL holds (bm_obj_boss8_monitor.bml): the host's points at its own body's end. And a GJCM
// whose display list on 32 bytes has the tools' stale bytes before it, after the parameters before it, as
// fe_obj_sekigai4m_moto.gj's has (bm_obj_jungle_nokogiri.bml): the walk takes them as padding, and the display list's
// bytes reach the host; but stale bytes before no display list, or before an object in the slack, are refused.
void ninja_chunk_quirks() {
    std::string error;
    NinjaChunks out;
    {
        Bytes body(8, 0);
        sl_store_be32(body.data(), 8);
        const Bytes chunk = ninja_chunk("GJTL", body, {0});
        REQUIRE(!chunk.empty());
        CHECK(host_ninja_chunks(chunk.data(), chunk.size(), chunk.size(), SIZE_MAX, out, error, NinjaMotions::full));
        REQUIRE(out.chunks.size() == 1);
        const uint32_t host_size = sl_load_le32(out.data.data() + 4);
        uintptr_t textures = 0;
        std::memcpy(&textures, out.data.data() + 8, sizeof textures);
        // NJS_TEXLIST: the pointer, then the count, padded to the pointer's size.
        CHECK(host_size == 2 * sizeof(void*) && textures == host_size);
        CHECK(load32(out.data.data() + 8 + sizeof(void*), Order::host) == 0);
    }
    // A node (GinjaObject) whose model at 0x38 draws one record at 0x5C: its one parameter at params, and its display
    // list of 32 bytes at 0x80, GX_TRIANGLES of no vertices, then NOPs.
    const auto ginja = [](size_t size, uint32_t params) {
        Bytes body(size, 0);
        uint8_t* b = body.data();
        sl_store_be32(b + 0x04, 0x38); // ginja_model
        sl_store_be32(b + 0x40, 0x5C); // model.primary, of model.primary_count records
        sl_store_be16(b + 0x48, 1);
        sl_store_be32(b + 0x5C, params);
        sl_store_be32(b + 0x60, 1);
        sl_store_be32(b + 0x64, 0x80);
        sl_store_be32(b + 0x68, 0x20);
        b[params] = 2; // a GinjaParameter's kind, and its word at 4
        sl_store_be32(b + params + 4, 0x10101);
        b[0x80] = 0x90;
        return body;
    };
    const auto host = [&](const Bytes& body, const std::vector<uint32_t>& slots) {
        const Bytes chunk = ninja_chunk("GJCM", body, slots);
        return !chunk.empty() &&
               host_ninja_chunks(chunk.data(), chunk.size(), chunk.size(), SIZE_MAX, out, error, NinjaMotions::full);
    };
    const std::vector<uint32_t> slots = {0x04, 0x40, 0x5C, 0x64};
    // The parameter at 0x6C, then 74 0B 00 00 from 0x74, before the display list.
    Bytes body = ginja(0xA0, 0x6C);
    sl_store_be32(body.data() + 0x74, 0x740B0000);
    CHECK(host(body, slots));
    const uint8_t list[4] = {0x90, 0, 0, 0};
    CHECK(std::search(out.data.begin(), out.data.end(), list, list + 4) != out.data.end());
    // Stale bytes with no display list after them: here, after the last one.
    Bytes tail = body;
    tail.insert(tail.end(), {1, 0, 0, 0});
    CHECK(!host(tail, slots));
    CHECK(contains(error, "bytes no object covers that are not zero padding, at byte 0xA0"));
    // A second record, in the model's secondary list at 0xA0, whose parameter lies in the slack at 0x78: the bytes
    // before it are no padding once zeroed, and the walk refuses them.
    Bytes second = ginja(0xB0, 0x6C);
    uint8_t* b = second.data();
    sl_store_be32(b + 0x74, 0x740B0000);
    sl_store_be32(b + 0x44, 0xA0);
    sl_store_be16(b + 0x4A, 1);
    b[0x78] = 8;
    sl_store_be32(b + 0x7C, 3);
    sl_store_be32(b + 0xA0, 0x78);
    sl_store_be32(b + 0xA4, 1);
    sl_store_be32(b + 0xA8, 0x80);
    sl_store_be32(b + 0xAC, 0x20);
    CHECK(!host(second, {0x04, 0x40, 0x44, 0x5C, 0x64, 0xA0, 0xA8}));
    CHECK(contains(error, "bytes no object covers that are not zero padding, at byte 0x74"));
    // 7 bytes of vertex data from 0x6C, a stale byte at 0x73, and the parameter at 0x74, in the slack: zeroed, the
    // byte at 0x73 pads the parameter, which the slack would take, and the walk's objects refuse it. The model's
    // vertex arrays at 0xA0: one of stride 7 and one vertex, then the one of attribute 0xFF that ends them.
    Bytes vertices = ginja(0xC0, 0x74);
    b = vertices.data();
    sl_store_be32(b + 0x38, 0xA0);
    b[0x73] = 0x55;
    b[0xA0] = 9;
    b[0xA1] = 7;
    sl_store_be16(b + 0xA2, 1);
    sl_store_be32(b + 0xA8, 0x6C);
    sl_store_be32(b + 0xAC, 7);
    b[0xB0] = 0xFF;
    CHECK(!host(vertices, {0x04, 0x38, 0x40, 0x5C, 0x64, 0xA8}));
    CHECK(contains(error, "the slack before the display list at 0x80, from 0x73, holds bytes of the object at 0x74"));
}

// read_rlc and write_rlc on an archive built here: each chunk on 32 bytes, the file padded to 32, written back to the
// same bytes; and the refusals: a short header, a directory or a chunk outside the archive, chunks over each other.
void rlc_layer() {
    const std::vector<size_t> sizes{40, 0, 7, 64};
    Rlc rlc;
    std::memcpy(rlc.head, "RelChunkVer0.20", 16);
    sl_store_be32(rlc.head + 0x14, rlc_header_size);
    for (size_t i = 0; i < sizes.size(); ++i)
        rlc.chunks.push_back({pattern(sizes[i], 3 + static_cast<uint32_t>(i))});
    Bytes file;
    std::string error;
    REQUIRE(write_rlc(rlc, file, error));
    // The header, a directory of 4 entries to 0x40, then chunks at 0x40, 0x80, 0x80 and 0xA0, to 0xE0.
    CHECK(file.size() == 0xE0);
    CHECK(sl_load_be32(file.data() + 0x10) == 4 && sl_load_be32(file.data() + 0x14) == rlc_header_size);
    const uint32_t offsets[] = {0x40, 0x80, 0x80, 0xA0};
    for (size_t i = 0; i < sizes.size(); ++i) {
        CHECK(sl_load_be32(file.data() + rlc_header_size + i * rlc_entry_size) == offsets[i]);
        CHECK(sl_load_be32(file.data() + rlc_header_size + i * rlc_entry_size + 4) == sizes[i]);
    }
    Rlc back;
    REQUIRE(read_rlc(file.data(), file.size(), back, error));
    CHECK(std::memcmp(back.head, file.data(), rlc_header_size) == 0);
    REQUIRE(back.chunks.size() == rlc.chunks.size());
    for (size_t i = 0; i < sizes.size(); ++i)
        CHECK(back.chunks[i].data == rlc.chunks[i].data);
    Bytes again;
    REQUIRE(write_rlc(back, again, error));
    CHECK(again == file);

    CHECK(!read_rlc(file.data(), rlc_header_size - 1, back, error));
    CHECK(contains(error, "shorter than an RLC's header"));
    Bytes changed = file;
    sl_store_be32(changed.data() + 0x10, 100);
    CHECK(!read_rlc(changed.data(), changed.size(), back, error));
    CHECK(contains(error, "a directory of 100 chunks"));
    changed = file;
    sl_store_be32(changed.data() + 0x14, 8);
    CHECK(!read_rlc(changed.data(), changed.size(), back, error));
    CHECK(contains(error, "outside the archive"));
    changed = file;
    sl_store_be32(changed.data() + rlc_header_size + 3 * rlc_entry_size + 4, 0x61);
    CHECK(!read_rlc(changed.data(), changed.size(), back, error));
    CHECK(contains(error, "chunk 3, at 160 of 97 bytes"));
    changed = file;
    sl_store_be32(changed.data() + rlc_header_size + 2 * rlc_entry_size, 0x50);
    CHECK(!read_rlc(changed.data(), changed.size(), back, error));
    CHECK(contains(error, "chunk 2, at 80"));
    changed = file;
    sl_store_be32(changed.data() + rlc_header_size, 0x20);
    CHECK(!read_rlc(changed.data(), changed.size(), back, error));
    CHECK(contains(error, "chunk 0, at 32"));
    Rlc inside = rlc;
    sl_store_be32(inside.head + 0x14, 0x10);
    CHECK(!write_rlc(inside, again, error));
    CHECK(contains(error, "a directory inside the header"));
}

// A convert that reports its input to the thread's sink as a unit the walk laid out no model in, twice, as an archive
// may hold one unit twice, and writes the input.
sl_result report_units(void*, const void* const* inputs, const size_t* sizes, sl_import_output* out) {
    const uint8_t* data = static_cast<const uint8_t*>(inputs[0]);
    const Bytes host(data, data + sizes[0]);
    const std::vector<uint32_t> slots;
    const std::vector<sl_schema_walk_object> objects;
    if (ModelSink* sink = model_sink())
        for (int i = 0; i < 2; ++i)
            sink->unit(ModelUnit{UnitKind::rel, data, sizes[0], &slots, &objects, &host});
    return sl_import_write(out, data, sizes[0]);
}

// convert_with_models: a model converter's unit as its entry, a store of that unit at its hash's path, written once
// for the unit reported twice, though it has no compiles; and a converter lays_out_models does not name, refused for
// the unit it reports.
void convert_with_models_entries(const fs::path& work) {
    const Bytes unit = pattern(24, 5);
    const Converter listed{"rel.njs_object", 1, report_units, Inputs::file, nullptr, nullptr};
    CHECK(lays_out_models(listed));
    Converted got =
        convert_on_disc(work, "models", {{"unit.rel", unit}}, {"unit.rel"}, report_units, listed.recipe, &listed);
    CHECK(got.result == SL_OK && got.bytes == unit);
    CHECK(got.derived.size() == 1);
    if (got.derived.size() == 1) {
        const auto& [path, bytes] = got.derived.front();
        CHECK(path == model_entry_path(sl_hash_xxh3(unit.data(), unit.size(), 0)));
        CHECK(path.size() == std::string("preburst/models/").size() + 16);
        ModelStore store;
        std::string error;
        CHECK(read_model_store(bytes.data(), bytes.size(), store, error));
        CHECK(store.units.size() == 1 && store.compiles.empty() && store.models.empty());
        if (store.units.size() == 1)
            CHECK(store.units[0].size == unit.size() && store.units[0].kind == UnitKind::rel &&
                  store.units[0].cls == SL_DRAW_CLASS_UNKNOWN);
        CHECK(store.compile_version == sl_ninja_compile_version() && store.pointer_size == sizeof(void*));
    }
    // The unit of a file the classes name takes the file's class (step 17f): Effect_nt.rel's models are effects.
    got = convert_on_disc(work, "Effect_nt.rel", {{"unit.rel", unit}}, {"unit.rel"}, report_units, listed.recipe,
                          &listed);
    CHECK(got.result == SL_OK && got.derived.size() == 1);
    if (got.derived.size() == 1) {
        ModelStore store;
        std::string error;
        const Bytes& bytes = got.derived.front().second;
        CHECK(read_model_store(bytes.data(), bytes.size(), store, error));
        CHECK(store.units.size() == 1 && store.units[0].cls == SL_DRAW_CLASS_EFFECT);
    }
    const Converter unlisted{"test.reports_units", 1, report_units, Inputs::file, nullptr, nullptr};
    CHECK(!lays_out_models(unlisted));
    got =
        convert_on_disc(work, "unlisted", {{"unit.rel", unit}}, {"unit.rel"}, report_units, unlisted.recipe, &unlisted);
    CHECK(got.result == SL_ERROR_INVALID_ARGUMENT && contains(got.error, "lays_out_models"));
    CHECK(model_entry_version(1) != 1 && model_entry_version(1) != model_entry_version(2));
}

// The table converters, through sonar::import on a disc built here, and their refusals.
void table_converters(const fs::path& work) {
    const size_t record = 0x98;
    Bytes particles = pattern(3 * record, 11);
    Converted got = convert_on_disc(work, "particles", {{"particleentry.dat", particles}}, {"particleentry.dat"},
                                    convert_particle_table, "table.particle_param");
    REQUIRE(got.result == SL_OK);
    REQUIRE(got.bytes.size() == particles.size());
    for (size_t at = 0; at < particles.size(); at += record) {
        const Bytes want = particle_host(particles.data() + at);
        CHECK(std::equal(want.begin(), want.end(), got.bytes.begin() + static_cast<std::ptrdiff_t>(at)));
    }
    if (host_little)
        CHECK(got.bytes[0x10] == particles[0x13] && got.bytes[0x88] == particles[0x88]);

    got = convert_on_disc(work, "particles-empty", {{"particleentrya00.dat", {}}}, {"particleentrya00.dat"},
                          convert_particle_table, "table.particle_param");
    CHECK(got.result == SL_OK && got.bytes.empty());
    got = convert_on_disc(work, "particles-short", {{"particleentrya01.dat", pattern(record + 1, 2)}},
                          {"particleentrya01.dat"}, convert_particle_table, "table.particle_param");
    CHECK(got.result == SL_ERROR_IO);
    CHECK(contains(got.error, "153 bytes, not a whole number of 152-byte ParticleParam records"));

    // screen.bin: as long as the disc's, up to a whole ScreenSnapshot.
    for (size_t size : {size_t{0x1800C}, size_t{6}, size_t{0}, size_t{0x1818C}}) {
        const Bytes screen = pattern(size, 12);
        got = convert_on_disc(work, "screen", {{"screen.bin", screen}}, {"screen.bin"}, convert_screen_snapshot,
                              "table.screen_snapshot");
        CHECK(got.result == SL_OK);
        CHECK(got.bytes == screen_host(screen.data(), size));
    }
    got = convert_on_disc(work, "screen-long", {{"screen.bin", pattern(0x1818D, 13)}}, {"screen.bin"},
                          convert_screen_snapshot, "table.screen_snapshot");
    CHECK(got.result == SL_ERROR_IO);
    CHECK(contains(got.error, "98701 bytes, more than a ScreenSnapshot's 98700"));

    // Without a context the refusal is the result alone.
    const Bytes odd = pattern(5, 1);
    const void* inputs[] = {odd.data()};
    const size_t sizes[] = {odd.size()};
    CHECK(convert_particle_table(nullptr, inputs, sizes, nullptr) == SL_ERROR_IO);
    const Bytes long_screen(0x1818D, 0);
    const void* screen_inputs[] = {long_screen.data()};
    const size_t screen_sizes[] = {long_screen.size()};
    CHECK(convert_screen_snapshot(nullptr, screen_inputs, screen_sizes, nullptr) == SL_ERROR_IO);
    ConvertContext context;
    CHECK(convert_failed(&context, SL_ERROR_IO, "why") == SL_ERROR_IO && context.error == "why");
    CHECK(convert_failed(nullptr, SL_ERROR_NOT_FOUND, "why") == SL_ERROR_NOT_FOUND);
}

// ---- The relocatable trees (walk.cpp) ----

// The console's form of an enciphered file: encipher's, its header in the console's order.
Bytes console_enciphered(const Bytes& plain, uint32_t seed) {
    Bytes file;
    std::string error;
    CHECK(encipher(plain.data(), plain.size(), seed, file, error));
    if (file.size() >= cipher_header_size) {
        store32(file.data(), static_cast<uint32_t>(plain.size()), Order::console);
        store32(file.data() + 4, seed, Order::console);
    }
    return file;
}

// A pointer of a converted tree: the pointer-wide offset at byte at of data, in the host's order, as the port's
// relocators read it before they add the base.
uint64_t host_pointer(const Bytes& data, uint64_t at) {
    if (at + sizeof(void*) > data.size())
        return UINT64_MAX;
    if constexpr (sizeof(void*) == 8) {
        uint64_t value;
        std::memcpy(&value, data.data() + at, sizeof value);
        return value;
    } else {
        uint32_t value;
        std::memcpy(&value, data.data() + at, sizeof value);
        return value;
    }
}

constexpr uint64_t pointer_size = sizeof(void*);

// Whether slots lists a pointer at byte at.
bool slot_at(const std::vector<uint64_t>& slots, uint64_t at) {
    return std::binary_search(slots.begin(), slots.end(), at);
}

// PlyLevelTbl.cpt: 12 classes of 200 rows, each a class's pointer away from the root's pointer to their table.
void level_table_converter(const fs::path& work) {
    constexpr uint32_t classes = 12, levels = 200, row = 0xC;
    constexpr uint32_t table_at = classes * levels * row, root_at = table_at + classes * 4;
    Bytes data(root_at + 4 + 12, 0); // and zeros to the data's end on 32 bytes
    REQUIRE(data.size() % 32 == 0);
    std::vector<uint64_t> slots;
    for (uint32_t c = 0; c < classes; ++c) {
        for (uint32_t l = 0; l < levels; ++l) {
            uint8_t* at = data.data() + (c * levels + l) * row;
            for (uint32_t i = 0; i < 6; ++i)
                at[i] = static_cast<uint8_t>(c * 7 + l + i);
            at[6] = 0xEE; // reserved, copied as bytes
            store32(at + 8, c * 100000 + l * 37, Order::console);
        }
        store32(data.data() + table_at + c * 4, c * levels * row, Order::console);
        slots.push_back(table_at + c * 4);
    }
    store32(data.data() + root_at, table_at, Order::console);
    slots.push_back(root_at);
    Bytes plain;
    std::string error;
    REQUIRE(write_inline(data.data(), data.size(), slots, root_at, trailer_with_pads(), Order::console, plain, error));
    const uint32_t seed = 0x4A62F666;
    Converted got = convert_on_disc(work, "levels", {{"PlyLevelTbl.cpt", console_enciphered(plain, seed)}},
                                    {"PlyLevelTbl.cpt"}, convert_player_level_table, "cpt.player_level_table");
    REQUIRE(got.result == SL_OK);

    // The host's file: enciphered with the same seed, its header and its tree in the host's order.
    Enciphered host;
    REQUIRE(decipher(got.bytes.data(), got.bytes.size(), Order::host, host, error));
    CHECK(host.seed == seed);
    Relocatable rel;
    REQUIRE(read_inline(host.plain.data(), host.plain.size(), Order::host, rel, error));
    CHECK(rel.slots.size() == classes + 1);
    CHECK(std::memcmp(rel.trailer.pad_08, trailer_with_pads().pad_08, sizeof rel.trailer.pad_08) == 0);
    const Bytes tree(host.plain.begin(), host.plain.begin() + rel.trailer.reloc_offset);
    const uint64_t root = rel.trailer.root_offset;
    CHECK(slot_at(rel.slots, root));
    const uint64_t table = host_pointer(tree, root);
    size_t wrong = 0;
    for (uint32_t c = 0; c < classes; ++c) {
        CHECK(slot_at(rel.slots, table + c * pointer_size));
        const uint64_t rows = host_pointer(tree, table + c * pointer_size);
        if (rows == UINT64_MAX || rows + levels * row > tree.size()) {
            ++wrong;
            continue;
        }
        for (uint32_t l = 0; l < levels; ++l) {
            const uint8_t* at = tree.data() + rows + l * row;
            for (uint32_t i = 0; i < 6; ++i)
                wrong += at[i] != static_cast<uint8_t>(c * 7 + l + i);
            wrong += at[6] != 0xEE;
            wrong += load32(at + 8, Order::host) != c * 100000 + l * 37;
        }
    }
    CHECK(wrong == 0);

    // A class's pointer that no slot lists: the walk refuses it, and the converter names the walk.
    slots.erase(slots.begin() + 3);
    REQUIRE(write_inline(data.data(), data.size(), slots, root_at, RelTrailer{}, Order::console, plain, error));
    got = convert_on_disc(work, "levels-unlisted", {{"PlyLevelTbl.cpt", console_enciphered(plain, seed)}},
                          {"PlyLevelTbl.cpt"}, convert_player_level_table, "cpt.player_level_table");
    CHECK(got.result == SL_ERROR_IO);
    CHECK(contains(got.error, "the schema walk fails: "));
}

// A text pair: three strings in two groups, and a soft keyboard of two pages, laid out as the disc's: the strings, the
// keyboard, each group's pointers, the groups' table, then the root.
void text_pair_converters(const fs::path& work) {
    constexpr uint32_t pages_at = 0xC, page_size = 112 * 2, page_table_at = pages_at + 2 * page_size;
    constexpr uint32_t keyboard_at = page_table_at + 8, group0_at = keyboard_at + 8, group1_at = group0_at + 8;
    constexpr uint32_t groups_at = group1_at + 4, root_at = groups_at + 8;
    Bytes data(root_at + 8 + 8, 0); // and zeros to the data's end on 32 bytes
    REQUIRE(data.size() % 32 == 0);
    std::memcpy(data.data(), "Hi\0\0Yo\0\0Ok\0", 12);
    for (uint32_t i = 0; i < 2 * 112; ++i)
        store16(data.data() + pages_at + i * 2, static_cast<uint16_t>(0x100 + i), Order::console);
    std::vector<uint64_t> slots;
    const auto pointer = [&](uint32_t at, uint32_t to) {
        store32(data.data() + at, to, Order::console);
        slots.push_back(at);
    };
    pointer(page_table_at, pages_at);
    pointer(page_table_at + 4, pages_at + page_size);
    data[keyboard_at] = 2;     // page_count
    data[keyboard_at + 1] = 5; // tab_width
    pointer(keyboard_at + 4, page_table_at);
    pointer(group0_at, 0);
    pointer(group0_at + 4, 4);
    pointer(group1_at, 8);
    pointer(groups_at, group0_at);
    pointer(groups_at + 4, group1_at);
    pointer(root_at, keyboard_at);
    pointer(root_at + 4, groups_at);
    RelTrailer console = trailer_with_pads();
    console.reloc_offset = static_cast<uint32_t>(data.size());
    Bytes table;
    std::string error;
    REQUIRE(write_split(slots, root_at, console, Order::console, table, error));
    const Files files{{"TextEnglish.pr2", console_enciphered(data, 11)},
                      {"TextEnglish.pr3", console_enciphered(table, 12)}};
    const std::vector<std::string> inputs{"TextEnglish.pr2", "TextEnglish.pr3"};
    const Converted text = convert_on_disc(work, "text-pr2", files, inputs, convert_text_data, "text.pr2");
    const Converted steps = convert_on_disc(work, "text-pr3", files, inputs, convert_text_table, "text.pr3");
    REQUIRE(text.result == SL_OK && steps.result == SL_OK);

    // Each half enciphered with its own file's seed; the table's trailer keeps the console's pads.
    Enciphered host_text, host_table;
    REQUIRE(decipher(text.bytes.data(), text.bytes.size(), Order::host, host_text, error));
    REQUIRE(decipher(steps.bytes.data(), steps.bytes.size(), Order::host, host_table, error));
    CHECK(host_text.seed == 11 && host_table.seed == 12);
    Relocatable split;
    REQUIRE(read_split(host_table.plain.data(), host_table.plain.size(), host_text.plain.size(), Order::host, split,
                       error));
    CHECK(split.slots.size() == slots.size());
    CHECK(std::memcmp(split.trailer.pad_14, console.pad_14, sizeof console.pad_14) == 0);
    const Bytes& tree = host_text.plain;
    const uint64_t root = split.trailer.root_offset;
    for (uint64_t at : {root, root + pointer_size})
        CHECK(slot_at(split.slots, at));

    // The keyboard: its counts, then its pages' pointer at the host's alignment.
    const uint64_t keyboard = host_pointer(tree, root);
    REQUIRE(keyboard + 2 * pointer_size <= tree.size());
    CHECK(tree[keyboard] == 2 && tree[keyboard + 1] == 5);
    const uint64_t page_table = host_pointer(tree, keyboard + pointer_size);
    size_t wrong = 0;
    for (uint32_t page = 0; page < 2; ++page) {
        const uint64_t keys = host_pointer(tree, page_table + page * pointer_size);
        if (keys == UINT64_MAX || keys + page_size > tree.size()) {
            ++wrong;
            continue;
        }
        for (uint32_t i = 0; i < 112; ++i)
            wrong += load16(tree.data() + keys + i * 2, Order::host) != 0x100 + page * 112 + i;
    }
    CHECK(wrong == 0);

    // The strings, as text_language_group_table[group][index] reads them.
    const uint64_t groups = host_pointer(tree, root + pointer_size);
    const auto string_at = [&](uint64_t group, uint64_t index) -> std::string {
        const uint64_t strings = host_pointer(tree, groups + group * pointer_size);
        const uint64_t at = strings == UINT64_MAX ? UINT64_MAX : host_pointer(tree, strings + index * pointer_size);
        if (at >= tree.size())
            return {};
        return reinterpret_cast<const char*>(tree.data() + at);
    };
    CHECK(string_at(0, 0) == "Hi" && string_at(0, 1) == "Yo" && string_at(1, 0) == "Ok");

    // A .pr3 that is no relocation table.
    const Files short_table{{"TextEnglish.pr2", console_enciphered(data, 11)},
                            {"TextEnglish.pr3", console_enciphered(Bytes(4, 0), 12)}};
    const Converted refused = convert_on_disc(work, "text-short", short_table, inputs, convert_text_data, "text.pr2");
    CHECK(refused.result == SL_ERROR_IO);
    CHECK(contains(refused.error, "shorter than the relocation trailer"));
}

// AdDrawLineTask.prs: 24 line groups of one key and one line each, compressed.
void draw_line_converter(const fs::path& work) {
    constexpr uint32_t groups = 24, key = 8, line = 0x2C, group = 0xC;
    constexpr uint32_t lines_at = groups * key, root_at = lines_at + groups * line;
    Bytes data(root_at + groups * group, 0);
    REQUIRE(data.size() % 32 == 0);
    std::vector<uint64_t> slots;
    for (uint32_t g = 0; g < groups; ++g) {
        store32(data.data() + g * key, g * 10, Order::console);
        for (uint32_t w = 0; w < line / 4; ++w)
            store32(data.data() + lines_at + g * line + w * 4, 0x3F800000u + g * 0x100 + w, Order::console);
        const uint32_t at = root_at + g * group;
        store32(data.data() + at, 1, Order::console);
        store32(data.data() + at + 4, g * key, Order::console);
        store32(data.data() + at + 8, lines_at + g * line, Order::console);
        slots.push_back(at + 4);
        slots.push_back(at + 8);
    }
    Bytes plain, encoded;
    std::string error;
    REQUIRE(write_inline(data.data(), data.size(), slots, root_at, RelTrailer{}, Order::console, plain, error));
    REQUIRE(prs_encode(plain.data(), plain.size(), encoded, error));
    const Converted got = convert_on_disc(work, "lines", {{"AdDrawLineTask.prs", encoded}}, {"AdDrawLineTask.prs"},
                                          convert_draw_line_groups, "prs-rel.draw_line_group");
    REQUIRE(got.result == SL_OK);
    CHECK(got.bytes.size() <= 0x4800);
    Bytes host;
    REQUIRE(prs_decode(got.bytes.data(), got.bytes.size(), host, error));
    CHECK(host.size() <= 0x4800);
    Relocatable rel;
    REQUIRE(read_inline(host.data(), host.size(), Order::host, rel, error));
    CHECK(rel.slots.size() == slots.size());
    const Bytes tree(host.begin(), host.begin() + rel.trailer.reloc_offset);
    // The host's DrawLineGroup: the count, then its two pointers at the host's alignment.
    const uint64_t host_group = 3 * pointer_size, root = rel.trailer.root_offset;
    size_t wrong = 0;
    for (uint32_t g = 0; g < groups; ++g) {
        const uint64_t at = root + g * host_group;
        if (at + host_group > tree.size()) {
            ++wrong;
            continue;
        }
        wrong += load32(tree.data() + at, Order::host) != 1;
        wrong += !slot_at(rel.slots, at + pointer_size) || !slot_at(rel.slots, at + 2 * pointer_size);
        const uint64_t keys = host_pointer(tree, at + pointer_size), lines = host_pointer(tree, at + 2 * pointer_size);
        if (keys + key > tree.size() || lines + line > tree.size()) {
            ++wrong;
            continue;
        }
        wrong += load32(tree.data() + keys, Order::host) != g * 10 || load32(tree.data() + keys + 4, Order::host) != 0;
        for (uint32_t w = 0; w < line / 4; ++w)
            wrong += load32(tree.data() + lines + w * 4, Order::host) != 0x3F800000u + g * 0x100 + w;
    }
    CHECK(wrong == 0);
}

// AdEnding.rel: four lines' pointers from the root to the data's end, no count stored, the two blank lines sharing one
// string and the last line '*', where TAdEndText stops.
void credit_lines_converter(const fs::path& work) {
    constexpr uint32_t root_at = 0x10, lines = 4;
    constexpr uint32_t strings[lines] = {0, 8, 8, 0xC};
    Bytes data(root_at + lines * 4, 0);
    REQUIRE(data.size() % 32 == 0);
    std::memcpy(data.data(), "STAFF", 5);
    data[0xC] = '*';
    std::vector<uint64_t> slots;
    for (uint32_t i = 0; i < lines; ++i) {
        store32(data.data() + root_at + 4 * i, strings[i], Order::console);
        slots.push_back(root_at + 4 * i);
    }
    Bytes plain;
    std::string error;
    REQUIRE(write_inline(data.data(), data.size(), slots, root_at, RelTrailer{}, Order::console, plain, error));
    const Converted got = convert_on_disc(work, "credits", {{"AdEnding.rel", plain}}, {"AdEnding.rel"},
                                          convert_credit_lines, "rel.credit_lines");
    REQUIRE(got.result == SL_OK);
    Relocatable rel;
    REQUIRE(read_inline(got.bytes.data(), got.bytes.size(), Order::host, rel, error));
    CHECK(rel.slots.size() == lines);
    const Bytes tree(got.bytes.begin(), got.bytes.begin() + rel.trailer.reloc_offset);
    // The host's pointers, each a slot, at the host's alignment from the root.
    std::vector<uint64_t> to;
    for (uint32_t i = 0; i < lines; ++i) {
        const uint64_t at = rel.trailer.root_offset + i * pointer_size;
        CHECK(slot_at(rel.slots, at));
        to.push_back(host_pointer(tree, at));
        REQUIRE(to.back() < tree.size());
    }
    CHECK(std::strcmp(reinterpret_cast<const char*>(tree.data() + to[0]), "STAFF") == 0);
    CHECK(to[1] == to[2] && tree[to[1]] == 0);
    CHECK(tree[to[3]] == '*' && tree[to[3] + 1] == 0);
}

void tree_converters(const fs::path& work) {
    level_table_converter(work);
    text_pair_converters(work);
    draw_line_converter(work);
    credit_lines_converter(work);
}

void integrity_record(const fs::path& work) {
    // CRC-32/BZIP2's check value, the CRC the game computes, of the nine digits.
    const char digits[] = "123456789";
    CHECK(integrity_crc(reinterpret_cast<const uint8_t*>(digits), 9) == 0xFC891918u);
    CHECK(integrity_crc(nullptr, 0) == 0);
    CHECK(integrity_crc(reinterpret_cast<const uint8_t*>(digits), 1) == 0x6104306Cu);

    Files files;
    std::vector<std::string> inputs;
    std::string want =
        "# What the game's integrity check (verify_game_file_integrity) would find on the disc:\n"
        "# file, console size or \"package\", and CRC-32 or \"-\" (preburst-import, importer/integrity.cpp).\n";
    uint32_t seed = 20;
    for (const IntegrityFile& file : integrity_files) {
        if (file.size > integrity_crc_limit) {
            want += std::string(file.file) + " package -\n";
            continue;
        }
        const Bytes bytes = pattern(100 + seed, seed);
        ++seed;
        files.emplace_back(file.file, bytes);
        inputs.emplace_back(file.file);
        char line[96];
        std::snprintf(line, sizeof line, "%s %zu %08" PRIx32 "\n", file.file, bytes.size(),
                      integrity_crc(bytes.data(), bytes.size()));
        want += line;
    }
    CHECK(inputs.size() == 4);
    const Converted got = convert_on_disc(work, "integrity", files, inputs, convert_integrity, "integrity");
    CHECK(got.result == SL_OK);
    CHECK(text_of(got.bytes) == want);
    if (text_of(got.bytes) != want)
        note("got:\n" + text_of(got.bytes));
}

// run_import's refusals on discs built here: each prints why, then "nothing written", and writes no package.
std::string refused(const fs::path& work, const std::string& name, const fs::path& source) {
    Log log(work / (name + ".log"));
    Options options;
    const std::string source_path = source.string();
    const std::string package = (work / (name + ".pkg")).string();
    const std::string cache = (work / (name + "-cache")).string();
    options.source = source_path.c_str();
    options.package = package.c_str();
    options.cache = cache.c_str();
    options.log = log.file();
    const Result result = run_import(options);
    CHECK(!result.ok);
    CHECK(!fs::exists(package));
    return log.text();
}

void import_refusals(const fs::path& work) {
    const Files executables = {{"sys/main.dol", pattern(100, 1)}, {"PsoV3.dol", pattern(100, 2)}};
    std::string log = refused(work, "id", make_disc(work / "id-disc", "GPOJ8P", 0, 2, executables));
    CHECK(contains(log, "is the disc GPOJ8P, disc 0, revision 2; the importer reads GPOE8P, disc 0, revision 2"));
    CHECK(contains(log, "preburst-import: nothing written"));
    log = refused(work, "revision", make_disc(work / "revision-disc", "GPOE8P", 0, 1, executables));
    CHECK(contains(log, "is the disc GPOE8P, disc 0, revision 1;"));
    log = refused(work, "number", make_disc(work / "number-disc", "GPOE8P", 1, 2, executables));
    CHECK(contains(log, "is the disc GPOE8P, disc 1, revision 2;"));
    log = refused(work, "no-dol", make_disc(work / "no-dol-disc", "GPOE8P", 0, 2, {{"PsoV3.dol", pattern(10, 1)}}));
    CHECK(contains(log, "the disc has no sys/main.dol, which every GPOE8P has"));
    log =
        refused(work, "no-game", make_disc(work / "no-game-disc", "GPOE8P", 0, 2, {{"sys/main.dol", pattern(10, 1)}}));
    CHECK(contains(log, "the disc has no PsoV3.dol"));

    // Every file checked, and each that differs named with its SHA-1: the executables, a converted file of another
    // release, and a file the rules convert that the release does not have.
    Files files = executables;
    files.emplace_back("particleentry.dat", pattern(0x98, 3));
    files.emplace_back("particleentryzz.dat", pattern(0x98, 4));
    files.emplace_back("ADVR.adx", pattern(10, 5));
    log = refused(work, "hashes", make_disc(work / "hashes-disc", "GPOE8P", 0, 2, files));
    CHECK(contains(log, "preburst-import: sys/main.dol has the SHA-1 "));
    CHECK(contains(log, ", not 5f74659ed8968974ad3d334c4f22843800357dfe, GPOE8P revision 2's"));
    CHECK(contains(log, "preburst-import: PsoV3.dol has the SHA-1 "));
    CHECK(contains(log, "preburst-import: particleentry.dat has the SHA-1 "));
    CHECK(contains(log, "preburst-import: particleentryzz.dat, SHA-1 "));
    CHECK(contains(log, "is not a file of GPOE8P revision 2's, which the importer reads; it knows no such file"));
    CHECK(!contains(log, "ADVR.adx"));
    CHECK(contains(log, "nothing written"));

    log = refused(work, "missing", work / "no-such-disc");
    CHECK(contains(log, "preburst-import: cannot read the disc at "));
    fs::create_directories(work / "no-boot-disc/files");
    log = refused(work, "no-boot", work / "no-boot-disc");
    CHECK(contains(log, "cannot read the disc at "));
    // A boot.bin that is no GameCube header.
    write_file(work / "bad-boot-disc/sys/boot.bin", Bytes(0x440, 0));
    log = refused(work, "bad-boot", work / "bad-boot-disc");
    CHECK(contains(log, "cannot read the disc at "));

    Log null_log(work / "null.log");
    Options options;
    options.log = null_log.file();
    CHECK(!run_import(options).ok);
    options.source = "x";
    options.package = "y";
    CHECK(!run_import(options).ok);
    CHECK(contains(null_log.text(), "preburst-import: a source, package and cache"));
}

int units(const fs::path& work) {
    glob_edges();
    first_match();
    rows_and_registry();
    release_table();
    prs_layer();
    cipher_layer();
    relocation_layer();
    bml_layer();
    ninja_chunk_quirks();
    rlc_layer();
    if (!start_fs(work))
        return 1;
    table_converters(work);
    convert_with_models_entries(work);
    tree_converters(work);
    integrity_record(work);
    import_refusals(work);
    sl_fs_shutdown();
    return 0;
}

// ============================================================================================================== rules

// The files the boot and the title read, as patterns of the disc's names: each is in the package, but the two whose
// converters wait for later steps, which the game opens or reads only past the title (importer/converters.cpp).
const char* const boot_and_title[] = {
    "S18all04.fon",
    "NowLoading.prs",
    "sound.bin",
    "InfoIcon.GVM",
    "PlyMotionData.rlc",
    "Ask_n.dic",
    "pl?tex.afs",
    "plZsmpnj.afs",
    "particleentry.dat",
    "pso_bana_*.tp",
    "psov3banner.tp",
    "vms_*.tp",
    "ha_u032_kage.GVM",
    "*.gvp",
    "TextureEnglish.gvm",
    "PlyLevelTbl.cpt",
    "Text*.pr2",
    "Text*.pr3",
    "AdDrawLineTask.prs",
    "f256_ad_pic_2.prs",
    "f256_backtext.prs",
    "Logo_e.prs",
    "f128_ray.prs",
    "f512_multiplay.prs",
    "f064_multiconfirm.prs",
    "f256_player_prate.prs",
    "screen.bin",
    "Title_eng.prs",
    "*_eng.prs",
    "title.adx",
    "sys/boot.bin",
    "Effect_nt.rel",
};

// Whether the package holds a file the row decides.
bool in_package(const Rule& rule) {
    switch (rule.kind) {
    case Kind::copy: return true;
    case Kind::convert: return find_converter(rule.recipe) != nullptr && find_converter(rule.recipe)->convert;
    case Kind::later: return rule.boot_bytes;
    case Kind::leave: return false;
    }
    return false;
}

int rules_mode() {
    const std::vector<ReleaseFile>& files = release_files();
    std::vector<size_t> decides(rules().size(), 0);
    size_t root_rel = 0, never_read_rel = 0;
    for (const ReleaseFile& file : files) {
        const Rule* rule = match(file.path.c_str());
        CHECK(rule != nullptr);
        if (rule == nullptr) {
            note(file.path + " has no row");
            continue;
        }
        ++decides[static_cast<size_t>(rule - rules().data())];
        const bool is_root_rel = file.path.find('/') == std::string::npos && lower(file.path).ends_with(".rel");
        root_rel += is_root_rel;
        if (is_root_rel && rule->kind == Kind::leave && std::string(rule->why).starts_with("never read"))
            ++never_read_rel;
        // A converted file is checked against its SHA-1, which the release must give; a hashed file is a converted
        // one or an executable.
        const bool executable = file.path == "sys/main.dol" || file.path == "PsoV3.dol";
        CHECK((rule->kind == Kind::convert || executable) == !file.sha1.empty());
        if ((rule->kind == Kind::convert || executable) != !file.sha1.empty())
            note(file.path + "'s SHA-1 is not as its row needs");
    }
    // Each member of an archive converted member by member is decided by a row, as its archive's path, a '/' and
    // its name (gsl.cpp): one the archive can hold, a converter of files alone or none.
    for (const ReleaseFile& member : release_members()) {
        const Rule* rule = match(member.path.c_str());
        if (rule != nullptr)
            ++decides[static_cast<size_t>(rule - rules().data())];
        MemberFate fate;
        const Converter* converter = nullptr;
        std::string error;
        CHECK(decide_member(member.path, fate, converter, error));
        if (!error.empty())
            note(error);
    }
    // Every row decides a file or a member: no row is hidden by those before it or names one the disc does not have.
    for (size_t i = 0; i < rules().size(); ++i) {
        CHECK(decides[i] != 0);
        if (decides[i] == 0)
            note(std::string("the row ") + rules()[i].pattern + " decides no file");
    }
    // Every file a model converter converts and every such member of an archive has a row of the models' classes
    // (step 17f), and every row of them decides one; an archive's models are its members'.
    std::vector<size_t> classed(model_classes().size(), 0);
    size_t by_class[SL_DRAW_CLASS_HUD + 1] = {};
    const auto classify = [&](const std::string& path, const Converter* converter) {
        if (converter == nullptr || !lays_out_models(*converter) || converter->convert == convert_gsl)
            return;
        const ClassRule* row = match_class(path.c_str());
        CHECK(row != nullptr);
        if (row == nullptr) {
            note(path + " lays out models and no row of the classes decides it");
            return;
        }
        ++classed[static_cast<size_t>(row - model_classes().data())];
        ++by_class[row->cls];
    };
    for (const ReleaseFile& file : files) {
        const Rule* rule = match(file.path.c_str());
        if (rule != nullptr && rule->kind == Kind::convert)
            classify(file.path, find_converter(rule->recipe));
    }
    for (const ReleaseFile& member : release_members()) {
        MemberFate fate;
        const Converter* converter = nullptr;
        std::string error;
        if (decide_member(member.path, fate, converter, error) && fate == MemberFate::converted)
            classify(member.path, converter);
    }
    for (size_t i = 0; i < model_classes().size(); ++i) {
        CHECK(classed[i] != 0);
        if (classed[i] == 0)
            note(std::string("the class row ") + model_classes()[i].pattern + " decides no file");
    }
    std::printf("preburst_import_rules: the model files and members by class:");
    for (uint32_t c = 0; c <= SL_DRAW_CLASS_HUD; ++c)
        if (by_class[c] != 0)
            std::printf(" %s %zu", class_name(static_cast<sl_draw_class>(c)), by_class[c]);
    std::printf("\n");

    // The record of each file and member the package leaves out has a reason the package can hold whole: printable
    // ASCII, shorter than a record's size.
    const auto recordable = [&](const std::string& path, const Left& left) {
        bool ok = !left.reason.empty() && left.reason.size() < SL_IMPORT_REASON_SIZE;
        for (const char c : left.reason)
            ok = ok && c >= 0x20 && c < 0x7F;
        CHECK(ok);
        if (!ok)
            note(path + "'s reason cannot be recorded: " + left.reason);
    };
    size_t left_files = 0, left_members = 0;
    for (const ReleaseFile& file : files) {
        const Rule* rule = match(file.path.c_str());
        if (rule == nullptr || in_package(*rule))
            continue;
        ++left_files;
        recordable(file.path, rule->kind == Kind::convert
                                  ? left_unconverted(*rule, *find_converter(rule->recipe), false)
                                  : left_by_rule(*rule, false));
    }
    for (const ReleaseFile& member : release_members()) {
        MemberFate fate;
        const Converter* converter = nullptr;
        std::string error;
        if (!decide_member(member.path, fate, converter, error) || fate == MemberFate::copied ||
            fate == MemberFate::converted)
            continue;
        ++left_members;
        const Rule* rule = match(member.path.c_str());
        recordable(member.path, fate == MemberFate::unconverted ? left_unconverted(*rule, *converter, true)
                                                                : left_by_rule(*rule, true));
        CHECK(left_member_path(member.path).rfind("files/", 0) == 0 &&
              left_member_path(member.path).find('/', 6) == std::string::npos);
    }
    // The ledger counts every file and member once, and names each row that leaves some pending.
    {
        std::string text;
        {
            FILE* const ledger = std::tmpfile();
            REQUIRE_RET(ledger != nullptr);
            print_ledger(ledger);
            const long size = std::ftell(ledger);
            std::rewind(ledger);
            text.resize(size > 0 ? static_cast<size_t>(size) : 0);
            const bool read = std::fread(text.data(), 1, text.size(), ledger) == text.size();
            std::fclose(ledger);
            REQUIRE_RET(read);
        }
        unsigned counts[5] = {}, members[4] = {};
        size_t total = 0, member_total = 0;
        const char* const labels[5] = {"  converted for the host\n", "  copied, the console's bytes\n",
                                       "  copied until a later step converts them\n", "  pending: left out until",
                                       "  unused: the port has no use for them\n"};
        size_t pending_files = 0, unused_files = 0;
        for (size_t i = 0; i < 5; ++i) {
            const size_t at = text.find(labels[i]);
            REQUIRE_RET(at != std::string::npos && at >= 5);
            counts[i] = static_cast<unsigned>(std::strtoul(text.substr(at - 5, 5).c_str(), nullptr, 10));
            total += counts[i];
        }
        pending_files = counts[3];
        unused_files = counts[4];
        CHECK(total == files.size());
        CHECK(pending_files + unused_files == left_files);
        const size_t at = text.find("Their archives' ");
        REQUIRE_RET(at != std::string::npos);
        unsigned listed = 0;
        REQUIRE_RET(std::sscanf(text.c_str() + at,
                                "Their archives' %u members: %u converted, %u copied, %u pending, %u unused", &listed,
                                &members[0], &members[1], &members[2], &members[3]) == 5);
        for (const unsigned n : members)
            member_total += n;
        CHECK(listed == release_members().size() && member_total == listed);
        CHECK(members[2] + members[3] == left_members);
        // The second heading is there when a row whose files the game opens ahead of their use leaves some out.
        const size_t ahead_at = text.find("\nPending, opened by the game ahead of their use: ");
        const bool any_ahead = std::any_of(rules().begin(), rules().end(), [](const Rule& rule) { return rule.ahead; });
        CHECK((ahead_at != std::string::npos) == any_ahead);
        // Each row that leaves files or members pending is listed once with its count, under its reason: after the
        // second heading when the game opens its files ahead of their use, before it otherwise.
        struct Row {
            unsigned count = 0;
            std::string reason;
        };
        std::map<const Rule*, Row> pending_by_rule;
        for (const ReleaseFile& file : files) {
            const Rule* rule = match(file.path.c_str());
            if (rule == nullptr || in_package(*rule) || rule->kind == Kind::leave)
                continue;
            Row& row = pending_by_rule[rule];
            ++row.count;
            row.reason = rule->kind == Kind::convert
                             ? left_unconverted(*rule, *find_converter(rule->recipe), false).reason
                             : left_by_rule(*rule, false).reason;
        }
        for (const ReleaseFile& member : release_members()) {
            MemberFate fate;
            const Converter* converter = nullptr;
            std::string error;
            if (!decide_member(member.path, fate, converter, error) ||
                (fate != MemberFate::later && fate != MemberFate::unconverted))
                continue;
            const Rule* rule = match(member.path.c_str());
            Row& row = pending_by_rule[rule];
            ++row.count;
            row.reason = fate == MemberFate::unconverted ? left_unconverted(*rule, *converter, false).reason
                                                         : left_by_rule(*rule, false).reason;
        }
        // The first heading is there when a row whose files the game stops at leaves some out.
        const bool any_stop =
            std::any_of(pending_by_rule.begin(), pending_by_rule.end(),
                        [](const std::pair<const Rule* const, Row>& row) { return !row.first->ahead; });
        CHECK(contains(text, "\nPending, by the importer's rule (importer/rules.cpp): the game stops when it opens "
                             "one, with the rule's reason:\n") == any_stop);
        for (const Rule& rule : rules()) {
            const auto found = pending_by_rule.find(&rule);
            const std::string row = found == pending_by_rule.end()
                                        ? std::string()
                                        : " " + std::to_string(found->second.count) + " " + rule.pattern;
            size_t row_at = std::string::npos;
            for (const char* const end : {",\n", ", ", "\n"})
                if (!row.empty() && row_at == std::string::npos)
                    row_at = text.find(row + end);
            const bool listed_right = row.empty() ? !contains(text, std::string(" ") + rule.pattern + "\n") &&
                                                        !contains(text, std::string(" ") + rule.pattern + ",")
                                                  : row_at != std::string::npos && (row_at > ahead_at) == rule.ahead &&
                                                        contains(text, "  " + found->second.reason + "\n");
            CHECK(listed_right);
            if (!listed_right)
                note(std::string("the ledger's row of ") + rule.pattern);
        }
    }

    // The 79 relocatable files no code names, of the 148 .rel files at the disc's root.
    CHECK(root_rel == 148);
    CHECK(never_read_rel == 79);

    // The importer's integrity list is the game's table, row by row.
    REQUIRE_RET(preburst_import_game::integrity_row_count() == integrity_file_count);
    for (size_t i = 0; i < integrity_file_count; ++i) {
        const preburst_import_game::IntegrityRow game = preburst_import_game::integrity_row(i);
        const IntegrityFile& own = integrity_files[i];
        CHECK(std::strcmp(game.file, own.file) == 0 && game.size == own.size && game.crc == own.crc);
        // The release's file has the table's size, so the disc passes the game's size check; one over the limit,
        // which the record leaves to the package, is a copy at the console's size.
        const ReleaseFile* release = find_release_file(own.file);
        CHECK(release != nullptr && release->size == own.size);
        const Rule* rule = match(own.file);
        CHECK(rule != nullptr && (own.size > integrity_crc_limit) == (rule->kind == Kind::copy));
        CHECK((own.crc == 0) == (own.size > integrity_crc_limit));
    }

    // The boot's and the title's files are in the package.
    for (const char* pattern : boot_and_title) {
        size_t found = 0;
        for (const ReleaseFile& file : files) {
            if (!glob_match(pattern, file.path.c_str()))
                continue;
            ++found;
            const Rule* rule = match(file.path.c_str());
            CHECK(rule != nullptr && in_package(*rule));
            if (rule == nullptr || !in_package(*rule))
                note(file.path + " is not in the package");
        }
        CHECK(found != 0);
        if (found == 0)
            note(std::string(pattern) + " names no file of the release");
    }
    return 0;
}

// ============================================================================================================= cipher

int cipher_mode() {
    const uint32_t seeds[] = {0,           1,           2,           55,          0x7FFFFFFFu,
                              0x80000000u, 0xFFFFFFFFu, 0x12345678u, 0x4A62F666u, 0xDEADBEEFu};
    for (uint32_t seed : seeds) {
        // Past four refills of the table, 55 samples each.
        uint32_t game[300];
        preburst_import_game::rng_samples(seed, game, 300);
        Rng rng(seed);
        size_t differ = 0;
        for (uint32_t sample : game)
            differ += rng.next() != sample;
        CHECK(differ == 0);
        for (size_t size : {size_t{0}, size_t{4}, size_t{8}, size_t{220}, size_t{224}, size_t{4096}}) {
            Bytes own = pattern(size, seed);
            Bytes theirs = own;
            xor_words(own.data(), own.size(), seed);
            preburst_import_game::rng_xor(seed, theirs.data(), static_cast<int32_t>(theirs.size()));
            CHECK(own == theirs);
        }
    }
    return 0;
}

// =============================================================================================================== disc

// The disc's image in source: source itself when it is a file, or the one .iso or .gcm in it.
fs::path find_image(const fs::path& source, std::string& why) {
    std::error_code error;
    if (fs::is_regular_file(source, error))
        return source;
    if (!fs::is_directory(source, error)) {
        why = source.string() + " is no file or directory";
        return {};
    }
    std::vector<fs::path> images;
    for (const fs::directory_entry& entry : fs::directory_iterator(source, error)) {
        const std::string extension = lower(entry.path().extension().string());
        if ((extension == ".iso" || extension == ".gcm") && fs::is_regular_file(entry.path(), error))
            images.push_back(entry.path());
    }
    if (images.size() != 1) {
        why = std::to_string(images.size()) + " images, .iso or .gcm, in " + source.string();
        return {};
    }
    return images.front();
}

// The disc's files, read through a second import of the same image, which writes nothing.
class Source {
  public:
    Source(const fs::path& image, const fs::path& work)
        : image_(image.string()), package_((work / "source.pkg").string()), cache_((work / "source-cache").string()) {
        const sl_import_desc desc{image_.c_str(), package_.c_str(), cache_.c_str(), importer_name, importer_version};
        result_ = sl_import_begin(&desc, &imp_);
    }
    ~Source() { sl_import_abort(imp_); }
    sl_result result() const { return result_; }
    sl_import* imp() const { return imp_; }
    int64_t size(const char* path) const {
        uint32_t index = 0;
        sl_import_file file;
        if (sl_import_source_find(imp_, path, &index) != SL_OK || sl_import_source_file(imp_, index, &file) != SL_OK)
            return -1;
        return static_cast<int64_t>(file.size);
    }
    bool read(const char* path, Bytes& out) const {
        const int64_t bytes = size(path);
        if (bytes < 0)
            return false;
        out.assign(static_cast<size_t>(bytes), 0);
        return sl_import_source_read(imp_, path, 0, out.data(), out.size()) == SL_OK;
    }

  private:
    std::string image_, package_, cache_;
    sl_import* imp_ = nullptr;
    sl_result result_ = SL_ERROR_INVALID_ARGUMENT;
};

std::string package_path(const std::string& disc_path) {
    return disc_path.rfind("sys/", 0) == 0 ? disc_path : "files/" + disc_path;
}

// What the game's integrity check reads through, from the disc's files: change_crc_of flips a byte of that file, and
// load_fails makes every load fail.
struct GameDisc {
    const Source* source;
    const char* change_crc_of = nullptr;
    bool load_fails = false;

    static int32_t size(void* user, const char* file) {
        return static_cast<int32_t>(static_cast<GameDisc*>(user)->source->size(file));
    }
    static uint8_t* load(void* user, const char* file) {
        const GameDisc& disc = *static_cast<GameDisc*>(user);
        Bytes bytes;
        if (disc.load_fails || !disc.source->read(file, bytes))
            return nullptr;
        if (disc.change_crc_of != nullptr && std::strcmp(file, disc.change_crc_of) == 0 && !bytes.empty())
            bytes[bytes.size() / 2] ^= 0x01;
        uint8_t* copy = static_cast<uint8_t*>(std::malloc(bytes.size() + 1));
        std::memcpy(copy, bytes.data(), bytes.size());
        return copy;
    }
};

void listing_is_release(const Source& source) {
    const uint32_t count = sl_import_source_count(source.imp());
    const std::vector<ReleaseFile>& release = release_files();
    CHECK(count == release.size());
    for (uint32_t i = 0; i < count && i < release.size(); ++i) {
        sl_import_file file;
        REQUIRE(sl_import_source_file(source.imp(), i, &file) == SL_OK);
        CHECK(release[i].path == file.path && release[i].size == file.size);
        if (release[i].path != file.path || release[i].size != file.size)
            note(std::string("the disc's ") + file.path + " is not the release's " + release[i].path);
    }
}

void package_holds(const Package& package, const Source& source) {
    std::set<std::string> want{integrity_path, "preburst/lobby_font_texture.prs", "preburst/debug_font_texture.i4"};
    size_t compared = 0, left_files = 0, left_members = 0;
    for (const ReleaseFile& file : release_files()) {
        const Rule* rule = match(file.path.c_str());
        REQUIRE(rule != nullptr);
        const std::string path = package_path(file.path);
        const bool held = in_package(*rule);
        CHECK(package.has(path) == held);
        if (package.has(path) != held)
            note(path + (held ? " is missing" : " should not be there"));
        // A file the package leaves out is recorded in it with its row's reason, and no other is.
        Left left{};
        CHECK(package.left_out(path, left) == !held);
        if (!held) {
            const Left want_left = left_by_rule(*rule, false);
            CHECK(left.kind == want_left.kind && left.reason == want_left.reason);
            if (left.kind != want_left.kind || left.reason != want_left.reason)
                note(path + "'s record: " + left.reason);
            ++left_files;
        }
        if (!held)
            continue;
        want.insert(path);
        if (rule->kind == Kind::convert)
            continue;
        // A copy is the console's bytes.
        Bytes ours, theirs;
        CHECK(package.read(path, ours) && source.read(file.path.c_str(), theirs));
        CHECK(ours.size() == file.size && ours == theirs);
        if (ours != theirs)
            note(path + " is not the disc's bytes");
        ++compared;
    }
    // And the models' entries, which model_entries checks.
    for (const std::string& path : package.files())
        if (path.rfind("preburst/models/", 0) == 0)
            want.insert(path);
    CHECK(package.files() == want);
    CHECK(compared > 100);
    // A member its archive leaves out is recorded at the name the game opens at the disc's root, once for a name, with
    // the reason of the first archive's row that leaves it out; not where the disc has a file of that name there,
    // whose own row decided it above, and no member an archive holds is.
    const auto folded = [](std::string path) {
        for (char& c : path)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c + ('a' - 'A'));
        return path;
    };
    std::map<std::string, Left> want_members;
    std::set<std::string> held_members;
    for (const ReleaseFile& member : release_members()) {
        MemberFate fate;
        const Converter* converter = nullptr;
        std::string error;
        REQUIRE(decide_member(member.path, fate, converter, error));
        const std::string path = left_member_path(member.path);
        if (find_release_file(path.substr(6).c_str()) != nullptr)
            continue;
        if (fate == MemberFate::copied || fate == MemberFate::converted) {
            held_members.insert(folded(path));
            continue;
        }
        const Rule* rule = match(member.path.c_str());
        want_members.try_emplace(folded(path), fate == MemberFate::unconverted
                                                   ? left_unconverted(*rule, *converter, true)
                                                   : left_by_rule(*rule, true));
    }
    for (const auto& [path, want_left] : want_members) {
        Left left{};
        const bool recorded = package.left_out(path, left);
        CHECK(recorded && left.kind == want_left.kind && left.reason == want_left.reason);
        if (!recorded || left.kind != want_left.kind || left.reason != want_left.reason)
            note(path + "'s record: " + left.reason);
    }
    for (const std::string& path : held_members) {
        Left none{};
        CHECK(package.left_out(path, none) == (want_members.count(path) != 0));
    }
    left_members = want_members.size();
    // 755 files are of no use, and none awaits a later step since the online lobby's are converted (E11); no archive
    // leaves a member out, since the slimes', the jellyfish's and the dolphin's archives are converted.
    CHECK(left_files == 755 && left_members == 0);
    if (left_files != 755 || left_members != 0)
        note("left out: " + std::to_string(left_files) + " files, " + std::to_string(left_members) + " members");
    // A path the disc never had has no record.
    Left none{};
    CHECK(!package.left_out("files/no_such_file.bin", none));
    CHECK(!package.left_out("files/Scene", none));
}

// The units the disc's model converters lay out, each kept once by its host bytes' hash: of the 6226 they lay out,
// 4217 repeat one of another file, such as a character's parts loose as .nj and again in a .bml or .afs, an NPC's
// models at the disc's root again in an area's archive, or an area's archive's models again in another area's.
constexpr size_t disc_model_units = 2009;

// The outputs the import writes by a converter: one for each file and each archive's member a row converts, and the
// integrity record, converted from 1143 distinct inputs.
constexpr size_t disc_outputs = 1572;

// Each entry of the compiled models: a store of one unit, at the path its hash gives, for this host. The count of them.
size_t model_entries(const Package& package) {
    size_t count = 0, compiles = 0, empty = 0;
    uint64_t total = 0;
    for (const std::string& path : package.files()) {
        if (path.rfind("preburst/models/", 0) != 0)
            continue;
        ++count;
        Bytes bytes;
        ModelStore store;
        std::string error;
        CHECK(package.read(path, bytes));
        total += bytes.size();
        const bool read = read_model_store(bytes.data(), bytes.size(), store, error);
        CHECK(read);
        if (!read) {
            note(path + ": " + error);
            continue;
        }
        CHECK(store.units.size() == 1);
        CHECK(store.compile_version == sl_ninja_compile_version() && store.pointer_size == sizeof(void*));
        if (store.units.size() != 1)
            continue;
        CHECK(model_entry_path(store.units[0].hash) == path);
        CHECK(store.units[0].first_compile == 0 && store.units[0].compile_count == store.compiles.size());
        compiles += store.compiles.size();
        empty += store.compiles.empty();
    }
    std::printf("preburst_import_disc: %zu models' entries, %llu bytes, %zu compiles, %zu units with none\n", count,
                static_cast<unsigned long long>(total), compiles, empty);
    CHECK(compiles > count);
    return count;
}

// What the import's model pass came to: every model converter's units compiled, and none failing.
void model_tallies(const Result& result) {
    size_t units = 0;
    for (const auto& [recipe, tally] : result.models) {
        units += tally.units;
        CHECK(tally.failures.empty());
        for (const std::string& failure : tally.failures)
            note(recipe + ": " + failure);
    }
    std::printf("preburst_import_disc: %zu model units laid out\n", units);
    CHECK(units >= disc_model_units);
    CHECK(result.model_notes.empty());
    for (const ModelNote& n : result.model_notes)
        note(n.what);
}

void boot_and_title_files(const Package& package) {
    for (const char* pattern : boot_and_title) {
        for (const ReleaseFile& file : release_files()) {
            if (glob_match(pattern, file.path.c_str()))
                CHECK(package.has(package_path(file.path)));
        }
    }
    CHECK(package.has(integrity_path));
}

void converted_tables(const Package& package, const Source& source) {
    size_t tables = 0;
    for (const ReleaseFile& file : release_files()) {
        if (!glob_match("particleentry*.dat", file.path.c_str()))
            continue;
        ++tables;
        Bytes ours, theirs;
        REQUIRE(package.read(package_path(file.path), ours) && source.read(file.path.c_str(), theirs));
        REQUIRE(ours.size() == theirs.size() && theirs.size() % 0x98 == 0);
        for (size_t at = 0; at < theirs.size(); at += 0x98) {
            const Bytes want = particle_host(theirs.data() + at);
            CHECK(std::equal(want.begin(), want.end(), ours.begin() + static_cast<std::ptrdiff_t>(at)));
        }
    }
    CHECK(tables == 37);
    Bytes ours, theirs;
    REQUIRE(package.read("files/screen.bin", ours) && source.read("screen.bin", theirs));
    CHECK(theirs.size() == 0x1800C);
    CHECK(ours == screen_host(theirs.data(), theirs.size()));
}

void integrity(const Package& package, const Source& source) {
    Bytes record;
    REQUIRE(package.read(integrity_path, record));
    std::vector<std::string> lines;
    std::string text = text_of(record);
    for (size_t at = 0; at < text.size();) {
        const size_t end = text.find('\n', at);
        const std::string line = text.substr(at, end - at);
        if (!line.starts_with("#"))
            lines.push_back(line);
        at = end == std::string::npos ? text.size() : end + 1;
    }
    REQUIRE(lines.size() == integrity_file_count);
    for (size_t i = 0; i < integrity_file_count; ++i) {
        const preburst_import_game::IntegrityRow game = preburst_import_game::integrity_row(i);
        char want[96];
        if (game.size > integrity_crc_limit)
            std::snprintf(want, sizeof want, "%s package -", game.file);
        else
            std::snprintf(want, sizeof want, "%s %" PRIu32 " %08" PRIx32, game.file, game.size, game.crc);
        CHECK(lines[i] == want);
        if (lines[i] != want)
            note("the record's " + lines[i] + ", not " + want);
        if (game.size > integrity_crc_limit) {
            sl_file_info info{};
            CHECK(sl_fs_stat(package.virtual_path("files/" + std::string(game.file)).c_str(), &info) == SL_OK &&
                  info.size == game.size);
        }
    }

    // The game's own check on the disc's files finds nothing changed; a file of another CRC, or of another size, it
    // finds changed. A load that fails, it takes for no change, as the console's did.
    GameDisc disc{&source};
    const preburst_import_game::DiscReader reader{&GameDisc::size, &GameDisc::load, &disc};
    int32_t flag = -1;
    CHECK(preburst_import_game::verify_integrity(reader, &flag) == 0 && flag == 0);
    disc.change_crc_of = "itemrt.gsl";
    CHECK(preburst_import_game::verify_integrity(reader, &flag) == 1 && flag == 1);
    disc.change_crc_of = nullptr;
    disc.load_fails = true;
    CHECK(preburst_import_game::verify_integrity(reader, &flag) == 0 && flag == 0);
    struct Shorter {
        static int32_t size(void* user, const char* file) {
            const int32_t size = GameDisc::size(user, file);
            return std::strcmp(file, "ult03.sfd") == 0 ? size - 1 : size;
        }
    };
    disc.load_fails = false;
    const preburst_import_game::DiscReader shorter{&Shorter::size, &GameDisc::load, &disc};
    CHECK(preburst_import_game::verify_integrity(shorter, &flag) == 1 && flag == 1);
}

// The layers under the relocatable files' converters, on the disc's files: each deciphers and decodes, its relocations
// are in its data, and it is written again, in the console's order, as it was read.
void relocatable_layers(const Source& source) {
    std::string error;
    // The cpt and the text pairs: the console's header, the stream deciphered and decoded, and the plain bytes
    // enciphered again with the file's own seed, the header in the host's order.
    const auto plain_of = [&](const char* path, Enciphered& out) {
        Bytes file;
        if (!source.read(path, file) || !decipher(file.data(), file.size(), Order::console, out, error)) {
            note(std::string(path) + ": " + error);
            return false;
        }
        Bytes again;
        Enciphered back;
        if (!encipher(out.plain.data(), out.plain.size(), out.seed, again, error) ||
            !decipher(again.data(), again.size(), Order::host, back, error) || back.plain != out.plain ||
            back.seed != out.seed) {
            note(std::string(path) + " does not encipher again");
            return false;
        }
        return true;
    };
    Enciphered cpt;
    REQUIRE(plain_of("PlyLevelTbl.cpt", cpt));
    Relocatable rel;
    CHECK(read_inline(cpt.plain.data(), cpt.plain.size(), Order::console, rel, error));
    CHECK(!rel.slots.empty());
    Bytes again;
    CHECK(write_inline(cpt.plain.data(), rel.trailer.reloc_offset, rel.slots, rel.trailer.root_offset, rel.trailer,
                       Order::console, again, error));
    CHECK(again == cpt.plain);
    if (again != cpt.plain)
        note("PlyLevelTbl.cpt's relocations are not laid out as write_inline lays them");

    size_t pairs = 0;
    for (const char* language : {"English", "French", "German", "Japanese", "Spanish"}) {
        const std::string pr2 = std::string("Text") + language + ".pr2", pr3 = std::string("Text") + language + ".pr3";
        Enciphered text, table;
        if (!plain_of(pr2.c_str(), text) || !plain_of(pr3.c_str(), table)) {
            CHECK(false);
            continue;
        }
        Relocatable split;
        CHECK(read_split(table.plain.data(), table.plain.size(), text.plain.size(), Order::console, split, error));
        if (!error.empty() && split.slots.empty())
            note(pr3 + ": " + error);
        CHECK(!split.slots.empty());
        Bytes steps;
        CHECK(write_split(split.slots, split.trailer.root_offset, split.trailer, Order::console, steps, error));
        CHECK(steps.size() <= table.plain.size() && std::equal(steps.begin(), steps.end(), table.plain.begin()));
        ++pairs;
    }
    CHECK(pairs == 5);

    // Effect_nt.rel, the inline form as it is, and AdDrawLineTask.prs, the inline form PRS-compressed.
    Bytes effect;
    REQUIRE(source.read("Effect_nt.rel", effect));
    CHECK(read_inline(effect.data(), effect.size(), Order::console, rel, error));
    CHECK(write_inline(effect.data(), rel.trailer.reloc_offset, rel.slots, rel.trailer.root_offset, rel.trailer,
                       Order::console, again, error));
    CHECK(again == effect);
    Bytes lines, decoded;
    REQUIRE(source.read("AdDrawLineTask.prs", lines));
    REQUIRE(prs_decode(lines.data(), lines.size(), decoded, error));
    CHECK(read_inline(decoded.data(), decoded.size(), Order::console, rel, error));
    CHECK(write_inline(decoded.data(), rel.trailer.reloc_offset, rel.slots, rel.trailer.root_offset, rel.trailer,
                       Order::console, again, error));
    CHECK(again == decoded);

    // CharaMakingMot.bml: no models and 49 motions, as the game reads it (creation_menu_resource_descriptor,
    // pso/ui/charcreate/TCharaMaking.cpp:154), which its header's second word also counts.
    Bytes bml_file;
    REQUIRE(source.read("CharaMakingMot.bml", bml_file));
    constexpr uint32_t motions = 49;
    REQUIRE(bml_file.size() >= bml_header_size(motions));
    CHECK(sl_load_be32(bml_file.data() + 4) == motions);
    CHECK(bml_file[(motions + 1) * bml_record_size] == 0);
    Bml bml;
    const bool read =
        read_bml(bml_file.data(), bml_file.size(), 0, motions, BmlReader::constructor, Order::console, bml, error);
    if (!read)
        note("CharaMakingMot.bml, " + std::to_string(motions) + " motions: " + error);
    REQUIRE(read);
    Bytes written;
    CHECK(write_bml(bml, 0, Order::console, written, error));
    Bml back;
    CHECK(read_bml(written.data(), written.size(), 0, motions, BmlReader::constructor, Order::console, back, error));
    CHECK(same_members(bml, back));
    // Each record's name and pads as the disc's.
    for (uint32_t i = 0; i < motions; ++i) {
        const size_t at = (i + 1) * bml_record_size;
        CHECK(std::memcmp(written.data() + at, bml_file.data() + at, 0x20) == 0);
        CHECK(std::memcmp(written.data() + at + 0x30, bml_file.data() + at + 0x30, 0x10) == 0);
    }

    // Every PRS file of the disc decodes as the game reads it: ChatSensor.prs enciphered, by
    // load_encrypted_archive_data (pso/object/switch/TOChatSensor.cpp:79, pso/system/MallocLoadFilePrc.cpp:1257), the
    // other 52 plain.
    size_t prs = 0, enciphered = 0;
    for (const ReleaseFile& file : release_files()) {
        if (!lower(file.path).ends_with(".prs"))
            continue;
        Bytes bytes, out;
        CHECK(source.read(file.path.c_str(), bytes));
        bool decoded = false;
        error.clear();
        if (file.path == "ChatSensor.prs") {
            Enciphered plain;
            decoded = decipher(bytes.data(), bytes.size(), Order::console, plain, error);
            ++enciphered;
        } else {
            decoded = prs_decode(bytes.data(), bytes.size(), out, error);
        }
        if (!decoded)
            note(file.path + ": " + error);
        CHECK(decoded);
        ++prs;
    }
    CHECK(prs == 53);
    CHECK(enciphered == 1);
}

bool same_file(const fs::path& a, const fs::path& b) {
    std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
    std::vector<char> p(1 << 20), q(1 << 20);
    while (x && y) {
        x.read(p.data(), static_cast<std::streamsize>(p.size()));
        y.read(q.data(), static_cast<std::streamsize>(q.size()));
        if (x.gcount() != y.gcount() || !std::equal(p.begin(), p.begin() + x.gcount(), q.begin()))
            return false;
    }
    return x.eof() && y.eof();
}

int disc_mode(const fs::path& source_arg, const fs::path& work) {
    std::string why;
    const fs::path image = find_image(source_arg, why);
    if (image.empty()) {
        std::printf("preburst_import_disc: no disc to import (%s); skipped\n", why.c_str());
        return 77;
    }
    if (!start_fs(work))
        return 1;
    const std::string image_path = image.string();
    {
        const Source source(image, work);
        if (source.result() != SL_OK) {
            std::printf("preburst_import_disc: cannot read %s: %s\n", image_path.c_str(),
                        sl_result_string(source.result()));
            sl_fs_shutdown();
            return 1;
        }
        listing_is_release(source);

        // Twice, without --leave-out-unconverted, as no converter waits: the second run converts nothing and writes
        // the same bytes. The first converts each recipe's distinct inputs once, as sonar::import keys its cache by a
        // conversion's recipe and bytes, not its path: 20 of the particleentry*.dat files are one file's bytes and
        // three another's.
        size_t copies = 0;
        std::set<std::pair<std::string, std::string>> distinct;
        for (const ReleaseFile& file : release_files()) {
            const Rule* rule = match(file.path.c_str());
            copies += rule->kind == Kind::copy || (rule->kind == Kind::later && rule->boot_bytes);
            const Converter* converter = rule->kind == Kind::convert ? find_converter(rule->recipe) : nullptr;
            if (converter != nullptr && converter->convert != nullptr)
                distinct.emplace(rule->recipe, file.sha1);
        }
        const size_t converts = distinct.size() + 1; // and the integrity record
        CHECK(converts == 1143);
        if (converts != 1143)
            note("distinct conversions: " + std::to_string(converts));
        const std::string first = (work / "first.pkg").string(), second = (work / "second.pkg").string();
        const std::string cache = (work / "cache").string();
        Options options;
        options.source = image_path.c_str();
        options.cache = cache.c_str();
        options.package = first.c_str();
        Log first_log(work / "first.log");
        options.log = first_log.file();
        const Result a = run_import(options);
        CHECK(a.ok);
        CHECK(a.stats.converted == converts && a.stats.reused == disc_outputs - converts);
        CHECK(a.unconverted == 0 && a.members_unconverted == 0);
        CHECK(a.copied == copies);
        model_tallies(a);
        const size_t expected_entries = copies + disc_outputs + disc_model_units + 2; // + 2 PsoV3.dol font slices
        CHECK(a.stats.entries == expected_entries);
        if (a.stats.converted != converts || a.stats.reused != disc_outputs - converts || a.unconverted != 0 ||
            a.members_unconverted != 0 || a.copied != copies || a.stats.entries != expected_entries)
            note("first import: " + std::to_string(a.stats.converted) + " converted, " +
                 std::to_string(a.stats.reused) + " reused, " + std::to_string(a.unconverted) + " unconverted, " +
                 std::to_string(a.copied) + " copied of " + std::to_string(copies) + ", " +
                 std::to_string(a.stats.entries) + " entries");
        CHECK(!contains(first_log.text(), "--leave-out-unconverted"));
        if (!a.ok)
            note(first_log.text());
        options.package = second.c_str();
        options.list = true;
        Log second_log(work / "second.log");
        options.log = second_log.file();
        const Result b = run_import(options);
        CHECK(b.ok);
        CHECK(b.stats.converted == 0 && b.stats.reused == disc_outputs && b.stats.entries == a.stats.entries);
        CHECK(b.models.empty()); // the cache gives the models' entries with the outputs, compiling nothing
        CHECK(b.stats.package_size == a.stats.package_size);
        CHECK(same_file(first, second));
        const std::string listed = second_log.text();
        CHECK(contains(listed, "copy    S18all04.fon\n"));
        CHECK(contains(listed, "convert screen.bin  table.screen_snapshot\n"));
        CHECK(contains(listed, "convert PlyMotionData.rlc  rlc.motion_list\n"));
        CHECK(contains(listed, "leave   movie.rel  native code"));

        if (a.ok) {
            const Package package(first);
            REQUIRE_RET(package.result() == SL_OK);
            package_holds(package, source);
            const size_t models = model_entries(package);
            CHECK(models == disc_model_units);
            if (models != disc_model_units)
                note("models' entries: " + std::to_string(models));
            boot_and_title_files(package);
            converted_tables(package, source);
            integrity(package, source);
        }
        relocatable_layers(source);
    }
    sl_fs_shutdown();
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    int result = 2;
    fs::path work;
    if (mode == "units" && argc == 3) {
        work = argv[2];
        fs::remove_all(work);
        fs::create_directories(work);
        result = units(work);
    } else if (mode == "rules" && argc == 2) {
        result = rules_mode();
    } else if (mode == "cipher" && argc == 2) {
        result = cipher_mode();
    } else if (mode == "disc" && argc == 4) {
        work = argv[3];
        fs::remove_all(work);
        fs::create_directories(work);
        result = disc_mode(argv[2], work);
    } else {
        std::fprintf(stderr, "usage: preburst_import_test units <work> | rules | cipher | disc <source> <work>\n");
        return 2;
    }
    if (result == 0 && failures != 0) {
        std::printf("preburst_import_test %s: %d failed\n", mode.c_str(), failures);
        result = 1;
    }
    // A mode that passes leaves nothing behind it; one that fails keeps its work for a look.
    if (result == 0 && !work.empty())
        fs::remove_all(work);
    return result;
}
