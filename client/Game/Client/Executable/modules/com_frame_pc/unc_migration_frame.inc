#if BO2_NOT_RETAIL && defined(_WIN32) && !defined(T6_NX)
#include "unc_direct_migration.h"
#include "unc_net_version.h"
#include "unc_migration_listing.h"
#include "migration_admission.h"
#include "../net_direct_pc/net_direct_socket.h"

bool G_StageLocalMigrationCheckpoint(const SaveHeader &header, const uchar *body, unsigned size);
void G_DiscardLocalMigrationCheckpoint();
void SV_ShutdownForDirectMigrationQA();
extern "C" bool CL_Client_ShowDirectMigrationScreen();
extern "C" void CL_Client_DismissDirectMigrationScreen(bool activeMatch);
extern "C" void CL_SCR_UpdateScreen(void);

struct CL_MigrationQAProgress {
    int playerSlot;
    int restoredFrame;
    bool isHost;
    UNC_MigrationListing listing;
};
static CL_MigrationQAProgress s_migrationQAProgress = {-1, 0, false, {}};
static bool s_listenLeavePending;
static bool s_listenLeaveDisconnect;
// MIGRATION-ROUTE-20261209 (SoldadoGhost): these sessions all run on the System Link session mode, so a former host
// that handed its match off slept its lobby party and came back to the System Link room. Remember, when the
// handoff starts, whether the match came from the Server Browser (listed on the index) or Matchmaking (a
// playlist); only then leave the lobby party so the frontend returns to the Multiplayer menu. A plain System Link
// match keeps the original route.
static bool s_listenLeaveOnlineOrigin;
extern "C" bool NetDirect_HostSessionIsOnline(void);
static bool CL_ListenLeaveIsOnlineOrigin()
{
    dvar_t *playlist = Dvar_FindVar((char *)"net_matchmaking_playlist");
    return NetDirect_HostSessionIsOnline() || (playlist && Dvar_GetString(playlist)[0]);
}
static bool s_waitForLanReady;
static unsigned s_lanOfferTime;

void LUI_TriggerDirectListenLeaveQA();
void Com_ClientLeaveMigratedMatch();

static void CL_CheckDirectListenLeaveQA()
{
    static bool triggered;
    if (triggered || !Dvar_GetBool(com_sv_running) ||
        (!NetDirectSock_IsTestLoopback() && !UNC_DirectMigrationLanTestEnabled())) return;
    dvar_t *test = Dvar_FindVar("unc_test_pause_leave");
    if (!test || I_strcmp(Dvar_GetVariantString(test), "1") != 0 ||
        !UNC_DirectMigrationCanLeave()) return;
    FILE *request = fopen(va("%s/qa-pause-leave.ready", Dvar_GetString(fs_homepath)), "rb");
    if (!request) return;
    fclose(request);
    triggered = true;
    LUI_TriggerDirectListenLeaveQA();
}

bool CL_RequestDirectListenLeave()
{
    if (s_listenLeavePending) return true;
    if (clientUIActives[0].connectionState != CA_ACTIVE || !clientConnections ||
        clientConnections[0].netchan.remoteAddress.type != NA_LOOPBACK ||
        !Dvar_GetBool(com_sv_running)) return false;
    extern bool UNC_DirectMigrationLanTestEnabled();
    const bool onlineOrigin = CL_ListenLeaveIsOnlineOrigin();   // before the handoff retires the listing
    if (UNC_DirectMigrationLanTestEnabled()) {
        if (!Sys_IsMainThread() || !UNC_DirectMigrationCanLeave()) return false;
        extern void SV_FenceUNCMigrationDonor();
        SV_FenceUNCMigrationDonor();
        Com_Printf(25, "[migration] LAN donor stopped gameplay before Offer at %u ms\n", timeGetTime());
        // Leave even if the plan became unusable while draining the last
        // server frame. An old donor must never resume after releasing it.
        s_lanOfferTime = timeGetTime();
        s_waitForLanReady = UNC_DirectMigrationHandoff(false);
    } else if (!UNC_DirectMigrationHandoff(false)) return false;
    s_listenLeavePending = true;
    s_listenLeaveOnlineOrigin = onlineOrigin;
    Com_Printf(0, "[migration] listen-host leave handed off (%s origin)\n",
               s_listenLeaveOnlineOrigin ? "online" : "System Link");
    Com_Printf(0, "[migration] Stock pause menu confirmed listen-host leave\n");
    return true;
}

