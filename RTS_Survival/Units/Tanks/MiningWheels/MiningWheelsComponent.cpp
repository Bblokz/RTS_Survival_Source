// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Tanks/MiningWheels/MiningWheelsComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSMiningWheels, Log, All);

namespace MiningWheelsStatics
{
	// Bone of the gear at the cutting point.
	const FName CuttingBone(TEXT("Spark"));
}

UMiningWheelsComponent::UMiningWheelsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

const UMiningWheelsComponent* UMiningWheelsComponent::GetWheelsOf(const AActor* Actor)
{
	return IsValid(Actor) ? Actor->FindComponentByClass<UMiningWheelsComponent>() : nullptr;
}

void UMiningWheelsComponent::ExtendBreachBox(FBox& InOutLocalHullBox) const
{
	if (not InOutLocalHullBox.IsValid)
	{
		return;
	}
	InOutLocalHullBox.Max.X = FMath::Max(InOutLocalHullBox.Max.X, M_WheelBoxCenter.X + M_WheelBoxExtent.X);
}

void UMiningWheelsComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_InitReferences();
	UWorld* World = GetWorld();
	if (not GetIsValidTank() || not GetIsValidHarvester() || not GetIsValidGear() || not IsValid(World))
	{
		return;
	}
	PlayGear(M_IdleAnimation, true, 1.f);
	M_HarvestAnimationHandle = M_Harvester->OnHarvestAnimation.AddUObject(
		this, &UMiningWheelsComponent::OnHarvestAnimation);
	BeginPlay_SetUpMiningNextTick();
	World->GetTimerManager().SetTimer(
		M_CheckTimer, this, &UMiningWheelsComponent::CheckWheels, M_CheckIntervalSeconds, true);
}

void UMiningWheelsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseWallsLeftBehind({});
	if (M_Harvester.IsValid())
	{
		M_Harvester->OnHarvestAnimation.Remove(M_HarvestAnimationHandle);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckTimer);
		World->GetTimerManager().ClearTimer(M_MineFinishedTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UMiningWheelsComponent::BeginPlay_InitReferences()
{
	M_Tank = Cast<ATankMaster>(GetOwner());
	if (not M_Tank.IsValid())
	{
		return;
	}
	M_Harvester = M_Tank->FindComponentByClass<UHarvester>();
	TInlineComponentArray<UMeshComponent*> Meshes(M_Tank.Get());
	for (UMeshComponent* const Mesh : Meshes)
	{
		if (Mesh->GetFName() == M_GearComponentName)
		{
			M_Gear = Cast<USkeletalMeshComponent>(Mesh);
		}
		if (Mesh->GetFName() == M_CargoComponentName)
		{
			M_Cargo = Cast<UStaticMeshComponent>(Mesh);
		}
	}
}

void UMiningWheelsComponent::BeginPlay_SetUpMiningNextTick()
{
	// The harvester needs the tank's AI controller and the command card, which are ready after BeginPlay.
	const TWeakObjectPtr<UMiningWheelsComponent> WeakThis(this);
	GetWorld()->GetTimerManager().SetTimerForNextTick([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->SetUpMining();
		}
	});
}

void UMiningWheelsComponent::SetUpMining()
{
	if (not GetIsValidTank() || not GetIsValidHarvester())
	{
		return;
	}
	// A fighting tank that can mine: it never drives off to a field on its own and the AI may send it to fight.
	M_Harvester->SetIsCombatUnit(true);
	constexpr bool bUseExactCargoCapacity = false;
	M_Harvester->SetupHarvester({ERTSResourceType::Resource_Radixite},
	                            {{ERTSResourceType::Resource_Radixite, M_RadixiteCargo}}, M_ResourceAcceptanceRadius,
	                            M_Tank->GetTankMesh(), M_StrikeDistance, bUseExactCargoCapacity);
	if (not M_Tank->HasAbility(EAbilityID::IdHarvestResource)
		&& not M_Tank->AddAbility(EAbilityID::IdHarvestResource, M_HarvestAbilityIndex))
	{
		RTSFunctionLibrary::ReportError("No room for the harvest order on the command card of " + M_Tank->GetName());
	}
}

