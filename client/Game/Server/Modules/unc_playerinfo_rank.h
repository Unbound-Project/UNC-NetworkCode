#pragma once
#include "unc_scoreboard_rank.h"

inline char *SV_UNCPlayerInfoWithRank(char *playerInfo, char *userinfo)
{
    // NOT RETAIL (2026-12-11): vale para qualquer partida MP; antes so' a sessao system link
    // levava o token, e uma partida publica online ficava sem o rank do jogador no placar.
    if (sSessionModeState & (1 << SESSIONMODE_ZOMBIES)) return playerInfo;
    int level, prestige;
    if (!UNCScoreboardRank::ReadToken(Info_ValueForKey(userinfo, "uncRank"), level, prestige))
        return playerInfo;
    return va("%s ur1.%d.%d", playerInfo, level, prestige);
}
