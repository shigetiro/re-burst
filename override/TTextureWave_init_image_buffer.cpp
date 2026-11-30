// sonar-override: psov3 .text:0x801E4D78 portability
// A texture wave's image is a GVR whose global index, width and height are big-endian halfwords, which the console's
// CPU read as they lay (GvrTexture, psoLoadTexture.h; map_forest01t.rel's two records). On the host they read as
// 0x2000 and 0x2000 for a 32 by 32 texture, and alloc, asked for 0x8000020 bytes, gave NULL, which
// load_texture_from_memory then read the texels' address from (TextureLoad.cpp:134). Here they are read as the
// console read them; everything else is the game's. Retired by the decompilation reading the GVR's halfwords as
// big-endian, as find_gvrt_texture_chunk reads its description, if the function still matches.
#include <sonar/endian.h>

void TTextureWave::init_image_buffer(u8 *image, u8 *displacement_map) {
    GvrTexture *header;

    this->image_data = (GvrTexture *)image;
    this->displacement_map = displacement_map;
    this->width = (s32)sl_load_be16(&this->image_data->width);
    this->height = (s32)sl_load_be16(&this->image_data->height);
    header = this->image_data;
    this->texture_id = (s32)sl_load_be16(&header->global_index[0]);
    this->texture_id = (s32)(this->texture_id | (sl_load_be16(&header->global_index[1]) << 0x10));
    this->output = (GvrTexture *)alloc((this->height * (this->width * 2)) + 0x20);
    this->texture_list->textures = &this->texture_name;
    this->texture_list->nbTexture = 1;
    this->texture_input.set_render_rect(this->output->texels, 5, (int)this->width, (int)this->height);
    set_texture_name(&this->texture_name, &this->texture_input, this->texture_id, 0x40800000);
    psoLoadTexture(this->texture_list);
}
