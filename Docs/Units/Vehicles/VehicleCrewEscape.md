# Vehicle crew escape

When a vehicle dies, some of its crew may climb out of the burning wreck as a small squad. They play an escape
animation at a hatch, get away from the wreck, lie on the ground in shock for 4 seconds, and then the owner controls
them. The crew bodies thrown out by the explosion (`URTSRagdollSubsystem`) stay as they are.

Status: in progress (2026-12-06).

## Hatch contract (frozen)

Hatches are **sockets on the wreck's static meshes**. C++ scans every static mesh component of a spawned wreck for
sockets whose name starts with `CrewHatch_`. Casemates, trucks and cars have no `Turret` component, so the scan does
not depend on component names.

### Name

`CrewHatch_<Kind>_<n>`, with `n` counting from 0 per kind on that mesh. Examples: `CrewHatch_TurretTop_0`,
`CrewHatch_HullTop_1`, `CrewHatch_Belly_0`.

### Transform

- **Location:** depends on the kind.
  - Roof kinds (`TurretTop`, `HullTop`, `OpenTop`): the centre of the hatch opening, on the outer surface of the
    armour (the rim the soldier climbs over). For `OpenTop`: on the top edge of the side wall.
  - `Door`, `Side` and `TurretRear`: on the **sill**, the bottom edge of the opening where the soldier's feet stand
    (cab floor, door bottom edge, or the deck he steps out onto). Horizontally at the middle of the opening, on the
    outer surface at sill height.
  - `Belly` and `Rear` crawl exits: on the ground plane of the wreck (mesh-local Z where the tracks touch the
    ground), under the hatch.
- **X axis (forward):** the direction the soldier leaves in, horizontal (no pitch, no roll). It points outward, away
  from the vehicle centre: to the left or right flank for roof hatches, forward for the front belly hatch, backward
  for rear exits, out of the door for doors.
- **Z axis:** up. Scale 1.

### Kinds

| Kind | Where | Animation family |
| --- | --- | --- |
| `TurretTop` | Hatch in the turret roof or cupola (commander, loader). | Climb up out of the hatch, crouch on the roof, jump off the vehicle, land, crawl away. |
| `TurretRear` | Hatch or door in the turret rear or turret side (Tiger escape hatch, Pz III/IV side doors, KV turret rear). | Climb out of the turret's rear/side, drop to the deck, jump off, land, crawl away. |
| `HullTop` | Driver or radio-operator hatch in the hull roof, beside the gun, in front of the turret. Also casemate roof hatches. | Climb up out of the hatch, crouch on the glacis, jump or slide off, land, crawl away. |
| `Belly` | Escape hatch in the hull floor, near the front. | Crawl out from under the front of the vehicle and keep crawling away. |
| `Rear` | Low exit at the back of the hull (rear hull hatch, engine-bay escape). | Crawl out at the rear and away. |
| `Side` | Hatch in the hull side (T-35, SMK, some armoured cars). | Climb out sideways, lower down, land, crawl away. |
| `Door` | Upright door at low height: truck and car cab doors, Sd.Kfz. 251 rear doors, armoured car side doors. | Stumble out of the door, fall to the ground, crawl away. |
| `OpenTop` | Edge of an open fighting compartment (Sd.Kfz. 250/251, Wespe, Marder, SU-76, BTR-152, Kettenkrad seat). Place on the top of the side wall. | Vault over the wall, drop, land, crawl away. |

Rules of thumb per vehicle:

- Every tank with a turret gets at least one `TurretTop`. Two-man turrets usually two (commander cupola + loader).
- Most tanks get one or two `HullTop` (driver, radio operator).
- Tracked tanks with a floor escape hatch get one `Belly` (Pz III/IV, Tiger, Panther, T-34, KV, IS: almost all).
  Belly hatches matter most on heavy tanks: the wreck's big fire blocks the roof, so heavy crews mostly crawl out.