void UMiningWheelsComponent::OnHarvestAnimation(const bool bIsPlaying)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not GetIsValidHarvester())
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_MineFinishedTimer);
	bM_IsMining = bIsPlaying && IsValid(M_MineAnimation);
	bM_IsGrinding = false;
	SetCuttingEffectActive(bM_IsMining);
	if (not bM_IsMining)
	{
		PlayGear(M_IdleAnimation, true, 1.f);
		return;
	}
	const float PlayRate = FMath::Max(M_Harvester->GetHarvestAnimationPlayRate(), UE_KINDA_SMALL_NUMBER);
	PlayGear(M_MineAnimation, false, PlayRate);
	World->GetTimerManager().SetTimer(M_MineFinishedTimer, this, &UMiningWheelsComponent::OnMineAnimationFinished,
	                                  M_MineAnimation->GetPlayLength() / PlayRate, false);
}

void UMiningWheelsComponent::OnMineAnimationFinished()
{
	bM_IsMining = false;
	SetCuttingEffectActive(false);
	PlayGear(M_IdleAnimation, true, 1.f);
	if (GetIsValidHarvester())
	{
		M_Harvester->OnHarvestAnimationFinished();
	}
}

void UMiningWheelsComponent::CheckWheels()
{
	if (not GetIsValidTank() || not M_Tank->IsUnitAlive())
	{
		ReleaseWallsLeftBehind({});
		return;
	}
	UpdateCargoLook();
	// A client only shows the load; everything the wheels cut is the server's.
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	UpdateGrindLook(GrindWhatTheWheelsTouch());
}

bool UMiningWheelsComponent::GrindWhatTheWheelsTouch()
{
	const FTransform TankTransform = M_Tank->GetActorTransform();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(MiningWheels), false, M_Tank.Get());
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, TankTransform.TransformPosition(M_WheelBoxCenter),
	                                     TankTransform.GetRotation(),
	                                     FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
	                                     FCollisionShape::MakeBox(M_WheelBoxExtent), Query);
	// One actor can be found by several components; damage can destroy actors, so collect first.
	TSet<TWeakObjectPtr<AActor>> Touched;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		Touched.Add(Overlap.GetActor());
	}
	TSet<TWeakObjectPtr<UWallTankBreachComponent>> WallsNow;
	bool bCutSomething = false;
	for (const TWeakObjectPtr<AActor>& Actor : Touched)
	{
		if (Actor.IsValid())
		{
			bCutSomething |= TryCutWall(*Actor, WallsNow) || GrindActor(*Actor);
		}
	}
	ReleaseWallsLeftBehind(WallsNow);
	M_WallsInContact = MoveTemp(WallsNow);
	return bCutSomething;
}

bool UMiningWheelsComponent::TryCutWall(AActor& Actor, TSet<TWeakObjectPtr<UWallTankBreachComponent>>& InOutWallsNow)
{
	UWallTankBreachComponent* const Wall = Actor.FindComponentByClass<UWallTankBreachComponent>();
	if (not IsValid(Wall) || not Wall->SetWheelsInContact(*M_Tank, true))
	{
		return false;
	}
	InOutWallsNow.Add(Wall);
	return true;
}

void UMiningWheelsComponent::ReleaseWallsLeftBehind(const TSet<TWeakObjectPtr<UWallTankBreachComponent>>& WallsNow)
{
	for (const TWeakObjectPtr<UWallTankBreachComponent>& Wall : M_WallsInContact)
	{
		if (Wall.IsValid() && M_Tank.IsValid() && not WallsNow.Contains(Wall))
		{
			Wall->SetWheelsInContact(*M_Tank, false);
		}
	}
	M_WallsInContact.Reset();
}

bool UMiningWheelsComponent::GrindActor(AActor& Actor)
{
	const URTSComponent* const TankRTS = M_Tank->GetRTSComponent();
	if (not IsValid(TankRTS) || not FRTSPlayers::IsActorHostileToPlayer(&Actor, TankRTS->GetOwningPlayer()))
	{
		return false;
	}
	if (Actor.IsA<ASquadUnit>())
	{
		return DamageActor(Actor, M_SoldierDamagePerSecond);
	}
	if (Actor.IsA<ABuildingExpansion>())
	{
		return DamageActor(Actor, M_StructureDamagePerSecond);
	}
	return false;
}

