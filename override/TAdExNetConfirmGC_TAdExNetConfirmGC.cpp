// sonar-override: psov3 .text:0x8032C618 change
// Online split-screen: under Online Game, open TAdSelectGameModeGC (1 Player vs Split-Screen 2-4P) instead of
// jumping directly to single-player character select.
#include "online_split.h"

TAdExNetConfirmGC::TAdExNetConfirmGC(TObject *parent) : TAdWarningBaseGC(parent) {
    m_name = TAdExNetConfirmGC_class_name;
    online_split_set_requested(0);
    if ((has_network_adapter(NETWORK_ADAPTER_MODE_MODEM) != 0) ||
        (has_network_adapter(NETWORK_ADAPTER_MODE_BROADBAND) != 0)) {
        if (load_network_info() != 0) {
            init_account_entries();
        } else {
            request_main_phase(MAIN_PHASE_MODEM_CHECK);
        }
        queue_destruction();
        TAdMultiChgGameModeGC::open_select_game_mode_scene();
        return;
    }
}
