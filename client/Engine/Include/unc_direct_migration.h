#pragma once

struct UNC_DirectMigrationMember {
    int slot;
    ulong64 xuid;
    netadr_t endpoint;
    unsigned char family, role;
    unsigned char token[16];
};

struct UNC_DirectMigrationDecision {
    netadr_t candidate;
    netadr_t previousHost;
    XSESSION_INFO sessionInfo;
    bool localWinner;
    bool plannedQuality;  // Explicit transfer where the donor remains a player.
    bool localDonor;
    const unsigned char *checkpoint;
    unsigned size;
    int slot;
    ulong64 xuid;
    UNC_DirectMigrationMember survivors[18];
    unsigned survivorCount;
    unsigned rosterEpoch;
};

bool UNC_DirectMigrationLanTestEnabled();
bool UNC_DirectMigrationPrivateEndpoint(const netadr_t &address);
// NOT RETAIL (2026-12-15): any unicast IPv4 endpoint (private, loopback or internet). Family 1 (PC, Android)
// migration peers may be on the internet; Wii U (family 2) stays on private endpoints.
bool UNC_DirectMigrationPeerEndpoint(const netadr_t &address);
// STANDBY-20261206 (SoldadoGhost): loopback, or a private endpoint when the session gate is open.
bool UNC_DirectMigrationFollowerEndpoint(const netadr_t &address);
unsigned UNC_DirectMigrationAdmittedRole(int slot, ulong64 xuid);
unsigned UNC_DirectMigrationAdmittedFamily(int slot, ulong64 xuid);
void UNC_DirectMigrationPlanAck(int slot, unsigned rosterEpoch, unsigned electionEpoch);
void UNC_DirectMigrationRegisterAdmission(
    void (*hmac)(const unsigned char *, const void *, unsigned, unsigned char *),
    void (*planAck)(int, unsigned, unsigned));
bool UNC_DirectMigrationReserveSeats(const UNC_DirectMigrationDecision &decision, int localSlot);
void UNC_DirectMigrationPrepareConnect(const UNC_DirectMigrationDecision &decision, int localSlot);
void UNC_DirectMigrationConnectInfo(char *userinfo, const netadr_t &target, int challenge);

void UNC_DirectMigrationFrame();
void UNC_DirectMigrationNotifyFollowersOfListing();
bool UNC_DirectMigrationCaptureDue();
bool UNC_DirectMigrationPublish(const void *checkpoint, unsigned size);
bool UNC_DirectMigrationHandoff(bool betterPing = false);
bool UNC_DirectMigrationCanLeave();
bool UNC_DirectMigrationManualTransfer();
bool UNC_DirectMigrationPending();
bool UNC_DirectMigrationPoll(UNC_DirectMigrationDecision &decision);
void UNC_DirectMigrationReady(bool ready);
void UNC_DirectMigrationReset();
