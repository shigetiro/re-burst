// sonar-override: psov3 .text:0x802C5040 portability
// The character select's plates. The decompilation writes the new object through SelectionPlateInit, a structure at the
// console's offsets cast from this: its name at 0, where CodeWarrior keeps TObject's m_name, and its count at 0x224. On
// the host the vtable pointer is at 0 and a pointer is 8 bytes, so those stores land on the vtable pointer and on other
// members, and the first run_task calls through the name's characters. Here each store names its member, in the
// original's order. The plate's color is the layout's four bytes as the console's word, built by value, its top byte
// first: the game copied the bytes into an NJS_COLOR, whose members the port names in the host's order
// (include/pso/system/NinjaTypes.h), so the host's copy reversed them and the plates drew blue, not the layout's orange.
TAdPlyChrSelPlateGC::TAdPlyChrSelPlateGC(TObject *parent, const ChrSelPlateLayout *layout)
    : TObject(parent) {
    s32 i;
    m_name = TAdPlyChrSelPlateGC::name;
    settings = layout->settings;
    animation_frame = -1;
    plate_count = 0;
    for (i = 0; i < ARRAY_COUNT(plate_shown); ++i) {
        plate_shown[i] = 0;
        plate_progress[i] = 0.0f;
        plate_color[i].color = 0;
    }
    copy_vec2(&plate_size, const_cast<ChrSelPlateLayout *>(layout));
    active_color.color = ((u32)layout->color[0] << 24) | ((u32)layout->color[1] << 16) |
                         ((u32)layout->color[2] << 8) | layout->color[3];
}
