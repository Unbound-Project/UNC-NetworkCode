#pragma once

/* NOT RETAIL: version of this fork's netcode.

   The value covers everything another copy of the game has to interpret the same way: the
   award commands (T uncxp / unccareer / uncaar), the direct-connect probes and the migration
   roster and checkpoint. Bump it whenever an existing message changes meaning or a new one
   becomes required, so that a host running another build is identified instead of guessed.

   The host advertises it in the game-state info string (key uncVer, next to uncMM), which every
   client reads at the gamestate -- including after a direct join, where the server-browser
   metadata never arrived -- and after a migration, where the new host writes a new one. */
constexpr unsigned UNC_NET_VERSION = 1u;
constexpr char UNC_NET_VERSION_INFO_KEY[] = "uncVer";

enum UNCNetVersionRelation {
    UNC_NET_VERSION_UNKNOWN = 0,  /* the host advertised none: a retail or pre-version host */
    UNC_NET_VERSION_OLDER,        /* the host runs an older build than this one */
    UNC_NET_VERSION_SAME,         /* the host runs exactly this build */
    UNC_NET_VERSION_NEWER,        /* the host runs a newer build than this one */
};

inline UNCNetVersionRelation UNCNet_VersionRelation(unsigned hostVersion)
{
    if (!hostVersion) return UNC_NET_VERSION_UNKNOWN;
    if (hostVersion < UNC_NET_VERSION) return UNC_NET_VERSION_OLDER;
    if (hostVersion > UNC_NET_VERSION) return UNC_NET_VERSION_NEWER;
    return UNC_NET_VERSION_SAME;
}

inline const char *UNCNet_VersionRelationText(unsigned hostVersion)
{
    switch (UNCNet_VersionRelation(hostVersion)) {
    case UNC_NET_VERSION_SAME: return "current";
    case UNC_NET_VERSION_OLDER: return "older";
    case UNC_NET_VERSION_NEWER: return "newer";
    default: return "unknown";
    }
}

/* Client side: defined in net_direct_pc/net_direct_client.cpp, from the host's game state.
   0 means the host never advertised a build. A migration restores a native checkpoint whose
   layout is this build's own, so only a host on exactly this build may start one. */
unsigned UNC_NetHostVersion();
/* ANDROIDHOST-20261217: an Android host (SoldadoGhost-fixes, r205) runs this fork's migration and progression code
   (same checkpoint and navigation format, same T unc* commands) but its game state has no uncVer. It does carry
   uncUnlock, which every build of ours since 2026-12-15 sends next to uncVer; Wii U, retail and older hosts send
   neither. Such a host counts as this build everywhere the build is checked (migration and progression), so
   neither treats it differently from a PC host on this build. */
bool UNC_NetHostIsAndroidFork();
unsigned UNC_NetHostVersionForChecks();   /* UNC_NetHostVersion(), or UNC_NET_VERSION for an Android host */
bool UNC_NetHostVersionCurrent();
void UNC_NetAnnounceHostVersion();  /* one console line and one jf_diag line per host build */

