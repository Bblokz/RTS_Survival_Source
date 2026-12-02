# Sniper rifles: aim laser + one-hit infantry kill

Infantry weapons named `Kar_Sniper` (Gebirgsjägerin, `Ger_Weapon_Kar98Sniper`) and `Mosin_Snip` (Soviet Mosin sniper
soldiers `Rus_Inf_MosinSniper` / `_Allied`, `Rus_Weapon_MosinSniper`) fire as `UWeaponStateSniper`.

- **Wiring:** `AInfantryWeaponMaster::SetupTraceWeapon` creates `UWeaponStateSniper` instead of `UWeaponStateTrace`
  when `UWeaponStateSniper::GetIsSniperWeaponName` is true. The weapon Blueprints are unchanged. To give another
  infantry rifle this behaviour, add its name to that switch.
- **No spread:** the shot flies from the fire socket straight through the owner's aim point. Accuracy in the weapon
  data is ignored.
- **Infantry:** if the shot's first blocking hit is an `ASquadUnit` (or one of its child actors), that soldier dies,
  even through armour. The kill goes through `TakeDamage`, so squad health, ragdoll, kill credit and retargeting run
  as usual. Anything else (vehicles, buildings, shields) takes the rifle's regular small arms damage.
- **Aim laser:** `USniperAimLaserComponent` is added to the weapon actor at runtime. Every frame while the owner
  keeps asking the rifle to fire, it runs the same trace as the shot (same channel, same ignores), so the beam shows
  exactly what the shot will hit. The dot only shows on a hit, and grows when it rests on infantry. The laser dims
  while reloading, flashes on each shot, and hides when the soldier or weapon is hidden (fog, holstered).
- **Looks:** Project Settings > RTS Weapon VFX > Sniper Aim Laser. The assets live in
  `/Game/RTS_Survival/ImpactSfxVfx/SniperAimLaser` (always cooked) and are built by
  `Source/Tools/SniperAimLaser/build_sniper_aim_laser_assets.py`.
- **Test:** `-SniperWeaponTest` (map tests build) on `RTS_ToCopySmall`. Logs `RTS_SNIPER` lines and ends with
  `RTS_SNIPER RESULT`.