bool UMiningWheelsComponent::DamageActor(AActor& Actor, const float DamagePerSecond)
{
	if (not RTSFunctionLibrary::RTSIsValid(&Actor) || DamagePerSecond <= 0.f)
	{
		return false;
	}
	const float Damage = DamagePerSecond * M_CheckIntervalSeconds;
	FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	Actor.TakeDamage(Damage, DamageEvent, M_Tank->GetInstigatorController(), M_Tank.Get());
	M_TotalGrindDamage += Damage;
	return true;
}

void UMiningWheelsComponent::UpdateGrindLook(const bool bCutSomething)
{
	// Mining plays its own clip, wheels included.
	if (bM_IsMining)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bCutSomething)
	{
		M_GrindUntilSeconds = Now + M_GrindLingerSeconds;
	}
	const bool bShouldGrind = Now < M_GrindUntilSeconds;
	if (bShouldGrind == bM_IsGrinding)
	{
		return;
	}
	bM_IsGrinding = bShouldGrind;
	SetCuttingEffectActive(bShouldGrind);
	PlayGear(bShouldGrind ? M_GrindAnimation : M_IdleAnimation, true, 1.f);
	UE_LOG(LogRTSMiningWheels, Verbose, TEXT("RTS_WHEELS %s grinding=%d total_damage=%.0f walls=%d"),
	       *M_Tank->GetName(), bShouldGrind, M_TotalGrindDamage, M_WallsInContact.Num());
}

void UMiningWheelsComponent::UpdateCargoLook()
{
	if (not M_Cargo.IsValid() || not M_Harvester.IsValid() || M_CargoStages.IsEmpty())
	{
		return;
	}
	constexpr float FullPercentage = 100.f;
	const int32 Percentage = M_Harvester->GetPercentageCapacityFilled(ERTSResourceType::Resource_Radixite);
	const int32 Stage = Percentage <= 0
		                    ? INDEX_NONE
		                    : FMath::Clamp(FMath::CeilToInt32(Percentage / FullPercentage * M_CargoStages.Num()) - 1, 0,
		                                   M_CargoStages.Num() - 1);
	const bool bIsFirstLook = M_Cargo->GetStaticMesh() != nullptr && M_ShownCargoStage == INDEX_NONE;
	if (Stage == M_ShownCargoStage && not bIsFirstLook)
	{
		return;
	}
	M_ShownCargoStage = Stage;
	M_Cargo->SetStaticMesh(Stage == INDEX_NONE ? nullptr : M_CargoStages[Stage].Get());
}

void UMiningWheelsComponent::PlayGear(UAnimSequence* Animation, const bool bLoop, const float PlayRate) const
{
	if (not GetIsValidGear() || not IsValid(Animation))
	{
		return;
	}
	M_Gear->PlayAnimation(Animation, bLoop);
	M_Gear->SetPlayRate(PlayRate);
}

void UMiningWheelsComponent::SetCuttingEffectActive(const bool bActive)
{
	if (M_CuttingEffectComponent.IsValid())
	{
		bActive ? M_CuttingEffectComponent->Activate() : M_CuttingEffectComponent->Deactivate();
		return;
	}
	if (not bActive || not IsValid(M_CuttingEffect) || not GetIsValidGear())
	{
		return;
	}
	constexpr bool bAutoDestroy = false;
	M_CuttingEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
		M_CuttingEffect, M_Gear.Get(), MiningWheelsStatics::CuttingBone, FVector::ZeroVector, FRotator::ZeroRotator,
		EAttachLocation::SnapToTarget, bAutoDestroy);
}

bool UMiningWheelsComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Tank", "GetIsValidTank", GetOwner());
	return false;
}

bool UMiningWheelsComponent::GetIsValidHarvester() const
{
	if (M_Harvester.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Harvester", "GetIsValidHarvester", GetOwner());
	return false;
}

bool UMiningWheelsComponent::GetIsValidGear() const
{
	if (M_Gear.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Gear", "GetIsValidGear", GetOwner());
	return false;
}
