#pragma once

#include "migration_checkpoint_script.h"

namespace MigrationCheckpoint {

constexpr int ConnectedClientState = 3;
constexpr int HighestClientState = 5;

template <typename Client>
bool WriteServerClient(SegmentWriter &writer, const Client &client, const ScriptSaveIds &ids)
{
    static_assert(sizeof(client.stats) == 0xc400);
    static_assert(sizeof(client.modifiedStatBytes) == 0x1880);
    static_assert(sizeof(client.purchasedItems) == 0x20);
    static_assert(sizeof(client.unlockedAttachments) == 0x100);
    static_assert(sizeof(client.bonusCardsActive) == 10);
    static_assert(sizeof(client.statPacketsReceived) == 8);

    const int state = client.header.state;
    if (state < 0 || state > HighestClientState) return false;
    if (state < ConnectedClientState) return writer.WriteByte(static_cast<unsigned char>(state));

    unsigned short scriptSaveId = 0;
    if (!ids.Resolve(client.scriptId, scriptSaveId)) return false;
    const auto packets = static_cast<unsigned long long>(client.statPacketsReceived);
    if (!writer.WriteByte(static_cast<unsigned char>(state)) ||
        !writer.WriteByte(client.bIsTestClient != 0) ||
        !writer.WriteByte(static_cast<unsigned char>(scriptSaveId)) ||
        !writer.WriteByte(static_cast<unsigned char>(scriptSaveId >> 8)) ||
        !writer.Write(client.stats, sizeof(client.stats)) ||
        !writer.WriteInt32(static_cast<unsigned>(packets)) ||
        !writer.WriteInt32(static_cast<unsigned>(packets >> 32)) ||
        !writer.WriteByte(client.statsModified != 0) ||
        (client.statsModified && !writer.Write(client.modifiedStatBytes, sizeof(client.modifiedStatBytes))) ||
        !writer.Write(client.purchasedItems, sizeof(client.purchasedItems))) return false;

    for (int attachment : client.unlockedAttachments) {
        if (!writer.WriteInt32(static_cast<unsigned>(attachment))) return false;
    }
    return writer.Write(client.bonusCardsActive, sizeof(client.bonusCardsActive));
}

template <typename Stream, typename Server>
bool WriteServerClientTail(Stream &writer, const Server &server)
{
    static_assert(sizeof(server.tempBans) == 0x80);
    static_assert(sizeof(server.mapCenter) == 12 && sizeof(server.mapCenterBoundsMax) == 12 &&
                  sizeof(server.mapCenterBoundsMin) == 12);
    if (!writer.WriteInt32(server.nextHeartbeatTime) ||
        !writer.WriteInt32(server.nextStatusResponseTime)) return false;
    for (const auto &ban : server.tempBans) {
        if (!writer.WriteInt32(ban.guid) || !writer.WriteInt32(ban.banTime)) return false;
    }
    return writer.Write(&server.mapCenter, 12) &&
           writer.Write(&server.mapCenterBoundsMax, 12) &&
           writer.Write(&server.mapCenterBoundsMin, 12);
}

} // namespace MigrationCheckpoint

bool G_WriteMigrationServerClientState(MigrationCheckpoint::SegmentWriter &writer,
                                       const MigrationCheckpoint::ScriptSaveIds &ids);
