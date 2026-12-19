# Round 13 integration notes

## Interoperability and apartment smoke

Both peers require protocol 20. The lobby setup vector had retained protocol 18, so the canonical byte comparison failed before this change. Control numbers and the world envelope stay unchanged.

A soldier object record with facet 13 carries the little-endian map ID (uint32) and one-based authored socket index (uint16). Both fields zero mean departure. It uses roster generation, versioning and the same assured delivery as the weapon facet. The receiver checks the apartment and socket, moves the visual and updates local occupancy. Resume reads back the socket against the resolved apartment and its list of occupants. Occupancy does not transfer control of an allied squad. The local selectable exposes only the seat permitted to order it.

Movement subtype 4 uses the revision field for the map ID. Enter uses planned squad movement, evacuation uses movement from squads currently in that apartment. Only reset-queue is valid and coordinates, yaw and anchors are forbidden. The host resolves the squad binding, checks for hostile occupants and chooses free cover points or projects the door onto navigation. The normal cover planner still handles street clicks.

OrdersLive and its loss case reserve a deterministic map table entry and build a native apartment with twelve windows on both peers. The host spawns a guest squad. The guest uses its actual replicated selection proxy for evacuation. The comparator requires both receipts, distinct occupied sockets, identical soldier/version/building/socket on each side and departure for every entrant. The delivery limits are 1 s clean and 2 s with loss. The harness does not exercise rendering through authored geometry. The test switch RTSNetEventsOff disables object-state transport.

## Diagnosis from round 13

* CoopStart and CoopAlarm already emitted the match journal. The error scanner raised before returning their log rows. All twelve non-return co-op journals passed when evaluated separately. The scanner now records unexpected errors separately and still fails the run. The co-op pump maintains the existing drive-site camera through the sample period. CoopResume retains its live camera driver.
* Saved/SinglePlayerBaseline/hostvis_ratio/berlin_chain/run1/game.log records subtype zero twice around 08.00.09:391 and :393 and invalid play rates for Ger_ArmoredCar_251_MortarTW_C_0 at :395. The tracked parent queries module data before the child Blueprint sets the subtype. Match registration seeds the mortar component before that lookup and the fixture verifies the resulting enum. Subtype zero has no allowance.
* UTrackedAnimationInstance::InitTrackedAnimationInstance reports when any of the four supplied play rates is zero. This also happens on the solo mortar. The exact CoopStart signature is bounded to one per side. The asset needs nonzero forward and backward rates. No asset changed.
* There is no equivalent evidence for an absent LightTank or Scavengers bank in solo. The guest needs local Blueprint data. The baseline attempts the controller setup functions only for missing banks. Missing data remains an error. Verify these functions on the cooked controller and check for audible responses in a rendered game. The patrol now spawns away from the arrivals so a scripted handoff does not itself trigger close combat.
* Only exact fight-host signatures in m3_voice_rates.json have rate limits. The fixed rates per simulated fight minute use the greater of six and twice the old 100-second allowance converted to a minute and rounded up. The limit is the ceiling of rate times observed seconds divided by 60, capped at stand-down at 100 seconds. LightJagers Stressed permits ten over the full interval and three at 30 seconds. Other known diagnostics retain separate bounds. Unknown signatures, sides and scenarios have zero allowance.

## Review checks

* PlayerOne tests cover guest-only rosters, human objective aggregation, resources, capture, UI and audio. The standalone role mask visits the first player once. Co-op policy still owns mission routing and enemy scheduling.
* Team colour listens for new meshes only while a match is registered. Serial and world checks precede the deferred paint. No render-state callback is installed. Live cost windows report actor paint and mesh processing in microseconds on each peer. The p95 budget is 15 microseconds per frame. The timer excludes the object creation filter and driver rendering. This is a target pending new runs.
* OrderGuard injects 1024 single-part requests into an isolated receiver and then checks a real denied request. The inbox retains queryable results when immediate replies hit the cap. A training hold survives refusal.
* Reconnect uses a generation-checked failure callback independent of the resume pump. The replacement controller must have input enabled after release and submit through the ordinary local order path. Host execution and the receipt are checked separately. Aim readback compares bytes including yaw.
* Guest voice requests wait for baseline readiness. Missing turret tracking inputs get one additional verification interval before the normal error path. Runtime actor arrival reports an explicit reason when no drive or runtime actor exists.
