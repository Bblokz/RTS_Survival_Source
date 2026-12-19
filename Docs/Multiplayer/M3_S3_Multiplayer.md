# M3 S3 | Two humans and one Soviet enemy

## Combined integration

The shared entry points now use protocol 15 and world format 6. The LAN destination verifies its reservation, derives slots from the frozen choices and acknowledges the slot table before Ready. Direct fixtures use test choices. Only the direct M2 fight regression keeps its original mutable teams behind the S1 barrier. The original stage handoff below records the pre-merge status. See [editor and cook steps](M3_EditorSteps_Multiplayer.md). See [review decisions and current verification scope](M3_Review1_Fixes_Multiplayer.md).

## Handoff status

The stage supplies match-side code, S1 handlers, automation cases and a two-process drive and comparator. Integration instructions, run lines and editor steps are in Saved/Multiplayer/codex/m3/integrate_S3.md under the project root. Shared entry points and protocol numbers belong to the integration writer. No build, editor, live run or solo performance result is claimed here.

## What was built

Game/Players/RTSSlotSession reads URTSLobbyService::Frozen, Revision and Hosting after S2 admission. It requires a legal FRTSCoopMatchSetup. A direct, run-tagged harness without a lobby service supplies defaults. Slots uses Red, Blue and Green, SlotsCamo and SlotsOff use Red, Blue and Camo. The harness resolves P1 to Breakthrough and P2 to Strike Division. Live matches allow equal factions. S2 owns validation of commander, cards and variants.

FRTSMatchSlots stores three active rows. The subsystem publishes the role masks after the ordinary team reset, seeds P2 into the host visibility grid before the grid's known-human guard changes and checks both bits. The normal P1 bit is already present. A registration token guards cleanup. A second install or another live game context blocks setup. Context-free Blueprint queries require one playing world per multiplayer process. Worker jobs must copy CaptureRoles on the game thread and use explicit overloads.

| Owner | Role | Team | Collision side | Driver |
|---|---|---|---|---|
| 0 | Neutral | None | Existing B default | None |
| 1 | Human | A | A | Host |
| 2 | Human | A | B | Guest |
| 3 | Soviet | B | B | Host AI |
| 4 | Inactive | None | B | None |

Human mask 03 and active mask 07 remain fixed until teardown. Owner 222 and inactive slots are invalid input. Human seats keep their roles through suspension. Admission binds an endpoint and generation before checking for ACPPController. A spectator can hold a seat without a manager. The slot determines the local viewer independently of event mode or controller timing. Registration, activation, suspension, delegation and return use distinct checks. A host control grant leaves P2 ownership, faction, paint and economy untouched. The AI binding is a logical seat, the enemy controller subsystem still registers the actual controller only on a valid AI slot.

Game/Players/RTSMatchStatTables prepares an independent copy of the nine human stat maps for the guest using an existing extra set. It resolves the guest training list first and leaves host training on the original maps. The shared writer installs this before release. RTSComponent resolves owner tech eligibility, neutral removal and entry, ownership changes and tactical AI eligibility. Explicit human spawn overrides survive even on abilities calling the legacy AI override helper.

FRTS_TeamColor writes picker-linear RGBA at primitive data indices 4 through 7. Match-only hooks refresh newly constructed children, physics-created meshes and render state changes. Ownership changes repaint descendants and attached infantry weapons. Supply points resolve their own capture state. The minimap tint helper and tactical icon binding use current ownership. Neutral clears tint. Camo clears paint and retains a visible grey icon. No per-frame actor sweep or second palette serialization is used.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Derive the table independently, then compare canonical bytes before Ready | A mismatched setup cannot overwrite the local seat or silently change the palette | Decoding untrusted rows directly into gameplay state |
| Keep the local viewer separate from a driver's grants | A takeover must return the same assets to the original guest | Changing owner numbers on disconnect |
| Keep physical side B for P2 and P3 and filter by friendly bits | The two hostile owners already share collision channels | A new channel layout per alliance |
| Resolve legacy defaults only at enemy spawn sources | Human ability callers pass explicit P2 through the same low-level adapter | Rewriting every 2 into 3 |
| Use an existing extra stat set for P2 | Human technology mutations must not leak across seats or into Soviet data | Sharing P1 maps or falling through to the enemy maps |
| Retain the Camo marker in grey | A transparent marker would hide an unpainted enemy | A fake paint colour or local profile |
| Generate a named supply point if the fixture has none | A real W map-owner update can exercise the client capture path in a headless run | Simulating guest transfers from a timer |

