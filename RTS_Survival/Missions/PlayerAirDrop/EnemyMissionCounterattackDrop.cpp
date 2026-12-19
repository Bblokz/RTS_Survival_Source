#include "PlayerAirDropSubsystem.h"

#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GliderDrop/GA_GliderTankDrop.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

bool UPlayerAirDropSubsystem::LaunchGuestCounterattackDrop(const FVector& Point,
	const FPlayerAirDropPayload* Cargo, const EGlobalAbility GliderAbility, const bool bFixedApproach, const float Yaw)
{
	UGlobalAbilitiesManager* const Manager = EnemyMissionPlayers::GuestAbilities(this);
	if (not IsValid(Manager))
	{
		return false;
	}
	UGA_GliderTankDrop* Glider = nullptr;
	if (not Cargo)
	{
		const auto* Settings = GetDefault<URTSGlobalAbilitySettings>();
		auto* Set = IsValid(Settings) ? Settings->GlobalAbilityDataAsset.LoadSynchronous() : nullptr;
		Glider = IsValid(Set) ? Cast<UGA_GliderTankDrop>(Set->GetGLobalAbilityForTypeAsCopyFromTemplate(GliderAbility)) : nullptr;
	}
	UGlobalAbility* const Ability = Cargo ? CreateCargoPlaneCopy(*Cargo) : Glider;
	if (not IsValid(Ability))
	{
		return false;
	}
	M_RunningAbilities.Add(Ability);
	Ability->OnGlobalAbilityEnded.AddUObject(this, &UPlayerAirDropSubsystem::HandleAbilityEnded);
	Ability->InitGlobalAbility(FRTSMatchSlots::Guest, Manager, FRTS_Statics::GetRTSController(this));
	if (Glider && bFixedApproach)
	{
		Glider->ExecuteFromDirection(Point, FRotator(0.f, Yaw, 0.f).Vector());
	}
	else
	{
		Ability->ExecuteAbilityAtLocation(Point);
	}
	return true;
}
