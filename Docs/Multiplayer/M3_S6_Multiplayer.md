# M3 S6 | Allied fog and private mines

> This stage report records the original handoff. See [the merged implementation and remaining checks](M3_S4toS7_Integration_Multiplayer.md) for current interfaces and versions.

## Scope and status

This is the S6 source handoff against the S1–S3 snapshot. The integration writer owns shared changes. See Saved/Multiplayer/codex/m3/integrate_S6.md for insertion points, editor work, wire layout and run lines. This branch requires the two control enum entries before compilation. No build, Unreal process, map mutation or Git write was performed.

## Implementation

Game/Net/Vision/RTSVisionBindings is installed once by the marked match start in the exact world. FowComp and field mines register weak identities. FowManager participation drives the host source lifetime. An actor occupies one entry even on repeated registration. Team membership comes from the configured friendly mask. The five unit setup paths in review finding 17 now use the configured human roles. Flares, recon and infiltration bubbles, gliders and observation posts supply explicit owners. The old fallback to player one or first AI remains outside the match.

RTSVisionOrders consumes S4 address and incarnation bindings. Guest movement and soldier draw hooks mark valid samples. Static copies can use their initial pose. A soldier puppet without a fog component receives a component for icon settings only. Before a live identity and sample are available, the guest has no source or visible unit. Suppression follows participation, host hiding, cargo state and local roster hiding. Seated visible troops can still be drawn while their vision is suppressed. A manned observation post keeps its own participation. Attached reveals follow the displayed carrier. A detached bubble uses its last stationary centre. Host death, M2 hold and retirement take bodies out of the picture. The playback ledger still owns death and sound timing.

RTSVisionStage uses the post-actor boundary. The guest evaluates live records at M1 draw time using the simulation anchor and dilation. The host samples its own world regardless of camera. RTSVisionView stamps the existing circle grid with owner bits, publishes the host picture to URTSHostVisibilitySubsystem, and keeps a separate explored bit per cell. The 256 by 256 map uses the manager's XY centre and half extent. Human circles use the existing measured 0.90 radius, AI circles use full radius. Bounds include the minimum and exclude the maximum. Human vision feeds Niagara at its original input radius. The local TeamExplored parameter supplies the history image on changes. The existing GPU reply has no generation or revision. All such replies are discarded in the marked world, including late replies from an earlier view.

FOWSystem/FowManager/RTSLocalFog exposes the controller filter. Hidden primitive IDs include children and attachments. Decals and widget components are muted locally. The fog code never writes the replicated actor hidden flag in a match. M1 can still hide a passenger. Icon draws, attached mini-map labels, health-bar picking, trace ignores and UI eligibility use the same local state. Utils/FunctionLibary routes gameplay visibility and async target masks through the host picture including AI vision for both humans. S4 must invoke CanTarget at acceptance and execution. Missing pictures, expired mine grants and invalid map positions give no target. Blind ground fire has no actor predicate.

FieldMine and AirDroppedMine retain host mesh and trigger rules. The guest does not arm a trigger. The old conceal call is inert in marked matches. RTSMineKnowledge initializes each mine from the owner's team, maintains independent permanent and timed grants and projects only the requested viewer. Temporary grants end at the exclusive simulation deadline. Ordinary sight alone gives no mine knowledge. Owner change and retirement clear grants. A connection reset keeps the in-memory host mine and its knowledge. A replacement incarnation cannot read the previous private row.

## Decisions

| Decision | Why | Rejected |
|---|---|---|
| Use an exact-world registry and the existing post-actor boundary | Visibility follows the pose just drawn and has no separate solo tick | A global viewer or a second movement simulation |
| Use the CPU grid for local visibility, host targeting and headless tests | Niagara callbacks cannot identify a previous viewer or source revision | Applying late index-based GPU results |
| Keep owner bits separate until lookup | P1 and P2 can share sight while the Soviet viewer keeps its own picture | Treating every non-P1 source as hostile |
| Keep mine grants outside the runtime actor appearance | Each viewer has an independent deadline and the host trigger stays armed | Sending the host mesh flag or a known-to mask |
| Use S4 identities and S7 private pages | A copied soldier, mine or attached reveal must survive reordering and reconnect without inheriting a reused slot | An extra GUID table or a texture stream |

## Delivery and restore

RTSVisionWire and RTSVisionTransport use two reliable host-only kinds, VisionChange and MineView. The S1 envelope owns sequence, generation, round, nonce and budget. A body carries up to 14 current rows, each 33, 44 or 52 bytes. Revisions and absolute effective and expiry simulation milliseconds accompany each lifetime. Unsent changes coalesce by key. A refused batch is retained. The guest validates counts, ranges, flags, duplicate keys, revisions and trailing bytes. No guest-to-host S6 payload is accepted. Tools/Multiplayer/vision_wire.py contains the independent layout, golden bytes and negative cases.

RTSVisionResume splits the private image into ordered 60 KiB pages under S7. The image contains map geometry, 8192 bytes of row-major low-bit-first history, sorted source and reveal rows and P2's mine rows. Restore validates the whole image before publishing its tables, then re-encodes the applied state for comparison. S7 must install bindings and poses behind the overlay and refresh again before release.

## Evidence and limits

The Python wire and comparator self-tests passed in the scratch tree. The comparator independently calculates four regions of 25 cells at ten checkpoints on both sides. It rejects missing, duplicate, reordered and incorrect evidence. The native RTS.Net.Vision suite covers mask and border rules, missing pictures, suppression, capture, stale and duplicate revisions, deadlines, address reuse, malformed bodies, budget refusal, reset and snapshot readback. The Vision drive uses actual participants, cargo entry and exit, owner change, lethal damage, three placed mines and a fourth dropped by the host. It checks attack legality via the integrated S4 predicate and counts the host and playback callbacks.

Still outstanding are the shared hook insertions, editor setup, native build and automation, two-process clean and loss runs, S7 cut/restore, rendered verification and solo cost comparisons. The smoke movement uses host fixture repositioning. It does not exercise a player-issued movement command or prove the complete queued-order lifecycle. The two-refresh check compares the actual drawn source list with the picture. It does not measure transport latency. The detector API accepts an authoritative grant. No detector unit, balance rule or new mission ability was specified. S5 owns HUD identity and colour corrections including finding 22. This co-op presentation does not protect world data from a modified guest.
