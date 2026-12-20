#pragma once

#include "migration_checkpoint_writer.h"

namespace MigrationCheckpoint {

// These routines consume decompressed bytes without applying settings, loading
// assets, interning names, or modifying the running game. Bindings and offsets
// in a client-field definition still need comparison with the local map schema
// before they can be accepted from a remote machine.
template<class Reader>
bool ReadCheckpointText(Reader &reader, unsigned length, unsigned limit)
{
    if (length > limit) return false;
    unsigned char part[128];
    while (length) {
        const unsigned count = length < sizeof(part) ? length : sizeof(part);
        if (!reader.Read(part, count)) return false;
        for (unsigned i = 0; i < count; ++i) if (!part[i]) return false;
        length -= count;
    }
    return true;
}

template<class Reader>
bool CheckSavedDvarList(Reader &reader, unsigned registryCapacity)
{
    unsigned count = 0, nameLength, valueLength;
    while (reader.ReadInt32(nameLength)) {
        if (nameLength == 0xffffffffu) return true;
        if (count == registryCapacity || !nameLength ||
            !ReadCheckpointText(reader, nameLength, SaveDvarStringLimit) ||
            !reader.ReadInt32(valueLength) ||
            !ReadCheckpointText(reader, valueLength, SaveDvarStringLimit)) return false;
        ++count;
    }
    return false;
}

template<class Reader>
bool CheckSavedDvarFraming(Reader &reader, unsigned registryCapacity)
{
    return CheckSavedDvarList(reader, registryCapacity) && reader.AtEnd();
}

template<class Reader>
bool ConsumeCheckpointBytes(Reader &reader, unsigned size)
{
    unsigned char part[512];
    while (size) {
        const unsigned take = size < sizeof(part) ? size : sizeof(part);
        if (!reader.Read(part, take)) return false;
        size -= take;
    }
    return true;
}

// Mirror G_TransferMigrationLevelHeader through the two world configstrings.
// The header repeats the donor frame and score; verify them before role switch.
template<class Reader>
bool CheckLevelPrefix(Reader &reader, unsigned slots, unsigned expectedFrame,
                      unsigned expectedStart, unsigned expectedScore, unsigned dvarCapacity)
{
    unsigned entities, frame, start, score[10], connected, sorted[18], pending;
    if (!slots || slots > 18 || !reader.ReadInt32(entities) || entities > 1024 ||
        !reader.ReadInt32(frame) || frame != expectedFrame ||
        !reader.ReadInt32(start) || start != expectedStart ||
        !ConsumeCheckpointBytes(reader, 8) ||
        !reader.Read(score, sizeof(score)) || score[1] != expectedScore ||
        !ConsumeCheckpointBytes(reader, 4 + 2 * sizeof(score)) ||
        !reader.ReadInt32(connected) || connected > slots || !reader.Read(sorted, sizeof(sorted))) return false;
    unsigned used = 0;
    for (unsigned i = 0; i < connected; ++i) {
        if (sorted[i] >= slots || (used & (1u << sorted[i]))) return false;
        used |= 1u << sorted[i];
    }
    if (!ConsumeCheckpointBytes(reader, 0x250e0 + 4 + 3 * 8) ||
        !reader.ReadInt32(pending) || pending > 256 ||
        !ConsumeCheckpointBytes(reader, pending * 12 + 0x80 + 4) ||
        !CheckSavedDvarList(reader, dvarCapacity)) return false;
    for (unsigned i = 0; i < 2; ++i) {
        unsigned char length[2];
        if (!reader.Read(length, 2) ||
            !ReadCheckpointText(reader, length[0] | (unsigned(length[1]) << 8), ConfigStringLimit)) return false;
    }
    return true;
}

template<class Reader>
bool CheckServerInitFraming(Reader &reader, bool zombies, unsigned fieldSets, unsigned fieldsPerSet)
{
    unsigned server[3];
    if (!reader.Read(server, sizeof(server))) return false;
    for (unsigned i = 0; i < ConfigStringCount; ++i) {
        if (zombies && i == ZombieConfigStringSkip) continue;
        unsigned char bytes[2];
        if (!reader.Read(bytes, sizeof(bytes)) ||
            !ReadCheckpointText(reader, bytes[0] | (unsigned(bytes[1]) << 8), ConfigStringLimit)) return false;
    }
    unsigned registration, hash, version;
    if (!reader.ReadInt32(registration) || registration > 1 ||
        !reader.ReadInt32(hash) || !reader.ReadInt32(version)) return false;
    for (unsigned set = 0; set < fieldSets; ++set) {
        unsigned count;
        if (!reader.ReadInt32(count) || count > fieldsPerSet) return false;
        for (unsigned i = 0; i < count; ++i) {
            unsigned char length, bitOffset;
            unsigned definition[6], bits;
            if (!reader.Read(&length, 1) || !ReadCheckpointText(reader, length, 127) ||
                !reader.Read(definition, sizeof(definition)) || !reader.Read(&bitOffset, 1) ||
                !reader.ReadInt32(bits)) return false;
        }
        if (!reader.ReadInt32(count) || count > fieldsPerSet) return false;
        for (unsigned i = 0; i < count; ++i) {
            unsigned netField[2];
            if (!reader.Read(netField, sizeof(netField))) return false;
        }
    }
    return reader.AtEnd();
}

template<class Reader>
bool CheckEndMarker(Reader &reader)
{
    unsigned char end;
    return reader.Read(&end, 1) && end == 0 && reader.AtEnd();
}

// Segment 2 continues into map-specific navigation and client state after glass.
// Consume only the prefix whose layout is independent of the promoted server.
template<class Reader>
bool CheckMainStatePrefix(Reader &reader, unsigned glassCapacity)
{
    unsigned count;
    if (!reader.ReadInt32(count) || !count || count > 256) return false;
    for (unsigned weapon = 1; weapon < count; ++weapon) {
        unsigned char length;
        if (!reader.Read(&length, 1) || !length || !ReadCheckpointText(reader, length, 255)) return false;
    }
    if (!reader.ReadInt32(count) || count > 512) return false;
    unsigned score[3];
    for (unsigned i = 0; i < count; ++i) if (!reader.Read(score, sizeof(score))) return false;

    unsigned char spawn[0xc0];
    if (!reader.ReadInt32(count) || count > 200) return false;
    for (unsigned i = 0; i < count; ++i) if (!reader.Read(spawn, sizeof(spawn))) return false;
    unsigned char present[256];
    for (auto &used : present) {
        unsigned char preset[0x40];
        if (!reader.Read(&used, 1) || used > 1) return false;
        if (used && (!reader.Read(preset, sizeof(preset)) ||
            ReadLength(preset + 36) >= 8 || ReadLength(preset + 40) >= 3 ||
            ReadLength(preset + 56) >= 5)) return false;
    }
    for (unsigned i = 0; i < 272; ++i) {
        unsigned char used;
        if (!reader.Read(&used, 1) || used > 1) return false;
        if (!used) continue;
        unsigned references;
        unsigned char influencer[0x88];
        if (!reader.ReadInt32(references) || !reader.Read(influencer, sizeof(influencer))) return false;
        const unsigned entity = references & 0xffffu, preset = references >> 16;
        if ((entity != 0xffffu && entity >= 1024) ||
            (preset != 0xffffu && (preset >= 256 || !present[preset])) ||
            influencer[0] != 1 || influencer[1] > 1 || influencer[2] > 1 ||
            ReadLength(influencer + 24) || ReadLength(influencer + 28)) return false;
    }
    if (!reader.ReadInt32(count) || count > glassCapacity) return false;
    for (unsigned i = 0; i < count; ++i) {
        unsigned char state;
        unsigned impact[6];
        if (!reader.Read(&state, 1) || state > 15 ||
            (state == 2 && !reader.Read(impact, sizeof(impact)))) return false;
    }
    return true;
}

} // namespace MigrationCheckpoint
