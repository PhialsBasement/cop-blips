# cop-blips

A ViceHook plugin (`.asi`) that puts small minimap blips on cops (blue) and on gang
members and anyone fighting the player (red). Built for ViceHook 0.6.1 on GTA VI 1.0.2.1, and
census-clean under PengVIn.

Every `interval_ms` it lists the peds near the player (`GET_PED_NEARBY_PEDS`) and gives
each a blip by what it is:

- **Cop:** relationship group `COP` (`GET_PED_RELATIONSHIP_GROUP_HASH`).
- **Enemy:** a gang or hostile group, in combat or not (so gang members show while you
  sneak): every `REL_GANG*` group, `REL_PILL_GANG`, `REL_BILL_MAFIA`, `CRIMINAL`, and the groups that
  hate the player (`REL_PLAYER_ENEMY`, `CRIMINAL_PLAYER_ENEMY`, `REL_HATE_ALL_PEDS`); and
  anyone else `IS_PED_IN_COMBAT` with the player. Group names are those of the game's
  `data/relationships.meta` (in `data.rpf`).
- **Nothing:** dead, dying or incapacitated peds (`_IS_PED_INCAPACITATED`,
  `0x153112DE9E89808C`, the downed state the scripts test), and everyone else. Their blips go, as do those of
  peds no longer near.

Blips are made as the game's own scripts make theirs (decompiled scripts in
the decompiled game scripts, e.g. `shared::func_26e8a6`): `BLIP_ADD_FOR_ENTITY(style, entity,
0xea2be367, 0, {0}, 1)`. The third argument is the entity's blip slot key: the handler
(`sub_1444F8DE0` → `sub_1429E97C0`) makes the blip in that slot and returns the slot's id,
so a key of 0 returns 0 and makes nothing.

Style and colour come from the game's blip definitions, `data/ui/loose/map/data/blip_data`
in `data.rpf` (a PSO; its definition map decoded entry by entry with rpf9-toolset's
`psolib/pso_decode.py`). Each definition is a hash, an optional parent and a list of
components; colour components set a layer, and layer 0 is the dot.

- Style `0x811f9939`, the person style the scripts use most, draws a dot. Through its
  parent `0x19365607` its layer 0 is `0x63830c2c` (the teal seen in game).
- Modifier `0x291894ad` sets only layer 0 = `COLOR_RED` (the scripts add it with
  `BLIP_ADD_MODIFIER`); modifier `0x2262b668` sets only layer 0 = `COLOR_BLUE`. No
  modifier sets `COLOR_BLUEDARK` alone; it appears only in full cop styles (`0x5f205e6`,
  `0xa0ed772a`, `0xe793a75a`).

Rejected: the colour override (`0xB8122E322D15FD34`) writes slot `+160`
(`sub_1429E9CB0`) but the dot kept its colour; the "Combat" blips of
`data/ai/components/blipcomponent` (style `0x318c617c`; `0xe65fe218` is a modifier, not
a style) did not draw when made by a script.

## VISE version

`vise/` holds the same mod as a Luau script for [VISE](https://github.com/letilav0/VISE):
same peds, same style and colour modifiers, and the same stats line in VISE's log.

Install: copy everything in `vise/scripts` into VISE's `scripts` folder, keeping
`lib/cop_blips` as it is:

```
scripts/
├── cop_blips.luau          the script VISE loads
└── lib/cop_blips/logic.luau
```

Settings are the constants at the top of `cop_blips.luau` (`SHOW_COPS`, `SHOW_ENEMIES`,
`BLIP_SCALE`, `UPDATE_EVERY_SECONDS`). On a reload or removal it takes its blips away.

Test and check:

```sh
luau vise/tests/logic.test.luau                                   # logic tests
python3 VISE/scripts/validate-luau-scripts.py --strict vise/scripts  # VISE's native/ABI check
```

## Files

- `cop_blips.cpp`: the plugin.
- `logic.h`: its decisions (name hash, classification, array decoding, hash settings).
- `freestanding.h`, `crt.cpp`: what it needs in place of the C runtime. It is built
  without one, because the runtime's startup and stdio import kernel32 functions
  PengVIn refuses.
- `cop-blips.ini`: settings, read beside the `.asi`.

## Build and test

```sh
VICEHOOK_SDK=/path/to/ViceHook/SDK ./build.sh   # cop-blips.asi (clang-cl, lld-link, cargo-xwin's MSVC libraries)
g++ -std=c++17 -O1 logic_test.cpp -o /tmp/logic_test && /tmp/logic_test
pengvin census --missing ViceHook.dll cop-blips.asi   # must show 0 missing
```

## Not yet checked in game

The VISE version has not been run in game yet.

Whether GTA VI's police are in the COP relationship group (no cop has been near a test
run yet).
