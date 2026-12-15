// sonar-override: psov3 .text:0x801DDF18 change
// Online split-screen: track the currently dispatching TProtocol* around command handlers so static recv callbacks
// can identify their seat cleanly.
#include "online_split.h"

int TProtocol::handle_command(union packet *pkt) {
    static const command_handler_entry handlers[] = { { CMD_01_ERROR, &TProtocol::recv_error },
                                                      { CMD_03_REGIST, &TProtocol::recv_regist },
                                                      { CMD_04_LOGIN, &TProtocol::recv_login },
                                                      { CMD_05_LOGOUT, &TProtocol::recv_logout },
                                                      { CMD_06_CHAT, &TProtocol::recv_chat },
                                                      { CMD_07_DIR_LIST, &TProtocol::recv_dir_list },
                                                      { CMD_08_GAME_LIST, &TProtocol::recv_game_list },
                                                      { CMD_0E_START_GAME, &TProtocol::recv_start_game },
                                                      { CMD_64_JOIN_GAME, &TProtocol::recv_start_game3 },
                                                      { CMD_12_BANNER, &TProtocol::recv_banner },
                                                      { CMD_16_BANNER_HEAD, &TProtocol::recv_banner_head },
                                                      { CMD_44_DOWNLOAD_HEAD, &TProtocol::recv_download_head },
                                                      { CMD_13_DOWNLOAD, &TProtocol::recv_download },
                                                      { CMD_14_UPLOAD, &TProtocol::recv_upload },
                                                      { CMD_11_MESSAGE, &TProtocol::recv_message },
                                                      { CMD_18_REGIST_CHECK, &TProtocol::handle_cmd_90 },
                                                      { CMD_17_PORT_MAP_GREETING, &TProtocol::handle_cmd_9B },
                                                      { CMD_19_PORT, &TProtocol::recv_port },
                                                      { CMD_1A_TEXT, &TProtocol::recv_text },
                                                      { CMD_1B_BATTLE_DATA, &TProtocol::recv_battle_data },
                                                      { CMD_1C_SYSTEM_FILE, &TProtocol::recv_system_file },
                                                      { CMD_60_PSO_DATA, &TProtocol::recv_pso_data },
                                                      { CMD_62_PSO_DATA, &TProtocol::recv_pso_data },
                                                      { CMD_6C_PSO_DATA_LONG, &TProtocol::recv_pso_data_long },
                                                      { CMD_6D_PSO_DATA_LONG, &TProtocol::recv_pso_data_long },
                                                      { CMD_81_SIMPLE_MAIL, &TProtocol::recv_chat_message },
                                                      { CMD_41_USER_ANS, &TProtocol::recv_user_ans },
                                                      { CMD_88_ARROW_COLOR_LIST, &TProtocol::handle_cmd_88 },
                                                      { CMD_8A_LOBBY_NAME, &TProtocol::handle_cmd_8A },
                                                      { CMD_80_GENERATE_ID, &TProtocol::recv_generate_id },
                                                      { CMD_67_JOIN_LOBBY, &TProtocol::recv_start_lobby2 },
                                                      { CMD_83_ROOM_INFO, &TProtocol::recv_room_info },
                                                      { CMD_1D_PING, &TProtocol::recv_ping },
                                                      { CMD_65_BURST_GAME, &TProtocol::recv_burst_game },
                                                      { CMD_66_EXIT_GAME, &TProtocol::recv_exit_game },
                                                      { CMD_68_BURST_LOBBY, &TProtocol::recv_burst_lobby },
                                                      { CMD_69_EXIT_LOBBY, &TProtocol::recv_exit_lobby },
                                                      { CMD_90_REGIST_CHECK, &TProtocol::handle_cmd_90 },
                                                      { CMD_91_PORT_MAP_GREETING, &TProtocol::recv_pso_regist_connect },
                                                      { CMD_92_REGISTER, &TProtocol::handle_cmd_92 },
                                                      { CMD_95_REQUEST_CHARACTER_DATA, &TProtocol::handle_cmd_95 },
                                                      { CMD_A0_SHIP_LIST, &TProtocol::recv_dir_list },
                                                      { CMD_A1_BLOCK_LIST, &TProtocol::recv_dir_list },
                                                      { CMD_A2_QUEST_MENU_LIST, &TProtocol::recv_quest_menu_list },
                                                      { CMD_A3_QUEST_MENU_INFO, &TProtocol::recv_quest_menu_info },
                                                      { CMD_A4_QUEST_LIST, &TProtocol::recv_quest_list },
                                                      { CMD_A5_QUEST_INFO, &TProtocol::recv_quest_info },
                                                      { CMD_A6_VM_DOWNLOAD_HEAD, &TProtocol::recv_vm_download_head },
                                                      { CMD_A7_VM_DOWNLOAD, &TProtocol::recv_vm_download },
                                                      { CMD_97_CHECKSUM_REPLY, &TProtocol::handle_cmd_97 },
                                                      { CMD_B0_EMERGENCY_CALL, &TProtocol::recv_emergency_call },
                                                      { CMD_1F_TEXT_LIST, &TProtocol::recv_text_list },
                                                      { CMD_B1_SERVER_TIME, &TProtocol::handle_cmd_B1 },
                                                      { CMD_C0_CHOICE_SEARCH_OPTIONS, &TProtocol::handle_cmd_C0 },
                                                      { CMD_C4_CHOICE_SEARCH_RESULTS, &TProtocol::handle_cmd_C4 },
                                                      { CMD_02_LOBBY_SERVER_GREETING, &TProtocol::handle_cmd_02 },
                                                      { CMD_9A_REGIST_CHECK, &TProtocol::handle_cmd_9A },
                                                      { CMD_9B_PORT_MAP_GREETING, &TProtocol::handle_cmd_9B },
                                                      { CMD_9C_REGISTER, &TProtocol::handle_cmd_9C },
                                                      { CMD_C5_CHALLENGE_DATA, &TProtocol::handle_cmd_C5 },
                                                      { CMD_D1_ADVANCE_TRADE_STATE,
                                                        &TProtocol::recv_advance_trade_state },
                                                      { CMD_D4_TRADE_RESULT, &TProtocol::recv_trade_result },
                                                      { CMD_D3_EXECUTE_TRADE, &TProtocol::handle_cmd_D3 },
                                                      { CMD_D5_TEXT, &TProtocol::handle_cmd_D5 },
                                                      { CMD_D7_DOWNLOAD_HEAD, &TProtocol::handle_cmd_D7 },
                                                      { CMD_D8_INFO_BOARD, &TProtocol::handle_cmd_D8 },
                                                      { CMD_DA_LOBBY_EVENT, &TProtocol::handle_cmd_DA },
                                                      { CMD_9F_CLIENT_CONFIG, &TProtocol::handle_cmd_9F },
                                                      { CMD_AB_QUEST_STATS, &TProtocol::handle_cmd_AB },
                                                      { CMD_AC_QUEST_BARRIER, &TProtocol::handle_cmd_AC },
                                                      { 0, nullptr } };
    u8 command = pkt->pkt.header.command;
    TProtocol *prev = online_split_push_dispatch_protocol(this);
    for (int i = 0; handlers[i].command; ++i) {
        if (command == handlers[i].command) {
            (this->*handlers[i].handler)(*pkt);
            online_split_pop_dispatch_protocol(prev);
            return 0;
        }
    }
    online_split_pop_dispatch_protocol(prev);
    m_is_invalid_packet = true;
    return 1;
}
