// ============================================================================
// *** NOT RETAIL. *** The SERVER BROWSER, the server indexer's list
// (SERVER_INDEXER_DESIGN.md), behind the main menu's ONLINE button: retail's
// MainLobby without its Live check, its PUBLIC MATCH button the browser.
//
// The screen is the Wii U SERVER BROWSER (rpl_clean_slate_20260915/
// STABLE_BROWSER_NAV_20261018): its PC-style widget (server_browser/
// pc_server_list.lua, CoD.UnboundPCServerList: columns, sort, scroll, server
// info, HOST button, controller navigation) driven by a PC adapter
// (server_browser/pc_index_browser.lua) in place of the Protarium one. Both are
// Lua source, embedded by tools/lui/server_browser/embed_lua.py, registered as
// built-in modules T6.UnboundPCServerList / T6.IndexServerBrowser and compiled
// at load by the not-retail source compiler (hks_pc/hks_compiler_notretail.cpp).
// Without CoD.ListBox the adapter falls back to a simple ButtonList screen.
//
// It drives the same console commands as the console browser, so there is one
// code path: Engine.Exec "servers" fills the list, Engine.Exec "joinserver <id>"
// joins (lobby or match, with the relay fallback). The list and the join line
// come back through the CoD.T6Index functions here (net_direct_client.cpp keeps
// the state). HOST SERVER LOBBY opens retail's CREATE GAME lobby with
// net_index_menuhost 1, which lists it while it is hosted.
//
// Back closes the popup (retail CoD.Menu.ButtonPromptBack on an occluding
// popup), returning to the ONLINE lobby. System Link is not touched.
//
// Hook point: LUI_CoD_Init (lui_cod_pc/lui_cod_init.cpp), right after
// LUI_InjectLocalMatch_Install, so LUI.createMenu.MainMenu already carries
// CREATE GAME; this module wraps it once more.
// ============================================================================
#include "full_prelude.h"
#define HKS_ENGINE_PRELUDE
#include "../hks_pc/hks_types.h"
#include "lui.h"
#include "lui_element_local.h"
#include "../net_direct_pc/net_direct_index.h"
#include "../cl_party_pc/cl_matchmaking.h"
#include "client_content.h"

#if BO2_NOT_RETAIL && !defined(HKS_STANDALONE) // NOT RETAIL: this whole file -- the SERVER BROWSER button and screen

extern "C" void UNC_UploadHeatmapImage(GfxImage *, const unsigned char *);

extern "C" void HKS_RegisterBuiltinLuaFile_NotRetail(const char *name, const char *source);   // hks_lib_package.cpp
extern "C" int NetDirect_Ui_BrowserStatus(int *busy, char *error, int errorSize);           // net_direct_client.cpp
extern "C" int NetDirect_Ui_BrowserCount(void);
extern "C" const NetDirectIndexEntry *NetDirect_Ui_BrowserEntry(int index);
extern "C" void NetDirect_Ui_JoinText(char *out, int size);
extern "C" void NetDirect_Ui_ClearJoinText(void);
extern "C" void NetDirect_Ui_Rejoin(char *out, int size);
extern "C" int NetDirect_Ui_BrowserTotal(void);
extern "C" int NetDirect_Ui_PinAsk(char *id, int idSize, char *code, int codeSize);
extern "C" int NetDirect_Ui_Lobby(char *name, int nameSize, char *custom, int customSize, char *pin, int pinSize);
extern "C" int NetDirect_Ui_SetLobby(const char *name, const char *pin);
extern "C" const char *NetDirect_Ui_LobbyStatus(int *ready, int *total, int *mine, int *canStart);
extern "C" int NetDirect_Ui_ToggleReady(void);
extern "C" bool NetDirect_Ui_LobbyUnlockAll(int *canChange);   // LOBBYUNLOCK-20261215
extern "C" int NetDirect_Ui_SetLobbyUnlockAll(int on);
extern "C" int NetDirect_Ui_Player(const char *xuid, int *ready, int *canKick);
extern "C" int NetDirect_Ui_Kick(const char *xuid);
extern "C" void UNCVoice_InitSettings(void);
extern "C" int UNCVoice_DeviceCount(int output);
extern "C" int UNCVoice_DeviceName(int output, int index, char *out, int size);
extern "C" void LUI_CoD_SystemNeedsUpdate(int controllerIndex, int system);
extern "C" int NetDirect_Ui_JoinBusy(void);
extern "C" void NetDirect_Ui_CancelJoin(void);
extern "C" int NetDirect_Ui_Online(int *online, int *lobbies);
extern "C" int NetDirect_Ui_UncProbe(int restart, char *why, int size);
#ifdef T6_NX
extern "C" void nx_issue_log(const char *line);
extern "C" int NX_UpdateStatus_NotRetail(const char **version, const char **title, const char **notes,
                                         const char **error, const char **current, unsigned *doneKb,
                                         unsigned *totalKb);   // nx/guest/src/nx_user32.cpp
extern "C" int NX_UpdateCommand_NotRetail(int command);
#endif
extern "C" int NetDirect_Ui_Recent(int index, char *id, int idSize, char *hostname, int hostnameSize, char *gametype,
                                   int gametypeSize, char *mapname, int mapnameSize);
extern "C" void NetDirect_UiTextBeginMode_NotRetail(int mode, const char *initial, int keyboard);
extern "C" void NetDirect_UiTextEnd_NotRetail(void);
extern "C" const char *NetDirect_UiText_NotRetail(void);

#include "server_browser/lui_server_browser_lua.inc"   // s_luaServerList, s_luaIndexBrowser (embed_lua.py)
#if defined(_WIN32) && !defined(T6_NX) && !defined(__ANDROID__)
namespace unc_motd {
int query(const char *op, const char *id, unsigned long long xuid, const char **out);
static int binding(lua_State *L) {
    const char *op=hks_gettop(L)>0?hks_tolstring(L,hks_index2adr(L,1),0):0;
    const char *id=hks_gettop(L)>1?hks_tolstring(L,hks_index2adr(L,2),0):0;
    const char *out[3];
    int count=query(op,id,Live_GetXuid(Com_ControllerIndexes_GetPrimary()),out);
    for (int i=0;i<count;++i) hks_pushstring(L,out[i]);
    return count;
}
}
#endif

