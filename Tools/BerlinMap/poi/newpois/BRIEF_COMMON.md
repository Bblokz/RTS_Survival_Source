# New Berlin POIs (2026-12-01): shared rules for the four builders

The owner picked four POIs from the v01 concept sheets:
- boulevard **C** "Behelfspiste"
- church **A** "Hallenkirche"
- gasometer **B** "Halbes Gerüst"
- harbour **B** "Hafenbecken mit Mole"

**Scope (owner): set pieces + garrisons only.** That means models, materials, placement, landscape cut and paint,
dress clearing, Soviet garrisons with existing systems, and nav. **No mission logic:**
- no Mission BP stages
- no spotter shelling
- no OP vision bonus
- no raid or salvage scripting

Static scavenge objects that already work on their own (children of `BP_ScavengeableObject`, as the rail yard targets)
are fine. Any hook left out goes in your doc's "Follow-ups" list.

## Where to work (IMPORTANT)

- **Main checkout only:** `D:/UE5Projects/RTS_Survival` (branch `main`). Never touch `D:/UE5Projects/RTS_Shorts`. Use
  absolute paths everywhere; your shell may start in RTS_Shorts.
- **Concepts:**
  - sheets: `D:/UE5Projects/RTS_Survival/Docs/Concepts/Berlin<Name>/v01/`; read the detail page of the picked letter
  - docs: `D:/UE5Projects/RTS_Survival/Source/Docs/Environment/Berlin<Name>.md`
  - concept scripts with exact coordinates: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Berlin<Name>/Concepts/`
- **Map docs and traps:** `D:/UE5Projects/RTS_Survival/Source/Docs/Campaign/BerlinMap.md`, and the memory files in
  `C:/Users/basbl/.claude/projects/D--UE5Projects-RTS-Survival/memory/` (start at `berlin-hub.md`, then
  `editor-tooling-hub.md`).
- **Live-map dump of your footprint** (actors, instanced-mesh instances, decals as of 2026-12-01 11:00):
  `D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/dump/<boulevard|church|gasometer|harbour>.json`. Use it, not the
  14-Nov generator data, for what to clear.
- **Your folders.** Each POI has its own name `<poi>` (boulevard / church / gasometer / harbour) and its own label prefix
  `<PFX>`:

| POI | `<PFX>` |
|---|---|
| boulevard | `BLV_` |
| church | `CHU_` |
| gasometer | `GSO_` |
| harbour | `HBR_` |

- Scripts: `D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/<poi>/`
- UE assets: `/Game/RTS_Survival/Blueprints/Environment/Berlin/<Name>/`
- Blender sources: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Berlin<Name>/Model/`
- Actor labels: `<PFX>` (never `POI_`, `BER_`, `DET_`: generators wipe those)
- Outliner folder: `Berlin/POI_<Name>`

## Hard rules

1. **Never save `Ger_Berlin.umap`.** Never save any other map, and never write a package outside your asset folder.
   The main thread is the only map writer: it runs your `place()` on the real map, does one nav rebuild and saves.
2. **No git:** no commit, add, stash or checkout. **No C++ changes**, and no builds of the game module. Other sessions
   have 200+ uncommitted changes on main.
3. **No GPU anywhere.**
   - Editors run `-nullrhi`.
   - Blender renders run Cycles on the CPU through
     `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinBoulevard/Concepts/cycles_cpu_wrap.py`.
     Never EEVEE or Workbench.
   - The owner's editor holds the GPU; a GPU reset crashes it.
   - The owner keeps Ger_Berlin closed in their editor. Never connect to the owner's editor (no uecp calls).
4. **At most 2 builder editors at once (RAM).** A Berlin editor uses about 8 GB.
   - Before launching one, take a slot: `mkdir D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/slots/slot1` or `.../slot2`.
     mkdir is atomic; if both exist, wait and retry every 60 s.
   - Write your name into `<slot>/owner.txt`.
   - Release the slot (`rm -rf` your slot dir) as soon as your editor has quit. Don't keep an idle editor open.
