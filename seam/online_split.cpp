// SPDX-License-Identifier: GPL-3.0-or-later
// Online split-screen coordinator (2-4 local players on unmodified PSO GC servers).
// Seat 0 uses TLobby::protocol_instance; Seats 1..N-1 each own a real heap-allocated TProtocol instance (parent=NULL
// so obj_heap is never exhausted) reusing PSO's native encryption, framing, login, checksum, config, keepalive,
// character upload, redirect, and room join/burst protocol.
#include "online_split.h"

#include <ctype.h>
#include <new>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "preburst_seam.h"

#include <dolphin/mtx/GeoTypes.h>
#include <sonar/endian.h>
#include <sonar/log.h>

#include "ArrayCount.h"
#include "pso/camera/CameraHelpers.h"
#include "pso/camera/TCameraCtrl.h"
#include "pso/map/FloorArea.h"
#include "pso/map/FloorTransition.h"
#include "pso/network/TGameProtocol.h"
#include "pso/network/TLobby.h"
#include "pso/network/TLobbyAutoReply.h"
#include "pso/network/TPlyJoinLobbyEntry.h"
#include "pso/network/TPlyMeetUserExtension.h"
#include "pso/network/TProtocol.h"
#include "pso/network/client_id.h"
#include "pso/network/protocol/commands.h"
#include "pso/network/protocol/packet_classes.h"
#include "pso/network/protocol/subcmd_6x.h"
#include "pso/object/base/TObjAction.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TPlyCharData.h"
#include "pso/player/TPlyGuildCardTag.h"
#include "pso/system/CharacterSaveRecordLookup.h"
#include "pso/system/GameModeQueries.h"
#include "pso/system/byteswap.h"
#include "pso/system/scene/OfflineGameScene.h"
#include "pso/system/task/TMainTask.h"
#include "pso/ui/Language.h"
#include "pso/ui/font/TFontSmallLobby.h"
#include "pso/ui/frontend/CharacterSelectionRequest.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC_CardSequence.h"
#include "pso/ui/window/TWindowCtrl.h"
#include "pso/ui/window/TWindowMessage.h"
#include "pso/ui/window/TWindowSubStatusDisp.h"

// External globals from TLobby.cpp / TGameProtocol.cpp / CharacterSaveRecordLookup.cpp that have C++ linkage.
extern char lobby_player_names[CLIENT_SLOT_COUNT][16];
extern s16 lobby_floor_reload_pending;
extern PsoCommandHandler pso_command_dispatch_table[];
extern u8 subcommand_area_masks[AREA_COUNT];
extern void copy_choice_search_selections(s16* src, TPlyChoiceSearchConfig* dst);
extern void show_dialog_value_line(const char* text);
extern void handle_error(const char* text);

namespace {

constexpr int kLobbyMaxPlayers = 12;
constexpr int kRoomMaxPlayers = 4;
constexpr int kCompTransientTimeoutTicks = 600;

bool contains_icase(const char* haystack, const char* needle) {
    if (haystack == NULL || needle == NULL || needle[0] == '\0') {
        return false;
    }
    const size_t nlen = strlen(needle);
    for (const char* p = haystack; *p != '\0'; ++p) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0' && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            ++i;
        }
        if (i == nlen) {
            return true;
        }
    }
    return false;
}

u32 subcmd_byte_len(const u8* cursor, s32 remaining) {
    if (cursor == NULL || remaining < 4) {
        return 0;
    }
    const u8 sz_words = cursor[1];
    u32 cmd_bytes = 0;
    if (sz_words != 0) {
        cmd_bytes = (u32)sz_words * 4u;
    } else {
        if (remaining < 8) {
            return 0;
        }
        cmd_bytes = sl_load_le32(cursor + 4);
    }
    if (cmd_bytes < 4u || (s32)cmd_bytes > remaining) {
        return 0;
    }
    return cmd_bytes;
}

bool tags_equal(const TPlyGuildCardTag& a, const TPlyGuildCardTag& b) {
    return a.m_tag0 == b.m_tag0 && a.m_tag1 == b.m_tag1 && a.m_tag2 == b.m_tag2 &&
           a.m_guildcard_number == b.m_guildcard_number;
}

const char* strip_pso_lang_prefix(const char* s) {
    if (s != NULL && s[0] == '\t' && s[1] != '\0') {
        return s + 2;
    }
    return s != NULL ? s : "";
}

// --- Per-TProtocol* redirect & meet_user isolation -------------------------------------------------------------------

constexpr int kMaxTrackedProtocols = 8;

struct ProtocolRedirectSlot {
    const TProtocol* proto;
    u32 ip_addr;
    u16 port;
    u8 has_redirect;
    u8 has_meet_user;
    TPlyMeetUserExtension meet_user;
};

ProtocolRedirectSlot g_proto_redirects[kMaxTrackedProtocols];
TProtocol* g_dispatch_proto = NULL;

ProtocolRedirectSlot* find_redirect_slot(const TProtocol* proto, bool create) {
    if (proto == NULL) {
        return NULL;
    }
    ProtocolRedirectSlot* free_slot = NULL;
    for (int i = 0; i < kMaxTrackedProtocols; ++i) {
        if (g_proto_redirects[i].proto == proto) {
            return &g_proto_redirects[i];
        }
        if (free_slot == NULL && g_proto_redirects[i].proto == NULL) {
            free_slot = &g_proto_redirects[i];
        }
    }
    if (create && free_slot != NULL) {
        memset(free_slot, 0, sizeof(*free_slot));
        free_slot->proto = proto;
        return free_slot;
    }
    return NULL;
}

// --- Companion per-seat deferred packet queue (used during floor loads when pings_only is active) --------------------

constexpr int kCompDeferredMaxPackets = 64;

struct DeferredNode {
    DeferredNode* next;
    int size;
    u8 data[1];
};

struct DeferredQueue {
    DeferredNode* head;
    DeferredNode* tail;
    int count;

    void reset() { destroy(); }

    void destroy() {
        DeferredNode* cur = head;
        while (cur != NULL) {
            DeferredNode* nxt = cur->next;
            free(cur);
            cur = nxt;
        }
        head = NULL;
        tail = NULL;
        count = 0;
    }

    bool append(const union packet* pkt, int size) {
        if (pkt == NULL || size < (int)sizeof(packet_header) || size > (int)sizeof(union packet) ||
            count >= kCompDeferredMaxPackets) {
            return false;
        }
        const size_t alloc_size = offsetof(DeferredNode, data) + (size_t)size;
        DeferredNode* node = static_cast<DeferredNode*>(malloc(alloc_size));
        if (node == NULL) {
            return false;
        }
        node->next = NULL;
        node->size = size;
        memcpy(node->data, pkt, (size_t)size);
        if (tail != NULL) {
            tail->next = node;
        } else {
            head = node;
        }
        tail = node;
        count++;
        return true;
    }
};

// --- Recent local companion broadcast ring (exact echo deduplication on Seat 0 World Sink) ---------------------------

constexpr int kEchoRingSize = 64;
constexpr int kEchoMaxBytes = 1024;

struct LocalBroadcastEntry {
    u8 used;
    u8 subcmd;
    u16 size;
    u32 tick_stamp;
    u64 hash_a;
    u64 hash_b;
};

LocalBroadcastEntry g_echo_ring[kEchoRingSize];
u32 g_echo_seq = 0;

void hash_subcmd_bytes(const u8* bytes, int size_bytes, u64* out_a, u64* out_b) {
    u64 ha = 0xCBF29CE484222325ULL;
    u64 hb = 0x9E3779B97F4A7C15ULL;
    for (int i = 0; i < size_bytes; ++i) {
        const u64 b = bytes[i];
        ha ^= b;
        ha *= 0x100000001B3ULL;
        hb ^= (b + (u64)i * 0x101ULL);
        hb *= 0xBF58476D1CE4E5B9ULL;
        hb ^= (hb >> 31);
    }
    *out_a = ha;
    *out_b = hb;
}

// --- Navigation mirroring queue --------------------------------------------------------------------------------------

constexpr int kMaxNavSteps = 32;

enum NavStepKind {
    NAV_NONE = 0,
    NAV_SELECT_DIR = 1,
    NAV_CHANGE_LOBBY = 2,
};

struct NavStep {
    NavStepKind kind;
    TPlyGuildCardTag tag;
    char name[64];
    char action_title[32];
    int fallback_index;
    u8 request_cmd; // 0 (initial 0x07), 0xA0 (ship list), or 0xA1 (block list)
    int lobby_idx;
};

// --- Companion seat state machine ------------------------------------------------------------------------------------

enum CompanionState {
    COMP_OFF = 0,
    COMP_CONNECTING = 1,
    COMP_AWAITING_DIR_LIST = 2,
    COMP_IN_LOBBY = 3,
    COMP_CHANGING_LOBBY = 4,
    COMP_WAIT_GAME_LIST = 5,
    COMP_JOIN_SENT = 6,
    COMP_WAIT_BURST = 7,
    COMP_IN_GAME = 8,
    COMP_RETURNING_LOBBY = 9,
    COMP_FAILED = 10,
};

struct CompanionSeat {
    TProtocol* proto;
    CompanionState state;
    int login_pending;
    int nav_cursor;
    int has_dir_list;
    int dir_request_sent;
    int room_retries;
    int retry_cooldown;
    int state_ticks;
    int assigned_client_id;
    int join_leader_id;
    int current_lobby;
    int current_block;
    int target_lobby;
    char error_msg[192];
    DeferredQueue deferred;
};

struct RoomTarget {
    int active;
    int creating;
    int p1_burst_done;
    int abort_pending;
    int next_seat;
    TPlyGuildCardTag tag;
    char name[32];
    char password[32];
};

// --- Main Coordinator & 12-Slot-Safe Seat Map ------------------------------------------------------------------------

struct Coordinator {
    int requested;     // User chose Split-Screen (Multi Mode) under Online Game
    int active;        // Party has 2..4 seats prepared for Online play
    int in_game_split; // All N seats finished room join/burst and split-screen views are active
    int seat_count;
    int active_seat; // Current ActiveSeatScope seat (0..3) or -1
    int tick_counter;
    int disconnect_reported;
    int returning_to_lobby;

    // Visual lobby capacity tracking & rollback/unification state
    int p1_lobby;
    int p1_block;
    int p1_lobby_other_players;
    int lobby_switch_pending;
    int lobby_switch_from;
    int lobby_switch_to;
    int lobby_switch_internal;
    int pending_rollback_lobby;
    int unify_attempts;
    char pending_lobby_notice[256];

    // 12-slot-safe seat mapping
    int client_to_seat[ONLINE_SPLIT_MAX_CLIENTS];
    int seat_to_client[ONLINE_SPLIT_MAX_SEATS];
    int seat_to_pad[ONLINE_SPLIT_MAX_SEATS];
    int seat_to_orig_slot[ONLINE_SPLIT_MAX_SEATS];
    int seat_to_req_index[ONLINE_SPLIT_MAX_SEATS];
    int seat_to_card_slot[ONLINE_SPLIT_MAX_SEATS];
    int pad_to_view[ONLINE_SPLIT_MAX_SEATS];

    // Companion sessions (indices 1..seat_count-1 used; index 0 is Seat 0 owned by TLobby::protocol_instance)
    CompanionSeat comp[ONLINE_SPLIT_MAX_SEATS];

    // Navigation mirror steps from P1
    NavStep nav[kMaxNavSteps];
    int nav_count;

    // Active room create/join target
    RoomTarget room;

    // Telemetry counters for --network reporting & automated E2E tests
    int games_entered;
    int capacity_refusals;
    u32 outbound_6x_by_seat[ONLINE_SPLIT_MAX_SEATS];
    u32 inbound_6x_dropped_echoes;
    u32 inbound_6x_dropped_dups;
};

Coordinator g_coord;
char g_disconnect_dialog_buf[256];

void clear_seat_client_bindings() {
    for (int i = 0; i < ONLINE_SPLIT_MAX_CLIENTS; ++i) {
        g_coord.client_to_seat[i] = -1;
    }
    for (int s = 0; s < ONLINE_SPLIT_MAX_SEATS; ++s) {
        g_coord.seat_to_client[s] = -1;
    }
}

void clear_echo_ring() { memset(g_echo_ring, 0, sizeof(g_echo_ring)); }

void bind_seat_client(int seat, int client_id) {
    if (seat < 0 || seat >= ONLINE_SPLIT_MAX_SEATS) {
        return;
    }
    // Remove previous binding for this seat if any.
    int old_cid = g_coord.seat_to_client[seat];
    if (old_cid >= 0 && old_cid < ONLINE_SPLIT_MAX_CLIENTS && g_coord.client_to_seat[old_cid] == seat) {
        g_coord.client_to_seat[old_cid] = -1;
    }
    g_coord.seat_to_client[seat] = client_id;
    if (client_id >= 0 && client_id < ONLINE_SPLIT_MAX_CLIENTS) {
        g_coord.client_to_seat[client_id] = seat;
    }
}

