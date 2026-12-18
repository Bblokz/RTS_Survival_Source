# Co-op mode: owner requirements (2026-12-18)

Status: requirements as given by the owner; design open, questions pending. Nothing built.

## Menu and lobby
- Start menu gets a "Coop" entry. Clicking it opens a LAN lobby browser, with the possibility to host a lobby.
- Inside a lobby: show who hosts, with a hoverable energy icon. Hover text: "The host does most of the game simulation and should be the person with the most powerful PC."
- The lobby system must be easy to extend to Steam networking later.
- Each player picks their team colour. A team colour for the enemy AI can be picked, as well as difficulty and enemy personality (it is to become the skirmish AI later).

## Enemy on the co-op Berlin map
- Reuse the Berlin enemy timed spawns, the patrols, the air pad spawns, and the logic by which the enemy finds out about the player(s) and sounds the alarm.
- When the alarm is sounded the skirmish AI gets control of those patrols. Not before: the AI must not send units, or the patrols, to the players' bases before it has discovered them (as in the original mission).
- To investigate: start the skirmish AI only once the players are detected; or patrols in parallel with the AI; or the AI builds up but is not aggressive until the alarm.

## Missions
- To investigate: a separate co-op mission system to handle mission replication? All Berlin missions are Blueprint; the single-player missions must not be messed with.

## The map
- Copy Ger_Berlin to Maps/COOP/Coop_Berlin: the first co-op map. Git-ignored.
- Make the player start location larger: remove the ruins on the left, move the bunkers to match the new space on the left. Add a second radixite crater.
- Both players play against the AI.
- No supply point mission on this map. The supply point stays capturable and gives both players supply trucks.
- Intro cinematic, Reichstag cinematic and Sturmovik cinematic stay. Cinematics are skipped once both players have held space long enough (single player: hold space long enough).
- Separate data assets for the waves / enemy spawns / patrols of the co-op version; by default each is 40% harder at all difficulties (two players).

## Process
- The owner wants questions based on the investigation so the design is watertight.
