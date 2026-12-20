#pragma once

#include "migration_checkpoint_path.h"
#include "migration_checkpoint_clients.h"
#include "migration_checkpoint_frontmatter.h"

namespace MigrationCheckpoint {

inline bool FiniteRecordFloat(unsigned word)
{
    return (word & 0x7f800000u) != 0x7f800000u;
}

// MIGNAV-20261215 (SoldadoGhost 927fc9ea, made format-compatible): a map whose navigation cannot be archived
// (Zombies layouts) writes this one word instead of the navigation records, and the successor keeps the
// navigation it loaded with the map. Maps that can be archived keep the old format with no mode word, so
// older builds and the Wii U still read them. An older reader rejects the marker by itself: as the moving
// count it is above any node count, and as node 0's flags it never equals a node's spawnflags. It is only
// written when the old format would have read a first word (moving paths, or at least one node).
constexpr unsigned NavigationNotArchived = 0xffffffffu;

inline bool NavigationHasLeadWord(bool moving, unsigned nodeCount)
{
    return moving || nodeCount != 0;
}

// archivedLoadable: whether this map's navigation can be loaded from records (StaticMigrationPathMap); a
// checkpoint that carries records for a map that cannot is refused here, not later during the load.
template <class Reader, class Path>
bool CheckNavigationFraming(Reader &reader, const Path &path, bool moving, unsigned ownerCapacity,
                            bool archivedLoadable = true)
{
    const unsigned nodeCount = path.originalNodeCount;
    unsigned lead = 0;
    const bool hasLead = NavigationHasLeadWord(moving, nodeCount);
    if (hasLead) {
        if (!reader.ReadInt32(lead)) return false;
        if (lead == NavigationNotArchived) return true;
    }
    if (!archivedLoadable) return false;
    if (nodeCount > StaticPathNodeLimit || nodeCount > path.nodeCount || (nodeCount && !path.nodes))
        return false;
    bool leadUnused = hasLead;   // the static loop takes it as node 0's flags when no moving count came first
    if (moving) {
        const unsigned count = lead;
        leadUnused = false;
        if (count > nodeCount) return false;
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
        if (leadUnused) {
            flags = lead;
            leadUnused = false;
        } else if (!reader.ReadInt32(flags)) {
            return false;
        }
        if (!ReadStaticPathTargets(node, nodeCount, targets) ||
            flags != static_cast<unsigned>(node.constant.spawnflags) ||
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
