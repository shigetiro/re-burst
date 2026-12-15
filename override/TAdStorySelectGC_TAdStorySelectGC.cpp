// sonar-override: psov3 .text:0x802C3400 change
// Online split-screen: after creating a new character in Online Multi Mode (get_data() == 0 and get_mode_data() == 1
// with a multi-select slot chosen), return to TAdMultiPlyChrSelectGC for the remaining local players instead of
// jumping directly to the Hunter's License agreement.
TAdStorySelectGC::TAdStorySelectGC(TObject *parent) : TObject(parent) {
    m_name = class_name;
    story_select_cursor = EPISODE_1;
    cursor = 0;
    guide = 0;
    if ((TAdSelectGameModeGC::get_mode_data() == 1) && is_multi_chr_select_slot_chosen()) {
        select_episode(EPISODE_1);
        queue_destruction();
        TAdMultiChgGameModeGC::open_multi_ply_chr_select_scene();
        return;
    }
    if (TAdSinglePlyChrSelectGC::get_data() == 0) {
        TAdMultiChgGameModeGC::open_lic_agreement_scene();
        queue_destruction();
        return;
    }
    if (TAdSelectGameModeGC::get_mode_data() == 1) {
        select_episode(EPISODE_1);
        queue_destruction();
        TAdMultiChgGameModeGC::open_level_select_scene();
        return;
    }
    new TAdBackGC(this);
    new TAdBackTxtGC(this);
    new TAdRayGC(this);
    new TAdTitleGC(this, 1);
    new TAdTitleTexGC(this);
    {
        TAdSelectTxtLayout c[2] = { { -1, 208.0f, 197.0f }, { -1, 178.0f, 249.0f } };
        new TAdSelectTxtGC(this, &c[0], 4);
        new TAdSelectTxtGC(this, &c[1], 5);
        {
            NJS_POINT2 a = { 302.0f, 28.0f };
            NJS_POINT2 b[2] = { { 185.0f, 198.0f }, { 155.0f, 250.0f } };
            cursor = new TAdSelectCurGC(this, b, &a);
            cursor->append_entry(&b[0]);
            cursor->append_entry(&b[1]);
        }
    }
    guide = new TAdGuideTxtGC(this);
    guide->set_line(0, get_localized_text_entry(TEXT_GROUP_STORY_SELECT, TEXT_STORY_SELECT_TITLE));
    guide->set_line(1, get_localized_text_entry(TEXT_GROUP_STORY_SELECT, TEXT_STORY_SELECT_FIRST_GUIDE));
    create_draw_line_ctrl(this, 10, 0.0f);
}