static int LUI_ServerBrowser_Playlist(lua_State *L)
{
    int index=hks_gettop(L)>0 && hks_lua_type(L,1)==HKS_TNUMBER ? (int)hks_tonumber_obj(L,hks_index2adr(L,1))-1 : -1;
    NetDirectIndex_RequestPlaylists();
    NetDirectIndexPlaylist row;
    char revision[17]; int count;
    if(!NetDirectIndex_GetPlaylistSnapshot(index,&row,revision,sizeof(revision),&count)) { hks_pushnil(L); return 1; }
    hks_pushstring(L,row.id); hks_pushstring(L,row.name); hks_pushstring(L,row.modes); hks_pushstring(L,row.maps);
    hks_pushstring(L,revision); hks_pushnumber(L,(float)count); hks_pushstring(L,row.icon); return 7;
}
static int LUI_ServerBrowser_PlaylistLatest(lua_State *L)
{
    // Find Match must wait for the public catalog, even when the last
    // published rows came from a cached or lobby-pinned revision.
    NetDirectIndex_RefreshPlaylists();
    return 0;
}
static int LUI_ServerBrowser_MatchmakingConfig(lua_State *L)
{
    const char *revision=hks_gettop(L)>0 && hks_lua_type(L,1)==HKS_TSTRING ? hks_tolstring(L,hks_index2adr(L,1),0):"";
    NetDirectIndex_SetPlaylistRevision(revision);
    CL_Matchmaking_ResetConfig(); return 0;
}
static int LUI_ServerBrowser_MapAvailable(lua_State *L)
{
    const char *map=hks_gettop(L)>0 && hks_lua_type(L,1)==HKS_TSTRING ? hks_tolstring(L,hks_index2adr(L,1),0):"";
    hks_pushboolean(L,CL_Matchmaking_MapAvailable(map)); return 1;
}
// T6Index.Status() -> generation, busy, message
static int LUI_ServerBrowser_Status(lua_State *L)
{
    char error[128];
    int busy = 0;
    int gen = NetDirect_Ui_BrowserStatus(&busy, error, (int)sizeof(error));

    hks_pushnumber(L, (float)gen);
    hks_pushboolean(L, busy);
    hks_pushstring(L, error);
    return 3;
}

// T6Index.Count() -> entries in the last list
static int LUI_ServerBrowser_Count(lua_State *L)
{
    hks_pushnumber(L, (float)NetDirect_Ui_BrowserCount());
    return 1;
}

static void LUI_ServerBrowser_PushInfo(lua_State *L, const char *info, const char *key)
{
    char value[96];

    // One Info_ValueForKey at a time: it hands back a buffer the next call reuses.
    I_strncpyz(value, Info_ValueForKey((char *)info, (char *)key), (int)sizeof(value));
    hks_pushstring(L, value);
}

// T6Index.Entry(i) -> id, name, map, gametype, players, max, state, ping ("" = unknown), nat, mod ("" = none),
// lock ("1" = private: joined with its PIN), plat (the host's device)
static int LUI_ServerBrowser_Entry(lua_State *L)
{
    const NetDirectIndexEntry *entry;
    char ping[16];
    int index = 0;

    if (hks_gettop(L) >= 1 && hks_lua_type(L, 1) == HKS_TNUMBER) {
        index = (int)hks_tonumber_obj(L, hks_index2adr(L, 1)) - 1;
    }
    entry = NetDirect_Ui_BrowserEntry(index);
    if (entry == (const NetDirectIndexEntry *)0) {
        hks_pushnil(L);
        return 1;
    }
    hks_pushstring(L, entry->id);
    LUI_ServerBrowser_PushInfo(L, entry->info, "hostname");
    LUI_ServerBrowser_PushInfo(L, entry->info, "mapname");
    LUI_ServerBrowser_PushInfo(L, entry->info, "gametype");
    LUI_ServerBrowser_PushInfo(L, entry->info, "players");
    LUI_ServerBrowser_PushInfo(L, entry->info, "max");
    LUI_ServerBrowser_PushInfo(L, entry->info, "state");
    ping[0] = '\0';
    if (entry->pingMs >= 0) {
        Com_sprintf(ping, (int)sizeof(ping), (char *)"%d", entry->pingMs);
    }
    hks_pushstring(L, ping);
    LUI_ServerBrowser_PushInfo(L, entry->info, "nat");
    LUI_ServerBrowser_PushInfo(L, entry->info, "mod");
    LUI_ServerBrowser_PushInfo(L, entry->info, "lock");
    LUI_ServerBrowser_PushInfo(L, entry->info, "plat");
    LUI_ServerBrowser_PushInfo(L, entry->info, "phase");
    hks_pushstring(L, entry->pingViaUnc ? "unc" : "direct");
    LUI_ServerBrowser_PushInfo(L, entry->info, "mm");
    LUI_ServerBrowser_PushInfo(L, entry->info, "mmrev");
    LUI_ServerBrowser_PushInfo(L, entry->info, "zmloc");
    LUI_ServerBrowser_PushInfo(L, entry->info, "zmgroup");
    LUI_ServerBrowser_PushInfo(L, entry->info, "modded");
    return 19;
}

// T6Index.Total() -> the servers the indexer has (a list holds at most NETDIRECT_INDEX_MAX_ENTRIES)
static int LUI_ServerBrowser_Total(lua_State *L)
{
    hks_pushnumber(L, (float)NetDirect_Ui_BrowserTotal());
    return 1;
}

// T6Index.PinAsk() -> server id, why ("locked" / "badpin"): a private lobby's PIN to ask for, once; "" = none
static int LUI_ServerBrowser_PinAsk(lua_State *L)
{
    char id[8];
    char code[12];

    if (!NetDirect_Ui_PinAsk(id, (int)sizeof(id), code, (int)sizeof(code))) {
        id[0] = '\0';
        code[0] = '\0';
    }
    hks_pushstring(L, id);
    hks_pushstring(L, code);
    return 2;
}

// T6Index.Lobby() -> kind (1 a lobby this game hosts on UNC, 2 one it joined through the browser, 0 neither),
// the name it is listed under, net_index_name ("" = the default), its PIN ("" = public)
static int LUI_ServerBrowser_Lobby(lua_State *L)
{
    char name[64];
    char custom[40];
    char pin[8];
    int kind = NetDirect_Ui_Lobby(name, (int)sizeof(name), custom, (int)sizeof(custom), pin, (int)sizeof(pin));

    hks_pushnumber(L, (float)kind);
    hks_pushstring(L, name);
    hks_pushstring(L, custom);
    hks_pushstring(L, pin);
    return 4;
}

// The string argument n, or 0 when it is not a string (nil: leave that setting).
static const char *LUI_ServerBrowser_StringArg(lua_State *L, int n)
{
    if (hks_gettop(L) >= n && hks_lua_type(L, n) == HKS_TSTRING) {
        return hks_tolstring(L, hks_index2adr(L, n), (size_t *)0);
    }
    return (const char *)0;
}

// T6Index.JoinBusy() -> true while a join is on its way (the CONNECTING window); T6Index.CancelJoin() stops it
static int LUI_ServerBrowser_LobbyStatus(lua_State *L)
{
    int ready, total, mine, canStart;
    const char *phase = NetDirect_Ui_LobbyStatus(&ready, &total, &mine, &canStart);
    hks_pushstring(L, phase);
    hks_pushnumber(L, (float)ready);
    hks_pushnumber(L, (float)total);
    hks_pushboolean(L, mine);
    hks_pushboolean(L, canStart);
    return 5;
}