## Wire

SlotTable follows Prepare on the owning reliable link. The shared body is a little-endian revision (u32), active and human masks (u8 each), then owners 1 through 3 in ascending order. Each row has five bytes for owner, team, role, faction and picker ID plus a little-endian u32 start. Human and Soviet role codes are 1 and 2. Human faction codes are 1 Breakthrough, 2 Strike Division and 3 Italian. Soviet uses FF because the playable ERTSFaction enum has no Soviet member. Its start is 0. The final recipient byte is excluded from SHA-256. SlotsApplied returns the digest as uppercase length-prefixed UTF-8 hex and the recipient byte. Both handlers compare exact remaining bytes, reject repeats and require the expected direction. S1 provides nonce, round, generation, sequencing and budget. Existing world records retain their format.

## Material audit

Read-only package string checks under Content/RTS_Survival and Docs/Rendering/TeamColorShaders.md gave the following candidates. A reference does not establish a working or visible mask. Treat absent team functions as unsupported pending an editor graph check.

| Family | Evidence and co-op work |
|---|---|
| Soviet hulls | MI_T34Hull references MM_TankHull, which names MF_TeamColor_CamoSwap. Verify the T34 texture keys. MI_BAHull_Soviet references M_IS-3, which names custom primitive data but no TeamColor function. Check its occupied indices before adding paint. |
| Turrets | M_IS-2Turret_Soviet and M_KV-1E_Turret_Soviet point to M_IS-2Turret and M_KV-1E_Turret. No team function found on those parents. |
| Infantry | M_RusDystopianGeneral and M_RusLightGreenHazmatAtlas show no team function. Add masked cloth or armour regions on co-op variants. |
| Weapons | MM_Rus_InfantryWeapons and M_AmpulometPit_Gun show no team function. M_ZIS_3 references M_ZIS and needs graph inspection. |
| Buildings | M_CoolingTowers and M_RusBunker_Concrete (through MI_SovietConcrete and MI_Rus_BunkerConcrete_05) show no team function. Preserve wall-hole, damage and construction variants. |
| Aircraft | The rendering notes document MaskGlaze on selected Soviet airframes, excluding the Il-2 atlas and separate NS-37 pods. Keep insignia intact. |

## Proof and remaining work

Run RTS.Net.Slots.* for masks, two registration generations, solo reset, seat lifecycle, stale logout, fallback denial, exact wire bytes and mutations, picker conversion and missing child/mesh material. The Python self-test exercises every required row with missing, duplicate and corrupted observations, checks capture order, event mode and digest. Its independent fixture hash agrees with the golden table.

Slots, SlotsCamo and SlotsOff use the S1 row sequence and summary checks. Both sides sample native tank, infantry, team weapon and expansion instances using transient primitive probes without Blueprint setup or gameplay AI. Those twelve reads test the C++ owner path. The trace fixture first requires an unfiltered hit, then checks the weapon mask against the same box. The host drives 3 to 2 to 1 to 0 on one supply point, the guest waits for real owner changes. A generated point requires the narrow test class exception in the host ledger. A tagged placed point exercises the ordinary placed path. NullRHI cannot verify shader pixels or widget appearance.

Bootstrap, control dispatch, owner decoding, stat-table installation, selection, minimap draw and smoke registration are connected. The direct M2 fight fixture uses legacy team changes. S4 owns order authorization, S5 owns full manager and HUD wiring, S6 owns grid internals and S7 owns reconnection. There are no Berlin placement changes, content edits or new Blueprint signatures. Live travel, controller replacement, competing world rejection, shader support, remaining literal owner checks and solo counter parity need integration verification.
