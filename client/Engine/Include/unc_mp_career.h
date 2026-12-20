#pragma once

#include "unc_rank_award.h"

namespace UNCMPCareer {

enum Outcome : unsigned { Unknown, Win, Loss, Tie };

struct Summary {
    unsigned mode, score, kills, deaths, assists, headshots;
    Outcome outcome;
};

// The local player's last match the server reported (T unccareer): the AAR scoreboard reads it.
extern Summary g_uncLastMatch;
extern bool g_uncLastMatchValid;

inline bool IsValid(const Summary &value)
{
    return value.mode < 32 && value.score <= 0x7fffffffu && value.kills <= 65535 &&
           value.deaths <= 65535 && value.assists <= 65535 && value.headshots <= 65535 &&
           value.outcome <= Tie;
}

inline Outcome TeamDeathmatchOutcome(int teamScore, int opponentScore)
{
    if (teamScore == opponentScore) return Tie;
    return teamScore > opponentScore ? Win : Loss;
}

} // namespace UNCMPCareer

/* NOT RETAIL (2026-12-06): o placar da partida anterior, para a aba SCOREBOARD do AAR.

   O cliente monta o placar dos jogadores a cada snapshot (matchScoreBoardData, cg_scoreboard_mp.cpp):
   nome, cla, time, patente, pontos e as cinco colunas do jogo. O relatorio abre depois da partida e
   aquele placar pode ja' ter sido limpo (ou a partida seguinte comecado), entao as linhas ficam
   guardadas aqui a cada snapshot e o AAR le desta copia. */
namespace UNCMPAAR {

constexpr int kMaxRows = 18;
constexpr int kColumns = 5;

struct Row {
    char name[32];
    char clanAbbrev[8];
    int clientNum, team, rank, prestige, ping;
    int score, kills, deaths, assists, headshots;
    int columns[kColumns];
    bool isSelf;
};

struct Board {
    int count;
    Row rows[kMaxRows];
    int columnTypes[kColumns];
    bool valid;
};

extern Board g_board;

} // namespace UNCMPAAR
