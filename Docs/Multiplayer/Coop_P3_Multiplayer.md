# Berlin encounter data and map gate

P3 and P5 source handoff. No solo sources, assets, shared registration or transport files changed.
The saved copy and generated assets require a separate editor pass. The merge instructions, run lines and authoring checklist are in Saved/Multiplayer/codex/m3/integrate_P3.md.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Use base subtype names, integer point prices and rational adjustments. | Forge and Shield variants keep their class paths but share the underlying CV. | Point helper fallback and deriving eligibility from price |
| Resolve the original composition first. | Weighted choices, survivor losses, rail growth and the one boss change the actual gap. | Per-row multipliers, average budgets and faster repeats |
| Bake fixed groups and retain a recipe and golden jobs for rolled groups. | Retries, pause and overflow must preserve the chosen units and shares. | Repeating randomness on spawn callbacks |
| Use bounded dynamic programming over distinct type counts. | Both HQs get the closest legal split under all three score criteria. | A greedy snake draft |
| Bind one saved level by stable keys and explicit weak references. | Actor labels, independently duplicated levels and runtime role overrides can hide content mistakes. | Reconstructing the copy on the guest |
| Require a versioned human review of graph-only literals and exceptions. | Blueprint wiring can change the meaning of an otherwise valid default. | Concluding that every placement is live or relying on a filename scan |
| Compare logical generated fields and publish the manifest last. | A partial save or a hand edit must block the next check. | Comparing generated package timestamps or overwriting edits |

## Runtime

Game/Coop/Data/Values contains the section 1 price table, including comparison-only player entries.
Value returns INDEX_NONE for an unknown key. The commandlet checks the known native costs against EnemyTrainingHelpers.
Use Aircraft_PE8 for cargo and Aircraft_PE8_Bombing or the two named armed variants for bombing.
UnarmedTransport, ZIL_Radio and DeployedHQ are semantic zero keys. Cortex Officer is treated as a leader.
Count a squad or crewed weapon once. Class overrides and ranks are preserved on the pick.

Game/Coop/Data/Resolve supplies a single ordered resolver. Slots with From at or below difficulty contribute in array order.
A native complete difficulty list replaces the other lists. Ironman uses the native getter or Berlin forces' Brutal fallback.
Each patrol has its own source. A pad flight is one composition across loads. Local groups have share zero.
The train combines tanks then squads with repetitions intact, rolls the inclusive count and adds growth per one-based wave.
The reviewed boss subtype is paired with the actual last-wave class and appears once. Each rail member has a distinct car within its departure.
P2 gathers the original muster and releases living picks only. Jobs with a nonempty Error are never launchable.

Stream version 1 hashes the UTF-8 string `version/seed/difficulty/occurrence/wave/source` with 32-bit FNV-1a.
The seed is the signed decimal representation of the frozen 32-bit seed. Each active slot consumes one count draw followed by one option draw per unit, including singleton ranges.
The unsigned recurrence uses 1664525 and 1013904223. Select by the upper 32 bits of state times range size.
The golden seed is 1945 and occurrence zero. EarlierWaves holds preceding golden waves and Golden holds the final one.

The target is (7V + 4) / 5 in int64. Add fitting distinct vehicles in descending CV with authored ties, repeat above the 12 CV threshold, then cycle distinct squads. Pure vehicle and aircraft jobs keep passing and close with the cheapest covering type. If the squad tail would overflow, try the smallest covering vehicle first.
Only eligible combat picks can repeat. Defender additions consume reviewed adjacent post keys. Ordinary escorts cover a unique-only group.
The implementation bounds a job at 64 members and a recipe at 64 waves. A DP layer retains up to 300,000 states.
Each state tracks CV, count and coverage of squads and vehicles on both sides. Retain the smallest mix penalty and an ordinal bitset for backtracking.
The final score minimizes CV difference, headcount difference, then total absolute type imbalance. The earlier ordinal wins ties.
Share 1 is the heavier side. P2 maps it by committed launch parity, beginning at HQ 1.
The plan applies lower physical limits, 20 ground and 10 per HQ, 12 per patrol, four pad positions or five strike aircraft.
P2 enforces the 30,000 simulation ms continuation delay, pressure budget, slots and prior train exit.

