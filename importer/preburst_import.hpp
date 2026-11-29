// SPDX-License-Identifier: GPL-3.0-or-later
// preburst-import: the port's importer (docs/architecture.md, The importer). It reads the player's disc of GPOE8P,
// revision 2, and writes the package the game reads through sonar::import: each disc file by the first row of the
// rules that matches it (rules.cpp), converted by its recipe's converter (converters.cpp), copied as the console's
// bytes, or left out.
#ifndef PREBURST_IMPORT_HPP
#define PREBURST_IMPORT_HPP

#include <sonar/endian.h>
#include <sonar/import.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace preburst_import {

// The importer's id and version, which the package records and the port's mount checks.
inline constexpr char importer_name[] = "preburst";
inline constexpr uint32_t importer_version = 1;

// ---- The rules (rules.cpp) ----

enum class Kind {
    convert, // laid out for the host by the recipe's converter
    copy,    // the console's bytes
    later,   // read only as bytes until a later step converts it: left out, or copied when the boot reads it so
    leave,   // not imported
};

struct Rule {
    const char* pattern; // glob_match's pattern
    Kind kind;
    const char* recipe; // convert: the converter's recipe (converters.cpp); otherwise nullptr
    int later_step;     // later: the step that converts the file; otherwise 0
    bool boot_bytes;    // later: the boot reads the file as bytes, so it is copied until then
    int step;           // the step the row comes from
    const char* why;    // what the files are, and for leave why they are not imported
};

// The rules, in order: the first row that matches a file decides.
const std::vector<Rule>& rules();
// The first row that matches path, or nullptr.
const Rule* match(const char* path);
// A disc path against a pattern, without regard to ASCII case, as the console's DVD library found names. `*`
// matches any run of characters within one name, `?` one character within one name, and a name that is `**` any
// number of whole names, none included: `browser/**` matches every file under browser/, `**/*.scc` every .scc.
bool glob_match(const char* pattern, const char* path);
const char* kind_name(Kind kind);

// ---- The converters (converters.cpp) ----

// What a converter's entry reads.
enum class Inputs {
    file,      // the file itself
    text_pair, // the .pr2 and the .pr3 of the file's text pair, in that order
};

using Bytes = std::vector<uint8_t>;

// A converter's work on one file of one input, for an archive whose members it converts one by one (gsl.cpp): the
// host's bytes from the console's. false, with error set, where convert would fail.
using HostFn = bool (*)(const uint8_t* file, size_t size, Bytes& out, std::string& error);

struct Converter {
    const char* recipe;
    uint32_t version;             // bumped whenever the converter changes what it writes
    sl_import_convert_fn convert; // nullptr while the converter is not written
    Inputs inputs;
    const char* waits_for; // with no convert: what it waits for
    HostFn host;           // with a convert of Inputs::file: its work, which an archive's member is converted by
};

const std::vector<Converter>& converters();
const Converter* find_converter(const char* recipe);

// ---- The release (release.cpp, from disc.txt) ----

struct ReleaseFile {
    std::string path;
    uint64_t size;
    std::string sha1; // empty when the importer does not hash the file
};

// The release's files, in the byte order of their paths, as importer/disc.txt lists them.
const std::vector<ReleaseFile>& release_files();
// The release's file at exactly path, or nullptr.
const ReleaseFile* find_release_file(const char* path);
// The members of the release's archives that the import converts one by one, each at its archive's path, a '/' and
// its name, in the byte order of those paths, as importer/members.txt lists them.
const std::vector<ReleaseFile>& release_members();
// The member at exactly path, or nullptr.
const ReleaseFile* find_release_member(const char* path);

// ---- Byte buffers and PRS (cipher.cpp) ----

// The order of a structure's integers: the console's, big-endian, or the host's.
enum class Order { console, host };

inline uint16_t load16(const uint8_t* p, Order order) {
    uint16_t v;
    std::memcpy(&v, p, 2);
    return order == Order::console ? sl_load_be16(p) : v;
}
inline uint32_t load32(const uint8_t* p, Order order) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return order == Order::console ? sl_load_be32(p) : v;
}
inline void store16(uint8_t* p, uint16_t v, Order order) {
    if (order == Order::console)
        sl_store_be16(p, v);
    else
        std::memcpy(p, &v, 2);
}
inline void store32(uint8_t* p, uint32_t v, Order order) {
    if (order == Order::console)
        sl_store_be32(p, v);
    else
        std::memcpy(p, &v, 4);
}

