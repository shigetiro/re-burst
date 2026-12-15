// sonar-override: psov3 .text:0x8023ED34 change
// The server list's two scenes (seam/online_scenes.cpp; docs/architecture.md, Online play) as the states 30 and 31,
// after the console's 0 to 29: the list of servers to connect to, which open_enter_serial_access_scene's override opens
// where the console opened its serial number and access key's screen, and the address's keyboard that adds one. Each
// has the network screens' music, as the first switch's default gives every state it does not name. No table is
// indexed by the state, so the two need nothing else. No pso-decomp change retires it: it is the port's change of
// behavior, its online play on any server.
#include "online_scenes.h"
#include "preburst_seam.h"

void TAdMultiChgGameModeGC::create_mode_scene() {
    TObject *p;
    switch (current_game_mode_scene) {
    case GAME_MODE_SCENE_TITLE:
    case GAME_MODE_SCENE_TIME_SET:
    case GAME_MODE_SCENE_MULTI_SAVE:
    case GAME_MODE_SCENE_VI_CONFIG:
    case GAME_MODE_SCENE_LOGO:
    case GAME_MODE_SCENE_EX_NET_CONFIRM:
    case GAME_MODE_SCENE_TRIAL_MODEM_CHK:
    case GAME_MODE_SCENE_TRIAL_AGREEMENT:
    case GAME_MODE_SCENE_SYSTEM_FILE_CHECK:
        break;
    default:
        apply_bgm_col_ctrl("advr.adx");
        break;
    }
    switch (current_game_mode_scene) {
    case GAME_MODE_SCENE_TITLE:
        game_mode_scene_instance = new TTitle(tl_01);
        break;
    case GAME_MODE_SCENE_STORY_SELECT:
        game_mode_scene_instance = new TAdStorySelectGC(tl_01);
        break;
    case GAME_MODE_SCENE_SELECT_GAME_MODE:
        game_mode_scene_instance = new TAdSelectGameModeGC(tl_01);
        break;
    case GAME_MODE_SCENE_SINGLE_PLY_CHR_SELECT:
        game_mode_scene_instance = new TAdSinglePlyChrSelectGC(tl_01);
        break;
    case GAME_MODE_SCENE_MULTI_PLY_CHR_SELECT:
        preburst_coop_char_select_enter();
        game_mode_scene_instance = TAdMultiPlyChrSelectGC::get_or_create(tl_01, TAdMultiPlyChrSelectGC::MODE_SELECT);
        break;
    case GAME_MODE_SCENE_TIME_SET:
        game_mode_scene_instance = (TObject *)new TAdTimeSetGC(tl_01);
        break;
    case GAME_MODE_SCENE_MULTI_SAVE:
        game_mode_scene_instance = (TObject *)new TAdMultiSaveGC(tl_01);
        break;
    case GAME_MODE_SCENE_MULTI_CONFIRM:
        game_mode_scene_instance = new TAdMultiConfirmGC(tl_01);
        break;
    case GAME_MODE_SCENE_MULTI_CHG_GAME_MODE:
        game_mode_scene_instance = new TAdMultiChgGameModeGC(tl_01);
        break;
    case GAME_MODE_SCENE_MULTI_SEL_GAME_MODE:
        game_mode_scene_instance = new TAdMultiSelGameModeGC(tl_01, TAdMultiSelGameModeGC::MODE_FROM_CONFIRM);
        break;
    case GAME_MODE_SCENE_MULTI_SEL_GAME_MODE_CHANGE:
        game_mode_scene_instance = new TAdMultiSelGameModeGC(tl_01, TAdMultiSelGameModeGC::MODE_FROM_CHANGE_MENU);
        break;
    case GAME_MODE_SCENE_MULTI_PLY_CHR_SAVE:
        game_mode_scene_instance = TAdMultiPlyChrSelectGC::get_or_create(tl_01, TAdMultiPlyChrSelectGC::MODE_SAVE);
        break;
    case GAME_MODE_SCENE_ENTER_SERIAL_ACCESS:
        game_mode_scene_instance = new TAdEnterSerialAccessGC(tl_02);
        break;
    case GAME_MODE_SCENE_ENTER_PASSWORD:
        game_mode_scene_instance = new TAdEnterPasswordGC(tl_02);
        break;
    case GAME_MODE_SCENE_LIC_AGREEMENT:
        game_mode_scene_instance = new TAdLicAgreementGC(tl_01);
        break;
    case GAME_MODE_SCENE_VI_CONFIG:
        game_mode_scene_instance = new TAdVIConfigGC(tl_01);
        break;
    case GAME_MODE_SCENE_LOGO:
        p = new TLogo(tl_01);
        game_mode_scene_instance = p;
        break;
    case GAME_MODE_SCENE_SN_AK_PASS_CONFIRM:
        game_mode_scene_instance = new TAdSnAkPassConfirmGC(tl_01);
        break;
    case GAME_MODE_SCENE_EX_NET_CONFIRM:
        game_mode_scene_instance = new TAdExNetConfirmGC(tl_01);
        break;
    case GAME_MODE_SCENE_TRIAL_MODEM_CHK:
        game_mode_scene_instance = new TAdTrialModemChkGC(tl_01);
        break;
    case GAME_MODE_SCENE_TRIAL_AGREEMENT:
        game_mode_scene_instance = new TAdTrialAgreementGC(tl_01);
        break;
    case GAME_MODE_SCENE_MULTI_PLY_CHR_CHANGE:
        preburst_coop_char_select_enter();
        game_mode_scene_instance = TAdMultiPlyChrSelectGC::get_or_create(tl_01, TAdMultiPlyChrSelectGC::MODE_CHANGE);
        break;
    case GAME_MODE_SCENE_ENTER_PPP_PASS:
        game_mode_scene_instance = new TAdEnterPPPPassGC(tl_01);
        break;
    case GAME_MODE_SCENE_PSO_PASS_SAVE:
        game_mode_scene_instance = new TAdPsoPassSaveGC(tl_01);
        break;
    case GAME_MODE_SCENE_SYSTEM_FILE_CHECK:
        game_mode_scene_instance = new TAdSystemFileCheckGC(tl_01);
        break;
    case GAME_MODE_SCENE_EP3_EXIST:
        game_mode_scene_instance = new TAdEp3Exist(tl_01);
        break;
    case GAME_MODE_SCENE_LEVEL_SELECT:
        game_mode_scene_instance = new TLevelSelect();
        break;
    case GAME_MODE_SCENE_DIALING_SELECT:
        game_mode_scene_instance = new TAdDialingSelectGC();
        break;
    case GAME_MODE_SCENE_NONE:
        break;
    case preburst_server_list_state:
        game_mode_scene_instance = preburst_server_list_scene(tl_01);
        break;
    case preburst_server_add_state:
        game_mode_scene_instance = preburst_server_add_scene(tl_01);
        break;
    }
}
