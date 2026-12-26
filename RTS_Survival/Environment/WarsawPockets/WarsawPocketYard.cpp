// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawPocketYard.h"

#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/LightComponent.h"
#include "Components/MeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WarsawPocketYardConstants
{
	constexpr int32 MaxFoodStage = 4;
	constexpr int32 MaxDigStage = 3;
	constexpr float SoundFadeSeconds = 1.5f;
	constexpr float FullVolume = 1.f;
	constexpr float SilentVolume = 0.f;
	constexpr float BurstPitch = 1.f;
	constexpr float BurstStartTime = 0.f;
	// M_BerlinRuin reads tint and soot from here.
	constexpr int32 TintAndSootDataIndex = 0;

	const FName LookTags[] = {TEXT("Hungry"), TEXT("Joined"), TEXT("Fallen")};
	const FName FoodTags[] = {TEXT("Food1"), TEXT("Food2"), TEXT("Food3"), TEXT("Food4")};
	const FName DigTags[] = {TEXT("Dig0"), TEXT("Dig1"), TEXT("Dig2"), TEXT("Dig3")};
	// Meshes with this tag stop shells and clicks while they show.
	const FName SolidTag = TEXT("Solid");
	const FName LookBurstTag = TEXT("Burst");
	const FName DigPointTag = TEXT("Dig");
}

AWarsawPocketYard::AWarsawPocketYard(const FObjectInitializer& ObjectInitializer)
	: AEnvironmentActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	YardRoot = CreateDefaultSubobject<USceneComponent>(TEXT("YardRoot"));
	SetRootComponent(YardRoot);
}

void AWarsawPocketYard::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	TakeStartValues();
	constexpr bool bInstant = true;
	ApplyLook(bInstant);
}

void AWarsawPocketYard::BeginPlay()
{
	Super::BeginPlay();
	TakeStartValues();
	constexpr bool bInstant = true;
	ApplyLook(bInstant);
	PassStateToLivingParts(bInstant);
	if (M_Look == EWarsawPocketLook::Fallen)
	{
		ApplyBurntParts();
	}
}

void AWarsawPocketYard::TakeStartValues()
{
	if (not bM_IsLookRequested)
	{
		M_Look = StartLook;
	}
	if (not bM_IsFoodRequested)
	{
		M_FoodStage = StartFoodStage;
	}
	if (not bM_IsDigRequested)
	{
		M_DigStage = StartDigStage;
	}
}

void AWarsawPocketYard::SetWarsawState_Implementation(const int32 State, const bool bInstant)
{
	if (State < static_cast<int32>(EWarsawPocketLook::Hungry) || State > static_cast<int32>(EWarsawPocketLook::Fallen))
	{
		RTSFunctionLibrary::ReportError("A Warsaw pocket has no state " + FString::FromInt(State) + ": " + GetName());
		return;
	}
	const EWarsawPocketLook NewLook = static_cast<EWarsawPocketLook>(State);
	bM_IsLookRequested = true;
	if (M_Look == NewLook)
	{
		return;
	}
	const bool bBurntPartsChange = M_Look == EWarsawPocketLook::Fallen || NewLook == EWarsawPocketLook::Fallen;
	M_Look = NewLook;
	ApplyLook(bInstant);
	if (not HasActorBegunPlay())
	{
		return;
	}
	PassStateToLivingParts(bInstant);
	if (bBurntPartsChange)
	{
		ApplyBurntParts();
	}
	if (bInstant || M_Look == EWarsawPocketLook::Hungry)
	{
		return;
	}
	PlayBurst(M_Look == EWarsawPocketLook::Joined ? JoinedBurst : FallenBurst, WarsawPocketYardConstants::LookBurstTag);
}

int32 AWarsawPocketYard::GetWarsawState_Implementation() const
{
	return static_cast<int32>(M_Look);
}

void AWarsawPocketYard::SetFoodStage(const int32 Stage)
{
	const int32 NewStage = FMath::Clamp(Stage, 0, WarsawPocketYardConstants::MaxFoodStage);
	bM_IsFoodRequested = true;
	if (M_FoodStage == NewStage)
	{
		return;
	}
	M_FoodStage = NewStage;
	constexpr bool bInstant = false;
	ApplyLook(bInstant);
}