// MIGRATION-LEAVE-20261209 (SoldadoGhost 3a55bfd, adapted to ToeKnee's handoff only): the host confirmed "Leave
// game" while the standby plan was not ready yet (the first ~20 s of a match, or a checkpoint the successor has
// not acknowledged). The stock leave then sends "endround" and ends the match for everyone. Instead the leave is
// held: the pause menu's hook (lui_cod_init.cpp) retries the handoff every 250 ms; when the roster is gone or
// after 30 s it runs the stock leave after all, so the host is never trapped in the match.
// HOLDLEAVE-20261215 (SoldadoGhost 927fc9ea): 30 s, was 15 s; a Zombies plan commit took about 19 s.
static unsigned s_heldListenLeaveAt;   // 0, or when the leave was put on hold

bool CL_HoldDirectListenLeave()
{
    extern bool UNC_DirectMigrationStandbyHost();
    if (s_listenLeavePending || !Dvar_GetBool(com_sv_running) ||
        clientUIActives[0].connectionState != CA_ACTIVE || !UNC_DirectMigrationStandbyHost()) return false;
    if (!s_heldListenLeaveAt) {
        s_heldListenLeaveAt = timeGetTime() | 1u;
        Com_Printf(0, "[migration] leave held: the standby migration plan is not ready yet; retrying\n");
    }
    return true;
}

// MMLEAVE-20261215: in a matchmaking match the host's Leave game never ends the match (the stock FinishEndGame
// sends "endround"). When no handoff was possible:
// - the players hold a committed migration plan: the host fences its server and leaves without the final message,
//   and the players elect the planned new host when it goes silent (UNC_DirectMigrationAbandonForElection);
// - otherwise: a plain disconnect; the players get the host's final message and leave the match.
// Returns false when this is not the host of a running match (the caller then runs the stock leave).
bool UNC_DirectMigrationAbandonForElection();
bool CL_LeaveMatchmakingAsHost()
{
    if (s_listenLeavePending) return true;
    if (!Sys_IsMainThread() || clientUIActives[0].connectionState != CA_ACTIVE || !clientConnections ||
        clientConnections[0].netchan.remoteAddress.type != NA_LOOPBACK || !Dvar_GetBool(com_sv_running)) return false;
    s_heldListenLeaveAt = 0;
    const bool onlineOrigin = CL_ListenLeaveIsOnlineOrigin();
    if (UNC_DirectMigrationAbandonForElection()) {
        extern void SV_FenceUNCMigrationDonor();
        SV_FenceUNCMigrationDonor();
        s_waitForLanReady = false;
        s_listenLeavePending = true;
        s_listenLeaveOnlineOrigin = onlineOrigin;
        Com_Printf(0, "[migration] matchmaking leave: disconnecting without ending the match\n");
        return true;
    }
    Com_Printf(0, "[migration] matchmaking leave: no migration plan; disconnecting\n");
    Cbuf_AddText((LocalClientNum_t)0, (char *)"disconnect\n");
    return true;
}

// 0: nothing more to do (handed off, or no longer hosting this match); 1: still holding; 2: run the stock leave.
int CL_ServiceHeldListenLeave()
{
    if (!s_heldListenLeaveAt) return 0;
    extern bool UNC_DirectMigrationStandbyHost();
    const unsigned held = timeGetTime() - s_heldListenLeaveAt;
    if (!Dvar_GetBool(com_sv_running) || clientUIActives[0].connectionState != CA_ACTIVE) {
        s_heldListenLeaveAt = 0;
        return 0;
    }
    if (UNC_DirectMigrationStandbyHost() && CL_RequestDirectListenLeave()) {
        s_heldListenLeaveAt = 0;
        Com_Printf(0, "[migration] held leave released to the standby handoff after %u ms\n", held);
        return 0;
    }
    if (UNC_DirectMigrationStandbyHost() && held < 30000) return 1;   // HOLDLEAVE-20261215
    s_heldListenLeaveAt = 0;
    Com_Printf(0, "[migration] held leave: no handoff after %u ms; leaving the stock way\n", held);
    return 2;
}

