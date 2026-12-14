// sonar-override: psov3 .text:0x80145A94 change
// The network's settings without the console's settings file (seam/online.cpp; docs/architecture.md, Online play). On
// the console this opens ntInf on network_info_work and loads the card file sega_network_information, from slot A then
// B, whose entries name the provider, the modem or the adapter, PPPoE or a fixed address, and the DNS servers; with
// none, the game asks for the modem check, which launches switcher.dol, a browser program the port does not have.
// Here, ntInf's buffer is filled with its own defaults in place of the file, as its load does for a file it cannot
// read: in broadband's mode (the adapter's type, 4) the current entry is 4, whose connection is broadband by DHCP with
// no DNS servers of its own, so the lease's are used. ntInf's mode 2, which a load sets, lets its getters answer, and
// the game's flag of a loaded file is set. The player data is loaded as the game does, and the result is 1 with the
// broadband adapter (kits/avetcp), 0 without: the caller then shows the console's "no adapter" path rather than the
// modem's. No card file is read or written, so the console's settings are never reached. No pso-decomp change retires
// it: it is the port's change of behavior, its online play on any server.
#include "preburst_seam.h"

s32 load_network_info(void) {
    u32 status;
    network_info_flags = 0;
    get_network_adapter_type((s32 *)&status);
    if (status == NETWORK_ADAPTER_BROADBAND) {
        status = NETWORK_ADAPTER_BROADBAND_CONFIG;
    }
    if (network_config_open != 0) {
        close_network_config();
        network_config_open = 0;
    }
    open_network_config(0, network_info_work, status);
    network_config_open = 1;
    init_card_lib(get_player_data_load_buffer());
    init_network_config_defaults();
    get_or_set_network_config_mode(2);
    network_info_flags |= NETWORK_INFO_FLAG_LOADED;
    check_card_lib_ready();
    load_player_data();
    return has_broadband_adapter() != 0 ? 1 : 0;
}
