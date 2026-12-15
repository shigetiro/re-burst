// sonar-override: psov3 .text:0x801864B4 change
// Online split-screen: create WarpPartyCheck on Pioneer 2's main warp pad even when the floor initially loads before
// companion seats finish joining, so initial Pioneer 2 and post-return Pioneer 2 behave identically.
#include "online_split.h"

TObjCityMainWarp::TObjCityMainWarp(TObject *parent, ObjectSetData *set_data) : TObjAreaWarp(parent, set_data) {
    s32 i;
    s32 j;
    m_name = class_name;
    warp_range = 25.0f;
    frame = 0.0f;
    for (i = 0; i < ARRAY_COUNT(episode1_menu_destinations); i++) {
        episode1_menu_destinations[i] = 0;
    }
    for (j = 0; j < ARRAY_COUNT(episode2_menu_destinations); j++) {
        episode2_menu_destinations[j] = 0;
    }
    if (is_split_screen() == 1 || online_split_is_active()) {
        party_check = new WarpPartyCheck(&position, 25.0f);
    } else {
        party_check = NULL;
    }
    select_type = set_params[1];
    if (select_type < 0) {
        select_type = CITY_MAIN_WARP_SELECT_NORMAL;
    }
    if (select_type > CITY_MAIN_WARP_SELECT_CTRL_CENTER) {
        select_type = CITY_MAIN_WARP_SELECT_CTRL_CENTER;
    }
}
