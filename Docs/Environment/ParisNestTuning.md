# Tuning the nests of Coop_Paris

One asset holds how hard the nests and the mother nest are: **`DA_ParisNestTuning`** in
`Content/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris/DataAssets`, beside `DA_CoopParis` (Hold, Soviets, how far and how fast the
nests grow). No code, no project settings. Every value has a tooltip with its unit and what higher and lower do.

## How to change it

1. Open the asset, change a value under **1 Start here**, save. The six values there multiply everything below them; 1.0 = as built.
2. Start the map again. **A match reads the asset once, when it starts**, so a change counts from the next Play on, never in a running match.
3. With a friend over the network **both PCs need the same package**: package again and give both the new one. The host decides what dies;
   with an older package the friend only sees the growth creep over vehicles at the wrong speed. Both logs have a line `RTS_PD_TUNING`
   with a `stamp`: the same stamp = the same values.

## The ten values that matter most

| Value (where) | Now | What it does |
|---|---|---|
| Nest Health (1) | 1.0 | Health of the three nests. 0.5 = half. |
| Mother Nest Health (1) | 1.0 | Health of the mother nest. 0.5 = half. |
| Healing Per Swallowed Vehicle (1) | 1.0 | What a nest gets back for each vehicle it swallows. 1 = 5 % of its health; on the mother nest on Normal that is 12 hits of a Panzer IV. 0 = none. |
| Time Until Swallowed (1) | 1.0 | 1 = light 30, medium 45, heavy 60 seconds while standing in the cover. 2 = twice as long. |
| Spine Damage (1) | 1.0 | Damage of all spines to soldiers and vehicles. |
| Number Of Spines (1) | 1.0 | Free standing spines, and how often lancets and tusks come. Not the roots. |
| Root Shield (4 Spines) | 0.2 | Part of every hit on a nest that each living root takes away. With four roots a nest takes only 20 % of the damage. |
| Root Returns (3, each difficulty) | 2 / 4 / 5 / 6 | How many cut roots a nest replaces in its life. |
| Swallowing While Driving (2) | 0.333 | How fast a vehicle is swallowed while it drives, compared with standing. 0 = never. |
| Stuck From (2) | 0.6 | From this part of its time on a vehicle is slow and nobody gets in. 0.8 = later. |

Numbers with slashes: New to RTS / Normal / Hard / Brutal. Ironman uses Brutal.

A nest on Normal has 10 hits x Dangerous Nest Mlt 3 = about 29 hits of a Panzer IV, and each of its four roots adds 20 % and shields it.
The mother nest on Normal has 240 hits and no roots.

## Three recipes

**Nests die too slowly**
1. Nest Health 0.5.
2. Still too slow: Root Shield 0.1. Four roots then take away 40 % instead of 80 %.
3. The roots never end: Root Returns 2 on your difficulty.

**The mother nest heals too much**
1. Healing Per Swallowed Vehicle 0.5, or 0 for none. This also counts for the three nests.
2. Too many vehicles are lost to it: Time Until Swallowed 1.5.
3. It still takes too long: Mother Nest Health 0.75.

**Tanks are swallowed too fast**
1. Time Until Swallowed 1.5: light 45, medium 68, heavy 90 seconds.
2. They are lost on the way out: Swallowing While Driving 0.2, Stuck From 0.8.
3. They come out but go under next time: Shaking It Off Outside 3.

Change one thing at a time, by half or double: smaller steps are hard to feel in a match.

## For programmers

- Class `UPurpleDeathTuning` (`Environment/PurpleDeathGrowth/PurpleDeathTuning.h`), named hard by `UCoopParisData::NestTuning`, so it is
  always cooked. `UCoopParisDirector` gives it to `UPurpleDeathGrowthSubsystem::SetTuning` on both PCs before the first nest.
- All balance is read from `UPurpleDeathGrowthSubsystem::GetBalance()`. A map that never calls `SetTuning` (Berlin, Warsaw) has the project
  settings and the constants in `PurpleDeathDevourTypes.h`, as before. Named but missing: an error in the log and those numbers.
- Host and guest both use: the seconds for light, medium and heavy, Swallowing While Driving, Shaking It Off Outside, Stuck From (its
  sound). They run the clocks of vehicles themselves. Everything else is the host's alone. The values are not sent: a new row would need a
  new protocol, and every change of a vehicle's state already carries the host's share, so a wrong clock is put right again.
- **Only a match reads the asset.** There `-ini:Game:[...PurpleDeathGrowthSettings]` no longer changes the balance; in a test build add
  `-PurpleDeathProjectSettings`, and the match ignores the asset. Runs with `-PurpleDeathScript` on the map start no mission: they
  always use the project settings, so they do not measure what was changed in the asset.
- Tests: `RTS.PurpleDeath.Tuning`. `ParisAsset` only names what the owner changed; `-PurpleDeathTuningUntouched` makes it an error.
- The asset is made by `Saved/Paris/death2/spines/tuning/asset/make_asset.py`. It never overwrites one that exists.
