// sonar-override: psov3 .text:0x801DAEB0 change
// The game's one connect to a server, to the server the player chose (seam/online.cpp, preburst_online_server;
// docs/architecture.md, Online play) in place of the game's table of Sega's servers, game04.st-pso.games.sega.net
// port 9103, which TLobby::run_join_lobby_connect passes and which no longer answer. With no server chosen, or one that
// cannot be used, the result is the game's 2, "cannot resolve", and nothing is looked up, so Sega's names never leave
// the host. Otherwise the game's own steps follow on the chosen host and port: its resolve_domain (AVE-TCP's DNS for a
// name, which kits/avetcp answers by the host's lookup, or a dotted address read as it is), the license copied into the
// protocol, the socket's open and its first receive. The result goes to the seam for the log and the run's report. No
// pso-decomp change retires it: it is the port's change of behavior, its online play on any server.
#include "online_split.h"
#include "preburst_seam.h"

server_connect_result TProtocol::set_server_info(const char *serial_v1, const char *access_key_v1, const char *serial,
                                                 const char *access_key, const char *host, u16 port) {
    s32 error;
    char server_host[32];
    u16 server_port;
    const int is_companion = online_split_is_companion_protocol(this);

    if (!is_companion) {
        if (preburst_online_server(server_host, sizeof(server_host), &server_port) == 0) {
            return SERVER_CONNECT_RESOLVE_FAILED;
        }
    } else {
        if (host == NULL || host[0] == '\0' || port == 0) {
            return SERVER_CONNECT_RESOLVE_FAILED;
        }
        strncpy(server_host, host, sizeof(server_host) - 1);
        server_host[sizeof(server_host) - 1] = '\0';
        server_port = port;
    }
    error = resolve_domain(server_host);
    set_port(server_port);
    if (error != 0) {
        if (!is_companion) {
            preburst_online_connected(2);
        }
        return SERVER_CONNECT_RESOLVE_FAILED;
    }
    memset(m_serial_number_v1, 0, sizeof(m_serial_number_v1));
    memset(m_access_key_v1, 0, sizeof(m_access_key_v1));
    memset(m_serial_number2, 0, sizeof(m_serial_number2));
    memset(m_access_key2, 0, sizeof(m_access_key2));
    strncpy(m_serial_number_v1, serial_v1, SERIAL_NUMBER_LENGTH);
    strncpy(m_access_key_v1, access_key_v1, ACCESS_KEY_LENGTH);
    strncpy(m_serial_number2, serial, SERIAL_NUMBER_LENGTH);
    strncpy(m_access_key2, access_key, ACCESS_KEY_LENGTH);
    if (open() < 0) {
        close();
        if (!is_companion) {
            preburst_online_connected(1);
        }
        return SERVER_CONNECT_OPEN_FAILED;
    }
    recv();
    if (!is_companion) {
        preburst_online_connected(0);
    }
    return SERVER_CONNECT_OK;
}
