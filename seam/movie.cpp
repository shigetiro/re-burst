// SPDX-License-Identifier: GPL-3.0-or-later
// Native CRI Sofdec (SFD) movie playback from the imported package (game:files/*.sfd), on sonarlib's formats/sfd and
// core render pipeline. Replaces the PowerPC movie.rel hooks without reading loose host files or running XFB YUV
// software packing.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include "pso/system/RelModule.h"
#include "pso/system/movie/TMovie.h"

#include <sonar/alloc.h>
#include <sonar/fmt/sfd/sfd.h>
#include <sonar/log.h>
#include <sonar/math.h>
#include <sonar/render.h>
#include <sonar/render/frame.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct HostScope {
    HostScope() { sl_mem_host_scope_begin(); }
    ~HostScope() { sl_mem_host_scope_end(); }
    HostScope(const HostScope&) = delete;
    HostScope& operator=(const HostScope&) = delete;
};

struct NativeSofdecPly {
    MwsfdPly base;
    sl_sfd_player* decoder = nullptr;
    int32_t status = 1; // 1 = ready/buffering, 2 = playing, 3 = MWSFD_STAT_PLAYEND
    uint32_t frame_id = 0;
    uint32_t tick_toggle = 0;
    uint32_t out_width = 640;
    uint32_t out_height = 480;
    bool is_ending = false;
#if defined(__DREAMCAST__)
    std::vector<uint16_t> rgb565;
#else
    std::vector<uint8_t> rgba;
#endif
};

NativeSofdecPly* active_ply = nullptr;
sl_texture active_tex = {0};
uint32_t active_tex_w = 0;
uint32_t active_tex_h = 0;
sl_texture_format active_tex_fmt = SL_TEXTURE_RGBA8;
sl_material movie_material = {0};
sl_mesh movie_quad = {0};
bool ending_active = false;
bool movie_auto_end = false;
u32 dummy_plane[8] = {};

std::string vfs_movie_path(const char* filename) {
    if (!filename || !*filename)
        return {};
    if (std::strncmp(filename, "game:", 5) == 0)
        return filename;
    while (*filename == '/' || *filename == '\\')
        ++filename;
    return std::string("game:files/") + filename;
}

void release_movie_texture() {
    if (active_tex.id != 0) {
        sl_texture_release(active_tex);
        active_tex = {0};
    }
    active_tex_w = 0;
    active_tex_h = 0;
}

void ensure_movie_resources() {
    if (movie_material.id == 0) {
        sl_material_desc md = {SL_SIZE(sl_material_desc)};
        md.blend = SL_BLEND_OPAQUE;
        md.cull = SL_CULL_NONE;
        md.flags = SL_MATERIAL_NO_DEPTH_TEST | SL_MATERIAL_NO_DEPTH_WRITE;
        md.debug_name = "movie_frame";
        movie_material = sl_material_create(&md);
    }
    if (movie_quad.id == 0) {
        struct Vertex {
            float pos[3];
            float uv[2];
        };
        static const Vertex verts[4] = {
            {{-1.0f, 1.0f, 0.5f}, {0.0f, 0.0f}},
            {{1.0f, 1.0f, 0.5f}, {1.0f, 0.0f}},
            {{1.0f, -1.0f, 0.5f}, {1.0f, 1.0f}},
            {{-1.0f, -1.0f, 0.5f}, {0.0f, 1.0f}},
        };
        static const uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
        static const sl_vertex_attribute attrs[2] = {
            {SL_VERTEX_POSITION, SL_VERTEX_FLOAT3, 0},
            {SL_VERTEX_TEXCOORD, SL_VERTEX_FLOAT2, 12},
        };
        sl_mesh_desc desc = {SL_SIZE(sl_mesh_desc)};
        desc.vertices = verts;
        desc.vertex_count = 4;
        desc.vertex_stride = sizeof(Vertex);
        desc.attributes = attrs;
        desc.attribute_count = 2;
        desc.indices = indices;
        desc.index_count = 6;
        desc.index_format = SL_INDEX_U16;
        desc.primitive = SL_PRIMITIVE_TRIANGLES;
        desc.debug_name = "movie_quad";
        movie_quad = sl_mesh_create(&desc);
    }
}