// NOT RETAIL (2026-12-15): quitting the game while hosting a match with a standby successor hands the match
// off first, as the pause menu's Leave game does; the game closes after that. Retail does the same for its
// own online host migration (Com_Quit_f: hostmigration_start + com_quitAfterHostMigrates), whose session
// test a UNC match does not pass, so a host that closed the game (Quit, the window's close box) ended the
// match for everyone ("EXE_SERVERQUIT"). Com_Quit_f asks CL_QuitHandoff_NotRetail (g_uncQuitHandoff_NotRetail,
// common.cpp) first; CL_ServiceQuitHandoff runs the real quit when the leave is done.
static bool s_quitHandoff;          // a quit is waiting for the handoff
static bool s_quitHandoffHeld;      // ...through the held leave (the plan was not ready yet)
static bool s_quitHandoffRelease;   // the next Com_Quit_f quits for real
static unsigned s_quitHandoffAt;    // when the quit came
static unsigned s_quitHandoffLeftAt;   // when the leave was over (0 = not yet)
#define CL_QUIT_HANDOFF_LIMIT_MS 90000   // held leave up to 30 s, then the LAN donor waits up to 45 s for Ready
#define CL_QUIT_HANDOFF_GRACE_MS 1500    // the last packets after the leave, before the process ends

static void CL_ReleaseQuitHandoff(const char *why)
{
    s_quitHandoffRelease = true;
    s_quitHandoff = false;
    s_quitHandoffHeld = false;
    Com_Printf(0, "[migration] quit: %s; closing the game\n", why);
    Cbuf_AddText((LocalClientNum_t)0, (char *)"quit\n");
}

bool UNC_DirectMigrationStandbyHost();   // C++ linkage (net_direct); not declared inside the extern "C" function

extern "C" bool CL_QuitHandoff_NotRetail(void)
{
    if (s_quitHandoffRelease) return false;
    if (s_quitHandoff) {
        // The quit event stays set and comes back every frame: keep waiting, up to the limit.
        if (timeGetTime() - s_quitHandoffAt < CL_QUIT_HANDOFF_LIMIT_MS) return true;
        s_quitHandoffRelease = true;
        Com_Printf(0, "[migration] quit: no handoff after %u ms; closing the game\n", timeGetTime() - s_quitHandoffAt);
        return false;
    }
    if (!Sys_IsMainThread()) return false;
    if (!Dvar_GetBool(com_sv_running) || clientUIActives[0].connectionState != CA_ACTIVE ||
        !UNC_DirectMigrationStandbyHost()) return false;
    if (CL_RequestDirectListenLeave()) {
        s_quitHandoffHeld = false;
    } else if (CL_HoldDirectListenLeave()) {
        s_quitHandoffHeld = true;
    } else {
        return false;
    }
    s_quitHandoff = true;
    s_quitHandoffAt = timeGetTime();
    s_quitHandoffLeftAt = 0;
    Com_Printf(0, "[migration] quit: handing the match off before the game closes%s\n",
               s_quitHandoffHeld ? " (waiting for the standby plan)" : "");
    return true;
}

// Installed before main: common.cpp's pointer is zero-initialised, so this runs after it is set to 0.
extern "C" bool (*g_uncQuitHandoff_NotRetail)(void);
static struct CL_QuitHandoffInstall {
    CL_QuitHandoffInstall() { g_uncQuitHandoff_NotRetail = CL_QuitHandoff_NotRetail; }
} s_quitHandoffInstall;