void destroy_companion_protocol(int seat) {
    if (seat <= 0 || seat >= ONLINE_SPLIT_MAX_SEATS) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto != NULL) {
        c.proto->close();
        online_split_proto_clear(c.proto);
        c.proto->~TProtocol();
        ::operator delete(c.proto);
        c.proto = NULL;
    }
    c.deferred.destroy();
    c.state = COMP_OFF;
    c.login_pending = 0;
    c.has_dir_list = 0;
    c.dir_request_sent = 0;
    c.room_retries = 0;
    c.retry_cooldown = 0;
    c.state_ticks = 0;
    c.assigned_client_id = -1;
    c.join_leader_id = -1;
    c.current_lobby = -1;
    c.current_block = -1;
    c.target_lobby = -1;
}

void destroy_all_companions(bool send_logout_first) {
    for (int s = 1; s < ONLINE_SPLIT_MAX_SEATS; ++s) {
        CompanionSeat& c = g_coord.comp[s];
        if (c.proto != NULL) {
            if (send_logout_first && c.proto->m_connected != 0) {
                c.proto->send_logout();
            }
            destroy_companion_protocol(s);
        } else {
            c.deferred.destroy();
            c.state = COMP_OFF;
        }
    }
}

void reset_lobby_tracking() {
    g_coord.p1_lobby = -1;
    g_coord.p1_block = -1;
    g_coord.p1_lobby_other_players = 0;
    g_coord.lobby_switch_pending = 0;
    g_coord.lobby_switch_from = -1;
    g_coord.lobby_switch_to = -1;
    g_coord.lobby_switch_internal = 0;
    g_coord.pending_rollback_lobby = -1;
    g_coord.unify_attempts = 0;
    g_coord.pending_lobby_notice[0] = '\0';
}

void set_pending_lobby_notice(const char* text) {
    if (text == NULL || text[0] == '\0') {
        return;
    }
    snprintf(g_coord.pending_lobby_notice, sizeof(g_coord.pending_lobby_notice), "%s", text);
}

void teardown_split_session(bool send_logout_first, bool save_chars) {
    if (save_chars && (g_coord.in_game_split || TLobby::lobby_entered_flag != 0)) {
        TAdSinglePlyChrSelectGC::save_online_character();
    }
    destroy_all_companions(send_logout_first);
    g_coord.in_game_split = 0;
    g_coord.active_seat = -1;
    g_coord.nav_count = 0;
    g_coord.returning_to_lobby = 0;
    memset(&g_coord.room, 0, sizeof(g_coord.room));
    reset_lobby_tracking();
    clear_seat_client_bindings();
    clear_echo_ring();
    if (is_split_screen()) {
        set_split_screen_views(1);
    }
    release_bg_multi_textures();
}

TPlyCharData* seat_char_data_ptr(int seat) {
    if (seat < 0 || seat >= g_coord.seat_count) {
        return NULL;
    }
    int orig = g_coord.seat_to_orig_slot[seat];
    if (orig < 0 || orig >= 4) {
        return NULL;
    }
    return TAdSinglePlyChrSelectGC::get_char_table_entry(orig);
}

CharacterSaveRecord* seat_save_record_ptr(int seat) {
    if (seat < 0 || seat >= g_coord.seat_count) {
        return NULL;
    }
    int orig = g_coord.seat_to_orig_slot[seat];
    if (orig < 0 || orig >= 4) {
        return NULL;
    }
    return get_split_screen_character_save_record(orig);
}

void upload_seat_character(int seat, bool is_update_98) {
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto == NULL) {
        return;
    }
    TPlyCharData* chr = seat_char_data_ptr(seat);
    CharacterSaveRecord* card = seat_save_record_ptr(seat);
    if (chr == NULL || card == NULL) {
        return;
    }

    TPlyChoiceSearchConfig choice_search_config;
    TBlockedSenders blocked_senders;
    char info_board[172];
    TPlyChallenge challenge;
    TPlyText<512> auto_reply;

    memset(&choice_search_config, 0, sizeof(choice_search_config));
    choice_search_config.disabled = 0;
    copy_choice_search_selections(card->choice_search.entries, &choice_search_config);

    memset(info_board, 0, sizeof(info_board));
    strncpy(info_board, card->info_board_text, sizeof(info_board) - 1);

    memset(&blocked_senders, 0, sizeof(blocked_senders));
    blocked_senders.collect_active_card_ids();

    memset(&auto_reply, 0, sizeof(auto_reply));
    if (card->short_mail_text[0] != '\0') {
        auto_reply.header.flags = 0;
        strncpy(auto_reply.text, card->short_mail_text, sizeof(auto_reply.text) - 1);
    }

    memset(&challenge, 0, sizeof(challenge));
    challenge.challenge = card->challenge;
    challenge.battle_place_count_1 = card->online_battle.place_counts[0];
    challenge.battle_place_count_2 = card->online_battle.place_counts[1];
    challenge.battle_place_count_3 = card->online_battle.place_counts[2];
    challenge.battle_place_count_4 = card->online_battle.place_counts[3];
    challenge.battle_disconnect_count = card->online_battle.disconnect_count;
    challenge.battle_reserved_count_1 = card->online_battle.reserved_counts[0];
    challenge.battle_reserved_count_2 = card->online_battle.reserved_counts[1];
    challenge.battle_reserved_value_1 = card->online_battle.reserved_values[0];
    challenge.battle_reserved_value_2 = card->online_battle.reserved_values[1];

    if (is_update_98) {
        c.proto->send_update_chara_data_v2(*chr, challenge, choice_search_config, blocked_senders, auto_reply,
                                           info_board);
    } else {
        c.proto->send_chara_data_v2(*chr, challenge, choice_search_config, blocked_senders, auto_reply, info_board);
    }
}

void fail_companion(int seat, const char* reason) {
    if (seat <= 0 || seat >= ONLINE_SPLIT_MAX_SEATS) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.state == COMP_FAILED) {
        return;
    }
    c.state = COMP_FAILED;
    if (reason != NULL && reason[0] != '\0') {
        snprintf(c.error_msg, sizeof(c.error_msg), "%s", reason);
    } else if (c.error_msg[0] == '\0') {
        snprintf(c.error_msg, sizeof(c.error_msg), "connection closed");
    }
    SL_WARN("preburst", "online_split: P%d failed: %s", seat + 1, c.error_msg);
}

void trigger_party_disconnect(int failed_seat, const char* reason) {
    if (g_coord.disconnect_reported) {
        return;
    }
    g_coord.disconnect_reported = 1;
    teardown_split_session(true, true);

    if (TLobby::join_lobby_controller != NULL && TLobby::lobby_state != LOBBY_STATE_CONNECTION_LOST) {
        if (failed_seat > 0) {
            if (reason != NULL && reason[0] != '\0') {
                snprintf(g_disconnect_dialog_buf, sizeof(g_disconnect_dialog_buf),
                         "P%d disconnected:\n%s\nAll characters saved.", failed_seat + 1, reason);
            } else {
                snprintf(g_disconnect_dialog_buf, sizeof(g_disconnect_dialog_buf),
                         "P%d disconnected from server.\nAll characters saved.", failed_seat + 1);
            }
        } else {
            snprintf(g_disconnect_dialog_buf, sizeof(g_disconnect_dialog_buf),
                     "P1 disconnected from server.\nAll characters saved.");
        }
        show_dialog_value_line(g_disconnect_dialog_buf);
        if (TLobby::current_dialog_window != NULL) {
            TLobby::current_dialog_window->reparent_to_main_ctrl();
        }
        TLobby::init_player_window_effect();
        TLobby::join_lobby_idle_timer = 0;
        TLobby::lobby_state = LOBBY_STATE_CONNECTION_LOST;
        if (TLobby::protocol_instance != NULL) {
            TLobby::protocol_instance->m_is_invalid_packet |= 1;
        }
        TLobby::connection_lost = 1;
    }
}

void trigger_abort_room_join(const char* reason) {
    SL_WARN("preburst", "online_split: aborting room join: %s", reason != NULL ? reason : "unknown");
    g_coord.room.active = 0;
    if (reason != NULL && reason[0] != '\0') {
        set_pending_lobby_notice(reason);
    }
    // If P1 already entered the room, send everyone back to lobby so party never splits; if P1 is still mid-join,
    // defer the reload until P1 finishes burst so the notice appears cleanly once back in the lobby.
    if (TLobby::lobby_state == LOBBY_STATE_UI_DESTROYED || TLobby::lobby_state == LOBBY_STATE_BURST_DONE) {
        g_coord.room.abort_pending = 0;
        lobby_floor_reload_pending = 1;
    } else {
        g_coord.room.abort_pending = 1;
    }
}

void rollback_lobby_switch(const char* notice) {
    const int from = g_coord.lobby_switch_from;
    g_coord.lobby_switch_pending = 0;
    if (notice != NULL && notice[0] != '\0') {
        set_pending_lobby_notice(notice);
    }
    if (from < 0) {
        return;
    }
    // Move any companions that already shifted into the target lobby back to `from`.
    for (int s = 1; s < g_coord.seat_count; ++s) {
        CompanionSeat& c = g_coord.comp[s];
        c.nav_cursor = g_coord.nav_count;
        if (c.proto != NULL && c.proto->m_connected != 0 && c.current_lobby != from &&
            from < c.proto->m_lobby_list_count) {
            c.proto->send_room_change(from);
            c.state = COMP_RETURNING_LOBBY;
            c.target_lobby = from;
            c.room_retries = 0;
            c.state_ticks = 0;
        } else if (c.state == COMP_CHANGING_LOBBY) {
            c.state = COMP_IN_LOBBY;
            c.state_ticks = 0;
        }
    }
    if (g_coord.p1_lobby != from) {
        g_coord.pending_rollback_lobby = from;
    }
}

// --- Companion TProtocol static callbacks (identify seat via online_split_dispatch_seat()) ---------------------------

void comp_on_9A(unsigned int result) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto == NULL) {
        return;
    }
    TPlyCharData* chr = seat_char_data_ptr(seat);
    const char* name = chr != NULL ? chr->m_disp_part2.name : "";
    switch (result) {
    case REGIST_CHECK_OK:
    case REGIST_CHECK_OK_2:
        c.proto->send_login_9e_extended(name, 1); // Force TCP relay (disable_udp = 1)
        break;
    case REGIST_CHECK_NOT_REGISTERED: c.proto->send_register_9c(); break;
    case REGIST_CHECK_BAD_ACCESS_KEY: fail_companion(seat, "Invalid Access Key"); break;
    case REGIST_CHECK_BAD_SERIAL_NUMBER: fail_companion(seat, "Invalid Serial Number"); break;
    case REGIST_CHECK_LICENSE_REQUIRED:
    case REGIST_CHECK_LICENSE_REQUIRED_2:
    case REGIST_CHECK_NO_LICENSE_112:
    case REGIST_CHECK_NO_LICENSE_113:
    case REGIST_CHECK_NO_LICENSE_114: fail_companion(seat, "Hunter's License required/not registered"); break;
    case REGIST_CHECK_LICENSE_EXPIRED:
    case REGIST_CHECK_LICENSE_EXPIRED_2: fail_companion(seat, "Hunter's License expired"); break;
    case REGIST_CHECK_SUSPENDED:
    case REGIST_CHECK_SUSPENDED_2: fail_companion(seat, "Account suspended or IP/license limit"); break;
    default: {
        char buf[64];
        snprintf(buf, sizeof(buf), "Server rejected license (code %u)", result);
        fail_companion(seat, buf);
        break;
    }
    }
}

void comp_on_9C(int registered) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto == NULL) {
        return;
    }
    if (registered != 0) {
        TPlyCharData* chr = seat_char_data_ptr(seat);
        const char* name = chr != NULL ? chr->m_disp_part2.name : "";
        c.proto->send_login_9e_extended(name, 1);
    } else {
        fail_companion(seat, "Registration rejected (wrong password or duplicate serial)");
    }
}

void comp_on_04(unsigned int result) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto == NULL) {
        return;
    }
    if (result == LOGIN_RESULT_OK) {
        if (c.login_pending != 0) {
            CharacterSaveRecord* card = seat_save_record_ptr(seat);
            int creation_ts = card != NULL ? (int)card->creation_seconds : 0;
            int save_counter = card != NULL ? (int)(++card->save_count) : 1;
            c.proto->send_character_save_info(creation_ts, save_counter);
            c.login_pending = 0;
        }
        SL_INFO("preburst", "online_split: P%d login ok (gc=%u)", seat + 1,
                (unsigned)c.proto->m_guildcard_tag.m_guildcard_number);
        return;
    }
    switch (result) {
    case LOGIN_RESULT_ALREADY_LOGGED_IN: fail_companion(seat, "Serial number already logged in"); break;
    case LOGIN_RESULT_WRONG_PASSWORD:
    case LOGIN_RESULT_WRONG_PASSWORD_127: fail_companion(seat, "Incorrect password"); break;
    case LOGIN_RESULT_SUSPENDED: fail_companion(seat, "Serial suspended or connection limit"); break;
    case LOGIN_RESULT_LINE_BUSY: fail_companion(seat, "Server line busy or IP limit reached"); break;
    default: {
        char buf[64];
        snprintf(buf, sizeof(buf), "Login rejected (code %u)", result);
        fail_companion(seat, buf);
        break;
    }
    }
}