void upload_frame_texture(const void* pixels, uint32_t width, uint32_t height, sl_texture_format fmt) {
    if (!pixels || width == 0 || height == 0)
        return;
    if (active_tex.id != 0 && active_tex_w == width && active_tex_h == height && active_tex_fmt == fmt) {
        (void)sl_texture_update(active_tex, pixels);
        return;
    }
    release_movie_texture();
    sl_texture_desc td = {SL_SIZE(sl_texture_desc)};
    td.width = width;
    td.height = height;
    td.format = fmt;
    td.mip_count = 1;
    td.flags = SL_TEXTURE_DYNAMIC;
    td.data = nullptr;
    td.debug_name = "sfd_frame";
    active_tex = sl_texture_create(&td);
    if (active_tex.id != 0) {
        active_tex_w = width;
        active_tex_h = height;
        active_tex_fmt = fmt;
        (void)sl_texture_update(active_tex, pixels);
    }
}

void release_decoder_state(NativeSofdecPly* p) {
    if (p->decoder) {
        sl_sfd_close(p->decoder);
        p->decoder = nullptr;
    }
#if defined(__DREAMCAST__)
    std::vector<uint16_t>{}.swap(p->rgb565);
#else
    std::vector<uint8_t>{}.swap(p->rgba);
#endif
}

void sfd_destroy(MwsfdPly* ply) {
    if (!ply)
        return;
    const HostScope scope;
    auto* p = reinterpret_cast<NativeSofdecPly*>(ply);
    if (p == active_ply) {
        active_ply = nullptr;
        ending_active = false;
        release_movie_texture();
    }
    release_decoder_state(p);
    delete p;
}

void sfd_start_fname(MwsfdPly* ply, const char* filename) {
    if (!ply || !filename)
        return;
    const HostScope scope;
    auto* p = reinterpret_cast<NativeSofdecPly*>(ply);
    release_decoder_state(p);
    const std::string path = vfs_movie_path(filename);
    p->decoder = sl_sfd_open(path.c_str());
    p->frame_id = 0;
    p->tick_toggle = 0;
    if (!p->decoder) {
        SL_WARN("movie", "could not open '%s' from imported package", path.c_str());
        p->status = MWSFD_STAT_PLAYEND;
    } else {
        uint32_t w = 0, h = 0;
        float fps = 0.0f;
        sl_sfd_info(p->decoder, &w, &h, &fps);
        SL_INFO("movie", "playing '%s' (%ux%u @ %.2f fps) from package", path.c_str(), static_cast<unsigned>(w),
                static_cast<unsigned>(h), fps);
        if (movie_auto_end) {
            // In headless runs, decode one verification frame directly from preburst.pkg so package streaming is
            // exercised without shifting recorded headless input-script tick alignment.
#if defined(__DREAMCAST__)
            const uint32_t vw = 256u, vh = 256u;
            p->rgb565.resize(static_cast<size_t>(vw) * vh);
            uint32_t got_w = 0, got_h = 0;
            int32_t ended = 0;
            (void)sl_sfd_next_frame_rgb565(p->decoder, p->rgb565.data(), vw, vh, &got_w, &got_h, &ended);
#else
            const uint32_t vw = p->out_width ? p->out_width : 640u;
            const uint32_t vh = p->out_height ? p->out_height : 480u;
            p->rgba.resize(static_cast<size_t>(vw) * vh * 4u);
            uint32_t got_w = 0, got_h = 0;
            int32_t ended = 0;
            (void)sl_sfd_next_frame(p->decoder, p->rgba.data(), vw, vh, &got_w, &got_h, &ended);
#endif
            release_decoder_state(p);
            p->status = MWSFD_STAT_PLAYEND;
        } else {
            p->status = 2;
        }
    }
}