- Most tracked tanks also get one `Rear` (crawl out behind the hull). Heavy tanks should have it.
- If unsure whether a real hatch exists, still give every tracked wreck at least one `Belly` or `Rear`.
- Do not add a socket where the soldier would leave straight into another part of the wreck (a skirt, a gun barrel
  lying on the ground).

## How many escape

The survivor count is rolled once per death. Probabilities (settings table, Project Settings > Game > Crew Escape):

- 60% none, 20% one, and the remaining 20% split equally over 2..Max.
- Very small vehicles (max 1): 60% none, 40% one (None stays at 60% as for every size; there is no 2+ to share the rest).

| Size class | Max survivors | Vehicles |
| --- | --- | --- |
| Very small | 1 | MS-1, BA armoured cars, Kettenkrad, Kübelwagen, Sd.Kfz. 250/251, 221/231/232, Puma, Sd.Kfz. 7/9, trucks, all nomadic trucks |
| Light | 2 | Light tanks (Pz I, Pz II, Pz 38(t), BT, T-26, T-70, SU-76, Wespe, ...) |
| Medium | 2 | Medium tanks and their tank destroyers |
| Heavy | 3 | Heavy tanks |
| Special heavy (two loaders) | 4 | Maus, E-100, E-75, Jagdtiger, Sturmtiger, KV-2, KV-3, KV-5, T-35, T-28, SMK, SU-152, ISU-152, ISU-130 |

Trains get no survivors. The exact switch is `GetCrewEscapeSizeClass` in C++. A tank BP can override the class with
`Death|Crew Escape > Override Crew Escape Size Class` (`bM_OverrideCrewEscapeSizeClass`): both MS-1 BPs carry subtype
`Tank_BT7` (they borrow its stats), so they set Very small there instead of rolling as a light tank.

### Death types

- **Regular death:** survivors are spread over the wreck's hatches at random. On heavy and special heavy wrecks the
  roof hull hatches are rarely used (the fire blocks them); `Belly` and `Rear` are preferred.
- **Ammo cook-off:** a small chance of one survivor from the turret (`TurretTop`/`TurretRear`; when the turret is
  thrown, from the open turret ring), and a small chance per roll of one survivor from the hull (`HullTop`, `Belly`,
  `Rear`, `Side`, `Door`, `OpenTop`). Hull rolls: 1, medium and heavy 2, special heavy 3. A wreck without turret
  hatches (cars, half-tracks, trucks) sends the turret survivor out of any hatch it has.
- **Fuel explosion (engine fire death):** no survivors from `Rear`, `Side` or `Door` exits.

## The escapees

- Crew squads `Squad_Ger_TankCrew` (MP 40s and pistols) and `Squad_Rus_TankCrew` (PPSh and pistols): plain
  infantry, no special abilities. The nation of the vehicle picks the squad; the vehicle's owner owns it.
- The squad spawns with exactly the number of survivors. While a soldier escapes, a look-alike proxy plays the
  animation and the real soldier waits hidden. When the proxy finishes, the real soldier appears, lying prone.
- Each soldier is **shocked** as he is down (`UBehSquadShocked`, a suppression child: no moving, no firing, orders
  wait; refreshed by every later soldier). The men lie for 4 s after the last one is out
  (`UBehSquadShocked::GetLyingSeconds`), then get up in 1.7 s (`GetGetUpSeconds`); the shock ends as they stand,
  and only then can the squad be ordered. Enemy AI crews are then handed to the enemy direct control component.
- Lying and getting up are montages on the real soldier's `FullBody` slot (`AN_CrewEscape_ShockLying`, looped;
  `AN_CrewEscape_ShockStandUp`, fitted to the get-up time), not the anim BP's prone cover: prone cover has no clips of
  its own yet and falls back to crouching. Just before the stand-up ends, C++ cancels the prone cover pose so the
  shock's end finds the soldier in his regular idle.
- Deaths the player cannot see skip the proxies: the soldiers appear at their rest points at once. "Seen" is the
  ragdoll rule (`URTSRagdollSettings::bSkipUnseenVehicles`): not hidden (enemies under fog of war are hidden) and in
  the player camera's view.