// T6Index.LobbyUnlockAll() -> on, canChange (the host, before the match). T6Index.SetLobbyUnlockAll(on) -> done.
static int LUI_ServerBrowser_LobbyUnlockAll(lua_State *L)
{
    int canChange = 0;
    hks_pushboolean(L, NetDirect_Ui_LobbyUnlockAll(&canChange));
    hks_pushboolean(L, canChange);
    return 2;
}

static int LUI_ServerBrowser_SetLobbyUnlockAll(lua_State *L)
{
    hks_pushboolean(L, NetDirect_Ui_SetLobbyUnlockAll(hks_gettop(L) >= 1 && hks_toboolean(L, 1) ? 1 : 0));
    return 1;
}

static int LUI_ServerBrowser_ToggleReady(lua_State *L)
{
    hks_pushboolean(L, NetDirect_Ui_ToggleReady());
    return 1;
}

static int LUI_ServerBrowser_Player(lua_State *L)
{
    int ready, canKick;
    int found = NetDirect_Ui_Player(LUI_ServerBrowser_StringArg(L, 1), &ready, &canKick);
    hks_pushboolean(L, found);
    hks_pushboolean(L, ready);
    hks_pushboolean(L, canKick);
    return 3;
}

static int LUI_ServerBrowser_Kick(lua_State *L)
{
    hks_pushboolean(L, NetDirect_Ui_Kick(LUI_ServerBrowser_StringArg(L, 1)));
    return 1;
}

// Keep the complete signed/unsigned XUID string: Lua numbers lose identity bits.
static bool LUI_ServerBrowser_ParsePlayerXuid(const char *text, ulong64 *out)
{
    if (!text || !text[0]) return false;
    bool negative = text[0] == '-';
    int start = negative ? 1 : 0;
    if (!text[start]) return false;
    ulong64 value = 0;
    for (int i = start; text[i]; ++i) {
        if (i-start >= 20 || text[i] < '0' || text[i] > '9') return false;
        unsigned digit = (unsigned)(text[i]-'0');
        if (value > (~0ULL-digit)/10) return false;
        value = value*10+digit;
    }
    if (negative) {
        if (value > (1ULL<<63)) return false;
        value = 0ULL-value;
    }
    if (!value) return false;
    *out = value;
    return true;
}

// T6Index.PlayerVoice(xuid) -> found, muted, canToggle. Uses the scoreboard's
// shared XUID mute list, including synthetic identities of crossplay players.
static int LUI_ServerBrowser_PlayerVoice(lua_State *L)
{
    const char *text = LUI_ServerBrowser_StringArg(L, 1);
    ulong64 xuid = 0;
    int ready, canKick;
    bool found = LUI_ServerBrowser_ParsePlayerXuid(text, &xuid) && NetDirect_Ui_Player(text, &ready, &canKick);
    int mute = found ? CL_IsPlayerMuted(xuid) : 0;
    bool canToggle = found && !Live_XUIDIsLocalPlayer(xuid) && (mute == 0 || mute == 4);
    hks_pushboolean(L, found);
    hks_pushboolean(L, mute != 0);
    hks_pushboolean(L, canToggle);
    return 3;
}

static int LUI_ServerBrowser_ToggleMute(lua_State *L)
{
    const char *text = LUI_ServerBrowser_StringArg(L, 1);
    ulong64 xuid = 0;
    int ready, canKick;
    bool found = LUI_ServerBrowser_ParsePlayerXuid(text, &xuid) && NetDirect_Ui_Player(text, &ready, &canKick);
    int mute = found ? CL_IsPlayerMuted(xuid) : 0;
    bool allowed = found && !Live_XUIDIsLocalPlayer(xuid) && (mute == 0 || mute == 4);
    if (allowed) {
        if (mute) Voice_UnmuteMemberByXuid(xuid);
        else Voice_MuteMemberByXuid(xuid);
        LUI_CoD_SystemNeedsUpdate((int)Com_ControllerIndexes_GetPrimary(), 1);
    }
    hks_pushboolean(L, allowed && ((CL_IsPlayerMuted(xuid) != 0) != (mute != 0)));
    hks_pushboolean(L, found && CL_IsPlayerMuted(xuid) != 0);
    return 2;
}

static int LUI_ServerBrowser_VoiceInit(lua_State *L)
{
    UNCVoice_InitSettings(); // Register settings only; opening this menu never opens a microphone.
    hks_pushboolean(L, true);
    return 1;
}

static int LUI_ServerBrowser_VoiceDeviceCount(lua_State *L)
{
    UNCVoice_InitSettings();
    int output = hks_gettop(L)>0 && hks_lua_type(L,1)==HKS_TNUMBER && hks_tonumber_obj(L,hks_index2adr(L,1))==1;
    int count = UNCVoice_DeviceCount(output);
    hks_pushnumber(L, (float)(count<0 ? 0 : count>256 ? 256 : count));
    return 1;
}

static int LUI_ServerBrowser_VoiceDeviceName(lua_State *L)
{
    UNCVoice_InitSettings();
    int output = hks_gettop(L)>0 && hks_lua_type(L,1)==HKS_TNUMBER && hks_tonumber_obj(L,hks_index2adr(L,1))==1;
    int index = -1;
    if (hks_gettop(L)>1 && hks_lua_type(L,2)==HKS_TNUMBER) {
        double value = hks_tonumber_obj(L,hks_index2adr(L,2));
        if (!(value>=-1 && value<256) || value!=(int)value) { hks_pushstring(L, ""); return 1; }
        index = (int)value;
    }
    char name[256] = {0};
    if (index>=0 && index>=UNCVoice_DeviceCount(output)) { hks_pushstring(L, ""); return 1; }
    UNCVoice_DeviceName(output, index, name, sizeof(name));
    hks_pushstring(L, name);
    return 1;
}

static int LUI_ServerBrowser_JoinBusy(lua_State *L)
{
    hks_pushboolean(L, NetDirect_Ui_JoinBusy() != 0);
    return 1;
}

static int LUI_ServerBrowser_CancelJoin(lua_State *L)
{
    (void)L;
    NetDirect_Ui_CancelJoin();
    return 0;
}

// T6Index.Online() -> players online, lobbies listed (UNC's count, asked every 15 s while polled); nil = none yet
static int LUI_ServerBrowser_Online(lua_State *L)
{
    int online = 0;
    int lobbies = 0;

    if (!NetDirect_Ui_Online(&online, &lobbies)) {
        hks_pushnil(L);
        return 1;
    }
    hks_pushnumber(L, (float)online);
    hks_pushnumber(L, (float)lobbies);
    return 2;
}

