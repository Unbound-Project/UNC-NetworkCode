#pragma once

extern "C" bool CL_Matchmaking_MapAvailable(const char *map);

// UNC matchmaking uses the system-link party transport and native lobby UI.
extern "C" bool CL_Matchmaking_IsActive(void);
// Exact stock globe selection with stock ready-up majority/countdown; no MP map vote/rotation.
extern "C" bool CL_Matchmaking_IsZombies(void);
extern "C" const char *CL_Matchmaking_GetPlaylistName(void);
// Empty revision means the legacy fallback roster. This is the revision of
// the lobby's immutable pool snapshot, not a later menu refresh.
extern "C" const char *CL_Matchmaking_GetConfigRevision(void);
// Call before a NEW matchmaking host, or after fetching the exact host revision
// and before joining. Do not reset on a post-match lobby awake/round restart.
extern "C" void CL_Matchmaking_ResetConfig(void);
extern "C" void CL_Matchmaking_SetupHost(void);
extern "C" void CL_Matchmaking_SendVoteEvent(int controllerIndex);

// Headless MP opt-in: sv_matchmakingPlaylist is a remote catalog ID. Ordinary
// dedicated MP/ZM keep their configured sv_mapRotation when it is empty.
extern "C" bool CL_Dedicated_MatchmakingConfigured(void);
extern "C" bool CL_Dedicated_MatchmakingReady(void);
extern "C" const char *CL_Dedicated_MatchmakingPlaylist(void);
extern "C" const char *CL_Dedicated_MatchmakingName(void);
extern "C" const char *CL_Dedicated_MatchmakingRevision(void);
extern "C" void CL_Dedicated_MatchmakingRotate(void);
extern "C" bool CL_Dedicated_MatchmakingAcceptMap(const char *map, const char *mode);
