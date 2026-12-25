// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/GA_ResourceDrop.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/ParachutedResourcePayload.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/MissionPlayerGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"
#include "RTS_Survival/Missions/PlayerAirDrop/BuildingFreeDropSpots.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/SupplyCratePickup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "WorldBuilderMissionSubsystem.h"
#include "WorldBuilderStrikeAbilities.h"

// What triggers give to the players besides units and full storages: crates from the sky, and strikes that they call themselves.

namespace WorldBuilderGiftsPrivate
{
	// The crates of the game's own supply drop, with other things inside.
	constexpr EGlobalAbility CrateAbility = EGlobalAbility::GA_GerRadixiteMetalSupplyDrop;
	constexpr double ReleaseHeightCm = 3000.0;
	constexpr float CrateClearanceCm = 350.f;
	// The commander has seven abilities, and the panel eight places.
	constexpr int32 PanelPlaces = 8;
	// Crates never go away, so a trigger that repeats would fill the map.
	constexpr int32 MostCrates = 40;
	constexpr int32 MostWaitingStrikes = 8;

	template <typename ActorType>
	int32 Count(const UWorld& World)
	{
		int32 Found = 0;
		for (TActorIterator<ActorType> Each(&World); Each; ++Each)
		{
			++Found;
		}
		return Found;
	}

	template <typename ActorType>
	bool GetIsNear(const UWorld& World, const FVector& Spot)
	{
		for (TActorIterator<ActorType> Each(&World); Each; ++Each)
		{
			if (FVector::Dist2D(Each->GetActorLocation(), Spot) < CrateClearanceCm)
			{
				return true;
			}
		}
		return false;
	}
}

void FWorldBuilderTriggerWorld::DropCrates(const FWorldBuilderStatement& Statement, const FVector2D& Place)
{
	using namespace WorldBuilderGiftsPrivate;
	UWorld& World = *M_Mission.GetWorld();
	if (Count<AParachutedResourcePayload>(World) + Count<ASupplyCratePickup>(World) >= MostCrates)
	{
		Report(TEXT("drops no crate: too many lie on the map"));
		return;
	}
	const UGA_ResourceDrop* const Template = Cast<UGA_ResourceDrop>(WorldBuilderStrikeAbilities::Copy(CrateAbility));
	if (not IsValid(Template))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not drop its crate."));
		return;
	}
	FResourceDropSettings Settings = Template->GetResourceDropSettings();
	Settings.PayloadKind = EResourceDropPayloadKind::Pickup;
	Settings.PickupSettings.ResourcesPerPickup = {
		{WorldBuilderTriggerEffects::GetGameResource(Statement.Resource), Statement.Amount}
	};
	const FVector Wanted = M_Mission.GetStandingPlace(Place);
	const auto GetIsFree = [&World](const FVector& Spot)
	{
		// Neither on one that lies there nor below one that still falls.
		return not GetIsNear<AParachutedResourcePayload>(World, Spot) && not GetIsNear<ASupplyCratePickup>(World, Spot);
	};
	for (int32 Left = ListPeople(Statement.Side).Num(); Left > 0; --Left)
	{
		FVector Ground = Wanted;
		// Without a free place nearby it comes down where the map wants it.
		(void)FBuildingFreeDropSpots::FindBuildingFreeSpot(&M_Mission, Wanted, CrateClearanceCm, GetIsFree, Ground);
		DropCrate(Ground, Settings);
	}
}

void FWorldBuilderTriggerWorld::DropCrate(const FVector& Ground, const FResourceDropSettings& Settings)
{
	using namespace WorldBuilderGiftsPrivate;
	UWorld& World = *M_Mission.GetWorld();
	const FVector Release = Ground + FVector(0.0, 0.0, ReleaseHeightCm);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AParachutedResourcePayload* const Crate = World.SpawnActor<AParachutedResourcePayload>(
		AParachutedResourcePayload::StaticClass(), FTransform(Release), SpawnParameters);
	if (not IsValid(Crate))
	{
		RTSFunctionLibrary::ReportError(TEXT("Custom mission: a trigger could not drop its crate."));
		return;
	}
	if (FRTSNetRole::GetIsNetworkedMatch(&World))
	{
		// The second player's PC looks up there what falls.
		Crate->NetSetAbility(static_cast<uint8>(CrateAbility));
	}
	Crate->StartFall(Release, Ground, ASupplyCratePickup::StaticClass(), Settings);
	Report(FString::Printf(TEXT("drops a crate at (%.0f, %.0f)"), Ground.X, Ground.Y));
}

void FWorldBuilderTriggerWorld::GrantStrike(const FWorldBuilderStatement& Statement)
{
	constexpr bool bIsSoviet = false;
	const EGlobalAbility Type = WorldBuilderStrikeAbilities::Get(Statement.Strike, bIsSoviet);
	const bool bCanHave = not M_Mission.bM_IsCoop && not ListPeople(Statement.Side).IsEmpty();
	if (not bCanHave || Type == EGlobalAbility::GA_None)
	{
		// In co-op the host cannot give the second player a button: the game keeps those on their own PC.
		Report(TEXT("gives no strike"));
		return;
	}
	if (M_GivenStrikes.Num() >= WorldBuilderGiftsPrivate::MostWaitingStrikes)
	{
		Report(TEXT("gives no strike: too many wait already"));
		return;
	}
	M_GivenStrikes.Add({Type, Statement.Number});
	AdvanceGivenStrikes();
}

void FWorldBuilderTriggerWorld::AdvanceGivenStrikes()
{
	if (M_GivenStrikes.IsEmpty())
	{
		return;
	}
	UGlobalAbilitiesManager* const Manager = GlobalAirDelivery::Manager(&M_Mission, RTSPlayers::HumanPlayer);
	if (not IsValid(Manager) || Manager->GetLoadedAbilities().Num() >= WorldBuilderGiftsPrivate::PanelPlaces)
	{
		// It comes when one of the others is used up.
		return;
	}
	const FGivenStrike Next = M_GivenStrikes[0];
	M_GivenStrikes.RemoveAt(0);
	FMissionGrantedGlobalAbility Grant;
	Grant.Ability = Next.Ability;
	Grant.Charges = Next.Charges;
	const bool bHasIt = IsValid(Manager->GrantMissionGlobalAbility(Grant));
	Report(FString::Printf(TEXT("strike %d is given %d times: %s"), static_cast<int32>(Next.Ability), Next.Charges,
	                       bHasIt ? TEXT("yes") : TEXT("no")));
}
