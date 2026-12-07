# Crew escape clip agents: shared brief

The lead session owns this file, `ce_clip_tools.py` and `ce_anim_common.py`, all C++ and every asset outside your own
`AN_CrewEscape_*` packages. Do not edit them. Ask the lead (SendMessage to "main") if the toolkit is missing something.

## What the game does with your clips

A tank dies; some of its crew bail out. C++ (`Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.cpp`, read it) plays
each man on a look-alike proxy, clip after clip, **with no blending**, and moves the proxy along each clip's root motion.
Design and contract: `Source/Docs/Units/Vehicles/VehicleCrewEscape.md` (read "Hatch contract" and "Animation clips").

Chains:
- Roof hatch (TurretTop, TurretRear, HullTop, OpenTop): `Emerge_<Kind>` -> `JumpOff` -> C++ ballistic arc playing
  `FallLoop` -> `Land_Roll` or `Land_Hard` -> `CrawlLoop` x1-5 -> revealed as the real soldier lying prone.
- Belly / Rear: `Emerge_Crawl` -> `CrawlLoop` x1-5 -> revealed.
- Side / Door: `Emerge_Side` / `Emerge_Door` -> `CrawlLoop` x1-5 -> revealed.

## Hard rules for every clip

- Skeleton `InfantryMaster_Skeleton`. Mesh forward is **+Y**, up +Z, 30 fps, root motion on the root bone (write_clip
  sets the flags).
- Folder `/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/CrewEscape/`, names exactly as assigned. Extra
  variants: `<name>_B`, `<name>_C` (C++ picks one at random once the lead lists them in the settings).
- **Boundary poses are exact frames** (ce_clip_tools.BOUNDARY): `P_Crouch` = RT_anim_Crouch_Idle @0,
  `P_Air` = RT_MM_Fall_Loop @0, `P_Prone` = RT_anim_Prone_Fwd_Loop_R @0. A clip that starts/ends in one must match it:
  seam error <= 1.5 cm in `seam_report` (use `blend_to_pose` on the head/tail, 4-10 frames).
- **Root placement** (C++ `UpdateClipPhase`):
  - Roof emerges: the clip origin is the hatch socket (the rim). The **last key's root is at the origin**
    (`rebase_root(keys, 'end')`): he ends crouched on the roof at the rim. Earlier keys are below/behind it (inside the
    vehicle: the hull hides him). Turret hatch depth: feet start about 110-150 cm below the rim. Motion: up, and
    forward (+Y) over the rim.
  - Side, Door, Crawl: the **first key's root is at the origin** (`rebase_root(keys, 'start')`); C++ scales a Side/Door
    clip's way down so it ends on the ground.
  - JumpOff, FallLoop: **in place** (`flatten_root`). C++ flies the arc.
  - Landings: root moves forward on the ground (Z of the last key = ground; C++ places it by its last key).
- Clips whose source keeps the root still but moves the pelvis (`RT_AS_FromStandToProne`, `RT_AS_Death`,
  `RT_anim_Ladder_Down`) leave the actor behind: do not use them unless you move that travel onto the root yourself.
  `RT_AS_CrawlForward` is an in-place cycle. The only travelling crawl is `RT_anim_Prone_Fwd_Loop_R` (~64 cm/cycle).
  `Wall_Jump_Out` / `GrabWall_From_Top` turn 180 degrees: check whether the turn is on the root before using them.
- Prone poses of the retargeted clips sit 2-7 cm low (retarget report): **do not fix that**, the lead adds a height
  offset in C++.
- No notifies, no curves. Keep clips short: emerges 1.5-3.5 s, jump 0.3-0.7 s, landings 0.8-2.0 s.

## Sources

48 retargeted clips in `.../Anims/CrewEscape/Source/RT_*` (list: `Saved/CrewEscape/Anims/RETARGET_REPORT.md`, which
also has root travel and floor numbers per clip). Native infantry clips on the same skeleton you may also sample:
Canim_JumpUp / JumpFall / JumpLand / VaultJump, Anim_RTS_RollToCover, Jump_From_Jog / Jump_From_Stand, Hit_React_1-4,
Prone_Idle, Prone_Death_*, Stand_To_Prone, Prone_To_Stand (find them under /Game/RTS_Survival/Blueprints/Squads/
SquadUnits/Anims). Splice, retime (`sample(rate=)`), cross-fade, scale root, blend to boundaries; bone-level edits via
`offset_bone` or your own key edits on the key dicts.

## Tools and how to run

- `Source/Tools/CrewEscape/Anims/ce_clip_tools.py` (frozen API; read its docstring). Example use:
  `Source/Tools/CrewEscape/Anims/author_loops.py`. Write your own `author_<family>.py` next to it.
- Headless runs, ONE AT A TIME per agent, always behind the memory gate:
  `bash D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/memgate.sh 25 2400` then
  `MSYS_NO_PATHCONV=1 "/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -run=pythonscript -script=<abs path> -unattended -nopause -nosplash -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -abslog=<abs log>`
  (Use the **DebugGame** binary: the Development DLL is being rebuilt by the lead. Never build anything.)
  Never `py <file>` inside a running editor's execute_python; never touch PID 34200 or other sessions' editors.
- Visual QA on the mesh: the retarget agent's renderer (`render_tiles.py` + `make_sheets.py`, see
  RETARGET_REPORT.md "how-to"; it needs `run_full_editor.sh`, takes `Saved/CrewEscape/render.lock`, run memgate first).
  Contact sheets hold root motion in place and hide what is under the floor: they show pose quality, not the chain.
- In-game film (the acceptance test), the Pz IV H wreck has TurretTop, TurretRear, HullTop, Belly and Rear sockets:
  `CE_BIN=UnrealEditor-Win64-DebugGame-Cmd.exe bash D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/run_crew_demo.sh <label> Tank_PzIV_H 2 Regular <Kind> -TurretTossDemoCloseFilm`
  (memgate first; one film at a time per agent; ~2 min). Frames: `Saved/CrewEscape/Demo/<label>/frame_*.png`
  (1280x720, 30 fps, the kill is near frame 20; escapes start 1.2-2.5 s later). Build crop sheets with PIL and LOOK at
  them. The log lines `RTS_CREW emerge/reveal` give timings. Other vehicles get sockets as the wreck agent applies
  them (grep `CrewHatch_<Kind>` in the wreck .uasset to find one).

## Acceptance (report all of it)

1. Every assigned clip saved; `seam_report` table for every boundary (<= 1.5 cm); `root_track` for each clip showing
   the placement rule holds.
2. A contact sheet per clip on SK_PostApoSoldier (and the Soviet mesh for one clip), checked by you: no limb pops, no
   foot sliding at contacts, hands on the rim while climbing, believable weight.
3. At least one in-game film per clip family, checked by you frame by frame around the seams: no pop at clip
   boundaries, no floating, does not clip deep through the hull, ends where the next clip starts.
4. A short report `Saved/CrewEscape/Anims/<family>_REPORT.md` with the tables, sheet/film paths and open issues.