// Each frame, before CL_ApplyDirectListenLeave (which leaves through Com_Error and does not come back).
static void CL_ServiceQuitHandoff()
{
    if (!s_quitHandoff) return;
    const unsigned now = timeGetTime();
    if (now - s_quitHandoffAt >= CL_QUIT_HANDOFF_LIMIT_MS) {
        CL_ReleaseQuitHandoff("the handoff did not finish in time");
        return;
    }
    if (s_quitHandoffHeld) {
        const int held = CL_ServiceHeldListenLeave();
        if (held == 1) return;
        s_quitHandoffHeld = false;
        // MMLEAVE-20261215: a matchmaking host that closes the game disconnects first, as its Leave game does
        // (the players elect the planned new host, or leave); the quit follows once it has left.
        extern bool CL_InMatchmakingMatch_NotRetail();
        if (held == 2 && CL_InMatchmakingMatch_NotRetail() && CL_LeaveMatchmakingAsHost()) return;
        if (held == 2) {
            CL_ReleaseQuitHandoff("no standby plan in time");
            return;
        }
    }
    if (s_listenLeavePending) return;   // CL_ApplyDirectListenLeave leaves this frame or after the LAN Ready
    if (Dvar_GetBool(com_sv_running) && clientUIActives[0].connectionState == CA_ACTIVE) return;
    if (!s_quitHandoffLeftAt) s_quitHandoffLeftAt = now | 1u;
    if (now - s_quitHandoffLeftAt < CL_QUIT_HANDOFF_GRACE_MS) return;
    CL_ReleaseQuitHandoff("the match was handed off");
}

bool SV_UNCMigrationDonorFenced();
void NetDirect_PumpFencedDonorStandby();   // net_direct_client.cpp: the fenced server no longer reads the socket

static void CL_ApplyDirectListenLeave()
{
    if (!s_listenLeavePending) return;
    if (s_waitForLanReady) {
        if (SV_UNCMigrationDonorFenced()) NetDirect_PumpFencedDonorStandby();
        extern bool UNC_DirectMigrationLanDonorSawReady();
        const bool ready = UNC_DirectMigrationLanDonorSawReady();
        const unsigned elapsed = timeGetTime() - s_lanOfferTime;
        if (!ready && elapsed < 45000 && Dvar_GetBool(com_sv_running)) return;
        Com_Printf(25, "[migration] LAN donor %s after %u ms\n", ready ? "received Ready" : "ended without Ready", elapsed);
        s_waitForLanReady = false;
    }
    s_listenLeavePending = false;
    s_listenLeaveDisconnect = true;
    Com_Error(ERR_DISCONNECT, "%s", "");
}

void G_LogMigrationZombieSeats(const char *phase);

static void CL_UpdateDirectMigrationScreen()
{
    const bool active = clientUIActives[0].connectionState == CA_ACTIVE;
    /* NOT RETAIL (2026-12-05): says once per host which build it runs, so a refused migration
       names the reason instead of just not happening. */
    if (active) UNC_NetAnnounceHostVersion();
    if (active && UNC_DirectMigrationPending()) {
        // Draw the stock overlay before a local winner enters native restore.
        if (CL_Client_ShowDirectMigrationScreen()) CL_SCR_UpdateScreen();
    } else if (s_migrationQAProgress.playerSlot < 0) {
        CL_Client_DismissDirectMigrationScreen(active);
    }
}

static bool CL_AttachMigrationListing(SaveHeader &header)
{
    UNC_MigrationListing listing = {};
    return UNC_DirectMigrationCaptureListing(listing) &&
           UNC_MigrationListingCodec::Encode(header.description, listing);
}