Game/Coop/Data/Manifest supplies UCoopEncounterData and FCoopEncounterProvider.
Install verifies package paths, field seals, price table, manifest outputs, versions, duplicate keys and recipe shape.
The host owns cached copies scoped to one match. Preserve the instance through S7. The guest only validates and preloads.
No match hooks are installed by this patch.

## Authoring and acceptance

Game/Coop/Editor/Data implements -run=CoopBerlinData -Map=Coop_Berlin with either -Check or -Generate.
Inventory loads the solo map and streamed levels without starting play, enumerates Berlin assets and placement actors and indexes graph nodes.
It records source package hashes and reports candidate nodes by title. The inventory revision covers even unrecognized graph changes.
The commandlet refuses partitioned source worlds. Check always requires the reviewed ledger.
Tools/Multiplayer/coop/P3/review.py prints a worksheet from a single commandlet log. Review every source, override, dependency, custom placement and graph literal.
The worksheet intentionally leaves reasons and unknown classifications open. It cannot infer arbitrary Blueprint execution.
The authoritative schema is FCoopReview in Editor/Data/CoopBerlinDataCommandlet.h and FCoopRecipe in Data/Resolve/CoopEncounter.h.
Native reads the supported Berlin data assets. Placed reads wave and drop cumulative lists or strongpoint posts.
Literal holds reviewed graph or custom lists. Exclude needs a reason. The ledger lives in the tracked Overrides folder beside Generated.

Only Generate saves packages. All bundles are validated before the first save. Fixed jobs and every configured golden wave are resolved, plus 100 sample seeds per random recipe.
This is sampling, not an exhaustive proof of all possible authored random pools. The host still fails closed on an infeasible roll.
The manifest records input hashes, normalized review digest, dependencies, exclusions and sorted logical output hashes.
The hashed bundles retain prices, ordered originals, added units, CV, overshoot, shares, departure capacities and schedule settings.
Source package hash changes require renewed review even when the changed asset was excluded.

Game/Coop/Map supplies the binding actor, map definition, fixture validator, asynchronous retained S1 gate and key lookup.
The gate reads raw EnemyPlayer because S3 can redirect the getter to slot 3. Check component tags, authored owner, unique actor links, bounds, operational pads, routes, stage/cue catalogues and generated content on both peers.
Game/Coop/Editor/Map adds -run=CoopBerlinMap for the saved copy and its package dependency closure.
The commandlet can load dependencies synchronously. Match startup uses retained async handles.
Use the editor checklist for physical traversal, scenery, graph semantics, baked data and visual checks.

Automation under RTS.Coop.Data and RTS.Coop.Map covers native goldens, seeded properties, exhaustive small splits, cache and negative cases.
Game/Net/Smoke/Coop/P3 exposes a host action and applied-sample drive for CoopData, CoopMap, CoopBerlin and CoopBerlinLoss.
Tools/Multiplayer/coop/P3 compares observations and checks refusal evidence alongside the shared M3 reader.
The Python tests run with `python -B -m unittest discover -s Tools/Multiplayer/coop/P3 -v`.

## Outstanding evidence

The scratch assignment forbids reading or writing binary assets, starting Unreal and building.
The actual input ledger, generated packages, bindings, layout preview, cooked dependencies, repeated no-change generation, C++ tests and LAN results remain unverified.
The integrator owns module dependencies, S1 registration, S7 retention, compatibility revision and the smoke registry including the P2 action and live roster adapters.
P1, P2 and P4 supply stage, enemy and player behavior. The editor owner must validate the copied graph, serialized values and physical routes, distribute identical packages and run the balance and solo regression matrix.
