# Il-2 Sturmovik pilot portrait: "Polet" (flight)

`ERTSPortraitTypes::SovietSturmovikPilot` (speaker name "Sturmovik Pilot") is the speaker portrait of an Il-2 pilot. It
shows when a Soviet Sturmovik takes off from the Berlin boulevard airstrip and the pilot radios in.

## What it shows

The pilot sits in the front cockpit of the game's own Il-2 (`SM_Sturmovic_Frame` with the `T_Rus_IL2_Atlas_*`
textures: green and brown camouflage, red stars). The hood is closed, and he is seen straight through the armoured
windscreen with sky across the top. He wears a brown leather flying helmet with earphone cups, aviator goggles pushed
up and a throat microphone. The body is the Mosin squad's `SK_RussianSoldier` with the steel helmet removed.

While a line plays, the engine revs with his voice:
- The airframe, the canopy and the sky shake with the engine: a fine tremor plus a slow buffet, harder at high revs.
- Three propeller-blade shadows turn about a hub off the frame and sweep across the cockpit and his face. This is
  lighting only: they dim the sunlight.
- The sky streams away toward the vanishing point behind him, as seen from a fast aircraft.

**His head never moves.** The mask holds the whole pilot still, so only the light on his face changes, as with the
IS-2 driver.

The owner picked this on 2026-12-01: setup B ("through the windscreen") from six rough setups, and motion "Polet"
(engine vibration, propeller-shadow flicker and sky streaming, all together) from six motions. Concept sheet:
`CommanderPortraits/Renders/Sturmovik/Sturmovik_Concepts_Sheet.png`.

The rhythm is driven by time, not synced to the voice audio, and uses the same talking envelope as the other speaker
portraits.

## Code

- `RTSPortraitTypes.h`: `SovietSturmovikPilot`, added by the Berlin mission session.
- `W_Portrait.cpp`: `SpeakerNames[SovietSturmovikPilot] = "Sturmovik Pilot"`. The `W_BP_Portrait` map also has this
  entry.

## Assets

All in `/Game/RTS_Survival/Textures/GameUI/SturmovikPilotPortrait/`:

| Asset | What it is |
| --- | --- |
| `T_Portrait_SturmovikPilot` | Aircraft and pilot, 1024 x 1350, with transparent sky and glass. RGBA, premultiplied in linear light. UI group, no mips, never stream. |
| `T_Portrait_SturmovikPilot_SunOff` | The same with the sun off. The portrait minus this is the sunlight. |
| `T_Portrait_SturmovikPilot_Sky` | Sky and Berlin far below, at twice the field of view. The material samples the middle half and streams it. |
| `T_Portrait_SturmovikPilot_Mask` | R = hold: 1 on the pilot, grown by about 6 px and feathered, so the tremor never moves him. G = the pilot silhouette. sRGB off, BC1 masks. |
| `M_UI_SturmovikPilotPolet` | UI material, Custom node `SturmovikPolet`. Time ignores pause (period 600 s). Opacity is `VertexColor.a` only (widget fade-in). |
| `SB_Portrait_SturmovikPilot` | Slate brush that draws the material. `W_BP_Portrait.PortraitBrushes[SovietSturmovikPilot]` points here. |

## Material parameters

| Parameter | Default | Effect |
| --- | --- | --- |
| `Tremor` | 1.0 | Scale of the airframe and sky shake (0 = still). |
| `Prop` | 1.0 | Scale of the propeller shadow (0 = none). |
| `Flow` | 1.0 | Speed of the sky streaming (0 = still sky). |
| `Voice` | 1.0 | Weight of the speech-driven revs (0 = cruise revs). |
| `Anchors` | fitted | xy = vanishing point in frame UV, from `Sturmovik_anchors.json`. zw = propeller hub in height units `p = (u * Aspect, v)`, default (-0.35, -0.25): off the frame, upper left. |
| `Aspect` | 0.7585 | Texture width / height. |
| `TimeOffset` | 0 | Only for captures. |

## Rebuilding

