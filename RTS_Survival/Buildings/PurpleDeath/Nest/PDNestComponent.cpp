// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDNestComponent.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/PurpleDeath/PDBuildingEnd.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

const FName UPDNestComponent::MoveTag = TEXT("PDNest");
const FName UPDNestComponent::WitherTag = TEXT("PDWither");

UPDNestComponent::UPDNestComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPDNestComponent::BeginPlay()
{
	Super::BeginPlay();
	const int32 NumMoving = FindParts();
	if (NumMoving == 0 || M_Eggs.Num() != NumCups || EggSways.Num() != NumCups)
	{
		RTSFunctionLibrary::ReportError("The nest " + GetNameSafe(GetOwner()) + " needs a mesh with the tag PDNest and two eggs");
	}
	for (UPDEggComponent* const Egg : M_Eggs)
	{
		// A new nest has no eggs yet.
		Egg->SetEmpty();
		Egg->OnStateChangedNative.AddUObject(this, &UPDNestComponent::OnEggChanged);
	}
	M_Motion.StartAt(FMath::FRand());
	M_LastPose = M_Motion.GetPose();
	M_LastCups = GetCupValues();
	ShowPose();
}

int32 UPDNestComponent::FindParts()
{
	M_Moving.Reset();
	M_Withering.Reset();
	M_EggPlaces.Reset();
	TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(MoveTag))
		{
			M_Moving.Add(Mesh);
		}
		if (Mesh->ComponentHasTag(WitherTag))
		{
			M_Withering.Add(Mesh);
		}
	}

	TInlineComponentArray<UPDEggComponent*> Eggs(GetOwner());
	Eggs.Sort([](const UPDEggComponent& One, const UPDEggComponent& Other)
	{
		return One.GetName() < Other.GetName();
	});
	M_Eggs = TArray<TObjectPtr<UPDEggComponent>>(Eggs);
	for (const UPDEggComponent* const Egg : M_Eggs)
	{
		M_EggPlaces.Add(Egg->GetRelativeLocation());
	}
	return M_Moving.Num();
}

bool UPDNestComponent::GetHasEverySound() const
{
	return HatchSound && RipeSound && CutSound && WakeSound && Attenuation && Concurrency;
}

void UPDNestComponent::SetConnected(const bool bNewConnected)
{
	if (bNewConnected == M_Motion.GetIsConnected() || M_Motion.GetIsDying())
	{
		return;
	}
	M_Motion.SetConnected(bNewConnected);
	for (UPDEggComponent* const Egg : M_Eggs)
	{
		if (bNewConnected)
		{
			Egg->ResumeGrowing();
			continue;
		}
		Egg->PauseGrowing();
	}
	const FVector Middle(0.f, 0.f, 150.f);
	PlaySound(bNewConnected ? WakeSound : CutSound, Middle);
}

int32 UPDNestComponent::GetNumRipeEggs() const
{
	int32 NumRipe = 0;
	for (const UPDEggComponent* const Egg : M_Eggs)
	{
		NumRipe += Egg->GetEggState() == EPDEggState::Ripe ? 1 : 0;
	}
	return NumRipe;
}

UPDEggComponent* UPDNestComponent::HatchEgg()
{
	for (UPDEggComponent* const Egg : M_Eggs)
	{
		if (Egg->Hatch())
		{
			return Egg;
		}
	}
	return nullptr;
}

void UPDNestComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                     FActorComponentTickFunction* const ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Read here and not told by the building, because the copy on a co-op guest dies without the events of the host.
	AActor* const Nest = GetOwner();
	if (not M_Motion.GetIsDying() && IsValid(Nest) && not Nest->IsUnitAlive())
	{
		StartDeathWithOwner();
	}
	GrowEggs();
	M_LastPose = M_Motion.GetPose();
	M_LastCups = GetCupValues();
	M_Motion.Advance(DeltaTime, Settings);
	AdvanceCups(DeltaTime);
	MoveEggs();
	ShowPose();
	if (M_Motion.GetIsDead() && IsValid(Nest))
	{
		SetComponentTickEnabled(false);
		// Last: it destroys the building.
		PDBuilding::LeaveHusk(*Nest, HuskClass);
	}
}

