// Tests of cop-blips' decisions. Build and run: g++ -std=c++17 -O1 logic_test.cpp -o /tmp/logic_test && /tmp/logic_test
#include <cstdio>
#include <cstring>
#include <vector>

#include "freestanding.h"
#include "logic.h"

using namespace copblips;

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

// Hashes VISE checks against the 1.0.2.1 binary (vise_game.hpp, world_nav.luau).
static void name_hashes_match_the_games() {
    check(joaat("COP") == 0xA49E591Cu, "joaat(COP) is the cop relationship group");
    check(joaat("REL_GANG_KOLT_AND_ASSOCIATES") == 0xCC7D7358u, "joaat(REL_GANG_KOLT_AND_ASSOCIATES), a group scripts set");
    check(joaat("REL_GANG_FAP") == 0x7BA5D029u, "joaat(REL_GANG_FAP), a group scripts set");
    check(joaat("COLOR_RED") == 0x333FC632u, "joaat(COLOR_RED)");
    check(joaat("BLIP_STYLE_WAYPOINT") == 0x85C4987Bu, "joaat(BLIP_STYLE_WAYPOINT)");
    check(joaat("color_red") == joaat("COLOR_RED"), "the hash ignores case");
}

static void cops_and_fighters_get_blips() {
    const uint32_t civilian_group = joaat("GEN_POP");
    check(classify(false, kRelCop, false) == Kind::Cop, "a cop is a cop, fighting or not");
    check(classify(false, kRelCop, true) == Kind::Cop, "a cop fighting the player stays blue, not red");
    check(classify(false, joaat("REL_GANG_M7"), false) == Kind::Enemy, "a gang member in stealth, not fighting, is red");
    check(classify(false, joaat("REL_PLAYER_ENEMY"), false) == Kind::Enemy, "a group that hates the player is red");
    check(joaat("CRIMINAL") == 0xB94FC338u && classify(false, 0xB94FC338u, false) == Kind::Enemy,
          "an ambient criminal (the group seen most in the gang area) is red");
    check(classify(true, joaat("REL_GANG_M7"), false) == Kind::None, "a dead gang member gets no blip");
    check(classify(false, joaat("TOURIST_YOUNG"), false) == Kind::None, "a tourist gets no blip");
    check(classify(false, civilian_group, true) == Kind::Enemy, "anyone else fighting the player is an enemy");
    check(classify(false, civilian_group, false) == Kind::None, "a calm civilian gets no blip");
    check(classify(true, kRelCop, true) == Kind::None, "a dead cop gets no blip");
    const bool incapacitated = true;  // down passes dead, dying or incapacitated alike
    check(classify(incapacitated, joaat("CRIMINAL"), true) == Kind::None, "an incapacitated criminal still fighting gets no blip");
}

// Fake game memory: one managed array at kArrayAt.
constexpr uint64_t kArrayAt = 0x200000;
static std::vector<uint8_t> g_memory;
static bool fake_read(uint64_t at, void* to, size_t bytes) {
    if (at < kArrayAt || at + bytes > kArrayAt + g_memory.size()) return false;
    std::memcpy(to, g_memory.data() + (at - kArrayAt), bytes);
    return true;
}
static void make_array(uint64_t count, const std::vector<Handle>& handles) {
    g_memory.assign(kHandlesAt + handles.size() * 16, 0);
    std::memcpy(g_memory.data() + 16, &count, 8);
    for (size_t i = 0; i < handles.size(); ++i) std::memcpy(g_memory.data() + kHandlesAt + i * 16, &handles[i], 16);
}

static void the_ped_array_decodes() {
    const Handle a{0x11, 0x22}, b{0x33, 0x44}, none{0, 0};
    Handle out[8];
    make_array(3, {a, none, b});
    const int n = decode_ped_array(kArrayAt, fake_read, out, 8);
    check(n == 2 && out[0] == a && out[1] == b, "three slots, one empty: the two handles");
    make_array(3, {a, none, b});
    check(decode_ped_array(kArrayAt, fake_read, out, 1) == 1, "the cap holds");
    check(decode_ped_array(0, fake_read, out, 8) == -1, "a null array is refused");
    make_array(kMostPeds + 1, {});
    check(decode_ped_array(kArrayAt, fake_read, out, 8) == -1, "an absurd count is refused");
    make_array(5, {a});
    check(decode_ped_array(kArrayAt, fake_read, out, 8) == 1, "a count past readable memory stops at the end");
}

static void hash_settings_parse() {
    const uint32_t fallback = 0x811F9939u;  // the default person style
    check(parse_hash("", fallback) == fallback, "an empty setting keeps the default");
    check(parse_hash("0x291894ad", fallback) == 0x291894ADu, "a hex setting reads as that hash");
    check(parse_hash("0X2262B668", fallback) == 0x2262B668u, "hex reads in either case");
    check(parse_hash("COLOR_RED", fallback) == joaat("COLOR_RED"), "a name setting reads as its joaat");
}

// The runtime-free helpers the plugin reads cop-blips.ini and writes its log with.
static void settings_and_log_helpers_work() {
    check(fs::to_float("0.5") == 0.5f, "scale 0.5 reads as 0.5");
    check(fs::to_float(" .75") == 0.75f, "scale .75 reads as 0.75");
    check(fs::to_float("1") == 1.0f, "scale 1 reads as 1");
    check(fs::to_float("big") < 0.0f, "no digits reads as -1, which the range check refuses");
    check(fs::to_long("250") == 250 && fs::to_long("-3") == -3, "integers read with their sign");
    check(fs::same("cops", "cops") && !fs::same("cops", "cop"), "keys compare whole");
    char small[4];
    fs::copy(small, sizeof small, "COLOR_RED");
    check(std::strcmp(small, "COL") == 0, "a copy is cut to fit and terminated");
    fs::Line l;
    l.add("native ").hex(0x8173B594DC070A03ull).add(" n=").add(-42L);
    check(std::strcmp(l.text, "native 8173b594dc070a03 n=-42") == 0, "log lines format text, hex and numbers");
}

int main() {
    settings_and_log_helpers_work();
    name_hashes_match_the_games();
    cops_and_fighters_get_blips();
    the_ped_array_decodes();
    hash_settings_parse();
    std::printf("%s: %d failed\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}
