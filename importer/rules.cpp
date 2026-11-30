// SPDX-License-Identifier: GPL-3.0-or-later
// The rules: one ordered table that decides, for each file of the disc, what the package holds of it. The first row
// whose pattern matches a file decides; a file no row matches fails the import (import.cpp), and the rules test
// (tests/import_test.cpp) checks every file of the release (importer/disc.txt) against them.
#include "preburst_import.hpp"

#include <cstring>

namespace preburst_import {

namespace {

constexpr Kind convert = Kind::convert, copy = Kind::copy, later = Kind::later, leave = Kind::leave;

// The relocatable files no code names. judgemes*, ShopMes*, QtOff*, PlyMotionNpcTown.rel and technic.rel: 79 of the
// disc's 148 .rel files at its root. None of their names is among the strings of the game's executable
// (files/PsoV3.dol, whose bytes the boot program loads), in any case, and nor are the stems judgemes, shopmes and
// qtoff; the executable's only format that ends in ".rel" is "%s%s%s%s%1d.rel" (pso/item/TItemDrop.cpp:91), whose
// names are the item drop tables', and its other ".rel" strings are the scene suffixes "n.rel", "c.rel", "r.rel" and
// "nm.rel", which end the map files' names, none of them these. No source of the decompilation names them either.
// PlyMotionNpcTown is read as PlyMotionNpcTown.cpt (pso/npc/TObjNpcBase.cpp:493), not as .rel; the stem technic
// names technic.gvm (pso/technique/TTecCtrl.cpp:172) and the sound bank technic.proj, .pool, .sdir and .samp
// (pso/audio/SoundControlState.cpp:19-22), never technic.rel. The other 69 .rel files are named, and the rows below
// decide them.
// symbolchatcolli.prs, at the disc's root and in Pioneer 2's archive.
constexpr const char* symbol_chat_colli =
    "the symbol chat collision's 24 presets, PRS-compressed: 0x58 bytes each with no pointers, laid out alike on the "
    "host, their words little-endian as bswap_entry reads them (TOSymbolchatColli.cpp:144-159, "
    "SymbolChatPreset.cpp:248-261)";

// A scene that holds objects no pointer from its root reaches (the rows below).
constexpr const char* orphan_scene =
    "a map's scene that holds objects no pointer from its root reaches, which the game never reads and the walk "
    "refuses: left until step 16d's open decision on such bytes";

// A BML archive that holds a shape motion, whose keys move the model's vertices and normals (NSSM, drawn by
// draw_chunk_model_with_shape_motion: TOKurage.cpp:298, TODoorVoShip.cpp:74, TObjEneSlimeOne.cpp:99-108).
constexpr const char* nssm_motion =
    "a BML archive one of whose motions is a shape motion (NSSM), whose vertex and normal keys neither BML recipe "
    "walks: left for the step that converts shape motions";

// A BML archive whose motions mix 16-byte angle keys, packed ones and quaternions under one reader, which neither BML
// recipe takes whole. The text is short enough for a member's record, which names its row before it
// (left_by_rule).
constexpr const char* mixed_motion =
    "the dolphin's models and motions (TObjPathObj.cpp:43), a BML archive whose motions mix 16-byte angle keys, "
    "packed ones and quaternions: left for the step that reads each by its key size";

// The lobby's archives, online only (pso-16.md's E11).
constexpr const char* lobby_bml =
    "the online lobby's models and motions, a BML archive the lobby's objects read (TObjLobbyMain.cpp:64, "
    "TObjButterflyLobby.cpp:26, TObjFish.cpp:445, LobbyGoGoBall.cpp:83-87): left for the step that converts the lobby "
    "(E11)";

// The BML archives at the disc's root no code names.
constexpr const char* unnamed_bml =
    "never read: no string of the game's executable and no source of the decompilation names it";

const std::vector<Rule> table = {
    // The system areas. The SDK kit's DVD gives the disc's ID from the header's first 32 bytes (sonarlib's
    // kits/dolphin_sdk/src/dvd.c), so the package keeps it; the console's own boot reads the rest.
    {"sys/boot.bin", copy, nullptr, 0, false, 13, "the disc's header, from which the SDK's DVD gives the disc's ID"},
    {"sys/*", leave, nullptr, 0, false, 13,
     "read only by the console's boot: the boot program, the apploader, bi2.bin and the file table"},
    // The web browser's files: browser/ is read only by the browser, iwanaga.dol, a program of its own.
    {"browser/**", leave, nullptr, 0, false, 13, "read only by the web browser, iwanaga.dol, which is native code"},
    // The files the boot and the title read whose layout the host's types change: each converted by its recipe.
    {"Effect_nt.rel", convert, "rel.njs_object", 0, false, 13, "the boot's effect models, relocatable Ninja objects"},
    {"PlyLevelTbl.cpt", convert, "cpt.player_level_table", 0, false, 13,
     "the player level table, enciphered relocatable data"},
    {"Text*.pr2", convert, "text.pr2", 0, false, 13, "a language's text, enciphered, its pointers in the .pr3"},
    {"Text*.pr3", convert, "text.pr3", 0, false, 13, "the pointer table of a language's .pr2, enciphered"},
    {"AdDrawLineTask.prs", convert, "prs-rel.draw_line_group", 0, false, 13,
     "the title's line groups, compressed relocatable data"},
    // The character maker's archives (step 16a).
    {"CharaMakingMot.bml", convert, "bml.ninja", 0, false, 16, "the character maker's motions, a BML archive"},
    {"pl?nj.bml", convert, "bml-sector.ninja", 0, false, 16,
     "a class's models in the maker, a BML archive LoadBmlExec reads (TCMCharacter.cpp:94-203)"},
    {"pl?smp.rel", convert, "rel.shape_samples", 0, false, 16,
     "a class's shape samples, which the maker blends its body and head between, relocatable Ninja objects "
     "(TCMCharacter.cpp:465-535)"},
    {"plZsmpnj.afs", convert, "afs.ninja", 0, false, 16,
     "the maker's preview samples, an AFS archive of an NJTL and an NJCM a member, its partition loaded at the boot "
     "(TCharaMaking.cpp:567) and its members read by TChCrLoadAfs (TChCrLoadReq.cpp:274-311)"},
    {"symbolchat.dat", copy, nullptr, 0, false, 16,
     "the symbol chat's 12 presets, read at the boot: 0x58 bytes each with no pointers, laid out alike on the host, "
     "their words little-endian as the game's bswap_32 and bswap_16 read them (SymbolChatPreset.cpp:215-232)"},
    {"particleentry*.dat", convert, "table.particle_param", 0, false, 13, "particle parameters, ParticleParam records"},
    {"screen.bin", convert, "table.screen_snapshot", 0, false, 13, "the boss's tunnel picture, a ScreenSnapshot"},
    // The areas' archives (steps 16b to 16d). A GSL's members are each decided by these rows too, by the archive's
    // path, a '/' and the member's name (gsl.cpp); a member no row decides is left for a later step, as a file is.
    {"gsl_set_*.gsl", convert, "gsl", 0, false, 16,
     "the floors' set files, an archive each of the objects', the enemies' and the events' (MapSetData.cpp:940-948, "
     "AreaEventSet.cpp:324)"},
    {"gsl_set_*.gsl/*", copy, nullptr, 0, false, 16,
     "a floor's set rows, which the game's readers step from the console's rows into the host's (step 16b's E3)"},
    {"gsl_*.gsl", convert, "gsl", 0, false, 16,
     "an area's archive: its NPCs', enemies' and objects' models, their textures and the area's dialogue scripts, "
     "named by the area tables of either episode, normal, ultimate and the multi-player jungle and seabed "
     "(TGStream.cpp:22-74, area_gsl_filename_table and its three siblings)"},
    {"gsl_*.gsl/bm_fs_obj_kurage.bml", later, nullptr, 16, false, 16, nssm_motion},
    {"gsl_*.gsl/bm4_ps_ma_body.bml", later, nullptr, 16, false, 16, nssm_motion},
    {"gsl_*.gsl/bm_obj_seabed_dolphin.bml", later, nullptr, 16, false, 16, mixed_motion},
    {"gsl_*.gsl/bm_ene_*.bml", convert, "bml-packed.ninja", 0, false, 16,
     "an enemy's models and motions, a BML archive whose motions TObjMotion::draw samples with packed rotation "
     "(TObjMotion.cpp:261-262): their angle keys are NJS_MKEY_SA, 8 bytes a key"},
    {"gsl_*.gsl/bm7_s_paa_body.bml", convert, "bml-packed.ninja", 0, false, 16,
     "Pan Arms' models and motions, an enemy's BML archive by another name (TObjEnePanarms.cpp:94), its motions "
     "sampled with packed rotation as every enemy's"},
    {"gsl_*.gsl/bm_sakana_obj_*.bml", convert, "bml-packed.ninja", 0, false, 16,
     "a school of fish's models and motions, a BML archive whose motions TObjFish samples with packed rotation "
     "(TObjFish.cpp:75-103 and 178)"},
    {"gsl_*.gsl/*.bml", convert, "bml.ninja", 0, false, 16,
     "an NPC's or an object's models and motions, a BML archive whose models are Ninja or Ginja chunks and whose "
     "motions' keys are 16 bytes a key, are quaternions, or hold no angle keys"},
    {"gsl_*.gsl/npc_*_data.rel", convert, "rel.njs_object", 0, false, 16, "an NPC's model, relocatable Ninja objects"},
    {"gsl_*.gsl/map_*.bin", copy, nullptr, 0, false, 16,
     "the area's dialogue scripts, read as the quest VM's bytes (AreaDialogueScripts.cpp:3-16)"},
    {"gsl_*.gsl/ChatSensor.prs", convert, "cpt.chat_sensor_table", 0, false, 16,
     "the chat sensors' table, enciphered relocatable data (TOChatSensor.cpp:79)"},
    {"gsl_*.gsl/PlyMotionNpcTown.cpt", convert, "cpt.motion_list", 0, false, 16,
     "the NPCs' motions an area's archive carries, enciphered relocatable data (TObjNpcBase.cpp:493)"},
    {"gsl_*.gsl/symbolchatcolli.prs", copy, nullptr, 0, false, 16, symbol_chat_colli},
    {"bm_obj_city_board_*.bml", convert, "bml.ninja", 0, false, 16,
     "the town's notice board and its pillar, a BML archive of Ninja chunks, the season's own or the normal one "
     "(load_city_season_resources, CitySeasonResources.cpp:248-262)"},
    {"bm_ply_lock_on_cursor.bml", convert, "bml.ninja", 0, false, 16,
     "the cursors the players lock on with, a BML archive of three Ninja models, read by init_player_shared "
     "(load_target_cursor_models, TMainCursor.cpp:84-90 and 230-241)"},
    {"obj_f_enemy.bml", convert, "bml.ninja", 0, false, 16, "the field's enemy-side objects' models, a BML archive"},
    {"item.bml", convert, "bml.ninja", 0, false, 16,
     "the items' boxes, the gun's bullet and the armour's scan, a BML archive of Ginja models and one motion "
     "(TItemLoad.cpp:26-32), which the scan on entering a field draws (TItemEffArmor.cpp:58, 111)"},
    {"bm_tec_regurar.bml", convert, "bml.ninja", 0, false, 16, "the techniques' models, a BML archive"},
    {"bm_technic.bml", convert, "bml.ninja", 0, false, 16, "the techniques' models, a BML archive"},
    {"pm_mdl.bml", convert, "bml-packed.ninja", 0, false, 16,
     "the photon blasts' models and motions, a BML archive whose motions every reader samples with packed rotation "
     "(TPhotonFarlla.cpp:204, TPhotonMagicSquare.cpp:43)"},
    // The other BML archives at the disc's root (step 16d), each read by the name its reader's resource descriptor
    // gives (BmlResource.cpp), and decided by its motions' keys as the archives' members above are.
    {"bm_obj_lobby_*.bml", later, nullptr, 16, false, 16, lobby_bml},
    {"bm_butterfly_lobby.bml", later, nullptr, 16, false, 16, lobby_bml},
    {"bm_sakana_obj_lobby.bml", later, nullptr, 16, false, 16, lobby_bml},
    {"biri_ball.bml", later, nullptr, 16, false, 16, lobby_bml},
    {"bm_o_door_vo_ship.bml", later, nullptr, 16, false, 16, nssm_motion},
    {"bm_fs_obj_kurage.bml", later, nullptr, 16, false, 16, nssm_motion},
    {"bm_obj_seabed_dolphin.bml", later, nullptr, 16, false, 16, mixed_motion},
    {"ad_f_moyouring.bml", leave, nullptr, 0, false, 16, unnamed_bml},
    {"bm_eff_freeze.bml", leave, nullptr, 0, false, 16, unnamed_bml},
    {"bm_gee_needle_body.bml", leave, nullptr, 0, false, 16, unnamed_bml},
    {"bm_sakana_obj.bml", leave, nullptr, 0, false, 16, unnamed_bml},
    {"fe_obj_hira_kage.bml", leave, nullptr, 0, false, 16, unnamed_bml},
    {"rico_body.bml", leave, nullptr, 0, false, 16, unnamed_bml},
    {"bm_ene_*.bml", convert, "bml-packed.ninja", 0, false, 16,
     "an enemy's models and motions, a BML archive whose motions TObjMotion::draw samples with packed rotation "
     "(TObjMotion.cpp:261-262): their angle keys are NJS_MKEY_SA, 8 bytes a key"},
    {"bm_boss*.bml", convert, "bml-packed.ninja", 0, false, 16,
     "a boss's models and motions, a BML archive whose motions are sampled with packed rotation as an enemy's"},
    {"bm_obj_boss7_common.bml", convert, "bml-packed.ninja", 0, false, 16,
     "the parts Barba Ray's fight shares, a BML archive whose motions are sampled with packed rotation as an "
     "enemy's (Boss7CommonResource.cpp:45-51)"},
    {"boss06_plotfalz_dat.bml", convert, "bml-packed.ninja", 0, false, 16,
     "Olga Flow's models and motions, a BML archive whose motions are sampled with packed rotation as an enemy's "
     "(TBoss6PlotFalz.cpp:210)"},
    {"darkfalz_dat.bml", convert, "bml-packed.ninja", 0, false, 16,
     "Dark Falz's models and motions, a BML archive whose motions are sampled with packed rotation as an enemy's "
     "(TBoss4DarkFalz.cpp:177)"},
    {"bm_eff_ice.bml", convert, "bml-packed.ninja", 0, false, 16,
     "the ice a frozen enemy wears, a BML archive whose one motion is sampled with packed rotation as the enemy's "
     "(TObjFreezeShell.cpp:41)"},
    {"*.bml", convert, "bml.ninja", 0, false, 16,
     "an object's, an effect's or a player's models and motions, a BML archive whose models are Ninja or Ginja "
     "chunks and whose motions' keys are 16 bytes a key, are quaternions, or hold no angle keys"},
    {"map_*d.dat", copy, nullptr, 0, false, 16,
     "a room's decoration rows, which load_map_decoration_rows steps from the console's rows into the host's "
     "(TSetManager.cpp:1223-1257, step 16b's E3)"},
    {"SetDataTable*.rel", convert, "rel.set_data_table", 0, false, 16,
     "a drop mode's set file names by area and layout, relocatable MapSetModule data (update_drop_item, "
     "FloorWaveEvents.cpp:252-269)"},
    // The lobby's scene files, online only: left for the step that lays out the lobby against its fixed buffers
    // (pso-16.md's E11, TScene.cpp:490-670).
    {"Scene/map_lobby_*.rel", later, nullptr, 16, false, 16,
     "the online lobby's scene and collision, read into the lobby's fixed buffers (E11, TScene.cpp:490-670)"},
    {"Scene/map_soccer*.rel", later, nullptr, 16, false, 16,
     "the online lobby's soccer field's scene and collision, read into the lobby's fixed buffers (E11, "
     "TScene.cpp:490-670)"},
    // The scenes that hold objects no pointer from their root reaches, as whole trees of nodes, models, vertex arrays,
    // draw records and display lists: the game reads a scene only from its root (TScene.cpp:200-340,1057-1100), and
    // the walk, which lays out what the root reaches, refuses bytes it does not reach. Whether the import leaves such
    // bytes out, and how, is a decision open in step 16d's report; until then these maps are not converted. Every
    // scene of these families holds such objects; the rest of Episode II's jungle and battle maps by name.
    {"Scene/map_cave*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_acave*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_machine*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_machine*nm.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_amachine*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_amachine*nm.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_ancient*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_aancient*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_darkfalz00n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_ruins*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_space*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_seabed*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_seabed*nm.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_jungle*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_jungle01_00nm.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_vs01_01n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_vs01_02n.rel", later, nullptr, 16, false, 16, orphan_scene},
    {"Scene/map_vs02_*n.rel", later, nullptr, 16, false, 16, orphan_scene},
    // The ship's boss room's other files, map_boss01sw*: no code names them. The game reads a floor's scene files by
    // the names of floor_map_registry and the boss rooms' tables, none of which is boss01sw; its n.rel's tag is no
    // format the game knows (scene_format_dispatch_tables, TScene.cpp:61-65) and its c.rel's groups overlap.
    {"Scene/map_boss01sw*", leave, nullptr, 0, false, 16,
     "a boss room's scene files no code names, whose scene is of no format the game knows"},
    // Every other map's scene files, by the floor's map name and its suffix (load_scene_data, load_scene_rel_file,
    // TScene.cpp:490-585; the sky's, TSceneSora::load_sky_resources, TSceneSora.cpp:108-160), in both episodes, the
    // Ultimate maps (map_a*) and the battle maps (map_vs*) (steps 16b, 16c and 16d).
    {"Scene/map_*nm.rel", convert, "rel.scene", 0, false, 16,
     "a map's scene for one view, relocatable data of the scene's format, which load_scene_rel_file reads in place of "
     "the n.rel when the screen is not split (TScene.cpp:527-567)"},
    {"Scene/map_*n.rel", convert, "rel.scene", 0, false, 16,
     "a map's scene, relocatable data of format fmt1 or fmt2 (load_scene_rel_file, TScene.cpp:527-567)"},
    {"Scene/map_*c.rel", convert, "rel.collision", 0, false, 16,
     "a map's collision, relocatable CsnGroup rows (load_scene_data, TScene.cpp:490-524)"},
    {"Scene/map_*r.rel", convert, "rel.radar", 0, false, 16,
     "a map's radar map, a relocatable RadarRegionMap of regions and their Ginja models (load_map_resources, "
     "TRaderMapCore.cpp:215-237)"},
    {"Scene/map_*t.rel", convert, "rel.texture_wave", 0, false, 16,
     "a map's texture waves, relocatable TextureWaveEntry records, each a GVR and its displacement map "
     "(load_supplementary_t_rel, TScene.cpp:571-585)"},
    {"Scene/map_*s.gj", convert, "ninja.chunks", 0, false, 16,
     "a map's sky, Ginja chunks read by init_bin_model_request (TSceneSora::load_sky_resources, "
     "TSceneSora.cpp:108-160)"},
    {"Scene/map_*s.njm", convert, "ninja.chunks", 0, false, 16,
     "a map's sky's motion, a Ninja motion of type 3 whose keys are 16 bytes a key, read with its sky by "
     "init_bin_model_request and drawn by draw_ginja_model_with_motion with no packed rotation "
     "(TSceneSora.cpp:43-56,108-160, ModelDrawContext.cpp:31-41)"},
    {"CommonCam.rel", convert, "rel.camera_bank", 0, false, 16,
     "the field's camera bank, relocatable camera motions of a CameraBankDirectory (load_camera_banks, "
     "TCameraScripted.cpp:127-155)"},
    {"Scene/*.tam", convert, "table.texture_animation", 0, false, 16,
     "a scene's texture animations, UV scrolls and frame cycles (TScene.cpp:997-1045)"},
    {"Scene/*bm.bin", convert, "table.room_visibility", 0, false, 16,
     "a scene's rooms seen from each room, a RoomVisibilityTable (TScene.cpp:1737)"},
    {"Scene/*b.bin", convert, "table.room_visibility", 0, false, 16,
     "a scene's rooms seen from each room, a RoomVisibilityTable (TScene.cpp:1737)"},
    {"Scene/*im.bin", convert, "table.material_info", 0, false, 16,
     "a scene's materials' indirect effects, a SceneMaterialInfoFile (TScene.cpp:1114)"},
    {"Scene/*i.bin", convert, "table.material_info", 0, false, 16,
     "a scene's materials' indirect effects, a SceneMaterialInfoFile (TScene.cpp:1114)"},
    {"PlyMotionData.rlc", convert, "rlc.motion_list", 0, false, 16,
     "the players' motions, an RLC archive of enciphered motion lists, uploaded whole to ARAM at the boot and decoded "
     "a chunk at a time into a motion cell (TWindowSnapShot.cpp:28-36, PlayerActionProvider.cpp:54-99)"},
    {"PlyMotionNpcTown.cpt", convert, "cpt.motion_list", 0, false, 16,
     "the town NPCs' motions, an enciphered motion list (TObjNpcBase.cpp:493)"},
    {"pl*.nj", convert, "ninja.chunks", 0, false, 16,
     "a player's part, a body, cap, hair or head, Ninja chunks read into a character's load slot "
     "(TChCrLoadReq::request_model_loads, TChCrLoadReq.cpp:192-240)"},
    // The items' tables, models and textures.
    {"ItemPMT.prs", convert, "prs-rel.item_pmt", 0, false, 16,
     "the item parameter table, PRS-compressed relocatable data whose root is ItemPmt (load_item_pmt, "
     "item_pmt.cpp:506-511)"},
    {"ItemMagEdit.prs", convert, "prs-rel.mag_edit", 0, false, 16,
     "the mags' motion, oscillation and color tables, PRS-compressed relocatable data whose root is MagEditData "
     "(TItemMag::load_data_files, TItemMag.cpp:438)"},
    {"ItemMagMotion.dat", copy, nullptr, 0, false, 16,
     "the mags' 90 follow motions, read with the game's resources: 0x64 bytes each with no pointers, laid out alike "
     "on the host, their words little-endian as the game's bswap_32 reads them (TItemMag::load_data_files, "
     "TItemMag.cpp:415-436)"},
    {"ItemShieldEntry.dat", copy, nullptr, 0, false, 16,
     "the shields' 50 block effects, read with the game's resources: 0x2C bytes each with no pointers, laid out alike "
     "on the host, their words little-endian as the game's bswap_32 reads them (TItemProShield::load_data, "
     "TItemProShield.cpp:41-63)"},
    {"itempt.gsl/ItemPT*.rel", convert, "rel.item_drop", 0, false, 16,
     "a section ID's and difficulty's drop table, relocatable data whose root is ItemDropTable "
     "(TItemDrop.cpp:329-340)"},
    {"itemrt.gsl/ItemRT*.rel", convert, "rel.item_rare_drop", 0, false, 16,
     "a section ID's and difficulty's rare drops, relocatable data whose root is ItemDropRareTable "
     "(TItemDrop.cpp:329-340)"},
    {"itempt.gsl", convert, "gsl", 0, false, 16, "the drop tables, an archive (TItemDrop.cpp:331)"},
    {"itemrt.gsl", convert, "gsl", 0, false, 16, "the rare drop tables, an archive (TItemDrop.cpp:335)"},
    // Pioneer 2's counters (the items step): the shops' stock tables, the tekker's rules and the counters' text, each
    // loaded whole by create_named_object and relocated where it lies (MallocLoadFilePrc.cpp:1287-1301).
    {"WeaponRandom*.rel", convert, "rel.weapon_random", 0, false, 16,
     "a difficulty's weapon shop stock, relocatable data whose root is ShopWeaponRandomTables "
     "(load_weapon_random_tables, ShopWeaponStock.cpp:564-576)"},
    {"ArmorRandom.rel", convert, "rel.armor_random", 0, false, 16,
     "the armor shop's stock, relocatable data whose root is ArmorRandomTables (load_armor_random_table, "
     "ShopArmorStock.cpp:370)"},
    {"ToolRandom.rel", convert, "rel.tool_random", 0, false, 16,
     "the item shop's stock, relocatable data whose root is ShopToolRandomTables (load_tool_random_rel, "
     "ShopToolStock.cpp:377)"},
    {"JudgeItem.rel", convert, "rel.judge_item", 0, false, 16,
     "the tekker's rules, relocatable data whose root is ItemAppraisalRules (load_judge_item, JudgeItem.cpp:183)"},
    {"TextShop*.rel", convert, "rel.text_shop", 0, false, 16,
     "a language's counter text, relocatable data whose root points to its groups of strings "
     "(create_named_lobby_object, CounterTextLookup.cpp:62)"},
    {"ItemModel.afs", convert, "afs-prs.ninja", 0, false, 16,
     "the items' models, an AFS of PRS-compressed Ninja and Ginja chunks (ItemModelChunkLoader::on_loaded, "
     "TItemLoad.cpp:456-497)"},
    {"ItemTexture.afs", copy, nullptr, 0, false, 16,
     "the items' textures, an AFS of PRS-compressed GVM archives (ItemTextureArchiveLoader, TItemLoad.cpp:425-436)"},
    {"ItemKT.afs", copy, nullptr, 0, false, 16,
     "the items' icons, an AFS of PRS-compressed GVM archives (TItemTexLoad.cpp:19-58)"},
    // Compressed data that is not textures, and the tables the town reads, by their readers (step 16b).
    {"ChatSensor.prs", convert, "cpt.chat_sensor_table", 0, false, 16,
     "the chat sensors' table, enciphered relocatable data (TOChatSensor.cpp:79)"},
    {"ws_data_jp.bin", convert, "cpt.word_select_jp", 0, false, 16,
     "the Japanese word select data, enciphered relocatable data (TWindowDD_WordSelect.cpp:1506)"},
    {"ws_data_us.bin", convert, "cpt.word_select_us", 0, false, 16,
     "the US word select data, enciphered relocatable data (TWindowDD_WordSelect.cpp:1516)"},
    {"ws_data_de.bin", convert, "cpt.word_select_defr", 0, false, 16,
     "the German word select data, enciphered relocatable data (TWindowDD_WordSelect.cpp:1543)"},
    {"ws_data_fr.bin", convert, "cpt.word_select_defr", 0, false, 16,
     "the French word select data, enciphered relocatable data (TWindowDD_WordSelect.cpp:1556)"},
    {"ws_data_es.bin", convert, "cpt.word_select_es", 0, false, 16,
     "the Spanish word select data, enciphered relocatable data (TWindowDD_WordSelect.cpp:1529)"},
    {"symbolchatcolli.prs", copy, nullptr, 0, false, 16, symbol_chat_colli},
    {"fogentry.dat", convert, "table.fog_entry", 0, false, 16,
     "the fog's 128 entries, FogEntry records the game reads in place with no swap (TFogCtrl.cpp:73-76)"},
    {"indirect.dat", convert, "table.indirect_source", 0, false, 16,
     "the indirect effects' eight source textures, TEffIndirectSource records of a GVR's header and its I8 texels "
     "(load_indirect_dat, TEffIndirectCtrl.cpp:86-120)"},
    {"indinfo.dat", copy, nullptr, 0, false, 16,
     "the indirect effects' 64 recipes, TEffIndirectRecipe records of bytes alone (TEffIndirectCtrl.cpp:48-66)"},
    {"lightentry.bin", copy, nullptr, 0, false, 16,
     "the areas' lights, 96 LightEntry records of 0x44 bytes with no pointers, laid out alike on the host, each "
     "copied out and its 17 words read little-endian by bswap_data (TObjLight_SceneLights.cpp:52-70,278-310)"},
    {"BattleParamEntry*.dat", copy, nullptr, 0, false, 16,
     "the enemies' battle parameters, a BattleParameterFile of 0xF600 bytes with no pointers, laid out alike on the "
     "host, whose records the game copies out and swaps field by field, little-endian as its bswap_16 and bswap_32 "
     "read them (BattleParamTables.cpp:47-130)"},
    // The rest of the files at the disc's root and in Quest/ that the game reads after the title, by their readers
    // (step 16d).
    {"fogentry_a.dat", convert, "table.fog_entry", 0, false, 16,
     "the online game's fog, 128 FogEntry records the game reads in place with no swap, as fogentry.dat's "
     "(TFogCtrl.cpp:34,115-123)"},
    {"Bo*Cam.rel", convert, "rel.camera_bank", 0, false, 16,
     "a boss room's opening or ending camera bank, relocatable camera motions of a CameraBankDirectory, which "
     "load_camera_banks reads after CommonCam.rel (TCameraWatchPlayer.cpp:10-18)"},
    {"npc_*_data.rel", convert, "rel.njs_object", 0, false, 16,
     "an NPC's model, relocatable Ninja objects, read from the disc's root when no area archive holds it "
     "(create_named_object, TGStream.cpp:348-366)"},
    {"AdEnding.rel", convert, "rel.credit_lines", 0, false, 16,
     "the ending's credit lines, relocatable pointers to their strings (TAdEndText.cpp:255,293)"},
    {"PlyEndingMotionData.rel", convert, "rel.motion_list", 0, false, 16,
     "the ending's players' motions, a relocatable motion list (create_player_ending_motion, "
     "TObjEndingPlayer.cpp:132-145)"},
    {"map_*.bin", copy, nullptr, 0, false, 16,
     "an area's dialogue script by language, and the Ultimate one (_u), read as the quest VM's bytes "
     "(load_area_dialogue_script, TQuestThread.cpp:204-224; AreaDialogueScripts.cpp)"},
    {"map_*.evt", copy, nullptr, 0, false, 16,
     "a floor's events by a set name SetDataTable_TGS2001.rel gives, which no set archive holds, read as the set "
     "archives' rows (FloorWaveEvents.cpp:250-268, AreaEventSet.cpp:287; step 16b's E3)"},
    {"map_*e.dat", copy, nullptr, 0, false, 16,
     "a floor's enemies by a set name SetDataTable_TGS2001.rel gives, which no set archive holds, read as the set "
     "archives' rows (MapSetData.cpp:760-840; step 16b's E3)"},
    {"map_*o.dat", copy, nullptr, 0, false, 16,
     "a floor's objects by a set name SetDataTable_TGS2001.rel gives, which no set archive holds, read as the set "
     "archives' rows (MapSetData.cpp:639,665; step 16b's E3)"},
    {"Quest/*.bin", copy, nullptr, 0, false, 16,
     "an offline quest's script by language, read as the quest VM's bytes (TQuestManager::TQuestManager, "
     "TQuestThread.cpp:115-128; prepare_offline_quest_filenames, QuestFlagSync.cpp:53-64; E7)"},
    {"quest*_j.dat", copy, nullptr, 0, false, 16,
     "an offline quest's set rows, read as the set archives' rows (QuestFloorDesignation.cpp:300,312; step 16b's E3)"},
    {"challenge*_j.dat", copy, nullptr, 0, false, 16,
     "a challenge stage's set rows, read as the set archives' rows (QuestFloorDesignation.cpp:300,312; step 16b's "
     "E3)"},
    {"battle*_j.dat", copy, nullptr, 0, false, 16,
     "a battle stage's set rows, read as the set archives' rows (QuestFloorDesignation.cpp:300,312; step 16b's E3)"},
    {"*.gba", copy, nullptr, 0, false, 16,
     "a Game Boy Advance program a quest sends to the GBA as it is (qst_op_prepare_gba_rom_from_disk, "
     "QuestOpcodeHandlers.cpp:764-768)"},
    {"npcplayerchar.dat", copy, nullptr, 0, false, 16,
     "the NPC players' looks, 64 records with no pointers, laid out alike on the host, each copied out and swapped by "
     "bswap (TNpcPlayer.cpp:1073-1085, TNpcTalkTrigger.cpp:108)"},
    {"gameshowchar.dat", leave, nullptr, 0, false, 16, "never read: no code names it"},
    {"dummy.bin", leave, nullptr, 0, false, 16, "never read: no code names it"},
    {"switcher.prs", leave, nullptr, 0, false, 13,
     "native code: a compressed DOL, which no code names (switcher.dol is the launched one)"},
    // The disc's textures, fonts, sounds and movies, which the kits read in the console's formats.
    {"*.prs", copy, nullptr, 0, false, 13, "a compressed GVM texture archive"},
    {"**/*.gvm", copy, nullptr, 0, false, 13, "a GVM texture archive"},
    {"*.gvp", copy, nullptr, 0, false, 13, "a texture"},
    {"*.gvr", copy, nullptr, 0, false, 13, "a texture"},
    {"*.tp", copy, nullptr, 0, false, 13, "a memory card banner or icon"},
    {"*.fon", copy, nullptr, 0, false, 13, "a font"},
    {"Ask_n.dic", copy, nullptr, 0, false, 13, "the word dictionary of the keyboard"},
    {"sound.bin", copy, nullptr, 0, false, 13, "the sound effects"},
    {"*.adx", copy, nullptr, 0, false, 13, "music, ADX"},
    {"*.acx", copy, nullptr, 0, false, 13, "music, ADX"},
    {"slbgm_*.afs", copy, nullptr, 0, false, 13, "music, an AFS of ADX"},
    {"pl?tex.afs", copy, nullptr, 0, false, 13, "the players' textures, an AFS of GVM"},
    {"*.sfd", copy, nullptr, 0, false, 13, "a movie, Sofdec"},
    // Native code, and files nothing on the host reads.
    {"movie.rel", leave, nullptr, 0, false, 13, "native code: CRI's Sofdec, a REL the game links (TMovie.cpp:341)"},
    {"*.dol", leave, nullptr, 0, false, 13, "native code: a program"},
    {"judgemes?_*.rel", leave, nullptr, 0, false, 13, "never read: no code names it"},
    {"ShopMes_*.rel", leave, nullptr, 0, false, 13, "never read: no code names it"},
    {"QtOff*.rel", leave, nullptr, 0, false, 13, "never read: no code names it"},
    {"PlyMotionNpcTown.rel", leave, nullptr, 0, false, 13, "never read: the game reads PlyMotionNpcTown.cpt"},
    {"technic.rel", leave, nullptr, 0, false, 13, "never read: no code names it"},
    {"*.ini", leave, nullptr, 0, false, 13, "read only by the web browser, iwanaga.dol"},
    {"*.tpl", leave, nullptr, 0, false, 13, "read only by the web browser, iwanaga.dol"},
    {"**/*.scc", leave, nullptr, 0, false, 13, "Visual SourceSafe's records, left on the disc"},
    {"*.bnr", leave, nullptr, 0, false, 13, "the disc's banner, which the console's menu reads"},
    // The online lobby's set files: left for the step that lays out the lobby against its fixed buffers (E11).
    {"SET/map_lobby_*.dat", later, nullptr, 16, false, 16,
     "the online lobby's objects, read with the lobby's scene into its fixed buffers (E11)"},
};

constexpr sl_draw_class unknown = SL_DRAW_CLASS_UNKNOWN, world = SL_DRAW_CLASS_WORLD,
                        character = SL_DRAW_CLASS_CHARACTER, sky = SL_DRAW_CLASS_SKY, effect = SL_DRAW_CLASS_EFFECT,
                        hud = SL_DRAW_CLASS_HUD;

// The classes of the models of the files the rules convert (step 17f), by the files the game reads them from: the maps
// and the objects WORLD, the skies SKY, the players', the NPCs', the enemies' and the bosses' CHARACTER, the effects
// EFFECT, and the radar's and the cursors' HUD. A file whose models are of several classes is UNKNOWN, which core finds
// draw by draw. The rows by name hold in every area's archive and at the disc's root alike (step 16d), as a unit two
// files share takes one class.
const std::vector<ClassRule> class_table = {
    // The scenes, by the suffixes the executable's scene names end in (load_scene_rel_file, TScene.cpp:527-567).
    {"Scene/*n.rel", world, "a scene's rooms, the map's ground, walls and fixtures"},
    {"Scene/*nm.rel", world, "a scene's rooms for one view, the map's ground, walls and fixtures"},
    {"Scene/*s.gj", sky, "a scene's sky"},
    {"Scene/*s.njm", sky, "a scene's sky's motion"},
    {"Scene/*r.rel", hud, "a scene's radar map, which the HUD's radar draws (load_map_resources, TRaderMapCore.cpp)"},
    {"obj_f_enemy.bml", hud, "the radar's marks of the enemies and the objects (TRaderMapCore.cpp:141)"},
    {"bm_ply_lock_on_cursor.bml", hud, "the cursors the players lock on with (TMainCursor.cpp:84-90)"},
    // The players and the character maker's figures.
    {"pl*.nj", character, "a player's body, cap, hair or head (TChCrLoadReq.cpp:192-240)"},
    {"pl?nj.bml", character, "a class's models in the character maker (TCMCharacter.cpp:94-203)"},
    {"pl?smp.rel", character, "a class's shape samples, the maker's bodies and heads (TCMCharacter.cpp:465-535)"},
    {"plZsmpnj.afs", character, "the maker's preview samples (TChCrLoadReq.cpp:274-311)"},
    {"CharaMakingMot.bml", character, "the character maker's figures' motions"},
    // The NPCs, by the names their resource descriptors give (pso/npc), in the areas' archives and at the disc's root.
    {"**/npc_*_data.rel", character, "an NPC's model"},
    {"**/bm_n_*.bml", character, "an NPC's models and motions"},
    {"**/bm_nc*_body.bml", character, "a citizen's models (TObjNpcNgcBase.cpp:37-48)"},
    {"**/bm_npc_*.bml", character, "an NPC's models and motions"},
    {"bm_gunsinei_body.bml", character, "a guard's model (TObjNpcNgcBase.cpp:31-33)"},
    {"bm_kenkyuw2_body.bml", character, "a researcher's model (TObjNpcNgcBase.cpp:34-36)"},
    {"**/rico_body.bml", character, "Rico's model, which no code names"},
    // The enemies and the bosses.
    {"**/bm_ene_common_all.bml", effect,
     "the mark an enemy's corpse leaves (corpse_mark_resource_descriptor, EnemyEffectHelpers.cpp:23-25)"},
    {"**/bm_ene_*.bml", character, "an enemy's models and motions, the Chao's among them"},
    {"**/bm7_s_paa_body.bml", character, "Pan Arms' models and motions (TObjEnePanarms.cpp:60-94)"},
    {"bm_boss3_volopt*.bml", unknown,
     "Vol Opt's room, its monitors, ceiling and pillars, beside the boss's own parts (TBoss3Volopt.cpp:63-168)"},
    {"bm_boss*.bml", character, "a boss's models and motions, the pieces of its shell and helm among them"},
    {"boss06_plotfalz_dat.bml", character,
     "Olga Flow's models and motions, its laser and mines among them (TBoss6PlotFalz.cpp:128-210)"},
    {"darkfalz_dat.bml", unknown,
     "Dark Falz's bodies beside its room's tower, flowers and face and Rico's ring (TBoss4DarkFalz.cpp:59-177)"},
    {"onlineending_dat.bml", unknown,
     "the online ending's model and its 25 motions, of no class its names show (TObjOnlineEnding.cpp:40-73)"},
    {"bm_eff_ice.bml", effect, "the ice a frozen enemy wears (TObjFreezeShell.cpp:39-41)"},
    {"bm_modelparticle_gryphon.bml", effect, "the rocks Gal Gryphon's fight throws up (TBoss5Gryphon.cpp:102-110)"},
    // The objects of the town, the fields and the bosses' rooms, by the obj or o in their names.
    {"**/bm_fe_obj_komo.bml", effect, "the light through the forest's leaves (TKomorebi.cpp:31-33)"},
    {"**/*obj*.bml", world,
     "an object of the town, a field or a boss's room: its doors, boxes, traps and warps, its butterflies, birds and "
     "fish among them"},
    {"**/bm_o_*.bml", world, "an object of a field or a boss's room"},
    {"boss06_rock_dat.bml", world, "the rocks of Olga Flow's room (TBoss6Rock.cpp:38-44)"},
    {"boss06_tube_dat.bml", world, "the lights and tube of Olga Flow's room (TBoss6Tube.cpp:25-27)"},
    {"re_b_mark_base.bml", world, "a tombstone's base (TObjTombstone.cpp:52-55)"},
    {"rico_ring.bml", world, "Rico's ring in the title's demo (TAdRicoRingCtrl.cpp:35-38)"},
    {"bm_ply_photon_chair.bml", world, "the chairs the players sit on (TPlyPhotonChair.cpp:32-34)"},
    // The effects.
    {"Effect_nt.rel", effect, "the boot's effect models"},
    {"bm_tec_regurar.bml", effect, "the techniques' models"},
    {"bm_technic.bml", effect, "the techniques' models"},
    {"pm_mdl.bml", effect, "the photon blasts' models (TPhotonFarlla.cpp:204, TPhotonMagicSquare.cpp:43)"},
    // The items, of several classes.
    {"item.bml", unknown,
     "the items' boxes, the gun's bullet and the armour's scan (TItemLoad.cpp:26-32): an object and two effects"},
    {"ItemModel.afs", unknown, "the items' models, which lie on the ground or are held by the players"},
};

char fold(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// One name against one name's pattern, with `*` and `?`.
bool name_match(const char* p, const char* pe, const char* s, const char* se) {
    while (p != pe) {
        if (*p == '*') {
            ++p;
            for (const char* t = s;; ++t) {
                if (name_match(p, pe, t, se))
                    return true;
                if (t == se)
                    return false;
            }
        }
        if (s == se)
            return false;
        if (*p != '?' && fold(*p) != fold(*s))
            return false;
        ++p;
        ++s;
    }
    return s == se;
}

const char* name_end(const char* s) {
    while (*s != '\0' && *s != '/')
        ++s;
    return s;
}

// Names of a pattern against names of a path, from p and s, each at the start of a name or at its end.
bool path_match(const char* p, const char* s) {
    if (*p == '\0')
        return *s == '\0';
    const char* pe = name_end(p);
    const char* next_p = *pe == '/' ? pe + 1 : pe;
    if (pe - p == 2 && p[0] == '*' && p[1] == '*') {
        // None of the path's names, then one more each time.
        if (*next_p == '\0' && *pe == '\0')
            return *s != '\0'; // a trailing ** matches one name or more: a file, never nothing
        for (const char* t = s;;) {
            if (path_match(next_p, t))
                return true;
            if (*t == '\0')
                return false;
            const char* te = name_end(t);
            t = *te == '/' ? te + 1 : te;
        }
    }
    if (*s == '\0')
        return false;
    const char* se = name_end(s);
    if (!name_match(p, pe, s, se))
        return false;
    if ((*pe == '/') != (*se == '/'))
        return false;
    return path_match(next_p, *se == '/' ? se + 1 : se);
}

} // namespace

bool glob_match(const char* pattern, const char* path) {
    if (pattern == nullptr || path == nullptr)
        return false;
    return path_match(pattern, path);
}

const std::vector<Rule>& rules() { return table; }

const Rule* match(const char* path) {
    for (const Rule& rule : table) {
        if (glob_match(rule.pattern, path))
            return &rule;
    }
    return nullptr;
}

const std::vector<ClassRule>& model_classes() { return class_table; }

const ClassRule* match_class(const char* path) {
    for (const ClassRule& row : class_table) {
        if (glob_match(row.pattern, path))
            return &row;
    }
    return nullptr;
}

sl_draw_class model_class(const char* path) {
    const ClassRule* row = match_class(path);
    return row != nullptr ? row->cls : SL_DRAW_CLASS_UNKNOWN;
}

const char* kind_name(Kind kind) {
    switch (kind) {
    case Kind::convert: return "convert";
    case Kind::copy: return "copy";
    case Kind::later: return "later";
    case Kind::leave: return "leave";
    }
    return "?";
}

} // namespace preburst_import
