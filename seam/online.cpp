// SPDX-License-Identifier: GPL-3.0-or-later
// Online play (preburst_seam.h, Online play): the server the title's ONLINE GAME connects to and the Hunter's License
// it logs in with, in place of the console's chain to Sega's servers (docs/architecture.md, Online play). The server is
// the port setting port.online.server: the name of an entry in the user's config:servers.toml, or host[:port], 9103,
// the US servers' port, when the port is left out. Its license comes from the entry's `license`:
// - "made", the default: made for the entry on its first connect, a serial of 8 hexadecimal digits (not 0), an access
//   key of 12 digits and a password of 8 letters and digits from the host's random source, and kept with it;
// - "save": the character's own, from its save (a console's, imported with sl-card, or the last one used): the game's
//   own scenes take it, and ask for one when the character has none;
// - "fixed": the serial, access key and password the player wrote in the entry's license file, as for a console's.
// A server named by host[:port] and not saved gets a made license, kept under "<host>_<port>".
//
// The entries hold no secret, so the config folder, which players share and back up in the open, keeps them. Each
// entry's license is a server's account key, which cannot be fetched again once lost, so it goes in the data folder,
// user:servers/<entry>/license.toml, written atomically, in a folder only its owner may enter (mode 0700) and readable
// by its owner alone (0600) on POSIX hosts; never in settings.toml, the log or a recording. <entry> is the entry's name
// with every character but letters, digits, '-', '_' and '.' made '_'. A run without the user folders (headless) keeps
// a made license in memory for the run alone.
//
// The game's thread calls in here (the overrides of TProtocol::set_server_info, open_enter_serial_access_scene and
// store_serial_access_key), and the main thread registers the setting. Nothing here takes the game's heap: the host's
// random source is read inside a host scope.
#include "preburst_seam.h"

#include <sonar/alloc.h>
#include <sonar/fs.h>
#include <sonar/log.h>
#include <sonar/settings.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>

#if !defined(_WIN32) && !defined(__DREAMCAST__)
#include <sys/stat.h>
#endif

namespace {

constexpr const char* module = "preburst.online";
constexpr uint16_t default_port = 9103; // the port of the game's own servers, US and Europe alike
constexpr size_t name_max = 64;         // an entry's name, and its folder's
constexpr size_t host_max = 255;        // a host as the file holds it; the game takes 31 (preburst_online_server)
#if defined(__DREAMCAST__)
constexpr size_t file_max = 8 * 1024; // servers.toml, and a license file
#else
constexpr size_t file_max = 64 * 1024; // servers.toml, and a license file
#endif

enum class Source { made, save, fixed };

struct Entry {
    char name[name_max + 1];   // as the file or the setting names it
    char folder[name_max + 1]; // the name made safe for a folder's
    char host[host_max + 1];
    uint16_t port;
    Source source;
};

sl_setting server_setting;

std::atomic<uint32_t> connects{0};
std::atomic<uint32_t> refused{0};
std::atomic<uint32_t> connected{0};
std::atomic<uint32_t> licenses_made{0};
std::atomic<uint32_t> licenses_given{0};
std::atomic<int32_t> last_result{-1};
std::atomic<int32_t> license_in_use{0};

constexpr uint32_t max_license_seats = 4;
constexpr uint32_t max_license_profiles = PREBURST_MAX_LICENSE_PROFILES;

struct ProfileEntry {
    preburst_license_profile profile;
    bool present;
    bool valid;
    bool legacy_default; // synthesized from legacy top-level or [seat.N]
};

// All Hunter's License profiles and seat assignments stored inside one user:servers/<entry>/license.toml.
// Supports both:
//  - Legacy / auto-generated format: top-level P1 + optional [seat.2]..[seat.4] (named_layout == false)
//  - Named accounts format: [seats] (p1..p4 = "<name>") + [[profile]] entries (named_layout == true)
struct LicenseStore {
    ProfileEntry profiles[max_license_profiles];
    uint32_t profile_count;
    int32_t seat_profile[max_license_seats]; // index into profiles[], or -1 if unassigned
    bool named_layout;

