# Soviet Bofors pit, crewed (design A "Zvezda", 2026-12-23)

`Rus_BXP_Bofors` keeps its type (`BTX_RusBoforsPosition`), cost, health, weapon (`Bofors_40MM`) and its 10 m octagon. Everything you see is new.

- **Pit** `RusBoforsPit/Meshes/SM_RusBoforsPit`: cast octagon wall, cast red stars on the front and both sides, shell shelves in the four diagonal blocks, crew steps at the rear, skirt to -60 cm.
- **Turntable** `SM_RusBoforsPit_Turntable`: steel deck with the clip crate, the loader's ready rack and two trays of rounds. It hangs on the gun's `PitOrigin` socket, so deck, crates and crew turn with the gun. The gun stands 70 cm up and fires over the wall.
- **Damage**: 66 % and 33 % health swap in `_At66` and `_At33`; repairing to 100 % puts the whole pit back (the old Blueprint put an MG bunker there). Death spawns `BP_RusBoforsPit_Destroyed` with the broken pit and the gun wreck (was also the MG bunker's).
- **Paint**: `M_RusBoforsPit_Paint` draws red, or white where U < -32.

## Crew

`Turrets/RTS_BP_EmbTurret_RusBoforsPit` is a copy of `RTS_BP_EmbTurret_Bofors`; the original still serves the weapon platform and the Soviet HQ truck. `UGunPitCrewComponent` runs the men:

| Component | Man | Clip |
|---|---|---|
| `Crew1` | Loader, presses clips into the gun | idle `AN_TW_Bofors_Loader_Idle`, reload `Montage_RusBoforsPit_Loader_Reload` (the squad's loader clip on `DefaultSlot`) |
| `Crew2` | Ammo runner, carries clips from crate to ready rack | loop `Anim_RusBoforsPit_Runner_Loop` (10.9 s) |
| `Crew3` | Spotter with binoculars | `AN_TW_Spotter_CrouchedFlak_RU` |

- The Bofors reloads in 3 s, under the component's default minimum of 6 s for a loading drill, so `MinReloadTimeForLoadingSequence` is 1.5 here.
- `SK_RusBoforsPit_Gun` is the squad gun's mesh plus the `PitOrigin` socket. The gun's root bone is turned and scaled x100; the socket cancels both.
- The gun's recoil is still its own fire montage in the turret graph; `OnGunFired` follows it for the crew's flinch.

## Rebuild

In `Source/Tools/RusBoforsPit`: `bp_production.py` (Blender, meshes), `bp_preview.py` (quick picture), `ue.sh ue_build.py <log>` (import and Blueprints, `BP_STEPS` picks steps), `ue.sh ue_check.py <log>` (read-only check).
The runner clip is `D_Refined/clips/aa_pit_bofors.py`; its crate and rack places must match `KIT` in `bp_production.py`.
Test: `-BoforsPitValidate` on TestCover, or `D_Refined/Unreal/pit_tests.sh <label> BoforsPitValidate`.
