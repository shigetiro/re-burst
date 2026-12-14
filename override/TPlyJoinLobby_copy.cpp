// sonar-override: psov3 .text:0x801E0A9C portability name __ct__13TPlyJoinLobbyFRC13TPlyJoinLobby
// TPlyJoinLobby's copy constructor, which TProtocol's recv_burst_lobby, recv_burst_game and recv_start_lobby2 call to
// copy a join packet. The decompilation defines it as a C function under CodeWarrior's mangled name, so that the
// console's build emits it with the constructor's symbol; a host's compiler mangles the constructor its own way and
// finds no definition. Here it is the constructor, copying field by field as the console's does. Its entries are
// constructed first, as a constructor's members always are: TPlyJoinLobbyEntry's empty inline constructor is defined
// here as in TLobby.cpp, and the copy then overwrites every byte they set. pso-decomp could make it the class's own
// constructor (pso-decomp-host-link-5edc8786.md, 1), which retires this override.
inline TPlyJoinLobbyEntry::TPlyJoinLobbyEntry() {}

TPlyJoinLobby::TPlyJoinLobby(const TPlyJoinLobby &other) {
    TPlyJoinLobbyEntry *d = entries;
    const TPlyJoinLobbyEntry *s = other.entries;
    __memcpy(&header, &other.header, sizeof(header));
    client_id = other.client_id;
    leader_id = other.leader_id;
    disable_udp = other.disable_udp;
    lobby_number = other.lobby_number;
    block_number = other.block_number;
    enable_battle_mode = other.enable_battle_mode;
    event = other.event;
    enable_voice_chat = other.enable_voice_chat;
    unused[0] = other.unused[0];
    unused[1] = other.unused[1];
    unused[2] = other.unused[2];
    unused[3] = other.unused[3];
    do {
        // The entry copy takes a mutable source (TPlyDispConfig::copy_full does).
        copy_join_lobby_entry(d, (TPlyJoinLobbyEntry *)s);
        d++;
        s++;
    } while (d < entries + 12);
}
