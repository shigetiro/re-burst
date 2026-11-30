// sonar-override: psov3 .text:0x8009B1B0 portability
// The material's diffuse colour lies in the chunk's polygon list, which the importer puts in the host's order as
// 16-bit words (sl_ninja_chunk_list_to_host); the game keeps an s32 or u32 pointer at the colour and stores it whole.
// The console's store puts the high half first, as the chunk's words lie; on the little-endian host a 32-bit store
// puts the halves the other way round, so the chunk would hold the colour's green-blue where its alpha-red goes. The
// colour is stored as the chunk's two 16-bit words, high first. Retired when the decomp writes the colour as the
// chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TObjEneMe1CanadinLeader::apply_model_color() {
    ((u16 *)canadin_leader_node3_diffuse)[0] = (u16)((u32)(core_color_packed) >> 16);
    ((u16 *)canadin_leader_node3_diffuse)[1] = (u16)(core_color_packed);
    ((u16 *)canadin_leader_node2_diffuse)[0] = (u16)((u32)(core_color_packed) >> 16);
    ((u16 *)canadin_leader_node2_diffuse)[1] = (u16)(core_color_packed);
}
