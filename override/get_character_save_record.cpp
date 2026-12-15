// sonar-override: psov3 .text:0x80202990 change
// Online split-screen: resolve CharacterSaveRecord by mapping server client_id -> local seat -> original char-select
// slot (0..3) so arbitrary server slots never read out of bounds or alias remote players.
#include "online_split.h"

CharacterSaveRecord *get_character_save_record(u32 client) {
    if (online_split_is_active()) {
        int seat = 0;
        if (client != NO_ENTITY_ID) {
            seat = online_split_client_to_seat((int)client);
            if (seat < 0) {
                seat = 0;
            }
        }
        const int orig = online_split_seat_to_orig_slot(seat);
        if (orig >= 0 && orig < 4) {
            return get_split_screen_character_save_record(orig);
        }
    }
    if (is_split_screen()) {
        if (client == NO_ENTITY_ID) {
            return get_split_screen_character_save_record(0);
        }
        return get_split_screen_character_save_record(client);
    }
    return active_character_save_record;
}