    LicenseStore() : profiles{}, profile_count(0), seat_profile{-1, -1, -1, -1}, named_layout(false) {}
};

// A license store kept in memory in a run without user folders, by the entry's folder name.
struct KeptLicense {
    char folder[name_max + 1];
    LicenseStore store;
};
KeptLicense kept[8];
uint32_t kept_count;

// The text of a file read whole (servers.toml, a license file), guarded by online_mutex so the game thread and the
// main-thread Online UI page can share servers.toml and license files safely.
std::mutex online_mutex;
char file_text[file_max + 1];

// Writes escaped TOML basic string (`\"` and `\\`) into dst; returns bytes written or -1 on overflow.
int write_toml_string(char* dst, size_t cap, const char* src) {
    size_t n = 0;
    if (n + 1 >= cap)
        return -1;
    dst[n++] = '"';
    for (const char* p = src; *p != '\0'; ++p) {
        if (*p == '"' || *p == '\\') {
            if (n + 2 >= cap)
                return -1;
            dst[n++] = '\\';
            dst[n++] = *p;
        } else if ((unsigned char)*p >= 0x20u && (unsigned char)*p < 0x7Fu) {
            if (n + 1 >= cap)
                return -1;
            dst[n++] = *p;
        }
    }
    if (n + 2 > cap)
        return -1;
    dst[n++] = '"';
    dst[n] = '\0';
    return static_cast<int>(n);
}

const char* source_name(Source s) {
    switch (s) {
    case Source::save: return "save";
    case Source::fixed: return "fixed";
    default: return "made";
    }
}

Source source_from_u8(uint8_t mode) {
    switch (mode) {
    case PREBURST_LICENSE_SAVE: return Source::save;
    case PREBURST_LICENSE_FIXED: return Source::fixed;
    default: return Source::made;
    }
}

uint8_t source_to_u8(Source s) {
    switch (s) {
    case Source::save: return PREBURST_LICENSE_SAVE;
    case Source::fixed: return PREBURST_LICENSE_FIXED;
    default: return PREBURST_LICENSE_MADE;
    }
}

// Writes all entries to config:servers.toml atomically. Caller holds online_mutex.
bool write_all_servers(const Entry* entries, uint32_t count) {
    size_t pos = 0;
    char buf[file_max + 1];
    for (uint32_t i = 0; i < count; ++i) {
        char qname[name_max * 2 + 4];
        char qhost[host_max * 2 + 4];
        if (write_toml_string(qname, sizeof qname, entries[i].name) < 0 ||
            write_toml_string(qhost, sizeof qhost, entries[i].host) < 0)
            return false;
        const int written = std::snprintf(
            buf + pos, sizeof buf - pos, "%s[[server]]\nname = %s\nhost = %s\nport = %u\nlicense = \"%s\"\n",
            i == 0 ? "" : "\n", qname, qhost, (unsigned)entries[i].port, source_name(entries[i].source));
        if (written <= 0 || pos + (size_t)written >= sizeof buf)
            return false;
        pos += (size_t)written;
    }
    const sl_result result = sl_fs_write_atomic("config:servers.toml", buf, pos);
    if (result != SL_OK) {
        SL_WARN(module, "servers.toml cannot be written (%s)", sl_result_string(result));
        return false;
    }
    return true;
}

void copy_text(char* out, size_t capacity, const char* text, size_t length) {
    if (length >= capacity)
        length = capacity - 1;
    std::memcpy(out, text, length);
    out[length] = '\0';
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_alnum(char c) { return is_digit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

// The name made safe for a folder's: letters, digits, '-', '_' and '.' as they are, others '_', at most name_max
// characters; "", "." and ".." are none.
bool make_folder(const char* name, char* out) {
    size_t n = 0;
    for (; name[n] != '\0' && n < name_max; n++) {
        const char c = name[n];
        out[n] = (is_alnum(c) || c == '-' || c == '_' || c == '.') ? c : '_';
    }
    out[n] = '\0';
    return n != 0 && std::strcmp(out, ".") != 0 && std::strcmp(out, "..") != 0;
}

// A host as the game's resolve_domain reads it: letters, digits, '.' and '-'.
bool valid_host(const char* host) {
    if (host[0] == '\0')
        return false;
    for (const char* c = host; *c != '\0'; c++)
        if (!is_alnum(*c) && *c != '.' && *c != '-')
            return false;
    return true;
}

// One value of a TOML subset: `key = "text"` (with \" and \\) or `key = 123`, under `[[table]]` or `[table]` headers,
// with `#` comments. Enough for servers.toml and a license file; anything else is a line the log names and skips.
struct TomlValue {
    const char* table; // the table's name, "" before any header
    bool array_start;  // the line was a `[[table]]` header, which starts a new element (key and text are empty)
    const char* key;
    const char* text; // a string's text, or the integer's digits
    bool is_integer;
};

// Calls `fn` for each header and key of `text` (NUL-terminated, which it writes in place), in order. A line that does
// not parse is logged with its number, `what` naming the file, and skipped.
template <typename Fn>
void parse_toml(char* text, const char* what, Fn fn) {
    char table[64] = "";
    uint32_t line_number = 0;
    for (char* line = text; line != nullptr;) {
        char* end = std::strchr(line, '\n');
        char* next = nullptr;
        if (end != nullptr) {
            *end = '\0';
            next = end + 1;
        }
        line_number++;
        char* p = line;
        while (is_space(*p))
            p++;
        bool bad = false;
        if (*p == '\0' || *p == '#') {
        } else if (*p == '[') {
            const bool array = p[1] == '[';
            char* name = p + (array ? 2 : 1);
            char* close = std::strchr(name, ']');
            if (close == nullptr || (array && close[1] != ']')) {
                bad = true;
            } else {
                *close = '\0';
                char* rest = close + (array ? 2 : 1);
                while (is_space(*rest))
                    rest++;
                if (*rest != '\0' && *rest != '#') {
                    bad = true;
                } else {
                    copy_text(table, sizeof table, name, std::strlen(name));
                    if (array)
                        fn(TomlValue{table, true, "", "", false});
                }
            }
        } else {
            char* key = p;
            while (is_alnum(*p) || *p == '_' || *p == '-')
                p++;
            char* key_end = p;
            while (is_space(*p))
                p++;
            if (key_end == key || *p != '=') {
                bad = true;
            } else {
                p++;
                while (is_space(*p))
                    p++;
                *key_end = '\0';
                if (*p == '"') {
                    // A basic string, unescaped in place.
                    char* out = ++p;
                    char* value = out;
                    while (*p != '\0' && *p != '"') {
                        if (*p == '\\' && (p[1] == '"' || p[1] == '\\'))
                            p++;
                        else if (*p == '\\')
                            break;
                        *out++ = *p++;
                    }
                    if (*p != '"') {
                        bad = true;
                    } else {
                        p++;
                        *out = '\0';
                        while (is_space(*p))
                            p++;
                        if (*p != '\0' && *p != '#')
                            bad = true;
                        else
                            fn(TomlValue{table, false, key, value, false});
                    }
                } else if (is_digit(*p)) {
                    char* value = p;
                    while (is_digit(*p))
                        p++;
                    char* value_end = p;
                    while (is_space(*p))
                        p++;
                    if (*p != '\0' && *p != '#') {
                        bad = true;
                    } else {
                        *value_end = '\0';
                        fn(TomlValue{table, false, key, value, true});
                    }
                } else {
                    bad = true;
                }
            }
        }
        if (bad)
            SL_WARN(module,
                    "%s, line %u: not a line this reads (`[[server]]`, `key = \"text\"` or `key = 123`); "
                    "skipped",
                    what, (unsigned)line_number);
        line = next;
    }
}

// Reads `path` whole into file_text, NUL-terminated. 0 when it is missing; -1, logged, when it cannot be read.
int read_file(const char* path, size_t* size) {
    sl_file file{};
    sl_result result = sl_fs_open(path, 0, &file);
    if (result == SL_ERROR_NOT_FOUND)
        return 0;
    if (result != SL_OK) {
        SL_WARN(module, "%s cannot be opened: %s", path, sl_result_string(result));
        return -1;
    }
    uint64_t length = 0;
    result = sl_fs_size(file, &length);
    if (result == SL_OK && length > file_max) {
        SL_WARN(module, "%s is larger than %u bytes, which is more than it can hold: not read", path,
                (unsigned)file_max);
        sl_fs_close(file);
        return -1;
    }
    size_t read = 0;
    if (result == SL_OK)
        result = sl_fs_read(file, 0, file_text, (size_t)length, &read);
    sl_fs_close(file);
    if (result != SL_OK) {
        SL_WARN(module, "%s cannot be read: %s", path, sl_result_string(result));
        return -1;
    }
    file_text[read] = '\0';
    if (std::strlen(file_text) != read) {
        SL_WARN(module, "%s holds a NUL byte: not read", path);
        return -1;
    }
    *size = read;
    return 1;
}

bool parse_port(const char* digits, uint16_t* port) {
    uint32_t value = 0;
    for (const char* c = digits; *c != '\0'; c++) {
        if (!is_digit(*c) || value > 65535)
            return false;
        value = value * 10 + (uint32_t)(*c - '0');
    }
    if (digits[0] == '\0' || value == 0 || value > 65535)
        return false;
    *port = (uint16_t)value;
    return true;
}

// Calls on_entry(const Entry&) for each [[server]] of config:servers.toml, in the file's order, its port 9103 when it
// gives none and its folder not yet made: 1, 0 when the file is missing, -1 when it cannot be read (logged).
template <typename Fn>
int each_saved(Fn on_entry) {
    size_t size = 0;
    const int read = read_file("config:servers.toml", &size);
    if (read <= 0)
        return read;
    Entry current{};
    bool in_server = false;
    auto finish = [&] {
        if (!in_server)
            return;
        if (current.port == 0)
            current.port = default_port;
        on_entry(static_cast<const Entry&>(current));
    };
    parse_toml(file_text, "servers.toml", [&](const TomlValue& value) {
        if (value.array_start) {
            finish();
            in_server = std::strcmp(value.table, "server") == 0;
            current = Entry{};
            current.source = Source::made;
            return;
        }
        if (!in_server || std::strcmp(value.table, "server") != 0)
            return;
        Entry& e = current;
        if (std::strcmp(value.key, "name") == 0 && !value.is_integer) {
            copy_text(e.name, sizeof e.name, value.text, std::strlen(value.text));
        } else if (std::strcmp(value.key, "host") == 0 && !value.is_integer) {
            copy_text(e.host, sizeof e.host, value.text, std::strlen(value.text));
        } else if (std::strcmp(value.key, "port") == 0 && value.is_integer) {
            if (!parse_port(value.text, &e.port)) {
                SL_WARN(module, "servers.toml: the port %s is not one from 1 to 65535", value.text);
                e.port = 0;
            }
        } else if (std::strcmp(value.key, "license") == 0 && !value.is_integer) {
            if (std::strcmp(value.text, "made") == 0)
                e.source = Source::made;
            else if (std::strcmp(value.text, "save") == 0)
                e.source = Source::save;
            else if (std::strcmp(value.text, "fixed") == 0)
                e.source = Source::fixed;
            else
                SL_WARN(module,
                        "servers.toml: license = \"%s\" is none of \"made\", \"save\" or \"fixed\"; \"made\" "
                        "is taken",
                        value.text);
        } else {
            SL_WARN(module, "servers.toml: %s is not a key of a [[server]] (name, host, port, license); ignored",
                    value.key);
        }
    });
    finish();
    return 1;
}

// The entry named `name` in config:servers.toml into *entry, the first of that name: 1, 0 when the file or the entry
// is missing, -1 when the entry is there but not usable (logged).
int find_saved(const char* name, Entry* entry) {
    bool found = false;
    const int read = each_saved([&](const Entry& e) {
        if (!found && std::strcmp(e.name, name) == 0) {
            found = true;
            *entry = e;
        }
    });
    if (read <= 0)
        return read;
    if (!found)
        return 0;
    if (!valid_host(entry->host)) {
        SL_WARN(module,
                "servers.toml: the server \"%s\" has no host, or one with characters other than letters, "
                "digits, '.' and '-'",
                name);
        return -1;
    }
    if (!make_folder(entry->name, entry->folder)) {
        SL_WARN(module, "servers.toml: the server \"%s\" has no name a folder can take", name);
        return -1;
    }
    return 1;
}

// host[:port], as port.online.server or the game's keyboard gives it, into *entry, its port 9103 when left out, named
// "<host>_<port>" as its folder: 1, or 0 when it is not one (unlogged; the caller says why).
bool parse_address(const char* text, Entry* entry) {
    char value[host_max + 8];
    const size_t length = std::strlen(text);
    if (length == 0 || length >= sizeof value)
        return false;
    std::memcpy(value, text, length + 1);
    *entry = Entry{};
    entry->source = Source::made;
    entry->port = default_port;
    char* colon = std::strrchr(value, ':');
    if (colon != nullptr) {
        *colon = '\0';
        if (!parse_port(colon + 1, &entry->port))
            return false;
    }
    if (!valid_host(value) || std::strlen(value) > host_max)
        return false;
    copy_text(entry->host, sizeof entry->host, value, std::strlen(value));
    char name[host_max + 8];
    std::snprintf(name, sizeof name, "%s_%u", entry->host, (unsigned)entry->port);
    copy_text(entry->name, sizeof entry->name, name, std::strlen(name));
    return make_folder(entry->name, entry->folder);
}

// The server port.online.server names: 1 with *entry filled, 0 when it names none (logged once a call, unless empty).
int chosen_server(Entry* entry) {
    if (server_setting.id == 0)
        return 0;
    char value[host_max + 8] = "";
    size_t length = 0;
    if (sl_settings_get_string(server_setting, value, sizeof value, &length) != SL_OK) {
        SL_WARN(module, "port.online.server is longer than %u characters: no server is chosen",
                (unsigned)(sizeof value - 1));
        return 0;
    }
    if (value[0] == '\0')
        return 0;
    const int saved = find_saved(value, entry);
    if (saved != 0)
        return saved > 0 ? 1 : 0;
    // host[:port], not saved.
    if (!parse_address(value, entry)) {
        SL_WARN(module,
                "port.online.server: \"%s\" is neither a server in servers.toml nor a host (letters, digits, "
                "'.' and '-') with an optional :port from 1 to 65535",
                value);
        return 0;
    }
    return 1;
}

// Normalizes a serial string entered as 10 decimal digits (GC box / Schthack / Sylverant format, optional dashes
// like 01-9594-8557) or 8 hex digits into internal uppercase 8-character hex. Returns true if valid and non-zero.
bool normalize_serial(const char* in, char out[9]) {
    if (in == nullptr)
        return false;
    char stripped[16];
    size_t len = 0;
    for (const char* p = in; *p != '\0'; ++p) {
        if (*p == ' ' || *p == '\t' || *p == '-')
            continue;
        if (len + 1 >= sizeof stripped)
            return false;
        stripped[len++] = *p;
    }
    stripped[len] = '\0';
    if (len == 10) {
        uint64_t dec = 0;
        for (size_t i = 0; i < 10; ++i) {
            if (!is_digit(stripped[i]))
                return false;
            dec = dec * 10 + (uint64_t)(stripped[i] - '0');
        }
        if (dec == 0 || dec > 0xFFFFFFFFu)
            return false;
        std::snprintf(out, 9, "%08X", (unsigned)dec);
        return true;
    }
    if (len == 8) {
        uint32_t hex = 0;
        for (size_t i = 0; i < 8; ++i) {
            const char c = stripped[i];
            const char u = (c >= 'a' && c <= 'f') ? (char)(c - 'a' + 'A') : c;
            if (!is_digit(u) && !(u >= 'A' && u <= 'F'))
                return false;
            hex = (hex << 4) | (uint32_t)(is_digit(u) ? u - '0' : u - 'A' + 10);
            out[i] = u;
        }
        out[8] = '\0';
        return hex != 0;
    }
    return false;
}

// Strips dashes and whitespace from an access key (e.g. XXXX-XXXX-XXXX -> XXXXXXXXXXXX).
bool normalize_access_key(const char* in, char out[13]) {
    if (in == nullptr)
        return false;
    size_t len = 0;
    for (const char* p = in; *p != '\0'; ++p) {
        if (*p == ' ' || *p == '\t' || *p == '-')
            continue;
        if (len >= 12 || !is_alnum(*p))
            return false;
        out[len++] = *p;
    }
    out[len] = '\0';
    return len == 12;
}

// Resolves a server name (either saved in servers.toml or host[:port]) to its Entry and folder. Caller holds lock.
bool resolve_server_entry(const char* name, Entry* out) {
    if (name == nullptr || name[0] == '\0')
        return chosen_server(out) != 0;
    const int saved = find_saved(name, out);
    if (saved > 0)
        return true;
    if (saved < 0)
        return false;
    return parse_address(name, out);
}

bool valid_license(const preburst_license& license) {
    if (std::strlen(license.serial) != 8 || std::strlen(license.access_key) != 12 || license.password[0] == '\0')
        return false;
    unsigned value = 0;
    for (const char* c = license.serial; *c != '\0'; c++) {
        const char u = (*c >= 'a' && *c <= 'f') ? (char)(*c - 'a' + 'A') : *c;
        if (!is_digit(u) && !(u >= 'A' && u <= 'F'))
            return false;
        value = value * 16 + (unsigned)(is_digit(u) ? u - '0' : u - 'A' + 10);
    }
    for (const char* c = license.access_key; *c != '\0'; c++)
        if (!is_alnum(*c))
            return false;
    for (const char* c = license.password; *c != '\0'; c++)
        if (!is_alnum(*c))
            return false;
    return value != 0;
}

// Maps a legacy TOML table name in license.toml to its seat index: "" -> 0 (P1), "seat.2" -> 1, "seat.3" -> 2,
// "seat.4" -> 3.
int license_table_seat(const char* table) {
    if (table[0] == '\0')
        return 0;
    if (std::strcmp(table, "seat.2") == 0)
        return 1;
    if (std::strcmp(table, "seat.3") == 0)
        return 2;
    if (std::strcmp(table, "seat.4") == 0)
        return 3;
    return -1;
}

int seats_key_index(const char* key) {
    if (std::strcmp(key, "p1") == 0)
        return 0;
    if (std::strcmp(key, "p2") == 0)
        return 1;
    if (std::strcmp(key, "p3") == 0)
        return 2;
    if (std::strcmp(key, "p4") == 0)
        return 3;
    return -1;
}

bool valid_profile_name(const char* name) {
    if (name == nullptr || name[0] == '\0')
        return false;
    size_t len = 0;
    bool has_non_space = false;
    for (const char* p = name; *p != '\0'; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c < 0x20u || c >= 0x7Fu)
            return false;
        if (c != ' ')
            has_non_space = true;
        if (++len >= sizeof(preburst_license_profile::name))
            return false;
    }
    return has_non_space;
}

void default_seat_profile_name(uint32_t seat, const LicenseStore& store, char out[33]) {
    char base[33];
    std::snprintf(base, sizeof base, "Player %u", (unsigned)(seat + 1));
    auto exists = [&](const char* candidate) -> bool {
        for (uint32_t i = 0; i < store.profile_count; ++i)
            if (std::strcmp(store.profiles[i].profile.name, candidate) == 0)
                return true;
        return false;
    };
    if (!exists(base)) {
        copy_text(out, 33, base, std::strlen(base));
        return;
    }
    for (uint32_t suffix = 2; suffix < 99; ++suffix) {
        std::snprintf(out, 33, "Player %u (%u)", (unsigned)(seat + 1), (unsigned)suffix);
        if (!exists(out))
            return;
    }
    copy_text(out, 33, base, std::strlen(base));
}

int32_t find_profile_index(const LicenseStore& store, const char* name) {
    if (name == nullptr || name[0] == '\0')
        return -1;
    for (uint32_t i = 0; i < store.profile_count; ++i)
        if (std::strcmp(store.profiles[i].profile.name, name) == 0)
            return static_cast<int32_t>(i);
    return -1;
}

const ProfileEntry* seat_entry(const LicenseStore& store, uint32_t seat) {
    if (seat >= max_license_seats)
        return nullptr;
    const int32_t idx = store.seat_profile[seat];
    if (idx < 0 || static_cast<uint32_t>(idx) >= store.profile_count)
        return nullptr;
    return &store.profiles[idx];
}

ProfileEntry* seat_entry_mut(LicenseStore& store, uint32_t seat) {
    if (seat >= max_license_seats)
        return nullptr;
    const int32_t idx = store.seat_profile[seat];
    if (idx < 0 || static_cast<uint32_t>(idx) >= store.profile_count)
        return nullptr;
    return &store.profiles[idx];
}

// Returns true when `store` can be serialized in the classic top-level + [seat.2..4] legacy format without losing
// profile names, extra profiles, or custom seat assignments.
bool can_write_legacy_layout(const LicenseStore& store) {
    if (store.named_layout)
        return false;
    bool used[max_license_profiles]{};
    for (uint32_t s = 0; s < max_license_seats; ++s) {
        const int32_t idx = store.seat_profile[s];
        if (idx < 0)
            continue;
        if (static_cast<uint32_t>(idx) >= store.profile_count || used[idx])
            return false;
        if (!store.profiles[idx].legacy_default)
            return false;
        used[idx] = true;
    }
    for (uint32_t i = 0; i < store.profile_count; ++i)
        if (store.profiles[i].valid && !used[i])
            return false;
    return true;
}

// Reads all profiles and seat assignments from `user:servers/<folder>/license.toml` into *store.
// Returns 1 if the file exists and was parsed, 0 if missing, -1 if it cannot be read.
int read_license_store(const char* folder, LicenseStore* store) {
    *store = LicenseStore{};
    char path[name_max + 64];
    std::snprintf(path, sizeof path, "user:servers/%s/license.toml", folder);
    size_t size = 0;
    const int read = read_file(path, &size);
    if (read <= 0)
        return read;

    preburst_license legacy_seats[max_license_seats]{};
    bool legacy_present[max_license_seats]{};
    char seat_names[max_license_seats][33]{};
    bool has_seats_table = false;
    bool has_profile_array = false;
    int32_t cur_profile = -1;

    parse_toml(file_text, path, [&](const TomlValue& value) {
        if (value.array_start) {
            if (std::strcmp(value.table, "profile") == 0) {
                has_profile_array = true;
                if (store->profile_count < max_license_profiles) {
                    cur_profile = static_cast<int32_t>(store->profile_count++);
                    store->profiles[cur_profile] = ProfileEntry{};
                } else {
                    cur_profile = -1;
                }
            } else {
                cur_profile = -1;
            }
            return;
        }
        if (value.is_integer)
            return;
        if (std::strcmp(value.table, "seats") == 0) {
            has_seats_table = true;
            const int seat = seats_key_index(value.key);
            if (seat >= 0 && seat < (int)max_license_seats)
                copy_text(seat_names[seat], sizeof seat_names[seat], value.text, std::strlen(value.text));
            return;
        }
        if (std::strcmp(value.table, "profile") == 0 && cur_profile >= 0) {
            ProfileEntry& pe = store->profiles[cur_profile];
            if (std::strcmp(value.key, "name") == 0) {
                pe.present = true;
                copy_text(pe.profile.name, sizeof pe.profile.name, value.text, std::strlen(value.text));
            } else if (std::strcmp(value.key, "serial") == 0) {
                pe.present = true;
                copy_text(pe.profile.license.serial, sizeof pe.profile.license.serial, value.text,
                          std::strlen(value.text));
            } else if (std::strcmp(value.key, "access_key") == 0) {
                pe.present = true;
                copy_text(pe.profile.license.access_key, sizeof pe.profile.license.access_key, value.text,
                          std::strlen(value.text));
            } else if (std::strcmp(value.key, "password") == 0) {
                pe.present = true;
                copy_text(pe.profile.license.password, sizeof pe.profile.license.password, value.text,
                          std::strlen(value.text));
            }
            return;
        }
        const int seat = license_table_seat(value.table);
        if (seat < 0 || seat >= (int)max_license_seats)
            return;
        preburst_license& dst = legacy_seats[seat];
        if (std::strcmp(value.key, "serial") == 0) {
            legacy_present[seat] = true;
            copy_text(dst.serial, sizeof dst.serial, value.text, std::strlen(value.text));
        } else if (std::strcmp(value.key, "access_key") == 0) {
            legacy_present[seat] = true;
            copy_text(dst.access_key, sizeof dst.access_key, value.text, std::strlen(value.text));
        } else if (std::strcmp(value.key, "password") == 0) {
            legacy_present[seat] = true;
            copy_text(dst.password, sizeof dst.password, value.text, std::strlen(value.text));
        }
    });
    std::memset(file_text, 0, size);

    if (has_profile_array || has_seats_table) {
        store->named_layout = true;
        for (uint32_t i = 0; i < store->profile_count; ++i) {
            ProfileEntry& pe = store->profiles[i];
            if (!valid_profile_name(pe.profile.name)) {
                char fallback[33];
                std::snprintf(fallback, sizeof fallback, "Account %u", (unsigned)(i + 1));
                copy_text(pe.profile.name, sizeof pe.profile.name, fallback, std::strlen(fallback));
            }
            if (valid_license(pe.profile.license)) {
                pe.valid = true;
            } else if (pe.present) {
                SL_WARN(module,
                        "%s (profile \"%s\") is not a license the game takes: a serial of 8 hexadecimal digits, "
                        "not all 0, an access key of 12 digits and a password of 1 to 8 letters and digits",
                        path, pe.profile.name);
                pe.profile.license = preburst_license{};
                pe.valid = false;
            }
        }
        for (uint32_t s = 0; s < max_license_seats; ++s) {
            if (seat_names[s][0] != '\0')
                store->seat_profile[s] = find_profile_index(*store, seat_names[s]);
        }
    } else {
        for (uint32_t s = 0; s < max_license_seats; ++s) {
            if (!legacy_present[s] || store->profile_count >= max_license_profiles)
                continue;
            const uint32_t idx = store->profile_count++;
            ProfileEntry& pe = store->profiles[idx];
            pe = ProfileEntry{};
            std::snprintf(pe.profile.name, sizeof pe.profile.name, "Player %u", (unsigned)(s + 1));
            pe.present = true;
            pe.legacy_default = true;
            if (valid_license(legacy_seats[s])) {
                pe.profile.license = legacy_seats[s];
                pe.valid = true;
            } else {
                SL_WARN(module,
                        "%s (seat %u) is not a license the game takes: a serial of 8 hexadecimal digits, not all 0, "
                        "an access key of 12 digits and a password of 1 to 8 letters and digits",
                        path, (unsigned)(s + 1));
                pe.profile.license = preburst_license{};
                pe.valid = false;
            }
            store->seat_profile[s] = static_cast<int32_t>(idx);
        }
    }
    return 1;
}

// Reads a single seat's license from `folder`'s license.toml: 1 valid, 0 missing, -1 unreadable or malformed.
int read_seat_license(const char* folder, uint32_t seat, preburst_license* license) {
    *license = preburst_license{};
    if (seat >= max_license_seats)
        return -1;
    LicenseStore store{};
    const int read = read_license_store(folder, &store);
    if (read <= 0)
        return read;
    const ProfileEntry* pe = seat_entry(store, seat);
    if (pe == nullptr || !pe->present)
        return 0;
    if (!pe->valid)
        return -1;
    *license = pe->profile.license;
    return 1;
}

uint32_t random_below(std::random_device& source, uint32_t bound) {
    const uint32_t limit = 0xFFFFFFFFu - 0xFFFFFFFFu % bound;
    uint32_t value;
    do
        value = (uint32_t)source();
    while (value >= limit);
    return value % bound;
}

void make_license(preburst_license* license) {
    static const char alnum[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    sl_mem_host_scope_begin();
    std::random_device source;
    *license = preburst_license{};
    uint32_t serial;
    do
        serial = (uint32_t)source();
    while (serial == 0);
    std::snprintf(license->serial, sizeof license->serial, "%08X", (unsigned)serial);
    for (int i = 0; i < 12; i++)
        license->access_key[i] = (char)('0' + random_below(source, 10));
    for (int i = 0; i < 8; i++)
        license->password[i] = alnum[random_below(source, sizeof alnum - 1)];
    sl_mem_host_scope_end();
}

// Generates a fresh license whose normalized serial does not collide with any other valid profile in `store`.
void make_unique_store_license(const LicenseStore& store, int32_t exclude_idx, preburst_license* license) {
    for (int attempt = 0; attempt < 64; ++attempt) {
        make_license(license);
        char cand_hex[9] = "";
        if (!normalize_serial(license->serial, cand_hex))
            continue;
        bool clash = false;
        for (uint32_t i = 0; i < store.profile_count; ++i) {
            if (static_cast<int32_t>(i) == exclude_idx || !store.profiles[i].valid)
                continue;
            char other_hex[9] = "";
            if (normalize_serial(store.profiles[i].profile.license.serial, other_hex) &&
                std::strcmp(cand_hex, other_hex) == 0) {
                clash = true;
                break;
            }
        }
        if (!clash)
            return;
    }
}

// Makes a host folder of the data folder owner-only (0700) on POSIX hosts.
void restrict_folder(const char* relative) {
#if !defined(_WIN32) && !defined(__DREAMCAST__)
    char root[1024];
    size_t length = 0;
    if (sl_fs_user_dir(SL_USER_DIR_DATA, root, sizeof root, &length) != SL_OK)
        return;
    char path[1024 + name_max + 64];
    std::snprintf(path, sizeof path, "%s/%s", root, relative);
    if (chmod(path, 0700) != 0)
        SL_WARN(module, "the folder %s cannot be made its owner's alone", path);
#else
    (void)relative;
#endif
}

// Writes `store` atomically to `user:servers/<entry>/license.toml` (classic top-level + [seat.2..4] when all profiles
// are unnamed 1:1 defaults, or [seats] + [[profile]] once named accounts or custom seat assignments are used).
bool write_license_store(const Entry& entry, const LicenseStore& store) {
    char folder[name_max + 16];
    std::snprintf(folder, sizeof folder, "user:servers/%s", entry.folder);
    sl_result result = sl_fs_create_directory(folder);
    if (result != SL_OK) {
        SL_WARN(module, "the folder %s cannot be made: %s", folder, sl_result_string(result));
        return false;
    }
    // The folders first, so the file is never where another user could read it.
    restrict_folder("servers");
    char relative[name_max + 16];
    std::snprintf(relative, sizeof relative, "servers/%s", entry.folder);
    restrict_folder(relative);

    char text[4096];
    size_t pos = 0;
    int written = std::snprintf(text + pos, sizeof text - pos,
                                "# The Hunter's License pre:burst keeps for the server \"%s\".\n"
                                "# The server knows its player by it: keep this file, and keep it private.\n",
                                entry.folder);
    if (written <= 0 || (size_t)written >= sizeof text) {
        std::memset(text, 0, sizeof text);
        return false;
    }
    pos += (size_t)written;

    if (can_write_legacy_layout(store)) {
        const ProfileEntry* p0 = seat_entry(store, 0);
        if (p0 != nullptr && p0->valid) {
            written =
                std::snprintf(text + pos, sizeof text - pos,
                              "serial = \"%s\"\n"
                              "access_key = \"%s\"\n"
                              "password = \"%s\"\n",
                              p0->profile.license.serial, p0->profile.license.access_key, p0->profile.license.password);
            if (written <= 0 || pos + (size_t)written >= sizeof text) {
                std::memset(text, 0, sizeof text);
                return false;
            }
            pos += (size_t)written;
        }
        for (uint32_t s = 1; s < max_license_seats; ++s) {
            const ProfileEntry* ps = seat_entry(store, s);
            if (ps == nullptr || !ps->valid)
                continue;
            written = std::snprintf(text + pos, sizeof text - pos,
                                    "\n[seat.%u]\n"
                                    "serial = \"%s\"\n"
                                    "access_key = \"%s\"\n"
                                    "password = \"%s\"\n",
                                    (unsigned)(s + 1), ps->profile.license.serial, ps->profile.license.access_key,
                                    ps->profile.license.password);
            if (written <= 0 || pos + (size_t)written >= sizeof text) {
                std::memset(text, 0, sizeof text);
                return false;
            }
            pos += (size_t)written;
        }
    } else {
        written = std::snprintf(text + pos, sizeof text - pos, "\n[seats]\n");
        if (written <= 0 || pos + (size_t)written >= sizeof text) {
            std::memset(text, 0, sizeof text);
            return false;
        }
        pos += (size_t)written;
        for (uint32_t s = 0; s < max_license_seats; ++s) {
            const ProfileEntry* ps = seat_entry(store, s);
            if (ps == nullptr || !ps->valid)
                continue;
            char qname[80];
            if (write_toml_string(qname, sizeof qname, ps->profile.name) < 0) {
                std::memset(text, 0, sizeof text);
                return false;
            }
            written = std::snprintf(text + pos, sizeof text - pos, "p%u = %s\n", (unsigned)(s + 1), qname);
            if (written <= 0 || pos + (size_t)written >= sizeof text) {
                std::memset(text, 0, sizeof text);
                return false;
            }
            pos += (size_t)written;
        }
        for (uint32_t i = 0; i < store.profile_count; ++i) {
            const ProfileEntry& pe = store.profiles[i];
            if (!pe.valid)
                continue;
            char qname[80];
            if (write_toml_string(qname, sizeof qname, pe.profile.name) < 0) {
                std::memset(text, 0, sizeof text);
                return false;
            }
            written = std::snprintf(text + pos, sizeof text - pos,
                                    "\n[[profile]]\n"
                                    "name = %s\n"
                                    "serial = \"%s\"\n"
                                    "access_key = \"%s\"\n"
                                    "password = \"%s\"\n",
                                    qname, pe.profile.license.serial, pe.profile.license.access_key,
                                    pe.profile.license.password);
            if (written <= 0 || pos + (size_t)written >= sizeof text) {
                std::memset(text, 0, sizeof text);
                return false;
            }
            pos += (size_t)written;
        }
    }

    char path[name_max + 64];
    std::snprintf(path, sizeof path, "user:servers/%s/license.toml", entry.folder);
    result = sl_fs_write_atomic(path, text, pos);
    std::memset(text, 0, sizeof text);
    if (result != SL_OK) {
        SL_WARN(module, "%s cannot be written: %s", path, sl_result_string(result));
        return false;
    }
#if !defined(_WIN32) && !defined(__DREAMCAST__)
    char root[1024];
    size_t root_length = 0;
    if (sl_fs_user_dir(SL_USER_DIR_DATA, root, sizeof root, &root_length) == SL_OK) {
        char host_path[1024 + name_max + 64];
        std::snprintf(host_path, sizeof host_path, "%s/servers/%s/license.toml", root, entry.folder);
        if (chmod(host_path, 0600) != 0)
            SL_WARN(module, "%s cannot be made its owner's alone", path);
    }
#endif
    return true;
}

KeptLicense* find_kept_store(const char* folder, bool create) {
    for (uint32_t i = 0; i < kept_count; i++)
        if (std::strcmp(kept[i].folder, folder) == 0)
            return &kept[i];
    if (!create)
        return nullptr;
    const uint32_t slot = kept_count < 8 ? kept_count++ : 7;
    kept[slot] = KeptLicense{};
    copy_text(kept[slot].folder, sizeof kept[slot].folder, folder, std::strlen(folder));
    return &kept[slot];
}

// Loads `store` for `entry` from disk or in-memory kept store (when user folders are unavailable).
bool load_store_for_entry(const Entry& entry, LicenseStore* store, bool* no_user_dir) {
    *store = LicenseStore{};
    const bool headless = sl_fs_create_directory("user:servers") == SL_ERROR_NOT_FOUND;
    if (no_user_dir != nullptr)
        *no_user_dir = headless;
    if (headless) {
        if (KeptLicense* k = find_kept_store(entry.folder, false))
            *store = k->store;
        return true;
    }
    return read_license_store(entry.folder, store) >= 0;
}

bool persist_store_for_entry(const Entry& entry, const LicenseStore& store, bool no_user_dir) {
    if (no_user_dir) {
        KeptLicense* k = find_kept_store(entry.folder, true);
        k->store = store;
        return true;
    }
    return write_license_store(entry, store);
}

// Assigns `license` to `seat` in `store` (updating its existing assigned profile or creating a default one).
bool assign_license_to_seat_in_store(LicenseStore& store, uint32_t seat, const preburst_license& license) {
    if (ProfileEntry* pe = seat_entry_mut(store, seat)) {
        pe->profile.license = license;
        pe->present = true;
        pe->valid = true;
        return true;
    }
    if (store.profile_count >= max_license_profiles)
        return false;
    const uint32_t idx = store.profile_count++;
    ProfileEntry& pe = store.profiles[idx];
    pe = ProfileEntry{};
    default_seat_profile_name(seat, store, pe.profile.name);
    pe.profile.license = license;
    pe.present = true;
    pe.valid = true;
    pe.legacy_default = !store.named_layout;
    store.seat_profile[seat] = static_cast<int32_t>(idx);
    return true;
}

// The made license kept in memory for `folder` and `seat`, made now when there is none.
void kept_seat_license(const Entry& entry, uint32_t seat, preburst_license* license) {
    KeptLicense* k = find_kept_store(entry.folder, true);
    if (const ProfileEntry* pe = seat_entry(k->store, seat); pe != nullptr && pe->valid) {
        *license = pe->profile.license;
        return;
    }
    make_unique_store_license(k->store, k->store.seat_profile[seat], license);
    (void)assign_license_to_seat_in_store(k->store, seat, *license);
    licenses_made.fetch_add(1, std::memory_order_relaxed);
    SL_INFO(module, "made a Hunter's License for \"%s\" (P%u), kept for this run alone: it has no user folders",
            entry.name, (unsigned)(seat + 1));
}

} // namespace

extern "C" int32_t preburst_online_register(void) {
    sl_setting_desc desc = {SL_SIZE(sl_setting_desc)};
    desc.key = "port.online.server";
    desc.type = SL_SETTING_STRING;
    desc.label = "Online server";
    desc.help = "The server ONLINE GAME connects to: a server's name in servers.toml, or host[:port] (port 9103 when "
                "left out). Empty, no server is chosen.";
    desc.default_string = "";
    return (int32_t)sl_settings_register(&desc, &server_setting);
}

extern "C" int32_t preburst_online_server(char* host, uint32_t capacity, uint16_t* port) {
    std::lock_guard<std::mutex> lock(online_mutex);
    Entry entry{};
    if (host == nullptr || port == nullptr || capacity == 0 || chosen_server(&entry) == 0) {
        refused.fetch_add(1, std::memory_order_relaxed);
        SL_WARN(module, "no server is chosen, or the one port.online.server names cannot be used: the connection is "
                        "not made, and Sega's servers are not looked up");
        return 0;
    }
    if (std::strlen(entry.host) >= capacity) {
        refused.fetch_add(1, std::memory_order_relaxed);
        SL_WARN(module, "the host %s is longer than the game's %u characters: give its address instead", entry.host,
                (unsigned)(capacity - 1));
        return 0;
    }
    copy_text(host, capacity, entry.host, std::strlen(entry.host));
    *port = entry.port;
    connects.fetch_add(1, std::memory_order_relaxed);
    SL_INFO(module, "connecting to \"%s\", %s port %u", entry.name, entry.host, (unsigned)entry.port);
    return 1;
}

extern "C" void preburst_online_connected(int32_t result) {
    last_result.store(result, std::memory_order_relaxed);
    if (result == 0) {
        connected.fetch_add(1, std::memory_order_relaxed);
        SL_INFO(module, "connected");
    } else {
        SL_WARN(module, "the connection failed: %s",
                result == 2 ? "the host is not found" : "the server does not answer");
    }
}

extern "C" int32_t preburst_online_seat_license(uint32_t seat, preburst_license* license) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (seat == 0)
        license_in_use.store(0, std::memory_order_relaxed);
    if (license == nullptr || seat >= max_license_seats)
        return 0;
    *license = preburst_license{};
    Entry entry{};
    if (chosen_server(&entry) == 0 || entry.source == Source::save)
        return 0;
    const sl_result made = sl_fs_create_directory("user:servers");
    if (made == SL_ERROR_NOT_FOUND) {
        // No user folders: the license lasts for the run.
        if (entry.source == Source::fixed) {
            SL_WARN(module,
                    "\"%s\" (P%u) takes a license of its own, which a run without user folders cannot read: the "
                    "game asks for one",
                    entry.name, (unsigned)(seat + 1));
            return 0;
        }
        kept_seat_license(entry, seat, license);
    } else {
        LicenseStore store{};
        const int read = read_license_store(entry.folder, &store);
        if (read < 0)
            return 0;
        const ProfileEntry* pe = seat_entry(store, seat);
        if (pe != nullptr && pe->present) {
            if (!pe->valid)
                return 0;
            *license = pe->profile.license;
        } else {
            if (entry.source == Source::fixed) {
                SL_WARN(module, "\"%s\" (P%u) takes the license in user:servers/%s/license.toml, which is missing",
                        entry.name, (unsigned)(seat + 1), entry.folder);
                return 0;
            }
            make_unique_store_license(store, store.seat_profile[seat], license);
            if (!assign_license_to_seat_in_store(store, seat, *license) || !write_license_store(entry, store)) {
                *license = preburst_license{};
                return 0;
            }
            licenses_made.fetch_add(1, std::memory_order_relaxed);
            SL_INFO(module, "made a Hunter's License for \"%s\" (P%u), kept in user:servers/%s/license.toml",
                    entry.name, (unsigned)(seat + 1), entry.folder);
        }
    }
    licenses_given.fetch_add(1, std::memory_order_relaxed);
    if (seat == 0)
        license_in_use.store(1, std::memory_order_relaxed);
    SL_INFO(module, "logging in to \"%s\" (P%u) with its %s license", entry.name, (unsigned)(seat + 1),
            entry.source == Source::fixed ? "own" : "made");
    return 1;
}

extern "C" int32_t preburst_online_license(preburst_license* license) {
    return preburst_online_seat_license(0, license);
}

extern "C" int32_t preburst_online_license_in_use(void) { return license_in_use.load(std::memory_order_relaxed); }

extern "C" void preburst_online_get_counts(preburst_online_counts* out) {
    if (out == nullptr)
        return;
    out->connects = connects.load(std::memory_order_relaxed);
    out->refused = refused.load(std::memory_order_relaxed);
    out->connected = connected.load(std::memory_order_relaxed);
    out->licenses_made = licenses_made.load(std::memory_order_relaxed);
    out->licenses_given = licenses_given.load(std::memory_order_relaxed);
    out->last_result = last_result.load(std::memory_order_relaxed);
}

extern "C" uint32_t preburst_online_servers(preburst_online_choice* out, uint32_t capacity, int32_t* chosen) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (chosen != nullptr)
        *chosen = -1;
    if (out == nullptr || capacity == 0)
        return 0;
    char value[host_max + 8] = "";
    size_t length = 0;
    if (server_setting.id == 0 || sl_settings_get_string(server_setting, value, sizeof value, &length) != SL_OK)
        value[0] = '\0';
    uint32_t count = 0;
    bool skipped = false;
    each_saved([&](const Entry& e) {
        char folder[name_max + 1];
        if (!valid_host(e.host) || !make_folder(e.name, folder))
            return;
        for (uint32_t i = 0; i < count; i++)
            if (std::strcmp(out[i].name, e.name) == 0)
                return;
        if (count == capacity) {
            skipped = true;
            return;
        }
        preburst_online_choice& choice = out[count++];
        choice = preburst_online_choice{};
        copy_text(choice.name, sizeof choice.name, e.name, std::strlen(e.name));
        copy_text(choice.host, sizeof choice.host, e.host, std::strlen(e.host));
        choice.port = e.port;
    });
    if (skipped)
        SL_INFO(module, "servers.toml holds more servers than the list shows (%u): the first are listed",
                (unsigned)capacity);
    if (value[0] == '\0')
        return count;
    for (uint32_t i = 0; i < count; i++)
        if (std::strcmp(out[i].name, value) == 0) {
            if (chosen != nullptr)
                *chosen = (int32_t)i;
            return count;
        }
    // The setting names a host[:port] no entry saves: listed first, so the list shows what is chosen.
    Entry entry{};
    if (std::strlen(value) >= sizeof out->name || !parse_address(value, &entry))
        return count;
    if (count == capacity)
        count--;
    std::memmove(out + 1, out, count * sizeof *out);
    out[0] = preburst_online_choice{};
    copy_text(out[0].name, sizeof out[0].name, value, std::strlen(value));
    copy_text(out[0].host, sizeof out[0].host, entry.host, std::strlen(entry.host));
    out[0].port = entry.port;
    if (chosen != nullptr)
        *chosen = 0;
    return count + 1;
}

