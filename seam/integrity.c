// SPDX-License-Identifier: GPL-3.0-or-later
// The integrity record for the game's integrity check (override/verify_game_file_integrity.cpp). The importer converts
// the four files the check reads by CRC, ItemPMT.prs, itemrt.gsl, itempt.gsl and PlyLevelTbl.cpt, so their sizes and
// CRCs in the package are the host's. It records what the check would have found on the player's
// disc in preburst/integrity.txt (importer/integrity.cpp), and the check reads that here instead.
#include "preburst_seam.h"

#include <sonar/fs.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The record holds a line of at most a name, a size and a CRC for each of the table's eleven files.
#define RECORD_MOST 4096

// Reads the record into `text`, NUL-terminated. 0 when it cannot be read or is longer than RECORD_MOST - 1 bytes.
static int read_record(char* text) {
    sl_file file;
    size_t bytes = 0;
    if (sl_fs_open(PREBURST_INTEGRITY_RECORD, 0, &file) != SL_OK)
        return 0;
    const sl_result result = sl_fs_read(file, 0, text, RECORD_MOST, &bytes);
    sl_fs_close(file);
    if (result != SL_OK || bytes >= RECORD_MOST)
        return 0;
    text[bytes] = '\0';
    return 1;
}

int preburst_integrity_file(const char* name, uint32_t* size, uint32_t* crc) {
    char text[RECORD_MOST];
    if (name == NULL || size == NULL || crc == NULL || !read_record(text))
        return PREBURST_INTEGRITY_MISSING;
    const size_t name_length = strlen(name);
    for (char* line = text; *line != '\0';) {
        char* end = strchr(line, '\n');
        if (end != NULL)
            *end = '\0';
        if (line[0] != '#' && strncmp(line, name, name_length) == 0 && line[name_length] == ' ') {
            char size_word[16];
            char crc_word[16];
            if (sscanf(line + name_length + 1, "%15s %15s", size_word, crc_word) != 2)
                return PREBURST_INTEGRITY_MISSING;
            if (strcmp(size_word, "package") == 0) {
                // The package's file is the console's bytes, so its size is the console's.
                char path[SL_FS_PATH_SIZE];
                sl_file_info info = {SL_SIZE(sl_file_info)};
                if (snprintf(path, sizeof path, "%s%s", PREBURST_INTEGRITY_FILES, name) >= (int)sizeof path ||
                    sl_fs_stat(path, &info) != SL_OK || info.is_directory || info.size > UINT32_MAX)
                    return PREBURST_INTEGRITY_MISSING;
                *size = (uint32_t)info.size;
            } else {
                char* rest = NULL;
                const unsigned long value = strtoul(size_word, &rest, 10);
                if (rest == size_word || *rest != '\0' || value > UINT32_MAX)
                    return PREBURST_INTEGRITY_MISSING;
                *size = (uint32_t)value;
            }
            if (strcmp(crc_word, "-") == 0) {
                *crc = 0;
                return PREBURST_INTEGRITY_SIZED;
            }
            char* rest = NULL;
            const unsigned long value = strtoul(crc_word, &rest, 16);
            if (rest == crc_word || *rest != '\0' || value > UINT32_MAX)
                return PREBURST_INTEGRITY_MISSING;
            *crc = (uint32_t)value;
            return PREBURST_INTEGRITY_CHECKED;
        }
        if (end == NULL)
            break;
        line = end + 1;
    }
    return PREBURST_INTEGRITY_MISSING;
}