// A PRS stream's decoded bytes; bytes past the stream's end are ignored. false, with error set, when the stream is
// truncated or copies from before its start.
bool prs_decode(const uint8_t* stream, size_t size, Bytes& out, std::string& error);
// PRS-encodes data.
bool prs_encode(const uint8_t* data, size_t size, Bytes& out, std::string& error);

// ---- The cipher (cipher.cpp) ----

// SubtractiveRng's generator (pso/system/SubtractiveRng.cpp): 55 lagged words, seeded and stirred four times.
class Rng {
  public:
    explicit Rng(uint32_t seed);
    // The next sample, as SubtractiveRng::next.
    uint32_t next();

  private:
    void refill();
    int32_t pos_;
    uint32_t table_[56];
};

// SubtractiveRng::xor_buffer's override (override/SubtractiveRng_xor_buffer.cpp): each 32-bit word of data, read
// and written big-endian, XORed with the next sample of a generator seeded with seed. size is a multiple of 4.
void xor_words(uint8_t* data, size_t size, uint32_t seed);

// The header an encrypted file starts with (QuestDownloadFile, MallocLoadFilePrc.cpp:1184): the plain bytes' size
// and the seed, which the game reads in the CPU's order.
inline constexpr size_t cipher_header_size = 8;

struct Enciphered {
    uint32_t plain_size; // the header's decompressed size
    uint32_t seed;
    Bytes plain; // the decompressed bytes
};

// An encrypted file's plain bytes, as load_encrypted_text_archive reads them (MallocLoadFilePrc.cpp:1204): the
// header in the given order, then the PRS stream, deciphered in whole words from the header's end and decoded.
// false, with error set, for a file shorter than the header, a stream that does not decode, or decoded bytes of
// another size than the header gives.
bool decipher(const uint8_t* file, size_t size, Order header, Enciphered& out, std::string& error);
// The file the game reads for plain bytes: the header in the host's order, then the plain bytes PRS-encoded, padded
// with zeros to whole words so the game's cipher reads no byte past the file, and enciphered with seed.
bool encipher(const uint8_t* plain, size_t size, uint32_t seed, Bytes& out, std::string& error);

// ---- Relocatable data (relocs.cpp) ----

// The 32-byte trailer of the game's relocatable data (RelFileTrailer, pso/item/TRelDataFile.h).
struct RelTrailer {
    uint32_t reloc_offset;
    uint32_t reloc_count;
    uint8_t pad_08[8];
    uint32_t root_offset;
    uint8_t pad_14[0xC];
};
inline constexpr size_t rel_trailer_size = 0x20;

// A relocatable file read into slots: the byte offset of each word the game adds the data's base to, and the root's.
struct Relocatable {
    RelTrailer trailer;
    std::vector<uint64_t> slots;
};

// The inline form apply_rel_relocations reads (MallocLoadFilePrc.cpp:1320): data, the steps at the trailer's
// reloc_offset, and the trailer in the file's last 32 bytes, its fields and steps in the given order. The data is
// the bytes before the table. false, with error set, for a file shorter than the trailer, a table past the trailer,
// a step of 0 after the first, or a slot or root past the data.
bool read_inline(const uint8_t* file, size_t size, Order order, Relocatable& out, std::string& error);
// The split form apply_pointer_relocations reads (MallocLoadFilePrc.cpp:1306): the trailer, then its steps, for
// data of data_size bytes held apart. The trailer's reloc_offset is not read. false, with error set, for a table
// shorter than its count, or a slot or root past the data.
bool read_split(const uint8_t* table, size_t size, size_t data_size, Order order, Relocatable& out, std::string& error);
// The steps of slots in the game's encoding, u16 steps in 4-byte words from the data's start, in the given order.
// false, with error set, for a slot that is not word-aligned, not after the one before, or more than 0xFFFF words
// from it.
bool write_steps(const std::vector<uint64_t>& slots, Order order, Bytes& out, std::string& error);
// The inline form of data with slots and root: data, its steps, zeros to a multiple of 32 bytes, and the trailer
// with reloc_offset, reloc_count and root_offset for them and console's pads. false, with error set, as write_steps
// fails, or for a root past the data.
bool write_inline(const uint8_t* data, size_t size, const std::vector<uint64_t>& slots, uint64_t root,
                  const RelTrailer& console, Order order, Bytes& out, std::string& error);
// The split form of slots and root: the trailer, with console's reloc_offset and pads, then the steps.
bool write_split(const std::vector<uint64_t>& slots, uint64_t root, const RelTrailer& console, Order order, Bytes& out,
                 std::string& error);

