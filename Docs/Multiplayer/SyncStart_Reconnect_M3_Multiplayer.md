# Synchronised start and reconnect (owner rulings, 2026-12-18)

Status: decided by the owner, not built. Belongs to milestone M3 (lobby and join); the start barrier is pulled forward to right after the M2 review round.

## Rulings

1. **No joining into a running match.** A multiplayer match starts for both players at the same moment, only after both machines have confirmed they are fully loaded. (Owner: "we have many issues with these late joiners; can we make it so that in multiplayer only the players start at the same time after it has been confirmed that both are fully loaded?")
2. **A disconnect pauses the match and waits for a reconnect; the game continues from the same game state.** (Owner: "pause and wait for a reconnect it should be possible to continue the game state from there".)

## Start barrier

1. Lobby: both players are connected before the match exists.
2. Load: host travels to the map, client follows; each side loads the map and preloads the classes it will need (class-in-use records become a preload list).
3. Ready report from each side: protocol and world format, map-object table count and checksum, classes loaded, host clock estimate settled, events-on setting. The host compares; any difference stops the start with a message that names it.
4. Start: the host sets a start time a short moment ahead on the shared clock; both begin at that instant. Before it nothing simulates: no AI, no timers, no spawns, no seeded growth.

Consequences: the map-object table is compared before any event exists; no catch-up burst of roster, runtime objects and object states at join; no join hitch; seeded things (pools, wreck dressing) share one start moment. The smoke harness uses the same barrier instead of its timed join.

## Disconnect and reconnect

- When the guest's connection drops, the host pauses the match (simulation stopped, a "waiting for player" state) for a time limit to be chosen; the host player can end the wait.
- The guest reconnects while nothing simulates. The host then tells the full current state: roster, runtime objects, object states (destruction), pool slots, unit states (health, level, modes), and the movement stream restarts with first keyframes. This is the snapshot machinery that exists already (written for late join); with the match paused it has no timing problems.
- Not told on reconnect: one-shot events of the past (looks of deaths and breaks). Their persistent results are state and are told.
- The same ready report and start barrier then resume the match for both at one instant.
- Open: the time limit; whether the guest's own units are held or AI-controlled if the host ends the wait; a reconnect by a different person (identity); what the host sees while paused.

## What stays as it is

Recovery inside a running match (roster repair, state resends after loss or a stall) is unchanged and still needed.
