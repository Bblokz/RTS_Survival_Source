// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlayerHQComponent.h"

#include "Engine/World.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailPlayer, Log, All);

void UShieldRailPlayerHQComponent::AddTo(ANomadicVehicle& Headquarters)
{
	UShieldRailPlayerHQComponent* Component =
		NewObject<UShieldRailPlayerHQComponent>(&Headquarters, TEXT("ShieldRailPlayerHQ"));
	Component->RegisterComponent();
	Headquarters.OnNomadConvertToBuilding.AddUObject(Component, &UShieldRailPlayerHQComponent::OnUnfolding);
	Headquarters.OnNomadFinishedConvertToBuilding.AddUObject(Component, &UShieldRailPlayerHQComponent::OnUnfolded);
	if (UTrainerComponent* Trainer = Headquarters.GetTrainerComponent())
	{
		// The Blueprint is a child of the German light factory and set its menu up as one.
		Trainer->RebuildTrainingOptions();
	}
}

bool UShieldRailPlayerHQComponent::GetIsRooted(const AActor* Actor)
{
	const UShieldRailPlayerHQComponent* Component =
		IsValid(Actor) ? Actor->FindComponentByClass<UShieldRailPlayerHQComponent>() : nullptr;
	return IsValid(Component) && Component->bM_IsRooted;
}

void UShieldRailPlayerHQComponent::OnUnfolding()
{
	ANomadicVehicle* Headquarters = Cast<ANomadicVehicle>(GetOwner());
	if (bM_IsRooted || not IsValid(Headquarters))
	{
		return;
	}
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(Headquarters);
	AShieldRailBase* Abandoned = AShieldRailBase::FindForPlayer(GetWorld(), Player);
	if (IsValid(Abandoned) && Abandoned->GetHasHeadquarters())
	{
		// The player stopped the truck while it unfolded somewhere else.
		Abandoned->Destroy();
	}
	AShieldRailBase* Base = AShieldRailBase::FindOrSpawnForPlayer(*GetWorld(), Player);
	if (not IsValid(Base))
	{
		return;
	}
	// The player chose which way it faces; its exit track is planned from there.
	const FTransform Site = Headquarters->GetPlannedBuildingTransform();
	Base->SetHeadquarters(Site.GetLocation(), Site.Rotator().Yaw);
	UE_LOG(LogShieldRailPlayer, Display, TEXT("SHIELD_RAIL_PLAYER_HQ player=%d at=(%.0f,%.0f,%.0f) yaw=%.0f"),
	       Base->GetOwningPlayer(), Site.GetLocation().X, Site.GetLocation().Y, Site.GetLocation().Z, Site.Rotator().Yaw);
}

void UShieldRailPlayerHQComponent::OnUnfolded()
{
	const AShieldRailBase* Base =
		AShieldRailBase::FindForPlayer(GetWorld(), FRTSPlayers::GetOwningPlayerOfActor(GetOwner()));
	if (not IsValid(Base) || not Base->GetHasHeadquarters())
	{
		// Unfolded without a truck phase, as a test does.
		OnUnfolding();
	}
	bM_IsRooted = true;
}
