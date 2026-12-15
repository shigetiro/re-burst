// sonar-override: psov3 .text:0x801DAA70 change
// Online split-screen: read meet_user_settings from this TProtocol instance's isolated state so concurrent
// redirects never overwrite each other's meet-user extension.
#include "online_split.h"

void TProtocol::handle_cmd_02(packet &pkt) {
    TRecvPsoRegistConnect tmp = as(TRecvPsoRegistConnect &, pkt);
    tmp.bswap();
    if (!strcmp(lobby_server_greeting_text, tmp.copyright)) {
        m_recv_crypt.reset(tmp.server_key);
        m_send_crypt.reset(tmp.client_key);
        m_is_encrypted = true;
        TSendLogin tmp2;
        memset(&tmp2, 0, sizeof(tmp2));
        tmp2.header.command = CMD_9E_LOGIN_EXTENDED;
        tmp2.header.flags = m_udp_disabled;
        tmp2.tag = m_guildcard_tag;
        tmp2.hardware_id = m_hardware_id;
        tmp2.sub_version = m_sub_version;
        tmp2.language = m_language;
        strncpy(tmp2.serial_number_v1, m_serial_number_v1, sizeof(tmp2.serial_number_v1));
        strncpy(tmp2.access_key_v1, m_access_key_v1, sizeof(tmp2.access_key_v1));
        strncpy(tmp2.serial_number, m_serial_number2, sizeof(tmp2.serial_number));
        strncpy(tmp2.access_key, m_access_key2, sizeof(tmp2.access_key));
        strncpy(tmp2.serial_number2, m_serial_number, sizeof(tmp2.serial_number2));
        strncpy(tmp2.access_key2, m_access_key, sizeof(tmp2.access_key2));
        strncpy(tmp2.name, m_player_name, sizeof(tmp2.name));
        tmp2.client_config = m_client_config;
        if (m_has_meet_user_settings != 0) {
            tmp2.is_extended = 1;
            if (!online_split_proto_get_meet_user(this, &tmp2.extension)) {
                tmp2.extension = meet_user_settings;
            }
            tmp2.header.size = sizeof(tmp2);
            tmp2.bswap();
            send(&tmp2, sizeof(tmp2));
        } else {
            tmp2.header.size = offsetof(TSendLogin, extension);
            tmp2.bswap();
            send(&tmp2, offsetof(TSendLogin, extension));
        }
    } else {
        close();
    }
    m_has_meet_user_settings = 0;
}
