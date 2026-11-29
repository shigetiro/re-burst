// sonar-override: psov3 .text:0x80290634 portability
// The binding, as the game's own, with its last read made where the console's landed. After its loop the original
// reads parts[field] from parts advanced by count, past the array its caller gave. The console's linker placed
// creation_hair_model_parts, creation_cap_model_parts and creation_head_model_parts back to back in that order, so
// the hair call read a cap part, and the cap call and an android's head call, with five heads, could read past all
// three into the .bss after them: creation_models_ready's padding and the bytes of active_challenge_title and
// split_screen_player_name. The host places the arrays apart. Here the read walks the console's order from the
// caller's array: where the console read a part, this reads the same part, and past the three arrays it reads NULL,
// the padding's value. apply_character_appearance, the only caller, replaces the node stored with the chosen head's
// whenever that part is present, as an android's always is. No change to the decompilation retires it: the
// decompilation matches the console's code, which reads memory it does not own. Found by ./preburst sanitize as a read
// past creation_head_model_parts.
s32 TCMCharacter::bind_model_parts(NJS_OBJECT **selected, const char **names, CreationModelPart *parts,
                                 s32 part, s32 model_index) {
    static CreationModelPart *const console_order[] = {creation_hair_model_parts, creation_cap_model_parts,
                                                       creation_head_model_parts};
    static const s32 console_lengths[] = {10, 10, 5};
    *selected = 0;
    if (names == NULL) {
        return model_index;
    }
    CharacterAppearanceFields *appearance = (CharacterAppearanceFields *)creation_player_character;
    s32 count = class_appearance_table[character_display_index(creation_player_character)].counts[part];
    if (count == 0) {
        count = 1;
    }
    s32 k = 0;
    while (k < 3 && console_order[k] != parts) {
        k++;
    }
    s32 i = 0;
    while (i < count) {
        if (*names == NULL) {
            parts->present = 0;
            parts->model = 0;
        } else {
            parts->present = 1;
            parts->model = get_bml_model((BmlResource *)chara_select_preview_resource, model_index++);
        }
        i++;
        names++;
        parts++;
    }
    s32 index = count + (&appearance->costume)[part];
    while (k < 3 && index >= console_lengths[k]) {
        index -= console_lengths[k];
        k++;
    }
    chara_select_head_node = k < 3 && index >= 0 ? console_order[k][index].model : NULL;
    return model_index;
}
