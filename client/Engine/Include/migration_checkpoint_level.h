#pragma once

#include "migration_checkpoint_writer.h"

// Segment 3 up to the per-level Dvars. All fields here are value types;
// the surrounding level object also contains process-local pointers.
template <class Transfer>
bool G_TransferMigrationLevelHeader(level_locals_t &world, game_hudelem_s (&hud)[1116],
                                    int &zombies, Transfer transfer)
{
    auto field = [&](auto &value) { return transfer(&value, sizeof(value)); };
    static_assert(sizeof(hud) == 0x250e0 && sizeof(world.matchState) == 0x80 &&
                  sizeof(world.pendingTriggerList[0]) == 12);
    if (!field(world.num_entities) || world.num_entities < 0 || world.num_entities > 1024 ||
        !field(world.framenum) || !field(world.startTime) || !field(world.savepersist) ||
        !field(world.currentPlayerClone) || !field(world.teamScores) ||
        !field(world.lastTeammateHealthTime) || !field(world.teamHasSpyplane) ||
        !field(world.teamHasSatellite) || !field(world.numConnectedClients) ||
        world.numConnectedClients < 0 || world.numConnectedClients > 18 ||
        !field(world.sortedClients) || !field(hud) || !field(world.disable_grenade_suicide) ||
        !field(world.compassMapUpperLeft) || !field(world.compassMapWorldSize) ||
        !field(world.compassNorth) || !field(world.pendingTriggerListSize) ||
        world.pendingTriggerListSize < 0 || world.pendingTriggerListSize > 256) return false;
    return transfer(world.pendingTriggerList, world.pendingTriggerListSize * sizeof(world.pendingTriggerList[0])) &&
           field(world.matchState) && field(zombies);
}

bool G_WriteMigrationLevelHeader(MigrationCheckpoint::SegmentWriter &writer);
bool G_WriteMigrationPlayerCorpses(MigrationCheckpoint::SegmentWriter &writer, const corpseInfo_t (&corpses)[4]);
bool G_ReadMigrationPlayerCorpses(MemoryFile *memFile, corpseInfo_t (&corpses)[4]);
bool G_WriteMigrationCorpses(MigrationCheckpoint::SegmentWriter &writer, const corpseInfo_t *corpses, unsigned count);
bool G_ReadMigrationCorpses(MemoryFile *memFile, corpseInfo_t *corpses, unsigned count);

namespace MigrationCheckpoint { class ScriptSaveIds; }
bool G_CollectMigrationWorldSaveIds(MigrationCheckpoint::ScriptSaveIds &ids);
bool G_WriteMigrationWorldSegment(MigrationCheckpoint::SegmentWriter &writer,
                                  const MigrationCheckpoint::ScriptSaveIds &ids);
