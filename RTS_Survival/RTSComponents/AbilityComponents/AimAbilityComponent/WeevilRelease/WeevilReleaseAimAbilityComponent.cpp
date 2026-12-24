// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WeevilReleaseAimAbilityComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Units/WeevilCrawler/WeevilCrawler.h"

UWeevilReleaseAimAbilityComponent::UWeevilReleaseAimAbilityComponent()
	: UAimAbilityComponent()
{
	M_AimAbilitySettings.AimAbilityType = EAimAbilityType::WeevilRelease;
	M_AimAbilitySettings.AimAssistType = EPlayerAimAbilityTypes::LargeCrosshair;
	M_AimAbilitySettings.Cooldown = M_ReleaseSettings.SecondsBetweenReleases;
}

float UWeevilReleaseAimAbilityComponent::GetAimAbilityRadius() const
{
	return M_ReleaseSettings.AcquireRadius;
}

void UWeevilReleaseAimAbilityComponent::PostInitProperties()
{
	Super::PostInitProperties();
	M_TankMaster = Cast<ATankMaster>(GetOwner());
}

void UWeevilReleaseAimAbilityComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_CollectCarriedMeshes();
	if (not IsValid(M_ReleaseSettings.CrawlerClass))
	{
		RTSFunctionLibrary::ReportError("Weevil release on " + GetNameSafe(GetOwner()) + " has no crawler class.");
	}
}

void UWeevilReleaseAimAbilityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RebuildTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void UWeevilReleaseAimAbilityComponent::BeginPlay_CollectCarriedMeshes()
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	TInlineComponentArray<UStaticMeshComponent*> Meshes(Owner);
	for (const FName Wanted : M_ReleaseSettings.CarriedCrawlerComponents)
	{
		UStaticMeshComponent** Found = Meshes.FindByPredicate([Wanted](const UStaticMeshComponent* Mesh)
		{
			return IsValid(Mesh) && Mesh->GetFName() == Wanted;
		});
		if (Found == nullptr)
		{
			RTSFunctionLibrary::ReportError("Weevil release on " + GetNameSafe(Owner) + " misses component " +
				Wanted.ToString());
			continue;
		}
		M_CarriedMeshes.Add(*Found);
	}
}

int32 UWeevilReleaseAimAbilityComponent::GetCarriedCrawlers() const
{
	int32 Carried = 0;
	for (const TWeakObjectPtr<UStaticMeshComponent>& Mesh : M_CarriedMeshes)
	{
		Carried += Mesh.IsValid() && Mesh->IsVisible() ? 1 : 0;
	}
	return Carried;
}

UStaticMeshComponent* UWeevilReleaseAimAbilityComponent::GetNextCarriedMesh() const
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Mesh : M_CarriedMeshes)
	{
		if (Mesh.IsValid() && Mesh->IsVisible())
		{
			return Mesh.Get();
		}
	}
	return nullptr;
}

bool UWeevilReleaseAimAbilityComponent::GetUsesWeaponBehaviour() const
{
	return false;
}

bool UWeevilReleaseAimAbilityComponent::GetAbilityMaxRange(float& OutMaxRange) const
{
	OutMaxRange = M_ReleaseSettings.ReleaseRange;
	return OutMaxRange > 0.f;
}

void UWeevilReleaseAimAbilityComponent::ExecuteAbilityInRange(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (UStaticMeshComponent* Bay = GetNextCarriedMesh())
	{
		if (ReleaseCrawler(*Bay, TargetLocation))
		{
			Bay->SetVisibility(false);
			StartRebuildIfNeeded();
		}
	}
	UpdateCardCooldown();
	// Fire and forget: the crawler finds its own way, the tank is free for its next command.
	HandleBehaviourDurationFinished(true);
}

void UWeevilReleaseAimAbilityComponent::OnAbilityInRangeFinished()
{
	// No weapons were taken over, so there is nothing to give back.
}

bool UWeevilReleaseAimAbilityComponent::ReleaseCrawler(UStaticMeshComponent& Bay, const FVector& TargetLocation)
{
	UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	const URTSComponent* RTSComponent = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(World) || not IsValid(RTSComponent) || not IsValid(M_ReleaseSettings.CrawlerClass))
	{
		return false;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Bay scale kept: the T-26 mesh runs at 1.1, so the crawler does not shrink when it leaves the rack.
	AWeevilCrawler* Crawler = World->SpawnActor<AWeevilCrawler>(M_ReleaseSettings.CrawlerClass,
	                                                            Bay.GetComponentTransform(), Parameters);
	if (not IsValid(Crawler))
	{
		RTSFunctionLibrary::ReportError("Weevil release could not spawn a crawler for " + GetNameSafe(Owner));
		return false;
	}
	const uint8 OwningPlayer = RTSComponent->GetOwningPlayer();
	FVector Local = Owner->GetActorTransform().InverseTransformPosition(Bay.GetComponentLocation());
	Local.X = M_ReleaseSettings.RollOffLocalX;
	Local.Z = 0.f;
	Crawler->Release(OwningPlayer, FindHostileTargetNear(TargetLocation, OwningPlayer), TargetLocation,
	                 Owner->GetActorTransform().TransformPosition(Local));
	return true;
}

