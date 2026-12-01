# Resume addendum (2026-12-01 11:45): read after BRIEF_COMMON.md

The first set of builders stopped mid-work at 11:37 when their parent session ended. You are a **resumed** builder.
Your predecessor's files are your starting point: read them, don't redo finished work, and don't throw away its
measurements. Your POI's `D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/<poi>/RESUME.md` says what exists and what is
left.

State at 11:45:
- **Nothing is imported into Content yet**: there is no `/Game/RTS_Survival/Blueprints/Environment/Berlin/<Name>/`
  folder for any of the four POIs. The FBX kits in Blender `.../Berlin<Name>/Model/` were exported; check that they are
  current before you import.
- No builder editor is running, and both slots are free.
- `Ger_Berlin.umap` is unchanged since 11:02:46 (the coordinator's save test). The restore point is
  `Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_prePOI.umap`.

Extra rules:
1. **Spawning under -nullrhi:** `spawn_actor_from_class` (EditorLevelLibrary or EditorActorSubsystem) asks the viewport
   for a placement point and crashes the editor (EXCEPTION_INT_DIVIDE_BY_ZERO in
   `FActorPositioning::GetCurrentViewportPlacementTransform`). Use `spawn_actor_from_object(asset, loc, rot)` with a
   StaticMesh or Blueprint asset. For native classes (strongpoints, nav modifiers), duplicate an existing actor with
   `EditorActorSubsystem.duplicate_actor`. Gasometer and boulevard `*_place.py` show the working pattern.
2. **Clearing is the owner's explicit ask.** The site must really be clear. Ruins on this map are partly separate
   actors (`RUIN_*`, `FOOT_*`, `DET_*`, `BER_*`, furniture) and partly **instances inside instanced/hierarchical
   instanced static mesh components** (rubble, ruin chunks, litter, foliage). Remove every actor **and every ISM/HISM
   instance** whose bounds overlap your cleared footprint (plus a small margin where your geometry needs it). Record
   them all in `removed.json`. Remove nothing outside the footprint. After `place()`, `check()` must print a PASS
   line that no ISM/HISM instance and no ruin actor remains inside the footprint (except your own `<PFX>` actors).
3. **Re-run safety:** every dry run starts from a freshly loaded, unmodified map, so `removed.json` per run is fine.
   Keep the landscape originals: write `land/orig_*` (or your equivalent) only if it does not exist yet, and never
   overwrite it with an edited state.
4. **The coordinator runs all four `place()` calls one after another in one editor**, then does one nav rebuild and
   runs all four `check()` calls. Your `place()` must not fail when another POI has already cleared or added actors.
   Skip missing actors quietly, and touch only your own footprint and labels.
5. **Blockers and nav:** nav from blockers must be proven on your dry-run copy **after** the real meshes are imported.
   A FAIL caused by a missing mesh or proxy is still a FAIL. Fix it with real collision, `BP_NavBlocker_*` volumes or
   nav modifiers, as the rail yard and the airfield did.
6. No pictures are needed (owner: "no pics"). Don't render in Unreal. Blender CPU previews for your own checks are fine.
7. When you are done, quit your editor and release your slot before you write the report.
