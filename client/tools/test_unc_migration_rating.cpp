#include "../Engine/Include/unc_migration_rating.h"
#include <assert.h>

struct Member { bool registered; };
struct Ping { int ping; };
struct Candidate { int state; int rating; };

int main()
{
    const Member peers[] = {{true},{true},{true},{false}};
    Ping rtts[] = {{0},{20},{40},{0}};
    assert(UNC_MeanPeerRTT(peers, rtts, 4, 0) == 30);
    rtts[2].ping = 0;
    assert(UNC_MeanPeerRTT(peers, rtts, 4, 0) < 0);
    assert(UNC_MeanPeerRTT(peers, rtts, 4, 3) < 0);
    Candidate clients[] = {{0,900},{2,60},{2,80},{1,100}};
    assert(UNC_SelectMigrationHost(clients, 4, 2, -1) == 2);
    assert(UNC_SelectMigrationHost(clients, 4, 2, 700) == 2);
    assert(UNC_SelectMigrationHost(clients, 4, 2, 0) == 2);
    clients[2].rating = 60;
    assert(UNC_SelectMigrationHost(clients, 4, 2, -1) == 1);
    clients[2].state = clients[1].state = 0;
    assert(UNC_SelectMigrationHost(clients, 4, 2, -1) == -1);
}