static void CL_ReportMigrationQAProgress()
{
#if BO2_ZM
    auto *migrationQA = Dvar_FindVar("unc_test_hostmigration");
    static unsigned nextSeatSample = 0;
    if (s_migrationQAProgress.playerSlot < 0 && migrationQA && NetDirectSock_IsTestLoopback() &&
        clientUIActives[0].connectionState == CA_ACTIVE && Dvar_GetBool(com_sv_running) &&
        I_strcmp(Dvar_GetVariantString(migrationQA), "1") == 0) {
        const unsigned now = timeGetTime();
        if (!nextSeatSample || static_cast<int>(now - nextSeatSample) >= 0) {
            nextSeatSample = now + 3000;
            SV_WaitServer();
            G_LogMigrationZombieSeats("capture");
        }
    }
#endif
    if (s_migrationQAProgress.playerSlot < 0) return;
    const auto state = clientUIActives[0].connectionState;
    if (state == CA_DISCONNECTED) {
        s_migrationQAProgress = {-1, 0, false, {}};
        return;
    }
    if (state != CA_ACTIVE || !clientConnections ||
        clientConnections[0].clientNum != s_migrationQAProgress.playerSlot) return;

    if (s_migrationQAProgress.isHost) {
        if (!Dvar_GetBool(com_sv_running) || level.framenum <= s_migrationQAProgress.restoredFrame) return;
        SV_WaitServer();
        G_LogMigrationZombieSeats("active");
        // The checkpoint reader finishes before the new listen client has
        // consumed its first snapshot. Keep the donor running until then.
        UNC_DirectMigrationReady(true);
        if (!UNC_DirectMigrationApplyListing(s_migrationQAProgress.listing))
            Com_PrintWarning(25, "[migration] Saved listing could not be applied. Current match remains unlisted.\n");
        if (s_migrationQAProgress.listing.advertised)
            Com_Printf(0, "[migration] QA listing capacity=%d occupied=%d active=%d\n",
                       G_MigrationAdmissionCapacity(), G_MigrationListingOccupancy(), SV_CountClients());
        Com_Printf(25, "[migration] QA resumed host slot %d at frame %d (checkpoint frame %d)\n",
                   s_migrationQAProgress.playerSlot, level.framenum, s_migrationQAProgress.restoredFrame);
    } else {
        if (Dvar_GetBool(com_sv_running)) return;
        Com_Printf(25, "[migration] QA resumed peer in restored slot %d\n", s_migrationQAProgress.playerSlot);
    }
    s_migrationQAProgress = {-1, 0, false, {}};
}

static bool CL_IsMigrationQAAddress(const netadr_t &address)
{
    // STANDBY-20261206 (SoldadoGhost): Toeknee's loopback fixture, or a private endpoint when the session gate is
    // open (two machines on one network).
    return UNC_DirectMigrationFollowerEndpoint(address);
}

static void CL_BeginDirectMigrationReconnect(XSESSION_INFO &session, const netadr_t &address)
{
    netadr_t server = address;
    // Roster addresses point at client net channels. Direct game packets
    // encode the destination net channel separately from the UDP endpoint.
    // A getchallenge sent to NS_CLIENT1 never reaches SV_DirectConnect.
    server.localNetID = NS_MAXCLIENTS;
    CL_Migrate(LOCAL_CLIENT_0, &session, server);
    if (server.type == NA_IP) {
        I_strncpyz(cls.servername, NET_AdrToString(server), sizeof(cls.servername));
        // A migration continues on the already mounted map. Use the same
        // preloaded-map path as a direct join so CL_DownloadsComplete keeps
        // the replacement's gamestate through cgame initialization.
        clientUIActives[0].flags |= 1 << 3;
    }
    // As in ordinary listen-map startup, activate the newly allocated local
    // client and put the first handshake packet in its queue immediately.
    CL_LocalClient_SetActive(LOCAL_CLIENT_0, true);
    clientUIActives[0].flags |= 2;
    CL_CheckForResend(LOCAL_CLIENT_0);
    Com_Printf(25, "[migration] QA reconnect handshake state=%d packets=%d addressType=%d\n",
               clientUIActives[0].connectionState, clientConnections[0].connectPacketCount, address.type);
}

static bool CL_CanApplyMigrationQA(const UNC_DirectMigrationDecision &decision)
{
    // NOT RETAIL: the last gate before a native restore. A host on another build never reaches it.
    if (!UNC_NetHostVersionCurrent()) return false;
    // Native save readers can rebuild pointers and execute restored script.
    // Require a developer-launched, same-machine fixture on both endpoints.
    dvar_t *test = Dvar_FindVar("unc_test_hostmigration");
    const bool lan = decision.rosterEpoch && UNC_DirectMigrationLanTestEnabled();
    // MIGRATION-NORMAL-20261209 (SoldadoGhost): a committed roster plan (rosterEpoch) is authorised by the session
    // gate plus the address/connection checks below; only the loopback fixture still needs its test dvar.
    if ((decision.rosterEpoch ? !lan : !NetDirectSock_IsTestLoopback()) ||
        (!decision.rosterEpoch && (!test || I_strcmp(Dvar_GetVariantString(test), "1") != 0)) ||
        !CL_IsMigrationQAAddress(decision.previousHost) || !CL_IsMigrationQAAddress(decision.candidate) ||
        !clientConnections || clientUIActives[0].connectionState != CA_ACTIVE) return false;
    const netadr_t &connectedHost = clientConnections[0].netchan.remoteAddress;
    if (decision.localDonor) {
        return decision.plannedQuality && !decision.localWinner && connectedHost.type == NA_LOOPBACK &&
               Dvar_GetBool(com_sv_running);
    }
    return CL_IsMigrationQAAddress(connectedHost) && decision.previousHost.port == connectedHost.port &&
           !Dvar_GetBool(com_sv_running);
}

