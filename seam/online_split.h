// SPDX-License-Identifier: GPL-3.0-or-later
// Online split-screen coordinator, 12-slot-safe seat map, ActiveSeatScope, and per-TProtocol isolation.
// Coordinates Seat 0 (TLobby::protocol_instance) and companion virtual clients Seats 1..N-1 on unmodified PSO GC
// servers without modifying decomp/.
#ifndef PREBURST_ONLINE_SPLIT_H
#define PREBURST_ONLINE_SPLIT_H

#include "types.h"

class TProtocol;
struct TRecvPort;
struct TPlyMeetUserExtension;
class GameListEntry;
class TPlyJoinGame;
class TPlyJoinLobbyEntry;
union packet;

enum {
    ONLINE_SPLIT_MAX_SEATS = 4,
    ONLINE_SPLIT_MAX_CLIENTS = 12,
};

// --- Seat map & queries (12-slot-safe for future lobby split-screen) -------------------------------------------------

int online_split_is_active(void);
int online_split_is_in_game(void);
int online_split_seat_count(void);
int online_split_is_local_client(int client_id);
int online_split_client_to_seat(int client_id);
int online_split_seat_to_client(int seat);
int online_split_seat_to_pad(int seat);
int online_split_seat_to_orig_slot(int seat);
int online_split_seat_to_card_slot(int seat);
int online_split_pad_to_view(int pad_port);
int online_split_client_to_view(int client_id);
int online_split_find_local_leader_seat(void);
int online_split_active_seat(void);

// --- RAII ActiveSeatScope binding active seat & local_client_id ------------------------------------------------------

void online_split_enter_seat(int seat, int* prev_seat, int* prev_client);
void online_split_leave_seat(int prev_seat, int prev_client);
void online_split_enter_client(int client_id, int* prev_seat, int* prev_client);

struct ActiveSeatScope {
    int prev_seat;
    int prev_client;

    explicit ActiveSeatScope(int seat) : prev_seat(-1), prev_client(0) {
        online_split_enter_seat(seat, &prev_seat, &prev_client);
    }

    ~ActiveSeatScope() { online_split_leave_seat(prev_seat, prev_client); }
};

struct ActiveClientScope {
    int prev_seat;
    int prev_client;

    explicit ActiveClientScope(int client_id) : prev_seat(-1), prev_client(0) {
        online_split_enter_client(client_id, &prev_seat, &prev_client);
    }

    ~ActiveClientScope() { online_split_leave_seat(prev_seat, prev_client); }
};

// --- Frontend entry & party setup ------------------------------------------------------------------------------------

void online_split_set_requested(int enabled);
int online_split_is_requested(void);
void online_split_prepare_party_from_select(void);
void online_split_reset_party(void);

// --- Per-TProtocol* redirect & dispatch isolation --------------------------------------------------------------------

void online_split_proto_set_redirect(const TProtocol* proto, u32 ip, u16 port);
int online_split_proto_get_redirect(const TProtocol* proto, u32* ip_out, u16* port_out);
void online_split_proto_set_meet_user(const TProtocol* proto, const TPlyMeetUserExtension* ext);
int online_split_proto_get_meet_user(const TProtocol* proto, TPlyMeetUserExtension* ext_out);
void online_split_proto_clear(const TProtocol* proto);
int online_split_protocol_to_seat(const TProtocol* proto);
int online_split_is_companion_protocol(const TProtocol* proto);
TProtocol* online_split_seat_protocol(int seat);
TProtocol* online_split_push_dispatch_protocol(TProtocol* proto);
void online_split_pop_dispatch_protocol(TProtocol* prev);
int online_split_dispatch_seat(void);
void online_split_defer_packet(TProtocol* proto, const union packet* pkt, int size);
void online_split_set_companions_pings_only(int pings_only);
void online_split_drain_companion_deferred(void);

// --- Coordinator lifecycle, lobby mirroring, room create/join, return to lobby ---------------------------------------

void online_split_on_lobby_init(void);
void online_split_on_lobby_shutdown(void);
int online_split_on_connect_start(char* err_out, int err_cap);
void online_split_tick(void);
void online_split_record_dir_action(const GameListEntry* entry, int index, const char* action_title, u8 request_cmd);
int online_split_check_lobby_capacity(int lobby_idx, char* err_out, int err_cap);
int online_split_check_lobby_capacity(int lobby_idx, char* err_out, int err_cap);
void online_split_on_p1_room_change(int lobby_idx);
void online_split_on_p1_lobby_enter(const TPlyJoinLobbyEntry* ents, int n, int lobby, int block);
void online_split_on_p1_seq_jump(const TRecvPort* port_info, const TPlyMeetUserExtension* extension);
void online_split_on_p1_lobby_enter(const TPlyJoinLobbyEntry* ents, int n, int lobby, int block);
void online_split_on_p1_seq_jump(const TRecvPort* port_info, const TPlyMeetUserExtension* extension);
int online_split_check_room_capacity(const GameListEntry* entry, char* err_out, int err_cap);
void online_split_on_p1_create_room(const char* name, const char* password);
void online_split_on_p1_join_room(const GameListEntry* entry, const char* password);
void online_split_on_p1_game_join(const TPlyJoinGame* join_data);
void online_split_on_p1_burst_done(void);
int online_split_on_game_player_add_entry(const TPlyJoinLobbyEntry* entry);
void online_split_on_player_remove(unsigned int client_id);
void online_split_on_return_to_lobby_begin(void);
void online_split_on_return_to_lobby_room_change(int lobby_idx);
void online_split_send_keepalive_all(void);
void online_split_send_quest_barrier_all(void);
void online_split_send_game_character_all(void);
void online_split_send_logout_all(void);
void online_split_on_p1_disconnect(void);

// --- Packet routing & deduplication ----------------------------------------------------------------------------------

TProtocol* online_split_resolve_outbound_protocol(const void* subcmd_bytes, int size_bytes, int* out_seat);
void online_split_note_local_broadcast(int sender_seat, const void* subcmd_bytes, int size_bytes);
// Processes inbound 0x60/0x62/0x6C/0x6D subcommand buffer for `proto`.
// Returns 1 if handled by online split-screen routing/dedup (caller must NOT call default recv_pso_data_buf),
// or 0 to fall through to default vanilla single-player dispatch.
int online_split_dispatch_inbound_6x(TProtocol* proto, u8 outer_cmd, u8* buf, int size_bytes);
int online_split_should_dispatch_inbound_chat_or_msg(const TProtocol* proto);
TProtocol* online_split_resolve_social_protocol(void);

// --- Warp sync, visibility, and 6x1F helpers -------------------------------------------------------------------------

void online_split_send_floor_warp_companions(u16 dest_floor);
void online_split_send_visibility_all(int visible);
void online_split_respond_6x1F_all(u16 requester_client_id);
int online_split_any_local_player_alive(void);

#endif