// ---- BML archives (bml.cpp) ----

// One record of a BML's header (BmlArchiveEntry, pso/system/BmlResource.h) and its member.
struct BmlMember {
    uint8_t name[0x20];
    uint8_t pad24[4];
    uint8_t pad30[0x10];
    // The record's rawSize as read. Only a compressed archive's is read (BmlResource.cpp:227,230), and write_bml
    // writes the member's decompressed size there; an uncompressed archive's is written back as read.
    uint32_t raw_size;
    // The record's size as read: the member's bytes in the archive, compressed when the archive is. write_bml writes
    // the size of the bytes it stores.
    uint32_t size;
    Bytes data;    // the member, decompressed when the archive is compressed
    Bytes texture; // a small archive's model's textures, as the disc holds them, PRS-compressed GVM; may be empty
};

// The game's two readers of a BML, which step from member to member differently.
enum class BmlReader {
    // BmlResource's constructor, kinds 1 and 5 (BmlResource.cpp:578-735): each member aligned to 32 bytes when the
    // header's small flag is set and to 2,048 when it is not, and a small archive's model followed by its textures.
    constructor,
    // LoadBmlExec, kind 6, the maker's pl?nj.bml (BmlResource.cpp:152-358): each member in whole sectors of 2,048
    // bytes, whatever the small flag says, and no textures among them: it reads each model's from its own .gvm.
    sectors,
};

struct Bml {
    // The header before its records, kept as the console's bytes: byte 8 the compression, 0x50 for PRS, and byte 9
    // the small flag (BmlArchiveHeader, BmlResource.h).
    uint8_t head[0x40];
    BmlReader reader = BmlReader::constructor; // the reader that steps through the members
    std::vector<BmlMember> members;            // the models, then the motions
};

inline constexpr size_t bml_record_size = 0x40;
inline constexpr uint8_t bml_compressed_prs = 0x50;
// The bytes of a BML's header, its records' and the head's, as BmlResource's constructor reads them: whole sectors
// of 2,048 bytes (BmlResource.cpp:623).
inline size_t bml_header_size(size_t members) { return ((members + 1) * bml_record_size + 0x7FF) / 0x800 * 0x800; }

// A BML archive as reader reads it, its records' fields in the given order, for a descriptor's model and motion
// counts: the members one after the other from the header's end, each aligned as the reader steps. For the
// constructor, after a small archive's model whose record gives a texSize, that many bytes of textures follow. The
// constructor reads them only when the model has a texture list, which only the model's own bytes tell; every model
// of a small archive with a texSize is taken to have one. false, with error set, for an archive shorter than its
// header or a member, a compressed member that does not decode to its record's rawSize, or a texSize in an archive
// LoadBmlExec reads.
bool read_bml(const uint8_t* file, size_t size, uint32_t models, uint32_t motions, BmlReader reader, Order order,
              Bml& out, std::string& error);
// The archive the game reads for bml: the header, the records' fields in the given order, with size, rawSize and
// texSize written for the members, and each member, compressed again when the archive is, then its textures, each
// aligned as bml's reader steps. models is the count read_bml was given. false, with error set, for a member too
// large for a record's size, a texture of a motion, of an archive that is not small or of one LoadBmlExec reads, or
// a failed compression.
bool write_bml(const Bml& bml, uint32_t models, Order order, Bytes& out, std::string& error);

// bml.ninja: a BML that BmlResource's constructor reads. bml-sector.ninja: one that LoadBmlExec reads, pl?nj.bml.
// Each member's Ninja chunks that its reader reads are laid out for the host (host_ninja_chunks), and the archive is
// written again with its records' fields in the host's order, as both readers read them natively, and the host's
// sizes. The members' count is the header's big-endian word at byte 4, as the disc's tools wrote it; the game takes
// it from the resource's descriptor (BmlResource.cpp:590-591). A converter refuses an archive its reader would read
// otherwise than the console's: a model whose textures follow it with no texture list among the chunks the reader
// reads, a motion in a compressed archive LoadBmlExec reads (it stores the motion past its motions, :282), or a member
// that no longer fits the buffer its reader reads it into.
sl_result convert_bml_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_bml_sector_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
// The converters' work: the archive the game reads on the host, laid out from the console's file for reader.
bool host_bml(const uint8_t* file, size_t size, BmlReader reader, Bytes& out, std::string& error);
// bml.ninja's and bml-sector.ninja's work, host_bml for the constructor and for LoadBmlExec.
bool host_bml_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error);
bool host_bml_sector_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error);
// The members' count of a BML of at least 8 bytes, the header's big-endian word at byte 4.
uint32_t bml_count(const uint8_t* file);

