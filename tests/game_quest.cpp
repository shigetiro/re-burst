// SPDX-License-Identifier: GPL-3.0-or-later
// Pioneer 2's dialogue scripts as the quest VM takes them on the host (step 16b's E7, preburst_area_scripts). Each
// map_city_*.bin member of gsl_city.gsl is a script whose register file the VM keeps after it, at the header's size
// (init_quest_script_context, QuestOpcodeHandlers.cpp:5992): 256 QuestValues, which the host's pointer widens from the
// console's 4 bytes to 8, 0x800 bytes where the console's game clears and allocates 0x400, as pso-decomp sizes them,
// QUEST_REGISTER_COUNT * sizeof(QuestValue) (TQuestThread.cpp:378,399,413,430,547). Each script is read into a block
// of the size TQuestManager allocates for it, the file's and the register file's, with a guard past it, its
// registers set to a pattern first, and init_quest_script_context must put the registers at the header's size, clear
// all 256 and write no byte past the block. The test prints the measure: each script's header size against its file's
// size, and how many of the scripts' register files would pass the console's 0x400 bytes after the file. Skipped (77)
// without the disc.
#include "types.h"
#include "pso/quest/QuestScriptFormat.h"
#include "pso/quest/QuestVm.h"

#include "disc_image.hpp"
#include "preburst_import.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

using preburst_import::Order;

int failures = 0;
std::string where;

void fail(const std::string& what) {
    ++failures;
    std::printf("preburst_area_scripts: %s: %s\n", where.c_str(), what.c_str());
}

// The register file: 256 registers, indexed by a byte (handle_6x77 checks an index against 0xFF).
constexpr size_t registers = 0x100;
constexpr size_t console_register_bytes = 0x400;
constexpr size_t host_register_bytes = registers * sizeof(QuestValue);
constexpr size_t guard = 64;
constexpr uint8_t pattern = 0xA5;

struct Totals {
    size_t scripts = 0, at_end = 0, past_console = 0, script_bytes = 0;
};
Totals totals;

void check_script(const std::vector<uint8_t>& file) {
    if (file.size() < sizeof(QuestBinHeader)) {
        fail("shorter than a script's header");
        return;
    }
    // The header's words as the game reads them on the host: the disc's scripts are little-endian, and the game's
    // bswap_32 leaves them (override/bswap_32.cpp).
    const uint32_t size = preburst_import::load32(file.data() + offsetof(QuestBinHeader, size), Order::host);
    if (size > file.size()) {
        fail("its header's size, " + std::to_string(size) + ", passes the file's " + std::to_string(file.size()));
        return;
    }
    // TQuestManager's block: the file and the register file after it, with the guard.
    std::vector<uint8_t> block(file.size() + host_register_bytes + guard, pattern);
    std::memcpy(block.data(), file.data(), file.size());
    QuestVmContext context;
    std::memset(&context, 0, sizeof context);
    init_quest_script_context(reinterpret_cast<QuestBinHeader*>(block.data()), &context);
    const uint8_t* at = block.data() + size;
    if (reinterpret_cast<const uint8_t*>(context.registers) != at) {
        fail("its registers are not at the header's size");
        return;
    }
    for (size_t r = 0; r < registers; ++r) {
        if (context.registers[r].p != nullptr) {
            fail("register " + std::to_string(r) + " of " + std::to_string(registers) + " is not cleared");
            break;
        }
    }
    for (size_t b = file.size() + host_register_bytes; b < block.size(); ++b) {
        if (block[b] != pattern) {
            fail("a byte past the register file, at " + std::to_string(b) + ", is written");
            break;
        }
    }
    // The measure: the console's block, the file and 0x400 bytes, holds the host's register file only when the
    // header's size leaves 0x400 bytes of the file after it.
    totals.at_end += size == file.size();
    totals.past_console += size + host_register_bytes > file.size() + console_register_bytes;
    totals.script_bytes += file.size();
    ++totals.scripts;
}

} // namespace

int preburst_check_area_scripts(const char* dir) {
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_area_scripts: %s: skipped\n", why.c_str());
        return 77;
    }
    where = "gsl_city.gsl";
    std::string path;
    for (const std::string& p : disc.files())
        if (p == "gsl_city.gsl" || p == "/gsl_city.gsl")
            path = p;
    std::vector<uint8_t> file;
    preburst_import::Gsl gsl;
    if (path.empty() || !disc.read(path.c_str(), file)) {
        fail("the disc's archive cannot be read");
    } else if (!preburst_import::read_gsl(file.data(), file.size(), Order::console, gsl, why)) {
        fail("the archive cannot be read: " + why);
    } else {
        for (const preburst_import::GslMember& m : gsl.members) {
            const std::string name = reinterpret_cast<const char*>(m.name);
            if (name.rfind("map_city_", 0) != 0 || name.size() < 4 || name.compare(name.size() - 4, 4, ".bin") != 0)
                continue;
            where = name;
            if (m.decoded_size != 0) {
                fail("a script is compressed");
                continue;
            }
            check_script({m.data.begin(), m.data.end()});
        }
    }
    std::printf("preburst_area_scripts: %zu scripts (%zu bytes), %zu with the header's size the file's; the host's "
                "register file of %zu bytes passes the console's %zu after %zu of them\n",
                totals.scripts, totals.script_bytes, totals.at_end, host_register_bytes, console_register_bytes,
                totals.past_console);
    if (totals.scripts == 0)
        fail("no script was checked");
    if (failures != 0)
        std::printf("preburst_area_scripts: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
