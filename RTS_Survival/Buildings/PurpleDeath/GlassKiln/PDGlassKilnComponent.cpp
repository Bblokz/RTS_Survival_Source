// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDGlassKilnComponent.h"

#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PDHornBowTurret.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/PurpleDeath/PDBuildingEnd.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

const FName UPDGlassKilnComponent::BodyTag = TEXT("PDGlassKiln");
const FName UPDGlassKilnComponent::WitherTag = TEXT("PDWither");

namespace PDGlassKilnPrivate
{
	constexpr double BreathSeconds = 5.3;
	constexpr double SleepingBreathSeconds = 11.0;
	constexpr float EmberFadeSeconds = 1.5f;
	// First the bow falls, then the flesh turns grey.
	constexpr float WitherFromShare = 0.35f;
	// The husk takes over a body that is quite grey.
	constexpr float WitherToShare = 0.95f;

	void SendState(const TArray<TWeakObjectPtr<UPrimitiveComponent>>& Meshes, const FVector4& State)
	{
		for (const TWeakObjectPtr<UPrimitiveComponent>& Mesh : Meshes)
		{
			if (Mesh.IsValid())
			{
				Mesh->SetCustomPrimitiveDataVector4(PDGlassKilnPrimitiveData::State, State);
			}
		}
	}
}

UPDGlassKilnComponent::UPDGlassKilnComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPDGlassKilnComponent::BeginPlay()
{
	Super::BeginPlay();
	if (FindMeshes() == 0)
	{
		RTSFunctionLibrary::ReportError("The glass kiln " + GetNameSafe(GetOwner()) + " needs a mesh with the tag PDGlassKiln");
	}
	M_BreathShare = FMath::FRand();
	BeginPlay_SetupBow();
}

int32 UPDGlassKilnComponent::FindMeshes()
{
	M_Bodies.Reset();
	M_Withering.Reset();
	TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(BodyTag))
		{
			M_Bodies.Add(Mesh);
		}
		if (Mesh->ComponentHasTag(WitherTag))
		{
			M_Withering.Add(Mesh);
		}
	}
	return M_Bodies.Num();
}

UChildActorComponent* UPDGlassKilnComponent::FindBowComponent() const
{
	TInlineComponentArray<UChildActorComponent*> Slots(GetOwner());
	for (UChildActorComponent* const Slot : Slots)
	{
		if (Slot->GetFName() == BowComponentName)
		{
			return Slot;
		}
	}
	return nullptr;
}

APDHornBowTurret* UPDGlassKilnComponent::GetBow() const
{
	const UChildActorComponent* const Slot = FindBowComponent();
	return IsValid(Slot) ? Cast<APDHornBowTurret>(Slot->GetChildActor()) : nullptr;
}

bool UPDGlassKilnComponent::GetHasEverySound() const
{
	return DrawSound && SleepSound && DeathSound && Attenuation && Concurrency;
}

void UPDGlassKilnComponent::BeginPlay_SetupBow()
{
	ABuildingExpansion* const Kiln = Cast<ABuildingExpansion>(GetOwner());
	APDHornBowTurret* const Bow = GetBow();
	if (not IsValid(Kiln) || not IsValid(Bow))
	{
		RTSFunctionLibrary::ReportError("The glass kiln " + GetNameSafe(GetOwner()) + " is no building or has no bow");
		return;
	}
	Bow->OnStartsToDraw.BindUObject(this, &UPDGlassKilnComponent::OnBowStartsToDraw);
	Kiln->OnBxpConstructed.AddUObject(this, &UPDGlassKilnComponent::OnBuilt);
	Kiln->OnBxpPackingUp.AddUObject(this, &UPDGlassKilnComponent::OnPackingUp);
	Kiln->OnBxpCancelPackingUp.AddUObject(this, &UPDGlassKilnComponent::OnPackingCancelled);
	ShowBow(Kiln->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built);
}

void UPDGlassKilnComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ABuildingExpansion* const Kiln = Cast<ABuildingExpansion>(GetOwner()))
	{
		Kiln->OnBxpConstructed.RemoveAll(this);
		Kiln->OnBxpPackingUp.RemoveAll(this);
		Kiln->OnBxpCancelPackingUp.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UPDGlassKilnComponent::ShowBow(const bool bVisible) const
{
	const APDHornBowTurret* const Bow = GetBow();
	if (IsValid(Bow) && IsValid(Bow->GetBowMesh()))
	{
		Bow->GetBowMesh()->SetVisibility(bVisible);
	}
}

void UPDGlassKilnComponent::OnBuilt()
{
	ShowBow(true);
	if (APDHornBowTurret* const Bow = GetBow())
	{
		Bow->StartEmerging();
	}
}

void UPDGlassKilnComponent::OnPackingUp()
{
	ShowBow(false);
}

void UPDGlassKilnComponent::OnPackingCancelled()
{
	OnBuilt();
}

void UPDGlassKilnComponent::OnBowStartsToDraw()
{
	UE_LOG(LogTemp, Verbose, TEXT("PDKILN draws"));
	PlaySound(DrawSound);
}

void UPDGlassKilnComponent::SetAsleep(const bool bNewAsleep)
{
	if (bM_IsAsleep == bNewAsleep || bM_IsDead)
	{
		return;
	}
	bM_IsAsleep = bNewAsleep;
	if (APDHornBowTurret* const Bow = GetBow())
	{
		Bow->SetAsleep(bNewAsleep);
	}
	if (bNewAsleep)
	{
		PlaySound(SleepSound);
	}
}

void UPDGlassKilnComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                          FActorComponentTickFunction* const ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Read here and not told by the building, because the copy on a co-op guest dies without the events of the host.
	AActor* const Kiln = GetOwner();
	if (not bM_IsDead && IsValid(Kiln) && not Kiln->IsUnitAlive())
	{
		StartDeath();
	}
	M_SecondsDead += bM_IsDead ? DeltaTime : 0.f;
	if (APDHornBowTurret* const Bow = GetBow())
	{
		Bow->AdvanceBow(DeltaTime, GetWither());
	}
	ShowBody(DeltaTime);
	if (M_SecondsDead >= DeathSeconds)
	{
		SetComponentTickEnabled(false);
		// Last: it destroys the building.
		LeaveHusk();
	}
}

void UPDGlassKilnComponent::StartDeath()
{
	bM_IsDead = true;
	PDBuilding::HideHealthBar(*GetOwner());
	if (APDHornBowTurret* const Bow = GetBow())
	{
		Bow->StartFalling();
	}
	PlaySound(DeathSound);
}

float UPDGlassKilnComponent::GetWither() const
{
	using namespace PDGlassKilnPrivate;
	return bM_IsDead ? FMath::SmoothStep(WitherFromShare, WitherToShare, M_SecondsDead / DeathSeconds) : 0.f;
}

void UPDGlassKilnComponent::ShowBody(const float DeltaTime)
{
	using namespace PDGlassKilnPrivate;
	const bool bLivesOn = not bM_IsAsleep && not bM_IsDead;
	M_Embers = FMath::FInterpConstantTo(M_Embers, bLivesOn ? 1.f : 0.f, DeltaTime, 1.f / EmberFadeSeconds);
	M_BreathShare = bM_IsDead ? M_BreathShare
		: FMath::Frac(M_BreathShare + DeltaTime / FMath::Lerp(SleepingBreathSeconds, BreathSeconds, static_cast<double>(M_Embers)));
	const float Wither = GetWither();
	const double Breath = FMath::Sin(UE_DOUBLE_TWO_PI * M_BreathShare) * (1.0 - Wither);
	// The embers glow brighter while the Kiln breathes in.
	const double Glow = M_Embers * (0.85 + 0.15 * Breath);
	SendState(M_Bodies, FVector4(0.0, Glow, Wither, Breath));
	if (Wither > 0.f)
	{
		// The ring is the ground of the Living Heart, which reads its withering from the last of the same four numbers.
		SendState(M_Withering, FVector4(0.0, 0.0, 0.0, Wither));
	}
}

void UPDGlassKilnComponent::PlaySound(USoundBase* const Sound) const
{
	const AActor* const Kiln = GetOwner();
	const FVector AtTheBow(0.f, -40.f, 650.f);
	if (IsValid(Kiln))
	{
		PDBuilding::PlaySound(*Kiln, Sound, AtTheBow, {Attenuation, Concurrency, Volume});
	}
}

void UPDGlassKilnComponent::LayDownBow(const AActor& Husk, const FRotator& BowRotation)
{
	USkeletalMeshComponent* const Bow = Husk.FindComponentByClass<USkeletalMeshComponent>();
	if (IsValid(Bow))
	{
		Bow->SetWorldRotation(BowRotation);
	}
}

void UPDGlassKilnComponent::LeaveHusk() const
{
	AActor* const Kiln = GetOwner();
	if (not IsValid(Kiln))
	{
		return;
	}
	const APDHornBowTurret* const Bow = GetBow();
	const bool bHasBow = IsValid(Bow) && IsValid(Bow->GetBowMesh());
	const FRotator BowRotation = bHasBow ? Bow->GetBowMesh()->GetComponentRotation() : Kiln->GetActorRotation();
	PDBuilding::LeaveHusk(*Kiln, HuskClass, [BowRotation](AActor* const Husk)
	{
		if (IsValid(Husk))
		{
			LayDownBow(*Husk, BowRotation);
		}
	});
}
