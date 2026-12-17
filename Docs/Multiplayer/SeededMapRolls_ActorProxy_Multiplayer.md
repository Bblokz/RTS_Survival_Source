# Seeded map rolls: random prop proxies (decision D17)

## What it does
In a networked match (`FRTSNetRole::GetIsNetworkedMatch`: the world has a net driver, host and client alike) an `ARTSActorProxy` picks its option with `FRTSSeededMapRoll::RollOption(map seed, proxy location, option count)`. The host and the client each build the prop; nothing is sent. In a standalone game the proxy draws from the shared stream of `URTSRuntimeSeedManager` exactly as before.

- Seed: `ARTSLandscapeDivider::GetMapSeed()` (map data; 0 without a divider). Read directly, so the networked path has no waiting and no fallback to another seed.
- Place: the proxy's own location, rounded to the centimetre.
- No shared stream: the order in which proxies begin play or finish loading does not matter.
- A client skips the spawn when the picked class replicates by its class defaults (the host's copy arrives).
- The built actor gets the tag `RTSSeededMapSpawn` in a networked match; the net smoke spawn check counts it as built by map rule.

Files: `Game/Net/Seeding/RTSSeededMapRoll.h`, `Game/Net/Seeding/Tests/RTSSeededMapRollTests.cpp` (3 tests, known values from an independent Python model), `Procedural/RTSActorProxy/RTSActorProxy.*`, `Procedural/LandscapeDivider/RTSLandscapeDivider.h` (getter), `Game/Net/RTSNetRole.h`.

## Conditions for host and client to agree
| Condition | State |
|---|---|
| The host opens the map with `?listen`, so its net driver exists before actors begin play (`UEngine::LoadMap` calls `Listen` before `BeginPlay`). A host that starts listening later has already drawn from the old stream | Required of the lobby step; not enforced |
| The proxy's place is map data (placed in the map). A proxy placed per side by a generator or attached to a replicated actor can differ by float noise across a rounding edge | Holds for map-placed proxies; whether graphs or Blueprints spawn proxies is not checked |
| One landscape divider per map (the first found is asked) | Not checked |
| The client builds its props when it arrives. Props the host already destroyed, crushed or scavenged before that exist only on the client | Open: needs a start barrier or a host list of removed places |

## Known gaps (not done)
1. **Spawn height.** The built prop is placed on a visibility trace that hits any actor under the proxy, so the height can differ per side when something else stands there on one side. The pick is not affected. An id for the prop must be built on the proxy's location, not on the built actor's.
2. **Randomness inside the built actor.** `ACPPResourceMaster::GenerateResourceAttachments` (`Resources/Resource.cpp`) rolls attachment count, mesh, socket, scale and yaw from the global random functions: a resource built by a proxy looks different per side, and the returned count may matter to the game. Proposal: seed it from `FRTSSeededMapRoll::MakeSeedOfPlace(seed, actor location)` in a networked match.
3. **Gameplay classes.** No class in the module replicates by its class defaults except pawns and characters. A proxy option that is a building or another plain actor with game state would be simulated on both sides. The test only shows that a proxy built it, not that the host built the same.
4. **Test gap.** No check compares the set of (class, place) of built props between host and client; the test map has no proxies. A second smoke map needs a few.
5. A single-player game started with a net driver (play-in-editor as listen server, or a lobby that opens solo games with `?listen`) uses the seeded pick: other props than the same map in a standalone game.
6. Proxies stacked on the same centimetre with the same number of options pick the same option.
