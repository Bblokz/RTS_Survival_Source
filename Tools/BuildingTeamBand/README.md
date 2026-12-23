# Team colour band on the Soviet base buildings

The Soviet base buildings, bunkers, HQ and plain walls show one thin team colour line with a dark line above and below
(design B "Band", 60 % thinner). Details: `Docs/Rendering/TeamColorShaders.md`, "Soviet base buildings".

To move or resize a band: edit `band_spec.py`, then run the steps below. All run headless without a graphics card.

| Step | Script | What it does |
|---|---|---|
| 1 | `make_manifest.py <work folder>` | `band_spec.py` + the survey files in the work folder -> `manifest.json` (every material and slot) and `test_list.txt`. Work folder used: `Saved/TeamColorDesigns/SovietBuildings/build`. |
| 2 | `ue_make_band_materials.py --manifest= --report=` | `MF_TeamColor_BuildingBand`, band copies of the masters, one instance per building part. Only makes new assets. |
| 3 | `ue_set_blueprints.py --manifest= --report=` | Sets the slots, the hole and rubble materials and `bShowPlayerTeamColor`. DebugGame editor. |
| 4 | `ue_set_graph_pins.py --report=` | The Soviet MG guard tower sets its cabin material again in its event graph; that pin gets the band copy too. Needs the BpGeneratorUltimate plugin enabled in the headless run. |
| 5 | `run_band_test.sh <test_list.txt> <log>` | Real game code: shown materials after construction, after a shell and after repair; the colour per owner. |

- Pass Windows paths (`D:/...`). `--only=a,b` limits steps 2 and 3. A Blueprint that a running game or editor holds open
  is reported as "not saved": run step 3 again later.
- Changed heights give new instance names; delete the old `MI_TB_*` files that nothing uses any more.
- Pictures (needs the graphics card): add `-BxpBandPictures=<folder>` as third argument of step 5 (Camo, red, blue, red with shell holes).
  `-BxpBandPictureYaw=<degrees>` turns the camera. A fourth field in the list, `<Component:Slot=original path,...>`, also
  shoots the building in its materials without a band, between two Camo pictures.
- The HQ keeps its own camouflage (`HQ_KEEP_CAMO`) and has its own copy of the Forge's deploy animation (`HQ_DEPLOY`). In a picture
  run, list another building before the HQ: alone it stays under the fog of war and the pictures are black.