void comp_on_95(void) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    upload_seat_character(seat, false);
}

void comp_on_97(int checksum_ok) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto == NULL) {
        return;
    }
    if (checksum_ok != 0) {
        c.proto->send_server_time_request();
    } else {
        fail_companion(seat, "Save checksum rejected by server");
    }
}

void comp_on_B1(char*) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto != NULL) {
        c.proto->send_server_time_accepted();
    }
}

void comp_on_1A_D5(const char*) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto == NULL) {
        return;
    }
    // Automatically acknowledge welcome / MOTD scroll text boxes during login or ship/block transfer.
    if (c.state == COMP_CONNECTING || c.state == COMP_AWAITING_DIR_LIST) {
        c.proto->send_message_box_closed();
    }
}

void comp_on_07_A0_A1(int entry_count, GameListEntry*, GameListEntry&) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    c.state = COMP_AWAITING_DIR_LIST;
    c.has_dir_list = (entry_count > 0) ? 1 : 0;
    c.dir_request_sent = 0;
    SL_INFO("preburst", "online_split: P%d received dir list (%d entries)", seat + 1, entry_count);
}

void comp_on_67(TPlyJoinLobbyEntry*, int, int client_id, int, int lobby_number, int block_number, int, int) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    c.state = COMP_IN_LOBBY;
    c.has_dir_list = 0;
    c.dir_request_sent = 0;
    c.room_retries = 0;
    c.state_ticks = 0;
    c.assigned_client_id = client_id;
    c.current_lobby = lobby_number;
    c.current_block = block_number;
    c.target_lobby = lobby_number;
    SL_INFO("preburst", "online_split: P%d entered lobby %d block %d (cid=%d)", seat + 1, lobby_number, block_number,
            client_id);
}

void comp_on_08(int entry_count, GameListEntry* entries, GameListEntry&) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto == NULL || c.state != COMP_WAIT_GAME_LIST || !g_coord.room.active) {
        return;
    }
    int matched = -1;
    // When joining an existing room, prefer exact GameListEntry::tag match first.
    if (!g_coord.room.creating) {
        for (int i = 0; i < entry_count; ++i) {
            if (tags_equal(entries[i].tag, g_coord.room.tag)) {
                matched = i;
                break;
            }
        }
    }
    if (matched < 0) {
        const char* want = strip_pso_lang_prefix(g_coord.room.name);
        for (int i = 0; i < entry_count; ++i) {
            if (strncmp(entries[i].name, g_coord.room.name, sizeof(entries[i].name)) == 0 ||
                strcmp(strip_pso_lang_prefix(entries[i].name), want) == 0) {
                matched = i;
                break;
            }
        }
    }
    if (matched < 0) {
        if (c.room_retries < 12) {
            c.room_retries++;
            c.retry_cooldown = 15;
            c.state = COMP_IN_LOBBY;
            c.state_ticks = 0;
            return;
        }
        trigger_abort_room_join("Could not locate room for\ncompanion player.");
        c.state = COMP_IN_LOBBY;
        c.state_ticks = 0;
        return;
    }
    if ((entries[matched].episode & 0x10) != 0) {
        g_coord.capacity_refusals++;
        char buf[192];
        snprintf(buf, sizeof(buf), "Solo Mode room (max 1 player).\nCannot join with your\n%dP party.",
                 g_coord.seat_count);
        trigger_abort_room_join(buf);
        c.state = COMP_IN_LOBBY;
        c.state_ticks = 0;
        return;
    }
    const int occupied = (int)entries[matched].num_players;
    const int remaining_needed = g_coord.seat_count - seat;
    if ((kRoomMaxPlayers - occupied) < remaining_needed) {
        g_coord.capacity_refusals++;
        char buf[192];
        snprintf(buf, sizeof(buf), "Room filled up (%d/%d).\nNeed %d open slots for\nyour %dP party.", occupied,
                 kRoomMaxPlayers, remaining_needed, g_coord.seat_count);
        trigger_abort_room_join(buf);
        c.state = COMP_IN_LOBBY;
        c.state_ticks = 0;
        return;
    }
    SL_INFO("preburst", "online_split: P%d joining room '%s' (flags=0x%X, players=%u)", seat + 1, entries[matched].name,
            (unsigned)entries[matched].flags, (unsigned)entries[matched].num_players);
    c.proto->send_action(entries[matched], "", g_coord.room.password);
    c.state = COMP_JOIN_SENT;
    c.retry_cooldown = 0;
    c.state_ticks = 0;
}

void activate_in_game_split_screen();

void finish_companion_spawn_and_burst(int seat) {
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto == NULL || c.assigned_client_id < 0 || c.assigned_client_id >= ONLINE_SPLIT_MAX_CLIENTS) {
        return;
    }
    const int cid = c.assigned_client_id;
    const int pad = g_coord.seat_to_pad[seat];
    TPlyCharData* chr = seat_char_data_ptr(seat);
    if (chr == NULL) {
        fail_companion(seat, "Missing character data");
        return;
    }

    bind_seat_client(seat, cid);

    {
        ActiveSeatScope scope(seat);
        TObjPlayer* existing = get_player_by_client_id(cid);
        if (existing != NULL) {
            delete existing;
        }
        TObjPlayer* plr = create_player_object(cid, PLAYER_CONTROL_ROLE_LOCAL + pad, chr);
        if (plr != NULL) {
            plr->guild_card_tag.copy_from(reinterpret_cast<PlayerGuildCardTag*>(&c.proto->m_guildcard_tag));
            plr->reset_motion_fields();
            strncpy(lobby_player_names[cid], plr->get_name(), sizeof(lobby_player_names[0]) - 1);
            lobby_player_names[cid][sizeof(lobby_player_names[0]) - 1] = '\0';
        }
        c.proto->send_6F_burst_done();
    }

    c.state = COMP_IN_GAME;
    c.state_ticks = 0;
    SL_INFO("preburst", "online_split: P%d spawned & sent 6F (cid=%d, pad=%d)", seat + 1, cid, pad);

    if (g_coord.room.active && g_coord.room.next_seat == seat) {
        g_coord.room.next_seat++;
        if (g_coord.room.next_seat >= g_coord.seat_count) {
            activate_in_game_split_screen();
        }
    }
}

void comp_on_64(TPlyJoinGame& join_data) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    c.assigned_client_id = join_data.client_id;
    c.join_leader_id = join_data.leader_id;
    bind_seat_client(seat, join_data.client_id);
    c.state = COMP_WAIT_BURST;
    c.state_ticks = 0;
    SL_INFO("preburst", "online_split: P%d received 0x64 (cid=%d, leader=%d)", seat + 1, join_data.client_id,
            join_data.leader_id);
    // If somehow leader itself (unlikely since P1 joined first), spawn immediately.
    if (join_data.client_id == join_data.leader_id) {
        finish_companion_spawn_and_burst(seat);
    }
}

void comp_on_65(TPlyJoinLobbyEntry*, int, int) {
    // Seat 0 handles world player additions (0x65); companions ignore duplicate 0x65 notifications.
}

void comp_on_66(unsigned int, int, int) {
    // Seat 0 handles world player removals (0x66).
}

void comp_on_01_error(const char* msg) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if ((c.state == COMP_JOIN_SENT || c.state == COMP_WAIT_GAME_LIST) && g_coord.room.active) {
        // Retry if another player was temporarily loading.
        if (contains_icase(msg, "loading") && c.room_retries < 12) {
            c.room_retries++;
            c.retry_cooldown = 20;
            c.state = COMP_IN_LOBBY;
            c.state_ticks = 0;
            return;
        }
        if (contains_icase(msg, "full") || contains_icase(msg, "solo") || contains_icase(msg, "capacity")) {
            g_coord.capacity_refusals++;
        }
        char buf[192];
        snprintf(buf, sizeof(buf), "P%d could not join room:\n%s", seat + 1, msg != NULL ? msg : "error");
        trigger_abort_room_join(buf);
        c.state = COMP_IN_LOBBY;
        c.state_ticks = 0;
        return;
    }
    if (c.state == COMP_CHANGING_LOBBY) {
        // Visual lobby filled up mid-warp: NEVER disconnect the party — roll everyone back to the previous lobby.
        SL_WARN("preburst", "online_split: P%d lobby change rejected (%s), rolling back to lobby %d", seat + 1,
                msg != NULL ? msg : "error", g_coord.lobby_switch_from);
        c.state = COMP_IN_LOBBY;
        c.state_ticks = 0;
        g_coord.capacity_refusals++;
        char buf[192];
        if (g_coord.lobby_switch_from >= 0 && g_coord.lobby_switch_to >= 0) {
            snprintf(buf, sizeof(buf), "Lobby %d is full for\nyour %dP party.\nReturning to Lobby %d.",
                     g_coord.lobby_switch_to + 1, g_coord.seat_count, g_coord.lobby_switch_from + 1);
        } else {
            snprintf(buf, sizeof(buf), "Target lobby is full for\nyour %dP party.", g_coord.seat_count);
        }
        rollback_lobby_switch(buf);
        return;
    }
    if (c.state == COMP_RETURNING_LOBBY) {
        // Strict server rejected preferred lobby on return from game: try the next lobby in the block without failing.
        SL_WARN("preburst", "online_split: P%d return-to-lobby rejected (%s), trying next lobby", seat + 1,
                msg != NULL ? msg : "error");
        if (c.proto != NULL && c.proto->m_lobby_list_count > 1 && c.room_retries < 15) {
            c.room_retries++;
            const int next_idx = ((c.target_lobby >= 0 ? c.target_lobby : 0) + 1) % c.proto->m_lobby_list_count;
            c.target_lobby = next_idx;
            c.state_ticks = 0;
            c.proto->send_room_change(next_idx);
        } else {
            c.state = COMP_IN_LOBBY;
            c.state_ticks = 0;
        }
        return;
    }
    fail_companion(seat, msg != NULL ? msg : "Server error");
}

void comp_on_11_message(const char* msg, u8) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    CompanionSeat& c = g_coord.comp[seat];
    if (c.state == COMP_JOIN_SENT && g_coord.room.active && msg != NULL && msg[0] != '\0') {
        if (contains_icase(msg, "loading") && c.room_retries < 12) {
            c.room_retries++;
            c.retry_cooldown = 20;
            c.state = COMP_IN_LOBBY;
            c.state_ticks = 0;
            return;
        }
        if (contains_icase(msg, "full") || contains_icase(msg, "solo") || contains_icase(msg, "capacity")) {
            g_coord.capacity_refusals++;
        }
        char buf[192];
        snprintf(buf, sizeof(buf), "P%d could not join room:\n%s", seat + 1, msg);
        trigger_abort_room_join(buf);
        c.state = COMP_IN_LOBBY;
        c.state_ticks = 0;
    }
}

void comp_on_05_logout(void) {
    const int seat = online_split_dispatch_seat();
    if (seat <= 0 || seat >= g_coord.seat_count) {
        return;
    }
    if (!g_coord.disconnect_reported) {
        fail_companion(seat, "Logged out by server");
    }
}

