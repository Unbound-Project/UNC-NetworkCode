#pragma once

#include "migration_checkpoint_writer.h"

namespace MigrationCheckpoint {

// The engine caps path node indices at 0x1fff.
constexpr unsigned StaticPathNodeLimit = 0x2000;
constexpr unsigned MovingPathFlag = 0x4000;
constexpr unsigned PathOrderOmitted = MovingPathFlag | 0x100;

inline bool CanLoadStaticPathNodes(bool moving, unsigned originalCount,
                                   unsigned actualCount, unsigned capacity)
{
    return !moving && originalCount == actualCount && originalCount <= capacity &&
           originalCount <= StaticPathNodeLimit;
}

template <class Node>
bool ReadStaticPathTargets(const Node &node, unsigned nodeCount,
                           unsigned char (&targets)[StaticPathNodeLimit])
{
    const auto &map = node.constant;
    if (nodeCount > StaticPathNodeLimit || (map.spawnflags & MovingPathFlag) ||
        map.totalLinkCount > nodeCount || (map.totalLinkCount && !map.Links)) return false;
    for (unsigned i = 0; i < map.totalLinkCount; ++i) {
        const unsigned target = map.Links[i].nodeNum;
        if (target >= nodeCount || targets[target]) return false;
        targets[target] = 1;
    }
    return true;
}

template <class Node>
bool WriteStaticPathNode(SegmentWriter &writer, const Node &node, unsigned nodeCount,
                         unsigned ownerCapacity)
{
    unsigned char targets[StaticPathNodeLimit] = {};
    auto saved = node.dynamic;
    static_assert(sizeof(saved) == 0x30);
    if (!ReadStaticPathTargets(node, nodeCount, targets) || saved.pOwner.number > ownerCapacity ||
        saved.wLinkCount < 0 || saved.wLinkCount > node.constant.totalLinkCount) return false;
    saved.pOwner.infoIndex = 0;  // Archive the one-based sentient index, not the handle-table entry.
    if (!writer.WriteInt32(node.constant.spawnflags) || !writer.Write(&saved, sizeof(saved))) return false;
    if (!(node.constant.spawnflags & PathOrderOmitted) && saved.wLinkCount != node.constant.totalLinkCount) {
        for (int i = 0; i < saved.wLinkCount; ++i)
            if (!writer.WriteInt32(node.constant.Links[i].nodeNum)) return false;
    }
    return true;
}

template <class Reader, class Node, class SetOwner>
bool ReadStaticPathNode(Reader read, Node &node, unsigned nodeCount,
                        unsigned ownerCapacity, SetOwner setOwner)
{
    unsigned char targets[StaticPathNodeLimit] = {};
    auto saved = node.dynamic;
    static_assert(sizeof(saved) == 0x30);
    unsigned flags;
    if (!ReadStaticPathTargets(node, nodeCount, targets) ||
        !read(&flags, sizeof(flags)) || flags != static_cast<unsigned>(node.constant.spawnflags) ||
        !read(&saved, sizeof(saved)) || saved.pOwner.number > ownerCapacity || saved.pOwner.infoIndex ||
        saved.wLinkCount < 0 || saved.wLinkCount > node.constant.totalLinkCount) return false;

    unsigned short active[StaticPathNodeLimit];
    const int count = !(flags & PathOrderOmitted) && saved.wLinkCount != node.constant.totalLinkCount
        ? saved.wLinkCount : 0;
    for (int i = 0; i < count; ++i) {
        unsigned target;
        if (!read(&target, sizeof(target)) || target >= nodeCount || !targets[target]) return false;
        targets[target] = 0;
        active[i] = static_cast<unsigned short>(target);
    }

    for (int i = 0; i < count; ++i) {
        auto *links = node.constant.Links;
        int source = node.constant.totalLinkCount - 1;
        // Membership and uniqueness were validated before changing the link array.
        while (links[source].nodeNum != active[i]) --source;
        const auto link = links[source];
        links[source] = links[i];
        links[i] = link;
    }
    const unsigned owner = saved.pOwner.number;
    saved.pOwner = node.dynamic.pOwner;
    node.dynamic = saved;
    setOwner(node.dynamic.pOwner, owner);
    return true;
}
} // namespace MigrationCheckpoint

bool G_WriteMigrationPathNodes(MigrationCheckpoint::SegmentWriter &writer);