// ---- Ninja's resources (ninja.cpp) ----

// One chunk of a Ninja resource, laid out for the host.
struct NinjaChunk {
    char tag[4];        // as stored, such as "NJCM"
    size_t console;     // its tag's offset in the console's bytes
    size_t console_end; // the offset just after its POF0 there
    size_t host;        // its tag's offset in the host's bytes
};

struct NinjaChunks {
    Bytes data;                     // the host's chunks, each its tag, its size, its body and its POF0
    std::vector<NinjaChunk> chunks; // in their order
};

// The chunks of a Ninja resource the game reads, from the first, as LoadBinModelSub steps through a member
// (BmlResource.cpp:468-490): each with its POF0, while a chunk starts before bound and fewer than most are read.
// Each body is laid out at the host's sizes with importer/preburst.schema's structures: an NJCM's NJS_OBJECT tree, an
// NJTL's NJS_TEXLIST, an NMDM's NJS_MOTION, with its rows' structure and its keys' sizes from the motion's kind. Each
// chunk list of a model is put in the host's order by the Ninja kit, and each body is written with a POF0 of its
// host slots, which the game's two readers relocate (ScreenSpriteDraw.cpp:326, TextureLoad.cpp:478). false, with
// error set, for a chunk that passes the data, one with no POF0 after it, a tag no converter knows yet, a motion of a
// kind the disc was not found to use, or a body that fails the walk's checks. With NinjaMotions::packed, each NMDM is
// read as its reader samples it with set_motion_packed_rotation, a PackedMotion of NJS_MKEY_F position keys and
// NJS_MKEY_SA angle keys (MotionContext.cpp:151-152), and refused unless it is of type 3, a position and an angle.
enum class NinjaMotions { full, packed };
bool host_ninja_chunks(const uint8_t* data, size_t size, size_t bound, size_t most, NinjaChunks& out,
                       std::string& error, NinjaMotions motions = NinjaMotions::full);

