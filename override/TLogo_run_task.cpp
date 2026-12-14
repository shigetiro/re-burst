// sonar-override: psov3 .text:0x8013F294 change
// The boot's logo sequence, each logo ended by a press (seam/logos.cpp, preburst_logo_skip; port.skip_logos, on by
// default). TLogo shows every logo of the boot, SEGA's, Sonic Team's and the middleware's (Sofdec, ADX and Dolby) in
// states 4 to 6, and runs each frame before the screen it shows, its child, and before the fades' layer, tl_fade. Each
// screen's constructor starts its fade-in (TScreenFadeIn), whose end starts its hold, 61 frames counted in the screen's
// own run_task, whose end starts its fade-out (TScreenFadeOut), whose end moves TLogo on; the console reads no button.
// Here, a press of Start or A ends the showing screen at once. While it holds, its count is put at its end, 60: the
// screen's own run_task then starts its fade-out with its own callback that frame, as its count running out does. While
// it fades in, its fade-in is put away and the fade-out the screen's run_task would start, with the same callback,
// starts from the level the fade-in had reached (end_fade_in). Either way the fade-out is the console's, 8 levels a
// frame, and TLogo moves to the next screen, and after the last to the license agreement, by its own steps. With the
// setting off, preburst_logo_skip is 0 and each screen shows as on the console. No pso-decomp change retires it: it is
// the port's change of behavior, kept while the setting is.
#include "preburst_seam.h"
#include "pso/system/TFadeIn.h"
#include "pso/system/TFadeOut.h"

// The fade-in of the screen TLogo made last (keep_fade_in), or NULL once it is put away.
static TFadeIn *logo_fade_in;

// Keeps the fade-in a logo screen's constructor has just started: its last act, new TFadeIn(tl_00, ...), puts
// it last among tl_fade's children, as TObject's constructor appends a child.
static void keep_fade_in() {
    TObject *first = tl_fade->m_down;
    logo_fade_in = first != NULL ? static_cast<TFadeIn *>(first->m_prev) : NULL;
}

// Ends the showing screen's fade-in now, for a screen still fading in: the fade-in, not yet ended (a fade-in's end
// puts it away), is put away without its callback, and the screen's fade-out, with the callback its run_task gives it,
// starts from the fade-in's level. 0, and nothing changed, when the kept fade-in is not tl_fade's any more.
static int end_fade_in(void (*fade_out_done)(TObject *)) {
    TFadeIn *fade_in = logo_fade_in;
    TObject *child = tl_fade->m_down;
    while (child != NULL && child != fade_in)
        child = child->m_next;
    if (child == NULL || (fade_in->m_flags & QUEUE_DESTRUCTION) != 0)
        return 0;
    logo_fade_in = NULL;
    fade_in->callback = NULL;
    fade_in->disallow_rendering();
    fade_in->queue_destruction();
    TFadeOut *fade_out = new TFadeOut(tl_00, fade_out_done);
    fade_out->alpha = fade_in->alpha;
    return 1;
}

void TLogo::run_task() {
    switch (state) {
    case LOGO_SEQUENCE_CHECK_VIDEO_MODE:
        if (check_progressive_ready() != 0) {
            if (is_logo_clear_flag_set()) {
                vi_config = new TAdVIConfigGC(this);
                state = LOGO_SEQUENCE_VI_CONFIG;
                return;
            }
            sega_logo = new TAdSEGAlogo(this);
            keep_fade_in();
            state = LOGO_SEQUENCE_SEGA_LOGO;
            return;
        }
        sega_logo = new TAdSEGAlogo(this);
        keep_fade_in();
        state = LOGO_SEQUENCE_SEGA_LOGO;
        return;
    case LOGO_SEQUENCE_VI_CONFIG:
        if ((vi_config != NULL) && vi_config->is_answered()) {
            sega_logo = new TAdSEGAlogo(this);
            keep_fade_in();
            state = LOGO_SEQUENCE_SEGA_LOGO;
            return;
        }
        break;
    case LOGO_SEQUENCE_CHECK_MODEM_UNUSED:
        if (has_network_adapter(NETWORK_ADAPTER_MODE_MODEM) == 0) {
            modem_check = new TAdTrialModemChkGC(this);
            state = LOGO_SEQUENCE_TRIAL_MODEM_CHECK;
            return;
        }
        sega_logo = new TAdSEGAlogo(this);
        state = LOGO_SEQUENCE_SEGA_LOGO;
        return;
    case LOGO_SEQUENCE_SEGA_LOGO:
        if (is_sega_logo_done(sega_logo)) {
            sega_logo->queue_destruction();
            sega_logo = NULL;
            sonic_logo = new TAdSoniclogo(this);
            keep_fade_in();
            state = LOGO_SEQUENCE_SONIC_LOGO;
            return;
        }
        if (preburst_logo_skip(TAdSEGAlogo::state)) {
            if (TAdSEGAlogo::state == 0 && end_fade_in(TAdSEGAlogo::destroy_and_mark_done))
                TAdSEGAlogo::state = 2;
            else
                sega_logo->m_wait_frames = 60;
        }
        break;
    case LOGO_SEQUENCE_SONIC_LOGO:
        if (is_logo_exit_requested(sonic_logo)) {
            sonic_logo->queue_destruction();
            sonic_logo = NULL;
            adx_logo = new TAdADXlogo(this);
            keep_fade_in();
            state = LOGO_SEQUENCE_ADX_LOGO;
            return;
        }
        if (preburst_logo_skip(TAdSoniclogo::state)) {
            if (TAdSoniclogo::state == 0 && end_fade_in(TLogo::request_exit))
                TAdSoniclogo::state = 2;
            else
                sonic_logo->m_wait_frames = 0x3c;
        }
        break;
    case LOGO_SEQUENCE_ADX_LOGO:
        if (is_adx_logo_done(adx_logo)) {
            adx_logo->queue_destruction();
            adx_logo = NULL;
            state = LOGO_SEQUENCE_EXIT;
            return;
        }
        if (preburst_logo_skip((s32)TAdADXlogo::state)) {
            if (TAdADXlogo::state == 0 && end_fade_in(TAdADXlogo::fade_out_done))
                TAdADXlogo::state = 2;
            else
                adx_logo->m_frames = 60;
        }
        break;
    case LOGO_SEQUENCE_EXIT:
        request_main_phase(MAIN_PHASE_TRIAL_AGREEMENT);
        break;
    }
}