extern "C" int32_t preburst_online_choose(const char* name) {
    if (name == nullptr || server_setting.id == 0)
        return 0;
    const sl_result result = sl_settings_set_string(server_setting, name);
    if (result != SL_OK) {
        SL_WARN(module, "port.online.server cannot be set to \"%s\": %s", name, sl_result_string(result));
        return 0;
    }
    SL_INFO(module, "the server \"%s\" is chosen", name);
    return 1;
}

extern "C" int32_t preburst_online_address_valid(const char* text) {
    Entry entry{};
    return text != nullptr && parse_address(text, &entry) ? 1 : 0;
}

extern "C" int32_t preburst_online_add(const char* text) {
    std::lock_guard<std::mutex> lock(online_mutex);
    Entry entry{};
    if (text == nullptr || !parse_address(text, &entry))
        return -1;
    // Saved as "host:port", whose folder is the one a license made for the address alone already has (parse_address).
    char name[name_max + 1];
    const int named = std::snprintf(name, sizeof name, "%s:%u", entry.host, (unsigned)entry.port);
    if (named <= 0 || (size_t)named >= sizeof name) {
        SL_WARN(module, "the server \"%s\" has a host too long for servers.toml's names: it is chosen and not saved",
                text);
        return preburst_online_choose(text) != 0 ? 0 : -1;
    }
    // An entry of that name, or of that host and port, is chosen as it is.
    char there[name_max + 1] = "";
    const int read = each_saved([&](const Entry& e) {
        if (there[0] == '\0' && (std::strcmp(e.name, name) == 0 || std::strcmp(e.name, text) == 0 ||
                                 (std::strcmp(e.host, entry.host) == 0 && e.port == entry.port)))
            copy_text(there, sizeof there, e.name, std::strlen(e.name));
    });
    if (there[0] != '\0')
        return preburst_online_choose(there);
    if (read < 0) {
        SL_WARN(module, "servers.toml cannot be read, so \"%s\" is chosen and not saved", name);
        preburst_online_choose(name);
        return 0;
    }
    // each_saved's parse wrote into file_text: read again, whole, to add to it.
    size_t size = 0;
    if (read > 0 && read_file("config:servers.toml", &size) <= 0) {
        SL_WARN(module, "servers.toml cannot be read again, so \"%s\" is chosen and not saved", name);
        preburst_online_choose(name);
        return 0;
    }
    char added[name_max + host_max + 64];
    const char* gap = size == 0 ? "" : (file_text[size - 1] == '\n' ? "\n" : "\n\n");
    const int length = std::snprintf(added, sizeof added, "%s[[server]]\nname = \"%s\"\nhost = \"%s\"\nport = %u\n",
                                     gap, name, entry.host, (unsigned)entry.port);
    if (length <= 0 || (size_t)length >= sizeof added || size + (size_t)length > file_max) {
        SL_WARN(module, "servers.toml has no room for \"%s\": it is chosen and not saved", name);
        preburst_online_choose(name);
        return 0;
    }
    std::memcpy(file_text + size, added, (size_t)length + 1);
    const sl_result result = sl_fs_write_atomic("config:servers.toml", file_text, size + (size_t)length);
    if (result != SL_OK) {
        SL_WARN(module, "servers.toml cannot be written (%s): \"%s\" is chosen and not saved", sl_result_string(result),
                name);
        preburst_online_choose(name);
        return 0;
    }
    SL_INFO(module, "added the server \"%s\" to servers.toml", name);
    return preburst_online_choose(name);
}

