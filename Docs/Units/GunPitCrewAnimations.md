# Gun pit crew animations

On 2026-12-23 the crew animations of all gun pits were rebuilt: hands on the wheels, rounds and handles, no arms through each other or the gun. The B-4 pit was rebuilt a day earlier ([B4ConcretePit.md](B4Howitzer/B4ConcretePit.md)).

**What is where**
- Blender kit: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/InfantryAnimations/TeamWeaponCrew/D_Refined`. `clips/` has one script per clip, `Accepted/` the approved FBX files, `PitSources/<pit>/plan.json` what each pit needs in Unreal.
- `Unreal/make_pits.py` merges the plans and writes [gun_pits_crew_plan.json](../../Tools/TeamWeaponCrew/gun_pits_crew_plan.json): crew spots, clips, drill fractions, rounds, crates and loading elevation per pit.
- [ue_gun_pits_crew.py](../../Tools/TeamWeaponCrew/ue_gun_pits_crew.py) dumps the pits or applies the plan.

**Change a clip**
1. Bake it, look at it, and accept it: `bash accept.sh <clip>`.
2. Close every editor and game (they hold the assets).
3. `bash Unreal/import_pits.sh`: dump, merge, backup, import, apply, and the Flak 88 runner's round. Backups go to `Unreal/backup_pits_HHMM`.
4. `bash Unreal/pit_tests.sh <label>`: the gun pit tests with pictures in `Saved/GunPitTests/<label>`.

**Rules**
- A clip and its drill fractions belong together. After a retimed clip, apply the plan too, or the round leaves the hand at the wrong moment.
- The two men of a pit are baked together. Import both, never one.
- Extra rounds in a crate (`CrateStill*`) must not carry the tag `PitRound`: the crew component would hand them out.
- An existing montage keeps the clip it plays. A new clip for it needs a new montage name (`Montage_GerMortarPit_Loader_Drill`).
- Mortar bombs, the Flakvierling's magazine and the FlaK stand's clip are not pit rounds. A `Team Weapon Crew Prop` notify on the animation shows them on `ik_hand_gun`.
- After a new `Anim_GerFlak88Pit_Runner_Loop`, the offset of `RunnerRound` must be solved again ([ue_runner_round.py](../../Tools/Flak88Pit/ue_runner_round.py); a step of `import_pits.sh`).

**Not rebuilt:** the Flakvierling on the German HQ truck (its crew do not turn with the gun, so the new seated gunner would lose the wheels) and the crews on vehicles.