void activate_in_game_split_screen() {
    if (!g_coord.active || g_coord.seat_count <= 1) {
        return;
    }

    // Populate chr_select_request_buffer.player_ids[req_idx] = seat.client_id (and -1 for unused).
    for (int i = 0; i < 4; ++i) {
        chr_select_request_buffer.player_ids[i] = -1;
    }
    for (int s = 0; s < g_coord.seat_count; ++s) {
        const int req = g_coord.seat_to_req_index[s];
        const int cid = g_coord.seat_to_client[s];
        if (req >= 0 && req < 4) {
            chr_select_request_buffer.player_ids[req] = cid;
        }
        const int pad = g_coord.seat_to_pad[s];
        if (pad >= 0 && pad < 4) {
            g_coord.pad_to_view[pad] = s;
        }
    }

    g_coord.in_game_split = 1;
    g_coord.room.active = 0;
    g_coord.games_entered++;

    // Ensure Seat 0's local player has its exact pad role too (in case P1 is not on pad 0).
    // (Seat 0 was created with PLAYER_CONTROL_ROLE_LOCAL + seat_to_pad[0].)

    // Turn on native split-screen views and load 3P background textures when seat_count == 3.
    set_split_screen_views(g_coord.seat_count);
    release_bg_multi_textures();
    load_bg_multi_textures();

    // Rebuild TWindowCtrl so split-screen TWindowCtrlPlayer HUDs are created for all local client_ids
    // (while keeping TWindowChat owned by Seat 0).
    if (TWindowCtrl::instance != NULL) {
        delete TWindowCtrl::instance;
    }
    new TWindowCtrl(tl_00);

    // Sync split-screen cameras immediately onto all local players' client_ids and seed every view's
    // obstruction anchor, view_pos, and view_yaw from its own player's camera pose.
    restore_player_cameras();
    if (camera_ctrl_instance != NULL) {
        for (int s = 0; s < g_coord.seat_count && s < ARRAY_COUNT(camera_ctrl_instance->split_look); ++s) {
            VecCopy(&camera_ctrl_instance->split_look[s], &camera_ctrl_instance->split_pos[s]);
            camera_ctrl_instance->split_obstructed[s] = 0;
            VecCopy(&camera_ctrl_instance->view_pos[s], &camera_ctrl_instance->split_pos[s]);
            Vec dir;
            dir.x = camera_ctrl_instance->split_tgt[s].x - camera_ctrl_instance->split_pos[s].x;
            dir.y = camera_ctrl_instance->split_tgt[s].y - camera_ctrl_instance->split_pos[s].y;
            dir.z = camera_ctrl_instance->split_tgt[s].z - camera_ctrl_instance->split_pos[s].z;
            if (dir.x != 0.0f || dir.z != 0.0f) {
                s32 pitch_unused = 0;
                direction_to_pitch_yaw(&dir, &pitch_unused, &camera_ctrl_instance->view_yaw[s]);
            }
        }
    }

    // Broadcast visibility & initial position (6x23 + 6x20) for all local seats so server & remote clients
    // immediately have every local player's position and visibility.
    online_split_send_visibility_all(1);

    SL_INFO("preburst", "online_split: activated %dP split-screen in-game (cids=[%d,%d,%d,%d])", g_coord.seat_count,
            g_coord.seat_to_client[0], g_coord.seat_to_client[1], g_coord.seat_to_client[2], g_coord.seat_to_client[3]);
}

void advance_companion_nav(int seat) {
    CompanionSeat& c = g_coord.comp[seat];
    if (c.proto == NULL || c.state == COMP_OFF || c.state == COMP_FAILED || c.state == COMP_IN_GAME) {
        return;
    }
    if (c.nav_cursor >= g_coord.nav_count) {
        return;
    }
    const NavStep& step = g_coord.nav[c.nav_cursor];
    if (step.kind == NAV_SELECT_DIR) {
        if (c.has_dir_list) {
            int matched = -1;
            const int count = c.proto->m_entry_count;
            for (int i = 0; i < count; ++i) {
                if (tags_equal(c.proto->m_game_entries[i].tag, step.tag)) {
                    matched = i;
                    break;
                }
            }
            if (matched < 0 && step.name[0] != '\0') {
                const char* want = strip_pso_lang_prefix(step.name);
                for (int i = 0; i < count; ++i) {
                    if (strncmp(c.proto->m_game_entries[i].name, step.name, sizeof(c.proto->m_game_entries[i].name)) ==
                            0 ||
                        strcmp(strip_pso_lang_prefix(c.proto->m_game_entries[i].name), want) == 0) {
                        matched = i;
                        break;
                    }
                }
            }
            if (matched < 0 && count > 0) {
                matched = step.fallback_index;
                if (matched < 0 || matched >= count) {
                    matched = 0;
                }
            }
            if (matched >= 0 && matched < count) {
                SL_INFO("preburst", "online_split: P%d mirroring dir select '%s' (idx=%d)", seat + 1,
                        c.proto->m_game_entries[matched].name, matched);
                c.proto->send_action(c.proto->m_game_entries[matched], step.action_title, "");
                c.has_dir_list = 0;
                c.dir_request_sent = 0;
                c.nav_cursor++;
                c.state = COMP_AWAITING_DIR_LIST;
            }
        } else if (c.state == COMP_IN_LOBBY && step.request_cmd != 0 && !c.dir_request_sent) {
            if (step.request_cmd == CMD_A0_SHIP_LIST) {
                c.proto->send_ship_list_request();
            } else if (step.request_cmd == CMD_A1_BLOCK_LIST) {
                c.proto->send_block_list_request();
            }
            c.dir_request_sent = 1;
            c.state = COMP_AWAITING_DIR_LIST;
        }
    } else if (step.kind == NAV_CHANGE_LOBBY) {
        if (c.state == COMP_IN_LOBBY) {
            if (c.current_lobby == step.lobby_idx && c.current_block == g_coord.p1_block) {
                c.nav_cursor++;
            } else if (c.proto->m_lobby_list_count > step.lobby_idx && step.lobby_idx >= 0) {
                c.proto->send_room_change(step.lobby_idx);
                c.state = COMP_CHANGING_LOBBY;
                c.target_lobby = step.lobby_idx;
                c.state_ticks = 0;
                c.nav_cursor++;
            }
        }
    }
}

// --- Subcommand classification for owning-seat resolution & echo filtering -------------------------------------------

// Returns true iff bytes [2..3] of `subcmd` hold a player-owned client_id (G_ClientIDHeader::client_id).
bool subcmd_has_player_client_id(u8 subcmd) {
    switch (subcmd) {
    case SUBCMD_6x06_SEND_GUILD_CARD:
    case SUBCMD_6x07_SYMBOL_CHAT:
    case SUBCMD_6x0C_ADD_STATUS_EFFECT:
    case SUBCMD_6x0D_REMOVE_STATUS_EFFECT:
    case SUBCMD_6x0E_CLEAR_NEGATIVE_STATUS_EFFECTS:
    case SUBCMD_6x1B_ENABLE_PK_MODE_FOR_PLAYER:
    case SUBCMD_6x1C_DISABLE_PK_MODE_FOR_PLAYER:
    case SUBCMD_6x1F_SET_PLAYER_FLOOR:
    case SUBCMD_6x20_SET_POSITION:
    case SUBCMD_6x21_INTER_LEVEL_WARP:
    case SUBCMD_6x22_SET_PLAYER_INVISIBLE:
    case SUBCMD_6x23_SET_PLAYER_VISIBLE:
    case SUBCMD_6x24_TELEPORT_PLAYER:
    case SUBCMD_6x25_EQUIP_ITEM:
    case SUBCMD_6x26_UNEQUIP_ITEM:
    case SUBCMD_6x27_USE_ITEM:
    case SUBCMD_6x28_FEED_MAG:
    case SUBCMD_6x29_DELETE_INVENTORY_ITEM:
    case SUBCMD_6x2A_DROP_ITEM:
    case SUBCMD_6x2B_CREATE_INVENTORY_ITEM:
    case SUBCMD_6x2C_IMPOSE_HOLD:
    case SUBCMD_6x2D_RELEASE_HOLD:
    case SUBCMD_6x2E_SET_OR_CLEAR_PLAYER_FLAGS:
    case SUBCMD_6x2F_CHANGE_PLAYER_HP:
    case SUBCMD_6x30_CHANGE_PLAYER_LEVEL:
    case SUBCMD_6x31_USE_MEDICAL_CENTER:
    case SUBCMD_6x33_REVIVE_PLAYER:
    case SUBCMD_6x37_PHOTON_BLAST:
    case SUBCMD_6x38_DONATE_TO_PHOTON_BLAST:
    case SUBCMD_6x39_SET_PHOTON_BLAST_READY_FLAG:
    case SUBCMD_6x3A_CLEAR_PHOTON_BLAST_READY_FLAG:
    case SUBCMD_6x3B_CLEAR_TEMPORARY_PHOTON_BLAST_STATE_FLAGS:
    case SUBCMD_6x3E_STOP_AT_POSITION:
    case SUBCMD_6x3F_SET_POSITION:
    case SUBCMD_6x40_WALK_TO_POSITION:
    case SUBCMD_6x41_MOVE_TO_POSITION:
    case SUBCMD_6x42_RUN_TO_POSITION:
    case SUBCMD_6x43_ATTACK:
    case SUBCMD_6x44_ATTACK:
    case SUBCMD_6x45_ATTACK:
    case SUBCMD_6x46_ATTACK_FINISHED:
    case SUBCMD_6x47_CAST_TECHNIQUE:
    case SUBCMD_6x48_CAST_TECHNIQUE_COMPLETE:
    case SUBCMD_6x49_EXECUTE_PHOTON_BLAST:
    case SUBCMD_6x4A_SHIELD_ATTACK:
    case SUBCMD_6x4B_HIT_BY_ENEMY:
    case SUBCMD_6x4C_HIT_BY_ENEMY:
    case SUBCMD_6x4D_PLAYER_DIED:
    case SUBCMD_6x4E_PLAYER_REVIVABLE:
    case SUBCMD_6x4F_PLAYER_REVIVED:
    case SUBCMD_6x50_SWITCH_INTERACTION:
    case SUBCMD_6x52_SET_ANIMATION_STATE:
    case SUBCMD_6x53_ENTER_FREEZE_STATE:
    case SUBCMD_6x55_INTRA_MAP_WARP:
    case SUBCMD_6x56_SET_PLAYER_POSITION_AND_ANGLE:
    case SUBCMD_6x57_ENTER_OFF_FLOOR_STATE:
    case SUBCMD_6x58_LOBBY_ANIMATION:
    case SUBCMD_6x59_PICK_UP_ITEM:
    case SUBCMD_6x5A_PICK_UP_ITEM_REQUEST:
    case SUBCMD_6x5D_DROP_STACKED_ITEM:
    case SUBCMD_6x5E_BUY_SHOP_ITEM:
    case SUBCMD_6x66_USE_STAR_ATOMIZER:
    case SUBCMD_6x68_SET_TELEPIPE_STATE:
    case SUBCMD_6x70_SYNC_PLAYER_DISP_AND_INVENTORY:
    case SUBCMD_6x74_WORD_SELECT:
    case SUBCMD_6x7A_ENABLE_STEALTH_SUIT_EFFECT:
    case SUBCMD_6x7B_DISABLE_STEALTH_SUIT_EFFECT:
    case SUBCMD_6x81_DISABLE_DROP_WEAPON_ON_DEATH:
    case SUBCMD_6x82_ENABLE_DROP_WEAPON_ON_DEATH:
    case SUBCMD_6x83_PLACE_TRAP:
    case SUBCMD_6x87_SHRINK_PLAYER:
    case SUBCMD_6x88_RESTORE_SHRUNKEN_PLAYER:
    case SUBCMD_6x89_SET_KILLER_ENTITY_ID:
    case SUBCMD_6x8D_SET_TECHNIQUE_LEVEL_OVERRIDE:
    case SUBCMD_6x8F_ADD_BATTLE_DAMAGE_SCORES:
    case SUBCMD_6x90_SET_PLAYER_BATTLE_TEAM:
    case SUBCMD_6x9A_UPDATE_ENTITY_STAT:
    case SUBCMD_6x9B_LEVEL_UP_ALL_TECHNIQUES:
    case SUBCMD_6x9E_PLAYER_CAMERA_SHUTTER_SOUND:
    case SUBCMD_6xA1_REVIVE_PLAYER:
    case SUBCMD_6xAB_CREATE_LOBBY_CHAIR:
    case SUBCMD_6xAC_DELETE_MULTIPLE_INVENTORY_ITEMS:
    case SUBCMD_6xAE_SET_ANIMATION_STATE:
    case SUBCMD_6xAF_TURN_LOBBY_CHAIR:
    case SUBCMD_6xB0_MOVE_LOBBY_CHAIR:
    case SUBCMD_6xB2_PLAY_SOUND: return true;
    default: return false;
    }
}

int extract_subcmd_local_seat(const u8* bytes, int size_bytes) {
    if (bytes == NULL || size_bytes < 4) {
        return -1;
    }
    const u8 subcmd = bytes[0];
    if (!subcmd_has_player_client_id(subcmd)) {
        return -1;
    }
    const u16 cid = sl_load_le16(bytes + 2);
    if (cid < ONLINE_SPLIT_MAX_CLIENTS) {
        return g_coord.client_to_seat[cid];
    }
    return -1;
}

bool consume_local_broadcast_echo(const u8* bytes, int size_bytes) {
    if (bytes == NULL || size_bytes < 4) {
        return false;
    }
    const u8 subcmd = bytes[0];
    if (size_bytes <= kEchoMaxBytes) {
        u64 ha = 0;
        u64 hb = 0;
        hash_subcmd_bytes(bytes, size_bytes, &ha, &hb);
        int best = -1;
        u32 best_stamp = 0xFFFFFFFFu;
        for (int i = 0; i < kEchoRingSize; ++i) {
            const LocalBroadcastEntry& e = g_echo_ring[i];
            if (e.used && e.subcmd == subcmd && e.size == (u16)size_bytes && e.hash_a == ha && e.hash_b == hb) {
                if (best < 0 || e.tick_stamp < best_stamp) {
                    best = i;
                    best_stamp = e.tick_stamp;
                }
            }
        }
        if (best >= 0) {
            g_echo_ring[best].used = 0;
            return true;
        }
    }
    return false;
}

} // namespace

