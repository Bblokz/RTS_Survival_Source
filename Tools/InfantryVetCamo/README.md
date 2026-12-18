# Infantry veterancy camo tool (PepelZvezda)

Puts the Soviet infantry veterancy camo the owner picked on 2026-12-16 ("star helmet with Pepel mantle") on any squad
unit suit from a JSON spec: an ash mantle over shoulders, upper back and pack top, a char body, worn amber flames low on
the legs, and a char helmet or hood with a gold-rimmed red star filling the crown. Squads switch at the veterancy camo
level of `DA_VeterancyCamo` (index 2 = the third level); `ASquadController` applies it to every squad unit, also to
reinforcements and late-loaded soldiers.

Work files go to `Saved/InfantryVetCamo` (inventory, bakes, paints, previews, captures, sheets).

## Files

| file | what |
| --- | --- |
| `infcamo.py` | the CLI: inventory, bake, paint, import, vct, capture, live, regress |
| `pepelzvezda.py` | the painters: `atlas` (Mosin atlas by UV regions), `fabric` (colour/position rule picks the fabric, the rest stays stock), `tiles` (palette textures: whole tiles recoloured) |
| `camolib.py` | Pepel colours, noise, leak-safe stamps, the star, low flames; points twcamo at `Saved/InfantryVetCamo/parts` |
| `ue_inventory.py` | Unreal, read-only: meshes (OBJ), slot materials, base colour textures, every Blueprint that uses given assets |
| `ue_import.py` | Unreal: texture import, material copy with the base colour swapped, a test VeterancyCamoData |
| `ue_live_da.py` | Unreal: merges a test DA into the live DA (adds mesh keys, never drops any), checks the file on disk |
| `maskview.py` | debug: renders fabric/keep expressions tinted on the mesh |
| `regress.py` | repaints the live Mosin and hazmat textures from their 2026-12-16 bakes and compares |
| `specs/*.json` | one per suit texture |

Painting runs on twcamo canvases (`Source/Tools/TeamWeaponCamo/twcamo.py`, imported, not changed).

## A new suit

1. Write `specs/<Suit>.json` with `users_of` (its mesh and stock materials), run `python infcamo.py inventory <Suit>`:
   lists every Blueprint, slot material and base colour texture, dumps the meshes and textures.
2. Fill in `parts` (mesh, slot ids; `bake_from` reuses another part's bake when the UVs are the same),
   `texture_png`, `design`, `import` (template material, `base_param` for instances, `base_texture`, `final_folder`,
   `entries`: stock material -> meshes it switches on), `squads` (for the test) and `capture` (squad units to shoot).
3. `python maskview.py <Suit> "<fabric expr>"` until the mask covers only cloth, then `python infcamo.py bake <Suit>`
   and `python infcamo.py paint <Suit>`; check `Saved/InfantryVetCamo/previews/<Suit>.jpg` (stock | camo, RTS size).
4. `python infcamo.py import <Suit...>` (prototype folder `_Prototypes/InfVetCamo`, test DA),
   `python infcamo.py vct <Suit...>` (VeterancyCamoTest on the spec's squads with the test DA),
   `python infcamo.py capture <Suit...>` (stock and vet 3 portraits, sheet in `Saved/InfantryVetCamo/sheets`).
5. After the owner's OK: `python infcamo.py import <Suit...> --final`, then the live write (below), then
   `python infcamo.py vct <Suit...> --live` and the live VCT of the squads already wearing camo as a regression.

Expressions in a spec are numpy expressions over per-texel arrays: `r g b` (stock colour 0..1), `lum`, `sat`,
`u v` (UV, v down), `x y z` (metres, front +Y, feet at z 0).

## Live DA writes (shared asset)

`DA_VeterancyCamo` is shared with other camo sessions. Before `python infcamo.py live <Suit...> --handoff-done`:
ask CamosVeterancy and Vet_PitsBunkers and wait for "go". The command waits for 20 s without any Unreal process (a
running game holds the DA open and the save then fails), takes `Saved/AgentLocks/fieldkit_shared_assets.lockdir`,
merges, and fails loudly unless the save happened, the file on disk changed and every earlier entry/mesh key is still
there. Then send "DA done". Unreal runs also wait while another session's quiet SP baseline runs.

## Suits (2026-12-17)

| spec | squads | notes |
| --- | --- | --- |
| RusSoldier | Mosin family, PTRS, Bazooka, Guards, tank crews | live 2026-12-16; regression reference |
| HazmatBackroom, HazmatLightGreen | Hazmat Engineers/Bazooka, ToxicGuard, RedHammer(PTRS) | live 2026-12-16; regression reference |
| AssaultBelt, AssaultDrum | FlameROKS, Korovin, Dynakonov | Mosin atlas; red chevron/armband kept |
| ArmoredMosin | Armoured Mosin | body reuses the Mosin camo (same UVs, mesh key added); armour tiles: plates ash, secondary char, leg guards amber |
| CortexOfficer | Cortex Officer | coat, trousers, cap; red trims kept |
| Cyborg | Kvarc-77, Tucha-12T, Fedrov | coat only, machinery stock; the laser rifle shares the atlas and is marked too |
