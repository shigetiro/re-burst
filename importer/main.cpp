// SPDX-License-Identifier: GPL-3.0-or-later
// preburst-import <source> <package> <cache>: the player's disc into the package the port reads (import.cpp).
// preburst-import --ledger: what the package holds of the disc's files, from the importer's lists alone.
#include "preburst_import.hpp"

#include <cstring>

namespace {

const char usage[] =
    "usage: preburst-import [--leave-out-unconverted] [--list] <source> <package> <cache>\n"
    "       preburst-import --ledger\n"
    "\n"
    "Reads the disc of Phantasy Star Online Episode I & II Plus (GPOE8P, revision 2) and writes the package pre:burst\n"
    "reads. <source> is the disc's image, ISO or GCM, or a directory with its sys/ and files/; <package> is the\n"
    "package to write; <cache> keeps each converted file, and the models compiled from it, for the next import.\n"
    "\n"
    "  --leave-out-unconverted  leave out of the package each file whose converter is not written yet, instead of\n"
    "                           failing on it; every converter is written, so this leaves out nothing today\n"
    "  --list                   print each file of the disc with the rule that decides it\n"
    "  --ledger                 print the disc's files and its archives' members counted by what the package holds\n"
    "                           of each, and each rule that leaves some out until a later step, with its reason;\n"
    "                           reads no disc and writes nothing\n"
    "  --help                   print this\n"
    "\n"
    "Exits 0 when the package is written, 1 when the import fails, and 2 for a wrong command line.\n";

} // namespace

int main(int argc, char** argv) {
    preburst_import::Options options;
    const char* paths[3] = {};
    int count = 0;
    bool options_done = false;
    bool ledger = false;
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        if (!options_done && std::strcmp(arg, "--") == 0) {
            options_done = true;
        } else if (!options_done && (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0)) {
            std::fputs(usage, stdout);
            return 0;
        } else if (!options_done && std::strcmp(arg, "--leave-out-unconverted") == 0) {
            options.leave_out_unconverted = true;
        } else if (!options_done && std::strcmp(arg, "--list") == 0) {
            options.list = true;
        } else if (!options_done && std::strcmp(arg, "--ledger") == 0) {
            ledger = true;
        } else if (!options_done && arg[0] == '-' && arg[1] != '\0') {
            std::fprintf(stderr, "preburst-import: no option %s\n%s", arg, usage);
            return 2;
        } else if (count == 3) {
            std::fprintf(stderr, "preburst-import: one source, one package and one cache\n%s", usage);
            return 2;
        } else {
            paths[count++] = arg;
        }
    }
    if (ledger && count == 0 && !options.list && !options.leave_out_unconverted) {
        preburst_import::print_ledger(stdout);
        return 0;
    }
    if (ledger || count != 3) {
        std::fputs(usage, stderr);
        return 2;
    }
    options.source = paths[0];
    options.package = paths[1];
    options.cache = paths[2];
    return preburst_import::run_import(options).ok ? 0 : 1;
}
