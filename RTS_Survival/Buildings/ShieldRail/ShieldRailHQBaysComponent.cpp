// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailHQBaysComponent.h"

#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Player/ShieldRailConstructionComponent.h"
#include "Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "ShieldRailBase.h"
#include "ShieldRailHQBays.h"
#include "ShieldRailShed.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailHQBays, Log, All);

UShieldRailHQBaysComponent* UShieldRailHQBaysComponent::FindOrAdd(AShieldRailBase& Base)
{
	if (UShieldRailHQBaysComponent* Known = Base.FindComponentByClass<UShieldRailHQBaysComponent>())
	{
		return Known;
	}
	UShieldRailHQBaysComponent* Added = NewObject<UShieldRailHQBaysComponent>(&Base, TEXT("HQBays"));
	Added->RegisterComponent();
	return Added;
}

AShieldRailBase* UShieldRailHQBaysComponent::GetBase() const
{
	return Cast<AShieldRailBase>(GetOwner());
}

EShieldRailBayRefusal UShieldRailHQBaysComponent::GetRefusal(const EBuildingExpansionType Type) const
{
	const AShieldRailBase* Base = GetBase();
	const bool bIsStanding = IsValid(Base) && Base->GetHasHeadquarters() && not Base->GetState().GetIsHQLost() &&
		IsValid(Base->GetShed()) && Base->GetShed()->GetState() == EShieldRailShedState::Standing;
	if (not bIsStanding)
	{
		return EShieldRailBayRefusal::NoHeadquarters;
	}
	if (IsValid(FindBay(Type)))
	{
		return EShieldRailBayRefusal::AlreadyThere;
	}
	const FShieldRailHQBayPlace* Place = ShieldRailHQBays::Find(Type);
	const bool bIsInGame = Place != nullptr &&
		FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Place->GetClassPath()));
	return bIsInGame ? EShieldRailBayRefusal::None : EShieldRailBayRefusal::NotInGame;
}

ABuildingExpansion* UShieldRailHQBaysComponent::StartBay(
	const EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& PaidCosts)
{
	if (GetRefusal(Type) != EShieldRailBayRefusal::None)
	{
		return nullptr;
	}
	ABuildingExpansion* Bay = SpawnBay(Type);
	if (not IsValid(Bay))
	{
		RTSFunctionLibrary::ReportError(TEXT("Could not spawn a bay of a Shield rail HQ: ") + Global_GetBxpTypeEnumAsString(Type));
		return nullptr;
	}
	M_Slots.RemoveAll([](const FSlot& Slot) { return not RTSFunctionLibrary::RTSIsValid(Slot.Bay.Get()); });
	M_Slots.Add({Type, Bay});
	Bay->SetPaidFieldDefenseCost(PaidCosts);
	UShieldRailConstructionComponent::FindOrAdd(*GetBase())->AddSite(*Bay, ShieldRailDepot::GetBuildSeconds(Type));
	UE_LOG(LogShieldRailHQBays, Log, TEXT("SHIELD_RAIL_BAY player=%d bay=%s at=%s"), GetBase()->GetOwningPlayer(),
	       *Bay->GetName(), *Bay->GetActorLocation().ToCompactString());
	return Bay;
}

ABuildingExpansion* UShieldRailHQBaysComponent::SpawnBay(const EBuildingExpansionType Type) const
{
	const FShieldRailHQBayPlace* Place = ShieldRailHQBays::Find(Type);
	const AShieldRailBase* Base = GetBase();
	if (Place == nullptr || not IsValid(Base) || not IsValid(Base->GetShed()))
	{
		return nullptr;
	}
	UClass* Class = LoadClass<ABuildingExpansion>(nullptr, *Place->GetClassPath());
	if (not IsValid(Class))
	{
		return nullptr;
	}
	// The shed stands where the building of the HQ is, to the centimetre.
	return Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), Class, Place->GetSite(Base->GetShed()->GetActorTransform()),
		static_cast<uint8>(Base->GetOwningPlayer()), ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
		{
			if (ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(&Actor))
			{
				Expansion->PrepareForStandaloneConstruction();
			}
		}));
}

bool UShieldRailHQBaysComponent::CancelBay(
	const EBuildingExpansionType Type, TMap<ERTSResourceType, int32>& OutPaidCosts)
{
	ABuildingExpansion* Bay = FindBay(Type);
	if (not IsValid(Bay) || Bay->GetIsStanding())
	{
		return false;
	}
	OutPaidCosts = Bay->GetPaidFieldDefenseCost();
	return Bay->Destroy();
}

ABuildingExpansion* UShieldRailHQBaysComponent::FindBay(const EBuildingExpansionType Type) const
{
	for (const FSlot& Slot : M_Slots)
	{
		if (Slot.Type == Type && RTSFunctionLibrary::RTSIsValid(Slot.Bay.Get()))
		{
			return Slot.Bay.Get();
		}
	}
	return nullptr;
}

ABuildingExpansion* UShieldRailHQBaysComponent::FindUnfinishedBay() const
{
	for (const FSlot& Slot : M_Slots)
	{
		if (RTSFunctionLibrary::RTSIsValid(Slot.Bay.Get()) && not Slot.Bay->GetIsStanding())
		{
			return Slot.Bay.Get();
		}
	}
	return nullptr;
}

void UShieldRailHQBaysComponent::LoseBays()
{
	const TArray<FSlot> Lost = MoveTemp(M_Slots);
	M_Slots.Reset();
	for (const FSlot& Slot : Lost)
	{
		if (RTSFunctionLibrary::RTSIsValid(Slot.Bay.Get()))
		{
			Slot.Bay->TriggerDestroyActor(ERTSDeathType::Kinetic);
		}
	}
}
