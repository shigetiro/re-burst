// Online play's store (seam/online.cpp), without the game and without a server: port.online.server's choice, read from
// config:servers.toml or taken as host[:port]; each entry's Hunter's License, made on its first connect and kept in
// user:servers/<entry>/license.toml, written whole (no .tmp left) in folders of mode 0700 and a file of 0600 on POSIX
// hosts, the same license given again, a fixed one read and a bad one refused, an entry that takes the character's own
// ("save") given none; with no server chosen nothing is given, so the game looks no name up; a run without user folders
// keeps a made license in memory; no license's value reaches the log; and the game's server list, its servers listed
// and an address added to servers.toml. The user folders are the test's own, under the build's tmp folder, never the
// player's.
#include "preburst_seam.h"

#include <sonar/fs.h>
#include <sonar/log.h>
#include <sonar/settings.h>
#include <sonar/sonar.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <system_error>

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

namespace {

namespace fs = std::filesystem;

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("online_store.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

// Every record the log is given, for the check that no license's value is among them.
std::mutex log_mutex;
std::string log_text;

void keep_record(void*, const sl_log_record* record) {
    std::lock_guard<std::mutex> lock(log_mutex);
    if (record->message != nullptr)
        log_text += record->message;
    log_text += '\n';
}

bool logged(const char* text) {
    std::lock_guard<std::mutex> lock(log_mutex);
    return log_text.find(text) != std::string::npos;
}

bool same(const preburst_license& a, const preburst_license& b) {
    return std::strcmp(a.serial, b.serial) == 0 && std::strcmp(a.access_key, b.access_key) == 0 &&
           std::strcmp(a.password, b.password) == 0;
}

bool is_made(const preburst_license& license) {
    if (std::strlen(license.serial) != 8 || std::strlen(license.access_key) != 12 || std::strlen(license.password) != 8)
        return false;
    for (const char* c = license.serial; *c != 0; c++)
        if (!((*c >= '0' && *c <= '9') || (*c >= 'A' && *c <= 'F')))
            return false;
    for (const char* c = license.access_key; *c != 0; c++)
        if (*c < '0' || *c > '9')
            return false;
    return std::strcmp(license.serial, "00000000") != 0;
}

void choose(const char* server) {
    CHECK(sl_settings_set_string(sl_settings_find("port.online.server"), server) == SL_OK);
}

// port.online.server's value.
std::string chosen_name() {
    char text[300] = "";
    size_t length = 0;
    CHECK(sl_settings_get_string(sl_settings_find("port.online.server"), text, sizeof text, &length) == SL_OK);
    return std::string(text);
}

// The server the seam gives set_server_info: 1 with its host and port, or 0.
int server(std::string* host, uint16_t* port) {
    char text[32];
    std::memset(text, 0x5A, sizeof text);
    *port = 0;
    const int32_t given = preburst_online_server(text, sizeof text, port);
    *host = given != 0 ? std::string(text) : std::string();
    return given;
}

void write_text(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << text;
}

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

unsigned mode_of(const fs::path& path) {
#if !defined(_WIN32)
    struct stat info{};
    if (stat(path.c_str(), &info) != 0)
        return 0;
    return (unsigned)(info.st_mode & 0777);
#else
    (void)path;
    return 0;
#endif
}

bool has_tmp(const fs::path& folder) {
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(folder, ec))
        if (entry.path().extension() == ".tmp")
            return true;
    return false;
}

// A run without the user folders, as headless: a made license kept in memory for the run, and none with no server.
void without_user_folders(preburst_license* kept) {
    sl_fs_desc desc{};
    desc.io_threads = 1;
    desc.flags = SL_FS_INIT_NO_USER_MOUNT;
    CHECK(sl_fs_init(&desc) == SL_OK);
    std::string host;
    uint16_t port = 0;
    preburst_license license{};

    // No server chosen: none given, so set_server_info looks no name up, and no license is given or in use.
    choose("");
    CHECK(server(&host, &port) == 0);
    CHECK(preburst_online_license(&license) == 0);
    CHECK(preburst_online_license_in_use() == 0);
    CHECK(license.serial[0] == 0 && license.access_key[0] == 0 && license.password[0] == 0);

    // host:port and host alone, at the default port 9103.
    choose("127.0.0.1:9200");
    CHECK(server(&host, &port) == 1);
    CHECK(host == "127.0.0.1" && port == 9200);
    choose("localhost");
    CHECK(server(&host, &port) == 1);
    CHECK(host == "localhost" && port == 9103);

    // Made in memory, and the same one again.
    choose("127.0.0.1:9200");
    CHECK(preburst_online_license(&license) == 1);
    CHECK(preburst_online_license_in_use() == 1);
    CHECK(is_made(license));
    preburst_license again{};
    CHECK(preburst_online_license(&again) == 1);
    CHECK(same(license, again));
    *kept = license;

    // Not a server: none given, and the one in use is no longer.
    for (const char* bad : {"a b", "host:0", "host:65536", "host:x", ":9103", "host;rm"}) {
        choose(bad);
        CHECK(server(&host, &port) == 0);
        CHECK(preburst_online_license(&license) == 0);
        CHECK(preburst_online_license_in_use() == 0);
    }
    // A host longer than the game's 31 characters is refused, not cut.
    choose("a-host-name-longer-than-the-game.example");
    CHECK(server(&host, &port) == 0);

    // The list's "Add a server" with no config folder: chosen for the run, not saved; the list shows it alone.
    CHECK(preburst_online_add("127.0.0.1:9600") == 0);
    CHECK(chosen_name() == "127.0.0.1:9600");
    CHECK(server(&host, &port) == 1);
    CHECK(host == "127.0.0.1" && port == 9600);
    preburst_online_choice list[4];
    int32_t chosen = -1;
    CHECK(preburst_online_servers(list, 4, &chosen) == 1);
    CHECK(chosen == 0 && std::strcmp(list[0].name, "127.0.0.1:9600") == 0 && list[0].port == 9600);
    choose("");
    CHECK(preburst_online_servers(list, 4, &chosen) == 0 && chosen == -1);
    sl_fs_shutdown();
}

void with_user_folders(const fs::path& root, const preburst_license& kept_in_memory) {
    write_text(root / "config" / "servers.toml", "# The test's servers\n"
                                                 "[[server]]\n"
                                                 "name = \"Local\"\n"
                                                 "host = \"127.0.0.1\"\n"
                                                 "port = 9300 # a comment\n"
                                                 "\n"
                                                 "[[server]]\n"
                                                 "name = \"Mine fixed\"\n"
                                                 "host = \"localhost\"\n"
                                                 "license = \"fixed\"\n"
                                                 "[[server]]\n"
                                                 "name = \"Card\"\n"
                                                 "host = \"10.0.0.1\"\n"
                                                 "port = 9400\n"
                                                 "license = \"save\"\n"
                                                 "[[server]]\n"
                                                 "name = \"../up\"\n"
                                                 "host = \"127.0.0.1\"\n"
                                                 "colour = \"blue\"\n"
                                                 "[[server]]\n"
                                                 "name = \"Bad host\"\n"
                                                 "host = \"a b\"\n"
                                                 "[[server]]\n"
                                                 "name = \"Quoted \\\"one\\\"\"\n"
                                                 "host = \"127.0.0.2\"\n"
                                                 "not a line\n");
    const std::string root_str = root.string();
    sl_fs_desc desc{};
    desc.io_threads = 1;
    desc.user_root = root_str.c_str();
    CHECK(sl_fs_init(&desc) == SL_OK);
    std::string host;
    uint16_t port = 0;
    preburst_license license{};
    preburst_online_counts before{};
    preburst_online_counts after{};

    // A saved entry by its name.
    choose("Local");
    CHECK(server(&host, &port) == 1);
    CHECK(host == "127.0.0.1" && port == 9300);
    choose("Quoted \"one\"");
    CHECK(server(&host, &port) == 1);
    CHECK(host == "127.0.0.2" && port == 9103);
    choose("Bad host");
    CHECK(server(&host, &port) == 0);
    CHECK(logged("line 26"));

    // Made on the first connect and kept with the entry, private, written whole; the same one on the next.
    choose("Local");
    preburst_online_get_counts(&before);
    CHECK(preburst_online_license(&license) == 1);
    CHECK(preburst_online_license_in_use() == 1);
    CHECK(is_made(license));
    CHECK(!same(license, kept_in_memory));
    preburst_online_get_counts(&after);
    CHECK(after.licenses_made == before.licenses_made + 1);
    const fs::path file = root / "servers" / "Local" / "license.toml";
    CHECK(fs::exists(file));
    const std::string text = read_text(file);
    CHECK(text.find(std::string("serial = \"") + license.serial + "\"") != std::string::npos);
    CHECK(text.find(std::string("access_key = \"") + license.access_key + "\"") != std::string::npos);
    CHECK(text.find(std::string("password = \"") + license.password + "\"") != std::string::npos);
    CHECK(!has_tmp(root));
#if !defined(_WIN32)
    CHECK(mode_of(file) == 0600);
    CHECK(mode_of(root / "servers") == 0700);
    CHECK(mode_of(root / "servers" / "Local") == 0700);
#endif
    preburst_license again{};
    CHECK(preburst_online_license(&again) == 1);
    CHECK(same(license, again));
    preburst_online_get_counts(&after);
    CHECK(after.licenses_made == before.licenses_made + 1);
    CHECK(after.licenses_given == before.licenses_given + 2);
    // Nothing of it in the config folder, where the entries are.
    CHECK(read_text(root / "config" / "servers.toml").find(license.access_key) == std::string::npos);

    // The character's own: none given, none in use, no folder made for it.
    choose("Card");
    CHECK(server(&host, &port) == 1);
    CHECK(host == "10.0.0.1" && port == 9400);
    CHECK(preburst_online_license(&license) == 0);
    CHECK(preburst_online_license_in_use() == 0);
    CHECK(!fs::exists(root / "servers" / "Card"));

    // Its own license: none until its file is written, then that one, lower-case hexadecimal too; a bad one refused.
    choose("Mine fixed");
    CHECK(server(&host, &port) == 1);
    CHECK(host == "localhost" && port == 9103);
    CHECK(preburst_online_license(&license) == 0);
    CHECK(preburst_online_license_in_use() == 0);
    CHECK(!fs::exists(root / "servers" / "Mine_fixed" / "license.toml"));
    write_text(root / "servers" / "Mine_fixed" / "license.toml",
               "serial = \"0badc0de\"\naccess_key = \"123456789012\"\npassword = \"Pass1\"\n");
    CHECK(preburst_online_license(&license) == 1);
    CHECK(preburst_online_license_in_use() == 1);
    CHECK(std::strcmp(license.serial, "0badc0de") == 0);
    CHECK(std::strcmp(license.access_key, "123456789012") == 0);
    CHECK(std::strcmp(license.password, "Pass1") == 0);
    for (const char* bad : {"serial = \"00000000\"\naccess_key = \"123456789012\"\npassword = \"Pass1\"\n",
                            "serial = \"0BADC0DG\"\naccess_key = \"123456789012\"\npassword = \"Pass1\"\n",
                            "serial = \"0BADC0DE\"\naccess_key = \"12345678901\"\npassword = \"Pass1\"\n",
                            "serial = \"0BADC0DE\"\naccess_key = \"123456789012\"\npassword = \"\"\n",
                            "serial = \"0BADC0DE\"\naccess_key = \"123456789012\"\npassword = \"Pass word\"\n"}) {
        write_text(root / "servers" / "Mine_fixed" / "license.toml", bad);
        CHECK(preburst_online_license(&license) == 0);
        CHECK(preburst_online_license_in_use() == 0);
    }

    // A name that would leave the folder is made safe: "../up" keeps its license in servers/.._up.
    choose("../up");
    CHECK(preburst_online_license(&license) == 1);
    CHECK(fs::exists(root / "servers" / ".._up" / "license.toml"));
    CHECK(!fs::exists(root / "up"));
    CHECK(logged("colour"));

    // A server not saved keeps its license under <host>_<port>.
    choose("127.0.0.1:9500");
    CHECK(preburst_online_license(&license) == 1);
    CHECK(fs::exists(root / "servers" / "127.0.0.1_9500" / "license.toml"));

    // No server chosen: nothing given, nothing in use, nothing made.
    choose("");
    preburst_online_get_counts(&before);
    CHECK(server(&host, &port) == 0);
    CHECK(preburst_online_license(&license) == 0);
    CHECK(preburst_online_license_in_use() == 0);
    preburst_online_get_counts(&after);
    CHECK(after.refused == before.refused + 1 && after.connects == before.connects);
    CHECK(after.licenses_made == before.licenses_made && after.licenses_given == before.licenses_given);

    // No license's value reached the log.
    for (const fs::path& made :
         {root / "servers" / "Local" / "license.toml", root / "servers" / "127.0.0.1_9500" / "license.toml"}) {
        const std::string kept = read_text(made);
        for (const char* key : {"serial = \"", "access_key = \"", "password = \""}) {
            const size_t at = kept.find(key);
            CHECK(at != std::string::npos);
            if (at == std::string::npos)
                continue;
            const size_t begin = at + std::strlen(key);
            const std::string value = kept.substr(begin, kept.find('"', begin) - begin);
            CHECK(!value.empty() && !logged(value.c_str()));
        }
    }
    CHECK(!logged(kept_in_memory.serial) && !logged(kept_in_memory.access_key) && !logged(kept_in_memory.password));
    CHECK(!logged("123456789012") && !logged("Pass1"));
    sl_fs_shutdown();
}

// The server list of the game's online flow (seam/online_scenes.cpp): servers.toml's usable entries in the file's
// order, the first of a name, and the chosen address first when no entry saves it; an address added is checked,
// saved once as host:port with servers.toml written whole, and chosen; one there already, by name or by host and
// port, is chosen as it is.
void server_list(const fs::path& root) {
    const fs::path file = root / "config" / "servers.toml";
    write_text(file, "[[server]]\n"
                     "name = \"Local\"\n"
                     "host = \"127.0.0.1\"\n"
                     "port = 9300\n"
                     "[[server]]\n"
                     "name = \"Bad host\"\n"
                     "host = \"a b\"\n"
                     "[[server]]\n"
                     "name = \"Local\"\n"
                     "host = \"127.0.0.9\"\n"
                     "[[server]]\n"
                     "name = \"Other\"\n"
                     "host = \"other.invalid\"\n"
                     "port = 9100");
    const std::string root_str = root.string();
    sl_fs_desc desc{};
    desc.io_threads = 1;
    desc.user_root = root_str.c_str();
    CHECK(sl_fs_init(&desc) == SL_OK);
    preburst_online_choice list[8];
    int32_t chosen = 5;

    choose("");
    CHECK(preburst_online_servers(list, 8, &chosen) == 2);
    CHECK(chosen == -1);
    CHECK(std::strcmp(list[0].name, "Local") == 0 && std::strcmp(list[0].host, "127.0.0.1") == 0);
    CHECK(list[0].port == 9300);
    CHECK(std::strcmp(list[1].name, "Other") == 0 && std::strcmp(list[1].host, "other.invalid") == 0);
    CHECK(list[1].port == 9100);
    choose("Other");
    CHECK(preburst_online_servers(list, 8, &chosen) == 2 && chosen == 1);
    choose("127.0.0.1:9500");
    CHECK(preburst_online_servers(list, 8, &chosen) == 3 && chosen == 0);
    CHECK(std::strcmp(list[0].name, "127.0.0.1:9500") == 0 && list[0].port == 9500);
    CHECK(std::strcmp(list[1].name, "Local") == 0 && std::strcmp(list[2].name, "Other") == 0);
    CHECK(preburst_online_servers(list, 1, &chosen) == 1 && chosen == 0);
    CHECK(std::strcmp(list[0].name, "127.0.0.1:9500") == 0);

    // Not an address: refused, and nothing written or chosen.
    const std::string before = read_text(file);
    for (const char* bad : {"", "a b", "host:0", "host:65536", "host:", ":9100", "host:12x", "host;rm"}) {
        CHECK(preburst_online_address_valid(bad) == 0);
        CHECK(preburst_online_add(bad) == -1);
    }
    CHECK(read_text(file) == before);
    CHECK(chosen_name() == "127.0.0.1:9500");

    // There already, by host and port or by name: chosen as it is, nothing written.
    CHECK(preburst_online_add("127.0.0.1:9300") == 1);
    CHECK(chosen_name() == "Local");
    CHECK(read_text(file) == before);

    // New: saved as host:port after what the file holds, whole, and chosen, once.
    CHECK(preburst_online_address_valid("localhost") == 1);
    CHECK(preburst_online_add("localhost") == 1);
    CHECK(chosen_name() == "localhost:9103");
    const std::string after = read_text(file);
    CHECK(after == before + "\n\n[[server]]\nname = \"localhost:9103\"\nhost = \"localhost\"\nport = 9103\n");
    CHECK(!has_tmp(root / "config"));
    CHECK(preburst_online_add("localhost:9103") == 1);
    CHECK(preburst_online_add("localhost") == 1);
    CHECK(read_text(file) == after);
    CHECK(preburst_online_servers(list, 8, &chosen) == 3 && chosen == 2);
    CHECK(std::strcmp(list[2].name, "localhost:9103") == 0 && list[2].port == 9103);
    std::string host;
    uint16_t port = 0;
    CHECK(server(&host, &port) == 1);
    CHECK(host == "localhost" && port == 9103);
    // Its license is kept where the address's was before it was saved: servers/localhost_9103.
    preburst_license license{};
    CHECK(preburst_online_license(&license) == 1);
    CHECK(fs::exists(root / "servers" / "localhost_9103" / "license.toml"));
    CHECK(read_text(file).find(license.access_key) == std::string::npos);

    // An empty servers.toml, and none: the first entry starts the file.
    fs::remove(file);
    CHECK(preburst_online_add("10.0.0.2:9000") == 1);
    CHECK(read_text(file) == "[[server]]\nname = \"10.0.0.2:9000\"\nhost = \"10.0.0.2\"\nport = 9000\n");
    CHECK(preburst_online_servers(list, 8, &chosen) == 1 && chosen == 0);

    // Full server preset CRUD (nickname, edit/rename with license migration, delete) and Hunter's License helpers.
    {
        preburst_online_entry preset{};
        std::strcpy(preset.name, "Ephinea GC");
        std::strcpy(preset.host, "gc.example.org");
        preset.port = 9103;
        preset.license_mode = PREBURST_LICENSE_FIXED;
        CHECK(preburst_online_save_entry(nullptr, &preset) == 1);
        CHECK(chosen_name() == "Ephinea GC");

        preburst_online_entry entries[8];
        int32_t sel = -1;
        CHECK(preburst_online_list(entries, 8, &sel) == 2 && sel == 1);
        CHECK(std::strcmp(entries[1].name, "Ephinea GC") == 0);
        CHECK(entries[1].license_mode == PREBURST_LICENSE_FIXED);

        // 10-digit GC portal decimal (including dashed XX-XXXX-XXXX) <-> 8-hex serial normalization.
        char norm[9] = "";
        char bad_norm[9] = "";
        char dec[11] = "";
        CHECK(preburst_online_normalize_serial("0195948557", norm) == 1);
        CHECK(std::strcmp(norm, "0BADF00D") == 0);
        CHECK(preburst_online_normalize_serial("01-9594-8557", norm) == 1);
        CHECK(std::strcmp(norm, "0BADF00D") == 0);
        preburst_online_serial_to_decimal("0badf00d", dec);
        CHECK(std::strcmp(dec, "0195948557") == 0);
        CHECK(preburst_online_normalize_serial("00000000", bad_norm) == 0);
        CHECK(preburst_online_normalize_serial("0000000000", bad_norm) == 0);

        // Set license using normalized serial and Schthack-style 12-char alphanumeric access key.
        preburst_license manual{};
        std::strcpy(manual.serial, norm);
        std::strcpy(manual.access_key, "AbCd1234EfGh");
        std::strcpy(manual.password, "Hunter7");
        CHECK(preburst_online_license_valid(&manual) == 1);
        CHECK(preburst_online_set_license("Ephinea GC", &manual) == 1);
        preburst_license got{};
        CHECK(preburst_online_get_license("Ephinea GC", &got) == 1);
        CHECK(std::strcmp(got.serial, "0BADF00D") == 0);
        CHECK(std::strcmp(got.access_key, "AbCd1234EfGh") == 0);
        CHECK(std::strcmp(got.password, "Hunter7") == 0);
        CHECK(!logged("0BADF00D") && !logged("AbCd1234EfGh") && !logged("Hunter7"));

        // Rename preset and verify license migrated to new folder.
        preburst_online_entry renamed = preset;
        std::strcpy(renamed.name, "Sylverant");
        renamed.port = 9200;
        CHECK(preburst_online_save_entry("Ephinea GC", &renamed) == 1);
        CHECK(chosen_name() == "Sylverant");
        preburst_license migrated{};
        CHECK(preburst_online_get_license("Sylverant", &migrated) == 1);
        CHECK(same(got, migrated));

        // Duplicate rename is rejected (-2).
        preburst_online_entry dup = renamed;
        std::strcpy(dup.name, "10.0.0.2:9000");
        CHECK(preburst_online_save_entry("Sylverant", &dup) == -2);

        // Regenerate fresh license and confirm it persists and never logs.
        preburst_license fresh{};
        CHECK(preburst_online_generate_license("Sylverant", &fresh) == 1);
        CHECK(is_made(fresh));
        CHECK(!same(fresh, migrated));
        preburst_license reread{};
        CHECK(preburst_online_get_license("Sylverant", &reread) == 1);
        CHECK(same(fresh, reread));
        CHECK(!logged(fresh.serial) && !logged(fresh.access_key) && !logged(fresh.password));

        // Delete preset and verify selection moves cleanly.
        CHECK(preburst_online_delete_entry("Sylverant") == 1);
        CHECK(preburst_online_delete_entry("Sylverant") == 0);
        CHECK(preburst_online_list(entries, 8, &sel) == 1 && sel == 0);
        CHECK(chosen_name() == "10.0.0.2:9000");
    }

    // Multi-seat Hunter's Licenses ([seat.2]..[seat.4]) inside the single user:servers/<entry>/license.toml.
    {
        preburst_online_entry split_srv{};
        std::strcpy(split_srv.name, "SplitTest");
        std::strcpy(split_srv.host, "127.0.0.1");
        split_srv.port = 9103;
        split_srv.license_mode = PREBURST_LICENSE_MADE;
        CHECK(preburst_online_save_entry(nullptr, &split_srv) == 1);
        choose("SplitTest");

        // User sets P2 manually before P1 is generated: P1 auto-generation on connect must preserve P2 verbatim.
        preburst_license manual_p2{};
        std::strcpy(manual_p2.serial, "2222BBBB");
        std::strcpy(manual_p2.access_key, "222233334444");
        std::strcpy(manual_p2.password, "TwoPass2");
        CHECK(preburst_online_set_seat_license("SplitTest", 1, &manual_p2) == 1);

        preburst_license p1{};
        preburst_license p2{};
        preburst_license p3{};
        CHECK(preburst_online_seat_license(0, &p1) == 1);
        CHECK(preburst_online_seat_license(1, &p2) == 1);
        CHECK(preburst_online_seat_license(2, &p3) == 1);
        CHECK(is_made(p1));
        CHECK(same(p2, manual_p2)); // user-set license never overwritten on "made" server
        CHECK(is_made(p3));
        CHECK(std::strcmp(p1.serial, p2.serial) != 0);
        CHECK(std::strcmp(p1.serial, p3.serial) != 0);
        CHECK(std::strcmp(p2.serial, p3.serial) != 0);

        const fs::path split_file = root / "servers" / "SplitTest" / "license.toml";
        const std::string split_text = read_text(split_file);
        CHECK(split_text.find("[seat.2]") != std::string::npos);
        CHECK(split_text.find("[seat.3]") != std::string::npos);
        CHECK(split_text.find("[seat.4]") == std::string::npos);
        // Single license file only (no per-seat extra files).
        int file_count = 0;
        for (const auto& entry : fs::directory_iterator(root / "servers" / "SplitTest"))
            if (entry.is_regular_file())
                ++file_count;
        CHECK(file_count == 1);
        CHECK(!logged(manual_p2.serial) && !logged(manual_p2.access_key) && !logged(manual_p2.password));
        CHECK(!logged(p3.serial) && !logged(p3.access_key) && !logged(p3.password));

        // Duplicate serial across active seats is refused by validation.
        char err[192] = "";
        CHECK(preburst_online_validate_party_licenses("SplitTest", 3, nullptr, err, sizeof err) == 1);
        CHECK(preburst_online_set_seat_license("SplitTest", 2, &manual_p2) == 1);
        CHECK(preburst_online_validate_party_licenses("SplitTest", 3, nullptr, err, sizeof err) == 0);
        CHECK(std::strstr(err, "share the same") != nullptr);

        // "fixed" server requires every active seat to be configured; missing seat is rejected.
        preburst_online_entry fixed_srv{};
        std::strcpy(fixed_srv.name, "FixedSplit");
        std::strcpy(fixed_srv.host, "127.0.0.1");
        fixed_srv.port = 9104;
        fixed_srv.license_mode = PREBURST_LICENSE_FIXED;
        CHECK(preburst_online_save_entry(nullptr, &fixed_srv) == 1);
        CHECK(preburst_online_set_seat_license("FixedSplit", 0, &p1) == 1);
        CHECK(preburst_online_validate_party_licenses("FixedSplit", 2, nullptr, err, sizeof err) == 0);
        CHECK(std::strstr(err, "Player 2") != nullptr);
        CHECK(preburst_online_set_seat_license("FixedSplit", 1, &manual_p2) == 1);
        CHECK(preburst_online_validate_party_licenses("FixedSplit", 2, nullptr, err, sizeof err) == 1);

        // "save" server validates per-card licenses and rejects identical card serials across active seats.
        preburst_online_entry save_srv{};
        std::strcpy(save_srv.name, "SaveSplit");
        std::strcpy(save_srv.host, "127.0.0.1");
        save_srv.port = 9105;
        save_srv.license_mode = PREBURST_LICENSE_SAVE;
        CHECK(preburst_online_save_entry(nullptr, &save_srv) == 1);
        preburst_license cards[2]{};
        cards[0] = p1;
        CHECK(preburst_online_validate_party_licenses("SaveSplit", 2, cards, err, sizeof err) == 0);
        cards[1] = p1; // duplicate serial from same memory card
        CHECK(preburst_online_validate_party_licenses("SaveSplit", 2, cards, err, sizeof err) == 0);
        cards[1] = manual_p2; // distinct card license (e.g. Slot B)
        CHECK(preburst_online_validate_party_licenses("SaveSplit", 2, cards, err, sizeof err) == 1);
    }

    // Named per-player license profiles ([[profile]] + [seats]) in a single license.toml for pre-registered servers.
    {
        preburst_online_entry prereg{};
        std::strcpy(prereg.name, "SchthackPreReg");
        std::strcpy(prereg.host, "pso.schthack.com");
        prereg.port = 9103;
        prereg.license_mode = PREBURST_LICENSE_FIXED;
        CHECK(preburst_online_save_entry(nullptr, &prereg) == 1);
        choose("SchthackPreReg");

        // 1P validation rejects an unconfigured fixed server cleanly before connecting.
        char err[224] = "";
        CHECK(preburst_online_validate_party_licenses("SchthackPreReg", 1, nullptr, err, sizeof err) == 0);
        CHECK(std::strstr(err, "Player 1") != nullptr);

        preburst_license_profile alice{};
        std::strcpy(alice.name, "Alice");
        std::strcpy(alice.license.serial, "0BADF00D");
        std::strcpy(alice.license.access_key, "ALICE1234567");
        std::strcpy(alice.license.password, "AlicePW1");

        preburst_license_profile bob{};
        std::strcpy(bob.name, "Bob");
        std::strcpy(bob.license.serial, "22334455");
        std::strcpy(bob.license.access_key, "BOB987654321");
        std::strcpy(bob.license.password, "BobPass2");

        preburst_license_profile charlie{};
        std::strcpy(charlie.name, "Charlie");
        std::strcpy(charlie.license.serial, "33333333");
        std::strcpy(charlie.license.access_key, "CHARLIE11111");
        std::strcpy(charlie.license.password, "Charl3");

        CHECK(preburst_online_save_profile("SchthackPreReg", nullptr, &alice) == 1);
        CHECK(preburst_online_save_profile("SchthackPreReg", nullptr, &bob) == 1);
        CHECK(preburst_online_save_profile("SchthackPreReg", nullptr, &charlie) == 1);

        // Assign Alice->P1, Bob->P2, Charlie->P3.
        CHECK(preburst_online_assign_seat_profile("SchthackPreReg", 0, "Alice") == 1);
        CHECK(preburst_online_assign_seat_profile("SchthackPreReg", 1, "Bob") == 1);
        CHECK(preburst_online_assign_seat_profile("SchthackPreReg", 2, "Charlie") == 1);

        preburst_license_profile listed[PREBURST_MAX_LICENSE_PROFILES]{};
        int32_t seat_map[4] = {-1, -1, -1, -1};
        CHECK(preburst_online_list_profiles("SchthackPreReg", listed, PREBURST_MAX_LICENSE_PROFILES, seat_map) == 3);
        CHECK(seat_map[0] == 0 && seat_map[1] == 1 && seat_map[2] == 2 && seat_map[3] == -1);

        // Single license.toml file with [seats] and [[profile]], owner-only permissions, zero credentials logged.
        const fs::path prereg_file = root / "servers" / "SchthackPreReg" / "license.toml";
        const std::string prereg_text = read_text(prereg_file);
        CHECK(prereg_text.find("[seats]") != std::string::npos);
        CHECK(prereg_text.find("[[profile]]") != std::string::npos);
        CHECK(prereg_text.find("p1 = \"Alice\"") != std::string::npos);
        CHECK(prereg_text.find("p2 = \"Bob\"") != std::string::npos);
        CHECK(prereg_text.find("p3 = \"Charlie\"") != std::string::npos);
        int prereg_files = 0;
        for (const auto& e : fs::directory_iterator(root / "servers" / "SchthackPreReg"))
            if (e.is_regular_file())
                ++prereg_files;
        CHECK(prereg_files == 1);
#if !defined(_WIN32)
        CHECK(mode_of(prereg_file) == 0600);
#endif
        CHECK(!logged("0BADF00D") && !logged("ALICE1234567") && !logged("AlicePW1"));
        CHECK(!logged("22334455") && !logged("BOB987654321") && !logged("BobPass2"));

        // Automatic seat swap: assigning Bob to P1 swaps Alice into P2 without overwriting either account.
        CHECK(preburst_online_assign_seat_profile("SchthackPreReg", 0, "Bob") == 1);
        CHECK(preburst_online_list_profiles("SchthackPreReg", listed, PREBURST_MAX_LICENSE_PROFILES, seat_map) == 3);
        CHECK(seat_map[0] == 1 && seat_map[1] == 0 && seat_map[2] == 2);
        preburst_license p1_got{};
        preburst_license p2_got{};
        CHECK(preburst_online_seat_license(0, &p1_got) == 1);
        CHECK(preburst_online_seat_license(1, &p2_got) == 1);
        CHECK(std::strcmp(p1_got.serial, "22334455") == 0);
        CHECK(std::strcmp(p2_got.serial, "0BADF00D") == 0);
        CHECK(preburst_online_validate_party_licenses("SchthackPreReg", 3, nullptr, err, sizeof err) == 1);

        // Rename Alice -> AliceMain preserves P2 assignment; duplicate rename rejected (-2).
        preburst_license_profile renamed_alice = alice;
        std::strcpy(renamed_alice.name, "AliceMain");
        CHECK(preburst_online_save_profile("SchthackPreReg", "Alice", &renamed_alice) == 1);
        std::strcpy(renamed_alice.name, "Bob");
        CHECK(preburst_online_save_profile("SchthackPreReg", "AliceMain", &renamed_alice) == -2);
        CHECK(preburst_online_list_profiles("SchthackPreReg", listed, PREBURST_MAX_LICENSE_PROFILES, seat_map) == 3);
        CHECK(std::strcmp(listed[seat_map[1]].name, "AliceMain") == 0);

        // Duplicate serial across two named accounts reports both account names in validation error.
        preburst_license_profile clone_bob = charlie;
        std::strcpy(clone_bob.name, "CloneBob");
        std::strcpy(clone_bob.license.serial, "22334455");
        CHECK(preburst_online_save_profile("SchthackPreReg", nullptr, &clone_bob) == 1);
        CHECK(preburst_online_assign_seat_profile("SchthackPreReg", 2, "CloneBob") == 1);
        CHECK(preburst_online_validate_party_licenses("SchthackPreReg", 3, nullptr, err, sizeof err) == 0);
        CHECK(std::strstr(err, "Bob") != nullptr && std::strstr(err, "CloneBob") != nullptr);

        // Delete CloneBob unassigns P3 while preserving P1 (Bob) and P2 (AliceMain).
        CHECK(preburst_online_delete_profile("SchthackPreReg", "CloneBob") == 1);
        CHECK(preburst_online_list_profiles("SchthackPreReg", listed, PREBURST_MAX_LICENSE_PROFILES, seat_map) == 3);
        CHECK(seat_map[0] == 1 && seat_map[1] == 0 && seat_map[2] == -1);
        CHECK(preburst_online_validate_party_licenses("SchthackPreReg", 2, nullptr, err, sizeof err) == 1);
        CHECK(preburst_online_validate_party_licenses("SchthackPreReg", 3, nullptr, err, sizeof err) == 0);

        // Server rename migrates all named profiles & seat assignments cleanly.
        preburst_online_entry renamed_srv = prereg;
        std::strcpy(renamed_srv.name, "Schthack GC");
        CHECK(preburst_online_save_entry("SchthackPreReg", &renamed_srv) == 1);
        CHECK(preburst_online_list_profiles("Schthack GC", listed, PREBURST_MAX_LICENSE_PROFILES, seat_map) == 3);
        CHECK(seat_map[0] == 1 && std::strcmp(listed[seat_map[0]].name, "Bob") == 0);
        CHECK(seat_map[1] == 0 && std::strcmp(listed[seat_map[1]].name, "AliceMain") == 0);
    }

    choose("");
    sl_fs_shutdown();
}

} // namespace

int main() {
    const fs::path root = fs::path(PREBURST_ONLINE_STORE_DIR);
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    sl_init_desc init{};
    init.app_name = "preburst-online-store";
    init.log_level = SL_LOG_INFO;
    init.flags = SL_INIT_NO_LOG_FILE | SL_INIT_NO_CRASH_HANDLER;
    CHECK(sl_init(&init) == SL_OK);
    sl_log_set_console(0);
    sl_log_sink sink{};
    CHECK(sl_log_add_sink(keep_record, nullptr, &sink) == SL_OK);
    CHECK(preburst_online_register() == SL_OK);
    CHECK(sl_settings_find("port.online.server").id != 0);

    preburst_license kept{};
    without_user_folders(&kept);
    with_user_folders(root, kept);
    server_list(root);

    sl_log_remove_sink(sink);
    sl_shutdown();
    fs::remove_all(root, ec);
    if (failures != 0) {
        std::printf("preburst_online_store: %d failed\n", failures);
        return 1;
    }
    std::printf("preburst_online_store: ok\n");
    return 0;
}