- A hatch lying more than 50 cm under the ground is skipped (`hatch_underground`), both when hatches are drawn and
  again when the man starts out; then he appears unseen instead. The MS-1, BT-7, BT-7-4, T-26 and T-70 wreck turrets
  used to simulate physics from spawn and fall through the landscape; that is off now
  (`Source/Tools/CrewEscape/Wrecks/fix_simulating_wreck_parts.py` scans every `Env_Dest` BP for it).
- Nomadic trucks spawn their wreck in `BP_OnUnitDies` (SpawnActorFromClass), not through `DestroyAndSpawnActors`.
  `ATankMaster::OnUnitDies_CallBpWithWreckCapture` records what that event spawns and hands it to the escape; the
  first actor with hatch sockets takes it (`RTS_CREW bp_spawned ... taken=1`).
- **Deaths without a wreck.** The HQ and Experimental trucks only destroy themselves on death. (The MetalVault
  truck's death used to spawn another `Ger_MetalVault_Truck`; since 2026-12-07 it spawns
  `BP_Destroyed_Opel_Metaltruck` like its siblings.) When the death event spawned nothing with hatches and asked for no wreck through
  `DestroyAndSpawnActors` (`bWreckSpawnPending`, `bp_spawned ... pending=0`), the escape waits 1 s for a late wreck,
  then throws the survivors clear without one: each man lies on his own side of where the vehicle died, outside its
  chassis outline, facing away (`RTS_CREW roll ... wreck=none`). Shock, stand-up and AI hand-over are the same.

## Animation clips

All clips are on `InfantryMaster_Skeleton`, with root motion on the root bone (`bEnableRootMotion`, root lock to
ref pose), in `/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/CrewEscape/`. Clips are chained by C++ with no
blending, so neighbouring clips must share their boundary pose exactly (pose-matched):

- `P_Crouch`: crouched on the vehicle roof, ready to jump (end of the emerge clips, start of `JumpOff`).
- `P_Air`: in the air, legs tucked (end of `JumpOff`, the fall loop, start of the landings).
- `P_Prone`: lying prone at the start of the crawl cycle (end of the landings and of the crawl emerges, start and
  end of the crawl loop).

| Clip | From → to | Root motion |
| --- | --- | --- |
| `AN_CrewEscape_Emerge_TurretTop` | inside the hatch (pelvis below the rim) → `P_Crouch` beside the hatch | up and forward |
| `AN_CrewEscape_Emerge_TurretRear` | inside the turret, leaning out of the rear/side opening → `P_Crouch` on the deck | forward, down |
| `AN_CrewEscape_Emerge_HullTop` | inside the driver hatch → `P_Crouch` on the glacis | up and forward |
| `AN_CrewEscape_Emerge_Side` | crouched on the side-hatch sill → jumps clear of the fender, hard landing → `P_Prone` | forward, down |
| `AN_CrewEscape_Emerge_Side_B` | on the sill → lands on his feet, sinks to knees and hands, lies flat → `P_Prone` | forward, down |
| `AN_CrewEscape_Emerge_Door` | in the doorway → stumbles out, lands on his knees, falls → `P_Prone` | forward, down |
| `AN_CrewEscape_Emerge_Door_B` | in the doorway → dives out head first, belly flop → `P_Prone` | forward, down |
| `AN_CrewEscape_Emerge_Door_C` | in the doorway → hops down, staggers beating at flames on himself, collapses → `P_Prone` | forward, down |
| `AN_CrewEscape_Emerge_OpenTop` | standing inside the compartment → on top of the wall → `P_Crouch` | up and forward |
| `AN_CrewEscape_Emerge_Crawl` | `P_Prone` → `P_Prone`, one crawl cycle with an extra push (out from under the hull) | forward |
| `AN_CrewEscape_JumpOff` | `P_Crouch` → `P_Air` (push-off) | in place: C++ flies the arc |
| `AN_CrewEscape_FallLoop` | `P_Air` → `P_Air` loop | in place |
| `AN_CrewEscape_Land_Roll` | `P_Air` → hits the ground, rolls → `P_Prone` | forward |
| `AN_CrewEscape_Land_Hard` | `P_Air` → lands on hands and knees, drops flat → `P_Prone` | forward |
| `AN_CrewEscape_CrawlLoop` | `P_Prone` → `P_Prone`, one crawl cycle | forward |
| `AN_CrewEscape_ShockLying` | `P_Prone` → lying still (RT_anim_Prone_Idle), looped on the real soldier | none (root motion off) |
| `AN_CrewEscape_ShockStandUp` | `P_Prone` → standing (RT_anim_Prone_To_Stand), on the real soldier | none (root motion off) |

