// sonar-override: psov3 .text:0x80222DAC change
// Online split-screen (12-slot-safe): map server client_id -> local seat index (0..3) for shop/counter slot tracking.
#include "online_split.h"

u16 get_client_split_screen_slot(u16 client) {
    if (is_split_screen() == 1) {
        if (online_split_is_in_game()) {
            int seat = online_split_client_to_seat((int)client);
            if (seat < 0 || seat >= 4) {
                seat = 0;
            }
            return (u16)seat;
        }
        return client;
    }
    return 0;
}
