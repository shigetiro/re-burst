// sonar-override: psov3 .text:0x80135598 change
// Online split-screen: guard get_player_by_client_id(local_client_id) cleanly when sending 6x70 under ActiveSeatScope.
void TLobby::send_6x70_player_data(int client_id) {
    PlayerSyncRecord record;
    PlayerSyncPacket *packet;
    TObjPlayer *plr = get_player_by_client_id(local_client_id);
    if (plr == NULL) {
        return;
    }
    packet = (PlayerSyncPacket *)::operator new[](sizeof(PlayerSyncPacket));
    if (packet != NULL) {
        plr->fill_player_record(&packet->record);
        packet->header.subcommand = SUBCMD_6x70_SYNC_PLAYER_DISP_AND_INVENTORY;
        packet->header.size = 0;
        packet->header.client_id = local_client_id;
        packet->total_size = sizeof(PlayerSyncPacket);
        bswap_and_send_extended_subcommand(packet, client_id);
        ::operator delete[](packet);
    }
}