extern "C" uint32_t preburst_online_list(preburst_online_entry* out, uint32_t capacity, int32_t* chosen) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (chosen != nullptr)
        *chosen = -1;
    if (out == nullptr || capacity == 0)
        return 0;
    char value[host_max + 8] = "";
    size_t length = 0;
    if (server_setting.id == 0 || sl_settings_get_string(server_setting, value, sizeof value, &length) != SL_OK)
        value[0] = '\0';
    uint32_t count = 0;
    each_saved([&](const Entry& e) {
        char folder[name_max + 1];
        if (!valid_host(e.host) || !make_folder(e.name, folder))
            return;
        for (uint32_t i = 0; i < count; ++i)
            if (std::strcmp(out[i].name, e.name) == 0)
                return;
        if (count == capacity)
            return;
        preburst_online_entry& item = out[count++];
        item = preburst_online_entry{};
        copy_text(item.name, sizeof item.name, e.name, std::strlen(e.name));
        copy_text(item.host, sizeof item.host, e.host, std::strlen(e.host));
        item.port = e.port;
        item.license_mode = source_to_u8(e.source);
    });
    if (value[0] == '\0')
        return count;
    for (uint32_t i = 0; i < count; ++i) {
        if (std::strcmp(out[i].name, value) == 0) {
            if (chosen != nullptr)
                *chosen = (int32_t)i;
            return count;
        }
    }
    Entry ad_hoc{};
    if (std::strlen(value) < sizeof out->name && parse_address(value, &ad_hoc)) {
        if (count == capacity)
            count--;
        std::memmove(out + 1, out, count * sizeof *out);
        out[0] = preburst_online_entry{};
        copy_text(out[0].name, sizeof out[0].name, value, std::strlen(value));
        copy_text(out[0].host, sizeof out[0].host, ad_hoc.host, std::strlen(ad_hoc.host));
        out[0].port = ad_hoc.port;
        out[0].license_mode = PREBURST_LICENSE_MADE;
        if (chosen != nullptr)
            *chosen = 0;
        return count + 1;
    }
    return count;
}