// T6Index.UncProbe(restart) -> "wait" | "ok" | "fail", why: the ONLINE button's check that UNC answers
static int LUI_ServerBrowser_UncProbe(lua_State *L)
{
    char why[192];
    const int restart = hks_toboolean(L, 1);
    const int state = NetDirect_Ui_UncProbe(restart, why, (int)sizeof(why));
    hks_pushstring(L, state > 0 ? "ok" : state < 0 ? "fail" : "wait");
    hks_pushstring(L, why);
    return 2;
}

#ifdef T6_NX
// T6Index.UpdateStatus() -> phase, newest version, its title, its notes, error, this build's version,
// KB done, KB total: the Switch updater (nx/host/host_update.cpp), which the ONLINE button asks first.
static int LUI_ServerBrowser_UpdateStatus(lua_State *L)
{
    static const char *const phases[] = {"idle", "checking", "available", "uptodate", "checkfailed",
                                         "downloading", "extracting", "installed", "failed"};
    const char *version, *title, *notes, *error, *current;
    unsigned doneKb, totalKb;
    const int phase = NX_UpdateStatus_NotRetail(&version, &title, &notes, &error, &current, &doneKb, &totalKb);
    hks_pushstring(L, phase >= 0 && phase < (int)(sizeof(phases) / sizeof(phases[0])) ? phases[phase] : "idle");
    hks_pushstring(L, version);
    hks_pushstring(L, title);
    hks_pushstring(L, notes);
    hks_pushstring(L, error);
    hks_pushstring(L, current);
    hks_pushnumber(L, (float)doneKb);
    hks_pushnumber(L, (float)totalKb);
    return 8;
}

// T6Index.UpdateCommand("check" | "install" | "cancel" | "restart") -> true when taken (nx_hostapi.h, NX_UPDATE_CMD_*)
static int LUI_ServerBrowser_UpdateCommand(lua_State *L)
{
    static const char *const commands[] = {"check", "install", "cancel", "restart"};
    const char *name = LUI_ServerBrowser_StringArg(L, 1) ? LUI_ServerBrowser_StringArg(L, 1) : "";
    int taken = 0;
    for (int i = 0; i < 4; ++i)
        if (strcmp(name, commands[i]) == 0) taken = NX_UpdateCommand_NotRetail(i + 1);
    hks_pushboolean(L, taken);
    return 1;
}
#endif

// T6Index.Recent(i) -> server id, name, gametype, map of this mode's i-th recently joined server (1 = the
// newest; <install>\unc_recent.txt), nil past the last
static int LUI_ServerBrowser_Recent(lua_State *L)
{
    char id[8];
    char hostname[64];
    char gametype[24];
    char mapname[48];
    int index = 0;

    if (hks_gettop(L) >= 1 && hks_lua_type(L, 1) == HKS_TNUMBER) {
        index = (int)hks_tonumber_obj(L, hks_index2adr(L, 1)) - 1;
    }
    if (index < 0 || !NetDirect_Ui_Recent(index, id, (int)sizeof(id), hostname, (int)sizeof(hostname), gametype,
                                          (int)sizeof(gametype), mapname, (int)sizeof(mapname))) {
        hks_pushnil(L);
        return 1;
    }
    hks_pushstring(L, id);
    hks_pushstring(L, hostname);
    hks_pushstring(L, gametype);
    hks_pushstring(L, mapname);
    return 4;
}

// T6Index.RandomPin() -> 4 random digits (the PIN window's first offer)
static int LUI_ServerBrowser_RandomPin(lua_State *L)
{
    char uid[20];
    char pin[8];
    unsigned int value = 0;
    int i;

    NetDirectIndex_MakeUid(uid, (int)sizeof(uid));
    for (i = 0; i < 8 && uid[i] != '\0'; ++i) {
        value = value * 16u + (unsigned int)(uid[i] >= 'a' ? uid[i] - 'a' + 10 : uid[i] >= 'A' ? uid[i] - 'A' + 10 : uid[i] - '0');
    }
    Com_sprintf(pin, (int)sizeof(pin), (char *)"%04u", (uint)(value % 10000u));
    hks_pushstring(L, pin);
    return 1;
}

// T6Index.SetLobby(name, pin) -> true when taken: the lobby's name ("" = the default) and PIN ("" = public, else
// 4 digits); nil leaves one as it is
static int LUI_ServerBrowser_SetLobby(lua_State *L)
{
    hks_pushboolean(L, NetDirect_Ui_SetLobby(LUI_ServerBrowser_StringArg(L, 1), LUI_ServerBrowser_StringArg(L, 2)) != 0);
    return 1;
}

// T6Index.TextBegin(mode, initial, keyboard): the keyboard's characters go to the field (mode 1 a name,
// 2 a PIN's digits; net_direct_client.cpp), starting with initial; keyboard true opens the on-screen one.
// T6Index.TextEnd() stops it; T6Index.Text() -> the text so far.
static int LUI_ServerBrowser_TextBegin(lua_State *L)
{
    const char *initial = LUI_ServerBrowser_StringArg(L, 2);
    int mode = 1;
    int keyboard = 0;

    if (hks_gettop(L) >= 1 && hks_lua_type(L, 1) == HKS_TNUMBER) {
        mode = (int)hks_tonumber_obj(L, hks_index2adr(L, 1));
    }
    if (hks_gettop(L) >= 3 && hks_lua_type(L, 3) == HKS_TBOOLEAN) {
        keyboard = hks_index2adr(L, 3)->v.raw != 0 ? 1 : 0;
    }
    NetDirect_UiTextBeginMode_NotRetail(mode == 2 ? 2 : 1, initial != (const char *)0 ? initial : "", keyboard);
    return 0;
}

static int LUI_ServerBrowser_TextEnd(lua_State *L)
{
    (void)L;
    NetDirect_UiTextEnd_NotRetail();
    return 0;
}

static int LUI_ServerBrowser_Text(lua_State *L)
{
    hks_pushstring(L, NetDirect_UiText_NotRetail());
    return 1;
}

// T6Index.JoinText() -> the join progress line
static int LUI_ServerBrowser_JoinText(lua_State *L)
{
    char text[192];

    NetDirect_Ui_JoinText(text, (int)sizeof(text));
    hks_pushstring(L, text);
    return 1;
}

static int LUI_ServerBrowser_ClearJoinText(lua_State *L)
{
    (void)L;
    NetDirect_Ui_ClearJoinText();
    return 0;
}

// T6Index.MatchmakingRestart("mp" | "zm") -> restart into stock content and resume Find Match.
static int LUI_ServerBrowser_MatchmakingRestart(lua_State *L)
{
    const char *mode = (const char *)0;
    if (hks_gettop(L) >= 1 && hks_lua_type(L, 1) == HKS_TSTRING)
        mode = hks_tolstring(L, hks_index2adr(L, 1), (size_t *)0);
    hks_pushboolean(L, Content_RestartMatchmaking(mode));
    return 1;
}