// --- Public API implementation ---------------------------------------------------------------------------------------

int online_split_is_active(void) { return g_coord.active ? 1 : 0; }

int online_split_is_in_game(void) { return (g_coord.active && g_coord.in_game_split) ? 1 : 0; }

int online_split_seat_count(void) { return g_coord.active && g_coord.seat_count > 1 ? g_coord.seat_count : 1; }

int online_split_is_local_client(int client_id) {
    if (g_coord.active && g_coord.in_game_split) {
        if (client_id < 0 || client_id >= ONLINE_SPLIT_MAX_CLIENTS) {
            return 0;
        }
        return g_coord.client_to_seat[client_id] >= 0 ? 1 : 0;
    }
    return (client_id == local_client_id) ? 1 : 0;
}

int online_split_client_to_seat(int client_id) {
    if (client_id < 0 || client_id >= ONLINE_SPLIT_MAX_CLIENTS) {
        return -1;
    }
    if (g_coord.active && g_coord.in_game_split) {
        return g_coord.client_to_seat[client_id];
    }
    if (!is_online() && is_split_screen() && client_id < 4) {
        return client_id;
    }
    return (client_id == local_client_id) ? 0 : -1;
}

int online_split_seat_to_client(int seat) {
    if (seat < 0 || seat >= ONLINE_SPLIT_MAX_SEATS) {
        return -1;
    }
    if (g_coord.active && g_coord.in_game_split) {
        if (seat >= g_coord.seat_count) {
            return -1;
        }
        return g_coord.seat_to_client[seat];
    }
    if (!is_online() && is_split_screen()) {
        return seat;
    }
    return (seat == 0) ? local_client_id : -1;
}

int online_split_seat_to_pad(int seat) {
    if (seat < 0 || seat >= ONLINE_SPLIT_MAX_SEATS) {
        return 0;
    }
    if (g_coord.active && seat < g_coord.seat_count) {
        return g_coord.seat_to_pad[seat];
    }
    return seat;
}

int online_split_seat_to_orig_slot(int seat) {
    if (seat < 0 || seat >= ONLINE_SPLIT_MAX_SEATS) {
        return -1;
    }
    if (g_coord.active && seat < g_coord.seat_count) {
        return g_coord.seat_to_orig_slot[seat];
    }
    return seat;
}

int online_split_seat_to_card_slot(int seat) {
    if (seat < 0 || seat >= ONLINE_SPLIT_MAX_SEATS) {
        return -1;
    }
    if (g_coord.active && seat < g_coord.seat_count) {
        return g_coord.seat_to_card_slot[seat];
    }
    return -1;
}

int online_split_pad_to_view(int pad_port) {
    if (pad_port < 0 || pad_port >= ONLINE_SPLIT_MAX_SEATS) {
        return -1;
    }
    if (g_coord.active && g_coord.in_game_split) {
        return g_coord.pad_to_view[pad_port];
    }
    return pad_port;
}

int online_split_client_to_view(int client_id) { return online_split_client_to_seat(client_id); }

int online_split_find_local_leader_seat(void) {
    if (g_coord.active && g_coord.in_game_split) {
        if (designated_client_id >= 0 && designated_client_id < ONLINE_SPLIT_MAX_CLIENTS) {
            return g_coord.client_to_seat[designated_client_id];
        }
        return -1;
    }
    return (local_client_id == designated_client_id) ? 0 : -1;
}

int online_split_active_seat(void) { return g_coord.active_seat; }

void online_split_enter_seat(int seat, int* prev_seat, int* prev_client) {
    *prev_seat = g_coord.active_seat;
    *prev_client = local_client_id;
    if (g_coord.active && seat >= 0 && seat < g_coord.seat_count) {
        g_coord.active_seat = seat;
        if (g_coord.seat_to_client[seat] >= 0) {
            local_client_id = g_coord.seat_to_client[seat];
        }
    }
}

void online_split_leave_seat(int prev_seat, int prev_client) {
    g_coord.active_seat = prev_seat;
    local_client_id = prev_client;
}

void online_split_enter_client(int client_id, int* prev_seat, int* prev_client) {
    *prev_seat = g_coord.active_seat;
    *prev_client = local_client_id;
    if (g_coord.active && g_coord.in_game_split && client_id >= 0 && client_id < ONLINE_SPLIT_MAX_CLIENTS) {
        const int seat = g_coord.client_to_seat[client_id];
        if (seat >= 0) {
            g_coord.active_seat = seat;
            local_client_id = client_id;
        }
    }
}

// --- Frontend entry & party setup ------------------------------------------------------------------------------------

void online_split_set_requested(int enabled) {
    g_coord.requested = enabled ? 1 : 0;
    if (!enabled) {
        online_split_reset_party();
    }
}

int online_split_is_requested(void) { return g_coord.requested ? 1 : 0; }

void online_split_prepare_party_from_select(void) {
    destroy_all_companions(false);
    memset(&g_coord.room, 0, sizeof(g_coord.room));
    g_coord.nav_count = 0;
    g_coord.in_game_split = 0;
    g_coord.active_seat = -1;
    g_coord.disconnect_reported = 0;
    g_coord.returning_to_lobby = 0;
    reset_lobby_tracking();
    clear_seat_client_bindings();
    clear_echo_ring();
    for (int i = 0; i < ONLINE_SPLIT_MAX_SEATS; ++i) {
        g_coord.seat_to_pad[i] = i;
        g_coord.seat_to_orig_slot[i] = -1;
        g_coord.seat_to_req_index[i] = -1;
        g_coord.seat_to_card_slot[i] = -1;
        g_coord.pad_to_view[i] = -1;
    }

    int count = 0;
    for (int i = 0; i < 4; ++i) {
        const int cslot = chr_select_request_buffer.card_slots[i];
        const int pid = chr_select_request_buffer.player_ids[i];
        if (cslot >= 0 && cslot < 7 && pid >= 0 && pid < 4 && count < ONLINE_SPLIT_MAX_SEATS) {
            g_coord.seat_to_req_index[count] = i;
            g_coord.seat_to_orig_slot[count] = pid;
            g_coord.seat_to_pad[count] = pid;
            g_coord.seat_to_card_slot[count] = cslot;
            g_coord.pad_to_view[pid] = count;
            count++;
        }
    }

    if (count > 1) {
        g_coord.active = 1;
        g_coord.seat_count = count;
        // Initialize Seat 0's single-player buffers (selection_index, selected_character_data,
        // active_character_save_record) so save header checks (compare_save_headers) and Lobby code reference Seat 0.
        if (g_coord.seat_to_card_slot[0] >= 0 && g_coord.seat_to_card_slot[0] < 7 &&
            card_character_save_buffer != NULL && selected_character_data != NULL &&
            active_character_save_record != NULL) {
            load_tables(g_coord.seat_to_card_slot[0]);
            TAdSinglePlyChrSelectGC::set_save_slot(g_coord.seat_to_card_slot[0]);
        }
        TPlyCharData* p0_chr = seat_char_data_ptr(0);
        CharacterSaveRecord* p0_rec = seat_save_record_ptr(0);
        if (p0_chr != NULL && selected_character_data != NULL) {
            *selected_character_data = *p0_chr;
        }
        if (p0_rec != NULL && active_character_save_record != NULL) {
            *active_character_save_record = *p0_rec;
        }
        SL_INFO("preburst", "online_split: prepared %dP party (orig_slots=[%d,%d,%d,%d], card_slots=[%d,%d,%d,%d])",
                count, g_coord.seat_to_orig_slot[0], g_coord.seat_to_orig_slot[1], g_coord.seat_to_orig_slot[2],
                g_coord.seat_to_orig_slot[3], g_coord.seat_to_card_slot[0], g_coord.seat_to_card_slot[1],
                g_coord.seat_to_card_slot[2], g_coord.seat_to_card_slot[3]);
    } else {
        g_coord.active = 0;
        g_coord.seat_count = 1;
    }
}

void online_split_reset_party(void) {
    teardown_split_session(false, false);
    g_coord.active = 0;
    g_coord.seat_count = 1;
    g_coord.disconnect_reported = 0;
}

// --- Per-TProtocol* redirect & dispatch isolation --------------------------------------------------------------------

void online_split_proto_set_redirect(const TProtocol* proto, u32 ip, u16 port) {
    ProtocolRedirectSlot* slot = find_redirect_slot(proto, true);
    if (slot != NULL) {
        slot->ip_addr = ip;
        slot->port = port;
        slot->has_redirect = 1;
    }
}

int online_split_proto_get_redirect(const TProtocol* proto, u32* ip_out, u16* port_out) {
    ProtocolRedirectSlot* slot = find_redirect_slot(proto, false);
    if (slot != NULL && slot->has_redirect) {
        if (ip_out != NULL) {
            *ip_out = slot->ip_addr;
        }
        if (port_out != NULL) {
            *port_out = slot->port;
        }
        return 1;
    }
    return 0;
}

void online_split_proto_set_meet_user(const TProtocol* proto, const TPlyMeetUserExtension* ext) {
    if (ext == NULL) {
        return;
    }
    ProtocolRedirectSlot* slot = find_redirect_slot(proto, true);
    if (slot != NULL) {
        slot->meet_user = *ext;
        slot->has_meet_user = 1;
    }
}

int online_split_proto_get_meet_user(const TProtocol* proto, TPlyMeetUserExtension* ext_out) {
    ProtocolRedirectSlot* slot = find_redirect_slot(proto, false);
    if (slot != NULL && slot->has_meet_user) {
        if (ext_out != NULL) {
            *ext_out = slot->meet_user;
        }
        return 1;
    }
    return 0;
}

void online_split_proto_clear(const TProtocol* proto) {
    ProtocolRedirectSlot* slot = find_redirect_slot(proto, false);
    if (slot != NULL) {
        memset(slot, 0, sizeof(*slot));
    }
}

int online_split_protocol_to_seat(const TProtocol* proto) {
    if (proto == NULL) {
        return -1;
    }
    if (proto == TLobby::protocol_instance) {
        return 0;
    }
    for (int s = 1; s < ONLINE_SPLIT_MAX_SEATS; ++s) {
        if (g_coord.comp[s].proto == proto) {
            return s;
        }
    }
    return -1;
}

int online_split_is_companion_protocol(const TProtocol* proto) {
    const int seat = online_split_protocol_to_seat(proto);
    return seat > 0 ? 1 : 0;
}

TProtocol* online_split_seat_protocol(int seat) {
    if (seat == 0) {
        return TLobby::protocol_instance;
    }
    if (seat > 0 && seat < g_coord.seat_count) {
        return g_coord.comp[seat].proto;
    }
    return NULL;
}

TProtocol* online_split_push_dispatch_protocol(TProtocol* proto) {
    TProtocol* prev = g_dispatch_proto;
    g_dispatch_proto = proto;
    return prev;
}

void online_split_pop_dispatch_protocol(TProtocol* prev) { g_dispatch_proto = prev; }

int online_split_dispatch_seat(void) { return online_split_protocol_to_seat(g_dispatch_proto); }

void online_split_defer_packet(TProtocol* proto, const union packet* pkt, int size) {
    const int seat = online_split_protocol_to_seat(proto);
    if (seat <= 0 || seat >= ONLINE_SPLIT_MAX_SEATS || pkt == NULL || size <= 0) {
        return;
    }
    g_coord.comp[seat].deferred.append(pkt, size);
}

void online_split_set_companions_pings_only(int pings_only) {
    if (!g_coord.active) {
        return;
    }
    for (int s = 1; s < g_coord.seat_count; ++s) {
        if (g_coord.comp[s].proto != NULL) {
            g_coord.comp[s].proto->m_handle_pings_only = pings_only ? 1 : 0;
        }
    }
}

void online_split_drain_companion_deferred(void) {
    if (!g_coord.active) {
        return;
    }
    union packet* scratch = NULL;
    for (int s = 1; s < g_coord.seat_count; ++s) {
        CompanionSeat& c = g_coord.comp[s];
        if (c.proto == NULL) {
            continue;
        }
        c.proto->m_handle_pings_only = 0;
        DeferredNode* cur = c.deferred.head;
        c.deferred.head = NULL;
        c.deferred.tail = NULL;
        c.deferred.count = 0;
        if (cur != NULL && scratch == NULL) {
            scratch = static_cast<union packet*>(malloc(sizeof(union packet)));
        }
        while (cur != NULL) {
            DeferredNode* nxt = cur->next;
            if (scratch != NULL && cur->size > 0 && cur->size <= (int)sizeof(union packet)) {
                memset(scratch, 0, sizeof(*scratch));
                memcpy(scratch, cur->data, (size_t)cur->size);
                c.proto->handle_command(scratch);
            }
            free(cur);
            cur = nxt;
        }
    }
    free(scratch);
}

