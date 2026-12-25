// Copyright (C) Bas Blokzijl - All rights reserved.


#include "CaptureActor.h"

#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/RTSProgressBarType.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/WorldSubSystem/RTSTimedProgressBarWorldSubsystem.h"

ACaptureActor::ACaptureActor(const FObjectInitializer& ObjectInitializer)
	: ADestructableEnvActor(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;

	M_CurrentCapturingPlayer = INDEX_NONE;
}

void ACaptureActor::BeginPlay()
{
	Super::BeginPlay();

	M_CurrentCapturingPlayer = INDEX_NONE;

	BeginPlay_ResolveHealthComponent();
	BeginPlay_ApplyCapturableHealthBarCustomization();
}

void ACaptureActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CaptureTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void ACaptureActor::OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing)
{
	BP_OnCaptureActorHealthChanged(PercentageLeft, bIsHealing);
}

void ACaptureActor::BeginPlay_ResolveHealthComponent()
{
	M_HealthComponent = FindComponentByClass<UHealthComponent>();
}

void ACaptureActor::BeginPlay_ApplyCapturableHealthBarCustomization()
{
	if (not CaptureHealthBarOverrideSettings.bOverrideHealthBarCustomizationWhenCapturable)
	{
		return;
	}

	if (not GetIsValidHealthComponent())
	{
		return;
	}

	TWeakObjectPtr<ACaptureActor> WeakThis(this);
	auto HpLambda = [WeakThis](UHealthComponent* HpCompInitialized) -> void
	{
		if (not WeakThis.IsValid() || not IsValid(HpCompInitialized))
		{
			return;
		}
		HpCompInitialized->ChangeCustomizationSettings(
			WeakThis->CaptureHealthBarOverrideSettings.CapturableHealthBarCustomization);
	};

	M_HealthComponent->M_HealthBarWidgetCallbacks.CallbackOnHealthBarReady(HpLambda, WeakThis);
}

bool ACaptureActor::GetIsValidHealthComponent() const
{
	if (IsValid(M_HealthComponent))
	{
		return true;
	}


	// No error report; not all support a hp comp.
	return false;
}

void ACaptureActor::SetupCaptureLocations(UMeshComponent* MeshComp, const FName SocketNameContaining)
{
	M_CaptureLocationsRelativeToWorldLocation.Empty();

	if (not IsValid(MeshComp))
	{
		return;
	}

	TArray<FName> SocketNames = MeshComp->GetAllSocketNames();

	if (SocketNames.Num() == 0)
	{
		return;
	}

	const FString FilterString = SocketNameContaining.ToString();
	const bool bHasFilter = not FilterString.IsEmpty();

	const FVector ActorLocation = GetActorLocation();

	for (const FName& SocketName : SocketNames)
	{
		if (bHasFilter)
		{
			const FString SocketString = SocketName.ToString();
			if (not SocketString.Contains(FilterString))
			{
				continue;
			}
		}

		const FVector SocketWorldLocation = MeshComp->GetSocketLocation(SocketName);
		const FVector RelativeLocation = SocketWorldLocation - ActorLocation;
		M_CaptureLocationsRelativeToWorldLocation.Add(RelativeLocation);
	}
}

int32 ACaptureActor::GetCaptureUnitAmountNeeded() const
{
	return CaptureSettings.AmountCaptureUnitsNeeded;
}

int32 ACaptureActor::GetCapturingPlayer(float& OutSecondsLeft) const
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || M_CurrentCapturingPlayer == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	OutSecondsLeft = FMath::Max(World->GetTimerManager().GetTimerRemaining(M_CaptureTimerHandle), 0.f);
	return M_CurrentCapturingPlayer;
}

void ACaptureActor::OnCaptureByPlayer(const int32 Player)
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	// A client starts no capture: the capture and its result come from the host.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}

	World->GetTimerManager().ClearTimer(M_CaptureTimerHandle);

	M_CurrentCapturingPlayer = Player;
	if (FRTSPlayers::HasMatchRoles() && M_NetBarId != INDEX_NONE)
	{
		if (auto* const BarPool = World->GetSubsystem<URTSTimedProgressBarWorldSubsystem>())
		{
			BarPool->ForceProgressBarDormant(M_NetBarId);
		}
		M_NetBarId = INDEX_NONE;
	}

	const float CaptureDurationSeconds = CaptureSettings.CaptureDuration;
	if (CaptureDurationSeconds <= 0.f)
	{
		OnCaptureProgressComplete();
		return;
	}

	if (RTSPlayerOneUI::ShowsProgressOf(this, Player))
	{
		StartCaptureProgressBarForCaptureActor(*this);
	}

	TWeakObjectPtr<ACaptureActor> WeakThis(this);
	World->GetTimerManager().SetTimer(
		M_CaptureTimerHandle,
		[WeakThis]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->OnCaptureProgressComplete();
		},
		CaptureDurationSeconds,
		false);
}