static bool CL_BindRestoredMigrationSeats(const UNC_DirectMigrationDecision &decision, int localSlot)
{
    const int count = Dvar_GetInt(com_maxclients);
    if (count <= localSlot || count > 18 || count > svs.clientCount) return false;

    netadr_t addresses[18] = {};
    ulong64 xuids[18] = {};
    addresses[localSlot].type = NA_LOOPBACK;
    addresses[localSlot].localNetID = NS_CLIENT1;
    xuids[localSlot] = decision.xuid;
    for (unsigned i = 0; i < decision.survivorCount; ++i) {
        const UNC_DirectMigrationMember &member = decision.survivors[i];
        if (member.xuid == decision.xuid) {
            if (member.slot != localSlot) return false;
            continue;
        }
        // The donor derives this roster from its active server client slots.
        // The stats payload can carry a different profile owner in a LAN game.
        if (member.slot < 0 || member.slot >= count || xuids[member.slot]) return false;
        client_t &client = svs.clients[member.slot];
        if (client.header.state != CS_RECONNECTING || client.header.migrationState != CS_ACTIVE ||
            client.bIsTestClient) return false;
        addresses[member.slot] = member.endpoint;
        xuids[member.slot] = member.xuid;
    }

    for (int slot = 0; slot < count; ++slot) {
        client_t &client = svs.clients[slot];
        if (client.header.state != CS_RECONNECTING) continue;
        if (xuids[slot]) {
            client.header.netchan.remoteAddress = addresses[slot];
            client.xuid = xuids[slot];
            svs.xuids[slot] = xuids[slot];
        } else {
            SV_DropClient(&client, "EXE_DISCONNECTED", false);
        }
    }
    return UNC_DirectMigrationReserveSeats(decision, localSlot);
}

void CL_UI_NoteScriptMainMenu(const char *name);
static void CL_LeavePreviousMigrationWorld()
{
    // MIGRATION-MENU-20261209c (SoldadoGhost): the old cgame still holds the in-game menu name the script gave
    // this client; the restored world never sends it again, so keep it for the first ESC on the new host.
    if (cgArray) CL_UI_NoteScriptMainMenu(cgArray->scriptMainMenu);
    CL_SaveMigrationPers(LOCAL_CLIENT_0);
    clientUIActives[0].migrationState = CMSTATE_LIMBO;
    // The new gamestate starts the cgame again. Release the old scene and
    // client script VM while their map memory is still intact, before
    // changing roles or reallocating the per-client memory block.
    Com_SyncThreads();
    CL_ShutdownAllClientsCGame();
}

// The direct writer zeroes these native save fields. They are meaningful to
// other save types, but have no representation in a running UNC match.
static bool CL_CheckpointZeroBytes(const void *data, unsigned size)
{
    const auto *bytes = static_cast<const unsigned char *>(data);
    for (unsigned i = 0; i < size; ++i) if (bytes[i]) return false;
    return true;
}