void AWarsawPocketYard::SetFoodShare(const float Share)
{
	const float FullShare = FMath::Clamp(Share, 0.f, 1.f);
	SetFoodStage(FMath::CeilToInt32(FullShare * WarsawPocketYardConstants::MaxFoodStage));
}

void AWarsawPocketYard::SetDigStage(const int32 Stage, const bool bInstant)
{
	const int32 NewStage = FMath::Clamp(Stage, 0, WarsawPocketYardConstants::MaxDigStage);
	bM_IsDigRequested = true;
	if (M_DigStage == NewStage)
	{
		return;
	}
	const bool bIsDigging = NewStage > M_DigStage;
	M_DigStage = NewStage;
	ApplyLook(bInstant);
	if (bInstant || not bIsDigging || not HasActorBegunPlay())
	{
		return;
	}
	PlayBurst(DigBurst, WarsawPocketYardConstants::DigPointTag);
}

TArray<FTransform> AWarsawPocketYard::GetPoints(const FName PointTag) const
{
	TArray<const USceneComponent*> Points;
	const TInlineComponentArray<USceneComponent*> Components(this);
	for (const USceneComponent* const Component : Components)
	{
		if (Component->ComponentHasTag(PointTag))
		{
			Points.Add(Component);
		}
	}
	Points.Sort([](const USceneComponent& Left, const USceneComponent& Right)
	{
		return Left.GetName() < Right.GetName();
	});
	TArray<FTransform> Transforms;
	for (const USceneComponent* const Point : Points)
	{
		Transforms.Add(Point->GetComponentTransform());
	}
	return Transforms;
}

bool AWarsawPocketYard::GetShouldShow(const USceneComponent& Component) const
{
	using namespace WarsawPocketYardConstants;
	bool bNamesLook = false;
	bool bNamesCurrentLook = false;
	for (int32 LookIndex = 0; LookIndex < UE_ARRAY_COUNT(LookTags); ++LookIndex)
	{
		if (Component.ComponentHasTag(LookTags[LookIndex]))
		{
			bNamesLook = true;
			bNamesCurrentLook |= LookIndex == static_cast<int32>(M_Look);
		}
	}
	if (bNamesLook && not bNamesCurrentLook)
	{
		return false;
	}
	for (int32 FoodIndex = 0; FoodIndex < UE_ARRAY_COUNT(FoodTags); ++FoodIndex)
	{
		if (Component.ComponentHasTag(FoodTags[FoodIndex]) && (FoodIndex >= M_FoodStage || M_Look == EWarsawPocketLook::Fallen))
		{
			return false;
		}
	}
	bool bNamesDig = false;
	for (const FName& DigTag : DigTags)
	{
		bNamesDig |= Component.ComponentHasTag(DigTag);
	}
	return not bNamesDig || Component.ComponentHasTag(DigTags[FMath::Clamp(M_DigStage, 0, MaxDigStage)]);
}

void AWarsawPocketYard::ApplyLook(const bool bInstant) const
{
	const TInlineComponentArray<USceneComponent*> Components(this);
	for (USceneComponent* const Component : Components)
	{
		ApplyLookToComponent(Component, GetShouldShow(*Component), bInstant);
	}
}

