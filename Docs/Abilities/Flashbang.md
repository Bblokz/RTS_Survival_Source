# Flashbang

The five Resistance squads (Mauser, MG34, STG, JagerTrupp and LMG) and both Soviet Red Hammer squads
(including PTRS) receive a separate UFlashbangComponent in squad initialization. The ordinary throw,
preview, fuse warning, cancellation and resupply paths use EGrenadeAbilityType::Flashbang (card key 13).

One soldier throws once. Range is 1000 cm, fuse is 1 s after landing, radius is 300 cm and cooldown is
120 s. Standard hostile grenade splash applies 50 base damage without distance falloff. Armor and
resistances still apply. The flash combines a short cold light pulse and Niagara burst with S_Flashbang.

One exposed soldier in the area is enough to concuss the squad. Pending throws are interrupted before
clearing orders. Active timed command-card buffs are removed. UBehSquadConcussed holds new orders,
blocks squad weapons and suppresses instant buffs for 4 s including the directional fall and get-up.
Repeated hits refresh the effect. Mounted and entrenched soldiers retain their existing pose rules.

Run the grenade benchmark on RTS_ToCopySmall with -GrenadeBenchmark -GrenadeBenchOnly=Flashbang.
The Jager case issues a counter-throw during the fuse to exercise cancellation.