// --- Coordinator lifecycle, lobby mirroring, room join/create, return to lobby ---------------------------------------

void online_split_on_lobby_init(void) {
    teardown_split_session(false, false);
    g_coord.disconnect_reported = 0;
    if (g_coord.active) {
        // Keep Ship/Block/Lobby full-screen (split_screen_view_count = 1).
        set_split_screen_views(1);
    }
}

void online_split_on_lobby_shutdown(void) { teardown_split_session(false, false); }

int online_split_on_connect_start(char* err_out, int err_cap) {
    if (!g_coord.active || g_coord.seat_count <= 1) {
        return 1;
    }

    char host[64];
    u16 port = 0;
    if (preburst_online_server(host, sizeof(host), &port) == 0) {
        if (err_out != NULL && err_cap > 0) {
            snprintf(err_out, (size_t)err_cap, "No server selected.");
        }
        return 0;
    }

    for (int s = 1; s < g_coord.seat_count; ++s) {
        preburst_license lic;
        memset(&lic, 0, sizeof(lic));
        if (preburst_online_seat_license((uint32_t)s, &lic) == 0) {
            if (preburst_memcard_get_seat_license((uint32_t)s, &lic) == 0) {
                if (err_out != NULL && err_cap > 0) {
                    snprintf(err_out, (size_t)err_cap, "P%d has no valid Hunter's License.", s + 1);
                }
                destroy_all_companions(false);
                return 0;
            }
        }

        void* storage = ::operator new(sizeof(TProtocol), std::nothrow);
        if (storage == NULL) {
            if (err_out != NULL && err_cap > 0) {
                snprintf(err_out, (size_t)err_cap, "Out of memory allocating P%d network session.", s + 1);
            }
            destroy_all_companions(false);
            return 0;
        }
        // parent = NULL so companion TProtocol never allocates from PSO's 488 KiB obj_heap or attaches to TObject tree.
        TProtocol* proto =
            ::new (storage) TProtocol(NULL, 0x36, current_language, lic.serial, lic.access_key, lic.password);

        proto->m_recv_handlers.handle_18_90_9A_recv_pso_regist_check = comp_on_9A;
        proto->m_recv_handlers.handle_92_9C_register_response_packet = comp_on_9C;
        proto->m_recv_handlers.handle_04_recv_login = comp_on_04;
        proto->m_recv_handlers.handle_95_request_character_data_packet = comp_on_95;
        proto->m_recv_handlers.handle_97_checksum_reply_packet = comp_on_97;
        proto->m_recv_handlers.handle_B1_current_time_packet = comp_on_B1;
        proto->m_recv_handlers.handle_1A_D5_recv_text = comp_on_1A_D5;
        proto->m_recv_handlers.handle_07_A0_A1_recv_dir_list = comp_on_07_A0_A1;
        proto->m_recv_handlers.handle_08_recv_game_list = comp_on_08;
        proto->m_recv_handlers.handle_67_recv_start_lobby2 = comp_on_67;
        proto->m_recv_handlers.handle_64_recv_start_game3 = comp_on_64;
        proto->m_recv_handlers.handle_65_recv_burst_game = comp_on_65;
        proto->m_recv_handlers.handle_66_recv_exit_game = comp_on_66;
        proto->m_recv_handlers.handle_01_recv_error = comp_on_01_error;
        proto->m_recv_handlers.handle_11_recv_message = comp_on_11_message;
        proto->m_recv_handlers.handle_05_recv_logout = comp_on_05_logout;

        CompanionSeat& c = g_coord.comp[s];
        memset(&c, 0, sizeof(c));
        c.proto = proto;
        c.state = COMP_CONNECTING;
        c.login_pending = 1;
        c.assigned_client_id = -1;
        c.join_leader_id = -1;
        c.current_lobby = -1;
        c.current_block = -1;
        c.target_lobby = -1;

        const server_connect_result res = proto->set_server_info("", "", lic.serial, lic.access_key, host, port);
        memset(&lic, 0, sizeof(lic));
        if (res != SERVER_CONNECT_OK) {
            if (err_out != NULL && err_cap > 0) {
                snprintf(err_out, (size_t)err_cap, "P%d failed to connect to server (%d).", s + 1, (int)res);
            }
            destroy_all_companions(false);
            return 0;
        }
        SL_INFO("preburst", "online_split: P%d TCP connected to %s:%u", s + 1, host, (unsigned)port);
    }
    return 1;
}

void online_split_tick(void) {
    if (!g_coord.active || g_coord.seat_count <= 1 || g_coord.disconnect_reported) {
        return;
    }
    g_coord.tick_counter++;

    // Tick every companion TProtocol and inspect connection health.
    for (int s = 1; s < g_coord.seat_count; ++s) {
        CompanionSeat& c = g_coord.comp[s];
        if (c.proto == NULL) {
            continue;
        }
        if (c.proto->m_is_invalid_packet != 0) {
            fail_companion(s, "Connection lost");
            trigger_party_disconnect(s, c.error_msg);
            return;
        }
        c.proto->run_task();
        if (c.state == COMP_FAILED || (c.proto != NULL && c.proto->m_is_invalid_packet != 0)) {
            if (c.state != COMP_FAILED) {
                fail_companion(s, "Connection lost");
            }
            trigger_party_disconnect(s, c.error_msg);
            return;
        }

        // Advance Ship/Block/Lobby navigation mirroring for this companion.
        advance_companion_nav(s);

        // Guard transient states against silent server drops or unhandled rejections so companions never wedge.
        if (c.state == COMP_WAIT_GAME_LIST || c.state == COMP_JOIN_SENT || c.state == COMP_WAIT_BURST ||
            c.state == COMP_CHANGING_LOBBY || c.state == COMP_RETURNING_LOBBY) {
            c.state_ticks++;
            if (c.state_ticks > kCompTransientTimeoutTicks) {
                if (c.state == COMP_CHANGING_LOBBY) {
                    SL_WARN("preburst", "online_split: P%d lobby change timed out; rolling back", s + 1);
                    c.state = COMP_IN_LOBBY;
                    c.state_ticks = 0;
                    rollback_lobby_switch("Timed out switching lobby.\nReturning party to previous\nlobby.");
                } else if (c.state == COMP_RETURNING_LOBBY) {
                    SL_WARN("preburst", "online_split: P%d return-to-lobby timed out", s + 1);
                    c.state = COMP_IN_LOBBY;
                    c.state_ticks = 0;
                } else {
                    char buf[192];
                    snprintf(buf, sizeof(buf), "Timed out waiting for P%d\nto join the game room.", s + 1);
                    c.state = COMP_IN_LOBBY;
                    c.state_ticks = 0;
                    trigger_abort_room_join(buf);
                }
            }
        }
    }

    // If P1's own room join or lobby warp was rejected with an error dialog, clear pending target state.
    if (g_coord.room.active && !g_coord.room.p1_burst_done && TLobby::lobby_state == LOBBY_STATE_ERROR_MESSAGE) {
        g_coord.room.active = 0;
        g_coord.room.abort_pending = 0;
    }
    if (g_coord.lobby_switch_pending && TLobby::lobby_state == LOBBY_STATE_ERROR_MESSAGE) {
        g_coord.lobby_switch_pending = 0;
        g_coord.capacity_refusals++;
    }

    // Drive sequential room joins once P1 has finished burst (0x6F).
    if (g_coord.room.active && g_coord.room.p1_burst_done && g_coord.room.next_seat < g_coord.seat_count) {
        const int next = g_coord.room.next_seat;
        CompanionSeat& c = g_coord.comp[next];
        if (c.proto != NULL && c.state == COMP_IN_LOBBY && c.nav_cursor >= g_coord.nav_count) {
            if (c.retry_cooldown > 0) {
                c.retry_cooldown--;
            } else {
                c.proto->send_game_list();
                c.state = COMP_WAIT_GAME_LIST;
                c.state_ticks = 0;
            }
        }
    }

    // Idle visual-lobby maintenance: execute pending lobby rollback, display deferred capacity/abort notices, or
    // unify the party into an open lobby if initial block entry overflowed a companion out of a full 12-player lobby.
    if (TLobby::lobby_entered_flag != 0 && TLobby::is_idle() && !g_coord.in_game_split && !g_coord.room.active &&
        !g_coord.returning_to_lobby && !g_coord.lobby_switch_pending && lobby_floor_reload_pending == 0) {
        if (g_coord.pending_rollback_lobby >= 0) {
            const int dst = g_coord.pending_rollback_lobby;
            g_coord.pending_rollback_lobby = -1;
            if (TLobby::protocol_instance != NULL && dst != TLobby::lobby_number &&
                dst < TLobby::protocol_instance->m_lobby_list_count) {
                g_coord.lobby_switch_internal = 1;
                TLobby::send_room_change(dst);
                return;
            }
        }
        if (g_coord.pending_lobby_notice[0] != '\0') {
            char msg[256];
            snprintf(msg, sizeof(msg), "%s", g_coord.pending_lobby_notice);
            g_coord.pending_lobby_notice[0] = '\0';
            TLobby::init_player_window_effect();
            handle_error(msg);
            return;
        }
        if (g_coord.p1_lobby >= 0 && g_coord.p1_lobby_other_players + g_coord.seat_count > kLobbyMaxPlayers &&
            g_coord.unify_attempts < 2 && TLobby::protocol_instance != NULL) {
            bool all_ready = true;
            int alt_lobby = -1;
            for (int s = 1; s < g_coord.seat_count; ++s) {
                const CompanionSeat& c = g_coord.comp[s];
                if (c.state != COMP_IN_LOBBY || c.nav_cursor < g_coord.nav_count ||
                    c.current_block != g_coord.p1_block) {
                    all_ready = false;
                    break;
                }
                if (alt_lobby < 0 && c.current_lobby >= 0 && c.current_lobby != g_coord.p1_lobby &&
                    c.current_lobby < TLobby::protocol_instance->m_lobby_list_count) {
                    alt_lobby = c.current_lobby;
                }
            }
            if (all_ready && alt_lobby >= 0) {
                g_coord.unify_attempts++;
                SL_INFO("preburst", "online_split: unifying %dP party from full lobby %d into open lobby %d",
                        g_coord.seat_count, g_coord.p1_lobby, alt_lobby);
                for (int s = 1; s < g_coord.seat_count; ++s) {
                    CompanionSeat& c = g_coord.comp[s];
                    if (c.proto != NULL && c.proto->m_connected != 0 && c.current_lobby != alt_lobby &&
                        alt_lobby < c.proto->m_lobby_list_count) {
                        c.proto->send_room_change(alt_lobby);
                        c.state = COMP_RETURNING_LOBBY;
                        c.target_lobby = alt_lobby;
                        c.room_retries = 0;
                        c.state_ticks = 0;
                    }
                }
                g_coord.lobby_switch_internal = 1;
                TLobby::send_room_change(alt_lobby);
            }
        }
    }
}

void online_split_record_dir_action(const GameListEntry* entry, int index, const char* action_title, u8 request_cmd) {
    if (!g_coord.active || entry == NULL || g_coord.nav_count >= kMaxNavSteps) {
        return;
    }
    NavStep& step = g_coord.nav[g_coord.nav_count++];
    memset(&step, 0, sizeof(step));
    step.kind = NAV_SELECT_DIR;
    step.tag = entry->tag;
    strncpy(step.name, entry->name, sizeof(step.name) - 1);
    if (action_title != NULL) {
        strncpy(step.action_title, action_title, sizeof(step.action_title) - 1);
    }
    step.fallback_index = index;
    step.request_cmd = request_cmd;
}

int online_split_check_lobby_capacity(int lobby_idx, char* err_out, int err_cap) {
    if (!g_coord.active || g_coord.seat_count <= 1 || g_coord.returning_to_lobby || g_coord.lobby_switch_internal) {
        return 1;
    }
    if (lobby_idx == TLobby::lobby_number) {
        return 1;
    }
    if (TLobby::protocol_instance != NULL && lobby_idx >= 0 &&
        lobby_idx < TLobby::protocol_instance->m_lobby_list_count && lobby_idx < 16) {
        const u32 raw_count = TLobby::protocol_instance->m_lobby_entries[lobby_idx].smth;
        if (raw_count <= (u32)kLobbyMaxPlayers) {
            int already_there = 0;
            for (int s = 1; s < g_coord.seat_count; ++s) {
                if (g_coord.comp[s].current_lobby == lobby_idx &&
                    g_coord.comp[s].current_block == TLobby::block_number) {
                    already_there++;
                }
            }
            const int occupied = (int)raw_count;
            const int needed = g_coord.seat_count - already_there;
            const int open_slots = kLobbyMaxPlayers - occupied;
            if (open_slots < needed) {
                g_coord.capacity_refusals++;
                if (err_out != NULL && err_cap > 0) {
                    snprintf(err_out, (size_t)err_cap,
                             "Lobby %d has %d/%d players.\nNeed %d open slots for\nyour %dP party.", lobby_idx + 1,
                             occupied, kLobbyMaxPlayers, needed, g_coord.seat_count);
                }
                SL_INFO("preburst", "online_split: refused lobby %d (%d/%d players, need %d slots)", lobby_idx + 1,
                        occupied, kLobbyMaxPlayers, needed);
                return 0;
            }
        }
    }
    return 1;
}

