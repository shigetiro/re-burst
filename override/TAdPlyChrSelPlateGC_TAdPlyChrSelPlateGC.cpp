// sonar-override: psov3 .text:0x802C5040 portability
// The character select's plates. The decompilation writes the new object through SelectionPlateInit, a structure at the
// console's offsets cast from this: its name at 0, where CodeWarrior keeps TObject's m_name, and its count at 0x224. On
// the host the vtable pointer is at 0 and a pointer is 8 bytes, so those stores land on the vtable pointer and on other
// members, and the first run_task calls through the name's characters. Here each store names its member, in the
// original's order.
TAdPlyChrSelPlateGC::TAdPlyChrSelPlateGC(TObject *parent, const ChrSelPlateLayout *layout)
    : TObject(parent) {
    s32 i;
    m_name = TAdPlyChrSelPlateGC::name;
    settings = layout->settings;
    animation_frame = -1;
    plate_count = 0;
    for (i = 0; i < 32; ++i) {
        plate_shown[i] = 0;
        plate_progress[i] = 0.0f;
        plate_color[i].color = 0;
    }
    copy_vec2(&plate_size, const_cast<ChrSelPlateLayout *>(layout));
    copy4(&active_color, layout->color);
}
