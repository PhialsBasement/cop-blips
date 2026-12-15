// cop-blips: the decisions, free of the game, so they can be tested anywhere.
#pragma once
#include <cstddef>
#include <cstdint>

namespace copblips {

// The game's 32-bit name hash (Jenkins one-at-a-time over the lowercased name).
constexpr uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        h += static_cast<uint8_t>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

// Relationship groups, by their names in the game's data/relationships.meta.
constexpr uint32_t kRelCop = joaat("COP");

// Groups marked as enemies even out of combat (stealth): every gang, ambient criminals,
// and the groups relationships.meta sets to hate the player.
constexpr uint32_t kHostileGroups[] = {
    joaat("REL_GANG"),                 joaat("REL_GANG_KOLT_AND_ASSOCIATES"), joaat("REL_GANG_FAP"),
    joaat("REL_GANG_KINGFISHERS"),     joaat("REL_GANG_M7"),                  joaat("REL_GANG_CASHCITY"),
    joaat("REL_GANG_LA_POLILLA_NEGRA"), joaat("REL_GANG_GUARDIA"),            joaat("REL_GANG_GRAVELLIS"),
    joaat("REL_GANG_RUSSIANMAFIA"),    joaat("REL_GANG_PTT"),                 joaat("REL_GANG_FINAL_CHAPTER"),
    joaat("REL_GANG_3AM_CLUB"),        joaat("REL_GANG_SAN_4_SAN"),           joaat("REL_PILL_GANG"),
    joaat("REL_BILL_MAFIA"),           joaat("REL_PLAYER_ENEMY"),             joaat("CRIMINAL_PLAYER_ENEMY"),
    joaat("REL_HATE_ALL_PEDS"),        joaat("CRIMINAL"),
};

constexpr bool hostile_group(uint32_t group) {
    for (uint32_t g : kHostileGroups)
        if (g == group) return true;
    return false;
}

enum class Kind { None, Cop, Enemy };

// Cops by relationship group; enemies by a gang or hostile group, or by fighting the player.
// `down`: dead, dying or incapacitated; such peds get no blip.
constexpr Kind classify(bool down, uint32_t relationship_group, bool in_combat_with_player) {
    if (down) return Kind::None;
    if (relationship_group == kRelCop) return Kind::Cop;
    if (hostile_group(relationship_group) || in_combat_with_player) return Kind::Enemy;
    return Kind::None;
}

// A 16-byte script entity handle, as two cells.
struct Handle {
    uint64_t a = 0, b = 0;
    constexpr bool valid() const { return a != 0 || b != 0; }
    constexpr bool operator==(const Handle& o) const { return a == o.a && b == o.b; }
};

// The managed array GET_PED_NEARBY_PEDS hands back (RAGE 9 scrArray, layout from
// ACDevkit/Kerosene via VISE): qword 2 of the header is the count, handles start at
// byte 0x28, 16 bytes each. `read(address, out, bytes)` copies memory and says
// whether it could. Returns how many handles went into `out`, or -1 for a bad array.
constexpr uint64_t kMostPeds = 512;
constexpr uint64_t kHandlesAt = 0x28;

template <typename Read>
int decode_ped_array(uint64_t array, Read read, Handle* out, int cap) {
    if (array < 0x10000) return -1;
    uint64_t header[3] = {};
    if (!read(array, header, sizeof header)) return -1;
    const uint64_t count = header[2];
    if (count > kMostPeds) return -1;
    int n = 0;
    for (uint64_t i = 0; i < count && n < cap; ++i) {
        uint64_t cell[2] = {};
        if (!read(array + kHandlesAt + i * 16, cell, sizeof cell)) break;
        Handle h{cell[0], cell[1]};
        if (h.valid()) out[n++] = h;
    }
    return n;
}

// A hash setting from cop-blips.ini: 0x... read as hex, else a name hashed with joaat;
// `fallback` when empty.
constexpr uint32_t parse_hash(const char* text, uint32_t fallback) {
    if (!text[0]) return fallback;
    if (text[0] != '0' || (text[1] != 'x' && text[1] != 'X')) return joaat(text);
    uint32_t v = 0;
    for (const char* c = text + 2; *c; ++c) {
        int d = -1;
        if (*c >= '0' && *c <= '9') d = *c - '0';
        else if (*c >= 'a' && *c <= 'f') d = *c - 'a' + 10;
        else if (*c >= 'A' && *c <= 'F') d = *c - 'A' + 10;
        if (d < 0) break;
        v = (v << 4) | static_cast<uint32_t>(d);
    }
    return v;
}

}  // namespace copblips
