// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailConstructionComponent.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "ShieldRailDepot.h"

UShieldRailConstructionComponent::UShieldRailConstructionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
}

UShieldRailConstructionComponent* UShieldRailConstructionComponent::FindOrAdd(AShieldRailBase& Base)
{
	if (UShieldRailConstructionComponent* Known = Base.FindComponentByClass<UShieldRailConstructionComponent>())
	{
		return Known;
	}
	UShieldRailConstructionComponent* Added =
		NewObject<UShieldRailConstructionComponent>(&Base, TEXT("PlayerConstruction"));
	Added->RegisterComponent();
	return Added;
}

AShieldRailBase* UShieldRailConstructionComponent::GetBase() const
{
	return Cast<AShieldRailBase>(GetOwner());
}

ABuildingExpansion* UShieldRailConstructionComponent::StartBuilding(const FShieldRailBuildingPlan& Plan)
{
	AShieldRailBase* Base = GetBase();
	const FShieldRailBuilding* Design = ShieldRailBuildings::Find(Plan.Type);
	UClass* Class = Design == nullptr ? nullptr : LoadClass<ABuildingExpansion>(nullptr, *Design->GetClassPath());
	if (not IsValid(Base) || not IsValid(Class) || not Plan.GetIsAllowed())
	{
		return nullptr;
	}
	ABuildingExpansion* Building = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), Class, Plan.Site, static_cast<uint8>(Base->GetOwningPlayer()),
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
		{
			if (ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(&Actor))
			{
				Expansion->PrepareForStandaloneConstruction();
			}
		}));
	if (not IsValid(Building))
	{
		RTSFunctionLibrary::ReportError(TEXT("Could not spawn a building of a Shield rail base: ") + Design->GetClassPath());
		return nullptr;
	}
	if (not Base->CommitBuilding(Plan, *Building))
	{
		Building->Destroy();
		return nullptr;
	}
	AddSite(*Building, ShieldRailDepot::GetBuildSeconds(Plan.Type));
	return Building;
}

void UShieldRailConstructionComponent::AddSite(ABuildingExpansion& Building, const float BuildSeconds)
{
	Building.StartFieldDefenseConstruction(Building.GetActorLocation(), Building.GetActorRotation());
	FShieldRailPlayerSite& Site = M_Sites.AddDefaulted_GetRef();
	Site.Building = &Building;
	Site.BuildSeconds = FMath::Max(1.f, BuildSeconds);
}

TOptional<float> UShieldRailConstructionComponent::GetProgress(const AActor& Building) const
{
	const FShieldRailPlayerSite* Site = M_Sites.FindByPredicate([&Building](const FShieldRailPlayerSite& Candidate)
	{
		return Candidate.Building.Get() == &Building;
	});
	return Site == nullptr ? TOptional<float>() : FMath::Clamp(Site->Progress / Site->BuildSeconds, 0.f, 1.f);
}

void UShieldRailConstructionComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TArray<TWeakObjectPtr<ABuildingExpansion>> Finished;
	for (int32 SiteIndex = M_Sites.Num() - 1; SiteIndex >= 0; --SiteIndex)
	{
		if (AdvanceSite(M_Sites[SiteIndex], DeltaTime))
		{
			Finished.Add(M_Sites[SiteIndex].Building);
			M_Sites.RemoveAt(SiteIndex);
		}
	}
	// After the loop: a listener may start the next building.
	for (const TWeakObjectPtr<ABuildingExpansion>& Building : Finished)
	{
		if (Building.IsValid())
		{
			OnBuildingFinished.Broadcast(*Building);
		}
	}
}

bool UShieldRailConstructionComponent::AdvanceSite(FShieldRailPlayerSite& InOutSite, const float DeltaTime) const
{
	const AShieldRailBase* Base = GetBase();
	ABuildingExpansion* Building = InOutSite.Building.Get();
	if (not IsValid(Base) || not RTSFunctionLibrary::RTSIsValid(Building))
	{
		InOutSite.Building.Reset();
		return true;
	}
	const bool bHasCrane = Base->GetTraffic()->GetIsCraneAt(*Building);
	InOutSite.Progress += DeltaTime * (bHasCrane ? GetDefault<UShieldRailSettings>()->CraneBuildSpeedFactor : 1.f);
	if (InOutSite.Progress < InOutSite.BuildSeconds)
	{
		Building->SyncFieldDefenseConstructionProgress(InOutSite.BuildSeconds, InOutSite.Progress, false);
		return false;
	}
	Building->FinishFieldDefenseConstruction();
	return true;
}