5. **Editor tooling** (proven 2026-12-01: landscape region export/import with layers works under `-nullrhi`):
   - Launch: `NPOI_NAME=<poi> NPOI_CMD=D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/<poi>/cmd sh D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/newpois/npoi_editor.sh [map]`.
     The default map is Ger_Berlin; pass a small map such as `/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap` for
     imports only.
   - Send python: `NPOI_CMD=<same dir> python D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/newpois/npoi_cmd.py <file.py> --timeout 900`.
   - Quit: `... npoi_cmd.py -c "unreal.SystemLibrary.quit_editor()"`.
   - Traps under `-nullrhi` (memory `berlin-crater-crystal`):
     - `spawn_actor_from_class` can crash: duplicate an existing actor, or use `EditorLevelLibrary.spawn_actor_from_object/class` carefully and test it.
     - Use `mesh.set_material(i, m)`, not a write to `static_materials`.
     - Save asset packages with `EditorAssetLibrary.save_asset`.
   - FBX import: the legacy path, Interchange off (`Interchange.FeatureFlags.Import.FBX 0`). The pattern is
     `poi/start_crater.py import_kit` / `poi/fields/fc_build.py`. Keep UCX collision.
   - Landscape: `unreal.RTSShortsLandscapeLibrary.export_landscape_region / import_landscape_region`. Examples are
     `airfield/airfield_build.py flatten` and `poi/fields/fc_build.py`.
   - Dress clearing with a removal record is in `airfield/airfield_build.py`. Record every removed actor and instance in
     `Saved/BerlinPOI/<poi>/removed.json`, so it can be undone.
6. **Dry runs only on your own loaded copy.** Load Ger_Berlin in your editor, run `place()`, check it (nav queries with
   the RTS nav filters as in `airfield/airfield_nav_check.py`; berlin_nav_check), then quit **without saving**. The
   editor never saves on its own.
7. **Deliverable:**
   - `poi/<poi>/<poi>_place.py`. Its `place()` must be idempotent: delete its own `<PFX>` actors first, then rebuild.
     It holds all map edits: clearing, landscape region cut and paint (heights and layers written to files under
     `Saved/BerlinPOI/<poi>/land/`, with the originals kept), spawning, garrisons and nav modifiers. It must not save
     anything.
   - `poi/<poi>/<poi>_check.py` with a `check()` that prints PASS/FAIL lines for the infantry-only links, the blocked
     classes and the reachability your concept promises, using the 4 RTS nav filters.
   - Assets imported and saved in your asset folder.
   - Your doc `Source/Docs/Environment/Berlin<Name>.md`, updated with a "Built" section: assets, labels, deviations
     from the sheet, measured sizes, Follow-ups.
   - A memory file `berlin-<poi>-poi.md` in the memory folder, linked from `berlin-hub.md` (one line). Keep it short:
     traps and state.
8. **Riskiest first.** Prove any infantry-only link (NavLink, or a narrow walkway with tank blockers) with nav queries
   on your dry-run copy **before** modelling the rest.
9. **Garrisons** use existing systems only. Read memory `enemy-wave-spawner.md`. The rail yard used an
   `RY_Strongpoint`-type placement actor (`rail_yard_d1.py`). Owner is player 2 for Soviets. Keep garrisons out of the
   detection zones unless the concept says otherwise, and keep wall gates' 25 m `OpenRadius` rule in mind.
10. **The map is DynamicModifiersOnly.** Nav from walls and modifiers appears in PIE only for some classes; see the rail
    yard memory. Spline railways follow the owner's spacing rule (memory `spline-mesh-point-spacing.md`).
11. **Report** (final message, under 300 words): what was built, labels and folders, the `place()` and `check()` entry
    points, dry-run results (PASS/FAIL), what is not verified, and the Follow-ups.