extern "C" int32_t preburst_online_save_entry(const char* old_name, const preburst_online_entry* entry) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (entry == nullptr)
        return -1;
    char new_folder[name_max + 1];
    if (!make_folder(entry->name, new_folder) || !valid_host(entry->host) || entry->port == 0)
        return -1;
    Entry list[64];
    uint32_t count = 0;
    const int read = each_saved([&](const Entry& e) {
        char f[name_max + 1];
        if (!valid_host(e.host) || !make_folder(e.name, f) || count >= 64)
            return;
        for (uint32_t i = 0; i < count; ++i)
            if (std::strcmp(list[i].name, e.name) == 0)
                return;
        list[count] = e;
        copy_text(list[count].folder, sizeof list[count].folder, f, std::strlen(f));
        ++count;
    });
    if (read < 0)
        return 0;

    Entry updated{};
    copy_text(updated.name, sizeof updated.name, entry->name, std::strlen(entry->name));
    copy_text(updated.folder, sizeof updated.folder, new_folder, std::strlen(new_folder));
    copy_text(updated.host, sizeof updated.host, entry->host, std::strlen(entry->host));
    updated.port = entry->port;
    updated.source = source_from_u8(entry->license_mode);

    const bool editing = old_name != nullptr && old_name[0] != '\0';
    int32_t replace_idx = -1;
    char old_folder[name_max + 1] = "";
    for (uint32_t i = 0; i < count; ++i) {
        if (editing && std::strcmp(list[i].name, old_name) == 0) {
            replace_idx = (int32_t)i;
            copy_text(old_folder, sizeof old_folder, list[i].folder, std::strlen(list[i].folder));
        } else if (std::strcmp(list[i].name, updated.name) == 0) {
            if (!editing)
                replace_idx = (int32_t)i;
            else
                return -2; // duplicate nickname
        }
    }
    if (replace_idx >= 0) {
        list[replace_idx] = updated;
    } else {
        if (count >= 64)
            return 0;
        list[count++] = updated;
    }
    if (!write_all_servers(list, count))
        return 0;

    // If renamed and the old folder had a license file while the new folder doesn't, migrate all profiles & seats.
    if (editing && old_folder[0] != '\0' && std::strcmp(old_folder, updated.folder) != 0) {
        LicenseStore existing{};
        LicenseStore already{};
        if (read_license_store(old_folder, &existing) > 0 && read_license_store(updated.folder, &already) == 0)
            (void)write_license_store(updated, existing);
    }
    (void)preburst_online_choose(updated.name);
    return 1;
}

