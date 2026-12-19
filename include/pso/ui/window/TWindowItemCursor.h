// sonar-shadow: portability
// pso-decomp's pso/ui/window/TWindowItemCursor.h, aligning WindowLayoutRectRecord to alignof(void *) to match
// include/pso/ui/window/WindowLayoutRecord.h so layout tables have no inter-record padding on 64-bit hosts.
#ifndef PSO_UI_WINDOW_TWINDOWITEMCURSOR_H
#define PSO_UI_WINDOW_TWINDOWITEMCURSOR_H

#include "types.h"
#include "pso/ui/window/TWindowItem.h"

struct __attribute__((aligned(__alignof__(void *)))) WindowLayoutRectRecord {
    s32 type;
    f32 x;
    f32 y;
    f32 width;
    f32 height;
};

// A window part with a position and size (LAYOUT_RECORD_RECT in init_window_layout_entries).
class TWindowItemCursor : public TWindowItem {
public:
    f32 x;
    f32 y;
    f32 width;
    f32 height;

    TWindowItemCursor(s32 client);
    TWindowItemCursor(WindowLayoutRectRecord *rec, s32 client);
    virtual ~TWindowItemCursor();
    virtual void update();
    virtual void render(WindowDrawContext *context);
};

LAYOUT_ASSERT(TWindowItemCursor_size, sizeof(TWindowItemCursor) == 0x18);

#endif
