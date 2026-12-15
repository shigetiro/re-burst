// sonar-override: psov3 .text:0x80329BE4 change
// Online split-screen: pressing B on the Hunter's License agreement returns to Multi Confirm when an online
// split-screen party is queued.
#include "online_split.h"

void TAdLicAgreementGC::on_cancel() {
    if (online_split_is_active()) {
        TAdMultiChgGameModeGC::open_multi_confirm_scene();
        return;
    }
    TAdMultiChgGameModeGC::open_single_ply_chr_select_scene();
}
