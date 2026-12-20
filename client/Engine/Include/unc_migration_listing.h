#pragma once

struct UNC_MigrationListing {
    bool advertised;
    char name[64];
    char pin[5];
    char playlist[32];
};

bool UNC_DirectMigrationCaptureListing(UNC_MigrationListing &listing);
bool UNC_DirectMigrationApplyListing(const UNC_MigrationListing &listing);
void UNC_DirectMigrationRetireListing();

namespace UNC_MigrationListingCodec {

constexpr unsigned DescriptionSize = 256;
constexpr unsigned ChecksumOffset = 4;
constexpr unsigned PayloadOffset = 8;

enum class Mode : unsigned char { Suppressed = 1, Public = 2, Private = 3 };

inline unsigned Checksum(const char (&description)[DescriptionSize])
{
    unsigned hash = 2166136261u;
    for (unsigned i = PayloadOffset; i < DescriptionSize; ++i) {
        hash ^= static_cast<unsigned char>(description[i]);
        hash *= 16777619u;
    }
    return hash;
}

template <unsigned N>
bool HasEnd(const char (&text)[N])
{
    for (unsigned i = 0; i < N; ++i) {
        if (!text[i]) return true;
    }
    return false;
}

template <unsigned N>
bool ReadText(const char *&position, char (&text)[N])
{
    bool ended = false;
    for (unsigned i = 0; i < N; ++i) {
        const char next = *position++;
        if (ended && next) return false;
        text[i] = next;
        if (!next) ended = true;
    }
    return ended;
}

template <unsigned N>
void WriteText(char *&position, const char (&text)[N])
{
    for (unsigned i = 0; i < N && text[i]; ++i) position[i] = text[i];
    position += N;
}

inline bool IsValid(const UNC_MigrationListing &listing)
{
    if (!HasEnd(listing.name) || !HasEnd(listing.pin) || !HasEnd(listing.playlist)) return false;
    if (!listing.advertised) return !listing.name[0] && !listing.pin[0] && !listing.playlist[0];
    if (!listing.name[0]) return false;
    for (const auto *character = listing.name; *character; ++character) {
        const auto value = static_cast<unsigned char>(*character);
        if (value < 32 || value == 127 || value == '\\' || value == '"') return false;
    }
    if (listing.pin[0]) {
        for (unsigned i = 0; i < 4; ++i) {
            if (listing.pin[i] < '0' || listing.pin[i] > '9') return false;
        }
        if (listing.pin[4]) return false;
    }
    for (const auto *character = listing.playlist; *character; ++character) {
        const char value = *character;
        if ((value < 'a' || value > 'z') && (value < '0' || value > '9') && value != '-' && value != '_')
            return false;
    }
    return true;
}

// The native loader ignores SaveHeader::description. This keeps the seven
// compressed segments byte-for-byte identical for local fixtures and tools.
inline bool Encode(char (&description)[DescriptionSize], const UNC_MigrationListing &listing)
{
    if (!IsValid(listing)) return false;
    for (auto &value : description) value = 0;
    description[0] = 'U';
    description[1] = 'N';
    description[2] = 'C';
    description[3] = 1; // Metadata format version.
    const auto mode = !listing.advertised ? Mode::Suppressed :
                      listing.pin[0] ? Mode::Private : Mode::Public;
    description[PayloadOffset] = static_cast<char>(mode);
    char *position = description + PayloadOffset + 1;
    WriteText(position, listing.name);
    WriteText(position, listing.pin);
    WriteText(position, listing.playlist);
    const unsigned checksum = Checksum(description);
    for (unsigned i = 0; i < 4; ++i)
        description[ChecksumOffset + i] = static_cast<char>(checksum >> (8 * i));
    return true;
}

inline bool Decode(const char (&description)[DescriptionSize], UNC_MigrationListing &listing)
{
    if (description[0] != 'U' || description[1] != 'N' || description[2] != 'C' || description[3] != 1)
        return false;
    unsigned checksum = 0;
    for (unsigned i = 0; i < 4; ++i)
        checksum |= static_cast<unsigned>(static_cast<unsigned char>(description[ChecksumOffset + i])) << (8 * i);
    if (checksum != Checksum(description)) return false;

    const auto mode = static_cast<Mode>(description[PayloadOffset]);
    if (mode != Mode::Suppressed && mode != Mode::Public && mode != Mode::Private) return false;
    UNC_MigrationListing decoded = {};
    decoded.advertised = mode != Mode::Suppressed;
    const char *position = description + PayloadOffset + 1;
    if (!ReadText(position, decoded.name) || !ReadText(position, decoded.pin) ||
        !ReadText(position, decoded.playlist)) return false;
    while (position < description + DescriptionSize)
        if (*position++) return false;
    if (!IsValid(decoded) || (mode == Mode::Private) != (decoded.pin[0] != 0)) return false;
    listing = decoded;
    return true;
}

} // namespace UNC_MigrationListingCodec