#if defined(_WIN32) && !defined(T6_NX)
extern "C" bool UNC_ProfileProgress(int *rank, int *prestige, int *xp);
extern "C" bool UNC_ProfilePrestige(bool apply);
extern "C" int UNC_ProfileCacLock_NotRetail(void);
extern "C" int UNC_ClassEditorLock_NotRetail(void);
extern "C" int UNC_ScorestreaksLock_NotRetail(void);

extern "C" const char *UNC_GetAchievement(int index, bool *earned);
extern "C" bool UNC_ProfileZombieProgress(int *rank, int *kills, int *revives);

static int LUI_ServerBrowser_Achievement(lua_State *L)
{
    if (hks_gettop(L) != 1 || hks_lua_type(L, 1) != HKS_TNUMBER) return 0;
    double index = hks_tonumber_obj(L, hks_index2adr(L, 1));
    if (!(index >= 1 && index <= ACH_COUNT) || index != (int)index) return 0;
    bool earned = false;
    const char *name = UNC_GetAchievement((int)index - 1, &earned);
    if (!name) return 0;
    hks_pushstring(L, name);
    hks_pushboolean(L, earned);
    return 2;
}

static int LUI_ServerBrowser_ZombieProgress(lua_State *L)
{
    int rank, kills, revives;
    if (!UNC_ProfileZombieProgress(&rank, &kills, &revives)) return 0;
    hks_pushnumber(L, (float)rank);
    hks_pushnumber(L, (float)kills);
    hks_pushnumber(L, (float)revives);
    return 3;
}

// NOT RETAIL (2026-12-12): unlock tokens das conquistas e as leaderboards locais.
extern "C" int UNC_ClaimAchievementTokens(int index, int tokens);
extern "C" int UNC_AchievementTokenMarkerRead_NotRetail(int index);
extern "C" int UNC_UnlockTokensTotal(void);
extern "C" int UNC_UnlockItemPrice_NotRetail(int item);
extern "C" int UNC_LeaderboardFileRead_NotRetail(const char *mode, char *out, int size);
extern "C" int UNC_LeaderboardFileWrite_NotRetail(const char *mode, const char *text);

// T6Index.ClaimTokens(index, tokens) -> 1 claimed, 0 already claimed/unavailable, -1 no profile.
static int LUI_ServerBrowser_ClaimTokens(lua_State *L)
{
    if (hks_gettop(L) != 2 || hks_lua_type(L, 1) != HKS_TNUMBER || hks_lua_type(L, 2) != HKS_TNUMBER) return 0;
    const int index = (int)hks_tonumber_obj(L, hks_index2adr(L, 1));
    const int tokens = (int)hks_tonumber_obj(L, hks_index2adr(L, 2));
    hks_pushnumber(L, (float)UNC_ClaimAchievementTokens(index, tokens));
    return 1;
}

// T6Index.TokensClaimed(index) -> true when this achievement was already redeemed.
static int LUI_ServerBrowser_TokensClaimed(lua_State *L)
{
    if (hks_gettop(L) != 1 || hks_lua_type(L, 1) != HKS_TNUMBER) return 0;
    hks_pushboolean(L, UNC_AchievementTokenMarkerRead_NotRetail((int)hks_tonumber_obj(L, hks_index2adr(L, 1))) != 0);
    return 1;
}

// T6Index.UnlockTokens() -> the unlock tokens in the earned profile (-1 when it does not open).
static int LUI_ServerBrowser_UnlockTokens(lua_State *L)
{
    (void)L;
    hks_pushnumber(L, (float)UNC_UnlockTokensTotal());
    return 1;
}

// T6Index.ItemPrice(item) -> the unlock tokens a class item costs (0 for an invalid item).
static int LUI_ServerBrowser_ItemPrice(lua_State *L)
{
    int item = -1;
    if (hks_gettop(L) >= 1 && hks_lua_type(L, 1) == HKS_TNUMBER)
        item = (int)hks_tonumber_obj(L, hks_index2adr(L, 1));
    hks_pushnumber(L, (float)UNC_UnlockItemPrice_NotRetail(item));
    return 1;
}

// T6Index.LeaderboardLoad("mp" | "zm") -> the saved leaderboard text ("" when none).
static int LUI_ServerBrowser_LeaderboardLoad(lua_State *L)
{
    static char text[64 * 1024];
    const char *mode = "mp";
    if (hks_gettop(L) >= 1 && hks_lua_type(L, 1) == HKS_TSTRING)
        mode = hks_tolstring(L, hks_index2adr(L, 1), (size_t *)0);
    text[0] = '\0';
    UNC_LeaderboardFileRead_NotRetail(mode, text, (int)sizeof(text));
    hks_pushstring(L, text);
    return 1;
}

// T6Index.LeaderboardSave("mp" | "zm", text) -> true when the file was written.
static int LUI_ServerBrowser_LeaderboardSave(lua_State *L)
{
    if (hks_gettop(L) != 2 || hks_lua_type(L, 1) != HKS_TSTRING || hks_lua_type(L, 2) != HKS_TSTRING) return 0;
    const char *mode = hks_tolstring(L, hks_index2adr(L, 1), (size_t *)0);
    const char *text = hks_tolstring(L, hks_index2adr(L, 2), (size_t *)0);
    hks_pushboolean(L, UNC_LeaderboardFileWrite_NotRetail(mode, text) != 0);
    return 1;
}

static int LUI_ServerBrowser_Progress(lua_State *L)
{
    int rank, prestige, xp;
    if (!UNC_ProfileProgress(&rank, &prestige, &xp)) return 0;
    hks_pushnumber(L, (float)rank);
    hks_pushnumber(L, (float)prestige);
    hks_pushnumber(L, (float)xp);
    hks_pushboolean(L, UNC_ProfilePrestige(false));
    return 4;
}

static int LUI_ServerBrowser_Prestige(lua_State *L)
{
    hks_pushboolean(L, UNC_ProfilePrestige(true));
    return 1;
}

// T6Index.CacLock() -> 0 open, > 0 the level Create a Class unlocks at on the earned profile,
// -1 no readable profile. No arguments.
static int LUI_ServerBrowser_CacLock(lua_State *L)
{
    (void)L;
    hks_pushnumber(L, (float)UNC_ProfileCacLock_NotRetail());
    return 1;
}

// T6Index.ClassLock() -> the same rule the in-game Select Class asks (Engine.UNC_ClassEditorLock):
// 0 open, > 0 the level Create a Class unlocks at, -1 no readable profile. No arguments.
static int LUI_ServerBrowser_ClassLock(lua_State *L)
{
    (void)L;
    hks_pushnumber(L, (float)UNC_ClassEditorLock_NotRetail());
    return 1;
}

