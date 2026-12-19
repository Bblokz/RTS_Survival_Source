#include "EnemyMissionPlayers.h"

#include "RTS_Survival/Game/Net/Players/RTSControllerBinding.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UGlobalAbilitiesManager* EnemyMissionPlayers::GuestAbilities(const UObject* Context)
{
	return GlobalAirDelivery::Manager(Context, FRTSMatchSlots::Guest);
}

ANomadicVehicle* EnemyMissionPlayers::LivingHQ(const UObject* Context, const uint8 Player)
{
	if (not IsValid(Context) || not FRTSPlayers::IsHumanPlayer(Player))
	{
		return nullptr;
	}
	ANomadicVehicle* const HQ = FRTSControllerBinding::Headquarters(Context, Player);
	return RTSFunctionLibrary::RTSIsValid(HQ) ? HQ : nullptr;
}

ANomadicVehicle* EnemyMissionPlayers::TargetHQ(const UObject* Context, const int32 Attacker,
	const uint8 PreferredPlayer, const FVector* Origin)
{
	const uint8 Eligible = Humans() & FRTSPlayers::GetActiveHostileMask(Attacker);
	ANomadicVehicle* Bases[RTSPlayers::PlayerArraySize] = {};
	uint8 Living = 0;
	for (uint8 Player = FRTSMatchSlots::Host; Player <= FRTSMatchSlots::Guest; ++Player)
	{
		if (not FRTSPlayers::IsPlayerInMask(Player, Eligible))
		{
			continue;
		}
		Bases[Player] = LivingHQ(Context, Player);
		if (Bases[Player])
		{
			Living |= FRTSPlayers::GetPlayerBit(Player);
		}
	}
	const auto* Host = Bases[FRTSMatchSlots::Host];
	const auto* Guest = Bases[FRTSMatchSlots::Guest];
	const uint8 Choice = Origin && Host && Guest
		? Nearest(*Origin, Host->GetActorLocation(), Guest->GetActorLocation()) : PreferredPlayer;
	return Bases[PickHQ(Living, Choice)];
}