// rel.shape_samples: a character's shape samples, pl?smp.rel, the relocatable data the maker blends a body and a head
// between (TCMCharacter.cpp:505-535). Its root is the sample sets, the body's and then each of the class's heads',
// each 7 NJS_OBJECT trees, read as importer/preburst.schema's NjsChunkObject with their chunk lists put in the host's
// order as host_ninja_chunks puts them, and the file is written in the inline form in the host's order, which the
// game's relocate_data_block_pointers reads (DataBlockRelocation.cpp:8), into a buffer of its size where it is larger
// than the console's (override/load_creation_shape_rel.cpp). false, with error set, for a file read_inline refuses, a
// root of fewer than 2 sets, or a walk that fails its checks.
sl_result convert_shape_samples(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
// The converter's work: the host's file from the console's.
bool host_shape_samples(const uint8_t* file, size_t size, Bytes& out, std::string& error);

// ninja.chunks: a loose Ninja file the game reads whole as a model, such as an in-game player's part pl*.nj, which
// TChCrLoadReq::request_model_loads reads into the character load buffer's slot chunk by chunk (LoadBinModelCallBack,
// BmlResource.cpp:414-450). Every chunk to the file's end is laid out for the host (host_ninja_chunks). false, with
// error set, for an empty file or one host_ninja_chunks refuses, bytes after the last POF0 among them.
sl_result convert_ninja_file(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
// The converter's work: the host's file from the console's.
bool host_ninja_file(const uint8_t* file, size_t size, Bytes& out, std::string& error);

// rel.njs_object: relocatable data whose root is a pointer to an NJS_OBJECT tree, read by create_named_object
// (MallocLoadFilePrc.cpp:1286) and drawn with draw_chunk_object, such as a town NPC's npc_*_data.rel and
// Effect_nt.rel. The tree is read as importer/preburst.schema's NjsChunkObject with its chunk lists put in the host's
// order as host_ninja_chunks puts them, from the root's word, the data's last; the texture list before it
// (leading_texture_list), which no pointer reaches, by a walk of its own over the bytes up to the list's end; and the
// file is written in the inline form in the host's order, the list's part first. Step 17b compiles the tree it lays
// out. false, with error set, for a file read_inline refuses, a root that is not a pointer, a pointer from one part
// into the other, bytes after the root's word, or a walk that fails its checks.
sl_result convert_njs_object(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
// The converter's work: the host's file from the console's.
bool host_njs_object(const uint8_t* file, size_t size, Bytes& out, std::string& error);
// The NJS_TEXLIST the console's tools put before an object file's tree, in its size bytes of data with its slots
// ascending: the first slot whose word points below it at whole NJS_TEXNAMEs that end at the slot, as many as the
// word after it counts, each name a slot. 0 for none (no file holds a list at 0, where its names would be). Nothing
// in the file points at the list: the game draws the objects with a texture list of its own, an NPC's from its GVM
// (TObjNpcHHM00.cpp:37-48), the effect's its own clitical_texture_list (TEffClitical.cpp:31,49).
uint32_t leading_texture_list(const uint8_t* data, uint32_t size, const std::vector<uint64_t>& slots);

// ---- AFS archives (afs.cpp) ----

// afs.ninja: an AFS archive each of whose members is Ninja chunks, each followed by its POF0, read from the member's
// start, such as plZsmpnj.afs, the maker's preview samples, an NJTL and an NJCM a member (TChCrLoadReq.cpp:293-311).
// Each member's chunks are laid out for the host (host_ninja_chunks), and the archive is written again packed, with
// the console's first member's offset and its name table where the console's has it, each record's size the host
// member's. false, with error
// set, for an archive sl_afs_read refuses, members that are not packed, a member host_ninja_chunks refuses, or an
// archive that passes AFS's 32-bit words.
sl_result convert_afs_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
// The converter's work: the host's archive from the console's.
bool host_afs_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error);
// afs-prs.ninja: an AFS archive each of whose members is PRS-compressed Ninja chunks, such as ItemModel.afs, the
// items' models, which ItemModelChunkLoader::on_loaded decompresses and reads with read_ninja_chunk
// (TItemLoad.cpp:456-497). Each member is decompressed, its chunks laid out for the host as afs.ninja's are, and
// compressed again; the archive is written again packed as afs.ninja's is. false, with error set, as afs.ninja, for
// a member that does not decompress, or one whose host sectors pass item_load_compressed_work_buffer's 0x6000 bytes
// (TItemLoad.cpp:311, :346-349).
sl_result convert_afs_prs_ninja(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
// The converter's work: the host's archive from the console's.
bool host_afs_prs_ninja(const uint8_t* file, size_t size, Bytes& out, std::string& error);

// ---- GSL archives (gsl.cpp) ----

// One record of a GSL's header (GslArchiveEntry, pso/system/GslArchive.h) and its member.
struct GslMember {
    uint8_t name[0x20];   // as stored, the bytes after its NUL included
    int32_t decoded_size; // 0, or the size of the PRS stream's decoded bytes (TGStream.cpp:171)
    uint8_t pad_2C[4];
    Bytes data; // file_size bytes from its sector
};

struct Gsl {
    std::vector<GslMember> members; // in the header's order
};

inline constexpr size_t gsl_header_size = 0x3000; // the six sectors open_gsl_archive reads (TGStream.cpp:255)
inline constexpr size_t gsl_sector = 0x800;
inline constexpr size_t gsl_most_members = 254; // a header's records before the one that ends the list
inline constexpr uint32_t gsl_recipe_version = 1;

// A GSL, its records' fields in the given order. false, with error set, for an archive shorter than its header, a
// header whose list does not end where the game looks, or a member outside the archive.
bool read_gsl(const uint8_t* file, size_t size, Order order, Gsl& out, std::string& error);
// The archive the game reads for gsl: the header with a record for each member, its fields in the given order, then
// each member in the header's order from the header's end, each in whole sectors padded with zeros. false, with error
// set, for more members than a header lists or a member too large for a record.
bool write_gsl(const Gsl& gsl, Order order, Bytes& out, std::string& error);
// A member's path for the rules: the archive's disc path, a '/' and its name.
std::string gsl_member_path(const char* archive, const GslMember& member);

// What the package's archive holds of a member, by the first row that matches its path.
enum class MemberFate {
    copied,      // copy, and later rows whose files the boot reads
    converted,   // by its recipe's converter
    unconverted, // left out for want of its converter, which --leave-out-unconverted allows (import.cpp)
    later,       // left out until a later step converts it
    left,        // leave
};
// A member's fate, and for converted and unconverted its converter. false, with error set, for a path no row matches,
// a recipe with no converter, or a written converter that converts no member.
bool decide_member(const std::string& path, MemberFate& fate, const Converter*& converter, std::string& error);

// gsl: an archive whose members are each decided by the rules: each converted by its recipe's host work, copied, or
// left out of the host's archive, which is written in the host's order (write_gsl). The archive's path is the user's
// (ConvertContext::archive), and the entry's version, gsl_version, holds it with every row of the rules and every
// converter's recipe and version, so the cache's key changes with any of them. false, with error set, for an archive
// read_gsl refuses, a member importer/members.txt does not list at its size, a compressed member, or a member its
// converter refuses.
sl_result convert_gsl(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_gsl(const char* archive, const uint8_t* file, size_t size, Bytes& out, std::string& error);
uint32_t gsl_version(const char* archive);

// ---- Converting ----

// An entry's user, for the import to say why its convert failed: the convert sets error when user is not null. The
// cache's key leaves the user out, so nothing a convert writes may depend on it, but for a GSL's path, which its
// entry's version holds (gsl_version).
struct ConvertContext {
    std::string error;
    std::string archive; // gsl: the archive's disc path, which its members' paths begin with
};
// Sets the context's error, when there is one, and returns result.
sl_result convert_failed(void* user, sl_result result, const std::string& error);

// ---- The tables (table.cpp) ----

// table.particle_param: particleentry*.dat, whole ParticleParam records. table.screen_snapshot: screen.bin, the
// first bytes of a ScreenSnapshot.
sl_result convert_particle_table(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_screen_snapshot(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
// table.fog_entry: fogentry.dat, whole FogEntry records, at most the game's fog_entry_count, which the game reads in
// place with no swap (TFogCtrl.cpp:73-76).
constexpr size_t fog_entry_count = 0x80;
sl_result convert_fog_entries(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_fog_entries(const uint8_t* file, size_t size, Bytes& out, std::string& error);

// The scene's tables, which the game reads in place (TScene.cpp:590-680), each a header, records and a tail the game
// never reads, kept as the console's bytes. table.texture_animation: a .tam, segments of 16-bit words up to the word
// -1, each a UV segment of TextureUvAnimation records or a frame segment of a cycle's texture and timer pairs
// (find_uv_animation, load_texture_sequence_frame, TScene.cpp:996-1045); a segment of neither kind ends the readers,
// and its first word is put in the host's order with the bytes after it kept. table.room_visibility: bm.bin and b.bin,
// a RoomVisibilityTable, its tag, its count, its RoomVisibilityEntry records and the 16-bit section ids they index
// (update_room_visibility_from_camera, TScene.cpp:1737-1775). table.material_info: i.bin and im.bin, a
// SceneMaterialInfoFile, its tag, its count and its SceneMaterialInfo records (find_material_entry_by_id,
// TScene.cpp:1114-1125). false, with error set, for a table that runs past its file.
sl_result convert_texture_animation(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_room_visibility(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_material_info(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_texture_animation(const uint8_t* file, size_t size, Bytes& out, std::string& error);
bool host_room_visibility(const uint8_t* file, size_t size, Bytes& out, std::string& error);
bool host_material_info(const uint8_t* file, size_t size, Bytes& out, std::string& error);

// ---- The scene (ninja.cpp) ----

// rel.scene: a floor's n.rel, inline relocatable data whose root is a SceneMaterialRoot of format "fmt1"
// (load_scene_rel_file, TScene.cpp:527-567), read as importer/walk_roots.h's SceneMaterialFile with its tag kept as
// bytes: its sections, their static and animated objects, each object's node tree of Ginja models, UVs and cycle, each
// animated object's motion, and the texture list, laid out at the host's sizes and written in the host's order. Each
// model's vertex data and display lists are kept in the console's order, GX's streams. false, with error set, for a
// file read_inline refuses, a root of another format, an object with an indirect record (flag 0x200), which no
// converted scene holds yet, a motion of a kind other than 3 and 7 or whose inp_fn does not match its type, or a walk
// that fails its checks.
sl_result convert_scene(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_scene(const uint8_t* file, size_t size, Bytes& out, std::string& error);

// ---- The players' and the NPCs' motions (ninja.cpp, rlc.cpp) ----

// A motion list: inline relocatable data whose root points to BmlMotionEntry records that run up to the root's word,
// each with its NJS_MOTION of type 3, read as importer/preburst.schema's PackedMotion names its rows, with the packed
// angle keys the game samples these motions by, laid out at the host's sizes and written in the host's order. A chunk
// of PlyMotionData.rlc holds one entry, which load_action_motion_pairs reads (PlayerActionProvider.cpp:94-97);
// PlyMotionNpcTown.cpt the town NPCs' list (TObjNpcBase.cpp:493). false, with error set, for a file read_inline
// refuses, a root that does not point at whole entries before it, an entry with a pointer in its number or without a
// motion, a motion of another kind, or a walk that fails its checks.
bool host_motion_list(const uint8_t* file, size_t size, Bytes& out, std::string& error);

// One record of an RLC's directory (RlcDirectoryEntry, pso/system/RlcArchive.h) and its chunk.
struct RlcChunk {
    Bytes data; // the directory's size bytes at its offset
};

// An RLC archive, as RlcArchive reads it (RlcArchive.cpp:11-56): a header of 32 bytes, its chunk count at 0x10 and
// its directory's offset at 0x14, then the directory, an offset and a size for each chunk, all big-endian on every
// host, read byte by byte.
struct Rlc {
    uint8_t head[0x20];           // the header as stored; write_rlc writes the count and the directory's offset
    std::vector<RlcChunk> chunks; // in the directory's order
};

inline constexpr size_t rlc_header_size = 0x20;
inline constexpr size_t rlc_entry_size = 8;
inline constexpr size_t rlc_alignment = 32; // each chunk's offset, which read_player_motion reads from ARAM

// An RLC. false, with error set, for an archive shorter than its header or its directory, a directory before the
// header's end, or a chunk outside the archive, inside the directory or before the chunk listed before it.
bool read_rlc(const uint8_t* file, size_t size, Rlc& out, std::string& error);
// The archive the game reads for rlc: the header, the directory after it, then each chunk in its order on 32 bytes,
// zeros between, and the file padded to 32 bytes, as the disc's is. false, with error set, for an archive that passes
// the directory's 32-bit words.
bool write_rlc(const Rlc& rlc, Bytes& out, std::string& error);

// The bytes of a motion cell, into which PlayerActionProvider::load_motion decodes a chunk (get_cell_address,
// GamePlayerActionProvider.cpp:2650, LobbyPlayerActionProvider.cpp:209), and the most QuestDownloadFile::decrypt
// decodes (PlayerActionProvider.cpp:67; MallocLoadFilePrc.cpp:1170-1182).
inline constexpr size_t motion_cell_size = 0x4000;

// rlc.motion_list: PlyMotionData.rlc, each chunk an enciphered motion list (host_motion_list) of one entry, which is
// deciphered, laid out for the host and enciphered again with its seed, the header in the host's order as
// QuestDownloadFile reads it. false, with error set, for an archive read_rlc refuses, a chunk that does not decipher
// or whose list host_motion_list refuses, or a host list larger than a motion cell. cpt.motion_list:
// PlyMotionNpcTown.cpt, one enciphered motion list, which load_encrypted_archive_data decodes into a buffer of its
// header's size (MallocLoadFilePrc.cpp:1257).
sl_result convert_rlc_motions(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_rlc_motions(const uint8_t* file, size_t size, Bytes& out, std::string& error);
sl_result convert_cpt_motions(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_cpt_motions(const uint8_t* file, size_t size, Bytes& out, std::string& error);

// ---- The relocatable trees (walk.cpp) ----

// Each lays its file's tree out at the host's sizes with sonarlib's schema walker and writes it in the game's form in
// the host's order. cpt.player_level_table: PlyLevelTbl.cpt, enciphered inline data, enciphered again with its seed.
// text.pr2 and text.pr3: a text pair, inputs[0] the .pr2 and inputs[1] the .pr3, which give the host's data and its
// split table, each enciphered with its file's seed. prs-rel.draw_line_group: AdDrawLineTask.prs, PRS-compressed
// inline data, compressed again. cpt.chat_sensor_table: ChatSensor.prs, enciphered inline data as a .cpt is, under a
// .prs name, whose root is the chat sensors' ChatSensorTable (TOChatSensor.cpp:79), enciphered again with its seed.
sl_result convert_player_level_table(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_chat_sensor(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_chat_sensor(const uint8_t* file, size_t size, Bytes& out, std::string& error);
// cpt.word_select_jp, cpt.word_select_us, cpt.word_select_defr and cpt.word_select_es: a ws_data_<language>.bin,
// enciphered inline data, whose root is its language's word select data (TWindowDD_WordSelect.cpp:1497-1569): the
// Japanese file's four tables, the US file's WordSelectDataUS, the German and French files' WordSelectDataEU without
// its Spanish table, and the Spanish file's WordSelectDataEU whole; enciphered again with its seed.
enum class WordSelectLanguage { jp, us, de_fr, es };
sl_result convert_word_select_jp(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_word_select_us(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_word_select_defr(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_word_select_es(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_word_select(WordSelectLanguage language, const uint8_t* file, size_t size, Bytes& out, std::string& error);
sl_result convert_text_data(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_text_table(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
sl_result convert_draw_line_groups(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
// rel.collision: a floor's c.rel, inline data whose root points to its CsnGroup rows up to the one whose model is NULL
// (load_scene_data, TScene.cpp:490-525; TMapCsnCtrl.cpp:48-54), each with its CsnModel's vertices and faces.
sl_result convert_collision(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_collision(const uint8_t* file, size_t size, Bytes& out, std::string& error);
// rel.set_data_table: a SetDataTable*.rel, inline data whose root is the MapSetModule of a drop mode's areas
// (update_drop_item, FloorWaveEvents.cpp:252-269), each area's layouts and each layout's set file names.
sl_result convert_set_data_table(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_set_data_table(const uint8_t* file, size_t size, Bytes& out, std::string& error);
// prs-rel.item_pmt: ItemPMT.prs, PRS-compressed inline data whose root is ItemPmt (load_item_pmt,
// item_pmt.cpp:506-511), and prs-rel.mag_edit: ItemMagEdit.prs, whose root is MagEditData (TItemMag::load_data_files,
// TItemMag.cpp:438), each compressed again. The copy leaves out the bytes before the lowest object a pointer or the
// root reaches, which no reader reaches. false, with error set, when the copy or its compressed form takes more bytes
// than RelocatedFile is given for it, 0x10000 and 0x1000.
sl_result convert_item_pmt(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_item_pmt(const uint8_t* file, size_t size, Bytes& out, std::string& error);
sl_result convert_mag_edit(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_mag_edit(const uint8_t* file, size_t size, Bytes& out, std::string& error);
// rel.item_drop: an ItemPT*.rel of itempt.gsl, inline data whose root is ItemDropTable, and rel.item_rare_drop: an
// ItemRT*.rel of itemrt.gsl, whose root is ItemDropRareTable (TItemDrop::load_drop_tables, TItemDrop.cpp:326-339).
// false, with error set, when the copy takes more than the 0xC00 bytes of its buffer (TItemDrop.cpp:884-885).
sl_result convert_item_drop(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_item_drop(const uint8_t* file, size_t size, Bytes& out, std::string& error);
sl_result convert_item_rare_drop(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);
bool host_item_rare_drop(const uint8_t* file, size_t size, Bytes& out, std::string& error);

// ---- The integrity record (integrity.cpp) ----

// One row of the game's file_integrity_table (ui/frontend/OpeningMovie.cpp:35).
struct IntegrityFile {
    const char* file;
    uint32_t size;
    uint32_t crc;
};
inline constexpr size_t integrity_file_count = 11;
// The importer's copy of the game's table, in its order.
extern const IntegrityFile integrity_files[integrity_file_count];
// The largest file verify_game_file_integrity reads and checks the CRC-32 of.
inline constexpr uint32_t integrity_crc_limit = 1000000;
// The CRC-32 verify_game_file_integrity computes: MSB first, polynomial 0x04C11DB7, from 0xFFFFFFFF, inverted.
uint32_t integrity_crc(const uint8_t* data, size_t size);
// The record's path in the package.
inline constexpr char integrity_path[] = "preburst/integrity.txt";
// The record, from the files the table checks the CRC of, in its order; inputs[i] and sizes[i] are the i-th.
sl_result convert_integrity(void* user, const void* const* inputs, const size_t* sizes, sl_import_output* out);

// ---- The import (import.cpp) ----

struct Options {
    const char* source = nullptr;
    const char* package = nullptr;
    const char* cache = nullptr;
    // Leaves out of the package each file whose converter is not written yet, instead of failing on it.
    bool leave_out_unconverted = false;
    // Prints each file with its row.
    bool list = false;
    FILE* log = stderr;
};

struct Result {
    bool ok = false;
    sl_import_stats stats{};
    uint32_t copied = 0;      // copies, sys/boot.bin and the boot's later files included
    uint32_t left_later = 0;  // later files left out of the package
    uint32_t left = 0;        // leave files
    uint32_t unconverted = 0; // files left out for want of their converter
    // The members of the archives converted member by member, by their fates (MemberFate).
    uint32_t members_converted = 0;
    uint32_t members_copied = 0;
    uint32_t members_later = 0;
    uint32_t members_left = 0;
    uint32_t members_unconverted = 0;
};

// Imports options.source into options.package. Prints what it does, and why it fails, to options.log.
Result run_import(const Options& options);

} // namespace preburst_import

#endif