AActor* UWeevilReleaseAimAbilityComponent::FindHostileTargetNear(const FVector& Location,
                                                                 const uint8 OwningPlayer) const
{
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity,
	                                     FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects),
	                                     FCollisionShape::MakeSphere(M_ReleaseSettings.AcquireRadius));
	AActor* Nearest = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		// Vehicles and buildings only: a crawler is wasted on one soldier. Splash still hits infantry.
		if (not IsValid(Candidate) || Candidate->IsA<AWeevilCrawler>()
			|| not (Candidate->IsA<ATankMaster>() || Candidate->IsA<AHPActorObjectsMaster>()))
		{
			continue;
		}
		if (not FRTSPlayerCollision::IsHitDamageableByPlayer(Candidate, Overlap.GetComponent(), OwningPlayer))
		{
			continue;
		}
		const float Distance = FVector::DistSquared2D(Candidate->GetActorLocation(), Location);
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Candidate;
		}
	}
	return Nearest;
}

void UWeevilReleaseAimAbilityComponent::StartRebuildIfNeeded()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || World->GetTimerManager().IsTimerActive(M_RebuildTimerHandle)
		|| GetCarriedCrawlers() >= M_CarriedMeshes.Num())
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_RebuildTimerHandle, this,
	                                  &UWeevilReleaseAimAbilityComponent::OnCrawlerRebuilt,
	                                  M_ReleaseSettings.RebuildSeconds, false);
}

void UWeevilReleaseAimAbilityComponent::OnCrawlerRebuilt()
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Mesh : M_CarriedMeshes)
	{
		if (Mesh.IsValid() && not Mesh->IsVisible())
		{
			Mesh->SetVisibility(true);
			break;
		}
	}
	StartRebuildIfNeeded();
}

void UWeevilReleaseAimAbilityComponent::UpdateCardCooldown()
{
	int32 Cooldown = M_ReleaseSettings.SecondsBetweenReleases;
	const UWorld* World = GetWorld();
	if (GetCarriedCrawlers() == 0 && IsValid(World))
	{
		Cooldown = FMath::CeilToInt32(World->GetTimerManager().GetTimerRemaining(M_RebuildTimerHandle));
	}
	M_AimAbilitySettings.Cooldown = FMath::Max(Cooldown, 1);
	// In range the card shows the aim entry, not the cancel one. The entry carries its own copy of the cooldown;
	// rewrite it before the base class starts the cooldown.
	ICommands* Commands = Cast<ICommands>(GetOwner());
	if (Commands != nullptr)
	{
		const FUnitAbilityEntry Entry = MakeAbilityEntry();
		Commands->SwapAbility(EAbilityID::IdAimAbility, Entry.CustomType, Entry);
	}
}

void UWeevilReleaseAimAbilityComponent::RequestMoveToLocation(const FVector& MoveToLocation)
{
	if (not GetIsValidTankMaster() || not M_TankMaster->GetIsValidAIController())
	{
		return;
	}
	const bool bHasNavCollision = M_TankMaster->GetIsValidRTSNavCollision();
	if (bHasNavCollision)
	{
		M_TankMaster->RTSNavCollision->EnableAffectNavmesh(false);
	}
	if (not M_TankMaster->GetAIController()->MoveToLocationWithGoalAcceptance(MoveToLocation) && bHasNavCollision)
	{
		M_TankMaster->RTSNavCollision->EnableAffectNavmesh(true);
	}
}

void UWeevilReleaseAimAbilityComponent::StopMovementForAbility()
{
	if (not GetIsValidTankMaster() || not M_TankMaster->GetIsValidAIController())
	{
		return;
	}
	M_TankMaster->GetAIController()->StopMovement();
	if (M_TankMaster->GetIsValidRTSNavCollision())
	{
		M_TankMaster->RTSNavCollision->EnableAffectNavmesh(true);
	}
}

bool UWeevilReleaseAimAbilityComponent::GetIsValidTankMaster() const
{
	if (not M_TankMaster.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this, "M_TankMaster", "UWeevilReleaseAimAbilityComponent::GetIsValidTankMaster", this);
		return false;
	}
	return true;
}
