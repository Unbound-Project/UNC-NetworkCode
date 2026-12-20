#pragma once

// Ratings come from peers participating in the existing migration round.
template <typename Candidate>
inline int UNC_SelectMigrationHost(const Candidate *clients, int count, int ratedState, int forcedSlot)
{
    if (forcedSlot >= 0 && forcedSlot < count && clients[forcedSlot].state == ratedState &&
        clients[forcedSlot].rating > 1) return forcedSlot;

    int best = -1;
    for (int slot = 0; slot < count; ++slot) {
        if (clients[slot].state != ratedState || clients[slot].rating <= 1) continue;
        if (best < 0 || clients[slot].rating > clients[best].rating) best = slot;
    }
    return best;
}

// Peer RTTs are already smoothed by the ping-ack handler. Require a measurement
// for every other registered player and bound the walk to the in-game slots.
template <typename Member, typename Ping>
inline int UNC_MeanPeerRTT(const Member *members, const Ping *pings, int count, int self)
{
    if (self < 0 || self >= count || !members[self].registered) return -1;
    int sum = 0;
    int peers = 0;
    for (int slot = 0; slot < count; ++slot) {
        if (!members[slot].registered || slot == self) continue;
        int rtt = pings[slot].ping;
        if (rtt <= 0 || rtt > 10000) return -1;
        sum += rtt;
        ++peers;
    }
    return peers ? sum / peers : -1;
}
