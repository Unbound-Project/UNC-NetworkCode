#pragma once

#include "migration_checkpoint_path.h"
#include "migration_checkpoint_clients.h"
#include "migration_checkpoint_frontmatter.h"

namespace MigrationCheckpoint {

inline bool FiniteRecordFloat(unsigned word)
{
    return (word & 0x7f800000u) != 0x7f800000u;
}

template <class Reader, class Path>
bool CheckNavigationFraming(Reader &reader, const Path &path, bool moving, unsigned ownerCapacity)
{
    const unsigned nodeCount = path.originalNodeCount;
    if (nodeCount > StaticPathNodeLimit || nodeCount > path.nodeCount || (nodeCount && !path.nodes))
        return false;
    if (moving) {
        unsigned count = 0;
        if (!reader.ReadInt32(count) || count > nodeCount) return false;
        unsigned previous = 0;
        for (unsigned i = 0; i < count; ++i) {
            unsigned entity, node;
            if (!reader.ReadInt32(entity) || !reader.ReadInt32(node) || entity >= 0x3fe ||
                node >= nodeCount || (i && node <= previous) ||
                !(path.nodes[node].constant.spawnflags & 0x100)) return false;
            previous = node;
            for (unsigned j = 0; j < 4; ++j) {
                unsigned coordinate;
                if (!reader.ReadInt32(coordinate) || !FiniteRecordFloat(coordinate)) return false;
            }
        }
        unsigned resized = 0;
        if (!reader.ReadInt32(resized) || resized) return false;
    }

    for (unsigned i = 0; i < nodeCount; ++i) {
        const auto &node = path.nodes[i];
        unsigned char targets[StaticPathNodeLimit] = {};
        unsigned flags = 0;
        auto saved = node.dynamic;
        static_assert(sizeof(saved) == 0x30);
        if (!ReadStaticPathTargets(node, nodeCount, targets) ||
            !reader.ReadInt32(flags) || flags != static_cast<unsigned>(node.constant.spawnflags) ||
            !reader.Read(&saved, sizeof(saved)) || saved.pOwner.number > ownerCapacity ||
            saved.pOwner.infoIndex || saved.wLinkCount < 0 ||
            saved.wLinkCount > node.constant.totalLinkCount ||
            *reinterpret_cast<const unsigned char *>(&saved.hasBadPlaceLink) > 1) return false;
        if ((flags & PathOrderOmitted) || saved.wLinkCount == node.constant.totalLinkCount) continue;
        for (int j = 0; j < saved.wLinkCount; ++j) {
            unsigned target = 0;
            if (!reader.ReadInt32(target) || target >= nodeCount || !targets[target]) return false;
            targets[target] = 0;
        }
    }
    return true;
}

template <class Reader>
bool CheckServerClientFraming(Reader &reader, unsigned count, unsigned scriptObjects)
{
    if (!count || count > 18 || scriptObjects >= ScriptObjectCapacity) return false;
    for (unsigned i = 0; i < count; ++i) {
        unsigned char state = 0, identity[3], modified = 0;
        if (!reader.Read(&state, 1) || state > HighestClientState) return false;
        if (state < ConnectedClientState) continue;
        if (!reader.Read(identity, sizeof(identity)) || identity[0] > 1 ||
            (identity[1] | (static_cast<unsigned>(identity[2]) << 8)) > scriptObjects ||
            !ConsumeCheckpointBytes(reader, 0xc400 + 8) ||
            !reader.Read(&modified, 1) || modified > 1 ||
            (modified && !ConsumeCheckpointBytes(reader, 0x1880)) ||
            !ConsumeCheckpointBytes(reader, 0x20 + 0x100 + 10)) return false;
    }
    if (!ConsumeCheckpointBytes(reader, 8 + 0x80)) return false;
    for (unsigned i = 0; i < 9; ++i) {
        unsigned coordinate;
        if (!reader.ReadInt32(coordinate) || !FiniteRecordFloat(coordinate)) return false;
    }
    return reader.AtEnd();
}

} // namespace MigrationCheckpoint