void online_split_on_p1_room_change(int lobby_idx) {
    if (!g_coord.active) {
        return;
    }
    if (g_coord.returning_to_lobby) {
        online_split_on_return_to_lobby_room_change(lobby_idx);
        return;
    }
    if (g_coord.lobby_switch_internal) {
        g_coord.lobby_switch_internal = 0;
        return;
    }
    // Defer companion NAV_CHANGE_LOBBY until P1's server-authoritative 0x67 confirms room for all local players.
    g_coord.lobby_switch_pending = 1;
    g_coord.lobby_switch_from = TLobby::lobby_number;
    g_coord.lobby_switch_to = lobby_idx;
}

void online_split_on_p1_lobby_enter(const TPlyJoinLobbyEntry* ents, int n, int lobby, int block) {
    if (!g_coord.active || g_coord.seat_count <= 1) {
        return;
    }
    if (block != g_coord.p1_block) {
        g_coord.unify_attempts = 0;
    }
    g_coord.p1_lobby = lobby;
    g_coord.p1_block = block;

    // Count non-party players currently occupying this lobby directly from the authoritative 0x67 member list.
    int other_players = 0;
    if (ents != NULL && n > 0) {
        for (int i = 0; i < n; ++i) {
            bool is_party = false;
            if (TLobby::protocol_instance != NULL &&
                tags_equal(TLobby::protocol_instance->m_guildcard_tag, ents[i].tag)) {
                is_party = true;
            }
            for (int s = 1; !is_party && s < g_coord.seat_count; ++s) {
                if (g_coord.comp[s].proto != NULL && tags_equal(g_coord.comp[s].proto->m_guildcard_tag, ents[i].tag)) {
                    is_party = true;
                }
            }
            if (!is_party) {
                other_players++;
            }
        }
    }
    g_coord.p1_lobby_other_players = other_players;
    if (TLobby::protocol_instance != NULL && lobby >= 0 && lobby < TLobby::protocol_instance->m_lobby_list_count &&
        lobby < 16 && n >= 0 && n <= kLobbyMaxPlayers) {
        TLobby::protocol_instance->m_lobby_entries[lobby].smth = (u32)n;
    }

    if (g_coord.lobby_switch_pending) {
        g_coord.lobby_switch_pending = 0;
        if (lobby == g_coord.lobby_switch_to) {
            if (other_players + g_coord.seat_count > kLobbyMaxPlayers) {
                g_coord.capacity_refusals++;
                SL_INFO("preburst",
                        "online_split: lobby %d has %d remote players + %dP party > %d; bouncing P1 back to lobby %d",
                        lobby + 1, other_players, g_coord.seat_count, kLobbyMaxPlayers, g_coord.lobby_switch_from + 1);
                if (g_coord.lobby_switch_from >= 0 && g_coord.lobby_switch_from != lobby) {
                    char buf[192];
                    snprintf(buf, sizeof(buf), "Lobby %d has %d/%d players.\nNeed %d open slots for\nyour %dP party.",
                             lobby + 1, other_players, kLobbyMaxPlayers, g_coord.seat_count, g_coord.seat_count);
                    g_coord.pending_rollback_lobby = g_coord.lobby_switch_from;
                    set_pending_lobby_notice(buf);
                }
                return;
            }
            if (g_coord.nav_count < kMaxNavSteps) {
                NavStep& step = g_coord.nav[g_coord.nav_count++];
                memset(&step, 0, sizeof(step));
                step.kind = NAV_CHANGE_LOBBY;
                step.lobby_idx = lobby;
            }
        }
    }
}

void online_split_on_p1_seq_jump(const TRecvPort* port_info, const TPlyMeetUserExtension* extension) {
    if (!g_coord.active || g_coord.seat_count <= 1 || port_info == NULL || extension == NULL) {
        return;
    }
    g_coord.lobby_switch_pending = 0;
    g_coord.pending_rollback_lobby = -1;
    for (int s = 1; s < g_coord.seat_count; ++s) {
        CompanionSeat& c = g_coord.comp[s];
        if (c.proto != NULL) {
            TRecvPort port_copy = *port_info;
            TPlyMeetUserExtension ext_copy = *extension;
            c.state = COMP_CONNECTING;
            c.has_dir_list = 0;
            c.dir_request_sent = 0;
            c.nav_cursor = g_coord.nav_count;
            c.state_ticks = 0;
            c.current_lobby = -1;
            c.current_block = -1;
            c.proto->seq_jump(port_copy, ext_copy);
        }
    }
}

int online_split_check_room_capacity(const GameListEntry* entry, char* err_out, int err_cap) {
    if (!g_coord.active || g_coord.seat_count <= 1 || entry == NULL) {
        return 1;
    }
    if ((entry->episode & 0x10) != 0) {
        g_coord.capacity_refusals++;
        if (err_out != NULL && err_cap > 0) {
            snprintf(err_out, (size_t)err_cap, "Solo Mode room (max 1 player).\nCannot join with your\n%dP party.",
                     g_coord.seat_count);
        }
        SL_INFO("preburst", "online_split: refused Solo Mode room '%s' for %dP party", entry->name, g_coord.seat_count);
        return 0;
    }
    const int occupied = (int)entry->num_players;
    const int open_slots = kRoomMaxPlayers - occupied;
    if (open_slots < g_coord.seat_count) {
        g_coord.capacity_refusals++;
        if (err_out != NULL && err_cap > 0) {
            snprintf(err_out, (size_t)err_cap, "Room has %d/%d players.\nNeed %d open slots for\nyour %dP party.",
                     occupied, kRoomMaxPlayers, g_coord.seat_count, g_coord.seat_count);
        }
        SL_INFO("preburst", "online_split: refused room '%s' (%d/%d players, need %d slots)", entry->name, occupied,
                kRoomMaxPlayers, g_coord.seat_count);
        return 0;
    }
    return 1;
}

void online_split_on_p1_create_room(const char* name, const char* password) {
    if (!g_coord.active || g_coord.seat_count <= 1) {
        return;
    }
    memset(&g_coord.room, 0, sizeof(g_coord.room));
    g_coord.room.active = 1;
    g_coord.room.creating = 1;
    g_coord.room.p1_burst_done = 0;
    g_coord.room.next_seat = 1;
    if (name != NULL) {
        strncpy(g_coord.room.name, name, sizeof(g_coord.room.name) - 1);
    }
    if (password != NULL) {
        strncpy(g_coord.room.password, password, sizeof(g_coord.room.password) - 1);
    }
    for (int s = 1; s < g_coord.seat_count; ++s) {
        g_coord.comp[s].room_retries = 0;
        g_coord.comp[s].retry_cooldown = 0;
    }
    SL_INFO("preburst", "online_split: P1 creating room '%s' for %dP party", g_coord.room.name, g_coord.seat_count);
}

void online_split_on_p1_join_room(const GameListEntry* entry, const char* password) {
    if (!g_coord.active || g_coord.seat_count <= 1 || entry == NULL) {
        return;
    }
    memset(&g_coord.room, 0, sizeof(g_coord.room));
    g_coord.room.active = 1;
    g_coord.room.creating = 0;
    g_coord.room.p1_burst_done = 0;
    g_coord.room.next_seat = 1;
    g_coord.room.tag = entry->tag;
    strncpy(g_coord.room.name, entry->name, sizeof(g_coord.room.name) - 1);
    if (password != NULL) {
        strncpy(g_coord.room.password, password, sizeof(g_coord.room.password) - 1);
    }
    for (int s = 1; s < g_coord.seat_count; ++s) {
        g_coord.comp[s].room_retries = 0;
        g_coord.comp[s].retry_cooldown = 0;
    }
    SL_INFO("preburst", "online_split: P1 joining room '%s' for %dP party", g_coord.room.name, g_coord.seat_count);
}

void online_split_on_p1_game_join(const TPlyJoinGame* join_data) {
    if (!g_coord.active || join_data == NULL) {
        return;
    }
    clear_seat_client_bindings();
    clear_echo_ring();
    bind_seat_client(0, join_data->client_id);
}

void online_split_on_p1_burst_done(void) {
    if (!g_coord.active || g_coord.seat_count <= 1) {
        return;
    }
    bind_seat_client(0, local_client_id);
    if (g_coord.room.abort_pending) {
        g_coord.room.abort_pending = 0;
        g_coord.room.active = 0;
        lobby_floor_reload_pending = 1;
        return;
    }
    if (g_coord.room.active) {
        g_coord.room.p1_burst_done = 1;
        SL_INFO("preburst", "online_split: P1 burst done (cid=%d), starting companion joins", (int)local_client_id);
    }
}

int online_split_on_game_player_add_entry(const TPlyJoinLobbyEntry* entry) {
    if (!g_coord.active || g_coord.seat_count <= 1 || entry == NULL) {
        return -1;
    }
    for (int s = 1; s < g_coord.seat_count; ++s) {
        CompanionSeat& c = g_coord.comp[s];
        if (c.proto != NULL && tags_equal(c.proto->m_guildcard_tag, entry->tag)) {
            c.assigned_client_id = entry->client_id;
            bind_seat_client(s, entry->client_id);
            return s;
        }
    }
    return -1;
}

void online_split_on_player_remove(unsigned int client_id) {
    if (!g_coord.active || !g_coord.in_game_split) {
        return;
    }
    if (client_id < ONLINE_SPLIT_MAX_CLIENTS) {
        const int seat = g_coord.client_to_seat[client_id];
        if (seat > 0 && !g_coord.returning_to_lobby) {
            trigger_party_disconnect(seat, "Removed from game room");
        }
    }
}

void online_split_on_return_to_lobby_begin(void) {
    if (!g_coord.active) {
        return;
    }
    // Flush all N captured local characters cleanly to card before leaving the room.
    TAdSinglePlyChrSelectGC::load_character_from_card(1);
    g_coord.returning_to_lobby = 1;
    g_coord.in_game_split = 0;
    g_coord.room.active = 0;
    clear_seat_client_bindings();
    clear_echo_ring();
    // Restore full-screen lobby mode (split_screen_view_count = 1).
    set_split_screen_views(1);
    release_bg_multi_textures();
    SL_INFO("preburst", "online_split: returning all %d seats to Lobby (restoring 1P full-screen)", g_coord.seat_count);
}

void online_split_on_return_to_lobby_room_change(int lobby_idx) {
    if (!g_coord.active) {
        return;
    }
    for (int s = 1; s < g_coord.seat_count; ++s) {
        CompanionSeat& c = g_coord.comp[s];
        if (c.proto != NULL && c.proto->m_connected != 0) {
            int idx = lobby_idx;
            if (c.proto->m_lobby_list_count > 0 && (idx < 0 || idx >= c.proto->m_lobby_list_count)) {
                idx = 0;
            }
            // Skip companions already sitting idle in this exact lobby (e.g. after an aborted 3P/4P room join).
            if (c.state == COMP_IN_LOBBY && c.current_lobby == idx && c.current_block == g_coord.p1_block) {
                continue;
            }
            c.proto->send_room_change(idx);
            c.state = COMP_RETURNING_LOBBY;
            c.target_lobby = idx;
            c.room_retries = 0;
            c.state_ticks = 0;
        }
    }
    g_coord.returning_to_lobby = 0;
}

void online_split_send_keepalive_all(void) {
    if (!g_coord.active) {
        return;
    }
    for (int s = 1; s < g_coord.seat_count; ++s) {
        if (g_coord.comp[s].proto != NULL && g_coord.comp[s].proto->m_connected != 0) {
            g_coord.comp[s].proto->send_keepalive();
        }
    }
}

void online_split_send_quest_barrier_all(void) {
    if (!g_coord.active) {
        return;
    }
    for (int s = 1; s < g_coord.seat_count; ++s) {
        if (g_coord.comp[s].proto != NULL && g_coord.comp[s].proto->m_connected != 0) {
            g_coord.comp[s].proto->send_quest_barrier();
        }
    }
}

void online_split_send_game_character_all(void) {
    if (!g_coord.active) {
        return;
    }
    for (int s = 1; s < g_coord.seat_count; ++s) {
        if (g_coord.comp[s].proto != NULL && g_coord.comp[s].proto->m_connected != 0) {
            upload_seat_character(s, true);
        }
    }
}

void online_split_send_logout_all(void) {
    if (!g_coord.active) {
        return;
    }
    for (int s = 1; s < g_coord.seat_count; ++s) {
        if (g_coord.comp[s].proto != NULL && g_coord.comp[s].proto->m_connected != 0) {
            g_coord.comp[s].proto->send_logout();
        }
    }
}

