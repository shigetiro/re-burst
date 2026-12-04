// sonar-override: psov3 .text:0x803F1604 portability
// A keyboard's SI response is two words whose bytes the key codes are read from, the console's most significant byte
// of each first: the console copies the words' memory into state->in. On a little-endian host that copy would give
// each word's bytes the other way round, so the words are stored big-endian instead and state->in holds the console's
// bytes. No device answers SI on kits/dolphin_sdk today, so this is not reached until a keyboard is. Retired when
// the decomp stores the response by value (sl_store_be32, pso-decomp-puns-e8000a1d.md). Everything else is the
// game's.
#include <sonar/endian.h>

s32 poll_keyboard_port(s32 chan, u8 *out) {
    u32 resp[2];
    u8 unused[4];
    u32 bit;
    s32 enabled;
    KeyboardChannelState *state;
    s32 err;
    s32 ret;
    enabled = OSDisableInterrupts();
    state = &keyboard_pad_state_table[chan];
    bit = 0x80000000U >> chan;
    if (state->type != 1 && state->type != 2) {
        state->err = -1;
    } else if (SIIsChanBusy(chan)) {
        state->err = -2;
    } else if (!(key_board_control_polling_channel_mask & bit)) {
        state->err = -1;
    } else if (SIGetStatus(chan) & 8) {
        SIGetResponse(chan, resp);
        SIDisablePolling(bit);
        key_board_control_polling_channel_mask &= ~bit;
        state->type = 0;
        state->err = -1;
    } else if (!SIGetResponse(chan, resp) || (resp[0] & 0x80000000)) {
        state->err = -3;
    } else {
        if (resp[0] & 0x20000000) {
            err = -128;
        } else if (resp[0] & 0x10000000) {
            err = -3;
        } else {
            if (!verify_keyboard_checksum(resp)) {
                err = -3;
            } else {
                err = 0;
            }
        }
        state->err = err;
        switch (state->err) {
        case -128:
            SIDisablePolling(bit);
            key_board_control_polling_channel_mask &= ~bit;
            state->type = 0;
            break;
        case 0:
            sl_store_be32(state->in, resp[0]);
            sl_store_be32(state->in + 4, resp[1]);
            break;
        }
    }
    update_key_events(chan);
    if (out != NULL) {
        memmove(out, state->cur, sizeof(state->cur));
    }
    ret = state->err;
    OSRestoreInterrupts(enabled);
    return ret;
}
