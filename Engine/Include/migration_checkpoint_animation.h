#pragma once

#include "migration_checkpoint_writer.h"

namespace MigrationCheckpoint {

// Older saves infer tree presence from the live DObj. Newly captured UNC
// saves identify the layout so another process can inspect it before loading.
constexpr unsigned AnimationLayoutMarker = 0x55414e31u;
constexpr unsigned AnimationHasTree = 1u << 16;

template<class Reader>
bool ReadAnimationCString(Reader &reader)
{
    unsigned char c;
    for (unsigned i = 0; i < 1024; ++i) {
        if (!reader.Read(&c, 1)) return false;
        if (!c) return true;
    }
    return false;
}

template<class Reader>
bool CheckAnimationSegment(Reader &reader, unsigned assetCapacity)
{
    unsigned marker;
    if (!reader.ReadInt32(marker) || marker != AnimationLayoutMarker) return false;
    unsigned nextEntity = 0, pooledNodes = 0;
    for (;;) {
        unsigned record;
        if (!reader.ReadInt32(record)) return false;
        if (record == 0xffffffffu) break;
        const unsigned entity = record & ~AnimationHasTree;
        if (entity < nextEntity || entity >= 1024) return false;
        nextEntity = entity + 1;
        if (record & AnimationHasTree) {
            for (unsigned n = 0;; ++n) {
                unsigned short anim, notifications[3];
                unsigned char named, state[32];
                if (!reader.Read(&anim, 2)) return false;
                if (anim == 0xffff) break;
                if (++pooledNodes >= 4096 || (n == 0) != (anim == 0) ||
                    !reader.Read(notifications, sizeof(notifications)) ||
                    !reader.Read(&named, 1) || named > 1 || (named && !ReadAnimationCString(reader)) ||
                    !reader.Read(state, sizeof(state)) || state[28] > 1 ||
                    state[29] || state[30] || state[31]) return false;
            }
        }
        unsigned hidePartBits[5];
        if (!reader.Read(hidePartBits, sizeof(hidePartBits))) return false;
    }
    for (unsigned i = 0; i < 32; ++i) {
        unsigned actor[4], dirty;
        if (!reader.Read(actor, sizeof(actor))) return false;
        for (unsigned field = 0; field < 14; ++field) {
            unsigned char text[64];
            const unsigned capacity = field == 0 ? 32 : 64;
            if (!reader.Read(text, capacity)) return false;
            unsigned end = 0;
            while (end < capacity && text[end]) ++end;
            if (end == capacity) return false;
        }
        if (!reader.ReadInt32(dirty)) return false;
    }
    unsigned trees;
    if (!reader.ReadInt32(trees) || trees > 16) return false;
    for (unsigned i = 0; i < trees; ++i) {
        unsigned asset;
        if (!reader.ReadInt32(asset) || (asset != 0xffffffffu && asset >= assetCapacity)) return false;
    }
    return reader.AtEnd();
}

inline bool WriteAnimationShort(SegmentWriter &writer, unsigned short value)
{
    return writer.WriteByte(static_cast<unsigned char>(value)) &&
           writer.WriteByte(static_cast<unsigned char>(value >> 8));
}

template <typename Info, typename ResolveString>
bool WriteAnimationTree(SegmentWriter &writer, unsigned root, unsigned animationCount,
                        const Info *pool, unsigned poolSize, ResolveString resolve)
{
    if (root && (!pool || root >= poolSize || pool[root].animIndex != 0 || pool[root].next)) return false;
    unsigned parent = 0;
    unsigned visited = 0;
    for (unsigned node = root; node;) {
        if (node >= poolSize || ++visited >= poolSize) return false;
        const auto &info = pool[node];
        if (info.parent != parent || info.animIndex >= animationCount || info.animIndex == 0xffff)
            return false;
        if (!WriteAnimationShort(writer, info.animIndex) ||
            !WriteAnimationShort(writer, static_cast<unsigned short>(info.notifyIndex)) ||
            !WriteAnimationShort(writer, info.notifyChild) ||
            !WriteAnimationShort(writer, info.notifyType) ||
            !writer.WriteByte(info.notifyName != 0)) return false;
        if (info.notifyName) {
            const char *name = resolve(info.notifyName);
            if (!name) return false;
            unsigned length = 0;
            while (length < 1024 && name[length]) ++length;
            if (length >= 1024 || !writer.Write(name, length + 1)) return false;
        }
        const auto &state = info.state;
        static_assert(sizeof(state.currentAnimTime) == 4);
        const unsigned char padding[3] = {};
        if (!writer.Write(&state.currentAnimTime, 4) || !writer.Write(&state.oldTime, 4) ||
            !WriteAnimationShort(writer, static_cast<unsigned short>(state.cycleCount)) ||
            !WriteAnimationShort(writer, static_cast<unsigned short>(state.oldCycleCount)) ||
            !writer.Write(&state.goalTime, 4) || !writer.Write(&state.goalWeight, 4) ||
            !writer.Write(&state.weight, 4) || !writer.Write(&state.rate, 4) ||
            !writer.WriteByte(state.instantWeightChange != 0) || !writer.Write(padding, 3)) return false;

        if (info.children) {
            parent = node;
            node = info.children;
            continue;
        }
        while (!pool[node].next && parent) {
            node = parent;
            parent = pool[node].parent;
        }
        node = pool[node].next;
    }
    return WriteAnimationShort(writer, 0xffff);
}

inline bool WriteEndMarkerSegment(SegmentWriter &writer)
{
    return writer.Begin() && writer.WriteByte(0) && writer.End();
}

template <typename Actor>
bool WriteActorAnimationRecord(SegmentWriter &writer, const Actor &actor)
{
    static_assert(sizeof(actor.name) == 32 && sizeof(actor.model) == 64);
    static_assert(sizeof(actor.attachModelNames) == 0x180 && sizeof(actor.attachTagNames) == 0x180);
    return writer.WriteInt32(actor.infoValid) && writer.WriteInt32(actor.nextValid) &&
           writer.WriteInt32(actor.actorNum) && writer.WriteInt32(actor.entityNum) &&
           writer.Write(actor.name, sizeof(actor.name)) &&
           writer.Write(actor.model, sizeof(actor.model)) &&
           writer.Write(actor.attachModelNames, sizeof(actor.attachModelNames)) &&
           writer.Write(actor.attachTagNames, sizeof(actor.attachTagNames)) &&
           writer.WriteInt32(actor.dobjDirty);
}

} // namespace MigrationCheckpoint

bool G_WriteMigrationAnimationSegment(MigrationCheckpoint::SegmentWriter &writer);
