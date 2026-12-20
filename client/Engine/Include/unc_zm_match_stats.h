#pragma once

// NOT RETAIL (2026-12-12): as doze tabelas do LEADERBOARDS do Zombies, por jogador da partida.
//
// O placar do jogo so' carrega cinco colunas (pontos, kills, downs, revives, headshots), por isso as
// outras oito tabelas (tiros, granadas, mortes, gibs, perks, portas, acertos, distancia) ficavam
// vazias. Offline o perfil tambem nao guarda essas estatisticas (`LiveStats_ShouldSetStats` responde
// false), mas o GSC chama `addPlayerStat("<nome>", valor)` durante a partida.
//
// Entao o servidor repassa cada chamada a todos os clientes como
// "T unczmstat <jogador> <nome> <valor>". Cada cliente soma os valores nesta tabela, o placar do AAR
// leva a tabela de cada linha (`uncStat1..uncStat12`) e o LEADERBOARDS local grava os doze blocos.
namespace UNCZMMatchStats {

enum Block {
    Kills = 1,
    Shots,
    Downs,
    Revives,
    GrenadeKills,
    Headshots,
    Deaths,
    Gibs,
    Perks,
    Doors,
    Hits,
    Distance,
    BlockCount = Distance
};

constexpr int kPlayers = 18;
constexpr int kNames = 24;
constexpr int kNameLength = 40;

struct Entry {
    char name[kNameLength];
    int value;
};

struct Player {
    int count;
    Entry entries[kNames];
};

struct Table {
    Player players[kPlayers];
    unsigned logged;   // nomes ja' impressos no console, para o log nao crescer sem fim
};

extern Table g_table;

void Reset();
void Add(int player, const char *name, int delta);
int Value(int player, int block);
// 0 quando o nome nao e' de nenhum dos doze blocos.
int BlockForName(const char *name);

} // namespace UNCZMMatchStats
