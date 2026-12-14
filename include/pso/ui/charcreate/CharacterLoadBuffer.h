// sonar-shadow: portability
// pso-decomp's pso/ui/charcreate/CharacterLoadBuffer.h, with one change: CHARACTER_LOAD_SLOT_SIZE, the bytes of each
// slot of the character arena, is the host's 0xB000, not the console's 0xA000. The importer lays out the in-game
// parts, pl*.nj, for the host, their pointers 8 bytes wide (importer/ninja.cpp, host_ninja_file), and the most a
// class's body, cap, hair and head then take is 41,568 bytes, plK's, past the console's 40,960
// (preburst_ninja_parts_disc, step 16b's E6). The arena's four functions that size it (CharacterLoadBuffer.cpp:37-117)
// read the name. Never retired, as the host's parts are larger than the console's; a decompilation that sizes the
// slot by the host's would retire it.
#ifndef PSO_UI_CHARCREATE_CHARACTERLOADBUFFER_H
#define PSO_UI_CHARCREATE_CHARACTERLOADBUFFER_H

#include "types.h"

// Bytes of one slot of the character load buffers: the base buffer holds 4 slots, the second buffer 8.
enum character_load_slot_size { CHARACTER_LOAD_SLOT_SIZE = 0xB000 };

extern u8 *chr_select_load_buffer_base;
extern u8 *chr_select_load_buffer;
// Point a slot's fill cursor back at the slot's start, or move it on by size bytes (rounded up to 32).
// Both return the new cursor; NULL when there is no buffer, or the size is bad or overflows the slot.
u8 *reset_character_load_buffer(s32 slot);
u8 *advance_character_load_buffer(s32 slot, s32 size);
void *get_character_load_buffer(s32 slot);

void alloc_quest_download_buffer(void);
void destroy_character_creation_effects(void);
void create_character_creation_effects(void);

class TChCrEffWall;
class TChCrEffTag;
class TChCrEffCtrlPl;

struct CharacterCreationEffects {
    TChCrEffWall *wall;
    TChCrEffTag *heading;
    TChCrEffCtrlPl *controller_plate;
};

LAYOUT_ASSERT(CharacterCreationEffectsSize, sizeof(CharacterCreationEffects) == 0xC);
extern CharacterCreationEffects character_creation_effects;

void check_load_buffer_slot_stub(s32 i);
void free_single_player_chr_select();
void alloc_download_server();
void free_chr_select_singleton();

#endif
