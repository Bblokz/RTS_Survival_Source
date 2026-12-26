# Warsaw river (package River)

The dead Vistula of `Ger_Warschau`: cracked mud, two channels of dark sludge that nothing crosses, five crossings, three slipways, a quay
wall with four breaches, a stranded paddle steamer, nine hulks, the pier stumps of two bridges. Contract: `Campaign/WarsawBuild.md` section 5.

**Where**

| What | Path |
|---|---|
| Assets | `/Game/RTS_Survival/Blueprints/Environment/Warsaw/River/` (Meshes, Materials, Textures, Blueprints), prefix `WAR_` |
| Models | `CustomMapItems/Environment/WarsawRiver/`: `wr_cross.py`, `wr_quay.py`, `wr_ships.py`, `wr_bed.py`, `gen_textures.py`; `sh run_blender.sh wr_build.py --export` |
| Unreal side | `Source/Tools/WarsawMap/river/`: `river_line.py` (all positions), `wr_assets.py` (tables), `ue_import.py`, `wr_layout.py`, `place.py`, `req/` |
| Work files | `Saved/Warsaw/river/`: `placement.json`, `instances.json`, `nav.txt`, `game/`, `ships/` |

**Who owns what.** The landscape (bed -300, sludge floor -385, a causeway at about -308 under every crossing, the slipway ramps, the breach
slopes) and **all navigation boxes of the crossings** belong to the terrain scripts. This package brings meshes; only its ships, piers and spans carry their own
blockers (`NavBlock_NN`), because the navmesh otherwise grows inside a hollow body. The width class of the raft chain and of
the pontoon wreck is a `light` box of terrain: 6 m of deck alone would let a heavy tank through.

**When terrain changes the heights:** `sh prepare.sh` (decks, slipways, placement and test points follow the height file), then
`sh ue.sh ue_import.py import`, then `bash session.sh null open_place.py nav_build.py nav_check.py`. Only changed meshes: `bash import_stale.sh <log>`. Pictures: `sh pics_job.sh`
(one job, quits by itself), then `python req/glare.py` for the brightness of the sludge (limit 150).

**Crossings**

| Blueprint | Width | Who | Form |
|---|---|---|---|
| `BP_WAR_PragaFord` | 24 m | all | gravel bank with wheel ruts and sunk logs |
| `BP_WAR_RaftChain` | 6 m | infantry, light | five log rafts on drums, a cable from bank to bank |
| `BP_WAR_BargeBridge` | 10 m | all | four sunken barges, sleepers and steel plates on them |
| `BP_WAR_PontoonWreck` | 6 m | infantry, light | six steel pontoons, two holes closed with loose boards |
| `BP_WAR_CzerniakowFord` | 14 m | all | brick rubble, two cart wrecks beside the lane |

A deck is one smooth surface from the ground at one bank to the ground at the other, with a hidden end that dips 45 cm into the soil. Its
collision is a row of plain bodies of 2 m, apart from the planks: missing boards, ruts and mud (`dirt()` in `wr_cross.py`) are only looks. Kerbs and posts stand outside the clear width. Decks, slipways and quay use
the profile `GroundNoBuilding`: units stand on whatever blocks the Landscape channel.

**Ships.** `BP_WAR_Steamer`, `_Barge_Sand`, `_Barge_Broken`, `_Tug`, `_Lighter`, `_RibWreck` are children of `BP_BerlinRuin_Base` with a
`WallHoleDamage` component (no grid, hole materials on `M_BerlinBrewery_Glaze_WallHoles`, own debris). When the health is gone the hull sinks
a little and stays, and so do its nav blockers: the steamer must go on splitting the island. Health and hole sizes: `SHIPS` in `wr_assets.py`.

**Sludge.** `BP_WAR_Sludge` is one actor at the map origin: both channels as ONE surface at z -342, in ten tiles of 80 m (`Sheet_T00`..`T09`), without
collision or shadow. `wr_shore.py` makes it from the heights as one distance field, so nothing overlaps where the channels meet; at every crossing
the sludge dries out over about 17 m into cracked mud with puddles. `M_WAR_RIV_Sludge` is the only new master: opaque, four texture reads, two
layers that drift along the channel; vertex red turns sludge into cracked mud (shore, ends, dull skins). Its base colour is nearly black, so
**all brightness is shine**: roughness never goes below 0.40, or the sun side turns white. Parameters: `MI_WAR_RIV_SludgeFlow`; after a change of the
master's graph run `ue_import.py` with `WR_STAGES=sludge,sludgemaster`. The mud texture has the mean colour of the silt in terrain's ground material
(linear .094, .086, .077), the shore that x 0.45 like terrain's wet band: when one changes, change the other.

**Mud plates.** `MudPlates_A` (large, sparse), `_B` (mixed), `_C` (small, dense) have the silt's colour, ragged outlines and rims that sink into the bed. The
dust colour of `MI_WAR_RIV_Mud` must stay close to the silt: brighter dust turns plates and deck mud white.

**Boats.** `BP_WAR_BerlingBoats` at (-27500, 3300): four rotten assault boats of September 1944 and a helmet on an oar. No text, no loot.

**Traps**
- `place.py` spawns the quay wall and the small props as instances; the importer of terrain runs it. Do not place quay pieces by hand.
- The editor's Python has no numpy: everything that needs it runs offline and writes JSON.
- Another editor that has the map open holds these assets: the import then tries to save for 12 minutes and reports `NOT SAVED` if it fails.
- The bed props carry no collision and no nav effect on purpose.