extern "C" int32_t preburst_online_delete_entry(const char* name) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (name == nullptr || name[0] == '\0')
        return 0;
    Entry list[64];
    uint32_t count = 0;
    bool removed = false;
    const int read = each_saved([&](const Entry& e) {
        char f[name_max + 1];
        if (!valid_host(e.host) || !make_folder(e.name, f) || count >= 64)
            return;
        if (std::strcmp(e.name, name) == 0) {
            removed = true;
            return;
        }
        list[count++] = e;
    });
    if (read < 0 || !removed)
        return 0;
    if (!write_all_servers(list, count))
        return 0;
    char current[host_max + 8] = "";
    size_t len = 0;
    if (server_setting.id != 0 && sl_settings_get_string(server_setting, current, sizeof current, &len) == SL_OK &&
        std::strcmp(current, name) == 0) {
        (void)preburst_online_choose(count > 0 ? list[0].name : "");
    }
    return 1;
}

extern "C" int32_t preburst_online_license_valid(const preburst_license* license) {
    if (license == nullptr)
        return 0;
    preburst_license norm = *license;
    if (!normalize_serial(license->serial, norm.serial))
        return 0;
    if (!normalize_access_key(license->access_key, norm.access_key))
        return 0;
    return valid_license(norm) ? 1 : 0;
}

