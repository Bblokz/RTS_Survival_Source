# Panzer IV running gear

## Reference and fit

The Kgs 61/400/120 had 99 single-pin links per side at 12 cm pitch and measured 40 cm over the pins. The running gear had a front sprocket, eight double road-wheel positions, four return rollers and a rear idler. The central horn ran between the two road-wheel discs. The model uses a low transverse grouser, chamfered shoe ends, interleaved hinge knuckles and one short central guide horn. It represents the plain-bar family of shoes shared by Panzer III and IV, with the recessed face and pin ends carried by the existing art. [Panzer IV technical data](https://panzerivuniverse.phelpscomputerservices.com/Specs-02.htm), [Panzer IV running gear](https://www.panzernet.net/domains/panzernet.net/panzernet/en/tanky/pz4.php), [40 cm shoe variants](https://www.onthewaymodels.com/reviews/Armory/RHael_Armory_AC7304c.htm)

The exported chassis retains its old 49.4 cm track width and ±120.9 cm track centerlines. The 1,254.8–1,254.9 cm rest loops give 12.68 cm pitch at 99 links, about 5.6% over historical pitch. The modelled shoe is 4.4 cm thick from running face to grouser and uses 78 triangles per link, 15,444 across both tracks.

`W_L/R1` is the front End, `W_L/R2–9` are the Road axles, `W_L/R10` is the rear End, and `W_L/R11–14` are the ReturnRollers. I held the measured 26.8, 39.1 and 15.9 cm radii for the road wheels, rear idler and rollers. The front path radius is 37.6 cm against a 39.9 cm export radius, leaving 2.3 cm of sprocket engagement and following the old outer wrap. The front sprocket and idler are faceted proxies in the export. Compression and droop are provisionally 12 and 8 cm. Sag is 8 cm at the tool's 170 cm reference span, with about 4.3 cm at the longest span on this mesh and all four rollers supporting the upper run.

The old belt is a continuous deck with wider-looking texture repeats and deeper upper dips. The new track follows its outline while individual bars and joints remain legible on the flat and the wraps. The new underside is 1.8 cm higher in chassis space. On both sides, the old corners outside the new track average 1.4 cm deviation, with 90% under 4.4 cm. I reviewed the three previews and a matched old/new offline render. The latter uses the observed Panzer IV sheet for the old belt and the same untextured legacy wheels in both views. [Old and new preview](../../../../../Saved/TrackFleet/codex/PanzerIV/old-and-new.png)

No rules were accepted. The checker still warns about the 2 cm central horn on the solid road-wheel and roller meshes, and reports 4.3 cm at the front End and 2.0 cm at the rear. The front value includes the 2.3 cm by which the track radius is inside the proxy rim. I kept the historically central horn and limited the projection. Hull, mudguard and skirt clearance during suspension travel remains for vehicle QA. The two alternating extreme-travel samples in Python kept both loops closed with all four upper supports.

## Blueprint and material audit

The link and both far UV strips use `T_PZIV_Tracks_Wheels`. `track_material` is empty so the playable Blueprints retain their material. `materials.json` confirms the sheet behind `MI_PanzerIVTracks`. All 26 chassis users in `users.json`, `users_by_scale.json` and `inventory.json` are at 1.0, with `M_Right` in slot 1 and `M_Left` in slot 2.

| Blueprint group | Users audited | Material evidence |
|---|---|---|
| `Ger_Vehicle_PanzerIV_*` | Commander, F1, F1_Assault, F1_Spotter, G, G_DoubleTurret, G_Minenraeumer, G_NavArea, H, H_Ostwind, H_StandardPlus, Rocket, Rocket_IncendiarySalvo, Rocket_RadixiteHail, H_LangeSchiene, G_Stromschlepper | All 16 have `MI_PanzerIVTracks` in both track component overrides. |
| `Ger_Harvester_PanzerIV` | Harvester | Both track overrides use `MI_PanzerIVTracks`. |
| `Ger_Vehicle_JagdPanzerIV70*` | base, Ambush, Siege, FlammRamme | All four have `MI_PanzerIVTracks` in both track overrides. |
| `Ger_Vehicle_Brummbar*` | base, DirectSiege, LateWar, Raeumschild, Trommellader | All five have empty component overrides in inventory. The base is confirmed at runtime with `MI_PanzerIVTracks` on both tracks in `old_g.txt` and `old_a.txt`. DirectSiege and LateWar inherit from the base, and Raeumschild and Trommellader from DirectSiege. Confirm the inherited runtime material on the four children. |

The underlying mesh defaults are mixed. `M_Right` defaults to `MI_Panzer1_Tracks` on its own incompatible layout, and `M_Left` to `MI_PanzerIVTracks`. `refs.json` also lists the capture prop `BP_CaptureBrummbar`, outside the 26 playable users. Check both of its slots during the later asset pass. If it uses the raw mesh default, assign `MI_PanzerIVTracks` to its right slot so the new UVs read correctly. The builder preserves the mesh's default slots, and the gear material override only applies through the running-gear animation instance.

Prioritize clearance for the documented skirts on Commander, H_StandardPlus, the Brummbar family and JagdPanzerIV70_Ambush. Include the H mudguards and the front attachments on G_Minenraeumer, Brummbar_Raeumschild and JagdPanzerIV70_FlammRamme when cycling the suspension. The chassis export contains wheel and belt geometry only. [Add-on armor inventory](../../../../Docs/Units/Vehicles/AddOnArmorPanels.md), [Assault tank armor audit](../../../../Docs/Units/Vehicles/AssaultTankArmorAudit.md)

## Guide and tool feedback

- On a write-restricted workspace, run Python with `-B` to keep its import cache out of shared folders. The guide's commands omit this.
- `old_g.txt` logs only one of these 26 vehicles. Document the distinction between runtime materials, component overrides, asset defaults and additional mesh references. `inventory.json` has the mesh slot defaults, `materials.json` identifies the sheets and `refs.json` catches the capture prop.
- The guide's 100-link limit and the checker's 110-link limit disagree. The checker samples horn clearance on the right, and its reported depth is radial. It does not check hull or skirt geometry.
- `side.png` draws generic rectangles, and `whole.png` shows only the right track with untextured wheels and no body. Neither validates installed pin or skirt clearance. `link.png` uses a synthetic bend. The sag parameter scales with span squared and the tool can clamp it against supports. Its value is not the drop to expect in every span.
