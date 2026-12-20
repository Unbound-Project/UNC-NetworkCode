#pragma once

#include "migration_checkpoint_writer.h"

namespace MigrationCheckpoint {

constexpr unsigned MaxMigrationWeapons = 256;
constexpr int MaxMigrationScoreInfos = 512;

// Segment 2 starts with the weapon registration order. Index zero is the
// engine's reserved no-weapon entry and has no name record on disk.
template <typename WeaponName>
bool WriteWeaponDefinitions(SegmentWriter &writer, unsigned count, WeaponName nameAt)
{
    if (count < 1 || count > MaxMigrationWeapons || !writer.WriteInt32(count)) return false;
    for (unsigned index = 1; index < count; ++index) {
        const char *name = nameAt(index);
        if (!name || !*name) return false;
        unsigned length = 0;
        while (length <= 255 && name[length]) ++length;
        if (length > 255 || !writer.WriteByte(static_cast<unsigned char>(length)) ||
            !writer.Write(name, length)) return false;
    }
    return true;
}

template <typename ScoreInfo>
bool WriteScoreInfo(SegmentWriter &writer, const ScoreInfo *entries, int count)
{
    if (count < 0 || count > MaxMigrationScoreInfos || (!entries && count) ||
        !writer.WriteInt32(count)) return false;
    for (int index = 0; index < count; ++index) {
        const ScoreInfo &entry = entries[index];
        const unsigned flags = (entry.addPlayerStat ? 1u : 0u) |
                               (entry.isMedal ? 2u : 0u) |
                               (entry.isDoubleXP ? 4u : 0u) |
                               (entry.isGunXP ? 8u : 0u) |
                               (static_cast<unsigned>(entry.demoBookmarkPriority) << 4) |
                               (static_cast<unsigned>(entry.tableIndex) << 11);
        static_assert(sizeof(entry.value) == LengthSize);
        if (!writer.WriteInt32(entry.nameHash) || !writer.Write(&entry.value, LengthSize) ||
            !writer.WriteInt32(flags)) return false;
    }
    return true;
}

} // namespace MigrationCheckpoint

bool G_WriteMigrationMainStatePrefix(MigrationCheckpoint::SegmentWriter &writer);