Each settings list may hold several variants of one step; C++ picks one at random per soldier. The drop of each
emerge clip is scaled per clip (`DownScale`) so its end lands on the traced ground.

C++ plays the emerge clip at the socket, flies the soldier in an arc from the roof to a landing point outside the
wreck while `JumpOff` and `FallLoop` play, plays a landing, then crawl cycles until the soldier is clear of the wreck,
and leaves him lying. Men sharing a hatch leave one after another and fan out: the 2nd and 3rd 25-40 degrees to
either side of the first, the 4th and 5th twice that. A fanned man lands with `Land_Hard` unless the drop forces a
roll, so the roll's 2 m of travel cannot carry him through the man before him; he also crawls at least 3 cycles.
The real soldier's lying montage starts with no blend-in and his pose is refreshed at once, so he does not flash
his standing idle when he replaces the proxy. During the arc the fall loop runs forward for half the flight and back for the other half, so
it is in `P_Air` again at touchdown, where the landing clips start.

Polish rules (2026-12-07):

- **Roof hatches rise in.** `Emerge_TurretTop` starts 0.2 s into the clip and `Emerge_HullTop` 0.07 s in, so the
  man is already climbing when he appears (his feet start about 115 cm under a hull hatch rim, not standing on the
  deck). For the first 0.3 s he is also lowered by a fading offset (up to 45 cm turret, 35 cm hull) so his head
  comes out of the hatch instead of popping in at shoulder height. The turret offset is capped by a trace down onto
  the wreck mesh under the hatch (`GetWreckSurfaceZBelow`, 10 cm clearance; `RTS_CREW rise_in ... deck_room_cm=`),
  so his feet never show through the hull deck: with room between the deck and his feet, he sinks no deeper than
  that room. When his feet already start under that surface (`deck_room_cm` negative; solid one-piece wreck turrets
  such as the Tiger and the Pz IV G), sinking deeper keeps them hidden in the hull, so he rises from 80 cm down. The
  first 0.07 s of a turret top climb stay hidden either way. The turret ring exit (turret blown off, `T_0`) plays
  the same clip and gets the same rise-in.
- **No appearing out of nothing.** Every emerge starts inside the vehicle and eases onto the clip's path, while
  the hull hides him (`EmergeStartOffset`): open tops rise 50 cm from behind the walls, side hatches and doors step
  out from 45 cm inside the doorway, and rear and belly crawls come out from 70 cm under the hull (0.35 s; crawls
  0.6 s). A turret rear hatch man starts 40 cm inside the turret and 30 cm lower, and eases out over 0.4 s
  (hidden for the first 0.1 s only). A side hatch man also starts 45 cm lower, so his head does not show over the
  hull roof before he steps out. Every clip is posed the moment it starts (`ACrewEscapeProxy::RefreshPose`):
  without that, a new proxy's first frame showed the default standing pose, a one-frame man by the hatch. Roof climbs (TurretTop, ring, HullTop) play clip time 0.25-0.65 s, where the head passes the rim, at 0.55x
  speed: at full speed the head rose 7 cm per frame and read as a pop on tall cupolas (Tiger).