// T6Index.ScorestreaksLock() -> 0 open, > 0 the level Scorestreaks unlocks at on the earned profile,
// -1 no readable profile. No arguments.
static int LUI_ServerBrowser_ScorestreaksLock(lua_State *L)
{
    (void)L;
    hks_pushnumber(L, (float)UNC_ScorestreaksLock_NotRetail());
    return 1;
}
#endif

// T6Index.MatchmakingResume() -> the mode to resume once in the clean frontend, or "".
static int LUI_ServerBrowser_MatchmakingResume(lua_State *L)
{
    hks_pushstring(L, Content_TakeMatchmakingResume());
    return 1;
}

// T6Index.Rejoin() -> the joinserver line a mod switch restarted the game for ("" = none), once per run
static int LUI_ServerBrowser_Rejoin(lua_State *L)
{
    char line[64];

    NetDirect_Ui_Rejoin(line, (int)sizeof(line));
    hks_pushstring(L, line);
    return 1;
}

// T6Index.ProtoHash(f) -> the per-function hash of a Lua function's proto as 8 hex digits ("" for anything
// else): the name the VM error log gives a stripped retail function, so the Lua can find and wrap it.
static int LUI_ServerBrowser_ProtoHash(lua_State *L)
{
    char text[12];

    text[0] = '\0';
    if (hks_gettop(L) >= 1 && hks_lua_type(L, 1) == HKS_TIFUNCTION) {
        const HksObject *o = hks_index2adr(L, 1);
        const HksLClosure *cl = o != 0 ? o->v.lcl : 0;
        if (cl != 0 && cl->p != 0) sprintf(text, "%08x", cl->p->hash);
    }
    hks_pushstring(L, text);
    return 1;
}

#ifndef T6_NX
// T6Index.SplitPick(reset) -> the device that has just pressed A (0-3, the XInput slot) or ENTER (4, the
// keyboard), -1 for none: the SPLIT-SCREEN player picker (hks_lib_package.cpp, T6RSplitPlayers). reset:
// the buttons held now do not count (cl_splitscreen_pc/cl_splitscreen_pad.cpp).
extern "C" int CL_SplitPad_PickPressed(int reset);
static int LUI_ServerBrowser_SplitPick(lua_State *L)
{
    hks_pushnumber(L, (float)CL_SplitPad_PickPressed(hks_gettop(L) >= 1 && hks_toboolean(L, 1) ? 1 : 0));
    return 1;
}
#endif

#ifndef T6_NX
// The BARRACKS/AAR diagnostics also go to jf_diag.txt: the engine log loses its tail on shutdown.
extern void JF_DiagWriteString(const char *text);
// NOT RETAIL: the set rebuilt from the catalogue for the missing EMBLEMSET asset
// (lui_cod_mp_seam_client.cpp).
extern "C" void LUI_CoD_MPSeam_EmblemCatalogSet(void);
#endif

#ifndef T6_NX
// NOT RETAIL (diagnostic, 2026-12-02): where the emblem set should come from. The loader never ran
// for the zones this client loads (no "[emblem] Load_EmblemSetPtr" line in the log), so ask the DB
// for the asset by name. DB_FindXAssetEntry is the safe lookup: DB_FindXAssetHeader would try to
// create a default entry and Com_Error(ERR_DROP) because the only default candidate is this same
// missing name. Runs on the main thread, once per Barracks open, after common_mp is in.
static void EmblemSet_DiagLookup(void)
{
    XAssetEntry *entry = DB_FindXAssetEntry(ASSET_TYPE_EMBLEMSET, (char *)"emblemset");
    if (entry == (XAssetEntry *)0) {
        Com_Printf(0, "[emblem] db: nenhum asset 'emblemset' nas zonas carregadas (s_emblemSet %s)\n",
                   s_emblemSet != (EmblemSet *)0 ? "set" : "NULL");
        // NOT RETAIL (2026-12-02): the asset is not in these game files (OpenAssetTools lists every
        // MP fastfile with no EMBLEM_SET), so the CALLING CARDS screen would stay empty forever.
        // Publish the set rebuilt from mp/emblemsOrBackings.csv instead
        // (lui_cod_mp_seam_client.cpp).
        LUI_CoD_MPSeam_EmblemCatalogSet();
        return;
    }
    {
        EmblemSet *set = (EmblemSet *)entry->asset.header.emblemSet;
        Com_Printf(0, "[emblem] db: 'emblemset' zona %d, icons %d, backgrounds %d, s_emblemSet %s\n",
                   (int)entry->zoneIndex,
                   set != (EmblemSet *)0 ? set->iconCount : -1,
                   set != (EmblemSet *)0 ? set->backgroundCount : -1,
                   s_emblemSet != (EmblemSet *)0 ? "set" : "NULL");
        if (s_emblemSet == (EmblemSet *)0 && set != (EmblemSet *)0) {
            s_emblemSet = set;
            Com_Printf(0, "[emblem] s_emblemSet <- asset 'emblemset' (icons %d backgrounds %d)\n",
                       set->iconCount, set->backgroundCount);
        }
    }
}
#endif

// T6Index.Log(message): to the console.
static int LUI_ServerBrowser_Log(lua_State *L)
{
    const char *message = (const char *)0;

    if (hks_gettop(L) >= 1 && hks_lua_type(L, 1) == HKS_TSTRING) {
        message = hks_tolstring(L, hks_index2adr(L, 1), (size_t *)0);
    }
    Com_Printf(0, (char *)"[client] LUI: %s\n", message != (const char *)0 ? message : "(no message)");
#ifndef T6_NX
    // Short and rare: the BARRACKS guard installs/clicks and the AAR decision survive the log tail.
    if (message != (const char *)0 &&
        (strncmp((char *)message, (char *)"BARRACKS:", 9) == 0 || strncmp((char *)message, (char *)"AAR:", 4) == 0)) {
        JF_DiagWriteString(message);
    }
    // NOT RETAIL (diagnostic, 2026-12-02): the Barracks is open, so every frontend zone (common_mp
    // included) is in the DB. Answers whether "emblemset" exists at all and publishes it if it does.
    if (message != (const char *)0 && strcmp((uchar *)message, (uchar *)"BARRACKS: open -> opened") == 0) {
        EmblemSet_DiagLookup();
    }
#endif
#ifdef T6_NX
    // The browser and Find Match decisions, in the log of every build. Capped: these are rare events.
    static int s_logged;
    if (s_logged < 300 && message != (const char *)0) {
        ++s_logged;
        nx_issue_log(va((char *)"[lui] %s", message));
    }
#endif
    return 0;
}

extern "C" void UNC_UploadHeatmapImage(GfxImage *image,const unsigned char *pixels);
static GfxImage s_uncPopulationImage;