static bool CL_LoadMigrationQA(const UNC_DirectMigrationDecision &decision)
{
    const int localSlot = clientConnections[0].clientNum;
    if (!decision.checkpoint || decision.size <= sizeof(SaveHeader) || !ui_gametype || !g_gametype ||
        localSlot < 0 || localSlot >= 18 || localSlot != decision.slot || !decision.xuid ||
        !decision.survivorCount || decision.survivorCount > 18)
        return false;

    SaveHeader header = {};
    memcpy(reinterpret_cast<uchar *>(&header), const_cast<uchar *>(decision.checkpoint), sizeof(header));
    UNC_MigrationListing listing = {};
    if (!UNC_MigrationListingCodec::Decode(header.description, listing)) return false;
    const unsigned savedSlots = header.pad[MigrationCheckpoint::ServerSlotCountPad];
    const unsigned savedCapacity = header.pad[MigrationCheckpoint::AdmissionCapacityPad];
    if (!savedSlots || savedSlots > 18 || savedCapacity > savedSlots ||
        decision.survivorCount > (savedCapacity ? savedCapacity : savedSlots)) return false;
    unsigned slots = 0;
    for (unsigned i = 0; i < decision.survivorCount; ++i) {
        const auto &member = decision.survivors[i];
        const bool endpointAllowed = decision.rosterEpoch && member.family != 1 && member.role == 2
            ? UNC_DirectMigrationPrivateEndpoint(member.endpoint) : CL_IsMigrationQAAddress(member.endpoint);
        if (member.slot < 0 || static_cast<unsigned>(member.slot) >= savedSlots ||
            !endpointAllowed || !member.xuid ||
            (slots & (1u << member.slot)) ||
            ((member.slot == localSlot) != (member.xuid == decision.xuid))) return false;
        if (member.slot == localSlot && member.endpoint.port != decision.candidate.port) return false;
        for (unsigned j = 0; j < i; ++j)
            if (decision.survivors[j].xuid == member.xuid) return false;
        slots |= 1u << member.slot;
    }
    if (!(slots & (1u << localSlot))) return false;
    // Only use canonical asset names already loaded by the in-game client.
    char *mapEnd = reinterpret_cast<char *>(memchr(reinterpret_cast<uchar *>(header.mapName), '\0', sizeof(header.mapName)));
    char *typeEnd = reinterpret_cast<char *>(memchr(reinterpret_cast<uchar *>(header.gametype), '\0', sizeof(header.gametype)));
    if (!mapEnd || mapEnd == header.mapName || mapEnd - header.mapName >= 64 ||
        !typeEnd || typeEnd == header.gametype || typeEnd - header.gametype >= 64 ||
        I_strcmp(header.gametype, Dvar_GetString(ui_gametype)) != 0 || header.pad[0] != 0x554e4351)
        return false;
    for (const char *p = header.mapName; p != mapEnd; ++p) {
        if ((*p < 'a' || *p > 'z') && (*p < '0' || *p > '9') && *p != '_') return false;
    }
    // A peer can have several zones mounted. Bind the snapshot to the map
    // from this match's accepted gamestate before tearing down its world.
    char *activeMap = Info_ValueForKey(cls.gameState.stringData + cls.gameState.stringOffsets[0], "mapname");
    if (!activeMap || I_strcmp(header.mapName, activeMap) != 0 || !DB_IsZoneLoaded(header.mapName) ||
        header.saveType != SAVE_TYPE_INTERNAL ||
        !CL_CheckpointZeroBytes(header.buildNumber, sizeof(header.buildNumber)) ||
        !CL_CheckpointZeroBytes(header.buildVersionSuffix, sizeof(header.buildVersionSuffix)) ||
        !CL_CheckpointZeroBytes(header.screenShotName, sizeof(header.screenShotName)) ||
        !CL_CheckpointZeroBytes(header.filename, sizeof(header.filename)) ||
        !CL_CheckpointZeroBytes(&header.time, sizeof(header.time)) ||
        !CL_CheckpointZeroBytes(header._pad_0x12, sizeof(header._pad_0x12)) ||
        decision.checkpoint[__builtin_offsetof(SaveHeader, demoPlayback)] ||
        decision.checkpoint[__builtin_offsetof(SaveHeader, splitscreen)] ||
        !G_StageLocalMigrationCheckpoint(header, decision.checkpoint + sizeof(header), decision.size - sizeof(header)))
        return false;

    CL_LeavePreviousMigrationWorld();
    g_lobbyData.areWeHost = true;
    Dvar_SetFromStringFromSource(g_gametype, header.gametype, DVAR_SOURCE_INTERNAL);
    UNC_DirectMigrationRetireListing();
    sv_migrate = 1;
    SV_SpawnServer(CONTROLLER_INDEX_0, header.mapName, 1, 1);
    G_DiscardLocalMigrationCheckpoint();
    sv_migrate = 0;
    if (!Dvar_GetBool(com_sv_running) || sv.state != SS_GAME || !svs.clients || localSlot >= svs.clientCount) {
        Com_PrintWarning(25, "[migration] QA server initialization did not publish client slot %d\n", localSlot);
        return false;
    }

    const int savedStart = static_cast<int>(header.pad[1]);
    const int savedFrame = static_cast<int>(header.pad[2]);
    const int savedScore = static_cast<int>(header.pad[3]);
    if (level.startTime != savedStart || level.framenum != savedFrame || level.teamScores[1] != savedScore) {
        Com_PrintWarning(25, "[migration] QA checkpoint differs from restored world (%d %d %d; expected %d %d %d)\n",
                         level.startTime, level.framenum, level.teamScores[1], savedStart, savedFrame, savedScore);
        return false;
    }

    client_t &local = svs.clients[localSlot];
    if (local.header.state != CS_RECONNECTING || local.header.migrationState != CS_ACTIVE ||
        local.bIsTestClient || !CL_BindRestoredMigrationSeats(decision, localSlot)) {
        Com_PrintWarning(25, "[migration] QA could not bind the restored roster (local slot %d state=%d previous=%d)\n",
                         localSlot, local.header.state, local.header.migrationState);
        return false;
    }
    const int admissionCapacity = static_cast<int>(savedCapacity ? savedCapacity : savedSlots);
    G_SetMigrationAdmissionLimits(static_cast<int>(savedSlots), admissionCapacity);
    netadr_t loopback = {};
    G_LogMigrationZombieSeats("restored");
    loopback.type = NA_LOOPBACK;
    XSESSION_INFO localSession = decision.sessionInfo;
    localSession.hostAddress = g_ourXnaddr;
    CL_BeginDirectMigrationReconnect(localSession, loopback);
    s_migrationQAProgress = {localSlot, savedFrame, true, listing};
    Com_Printf(25, "[migration] QA restored world start=%d frame=%d score=%d\n", savedStart, savedFrame, savedScore);
    return true;
}