extern "C" int32_t preburst_online_normalize_serial(const char* in, char out_hex[9]) {
    if (out_hex == nullptr)
        return 0;
    out_hex[0] = '\0';
    return normalize_serial(in, out_hex) ? 1 : 0;
}

extern "C" void preburst_online_serial_to_decimal(const char* hex_serial, char out_dec[11]) {
    if (out_dec == nullptr)
        return;
    out_dec[0] = '\0';
    char norm[9];
    if (!normalize_serial(hex_serial, norm))
        return;
    const unsigned long val = std::strtoul(norm, nullptr, 16);
    std::snprintf(out_dec, 11, "%010lu", val);
}

extern "C" int32_t preburst_online_get_seat_license(const char* server_name, uint32_t seat, preburst_license* out) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (out == nullptr || seat >= max_license_seats)
        return 0;
    *out = preburst_license{};
    Entry entry{};
    if (!resolve_server_entry(server_name, &entry))
        return 0;
    if (read_seat_license(entry.folder, seat, out) > 0)
        return 1;
    if (KeptLicense* k = find_kept_store(entry.folder, false)) {
        if (const ProfileEntry* pe = seat_entry(k->store, seat); pe != nullptr && pe->valid) {
            *out = pe->profile.license;
            return 1;
        }
    }
    return 0;
}

extern "C" int32_t preburst_online_set_seat_license(const char* server_name, uint32_t seat,
                                                    const preburst_license* in) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (in == nullptr || seat >= max_license_seats)
        return -1;
    preburst_license norm = *in;
    if (!normalize_serial(in->serial, norm.serial) || !normalize_access_key(in->access_key, norm.access_key) ||
        !valid_license(norm))
        return -1;
    Entry entry{};
    if (!resolve_server_entry(server_name, &entry))
        return 0;
    LicenseStore store{};
    bool headless = false;
    (void)load_store_for_entry(entry, &store, &headless);
    if (!assign_license_to_seat_in_store(store, seat, norm))
        return 0;
    return persist_store_for_entry(entry, store, headless) ? 1 : 0;
}

extern "C" int32_t preburst_online_generate_seat_license(const char* server_name, uint32_t seat,
                                                         preburst_license* out) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (seat >= max_license_seats)
        return 0;
    Entry entry{};
    const bool has_entry =
        server_name != nullptr && server_name[0] != '\0' && resolve_server_entry(server_name, &entry);
    LicenseStore store{};
    bool headless = false;
    if (has_entry)
        (void)load_store_for_entry(entry, &store, &headless);
    preburst_license fresh{};
    make_unique_store_license(store, has_entry ? store.seat_profile[seat] : -1, &fresh);
    if (out != nullptr)
        *out = fresh;
    if (!has_entry)
        return 1;
    if (!assign_license_to_seat_in_store(store, seat, fresh))
        return 0;
    (void)persist_store_for_entry(entry, store, headless);
    return 1;
}

extern "C" uint32_t preburst_online_list_profiles(const char* server_name, preburst_license_profile* out,
                                                  uint32_t capacity, int32_t seat_profiles[4]) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (seat_profiles != nullptr)
        for (uint32_t s = 0; s < max_license_seats; ++s)
            seat_profiles[s] = -1;
    Entry entry{};
    if (!resolve_server_entry(server_name, &entry))
        return 0;
    LicenseStore store{};
    bool headless = false;
    if (!load_store_for_entry(entry, &store, &headless))
        return 0;
    uint32_t count = 0;
    int32_t remap[max_license_profiles];
    for (uint32_t i = 0; i < max_license_profiles; ++i)
        remap[i] = -1;
    for (uint32_t i = 0; i < store.profile_count; ++i) {
        if (!store.profiles[i].valid)
            continue;
        remap[i] = static_cast<int32_t>(count);
        if (out != nullptr && count < capacity)
            out[count] = store.profiles[i].profile;
        ++count;
    }
    if (seat_profiles != nullptr) {
        for (uint32_t s = 0; s < max_license_seats; ++s) {
            const int32_t raw = store.seat_profile[s];
            if (raw >= 0 && static_cast<uint32_t>(raw) < store.profile_count)
                seat_profiles[s] = remap[raw];
        }
    }
    return count;
}