- **Short, low jumps.** The arc peaks 30 cm above his take-off point (`JumpApexCm`), not above the top of the hull
  mesh, which on one-piece wrecks is the turret roof. Turret-top, hull-top and open-top men head for the nearest hull
  edge (the hatch's facing or 90 degrees to either side, when that is at least 80 cm shorter), so nobody leaps the
  length of a Tiger.
- **One man in a hatch at a time.** A man waits until the man before him out of the same hatch has finished his
  emerge and push-off, even if his own start delay has passed, so two men never climb through each other. Off a
  roof he also waits until that man has landed, so he never rises under a man still in the air above him. Out of a
  rear, belly, side or door hatch, he also waits until the man ahead has crawled two cycles clear.
- **The hull footprint comes from the hull mesh.** The wreck's footprint (used for `outside_hull_cm`, the crawl
  distance, the crawl-out set-back and landing spots) is the bounds of the wreck's static mesh whose name contains
  "Hull". If no mesh name has "Hull", the largest mesh is used (`RTS_CREW footprint run= wreck= mesh= size=`).
  Before this, the IS-6 wreck's turret mesh (1120 cm long with its barrel) was bigger than its hull, so men in
  front of the hull counted as still inside and crawled their full distance.
- **Crawl-outs start with the head under the hull.** After the first pose of a rear or belly crawl-out, his head
  is measured against the hull footprint, and he is set back further along the hatch's outward line by 25 cm plus
  however far his head sticks out past the hull edge, up to 120 cm in total (`RTS_CREW crawl_out_deeper
  head_outside_cm= extra_cm=`). The footprint distance is 0 for any point inside, so every crawl-out gets at least
  the 25 cm.
  Without this, a man whose head started past the edge popped into view on open ground.
- **Turned exits still start inside.** The set-back into the doorway, under the hull or into the turret rear uses the
  hatch's own outward line (`FCrewEscapee::ExitYaw`), not his fanned or steered heading. Before this, a man turned
  75 degrees round a body started beside the hull instead of under it.
- **Second men take their own line.** Out of a door, side hatch or from under the hull, a fanned man (the 2nd or
  later out of one hatch) is turned by his fan angle from the start of his emerge, so the two do not crawl through
  each other. Off a roof, he turns into his fan angle during the push-off (blended over 0.35 s, no snap).
- **Landing clips are retimed.** `Land_Roll` (1.63 s) and `Land_Hard` (1.60 s) play their slow middle sections
  about twice as fast, so the roll goes straight into the crawl without a sit-still pause.
  `Source/Tools/CrewEscape/Anims/retime_landing.py` did this once, and the originals are in
  `Saved/CrewEscape/Anims/backup_retime/`. Do not run it again on the retimed clips.
