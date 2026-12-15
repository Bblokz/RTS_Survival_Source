# Sperber Night Sight field kit and the searchlight truck beam

The owner asked for this on 2026-12-15: the fake lamp beam of the Zeiss night optics
(`FieldKit_ZeissOptics.md`) goes on the Panthers as a field kit, and on the searchlight truck as a permanent part of
the truck.

## Sperber Night Sight (field kit)

- Technology: `ETechnology::Tech_FieldKit_SperberNightSight`. It is mission-only and never saved, like every field kit.
- Effect: `UTE_SperberNightSightKit` (`TechTree/Technologies/FieldKits/SperberNightSight`) and its TEBP
  `/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits/TEBP_Ger_FieldKitSperberNightSight`.
- Applies to: `Tank_PantherD`, `Tank_PantherG` and `Tank_PantherII`. Panzer V III / IV and the JagdPanther are left
  out because the owner asked only for the Panthers and the Panther II.
- What it does: it mounts the infrared lamp `SM_SperberLamp` on the commander's cupola. The lamp is one mesh with
  three slots: housing, emissive lens and red fake beam.
- Gameplay (the owner's numbers, 2026-12-15): `UBehSperberNightSight`, a permanent buff the kit adds through
  `BehaviourClassToApply`, gives +10% vision radius and +20% accuracy on every weapon of the Panther. It is built on
  `UExperienceLevelBehaviour`, so it scales the fog-of-war radius the same way the veterancy buffs do and stacks with
  them. Accuracy can pass 100; `FRTSWeaponHelpers` treats 100 and above as perfect (the scatter used to mirror).
- How the lamp is attached:
  - The lamp is a `UStaticMeshComponent` named `SperberLamp`, owned by the turret child actor and attached to that
    turret's mesh component.
  - The turret's yaw rotates that component, so the lamp turns with the turret. The fog of war hides the turret
    actor, so the lamp hides with it. When the tank dies or the turret is tossed, the lamp goes with the turret.
  - Placements are keyed by the turret mesh asset: `SK_PantherD_Turret`, `SM_PantherG_Turret` and
    `SK_PantherII_Turret_SD`.
  - The location is in mesh space. The scale is the lamp's world scale (1), so the scaled-up Panther II turret does
    not stretch the lamp.
  - A Panther whose turret mesh has no placement logs an error that lists its turret meshes.
- Research: on the Medium Tank Factory's Schuerzen Rack, slot 11 (Recovery Crews has slot 10), for all three German
  factions. The cost is 900 radixite and 250 vehicle parts, a placeholder copied from the other kits. Building, slot
  and cost are proposals until the owner sets them.
- Icon: `T_TechIcon_FieldKitSperberNightSight` (Source/Tools/FieldKits/icons). `render_sperber_icon.py` renders a cut-out
  Panther G with the lamp (offscreen editor), and `compose_sperber_icon.py` puts it in the field-kit hex. The icon beam is
  painted in 2D, because the real additive beam is too faint at 180 px. Cut the unit out by the mask pass's alpha: the
  mask colour channels also carry the beam. Then run setup step `icon buttons`.

## Searchlight truck beam

- `Ger_EmbTurret_Sdkfz7Flak_SearchlightTruck` has a `SearchlightBeam` static mesh component. It uses
  `SM_SearchlightBeam` and `MI_SearchlightBeam` (warm white).
- The beam is a child of the existing `Searchlight` spotlight, with no offset, so it starts at the lamp lens and
  points where the light points. It needs no research.
- The embedded turret yaws through its anim BP, not by moving the mesh component. The turret graph already
  re-attaches the spotlight at BeginPlay to the turret mesh's `Beam` socket, because a Blueprint cannot set the SCS
  socket of a component under the inherited Turret. So the beam turns with the lamp.
- Do not put the beam, or the spotlight, on `B_Turret` with a component-space offset. The bone is rotated 90° about X
  in its rest pose, so the offset ends up 85 cm too low and 133 cm to the side.

## Beam material

- `MI_SperberBeam` and `MI_SearchlightBeam` are instances of `M_ZeissIRBeam`. That material is additive and unlit; it
  fades along the beam and at the cone's edge, and fades where the beam meets geometry.
- Tune them with `LampColor` and `BeamIntensity`. The defaults are 0.1 for the Sperber and 0.12 for the searchlight.
- The beam meshes are open cones: an outer soft cone and a brighter core.
  - Their UVs run V = 0 at the lens in Blender. The FBX import flips this to V = 1 in Unreal.

## Pipeline (Source/Tools/LampBeams)

1. `ue_export_lamp_hosts.py`: exports the turret meshes to `Saved/ClaudeExports/LampBeams/source`. Run it in an
   editor started with `-RenderOffscreen`; skeletal mesh export asserts under `-nullrhi`.
2. `build_lamp_beams.py`: run it in Blender. It measures each cupola top, builds the lamp and the truck beam, and
   writes `final/placements.json` and preview PNGs.
3. `setup_lamp_beams.py`: run it in a headless editor with `-nullrhi`. It sets up the materials, meshes, TEBP,
   button row, research, tech map and truck turret.
   - Blender writes metres and `apply_unit_scale` turns them into FBX centimetres, so `global_scale` must stay 1.
     The setup fails a mesh that comes in longer than 30 m.
5. `render_lamp_beams.py`: renders the vehicles offscreen with the lamp mounted the way the kit mounts it.
6. `run_field_kit_sperber_test.sh`: runs `-FieldKitSperberValidate` (`UFieldKitSperberTestSubsystem`). It checks:
   - the truck beam is under the spotlight, at the lens, and the spotlight rides the turret mesh's `Beam` socket;
   - the lamp is on each player Panther, including one trained after the research, sits on the turret, is not
     stretched and turns with the turret;
   - an enemy Panther gets no lamp;
   - the lamp goes away when its Panther dies.
