# Co-op mode: design decisions (owner picks, 2026-12-18)

Requirements: Coop_Requirements_Multiplayer.md. Findings behind each question: Coop_Investigation_Lobby / _EnemyAI / _Missions _Multiplayer.md. Nothing built yet.

## Owner decisions

| # | Decision | Pick |
|---|---|---|
| 1 | Skirmish AI before the alarm | One Soviet controller from map start. Before the alarm it builds, trains and defends its own base only, with an army cap. No scouts, raids, offensive abilities or supply capture. Patrols stay scripted until the alarm. |
| 2 | Mission architecture | Missions run only on the host. Co-op gets its own duplicated mission Blueprints in a COOP folder on the same C++ parents, with a co-op mission manager. A small replicated mission state (objectives, timers, cinematic and voice cues) drives the guest's UI. Single-player assets untouched. |
| 3 | How the enemy discovers the players | Exactly as single player: runners (fleeing survivor reaches the Reichstag forecourt, or survives 150 s), recon/strike aircraft ordered over the Forge crater or Shield base, AND the 8-minute check stays (up to two patrols march to a player HQ after 8 minutes without an alarm). Applies to either player's actions. |
| 4 | Takeover at the alarm | All surviving patrols (ground, air-pad patrols, Reichstag-trained groups) go to the skirmish AI. Dedicated attack waves, Sturmovik sorties, heavy tank battalion and the counterattack stay scripted, with a shared pressure limit so scripted waves plus AI attacks cannot stack without bound. |
| 5 | Which missions | All 16 stages except SupplyPoint get co-op copies. |
| 6 | "+40%" | Combat value x1.4 per composition (waves, patrols, enemy spawns), at every difficulty, in separate co-op data assets. Needs a combat value per unit type. Player arrival forces are not scaled by this. |
| 7 | Player start | Each player picks their own faction and gets about 60% of that faction's Berlin arrival force, but always 2 harvesters. (Owner's own wording.) Own HQ each; second radixite crater on the map. |
| 8 | Win / lose | Lost as soon as either player's HQ is destroyed (owner 2026-12-22; before that only when both were). Victory by Berlin's main objective chain. The AI HQ need not be destroyed. |
| 9 | Supply point | Capture by either player counts for the team. One full truck per player from their own HQ, alternating at the existing single bay, each delivering to its owner's economy. No supply point mission. |
| 10 | Cinematic skip | Each player's completed 1-second hold of Space is a vote kept until the cinematic ends; the other player reads "[name] wants to skip the cinematic" (owner 2026-12-23; before that "1/2"); at two votes both skip at the same moment. One vote skips the whole opening. Simulation keeps running as in single player. |
| 10b | Skip all cinematics | Lobby option, owner 2026-12-23. It counts only when both players tick it; until then the other player reads "[name] wants to skip all cinematics". |
| 10c | Pause | Either player pauses and resumes (owner 2026-12-23); a dark panel in the middle says who paused. Both can give orders, place barriers and expand trucks meanwhile. |
| 11 | Lobby control | Host edits the shared settings (enemy colour, difficulty, personality, map); guest sees changes live; any change clears both "ready"; host presses Start when both are ready; then synchronised load and start. Each player picks their own colour and faction. |
| 12 | Colours | The two players always have a real colour, different from each other. The enemy AI may be unpainted (Camo) or a colour. No player and AI share a colour. |
| 13 | AI base | HQ beside the Reichstag on cleared ground with its own resource fields; the existing Reichstag buildings become part of the AI's base (one economy, one training setup); the scripted Reichstag patrol training is replaced by the AI's own. |
| 14 | Disconnect | Pause up to 3 minutes (host may end the wait earlier). If the guest is not back, the host takes control of the guest's units and base and continues. The guest can rejoin later at a pause the host starts. |

## Decisions taken by the designer (owner can overrule)

- Player slots: host = player 1, guest = player 2 (allied), Soviet AI = player 3. The copied map's enemy placements, buildings, fallback settings and mission code that assume "enemy = player 2" are re-pointed to 3 in the co-op copies only.
- Sessions: UE OnlineSubsystem session interface with the Null (LAN) backend behind one lobby service (`URTSLobbyService` + backend interface). UI and game code never see IP addresses, ports or platform ids, so Steam replaces the backend later.
- Lobby: a small lobby map with replicated lobby game state / player state; the frozen match setup is acknowledged by both before travel; then the synchronised start (SyncStart_Reconnect_M3_Multiplayer.md).
- Host marker: energy icon (`T_EnergyBlueprint_Icon`) next to the host's name with the owner's hover text.
- Co-op data assets live in tracked `Blueprints/Missions/COOP/Coop_Berlin/DataAssets/`; only the map folder `Maps/COOP/` is git-ignored.
- Co-op is entered through its own launcher and setup type; the skirmish lobby and the single-player mission Blueprints are not changed.

## Consequences to build (from the findings)

- The skirmish AI needs an explicit phase (Undetected / AlarmRaised / ActiveWar), host-owned, part of the reconnect state; a passive mode does not exist today.
- Handoff coordinator: stop patrol orders, collect survivors (ground patrols have `ReleaseLivingUnitsForExternalControl`; air patrols and Reichstag groups need the same), register once with the skirmish controller.
- The alarm response's "send patrols to the HQ" branch is replaced by the handoff in the co-op copy; the 8-minute check stays and needs a target rule for two HQs.
- Two-human assumptions to fix in co-op paths: human = player 1 literals, first-controller lookups, one HQ, one ability manager (list in Coop_Investigation_EnemyAI).
- Team colour: per-owner palette id replicated; enemy paint support on Soviet ground units, infantry and buildings to verify.
- Supply: team-aware capture, one run per (point, human owner), fair single-bay queue.
- Mission state on the reliable world channel (new record kind) and in the reconnect snapshot; cinematic id, start time and vote mask included.

## Owner answers to the open points (2026-12-18)

- Combat value per unit type for the x1.4: derived from unit cost, with educated guesses by the designer where cost is missing or misleading.
- Start resources per player: 100% of the single-player Berlin start resources each (with the ~60% arrival force and always 2 harvesters).
- Army cap before the alarm and pressure limit after it: the designer proposes numbers.
- Targets with two HQs: both get one. The 8-minute check sends one patrol to each player's HQ; scripted waves are divided so each HQ gets its share. The 8-minute check stays (owner did not remove it when asked).
- Map distribution: both players have the full game installed; the packaged game contains Coop_Berlin. For development the map is copied by hand to the second PC (it stays git-ignored).
- Start-area layout (ruins removed, bunkers moved, second crater): the designer proposes a layout picture once the copy exists.

## Still open

- The numbers themselves (army cap, pressure limit, unit value table): to be proposed.
- Enemy paint support on Soviet ground units, infantry and buildings: to be verified.