// Renderer/UI teardown invalidates the GPU object while retaining the network's CPU snapshot.
extern "C" void LUI_ReleaseUNCHeatmap(void)
{
    if (!s_uncPopulationImage.texture.basemap) return;
    R_SyncRenderThread();
    if (rgp.heatMapImage==&s_uncPopulationImage) rgp.heatMapImage=0;
    Image_Release(&s_uncPopulationImage);
    memset((uchar *)&s_uncPopulationImage,0,sizeof(s_uncPopulationImage));
}

static void LUI_RasterizeUNCHeatmap(const unsigned char *cells,unsigned char *pixels)
{
    memset(pixels, 0, 1024*1024*4);
    const float radius = 2.0f; // angular radius in degrees
    for (int row=0; row<18; ++row) for (int col=0; col<36; ++col) {
        const unsigned char strength = cells[row*36+col];
        if (!strength) continue;
        const float latitude = -85.0f+row*10.0f;
        const float scale = sinf((90.0f-latitude)*0.01745329252f);
        const float cx = (col+0.5f)*1024.0f/36.0f;
        const float cy = (17.5f-row)*1024.0f/18.0f;
        const int rx = (int)(radius*1024.0f/(360.0f*scale))+1;
        const int ry = (int)(radius*1024.0f/180.0f)+1;
        for (int y=(int)cy-ry; y<=(int)cy+ry; ++y) {
            if (y<0 || y>=1024) continue;
            for (int x=(int)cx-rx; x<=(int)cx+rx; ++x) {
                const float dx=(x+0.5f-cx)*360.0f/1024.0f*scale/radius;
                const float dy=(y+0.5f-cy)*180.0f/1024.0f/radius;
                const float distance=dx*dx+dy*dy;
                if (distance>=1.0f) continue;
                // Bright center, smooth glow fading to transparent.
                const float fade=1.0f-distance;
                const unsigned char value=(unsigned char)(strength*fade*fade);
                const int p=(y*1024+((x+1024)%1024))*4;
                if (value>pixels[p])
                    pixels[p]=pixels[p+1]=pixels[p+2]=pixels[p+3]=value;
            }
        }
    }
}

// T6Index.Heatmap(image) -> freshness, located, age, material/texture readiness.
static int LUI_ServerBrowser_Heatmap(lua_State *L)
{
    static unsigned char previous[648];
    static unsigned char pixels[1024*1024*4];
    unsigned char cells[648];unsigned int generation;int located,age;
    const int status=NetDirectIndex_Heatmap(cells,&generation,&located,&age);
    bool ready=false;
    LUIElement *element=LUI_ToElement(L,1);
    if (element) {
        Material *base=Material_Register_FastFile((char *)"unc_population_globe",7,true,-1);
        if (base && base->info.name && I_strcmp(base->info.name,(char *)"unc_population_globe")==0) {
            bool changed=!s_uncPopulationImage.texture.basemap;
            for (int i=0;i<648;++i) if (previous[i]!=cells[i]) changed=true;
            if (changed) {
                LUI_RasterizeUNCHeatmap(cells,pixels);
                UNC_UploadHeatmapImage(&s_uncPopulationImage,pixels);
                if (s_uncPopulationImage.texture.basemap) memcpy(previous,cells,648);
            }
            if (s_uncPopulationImage.texture.basemap) {
                rgp.heatMapImage=&s_uncPopulationImage;
                element->material=base;ready=true;
            }
        }
    }
    hks_pushnumber(L,(float)status);hks_pushnumber(L,(float)located);hks_pushnumber(L,(float)age);
    hks_pushboolean(L,ready);
    return 4;
}

static void LUI_ServerBrowser_SetFunction(lua_State *L, int table, const char *name, hks_CFunction function,
                                          const char *debugName)
{
    hks_pushcclosure(L, function, 0, debugName, 0);
    hks_setfield(L, table, name);
}