extern "C" int32_t preburst_online_save_profile(const char* server_name, const char* old_name,
                                                const preburst_license_profile* profile) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (profile == nullptr || !valid_profile_name(profile->name))
        return -1;
    preburst_license norm = profile->license;
    if (!normalize_serial(profile->license.serial, norm.serial) ||
        !normalize_access_key(profile->license.access_key, norm.access_key) || !valid_license(norm))
        return -1;
    Entry entry{};
    if (!resolve_server_entry(server_name, &entry))
        return 0;
    LicenseStore store{};
    bool headless = false;
    (void)load_store_for_entry(entry, &store, &headless);

    const bool editing = old_name != nullptr && old_name[0] != '\0';
    int32_t target_idx = -1;
    for (uint32_t i = 0; i < store.profile_count; ++i) {
        if (editing && std::strcmp(store.profiles[i].profile.name, old_name) == 0) {
            target_idx = static_cast<int32_t>(i);
        } else if (std::strcmp(store.profiles[i].profile.name, profile->name) == 0) {
            if (!editing)
                target_idx = static_cast<int32_t>(i);
            else
                return -2;
        }
    }
    if (target_idx < 0) {
        if (store.profile_count >= max_license_profiles)
            return 0;
        target_idx = static_cast<int32_t>(store.profile_count++);
        store.profiles[target_idx] = ProfileEntry{};
    }
    ProfileEntry& pe = store.profiles[target_idx];
    copy_text(pe.profile.name, sizeof pe.profile.name, profile->name, std::strlen(profile->name));
    pe.profile.license = norm;
    pe.present = true;
    pe.valid = true;
    pe.legacy_default = false;
    store.named_layout = true;
    return persist_store_for_entry(entry, store, headless) ? 1 : 0;
}

extern "C" int32_t preburst_online_delete_profile(const char* server_name, const char* profile_name) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (profile_name == nullptr || profile_name[0] == '\0')
        return 0;
    Entry entry{};
    if (!resolve_server_entry(server_name, &entry))
        return 0;
    LicenseStore store{};
    bool headless = false;
    if (!load_store_for_entry(entry, &store, &headless))
        return 0;
    const int32_t idx = find_profile_index(store, profile_name);
    if (idx < 0)
        return 0;
    for (uint32_t i = static_cast<uint32_t>(idx) + 1; i < store.profile_count; ++i)
        store.profiles[i - 1] = store.profiles[i];
    store.profile_count--;
    store.profiles[store.profile_count] = ProfileEntry{};
    for (uint32_t s = 0; s < max_license_seats; ++s) {
        if (store.seat_profile[s] == idx)
            store.seat_profile[s] = -1;
        else if (store.seat_profile[s] > idx)
            store.seat_profile[s]--;
    }
    store.named_layout = true;
    return persist_store_for_entry(entry, store, headless) ? 1 : 0;
}

extern "C" int32_t preburst_online_assign_seat_profile(const char* server_name, uint32_t seat,
                                                       const char* profile_name) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (seat >= max_license_seats)
        return 0;
    Entry entry{};
    if (!resolve_server_entry(server_name, &entry))
        return 0;
    LicenseStore store{};
    bool headless = false;
    if (!load_store_for_entry(entry, &store, &headless))
        return 0;
    if (profile_name == nullptr || profile_name[0] == '\0') {
        store.seat_profile[seat] = -1;
        store.named_layout = true;
        return persist_store_for_entry(entry, store, headless) ? 1 : 0;
    }
    const int32_t target = find_profile_index(store, profile_name);
    if (target < 0 || !store.profiles[target].valid)
        return 0;
    const int32_t prev = store.seat_profile[seat];
    if (prev != target) {
        for (uint32_t other = 0; other < max_license_seats; ++other) {
            if (other != seat && store.seat_profile[other] == target)
                store.seat_profile[other] = prev;
        }
        store.seat_profile[seat] = target;
    }
    store.named_layout = true;
    return persist_store_for_entry(entry, store, headless) ? 1 : 0;
}

extern "C" int32_t preburst_online_get_license(const char* server_name, preburst_license* out) {
    return preburst_online_get_seat_license(server_name, 0, out);
}

extern "C" int32_t preburst_online_set_license(const char* server_name, const preburst_license* in) {
    return preburst_online_set_seat_license(server_name, 0, in);
}

extern "C" int32_t preburst_online_generate_license(const char* server_name, preburst_license* out) {
    return preburst_online_generate_seat_license(server_name, 0, out);
}

extern "C" int32_t preburst_online_validate_party_licenses(const char* server_name, uint32_t seat_count,
                                                           const preburst_license* card_licenses, char* error_out,
                                                           uint32_t error_cap) {
    std::lock_guard<std::mutex> lock(online_mutex);
    if (error_out != nullptr && error_cap > 0)
        error_out[0] = '\0';
    auto fail = [&](const char* msg) -> int32_t {
        if (error_out != nullptr && error_cap > 0)
            copy_text(error_out, error_cap, msg, std::strlen(msg));
        return 0;
    };
    if (seat_count == 0 || seat_count > max_license_seats)
        return fail("Invalid local player count.");
    Entry entry{};
    if (!resolve_server_entry(server_name, &entry))
        return fail("Select or add a valid server first.");

    LicenseStore store{};
    if (entry.source != Source::save) {
        bool headless = false;
        if (!load_store_for_entry(entry, &store, &headless))
            return fail("The server's license.toml could not be read.");
    }

    char serials[max_license_seats][9];
    char labels[max_license_seats][48];
    bool has_serial[max_license_seats] = {false, false, false, false};
    for (uint32_t s = 0; s < seat_count; ++s) {
        serials[s][0] = '\0';
        std::snprintf(labels[s], sizeof labels[s], "Player %u", (unsigned)(s + 1));
        if (entry.source == Source::save) {
            preburst_license card{};
            if (card_licenses != nullptr)
                card = card_licenses[s];
            preburst_license norm = card;
            if (!normalize_serial(card.serial, norm.serial) ||
                !normalize_access_key(card.access_key, norm.access_key) || !valid_license(norm)) {
                char msg[192];
                std::snprintf(msg, sizeof msg,
                              "Player %u is missing a valid Memory Card Hunter's License. Configure it or switch the "
                              "server to Server File mode.",
                              (unsigned)(s + 1));
                return fail(msg);
            }
            copy_text(serials[s], sizeof serials[s], norm.serial, std::strlen(norm.serial));
            has_serial[s] = true;
        } else {
            const ProfileEntry* pe = seat_entry(store, s);
            if (pe != nullptr && pe->profile.name[0] != '\0' && !pe->legacy_default)
                std::snprintf(labels[s], sizeof labels[s], "Player %u (%s)", (unsigned)(s + 1), pe->profile.name);
            if (entry.source == Source::fixed) {
                if (pe == nullptr || !pe->valid) {
                    char msg[192];
                    std::snprintf(
                        msg, sizeof msg,
                        "Player %u is missing a Hunter's License for \"%s\". Open Hunter's License and assign P%u.",
                        (unsigned)(s + 1), entry.name, (unsigned)(s + 1));
                    return fail(msg);
                }
                char hex[9] = "";
                if (!normalize_serial(pe->profile.license.serial, hex)) {
                    char msg[192];
                    std::snprintf(msg, sizeof msg, "%s has an invalid Serial Number for \"%s\".", labels[s],
                                  entry.name);
                    return fail(msg);
                }
                copy_text(serials[s], sizeof serials[s], hex, std::strlen(hex));
                has_serial[s] = true;
            } else {
                // "made": unassigned seats auto-generate on first connect; existing malformed seats fail loudly;
                // assigned valid seats must not share serials across active seats.
                if (pe != nullptr && pe->present && !pe->valid) {
                    char msg[192];
                    std::snprintf(msg, sizeof msg,
                                  "%s has an invalid Hunter's License in license.toml. Open Hunter's License to fix "
                                  "P%u.",
                                  labels[s], (unsigned)(s + 1));
                    return fail(msg);
                }
                if (pe != nullptr && pe->valid) {
                    char hex[9] = "";
                    if (normalize_serial(pe->profile.license.serial, hex)) {
                        copy_text(serials[s], sizeof serials[s], hex, std::strlen(hex));
                        has_serial[s] = true;
                    }
                }
            }
        }
    }

    for (uint32_t a = 0; a < seat_count; ++a) {
        if (!has_serial[a])
            continue;
        for (uint32_t b = a + 1; b < seat_count; ++b) {
            if (!has_serial[b])
                continue;
            if (std::strcmp(serials[a], serials[b]) == 0) {
                char msg[224];
                std::snprintf(msg, sizeof msg,
                              "%s and %s share the same Hunter's License Serial Number. Each local player needs a "
                              "unique license.",
                              labels[a], labels[b]);
                return fail(msg);
            }
        }
    }
    return 1;
}
