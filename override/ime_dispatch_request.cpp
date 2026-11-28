// sonar-override: psov3 .text:0x803E6610 portability
// A request's arguments are the pointers its kind holds after the id. On the console the first lay 4 bytes on, just
// past the id (request + 1); on a host it lies past the padding its alignment adds, where every kind puts it.
// Everything else is the game's.
#include <stddef.h>

static_assert(offsetof(ImeTextRequest, text) == offsetof(ImeOpenRequest, a) &&
                  offsetof(ImeConvertRequest, reading) == offsetof(ImeOpenRequest, a) &&
                  offsetof(ImeRomajiRequest, romaji) == offsetof(ImeOpenRequest, a),
              "every request kind's arguments begin at one offset");

s32 ime_dispatch_request(ImeRequest *request) {
    s32 i = request->id;
    saddr *args = (saddr *)((u8 *)request + offsetof(ImeOpenRequest, a));
    if (i <= 0 || (u32)i > 0x3F) {
        return -1;
    }
    return keyboard_soft_dispatch_fn_table[i - 1](args);
}