1. **Render.** In Blender 5, set `CP_FORCE_CPU=1` while the editors hold the VRAM, then run
   `CommanderPortraits/Tools/sturmovik_pilot_portrait.py -- --concept=B --passes`. This takes about 3 minutes on the
   CPU. It writes `Sturmovik_B.png` and these files in `Renders/Sturmovik/Passes`: `Sturmovik_FG`, `_FG_SunOff`,
   `_Sky` and `_PilotMask`, plus `Sturmovik_anchors.json`. `--concept=A..F --preview` renders the concept round.
   - The Il-2 comes from `CommanderPortraits/Assets/IL2`, exported from Unreal with UECP `export_asset`.
   - The game paints the canopy panes opaque. The script finds the pane faces by their near-white atlas colour and
     gives them real glass, whose shadow rays pass straight through.
   - The light-blue slab right behind his head becomes dark armour.
   - `--hx` / `--hz` move the cockpit point on his head bone. `--lens` / `--tz` reframe B.
2. **Pack.** Run `Source/Tools/SturmovikPilotPortrait/pack_sturmovik_pilot.py`. It premultiplies the layers and builds
   the mask.
3. **Check without Unreal (optional).** `Source/Tools/SturmovikPilotPortrait/sim_sturmovik_polet.py` is a numpy port of
   the HLSL. It runs the checks below and writes `sim_talk.gif` and `sim_talk_1to1.gif` (176 x 232).
4. **Build.** Run `Source/Tools/SturmovikPilotPortrait/build_sturmovik_pilot.py` through UECP `execute_python`, with
   `exec(open(...).read(), ns); ns["run"](step)`. The steps:
   - `assets`: textures, material and brush;
   - `texture` or `material`: only that part;
   - `point`: sets `W_BP_Portrait`;
   - `all`: everything.

   `capture()` writes PNG frames to `Saved/SturmovikPortrait`.
5. **HLSL.** The shader source is `Source/Tools/SturmovikPilotPortrait/sturmovik_polet.hlsl`.

## Verified (2026-12-01)

Built in the shared editor through UECP: the material validates. The captures were drawn on a canvas render target:
- With Tremor, Prop and Flow at 0, the capture matches the Blender beauty render: mean difference 0.14 / 255,
  brightness 45.3 vs 45.3.
- 24 frames 0.1 s apart with Prop 0 (only geometry and sky move): pilot pixels change by 0.0 (max 0.0), and the rest
  by 1.54 / 255 per frame on average.
- Talking with everything on: 5.3 / 255 per 0.1 s.
- At 176 x 232 (numpy port), each motion on its own:

  | Motion | Change |
  | --- | --- |
  | Propeller shadow | 4.1 / 255 per 0.1 s |
  | Tremor | 1.2 / 255 per 0.1 s |
  | Sky streaming, in the sky strip | 4.2 / 255 per 0.7 s |

- Frames: `Saved/SturmovikPortrait/ue_talk.gif`, `ue_talk_1to1.gif` and `ue_talk_1to1_strip.png`.

The propeller spin rate is constant. The first version scaled the rate with the revs, which multiplies the 0-600 s
clock and would strobe after a few seconds. The revs now only shift the phase (bounded) and deepen the bands. Frames
1/60 s apart at time offset 0 and at 400 s both move smoothly: 1.3 and 0.6 / 255 per frame, largest step 3.8 and 1.7.

Two gotchas for later checks:
- The sky flow repeats every half period (1.2 s), because its two crossfaded phases swap. Compare frames that are not
  1.2 s apart.
- The cloud size was raised (`--cloud-scale`, default 3.2) so the thin sky strip shows the flow at in-game size.

`W_BP_Portrait` was pointed and saved: `PortraitBrushes[SovietSturmovikPilot]` = `SB_Portrait_SturmovikPilot`, speaker
"Sturmovik Pilot".

**Not yet seen in a running HUD.** No PIE or throwaway-editor widget test was run: three editors held about 11 of the
12 GB of VRAM.
