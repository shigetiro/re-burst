// Online play's store (seam/online.cpp), without the game and without a server: port.online.server's choice, read from
// config:servers.toml or taken as host[:port]; each entry's Hunter's License, made on its first connect and kept in
// user:servers/<entry>/license.toml, written whole (no .tmp left) in folders of mode 0700 and a file of 0600 on POSIX
// hosts, the same license given again, a fixed one read and a bad one refused, an entry that takes the character's own
// ("save") given none; with no server chosen nothing is given, so the game looks no name up; a run without user folders
// keeps a made license in memory; and no license's value reaches the log. The user folders are the test's own, under
// the build's tmp folder, never the player's.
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
    struct stat info {};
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
    sl_fs_desc desc{};
    desc.io_threads = 1;
    desc.user_root = root.c_str();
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
    for (const fs::path& made : {root / "servers" / "Local" / "license.toml",
                                 root / "servers" / "127.0.0.1_9500" / "license.toml"}) {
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