- **Crawlers avoid bodies.** A body is not a point: a lying man reaches about 90 cm either way from his pelvis.
  Each thrown body and corpse is read as a footprint (`FRTSBodyFootprint`, `Units/Ragdoll/RTSBodyFootprint.h`), a
  capsule seen from above. A corpse's capsule runs along the long side of its pose mesh's bounds, as wide as the short
  side (`URTSCorpseSubsystem::GetCorpseFootprintsNear`). A ragdoll's capsule runs from its head to the middle of its
  feet, widened by spread legs (`URTSRagdollSubsystem::GetThrownBodyFootprintsNear`). At each crawl cycle a man checks
  the stretch from 30 to 260 cm ahead of him. If the edge of a body lies within 60 cm of that line, he turns 25, 50
  or 75 degrees, 75 degrees at most in total (`RTS_CREW steer ... turn= clearance_cm=`; the clearance is to the body
  edge, negative when the line crosses a body). Bodies wholly behind him are skipped. The turn is blended over
  0.35 s per 45 degrees (at least 0.35 s), so a 75 degree steer takes about 0.6 s; the push-off fan keeps 0.35 s. Crewmates already down count too, as a 170 cm capsule along their facing: a jump's landing keeps
  off men who have landed, are crawling or lie shocked, and a crawl keeps off men lying shocked (not off men still
  crawling, who keep their own fanned lanes). A man who is blocked on every line while still
  within 60 cm of the hull crawls on along the best one (a boxed-in door such as the Sd.Kfz. 231's Door_0 gets 36 cm
  at the 75 degree cap; the reviewer saw a near brush, no contact). If no turn gives 60 cm and he is already at least 60 cm outside the hull, he stops crawling and lies there
  (`RTS_CREW body_stop`); a fanned man only after his 3 minimum cycles. A man still turned off his exit line may crawl
  2 cycles more than the usual cap, so the turn does not leave him by the hull. Rear and belly crawlers may crawl 4
  cycles more than the cap, so a man who comes out from under a long hull gets clear of it before he lies down. His
  closest pass to a body edge during the crawl loop is logged on the reveal line (`body_min_cm=`; negative means he
  crossed one, 9999 means no bodies were near). Ground-level emerges (door, side, crawl from under the hull) take the
  same look as they start: a body at the door turns his whole exit line (no blend, he only then appears); the emerge
  itself is not measured. A jump whose landing or landing roll would come within 60 cm of a body edge slides its
  landing point along the hull edge, 100 or 200 cm to either side, to the spot with the most room. Spots less than
  40 cm outside the hull are skipped (`RTS_CREW land_moved side_cm= clearance_cm=`).

Testing: the turret toss demo films with a scene capture, not the player camera. `URTSOptimizer` judges the player
camera and stops far soldiers' mesh ticks, so the demo switches the optimizer off for soldiers near the wreck
(`KeepNearbySquadUnitsAnimated`); without that, revealed soldiers freeze in the films. `-TurretTossDemoOwner=<player>`
spawns the demo tank for another player (2 = the AI). The demo also turns off the unseen-vehicle skip for every
death kind. Other switches: `-TurretTossDemoCamHeight=<cm>` raises the close-film camera (default 450; about 2200 looks down
at the RTS camera's steep pitch), `-TurretTossDemoNomadic=<ENomadicSubtype>` films a nomadic truck,
`-TurretTossDemoClass=<unit class path>` a vehicle without a training option (e.g. the MS-1),
`-TurretTossAuditNomadic` audits every nomadic truck. `rts.CrewEscape.PoseLog 1` (the runner sets it) logs revealed
soldiers' anim state as `RTS_CREW pose` lines; it also logs `RTS_CREW emerge_tick` (head height above the hatch
while a man climbs out) and `RTS_CREW hatch_gap` (roof hatch socket height above the wreck surface under it, traced
against complex collision; more than about 15 cm either way means the socket floats or is sunk). `rts.CrewEscape.DebugCorpseOnPath 1` lays corpses
across each first man's path before he can reach them: 110 and 300 cm out of a ground hatch as he starts to emerge,
and for a jump one on his landing and one 170 cm past his landing roll while he is in the air. A test corpse that
would lie under the hull is pushed out to 60 cm clear of it (the corpse ground trace would put it on the deck). Use it to film the
body steer (`CE_EXEC="rts.CrewEscape.DebugCorpseOnPath 1"` for the runner).
Soviet demo tanks belong to the AI by default; their revealed crew is then hidden by fog of war a moment later (no
player vision in the demo), so film them with `-TurretTossDemoOwner=1`. `Source/Tools/CrewEscape/run_film_sweep.sh`
films one wreck per hatch kind and writes a contact sheet per man to `Saved/CrewEscape/Sweep/`. Audit runs spawn Soviet tanks for the AI next to German ones, so
Soviet crews get shot (`abort reason=squad_gone`); that is the test, not a bug.
Run `Source/Tools/CrewEscape/run_crew_demo.sh` (usage in its header); for headless saves of wreck sockets see
`Source/Tools/CrewEscape/Wrecks/run_apply.sh` and `file_holders.ps1` (finds the process holding a package).
