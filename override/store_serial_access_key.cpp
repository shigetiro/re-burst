// sonar-override: psov3 .text:0x8032B0A8 change
// A license from the chosen server's entry kept out of the character's save (seam/online.cpp,
// preburst_online_license_in_use; docs/architecture.md, Online play). After a login (TLobby::handle_login_result, 0)
// the game copies the license it logged in with into the character, its serial number and access key, and its password
// when the player chose to save it, and the character's next save keeps them. A license the port made for a server, or
// read from its entry, belongs to that server's entry, so while one is in use nothing is stored and the character
// keeps its own, a console's among them. Otherwise the game's own copy. No pso-decomp change retires it: it is the
// port's change of behavior, its online play on any server.
#include "preburst_seam.h"

void store_serial_access_key(const char *serial, const char *access_key, const char *password) {
    CharacterFile *instance;

    if (preburst_online_license_in_use() != 0) {
        return;
    }
    instance = TAdSinglePlyChrSelectGC::get_instance();
    if (instance != 0) {
        strncpy(instance->serial_number, serial, sizeof(instance->serial_number) - 1);
        strncpy(instance->access_key, access_key, sizeof(instance->access_key) - 1);
        if (is_pso_pass_save_accepted()) {
            strncpy(instance->password, password, sizeof(instance->password) - 1);
        }
    }
}
