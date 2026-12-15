// cop-blips: small minimap blips on cops (blue) and on gang members and anyone
// fighting the player (red). A ViceHook plugin (.asi); settings in cop-blips.ini beside it.
#include <windows.h>

#include "freestanding.h"
#include "logic.h"
#include "nativecaller.h"

using copblips::Handle;
using copblips::joaat;
using copblips::Kind;

namespace {

// Native ids (ViceHook's natives.h; the same ids VISE uses for these calls).
constexpr uint64_t PLAYER_PED_ID = 0x6471F11FF69D8A77ull;
constexpr uint64_t GET_PED_NEARBY_PEDS = 0x8173B594DC070A03ull;
constexpr uint64_t GET_PED_RELATIONSHIP_GROUP_HASH = 0x9D26A0FB82422FB7ull;
constexpr uint64_t IS_PED_IN_COMBAT = 0x9959D871B7A60E03ull;
constexpr uint64_t IS_PED_DEAD_OR_DYING = 0x7736AFC7CCE82124ull;
// _IS_PED_INCAPACITATED (handler 0x144BDCE60): the game's downed-but-alive test, BOOL (Ped).
constexpr uint64_t IS_PED_INCAPACITATED = 0x153112DE9E89808Cull;
constexpr uint64_t DOES_ENTITY_EXIST = 0xD1F0E9882BD42914ull;
constexpr uint64_t BLIP_ADD_FOR_ENTITY = 0x2591839EDC08B3D0ull;
constexpr uint64_t BLIP_ADD_MODIFIER = 0x40E921D099D2C9B5ull;
constexpr uint64_t SET_BLIP_SCALE = 0x84D05DA82C78BBE9ull;
constexpr uint64_t REMOVE_BLIP = 0xB8555AB50D3C3625ull;
constexpr uint64_t DOES_BLIP_EXIST = 0xBF7F4C4E327D05E8ull;

constexpr uint64_t kNeeded[] = {PLAYER_PED_ID, GET_PED_NEARBY_PEDS, GET_PED_RELATIONSHIP_GROUP_HASH,
                                IS_PED_IN_COMBAT, IS_PED_DEAD_OR_DYING, IS_PED_INCAPACITATED, DOES_ENTITY_EXIST,
                                BLIP_ADD_FOR_ENTITY, BLIP_ADD_MODIFIER, SET_BLIP_SCALE,
                                REMOVE_BLIP, DOES_BLIP_EXIST};

// Blip definitions from the game's data/ui/loose/map/data/blip_data (data.rpf).
// The person style scripts give most entity blips; it draws, with its dot colour on layer 0.
constexpr uint32_t kPersonStyle = 0x811F9939u;
// Modifiers whose only component sets colour layer 0: COLOR_RED (scripts add it with
// BLIP_ADD_MODIFIER) and COLOR_BLUE (the only blue one; no modifier sets COLOR_BLUEDARK).
constexpr uint32_t kRedModifier = 0x291894ADu;
constexpr uint32_t kBlueModifier = 0x2262B668u;
// The entity's blip slot every script call names: the handler makes the blip in this
// slot and returns the slot's id, so a key of 0 makes no blip (sub_1429E97C0).
constexpr uint32_t kEntityBlipSlot = 0xEA2BE367u;

constexpr int kMostTracked = 256;
constexpr DWORD kMinIntervalMs = 50;
constexpr DWORD kMaxIntervalMs = 5000;
constexpr float kMinScale = 0.1f;
constexpr float kMaxScale = 2.0f;

struct Settings {
    bool cops = true;
    bool enemies = true;
    bool all_peds = false;  // test: every live ped nearby gets an enemy blip
    DWORD interval_ms = 250;
    float scale = 0.5f;
    char cop_style[64] = {};
    char enemy_style[64] = {};
    char cop_modifier[64] = {};
    char enemy_modifier[64] = {};
};

struct Tracked {
    Handle ped;
    int blip = 0;
    Kind kind = Kind::None;
    bool seen = false;
};

// PengVIn refuses a DLL without a base-relocation table; this absolute address
// gives the image one entry (build.sh checks it is there).
HMODULE g_module = nullptr;
extern "C" __declspec(dllexport) HMODULE* const cop_blips_reloc_anchor = &g_module;
Settings g_settings;
uint32_t g_style[3] = {};  // by Kind
uint32_t g_modifier[3] = {};  // by Kind; 0: none
Tracked g_tracked[kMostTracked];
int g_tracked_count = 0;

// A line in ViceHook.log, started with the plugin's name.
fs::Line line() {
    fs::Line l;
    l.add("cop-blips: ");
    return l;
}

void log(const fs::Line& l) {
    logLine(l.text);
}

Entity entity(const Handle& h) {
    Entity e;
    e.a = h.a;
    e.b = h.b;
    return e;
}

// ---- settings ---------------------------------------------------------------

// `s` without leading and trailing blanks, in place.
char* trim(char* s) {
    while (*s == ' ' || *s == '\t') ++s;
    for (size_t n = fs::length(s); n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r'); --n) s[n - 1] = 0;
    return s;
}

void apply_setting(const char* key, const char* value) {
    Settings& s = g_settings;
    if (fs::same(key, "cops")) s.cops = fs::to_long(value) != 0;
    else if (fs::same(key, "enemies")) s.enemies = fs::to_long(value) != 0;
    else if (fs::same(key, "all_peds")) s.all_peds = fs::to_long(value) != 0;
    else if (fs::same(key, "interval_ms")) {
        const long ms = fs::to_long(value);
        if (ms >= static_cast<long>(kMinIntervalMs) && ms <= static_cast<long>(kMaxIntervalMs)) s.interval_ms = static_cast<DWORD>(ms);
    } else if (fs::same(key, "scale")) {
        const float f = fs::to_float(value);
        if (f >= kMinScale && f <= kMaxScale) s.scale = f;
    } else if (fs::same(key, "cop_style")) fs::copy(s.cop_style, sizeof s.cop_style, value);
    else if (fs::same(key, "enemy_style")) fs::copy(s.enemy_style, sizeof s.enemy_style, value);
    else if (fs::same(key, "cop_modifier")) fs::copy(s.cop_modifier, sizeof s.cop_modifier, value);
    else if (fs::same(key, "enemy_modifier")) fs::copy(s.enemy_modifier, sizeof s.enemy_modifier, value);
}

// One `key=value` line; ';' and '#' start a comment.
void parse_line(char* text) {
    for (char* c = text; *c; ++c)
        if (*c == ';' || *c == '#') {
            *c = 0;
            break;
        }
    char* eq = const_cast<char*>(fs::find(text, '='));
    if (!eq) return;
    *eq = 0;
    apply_setting(trim(text), trim(eq + 1));
}

// cop-blips.ini beside the .asi.
void read_settings() {
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(g_module, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    DWORD dot = n;
    while (dot > 0 && path[dot - 1] != L'.' && path[dot - 1] != L'\\' && path[dot - 1] != L'/') --dot;
    if (dot == 0 || path[dot - 1] != L'.' || dot + 4 >= MAX_PATH) return;
    path[dot] = L'i';
    path[dot + 1] = L'n';
    path[dot + 2] = L'i';
    path[dot + 3] = 0;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        log(line().add("no cop-blips.ini beside the plugin: defaults"));
        return;
    }
    static char text[8192];
    DWORD got = 0;
    if (!ReadFile(file, text, sizeof text - 1, &got, nullptr)) got = 0;
    CloseHandle(file);
    text[got] = 0;
    for (char* at = text; at;) {
        char* next = const_cast<char*>(fs::find(at, '\n'));
        if (next) *next++ = 0;
        parse_line(at);
        at = next;
    }
}

// ---- blips --------------------------------------------------------------------

void remove_blip(int& blip) {
    if (blip == 0) return;
    vh::invoke<void>(REMOVE_BLIP, reinterpret_cast<uint64_t>(&blip));
    blip = 0;
}

// A blip on the ped, made as the game's scripts make theirs:
// BLIP_ADD_FOR_ENTITY(style, entity, 0xea2be367, 0, {0}, 1), then its colour modifier.
int add_blip(const Handle& ped, Kind kind) {
    Vector3 no_offset;
    const int k = static_cast<int>(kind);
    const int blip = vh::invoke<int>(BLIP_ADD_FOR_ENTITY, g_style[k], entity(ped), kEntityBlipSlot, 0, no_offset, true);
    if (blip == 0) return 0;
    if (g_modifier[k]) vh::invoke<BOOL>(BLIP_ADD_MODIFIER, blip, g_modifier[k]);
    vh::invoke<BOOL>(SET_BLIP_SCALE, blip, g_settings.scale);
    return blip;
}

Tracked* find(const Handle& ped) {
    for (int i = 0; i < g_tracked_count; ++i)
        if (g_tracked[i].ped == ped) return &g_tracked[i];
    return nullptr;
}

void drop(int i) {
    remove_blip(g_tracked[i].blip);
    g_tracked[i] = g_tracked[--g_tracked_count];
}

bool readable(uint64_t address, size_t bytes) {
    MEMORY_BASIC_INFORMATION info;
    if (!VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof info)) return false;
    if (info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const uint64_t end = reinterpret_cast<uint64_t>(info.BaseAddress) + info.RegionSize;
    return address + bytes <= end;
}

int nearby_peds(const Handle& player, Handle* out, int cap) {
    alignas(16) uint64_t buf[8] = {};
    vh::invoke<void>(GET_PED_NEARBY_PEDS, entity(player), reinterpret_cast<uint64_t>(buf), -1);
    auto read = [](uint64_t at, void* to, size_t bytes) {
        if (!readable(at, bytes)) return false;
        memcpy(to, reinterpret_cast<const void*>(at), bytes);
        return true;
    };
    return copblips::decode_ped_array(buf[0], read, out, cap);
}

// What the passes since the last stats line saw, for ViceHook.log.
constexpr int kMostGroups = 8;
struct Stats {
    long passes = 0, list_failed = 0, peds = 0, down = 0, cops = 0, enemies = 0, added = 0, refused = 0;
    uint32_t groups[kMostGroups] = {};
    long group_peds[kMostGroups] = {};
    int group_count = 0;
    void saw_group(uint32_t group) {
        for (int i = 0; i < group_count; ++i)
            if (groups[i] == group) {
                ++group_peds[i];
                return;
            }
        if (group_count == kMostGroups) return;
        groups[group_count] = group;
        group_peds[group_count++] = 1;
    }
};
Stats g_stats;
constexpr DWORD kStatsEveryMs = 10000;

void log_stats() {
    const Stats& s = g_stats;
    log(line().add("last ").add(s.passes).add(" passes: lists failed ").add(s.list_failed).add(", peds ")
            .add(s.peds).add(", down ").add(s.down).add(", cops ").add(s.cops).add(", enemies ").add(s.enemies).add(", blips made ")
            .add(s.added).add(", refused ").add(s.refused).add(", alive ").add(long(g_tracked_count)));
    fs::Line groups = line();
    groups.add("relationship groups seen (cop ").hex(copblips::kRelCop).add("):");
    for (int i = 0; i < s.group_count; ++i) groups.add(" ").hex(s.groups[i]).add("x").add(s.group_peds[i]);
    log(groups);
    g_stats = Stats{};
}

Kind kind_of(const Handle& ped, const Entity& player) {
    const Entity e = entity(ped);
    if (!vh::invoke<BOOL>(DOES_ENTITY_EXIST, e)) return Kind::None;
    const bool down = vh::invoke<BOOL>(IS_PED_DEAD_OR_DYING, e, true) != 0 ||
                      vh::invoke<BOOL>(IS_PED_INCAPACITATED, e) != 0;
    if (down) ++g_stats.down;
    const uint32_t group = vh::invoke<Hash>(GET_PED_RELATIONSHIP_GROUP_HASH, e);
    const bool fighting = vh::invoke<BOOL>(IS_PED_IN_COMBAT, e, player) != 0;
    g_stats.saw_group(group);
    Kind kind = copblips::classify(down, group, fighting);
    if (kind == Kind::None && g_settings.all_peds && !down) kind = Kind::Enemy;
    if (kind == Kind::Cop) ++g_stats.cops;
    if (kind == Kind::Enemy) ++g_stats.enemies;
    if (kind == Kind::Cop && !g_settings.cops) return Kind::None;
    if (kind == Kind::Enemy && !g_settings.enemies) return Kind::None;
    return kind;
}

// One pass: blips for the cops and enemies near the player, none for anyone else.
void update() {
    const Entity player = vh::invoke<Entity>(PLAYER_PED_ID);
    if (!player.valid()) return;
    const Handle me{player.a, player.b};
    static Handle peds[kMostTracked];
    const int count = nearby_peds(me, peds, kMostTracked);
    ++g_stats.passes;
    if (count < 0) {
        ++g_stats.list_failed;
        return;
    }
    g_stats.peds += count;
    for (int i = 0; i < g_tracked_count; ++i) g_tracked[i].seen = false;
    for (int i = 0; i < count; ++i) {
        if (peds[i] == me) continue;
        const Kind kind = kind_of(peds[i], player);
        Tracked* t = find(peds[i]);
        if (kind == Kind::None) continue;  // an earlier blip goes below, unseen
        if (t && t->kind == kind && t->blip != 0 && vh::invoke<BOOL>(DOES_BLIP_EXIST, t->blip)) {
            t->seen = true;
            continue;
        }
        if (!t) {
            if (g_tracked_count == kMostTracked) continue;
            t = &g_tracked[g_tracked_count++];
            *t = Tracked{peds[i]};
        }
        remove_blip(t->blip);
        t->blip = add_blip(peds[i], kind);
        ++(t->blip ? g_stats.added : g_stats.refused);
        t->kind = kind;
        t->seen = t->blip != 0;
    }
    for (int i = g_tracked_count - 1; i >= 0; --i)
        if (!g_tracked[i].seen) drop(i);
}

bool natives_present() {
    for (uint64_t id : kNeeded) {
        if (nativeExists(id)) continue;
        log(line().add("native ").hex(id).add(" is not in this game build: off"));
        return false;
    }
    return true;
}

void main_fiber() {
    read_settings();
    if (!natives_present()) {
        for (;;) WAIT(1000);
    }
    const int cop = static_cast<int>(Kind::Cop), enemy = static_cast<int>(Kind::Enemy);
    g_style[cop] = copblips::parse_hash(g_settings.cop_style, kPersonStyle);
    g_style[enemy] = copblips::parse_hash(g_settings.enemy_style, kPersonStyle);
    g_modifier[cop] = copblips::parse_hash(g_settings.cop_modifier, kBlueModifier);
    g_modifier[enemy] = copblips::parse_hash(g_settings.enemy_modifier, kRedModifier);
    log(line()
            .add("on: cop style ").hex(g_style[cop]).add(" + modifier ").hex(g_modifier[cop])
            .add(", enemy style ").hex(g_style[enemy]).add(" + modifier ").hex(g_modifier[enemy])
            .add(", scale ").add(long(g_settings.scale * 100.0f + 0.5f)).add("%, every ")
            .add(long(g_settings.interval_ms)).add(" ms, cops ").add(long(g_settings.cops))
            .add(", enemies ").add(long(g_settings.enemies)).add(", all_peds ").add(long(g_settings.all_peds)));
    const long passes_per_stats = long(kStatsEveryMs / g_settings.interval_ms);
    for (;;) {
        update();
        if (g_stats.passes >= passes_per_stats) log_stats();
        WAIT(g_settings.interval_ms);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, main_fiber);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
    }
    return TRUE;
}
