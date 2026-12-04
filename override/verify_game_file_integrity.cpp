// sonar-override: psov3 .text:0x802A1020 seam
// The game's integrity check, which compares eleven disc files with file_integrity_table by size, and the four of at
// most 1,000,000 bytes by CRC-32 too, and sets game_files_modified_flag at the first that differs. The importer
// converts all four, ItemPMT.prs, itemrt.gsl, itempt.gsl and PlyLevelTbl.cpt, so the package's are not the console's
// bytes: on the game's lines the check would set the flag on every player's unchanged disc (step
// 16b's E10; measured on step 16b's package: ItemPMT.prs and PlyLevelTbl.cpt differ in size). This reads each file's
// console size and CRC from the importer's integrity record (seam/integrity.c), computed from the player's disc,
// and compares them as the game did, so a disc with a changed file still sets the flag. The game's early return of 0,
// for a file it cannot load, becomes a set flag for a file the record lacks, which a package the importer wrote
// always has. Everything else is the game's. Never retired: the converted files cannot keep the console's bytes.
#include "preburst_seam.h"

s32 verify_game_file_integrity(void) {
    s32 i;
    u32 size;
    u32 crc;
    s32 found;
    for (i = 0; i < ARRAY_COUNT(file_integrity_table); i++) {
        found = preburst_integrity_file(file_integrity_table[i].file, &size, &crc);
        if (found == PREBURST_INTEGRITY_MISSING || size != file_integrity_table[i].size) {
            game_files_modified_flag = 1;
            return 1;
        }
        if (file_integrity_table[i].size <= 1000000) {
            if (found != PREBURST_INTEGRITY_CHECKED || crc != file_integrity_table[i].crc) {
                game_files_modified_flag = 1;
                return 1;
            }
        }
    }
    game_files_modified_flag = 0;
    return 0;
}
