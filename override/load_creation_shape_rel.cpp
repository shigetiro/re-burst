// sonar-override: psov3 .text:0x80290250 portability
// The importer lays out each class's shape samples for the host (importer/ninja.cpp, host_shape_samples), and two
// classes' files, plFsmp.rel and plJsmp.rel, then pass the 0x44000 bytes of the console's buffer. request_file_read
// reads a file whole into its destination, so the buffer is the file's size where the file is larger, as the game's
// get_disc_file_size gives it, and the console's 0x44000 for every other class. Everything else is the game's.
#include "pso/system/ResourceFile.h"

void load_creation_shape_rel(TCMCharacter *character) {
    s32 rc;
    const char *name = chara_select_creation_shape_rel_files[character_display_index(creation_player_character)];
    s32 size = get_disc_file_size(name);
    character->shape_rel =
        alloc(size > TCMCharacter::SHAPE_REL_BUFFER_SIZE ? size : TCMCharacter::SHAPE_REL_BUFFER_SIZE);
    rc = request_file_read(name, character->shape_rel, &character->shape_rel_ready, NULL);
    character->shape_rel_size = rc;
    if (rc >= 0) {
        if (character->shape_rel_size > TCMCharacter::SHAPE_REL_BUFFER_SIZE) {
            return;
        }
    }
}
