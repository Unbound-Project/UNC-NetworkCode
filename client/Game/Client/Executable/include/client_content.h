// Client content folder: usermaps and mods laid out the way Plutonium T6 does it
// (Game/Client/Executable/modules/content_pc/content_client.cpp). NOT RETAIL:
// t6mp / t6zm only load zones from <install>\zone\all and zone\<language>.
#pragma once

#include "client_not_retail.h"

#if BO2_NOT_RETAIL // NOT RETAIL: usermaps / mods content folder

// Active mod name: "dlc5" when fs_game is "mods/dlc5" (or "mods\dlc5"), else "".
extern "C" const char *Content_GetModName(void);

// Full path of <zoneName>.ff in the content folders, if one exists. Searched,
// for each root (<install>\content, then <install>):
//   <root>\mods\<mod>\<zone>.ff             (only with a mod active)
//   <root>\usermaps\<zone>\<zone>.ff
//   <root>\usermaps\<zone minus "xx_">\<zone>.ff   (localized companion zones)
extern "C" bool Content_FindZoneFile(const char *zoneName, char *out, int outSize);

// Directory prefix (with trailing backslash) holding <pakName>.ipak, searched
// in the same folders as Content_FindZoneFile.
extern "C" bool Content_FindIPakDir(const char *pakName, char *out, int outSize);

// Registers <zoneName>.ipak when it sits next to a content zone (mod_load.ipak
// beside mod_load.ff), in case the zone's ipak_read entries name it otherwise.
extern "C" void Content_RegisterZoneIPak(const char *zoneName);

// `content_map` / `content_startloc` (plain user dvars, e.g. +set content_map
// zm_prototype): copied into ui_mapname / ui_zm_mapstartlocation when the
// lobby countdown ends. The lobby's own cfgs (default_private.cfg) reset
// ui_mapname after any +set on the command line, so it cannot be set directly.
extern "C" void Content_ApplyMapOverride(void);

// With `+set content_dumpscripts 1`: writes a loaded compiled script (GSC/CSC
// bytecode) to <install>\script_dump\<zone>\<script name>, for a decompiler.
extern "C" void Content_DumpScriptParseTree(const char *zoneName, const ScriptParseTree *script);

// The command line as the game got it, before the client added anything; a
// restart from loadmod / unloadmod starts from it.
extern "C" void Content_SaveLaunchCommandLine(const char *commandLine);

// The mod to start with: only the one in mods\next_mod.txt, which a restart
// that could not start a new instance leaves for the restart by hand. The file
// is read once and deleted, so a mod never outlasts the run it was loaded for.
extern "C" bool Content_GetStartupMod(const char *installDir, char *out, int outSize);

// Find Match unloads fs_game through the existing restart path and resumes its
// MP playlist / Zombies globe once in the clean process. No mod files are removed.
extern "C" bool Content_RestartMatchmaking(const char *mode);
extern "C" const char *Content_TakeMatchmakingResume(void);
extern "C" bool Content_RestartWithoutMod(void);

// listmods / loadmod <name> / unloadmod (loading or unloading restarts the game).
extern "C" void Content_RegisterCommands(void);

// True when <install>\custom\menu.ff exists: the menu texture pack, a zone named "menu" holding
// RawFiles "images/<image>.iwi" (tools/menu_ff). Works without a mod; frontend only
// (cl_ui_pc/cl_ui_client.cpp loads it, ipak_pc/ipak_client.cpp IPak_ApplyCustomMenuImages applies it).
extern "C" bool Content_CustomMenuZoneExists(void);

// True when the active mod has <zoneName>.ff ("mod", "mod_load").
extern "C" bool Content_ModHasZone(const char *zoneName);

// The usermap whose zone was opened last ("zombie_coast"), "" before any: its loose
// files (images\*.iwi) are found as "<map>/<path>" under the usermaps search root.
extern "C" const char *Content_GetUsermap(void);

// A mod with mod.ff and no mod_load.ff: DB_LoadXFile hands each table of the
// level's mod.ff here, and zm/mapsTable.csv / zm/gametypesTable.csv are saved
// for the frontend (<install>\mod_cache\<mod>\); HasFrontendTables is true when
// the frontend has them (content_client.cpp).
extern "C" void Content_SaveFrontendTable(const char *zoneName, const StringTable *table);
extern "C" bool Content_HasFrontendTables(void);

// db_file_load_pc/db_file_load_client.cpp: the string tables named in `names`
// read out of the zone file at `path` (decrypted and inflated as DB_LoadXFile
// does, not loaded); `found` gets each one, valid for the call. Returns how many.
// `rawFound` (may be null) gets every .cfg rawfile the zone holds, valid for the call.
extern "C" int Content_ScanZoneStringTables(const char *path, const char *zoneName, const char *const *names,
                                            int nameCount, void (*found)(const StringTable *table, void *ctx),
                                            void *ctx,
                                            void (*rawFound)(const char *name, const char *data, int len, void *ctx));

// content_pc/content_client.cpp: a .cfg a mod.ff-only mod keeps in its zones, for `exec`
// in the frontend (the saved copy, mod_cache\<mod>\cfg\); malloc'd text or null.
extern "C" char *Content_ReadModCfg(const char *name);

// content_pc/content_scripts.cpp: GSC/CSC source text compiled with gsc-tool.
// DB_LoadXFile calls Begin before a zone's assets load and End after them; in
// between every ScriptParseTree the zone carries is dumped (content_dumpscripts)
// and, when it holds source text instead of a compiled object, compiled (cached
// in <install>\script_cache) as it is read.
extern "C" void Content_BeginZoneScripts(const char *zoneName);
extern "C" void Content_EndZoneScripts(void);

// One source script (`assetName` "scripts/zm/x.gsc" picks gsc/csc and becomes
// the object's file name). `*out` is a HeapAlloc'd object on success.
extern "C" bool Content_CompileScriptSource(const char *assetName, const uchar *src, int len, uchar **out,
                                            int *outLen);

#endif // BO2_NOT_RETAIL
