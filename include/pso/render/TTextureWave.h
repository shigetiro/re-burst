// sonar-shadow: portability
// pso-decomp's pso/render/TTextureWave.h, with one change: displacement, the member and init_image_buffer's
// parameter, is saddr, an address's size. It is the address of a texture wave's displacement map
// (TextureWaveEntry::size, include/pso/system/scene/TScene.h), which distort_image reads through
// (psoLoadTexture.cpp:225). host64 typed both from the two functions' bodies, which the port overrides
// (override/TTextureWave_init_image_buffer.cpp, override/TTextureWave_distort_image.cpp): without their bodies it
// left the parameter s32, which kept the low 32 bits of the host's address. The rest is the original's. Retired by
// the decompilation declaring both saddr, or the map as a u8 pointer.
#ifndef PSO_RENDER_TTEXTUREWAVE_H
#define PSO_RENDER_TTEXTUREWAVE_H
#include "types.h"
#include "pso/render/GinjaMaterialState.h"
#include "pso/render/GinjaTextureInput.h"

struct NJS_TEXLIST;
struct GvrTexture;

// A texture image that update_texture_wave_image redraws distorted every frame (TEF_PvrWave).
class TTextureWave {
public:
    s32 height;
    s32 width;
    s32 texture_id;
    NJS_TEXNAME texture_name;
    GinjaTextureInput texture_input;
    NJS_TEXLIST *texture_list;
    GvrTexture *image_data;
    GvrTexture *output;
    saddr displacement;
    s32 phase;

    TTextureWave(NJS_TEXLIST *list);
    virtual void advance_wrapped_cursor();
    virtual void update_texture_wave_image();
    // Redraws output from image_data, shifting each texel by the displacement map at the current phase.
    void distort_image();
    ~TTextureWave();
    void init_image_buffer(u8 *image, saddr displacement);
};

LAYOUT_ASSERT(TTextureWave_size, sizeof(TTextureWave) == 0x54);

#endif