void online_split_on_p1_disconnect(void) {
    if (!g_coord.active || g_coord.disconnect_reported) {
        return;
    }
    g_coord.disconnect_reported = 1;
    teardown_split_session(true, true);
}

// --- Packet routing & deduplication ----------------------------------------------------------------------------------

TProtocol* online_split_resolve_outbound_protocol(const void* subcmd_bytes, int size_bytes, int* out_seat) {
    int seat = 0;
    if (g_coord.active && g_coord.seat_count > 1) {
        // Precedence:
        // 1. Explicit local G_ClientIDHeader::client_id (for player-owned subcommands)
        // 2. ActiveSeatScope (g_coord.active_seat)
        // 3. Local leader seat if is_local_client(designated_client_id)
        // 4. Seat 0
        int resolved = extract_subcmd_local_seat(static_cast<const u8*>(subcmd_bytes), size_bytes);
        if (resolved < 0 && g_coord.active_seat >= 0 && g_coord.active_seat < g_coord.seat_count) {
            resolved = g_coord.active_seat;
        }
        if (resolved < 0) {
            resolved = online_split_find_local_leader_seat();
        }
        if (resolved < 0) {
            resolved = 0;
        }
        seat = resolved;
        if (seat >= 0 && seat < ONLINE_SPLIT_MAX_SEATS) {
            g_coord.outbound_6x_by_seat[seat]++;
        }
    }
    if (out_seat != NULL) {
        *out_seat = seat;
    }
    TProtocol* proto = online_split_seat_protocol(seat);
    return proto != NULL ? proto : TLobby::protocol_instance;
}

void online_split_note_local_broadcast(int sender_seat, const void* subcmd_bytes, int size_bytes) {
    if (!g_coord.active || sender_seat <= 0 || subcmd_bytes == NULL || size_bytes < 4 || size_bytes > kEchoMaxBytes) {
        return;
    }
    const u8* src = static_cast<const u8*>(subcmd_bytes);
    const int idx = (int)(g_echo_seq % (u32)kEchoRingSize);
    LocalBroadcastEntry& e = g_echo_ring[idx];
    e.used = 1;
    e.subcmd = src[0];
    e.size = (u16)size_bytes;
    e.tick_stamp = ++g_echo_seq;
    hash_subcmd_bytes(src, size_bytes, &e.hash_a, &e.hash_b);
}

int online_split_dispatch_inbound_6x(TProtocol* proto, u8 outer_cmd, u8* buf, int size_bytes) {
    if (!g_coord.active || g_coord.seat_count <= 1) {
        return 0; // Vanilla single-player path
    }
    const int seat = online_split_protocol_to_seat(proto);
    if (seat < 0) {
        return 0;
    }

    const bool is_broadcast = (outer_cmd == CMD_60_PSO_DATA || outer_cmd == CMD_6C_PSO_DATA_LONG);
    const bool is_targeted = (outer_cmd == CMD_62_PSO_DATA || outer_cmd == CMD_6D_PSO_DATA_LONG);

    // Companion seats (1..N-1): drop duplicate peer 0x60/0x6C broadcasts; dispatch targeted 0x62/0x6D inside
    // ActiveSeatScope(seat).
    if (seat > 0) {
        if (is_broadcast) {
            g_coord.inbound_6x_dropped_dups++;
            return 1;
        }
        if (!is_targeted) {
            return 1;
        }
        // Walk subcommands inside this targeted 0x62/0x6D packet.
        u8* cursor = buf;
        s32 remaining = size_bytes;
        while (remaining >= 4) {
            const u8 subcmd = cursor[0];
            const u32 cmd_bytes = subcmd_byte_len(cursor, remaining);
            if (cmd_bytes == 0) {
                break;
            }
            // During companion join burst, Seat 0 already applied world state (6x6B..6x6F) and existing remote players
            // (6x70). Companion only handles 6x71 to spawn itself and send 0x6F.
            if (g_coord.comp[seat].state == COMP_WAIT_BURST) {
                if (subcmd == SUBCMD_6x71_UNBLOCK_GAME_JOIN) {
                    finish_companion_spawn_and_burst(seat);
                } else if (subcmd == SUBCMD_6x6B_SYNC_ENEMY_STATE || subcmd == SUBCMD_6x6C_SYNC_OBJECT_STATE ||
                           subcmd == SUBCMD_6x6D_SYNC_ITEM_STATE || subcmd == SUBCMD_6x6E_SYNC_SET_FLAG_STATE ||
                           subcmd == SUBCMD_6x6F_SET_QUEST_FLAGS ||
                           subcmd == SUBCMD_6x70_SYNC_PLAYER_DISP_AND_INVENTORY || subcmd == SUBCMD_6x72_RESUME_GAME) {
                    g_coord.inbound_6x_dropped_dups++;
                } else {
                    ActiveSeatScope scope(seat);
                    recv_pso_data_buf(cursor, (size_t)cmd_bytes);
                }
            } else {
                // Skip 6x70 for local siblings or already-present players when received on companions.
                if (subcmd == SUBCMD_6x71_UNBLOCK_GAME_JOIN) {
                    g_coord.inbound_6x_dropped_dups++;
                } else {
                    ActiveSeatScope scope(seat);
                    recv_pso_data_buf(cursor, (size_t)cmd_bytes);
                }
            }
            cursor += cmd_bytes;
            remaining -= (s32)cmd_bytes;
        }
        return 1;
    }

    // Seat 0 (World Sink): walk subcommands, drop echoes of local companion broadcasts, and dispatch the rest.
    u8* cursor = buf;
    s32 remaining = size_bytes;
    while (remaining >= 4) {
        const u32 cmd_bytes = subcmd_byte_len(cursor, remaining);
        if (cmd_bytes == 0) {
            break;
        }

        if (is_broadcast && consume_local_broadcast_echo(cursor, (int)cmd_bytes)) {
            g_coord.inbound_6x_dropped_echoes++;
            cursor += cmd_bytes;
            remaining -= (s32)cmd_bytes;
            continue;
        }

        // Dispatch inside Seat 0 scope (or the target local seat if server-generated for a companion).
        const int target_seat = extract_subcmd_local_seat(cursor, (int)cmd_bytes);
        if (target_seat > 0 && is_broadcast) {
            ActiveSeatScope scope(target_seat);
            recv_pso_data_buf(cursor, (size_t)cmd_bytes);
        } else {
            ActiveSeatScope scope(0);
            recv_pso_data_buf(cursor, (size_t)cmd_bytes);
        }

        cursor += cmd_bytes;
        remaining -= (s32)cmd_bytes;
    }
    return 1;
}

int online_split_should_dispatch_inbound_chat_or_msg(const TProtocol* proto) {
    if (!g_coord.active || g_coord.seat_count <= 1) {
        return 1;
    }
    // Deduplicate inbound 0x06 chat / 0x11 server messages on Seat 0; allow companion error-detection during join.
    const int seat = online_split_protocol_to_seat(proto);
    if (seat <= 0) {
        return 1;
    }
    if (g_coord.comp[seat].state == COMP_JOIN_SENT) {
        return 1;
    }
    return 0;
}

TProtocol* online_split_resolve_social_protocol(void) {
    if (g_coord.active && g_coord.active_seat > 0 && g_coord.active_seat < g_coord.seat_count) {
        TProtocol* p = online_split_seat_protocol(g_coord.active_seat);
        if (p != NULL) {
            return p;
        }
    }
    return TLobby::protocol_instance;
}

// --- Warp sync, visibility, and 6x1F helpers -------------------------------------------------------------------------

void online_split_send_floor_warp_companions(u16 dest_floor) {
    if (!g_coord.active || !g_coord.in_game_split) {
        return;
    }
    for (int s = 0; s < g_coord.seat_count; ++s) {
        const int cid = g_coord.seat_to_client[s];
        if (cid < 0) {
            continue;
        }
        TObjPlayer* p = get_player_by_client_id(cid);
        if (p != NULL && !p->is_remotely_controlled()) {
            ActiveSeatScope scope(s);
            G_InterLevelWarp_6x21 m;
            m.init();
            m.header.client_id = p->get_entity_id();
            m.floor = dest_floor;
            m.send();
        }
    }
}

void online_split_send_visibility_all(int visible) {
    if (!g_coord.active || !g_coord.in_game_split) {
        return;
    }
    for (int s = 0; s < g_coord.seat_count; ++s) {
        const int cid = g_coord.seat_to_client[s];
        if (cid < 0) {
            continue;
        }
        TObjPlayer* p = get_player_by_client_id(cid);
        if (p == NULL || p->is_remotely_controlled()) {
            continue;
        }
        ActiveSeatScope scope(s);
        if (visible) {
            G_SetPlayerVisible_6x23 cmd;
            cmd.init();
            cmd.header.client_id = p->get_entity_id();
            cmd.send();

            // Send arrival 6x20 position & floor so server (item pickup checks) and remote clients stay synced.
            G_SetPosition_6x20 pos;
            pos.init();
            pos.header.client_id = p->get_entity_id();
            pos.floor = p->get_floor();
            VecCopy(&pos.pos, &p->position);
            pos.angle_y = p->rotation.y;
            pos.send();
        } else {
            G_SetPlayerInvisible_6x22 cmd;
            cmd.init();
            cmd.header.client_id = p->get_entity_id();
            cmd.send();
        }
    }
}

void online_split_respond_6x1F_all(u16 requester_client_id) {
    if (!g_coord.active || !g_coord.in_game_split) {
        return;
    }
    for (int s = 0; s < g_coord.seat_count; ++s) {
        const int cid = g_coord.seat_to_client[s];
        if (cid < 0 || cid == (int)requester_client_id) {
            continue;
        }
        TObjPlayer* local = get_player_by_client_id(cid);
        if (local == NULL || local->is_remotely_controlled()) {
            continue;
        }
        ActiveSeatScope scope(s);
        G_SetPosition_6x20 position;
        position.init();
        position.header.client_id = local->get_entity_id();
        position.floor = local->get_floor();
        VecCopy(&position.pos, &local->position);
        position.angle_y = local->rotation.y;
        position.send();
        if (TFontSmallLobby::is_current_area_lobby()) {
            G_SetAnimationState_6xAE anim;
            anim.init();
            anim.header.client_id = local->get_entity_id();
            anim.player_flags = local->get_state_flags();
            anim.animation_number = local->get_requested_action();
            anim.animation_timer = local->get_frame();
            anim.send_to(requester_client_id);
        }
    }
}

int online_split_any_local_player_alive(void) {
    if (!g_coord.active || !g_coord.in_game_split) {
        return 0;
    }
    for (int s = 0; s < g_coord.seat_count; ++s) {
        const int cid = g_coord.seat_to_client[s];
        if (cid < 0) {
            continue;
        }
        TObjPlayer* p = get_player_by_client_id(cid);
        if (p != NULL && !p->is_remotely_controlled() && !p->is_actor_dead()) {
            return 1;
        }
    }
    return 0;
}

extern "C" void preburst_online_split_get_state(preburst_online_split_state* out) {
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->active = g_coord.active;
    out->in_game = g_coord.in_game_split;
    out->seat_count = g_coord.active ? g_coord.seat_count : 1;
    out->view_count = get_active_view_count();
    out->games_entered = g_coord.games_entered;
    out->capacity_refusals = g_coord.capacity_refusals;
    out->inbound_6x_dropped_echoes = g_coord.inbound_6x_dropped_echoes;
    out->inbound_6x_dropped_dups = g_coord.inbound_6x_dropped_dups;

    int comp_conn = 0;
    int comp_lobby = 0;
    int comp_game = 0;
    for (int s = 1; s < g_coord.seat_count && s < ONLINE_SPLIT_MAX_SEATS; ++s) {
        if (g_coord.comp[s].proto != NULL && g_coord.comp[s].proto->m_connected != 0) {
            comp_conn++;
        }
        if (g_coord.comp[s].state == COMP_IN_LOBBY) {
            comp_lobby++;
        }
        if (g_coord.comp[s].state == COMP_IN_GAME) {
            comp_game++;
        }
    }
    out->companions_connected = comp_conn;
    out->companions_in_lobby = comp_lobby;
    out->companions_in_game = comp_game;

    for (int s = 0; s < ONLINE_SPLIT_MAX_SEATS; ++s) {
        const int cid = g_coord.seat_to_client[s];
        out->seat_clients[s] = cid;
        out->seat_pads[s] = g_coord.seat_to_pad[s];
        out->outbound_6x_by_seat[s] = g_coord.outbound_6x_by_seat[s];
        out->seat_floors[s] = -1;
        if (cid >= 0 && cid < ONLINE_SPLIT_MAX_CLIENTS) {
            TObjPlayer* p = get_player_by_client_id(cid);
            if (p != NULL) {
                out->seat_floors[s] = p->get_floor();
                out->seat_pos[s][0] = p->position.x;
                out->seat_pos[s][1] = p->position.y;
                out->seat_pos[s][2] = p->position.z;
            }
        }
    }
}
