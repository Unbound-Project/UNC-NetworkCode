#pragma once

#include "migration_checkpoint_writer.h"

namespace MigrationCheckpoint {
// One record for each pane in map order. Only shattered glass carries
// impact vectors; map-local pointers and glass IDs are never serialized.
template <class Glass, Size Capacity>
bool WriteGlassState(SegmentWriter &writer, unsigned count, const Glass (&panes)[Capacity])
{
    if (count > Capacity || !writer.WriteInt32(count)) return false;
    for (unsigned index = 0; index < count; ++index) {
        const auto &pane = panes[index];
        const unsigned char state = static_cast<unsigned char>(pane.state.val.i & 15);
        if (!writer.WriteByte(state)) return false;
        if (state == 2 && (!writer.Write(&pane.hitPos, 3 * sizeof(float)) ||
                           !writer.Write(&pane.hitDir, 3 * sizeof(float)))) return false;
    }
    return true;
}
}
