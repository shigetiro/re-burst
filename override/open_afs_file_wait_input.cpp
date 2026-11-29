// sonar-override: psov3 .text:0x801E3E24 portability
// Waits for an AFS archive's table of contents, as a field's music (slbgm_forest.afs, MusicControl.cpp:166) does on
// entering Forest 1. The loop only polls: the CRI file server that reads the table is registered in SVM group 2
// (AdxtInit.cpp:75-76), which the ADX manager's vblank thread runs after each retrace (AdxManager.cpp:139-151), and
// on the console that thread, at priority 12, preempted the polling game thread at every retrace. The host's
// retraces come only at fixed points, which a thread that never blocks never reaches (sonar/os.h, deterministic
// mode), so the loop spun with the retrace at 16875 (measured, 16c-opens5.log). Each pass sleeps to the next fixed
// point, as sonar/os.h asks of a loop that waits for another thread; everything else is the game's. Retired when
// sonarlib or a kit moves time for a game thread that polls without blocking, so no port need sleep in it.
#include <sonar/os.h>

s32 open_afs_file_wait_input(s32 id, const char *name, void *buf, s32 size) {
    s32 handle;
    handle = ADXF_LoadPartitionNw(id, name, 0, buf);
    if (handle >= 0) {
        for (;;) {
            if (ADXF_GetPtStat(id) == 3) {
                break;
            }
            run_disk_error_check();
            flush_input();
            update_global_sound_frame();
            read_pads();
            hardware_keyboard_state.disable_disconnected_ports();
            reset_state_byte();
            sl_os_thread_sleep(1);
        }
    }
    return handle;
}