s32 sfd_get_status(MwsfdPly* ply) {
    if (!ply)
        return MWSFD_STAT_PLAYEND;
    return reinterpret_cast<NativeSofdecPly*>(ply)->status;
}

void sfd_set_output_vol(MwsfdPly*, s32) {}

MwsfdPlyVtbl sfd_vtbl = {
    {}, sfd_destroy, sfd_start_fname, {}, sfd_get_status, {}, sfd_set_output_vol,
};

void hook_init(MovieFrameRate*) {
    const HostScope scope;
    release_movie_texture();
    ending_active = false;
}

s32 hook_finish() {
    const HostScope scope;
    release_movie_texture();
    ending_active = false;
    return 0;
}

s32 hook_calc_work(MwsfdCrePrm*) {
#if defined(__DREAMCAST__)
    return 64;
#else
    return 0x100000;
#endif
}

MwsfdPly* hook_create(MwsfdCrePrm* params) {
    const HostScope scope;
    auto* p = new NativeSofdecPly{};
    p->base.vt = &sfd_vtbl;
    p->decoder = sl_sfd_open(nullptr);
    p->status = p->decoder ? 1 : MWSFD_STAT_PLAYEND;
    p->is_ending = params && params->file_type == 1;
    p->out_width = params && params->max_width > 0 ? static_cast<uint32_t>(params->max_width) : 640u;
    p->out_height = params && params->max_height > 0 ? static_cast<uint32_t>(params->max_height) : 480u;
    active_ply = p;
    ending_active = p->is_ending;
    return &p->base;
}

void hook_entry_fname(MwsfdPly* ply, const char* filename) {
    if (!ply || !filename)
        return;
    const HostScope scope;
    auto* p = reinterpret_cast<NativeSofdecPly*>(ply);
    if (!p->decoder)
        p->decoder = sl_sfd_open(nullptr);
    if (!p->decoder) {
        p->status = MWSFD_STAT_PLAYEND;
        return;
    }
    const std::string path = vfs_movie_path(filename);
    if (sl_sfd_queue(p->decoder, path.c_str()) != SL_OK) {
        SL_WARN("movie", "failed to queue '%s' from imported package", path.c_str());
    }
}

void hook_start_seamless(MwsfdPly* ply) {
    if (!ply)
        return;
    const HostScope scope;
    auto* p = reinterpret_cast<NativeSofdecPly*>(ply);
    if (!p->decoder)
        return;
    if (movie_auto_end) {
#if defined(__DREAMCAST__)
        const uint32_t vw = 256u, vh = 256u;
        p->rgb565.resize(static_cast<size_t>(vw) * vh);
        uint32_t got_w = 0, got_h = 0;
        int32_t ended = 0;
        (void)sl_sfd_next_frame_rgb565(p->decoder, p->rgb565.data(), vw, vh, &got_w, &got_h, &ended);
#else
        const uint32_t vw = p->out_width ? p->out_width : 640u;
        const uint32_t vh = p->out_height ? p->out_height : 480u;
        p->rgba.resize(static_cast<size_t>(vw) * vh * 4u);
        uint32_t got_w = 0, got_h = 0;
        int32_t ended = 0;
        (void)sl_sfd_next_frame(p->decoder, p->rgba.data(), vw, vh, &got_w, &got_h, &ended);
#endif
        release_decoder_state(p);
        p->status = MWSFD_STAT_PLAYEND;
    } else {
        p->status = 2;
    }
}

void hook_release_seamless(MwsfdPly*) {}