bool UPDNestComponent::GetCanGrowEggs() const
{
	const ABuildingExpansion* const Building = Cast<ABuildingExpansion>(GetOwner());
	const EBuildingExpansionStatus Status = Building ? Building->GetBuildingExpansionStatus() : EBuildingExpansionStatus::BXS_Built;
	const bool bIsBuilding = Status == EBuildingExpansionStatus::BXS_LookingForPlacement
		|| Status == EBuildingExpansionStatus::BXS_BeingBuild;
	return M_Motion.GetIsConnected() && not bIsBuilding;
}

void UPDNestComponent::GrowEggs()
{
	if (not GetCanGrowEggs())
	{
		return;
	}
	for (UPDEggComponent* const Egg : M_Eggs)
	{
		if (Egg->GetEggState() == EPDEggState::Empty)
		{
			Egg->StartGrowing(RegrowSeconds);
		}
	}
}

void UPDNestComponent::StartDeathWithOwner()
{
	PDBuilding::HideHealthBar(*GetOwner());
	M_Motion.StartDeath();
	for (UPDEggComponent* const Egg : M_Eggs)
	{
		Egg->Kill();
	}
	const FVector Middle(0.f, 0.f, 150.f);
	PlaySound(CutSound, Middle);
}

void UPDNestComponent::AdvanceCups(const float Seconds)
{
	for (int32 Cup = 0; Cup < FMath::Min(M_Eggs.Num(), NumCups); ++Cup)
	{
		M_Cups[Cup].Advance(Seconds, M_Eggs[Cup]->GetEggState(), M_Eggs[Cup]->GetGrowth());
	}
}

void UPDNestComponent::MoveEggs() const
{
	const int32 NumEggs = FMath::Min(M_Eggs.Num(), EggSways.Num());
	for (int32 Index = 0; Index < NumEggs; ++Index)
	{
		if (M_Eggs[Index]->GetEggState() != EPDEggState::Empty)
		{
			M_Eggs[Index]->SetRelativeLocation(M_EggPlaces[Index] + M_Motion.GetEggOffset(EggSways[Index]));
		}
	}
}

FVector4 UPDNestComponent::GetCupValues() const
{
	return FVector4(M_Cups[0].GetRow(), M_Cups[1].GetRow(), M_Cups[0].GetLight(), M_Cups[1].GetLight());
}

void UPDNestComponent::ShowPose() const
{
	const FVector4 Pose = M_Motion.GetPose();
	const FVector4 Cups = GetCupValues();
	for (const TWeakObjectPtr<UPrimitiveComponent>& Mesh : M_Moving)
	{
		if (Mesh.IsValid())
		{
			Mesh->SetCustomPrimitiveDataVector4(PDNestPrimitiveData::Pose, Pose);
			Mesh->SetCustomPrimitiveDataVector4(PDNestPrimitiveData::Cups, Cups);
			Mesh->SetCustomPrimitiveDataVector4(PDNestPrimitiveData::LastPose, M_LastPose);
			Mesh->SetCustomPrimitiveDataVector2(PDNestPrimitiveData::LastCups, FVector2D(M_LastCups.X, M_LastCups.Y));
		}
	}
	if (M_Motion.GetWither() <= 0.f)
	{
		return;
	}
	// The ring is the ground of the Living Heart: a pose without a beat, whose last number is the withering.
	const FVector4 GroundPose(0.0, 0.0, 0.0, M_Motion.GetWither());
	for (const TWeakObjectPtr<UPrimitiveComponent>& Mesh : M_Withering)
	{
		if (Mesh.IsValid())
		{
			Mesh->SetCustomPrimitiveDataVector4(PDNestPrimitiveData::Pose, GroundPose);
			Mesh->SetCustomPrimitiveDataVector4(PDNestPrimitiveData::Cups, GroundPose);
		}
	}
}

void UPDNestComponent::OnEggChanged(UPDEggComponent* const Egg, const EPDEggState NewState)
{
	if (NewState == EPDEggState::Hatching)
	{
		PlaySound(HatchSound, Egg->GetRelativeLocation());
	}
	else if (NewState == EPDEggState::Ripe)
	{
		PlaySound(RipeSound, Egg->GetRelativeLocation());
	}
}

void UPDNestComponent::PlaySound(USoundBase* const Sound, const FVector& LocalPlace) const
{
	const AActor* const Nest = GetOwner();
	if (IsValid(Nest))
	{
		PDBuilding::PlaySound(*Nest, Sound, LocalPlace, {Attenuation, Concurrency, Volume});
	}
}