static void CL_ApplyDirectMigration()
{
    UNC_DirectMigrationDecision decision = {};
    if (!UNC_DirectMigrationPoll(decision)) return;
    if (!CL_CanApplyMigrationQA(decision)) {
        if (decision.localWinner) UNC_DirectMigrationReady(false);
        Com_PrintWarning(25, "[migration] Native takeover requires the loopback QA fixture.\n");
        return;
    }
    if (decision.localWinner) {
        const bool wasPartyHost = g_lobbyData.areWeHost != 0;
        const bool restored = CL_LoadMigrationQA(decision);
        if (!restored) {
            UNC_DirectMigrationReady(false);
            Com_PrintWarning(25, "[migration] The loopback checkpoint could not be restored.\n");
            if (Dvar_GetBool(com_sv_running)) SV_Shutdown("EXE_DISCONNECTED");
            g_lobbyData.areWeHost = wasPartyHost;
        }
        return;
    }
    const int localSlot = clientConnections[0].clientNum;
    CL_LeavePreviousMigrationWorld();
    if (decision.localDonor) {
        UNC_DirectMigrationRetireListing();
        g_lobbyData.areWeHost = false;
        SV_ShutdownForDirectMigrationQA();
    }
    if (g_lobbyData.inParty) {
        const ClientNum_t partySlot = Party_FindMember(&g_lobbyData, decision.candidate);
        g_lobbyData.currentHost.addr = decision.candidate;
        if (partySlot >= 0 && partySlot < 18) g_lobbyData.currentHost.hostNum = partySlot;
        g_lobbyData.currentHost.sessionInfo = decision.sessionInfo;
    }
    UNC_DirectMigrationPrepareConnect(decision, localSlot);
    CL_BeginDirectMigrationReconnect(decision.sessionInfo, decision.candidate);
    s_migrationQAProgress = {localSlot, 0, false, {}};
}
#endif
