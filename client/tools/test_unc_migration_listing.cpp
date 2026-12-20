#include "unc_migration_listing.h"

#include <cassert>
#include <cstring>

int main()
{
    using namespace UNC_MigrationListingCodec;
    char wire[DescriptionSize] = {};
    UNC_MigrationListing decoded = {};
    assert(!Decode(wire, decoded));

    const UNC_MigrationListing suppressed = {};
    assert(Encode(wire, suppressed));
    assert(Decode(wire, decoded));
    assert(!decoded.advertised && !decoded.pin[0]);

    const UNC_MigrationListing publicLobby = {true, "Raid Lobby", "", "tdm"};
    assert(Encode(wire, publicLobby));
    assert(Decode(wire, decoded));
    assert(decoded.advertised && !decoded.pin[0]);
    assert(std::strcmp(decoded.name, publicLobby.name) == 0);
    assert(std::strcmp(decoded.playlist, publicLobby.playlist) == 0);

    const UNC_MigrationListing privateLobby = {true, "Town Lobby", "0392", "zm"};
    assert(Encode(wire, privateLobby));
    assert(Decode(wire, decoded));
    assert(decoded.advertised && std::strcmp(decoded.pin, privateLobby.pin) == 0);
    wire[PayloadOffset + 1 + sizeof(privateLobby.name)] ^= 1;
    assert(!Decode(wire, decoded));
    assert(std::strcmp(decoded.pin, privateLobby.pin) == 0);

    assert(!Encode(wire, {true, "Town Lobby", "392", "zm"}));
    assert(!Encode(wire, {false, "", "0392", ""}));
    assert(!Encode(wire, {true, "Invalid\\Name", "", ""}));
    assert(!Encode(wire, {true, "", "", ""}));

    UNC_MigrationListing full = {true, "", "", ""};
    std::memset(full.name, 'x', sizeof(full.name));
    assert(!Encode(wire, full));
    full.name[sizeof(full.name) - 1] = '\0';
    assert(Encode(wire, full));
    assert(Decode(wire, decoded));
    assert(std::strcmp(decoded.name, full.name) == 0);

    assert(Encode(wire, privateLobby));
    wire[PayloadOffset] = static_cast<char>(Mode::Public);
    const unsigned checksum = Checksum(wire);
    for (unsigned i = 0; i < 4; ++i) wire[ChecksumOffset + i] = static_cast<char>(checksum >> (8 * i));
    assert(!Decode(wire, decoded));
    return 0;
}
