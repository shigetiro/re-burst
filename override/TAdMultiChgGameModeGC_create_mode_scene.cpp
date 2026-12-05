// sonar-override: psov3 .text:0x8023ED34 change
// The server list's two scenes (seam/online_scenes.cpp; docs/architecture.md, Online play) as the states 30 and 31,
// after the console's 0 to 29: the list of servers to connect to, which open_enter_serial_access_scene's override opens
// where the console opened its serial number and access key's screen, and the address's keyboard that adds one. Each
// has the network screens' music, as the first switch's default gives every state it does not name. No table is
// indexed by the state, so the two need nothing else. No pso-decomp change retires it: it is the port's change of
// behavior, its online play on any server.
#include "online_scenes.h"

void TAdMultiChgGameModeGC::create_mode_scene() {
    TObject *p;
    switch (multi_chg_game_mode_state) {
    case 0:
    case 8:
    case 9:
    case 18:
    case 19:
    case 21:
    case 22:
    case 23:
    case 27:
        break;
    default:
        TAdMultiChgGameModeGC::apply_bgm_col_ctrl("advr.adx");
        break;
    }
    switch (multi_chg_game_mode_state) {
    case 0:
        game_mode_scene_instance = new TTitleScene(tl_01);
        break;
    case 4:
        game_mode_scene_instance = new TAdStorySelectGC(tl_01);
        break;
    case 5:
        game_mode_scene_instance = new TAdSelectGameModeGC(tl_01);
        break;
    case 6:
        game_mode_scene_instance = new TAdSinglePlyChrSelectGC(tl_01);
        break;
    case 7:
        game_mode_scene_instance = TAdMultiPlyChrSelectGC::get_or_create(tl_01, 0);
        break;
    case 8:
        game_mode_scene_instance = (TObject *)new TAdTimeSetGC(tl_01);
        break;
    case 9:
        game_mode_scene_instance = (TObject *)new TAdMultiSaveGC(tl_01);
        break;
    case 10:
        game_mode_scene_instance = new TAdMultiConfirmGC(tl_01);
        break;
    case 11:
        game_mode_scene_instance = new TAdMultiChgGameModeGC(tl_01);
        break;
    case 12:
        game_mode_scene_instance = new TAdMultiSelGameModeGC(tl_01, 0);
        break;
    case 13:
        game_mode_scene_instance = new TAdMultiSelGameModeGC(tl_01, 1);
        break;
    case 14:
        game_mode_scene_instance = TAdMultiPlyChrSelectGC::get_or_create(tl_01, 1);
        break;
    case 15:
        game_mode_scene_instance = new TAdEnterSerialAccessGC(tl_02);
        break;
    case 16:
        game_mode_scene_instance = new TAdEnterPasswordGC(tl_02);
        break;
    case 17:
        game_mode_scene_instance = new TAdLicAgreementGC(tl_01);
        break;
    case 18:
        game_mode_scene_instance = new TAdVIConfigGC(tl_01);
        break;
    case 19:
        p = new TLogo(tl_01);
        game_mode_scene_instance = p;
        break;
    case 20:
        game_mode_scene_instance = new TAdSnAkPassConfirmGC(tl_01);
        break;
    case 21:
        game_mode_scene_instance = new TAdExNetConfirmGC(tl_01);
        break;
    case 22:
        game_mode_scene_instance = new TAdTrialModemChkGC(tl_01);
        break;
    case 23:
        game_mode_scene_instance = new TAdTrialAgreementGC(tl_01);
        break;
    case 24:
        game_mode_scene_instance = TAdMultiPlyChrSelectGC::get_or_create(tl_01, 2);
        break;
    case 25:
        game_mode_scene_instance = new TAdEnterPPPPassGC(tl_01);
        break;
    case 26:
        game_mode_scene_instance = new TAdPsoPassSaveGC(tl_01);
        break;
    case 27:
        game_mode_scene_instance = new TAdSystemFileCheckGC(tl_01);
        break;
    case 28:
        game_mode_scene_instance = new TAdEp3Exist(tl_01);
        break;
    case 1:
        game_mode_scene_instance = new TLevelSelect();
        break;
    case 3:
        game_mode_scene_instance = new TAdDialingSelectGC();
        break;
    case 29:
        break;
    case preburst_server_list_state:
        game_mode_scene_instance = preburst_server_list_scene(tl_01);
        break;
    case preburst_server_add_state:
        game_mode_scene_instance = preburst_server_add_scene(tl_01);
        break;
    }
}