s32 hook_get_cur_frm(MwsfdPly* ply, MovieFrameInfo* out) {
    if (out)
        std::memset(out, 0, sizeof *out);
    if (!ply || !out)
        return 0;
    const HostScope scope;
    auto* p = reinterpret_cast<NativeSofdecPly*>(ply);
    if (!p->decoder || p->status == MWSFD_STAT_PLAYEND) {
        p->status = MWSFD_STAT_PLAYEND;
        return 0;
    }
    if (movie_auto_end && p->frame_id >= 1) {
        release_decoder_state(p);
        p->status = MWSFD_STAT_PLAYEND;
        return 0;
    }
    // Opening movies (movie_mode != 0) run one VI retrace (60 Hz) per decode_frame call, while SFD video is 29.97 fps;
    // advance one decoded frame every second retrace so playback speed matches the console and ADX soundtrack.
    const bool advance = p->is_ending || ((p->tick_toggle++ & 1u) == 0u) || p->frame_id == 0;
    if (advance) {
        uint32_t got_w = 0, got_h = 0;
        int32_t ended = 0;
#if defined(__DREAMCAST__)
        // Decode directly to 256x256 RGB565 (128 KiB, zero RGBA8 temp buffer, direct PowerVR2 twiddled upload).
        const uint32_t w = 256u;
        const uint32_t h = 256u;
        p->rgb565.resize(static_cast<size_t>(w) * h);
        const sl_result r = sl_sfd_next_frame_rgb565(p->decoder, p->rgb565.data(), w, h, &got_w, &got_h, &ended);
        if (r != SL_OK || ended) {
            release_decoder_state(p);
            p->status = MWSFD_STAT_PLAYEND;
            return 0;
        }
        p->frame_id++;
        p->status = 2;
        upload_frame_texture(p->rgb565.data(), got_w ? got_w : w, got_h ? got_h : h, SL_TEXTURE_RGB565);
#else
        const uint32_t w = p->out_width ? p->out_width : 640u;
        const uint32_t h = p->out_height ? p->out_height : 480u;
        p->rgba.resize(static_cast<size_t>(w) * h * 4u);
        const sl_result r = sl_sfd_next_frame(p->decoder, p->rgba.data(), w, h, &got_w, &got_h, &ended);
        if (r != SL_OK || ended) {
            release_decoder_state(p);
            p->status = MWSFD_STAT_PLAYEND;
            return 0;
        }
        p->frame_id++;
        p->status = 2;
        upload_frame_texture(p->rgba.data(), got_w ? got_w : w, got_h ? got_h : h, SL_TEXTURE_RGBA8);
#endif
    }
    out->buffer = 1u;
    out->frame_id = static_cast<s32>(p->frame_id);
    out->width = static_cast<s32>(p->out_width);
    out->height = static_cast<s32>(p->out_height);
    return 1;
}

s32 hook_rel_cur_frm(MwsfdPly*) { return 0; }

s32 hook_set_out_buf_size(MwsfdPly* ply, s32 w, s32 h) {
    if (ply && w > 0 && h > 0) {
        auto* p = reinterpret_cast<NativeSofdecPly*>(ply);
        p->out_width = static_cast<uint32_t>(w);
        p->out_height = static_cast<uint32_t>(h);
    }
    return 0;
}

s32 hook_cnv_argb8888(MwsfdPly*, MovieFrameInfo*, void*) { return 0; }

// Called by MovieFramePack.cpp::flip_frame_buffer() for opening movies (movie_mode != 0).
// Draws the decoded native texture into sonarlib's active frame and submits it, then zeroes
// movie_pending_frame_height so pack_movie_frame() skips console XFB YUYV software packing.
void hook_flip_planes(u32, s32, s32, MovieFramePlanes* planes) {
    if (planes) {
        planes->y = dummy_plane;
        planes->u = dummy_plane;
        planes->v = dummy_plane;
        planes->y_pitch = 0;
        planes->uv_pitch = 0;
    }
    movie_pending_frame_width = 0;
    movie_pending_frame_height = 0;
    preburst_movie_draw_frame();
    preburst_frame_end();
}

} // namespace