extern "C" void LUI_InjectServerBrowser_Install(lua_State *L)
{
    const char *error;
    int top;
    int cod;
    int table;
    int status;

    if (L == (lua_State *)0) {
        return;
    }
    // require("T6.IndexServerBrowser") tries ui_mp/t6/ (MP) or ui/t6/ first.
    HKS_RegisterBuiltinLuaFile_NotRetail("ui_mp/t6/indexserverbrowser.lua", s_luaIndexBrowser);
    HKS_RegisterBuiltinLuaFile_NotRetail("ui/t6/indexserverbrowser.lua", s_luaIndexBrowser);
    HKS_RegisterBuiltinLuaFile_NotRetail("ui_mp/t6/unboundpcserverlist.lua", s_luaServerList);
    HKS_RegisterBuiltinLuaFile_NotRetail("ui/t6/unboundpcserverlist.lua", s_luaServerList);
    top = hks_gettop(L);
    // CoD.T6Index, not a global: LUI's globals are strict ("LUI Panic: Tried to
    // create global variable", a fatal error), as every retail module knows.
    hks_getfield(L, HKS_GLOBALSINDEX, "CoD");
    cod = hks_gettop(L);
    if (hks_lua_type(L, cod) != HKS_TTABLE) {
        Com_PrintError(0, (char *)"^1[client] LUI: no CoD table; the SERVER BROWSER button is not installed\n");
        hks_settop(L, top);
        return;
    }
    hks_createtable(L, 0, 25);
    table = hks_gettop(L);
    LUI_ServerBrowser_SetFunction(L,table,"Heatmap",LUI_ServerBrowser_Heatmap,"(T6Index.Heatmap NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Status", LUI_ServerBrowser_Status, "(T6Index.Status NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Playlist", LUI_ServerBrowser_Playlist, "(T6Index.Playlist NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "PlaylistLatest", LUI_ServerBrowser_PlaylistLatest, "(T6Index.PlaylistLatest NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "MatchmakingConfig", LUI_ServerBrowser_MatchmakingConfig, "(T6Index.MatchmakingConfig NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "MapAvailable", LUI_ServerBrowser_MapAvailable, "(T6Index.MapAvailable NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Count", LUI_ServerBrowser_Count, "(T6Index.Count NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Entry", LUI_ServerBrowser_Entry, "(T6Index.Entry NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "JoinText", LUI_ServerBrowser_JoinText, "(T6Index.JoinText NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "ClearJoinText", LUI_ServerBrowser_ClearJoinText,
                                  "(T6Index.ClearJoinText NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Log", LUI_ServerBrowser_Log, "(T6Index.Log NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "ProtoHash", LUI_ServerBrowser_ProtoHash, "(T6Index.ProtoHash NOT RETAIL)");
#ifndef T6_NX
    LUI_ServerBrowser_SetFunction(L, table, "SplitPick", LUI_ServerBrowser_SplitPick, "(T6Index.SplitPick NOT RETAIL)");
#endif
    LUI_ServerBrowser_SetFunction(L, table, "Rejoin", LUI_ServerBrowser_Rejoin, "(T6Index.Rejoin NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "MatchmakingRestart", LUI_ServerBrowser_MatchmakingRestart, "(T6Index.MatchmakingRestart NOT RETAIL)");
#if defined(_WIN32) && !defined(T6_NX)
    LUI_ServerBrowser_SetFunction(L, table, "Achievement", LUI_ServerBrowser_Achievement, "(T6Index.Achievement NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "ZombieProgress", LUI_ServerBrowser_ZombieProgress, "(T6Index.ZombieProgress NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "ClaimTokens", LUI_ServerBrowser_ClaimTokens, "(T6Index.ClaimTokens NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "TokensClaimed", LUI_ServerBrowser_TokensClaimed, "(T6Index.TokensClaimed NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "UnlockTokens", LUI_ServerBrowser_UnlockTokens, "(T6Index.UnlockTokens NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "ItemPrice", LUI_ServerBrowser_ItemPrice, "(T6Index.ItemPrice NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "LeaderboardLoad", LUI_ServerBrowser_LeaderboardLoad, "(T6Index.LeaderboardLoad NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "LeaderboardSave", LUI_ServerBrowser_LeaderboardSave, "(T6Index.LeaderboardSave NOT RETAIL)");
#if defined(_WIN32) && !defined(T6_NX) && !defined(__ANDROID__)
    LUI_ServerBrowser_SetFunction(L, table, "Motd", unc_motd::binding, "(T6Index.Motd)");
#endif
    LUI_ServerBrowser_SetFunction(L, table, "Progress", LUI_ServerBrowser_Progress, "(T6Index.Progress NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Prestige", LUI_ServerBrowser_Prestige, "(T6Index.Prestige NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "CacLock", LUI_ServerBrowser_CacLock, "(T6Index.CacLock NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "ClassLock", LUI_ServerBrowser_ClassLock, "(T6Index.ClassLock NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "ScorestreaksLock", LUI_ServerBrowser_ScorestreaksLock, "(T6Index.ScorestreaksLock NOT RETAIL)");
#endif
    LUI_ServerBrowser_SetFunction(L, table, "MatchmakingResume", LUI_ServerBrowser_MatchmakingResume, "(T6Index.MatchmakingResume NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Total", LUI_ServerBrowser_Total, "(T6Index.Total NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "PinAsk", LUI_ServerBrowser_PinAsk, "(T6Index.PinAsk NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Lobby", LUI_ServerBrowser_Lobby, "(T6Index.Lobby NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "SetLobby", LUI_ServerBrowser_SetLobby, "(T6Index.SetLobby NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "LobbyStatus", LUI_ServerBrowser_LobbyStatus, "(T6Index.LobbyStatus NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "ToggleReady", LUI_ServerBrowser_ToggleReady, "(T6Index.ToggleReady NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "LobbyUnlockAll", LUI_ServerBrowser_LobbyUnlockAll, "(T6Index.LobbyUnlockAll NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "SetLobbyUnlockAll", LUI_ServerBrowser_SetLobbyUnlockAll, "(T6Index.SetLobbyUnlockAll NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Player", LUI_ServerBrowser_Player, "(T6Index.Player NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Kick", LUI_ServerBrowser_Kick, "(T6Index.Kick NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "PlayerVoice", LUI_ServerBrowser_PlayerVoice, "(T6Index.PlayerVoice NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "ToggleMute", LUI_ServerBrowser_ToggleMute, "(T6Index.ToggleMute NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "VoiceInit", LUI_ServerBrowser_VoiceInit, "(T6Index.VoiceInit NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "VoiceDeviceCount", LUI_ServerBrowser_VoiceDeviceCount, "(T6Index.VoiceDeviceCount NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "VoiceDeviceName", LUI_ServerBrowser_VoiceDeviceName, "(T6Index.VoiceDeviceName NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "RandomPin", LUI_ServerBrowser_RandomPin, "(T6Index.RandomPin NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "JoinBusy", LUI_ServerBrowser_JoinBusy, "(T6Index.JoinBusy NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "CancelJoin", LUI_ServerBrowser_CancelJoin, "(T6Index.CancelJoin NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Online", LUI_ServerBrowser_Online, "(T6Index.Online NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "UncProbe", LUI_ServerBrowser_UncProbe, "(T6Index.UncProbe NOT RETAIL)");
#ifdef T6_NX
    LUI_ServerBrowser_SetFunction(L, table, "UpdateStatus", LUI_ServerBrowser_UpdateStatus, "(T6Index.UpdateStatus NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "UpdateCommand", LUI_ServerBrowser_UpdateCommand, "(T6Index.UpdateCommand NOT RETAIL)");
#endif
    LUI_ServerBrowser_SetFunction(L, table, "Recent", LUI_ServerBrowser_Recent, "(T6Index.Recent NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "TextBegin", LUI_ServerBrowser_TextBegin, "(T6Index.TextBegin NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "TextEnd", LUI_ServerBrowser_TextEnd, "(T6Index.TextEnd NOT RETAIL)");
    LUI_ServerBrowser_SetFunction(L, table, "Text", LUI_ServerBrowser_Text, "(T6Index.Text NOT RETAIL)");
    // T6Index.findMatchEnabled: FIND MATCH (matchmaking) in the ONLINE lobby and the ONLINE screen. On for
    // PC; off on the Switch for now (2026-11-02). Decided here, at compile time, because the Lua can not
    // tell the platforms apart (a missing Engine.X is a stub, never nil).
#ifdef T6_NX
    hks_pushboolean(L, 0);
#else
    hks_pushboolean(L, 1);
#endif
    hks_setfield(L, table, "findMatchEnabled");
    hks_setfield(L, cod, "T6Index");
    hks_getfield(L, HKS_GLOBALSINDEX, "require");
    if (hks_lua_type(L, -1) == HKS_TNIL) {
        Com_PrintError(0, (char *)"^1[client] LUI: no require(); the SERVER BROWSER button is not installed\n");
        hks_settop(L, top);
        return;
    }
    hks_pushstring(L, "T6.IndexServerBrowser");
    status = hksi_lua_pcall(L, 1, 0, 0);
    if (status != 0) {
        error = hks_lua_type(L, -1) == HKS_TSTRING ? hks_tolstring(L, hks_index2adr(L, hks_gettop(L)), (size_t *)0) : "";
        Com_PrintError(0, (char *)"^1[client] LUI: the SERVER BROWSER module failed to load (%d): %s\n", status,
                       error != (const char *)0 ? error : "");
    } else {
        Com_Printf(0, (char *)"[client] LUI: SERVER BROWSER installed behind the main menu's ONLINE\n");
    }
    hks_settop(L, top);
}

#endif // BO2_NOT_RETAIL && !HKS_STANDALONE