void AWarsawPocketYard::ApplyLookToComponent(USceneComponent* Component, const bool bShow, const bool bInstant) const
{
	using namespace WarsawPocketYardConstants;
	if (UAudioComponent* const Sound = Cast<UAudioComponent>(Component))
	{
		if (not HasActorBegunPlay() && not IsActorBeginningPlay())
		{
			return;
		}
		if (bShow && not Sound->IsPlaying())
		{
			Sound->FadeIn(SoundFadeSeconds, FullVolume);
		}
		if (not bShow && Sound->IsPlaying())
		{
			Sound->FadeOut(bInstant ? 0.f : SoundFadeSeconds, SilentVolume);
		}
		return;
	}
	if (UNiagaraComponent* const Effect = Cast<UNiagaraComponent>(Component))
	{
		if (bShow)
		{
			Effect->SetVisibility(true);
			Effect->Activate();
			return;
		}
		if (bInstant)
		{
			Effect->SetVisibility(false);
			Effect->DeactivateImmediate();
			return;
		}
		Effect->Deactivate();
		return;
	}
	if (ULightComponent* const Light = Cast<ULightComponent>(Component))
	{
		Light->SetVisibility(bShow);
		return;
	}
	if (UDecalComponent* const Scorch = Cast<UDecalComponent>(Component))
	{
		Scorch->SetVisibility(bShow);
		return;
	}
	UMeshComponent* const Mesh = Cast<UMeshComponent>(Component);
	if (not IsValid(Mesh))
	{
		return;
	}
	Mesh->SetVisibility(bShow);
	if (Mesh->ComponentHasTag(SolidTag))
	{
		Mesh->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
}

TArray<AActor*> AWarsawPocketYard::GetParts() const
{
	TArray<AActor*> Parts;
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || PartsTag.IsNone())
	{
		return Parts;
	}
	for (TActorIterator<AActor> ActorIterator(World); ActorIterator; ++ActorIterator)
	{
		if (IsValid(*ActorIterator) && ActorIterator->ActorHasTag(PartsTag))
		{
			Parts.Add(*ActorIterator);
		}
	}
	return Parts;
}

void AWarsawPocketYard::PassStateToLivingParts(const bool bInstant) const
{
	for (AActor* const Part : GetParts())
	{
		// The yard itself may carry the tag, so that its own fixed meshes burn too.
		if (Part != this && Part->Implements<UWarsawStateful>())
		{
			IWarsawStateful::Execute_SetWarsawState(Part, GetWarsawState_Implementation(), bInstant);
		}
	}
}

void AWarsawPocketYard::ApplyBurntParts() const
{
	const bool bBurnt = M_Look == EWarsawPocketLook::Fallen;
	for (AActor* const Part : GetParts())
	{
		// A living part shows its own burnt look and uses the custom primitive data for something else.
		if (Part != this && Part->Implements<UWarsawStateful>())
		{
			continue;
		}
		const TInlineComponentArray<UMeshComponent*> Meshes(Part);
		for (UMeshComponent* const Mesh : Meshes)
		{
			ApplyBurntMesh(*Mesh, bBurnt);
		}
	}
}

void AWarsawPocketYard::ApplyBurntMesh(UMeshComponent& Mesh, const bool bBurnt) const
{
	// Zero means "not set" in the material, which is the unburnt look.
	const FLinearColor Data = bBurnt ? BurntWallTintAndSoot : FLinearColor(0.f, 0.f, 0.f, 0.f);
	Mesh.SetCustomPrimitiveDataVector4(WarsawPocketYardConstants::TintAndSootDataIndex, FVector4(Data.R, Data.G, Data.B, Data.A));
	for (int32 SlotIndex = 0; SlotIndex < Mesh.GetNumMaterials(); ++SlotIndex)
	{
		UMaterialInterface* const Current = Mesh.GetMaterial(SlotIndex);
		for (const TPair<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInterface>>& Pair : BurntMaterials)
		{
			UMaterialInterface* const From = bBurnt ? Pair.Key : Pair.Value;
			UMaterialInterface* const To = bBurnt ? Pair.Value : Pair.Key;
			if (IsValid(To) && Current == From)
			{
				Mesh.SetMaterial(SlotIndex, To);
				break;
			}
		}
	}
}

void AWarsawPocketYard::PlayBurst(const FWarsawPocketBurst& Burst, const FName PointTag) const
{
	using namespace WarsawPocketYardConstants;
	const TArray<FTransform> Points = GetPoints(PointTag);
	if (IsValid(Burst.Effect))
	{
		for (const FTransform& Point : Points)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Burst.Effect, Point.GetLocation(), FRotator::ZeroRotator,
			                                               FVector(Burst.EffectScale));
		}
	}
	if (not IsValid(Burst.Sound))
	{
		return;
	}
	const FVector SoundLocation = Points.IsEmpty() ? GetActorLocation() : Points[0].GetLocation();
	UGameplayStatics::PlaySoundAtLocation(this, Burst.Sound, SoundLocation, FRotator::ZeroRotator, FullVolume, BurstPitch,
	                                      BurstStartTime, Burst.SoundAttenuation, Burst.SoundConcurrency);
}