extern "C" void preburst_movie_install_hooks(void) {
    mwPlyInitSfdFx_hook = hook_init;
    mwPlyFinishSfdFx_hook = hook_finish;
    mwPlyCalcWorkCprmSfd_hook = hook_calc_work;
    mwPlyCreateSofdec_hook = hook_create;
    mwPlyGetCurFrm_hook = hook_get_cur_frm;
    mwPlyRelCurFrm_hook = hook_rel_cur_frm;
    mwPlyEntryFname_hook = hook_entry_fname;
    mwPlyStartSeamless_hook = hook_start_seamless;
    mwPlyReleaseSeamless_hook = hook_release_seamless;
    mwPlyFxSetOutBufSize_hook = hook_set_out_buf_size;
    mwPlyFxCnvFrmARGB8888_hook = hook_cnv_argb8888;
    get_frame_planes_hook = hook_flip_planes;
}

extern "C" void preburst_movie_set_auto_end(int32_t enable) { movie_auto_end = enable != 0; }

extern "C" int32_t preburst_movie_is_auto_end(void) { return movie_auto_end ? 1 : 0; }

extern "C" void preburst_movie_probe_file(const char* filename) {
    if (!filename || !filename[0])
        return;
    const HostScope scope;
    const std::string path = vfs_movie_path(filename);
    auto* const dec = sl_sfd_open(path.c_str());
    if (!dec) {
        SL_WARN("movie", "could not open '%s' from imported package", path.c_str());
        return;
    }
    uint32_t w = 0, h = 0;
    float fps = 0.0f;
    sl_sfd_info(dec, &w, &h, &fps);
    const uint32_t vw = w ? w : 640u;
    const uint32_t vh = h ? h : 480u;
    std::vector<uint8_t> rgba(static_cast<size_t>(vw) * vh * 4u);
    uint32_t got_w = 0, got_h = 0;
    int32_t ended = 0;
    const sl_result r = sl_sfd_next_frame(dec, rgba.data(), vw, vh, &got_w, &got_h, &ended);
    SL_INFO("movie", "verified '%s' (%ux%u @ %.2f fps, frame0=%s) from package", path.c_str(), static_cast<unsigned>(w),
            static_cast<unsigned>(h), fps, r == SL_OK && !ended ? "ok" : "eof");
    sl_sfd_close(dec);
}

extern "C" int32_t preburst_movie_is_ending(void) { return ending_active && active_tex.id != 0 ? 1 : 0; }

extern "C" void preburst_movie_draw_frame(void) {
    if (active_tex.id == 0)
        return;
    const HostScope scope;
    preburst_frame_begin();
    sl_frame* frame = preburst_frame_open();
    if (!frame)
        return;
    ensure_movie_resources();
    if (movie_material.id == 0 || movie_quad.id == 0)
        return;
    sl_view_desc vd = {SL_SIZE(sl_view_desc)};
    vd.target = SL_TARGET_MAIN;
    vd.flags = SL_VIEW_2D;
    vd.viewport = {0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f};
    vd.scissor = {0, 0, 640, 480};
    vd.camera.view = sl_mat34_identity();
    vd.camera.projection = sl_mat44_identity();
    vd.anchor = SL_ANCHOR_CENTER;
    const sl_view view = sl_frame_view(frame, &vd);
    if (view.id == 0)
        return;
    const sl_mat34 id_mat = sl_mat34_identity();
    const sl_xform xf = sl_xform_set(frame, 0x4D4F564945000001ULL, &id_mat, SL_XFORM_SNAP);
    sl_texture_binding tb{};
    tb.texture = active_tex;
    tb.sampler.min_filter = SL_FILTER_LINEAR;
    tb.sampler.mag_filter = SL_FILTER_LINEAR;
    tb.sampler.wrap_u = SL_WRAP_CLAMP;
    tb.sampler.wrap_v = SL_WRAP_CLAMP;
    sl_draw_desc dd = {SL_SIZE(sl_draw_desc)};
    dd.mesh = movie_quad;
    dd.range = {0, 6};
    dd.material = movie_material;
    dd.xforms = &xf;
    dd.xform_count = 1;
    dd.color = {1.0f, 1.0f, 1.0f, 1.0f};
    dd.textures = &tb;
    dd.texture_count = 1;
    dd.cls = SL_DRAW_CLASS_HUD;
    (void)sl_frame_draw(frame, view, &dd);
}