FVector ACaptureActor::GetCaptureLocationClosestTo(const FVector& FromLocation)
{
	if (M_CaptureLocationsRelativeToWorldLocation.Num() == 0)
	{
		return GetActorLocation();
	}

	const FVector ActorLocation = GetActorLocation();

	FVector BestWorldLocation = ActorLocation + M_CaptureLocationsRelativeToWorldLocation[0];
	float BestDistanceSq = FVector::DistSquared(FromLocation, BestWorldLocation);

	const int32 NumLocations = M_CaptureLocationsRelativeToWorldLocation.Num();
	for (int32 Index = 1; Index < NumLocations; ++Index)
	{
		const FVector CandidateWorldLocation = ActorLocation + M_CaptureLocationsRelativeToWorldLocation[Index];
		const float CandidateDistanceSq = FVector::DistSquared(FromLocation, CandidateWorldLocation);
		if (CandidateDistanceSq >= BestDistanceSq)
		{
			continue;
		}

		BestDistanceSq = CandidateDistanceSq;
		BestWorldLocation = CandidateWorldLocation;
	}

	return BestWorldLocation;
}

void ACaptureActor::OnCaptureProgressComplete()
{
	UWorld* World = GetWorld();
	if (World != nullptr)
	{
		World->GetTimerManager().ClearTimer(M_CaptureTimerHandle);
	}

	const int32 CompletedPlayer = M_CurrentCapturingPlayer;
	M_CurrentCapturingPlayer = INDEX_NONE;

	if (CompletedPlayer == INDEX_NONE)
	{
		return;
	}

	bM_WasCaptured = true;
	CapturedByPlayer_SpawnAndApplyBehaviours(CompletedPlayer);
}

void ACaptureActor::CapturedByPlayer_SpawnAndApplyBehaviours(const int32 Player)
{
	UWorld* const World = GetWorld();
	if (BehavioursForSpawnedOnCapture.IsEmpty() || World == nullptr)
	{
		BP_OnCapturedByPlayer(Player);
		return;
	}
	// The Blueprint spawns the replacement (and destroys this actor), so listen for what appears during the call.
	TArray<TWeakObjectPtr<AActor>> SpawnedActors;
	const FDelegateHandle SpawnHandle = World->AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateLambda([&SpawnedActors](AActor* SpawnedActor)
		{
			SpawnedActors.Add(SpawnedActor);
		}));
	const TArray<TSubclassOf<UBehaviour>> Behaviours = BehavioursForSpawnedOnCapture;
	BP_OnCapturedByPlayer(Player);
	World->RemoveOnActorSpawnedHandler(SpawnHandle);
	for (const TWeakObjectPtr<AActor>& WeakActor : SpawnedActors)
	{
		AActor* const SpawnedActor = WeakActor.Get();
		UBehaviourComp* const BehaviourComp = IsValid(SpawnedActor)
			                                      ? SpawnedActor->FindComponentByClass<UBehaviourComp>()
			                                      : nullptr;
		if (not IsValid(BehaviourComp))
		{
			continue;
		}
		for (const TSubclassOf<UBehaviour>& Behaviour : Behaviours)
		{
			if (Behaviour)
			{
				BehaviourComp->AddBehaviour(Behaviour);
			}
		}
	}
}

void ACaptureActor::StartCaptureProgressBarForCaptureActor(ACaptureActor& CaptureActor) const
{
	const float CaptureDurationSeconds = CaptureActor.CaptureSettings.CaptureDuration;
	if (CaptureDurationSeconds <= 0.f)
	{
		return;
	}

	UWorld* World = CaptureActor.GetWorld();
	if (World == nullptr)
	{
		return;
	}

	URTSTimedProgressBarWorldSubsystem* ProgressSubsystem =
		World->GetSubsystem<URTSTimedProgressBarWorldSubsystem>();
	if (ProgressSubsystem == nullptr)
	{
		return;
	}

	USceneComponent* AnchorComponent = CaptureActor.GetRootComponent();
	if (not IsValid(AnchorComponent))
	{
		return;
	}

	const FString DescriptionText = CaptureActor.CaptureProgressText.ToString();
	const FVector AttachOffset = FVector::ZeroVector;
	constexpr float RatioStart = 0.f;
	constexpr bool bUsePercentageText = true;
	constexpr bool bUseDescriptionText = true;
	const float ProgressBarScale = CaptureActor.CaptureSettings.CaptureProgressBarScale;
	const ERTSProgressBarType BarType = ERTSProgressBarType{};

	const int32 CaptureBarId = ProgressSubsystem->ActivateTimedProgressBarAnchored(
		AnchorComponent,
		AttachOffset,
		RatioStart,
		CaptureDurationSeconds,
		bUsePercentageText,
		BarType,
		bUseDescriptionText,
		DescriptionText,
		ProgressBarScale);
	if (FRTSPlayers::HasMatchRoles())
	{
		CaptureActor.M_NetBarId = CaptureBarId;
	}
}
