// The rest of the game, for preburst_net (net_calls.cpp): what the network's units call outside themselves, declared by
// the decompilation's headers. Frames, drawing and the pad do nothing; the adapter is there and the set-up is DHCP's;
// the pieces that are the network's own but sit in other units (TTcpSocket's constructor in packet_classes.cpp,
// bswap_32 in ScreenSpriteDraw.cpp with the port's override, TObject's flag helpers) have those units' bodies, and the
// models' seam, which the heap's free calls, the screen's kind, which the particles' draw marks, its windows' layer,
// which the windows' walk marks, and the objects' seam, which TObject's walks and destructor call, do nothing; the draw
// distance's seam, which the heap and the walks call, draws as the game draws.
#define TOBJECT_OUT_OF_LINE_HELPERS
#include "types.h"
#include "ntinf/NetworkInfoEntry.h"
#include "ntinf/NetworkInfoLoader.h"
#include "pso/network/NetworkSettings.h"
#include "pso/network/NetworkWaitIcon.h"
#include "pso/network/TTcpSocket.h"
#include "pso/player/LocalClientId.h"
#include "pso/render/CameraCapture.h"
#include "ginja/ChunkMaterialState.h"
#include "ginja/ChunkModelDraw.h"
#include "ginja/gjSystem.h"
#include "pso/render/model_render_state.h"
#include "pso/render/render_util.h"
#include "pso/system/ControllerInput.h"
#include "pso/system/ControllerInputState.h"
#include "pso/system/debug_print.h"
#include "pso/system/main_loop.h"
#include "pso/system/scene/OnlineLobbyScene.h"
#include "pso/system/task/TObject.h"
#include "pso/ui/LoadingInfoIcon.h"
#include "pso/ui/frontend/TAdEnterPPPPassGC.h"

#include <sonar/endian.h>
#include <sonar/os.h>
#include <cstring>

// The game's state these units read.
s32 actor_frame_tick;
ControllerInputState controller_input_state;
u32 model_render_flags;
void* network_info_work;
u16 network_config_open;
int network_lease_time;
char ppp_password_buffer[0x20];

// A frame: the test's pause between the game's polls.
void render_tick(void) { sl_os_thread_sleep(sl_os_ns_to_ticks(1'000'000)); }
void begin_gx_frame(void) {}
void begin_shadow_map_pass() {}
void end_shadow_map_pass() {}
void clear_chunk_render_flags() {}
void set_chunk_render_flags(u32) {}
void set_model_render_flags(u32 flags) { model_render_flags = flags; }
void set_draw_list_mask(u32) {}
void restore_draw_list_mask() {}
void save_depth_buffer_settings() {}
void restore_depth_buffer_settings() {}
void set_depth_buffer_settings_1() {}
void set_depth_buffer_settings_2() {}
void set_depth_buffer_settings_3() {}
void render_info_icon_overlay(void) {}
void update_network_wait_icon(void) {}
void debug_print(const char*) {}

// No pad, no keyboard, no reset; the lobby's handler has nothing to send.
void update_controller_input() {}
s32 test_pressed_buttons_packed(ControllerInputContext*, s32) { return 0; }
s32 keyboard_read_key_checked(u8) { return 0; }
s32 poll_reset_request(void) { return 0; }
void send_and_handle() {}

// The network settings: a broadband adapter, set up by DHCP.
s32 has_network_adapter(s32) { return 1; }
s32 has_broadband_adapter(void) { return 1; }
s32 is_dhcp_selected(void) { return 1; }
s32 is_pppoe_selected() { return 0; }
s32 is_tone_dialing() { return 1; }
int is_network_info_loaded(void) { return 1; }
s32 load_network_info(void) { return 0; }
s32 init_struct(LanConfigRecord*) { return 0; }
s32 init_work(s32, AccountConfigRecord*) { return 0; }
BOOL read_dial_prefix(char* dst) {
    dst[0] = 0;
    return FALSE;
}
s32 get_network_config_buffer_size(s32) { return 0; }
s32 get_network_config_modem_command(char* dst, s32) {
    dst[0] = 0;
    return 0;
}

// packet_classes.cpp's.
TTcpSocket::TTcpSocket(TObject* parent) : TSocket(parent) { m_name = TTcpSocket_name; }

// The models' seam (seam/models.cpp), which the system heap's free tells of each block it frees
// (override/free_to_sys_heap.cpp): the network loads no models, so nothing is bound to unbind.
extern "C" void preburst_models_free(const void*, uint32_t) {}

// The draw distance's seam (seam/distance.cpp), which the heap's alloc and free tell of each block and the task tree's
// walks draw through: the network draws nothing, so its blocks need no keeping and a draw is the game's.
extern "C" void preburst_distance_block(const void*, uintptr_t) {}
extern "C" void preburst_distance_render(void* object, int game, int, void (*fn)(void*)) {
    if (game)
        fn(object);
}
extern "C" void preburst_distance_drawn(const void*, const void* member, void* out, uintptr_t size) {
    memcpy(out, member, size);
}

// The screen's seam (seam/screen.c), whose kind and unordered mark TMainTask::render_particle_effects sets around the
// particles' draw (override/TMainTask_render_particle_effects.cpp), and whose windows' layer TMainTask::render_ui marks
// around the windows' walk (override/TMainTask_render_ui.cpp): the network draws nothing, so nothing is held.
extern "C" int32_t preburst_draw_kind(int32_t) { return 0; }
extern "C" void preburst_draw_unordered(int32_t) {}
extern "C" void preburst_windows_layer(int32_t) {}
extern "C" void preburst_chat_render(void) {}

// The objects' seam (seam/objects.cpp), which TObject's walks and destructor tell of each object's draws and end
// (override/TObject_render_nodes.cpp, override/TObject__TObject.cpp): the network draws nothing, so no id is made.
extern "C" void preburst_object_begin(const void*) {}
extern "C" void preburst_object_begin_part(const void*, uint64_t) {}
extern "C" void preburst_object_end(void) {}
extern "C" void preburst_object_gone(const void*) {}
extern "C" int32_t preburst_view_subpass(int32_t) { return 0; }

// ScreenSpriteDraw.cpp's, with the port's override (override/bswap_32.cpp).
void bswap_32(u32* val) { *val = sl_load_le32(val); }

// TObject's flag helpers, out of line as the game's units define them.
void TObject::allow_rendering() { m_flags &= ~DISALLOW_RENDER; }
void TObject::disallow_rendering() { m_flags |= DISALLOW_RENDER; }
void TObject::disallow_rendering_shadows() { m_flags |= DISALLOW_RENDER_SHADOWS; }
void TObject::pause_update() { m_flags |= PAUSE_UPDATE; }
void TObject::resume_update() { m_flags &= ~PAUSE_UPDATE; }
void TObject::toggle_pause() { m_flags ^= PAUSE_UPDATE; }
void TObject::queue_destruction() { m_flags |= QUEUE_DESTRUCTION; }
