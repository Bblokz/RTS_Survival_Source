// Copyright (C) Bas Blokzijl - All rights reserved.


#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/MatchEvents/RTSMatchEventSubsystem.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UGlobalAbility::UGlobalAbility()
{
}

UWorld* UGlobalAbility::GetWorld() const
{
	if (M_PlayerController.IsValid())
	{
		return M_PlayerController.Get()->GetWorld();
	}

	if (M_GlobalAbilitiesManager.IsValid())
	{
		return M_GlobalAbilitiesManager.Get()->GetWorld();
	}

	return Super::GetWorld();
}

void UGlobalAbility::InitGlobalAbility(const int32 OwningPlayer,
                                       TWeakObjectPtr<UGlobalAbilitiesManager> GlobalAbilitiesManager,
                                       ACPPController* PlayerController)
{
	M_OwningPlayer = OwningPlayer;
	M_GlobalAbilitiesManager = GlobalAbilitiesManager;
	M_PlayerController = PlayerController;
	(void)EnsureIsValidGlobalAbilityManager();
}

void UGlobalAbility::OnClickedAbilityButton()
{
	ActivateAbility();
}

void UGlobalAbility::CancelAbilityActivation()
{
	M_AbilityState = EGlobalAbilityState::NotActivated;
}

void UGlobalAbility::OnClickedAbilityLocation(const FVector& TargetLocation)
{
	if (not TryStartClickedExecution())
	{
		return;
	}
	BroadcastPlayerAbilityAimed(TargetLocation, TargetLocation);
	ExecuteAbilityAtLocation(TargetLocation);
	FinishClickedExecution();
}

void UGlobalAbility::OnClickedAbilityLine(const FVector& LineStart, const FVector& LineEnd)
{
	if (not TryStartClickedExecution())
	{
		return;
	}
	BroadcastPlayerAbilityAimed(LineStart, LineEnd);
	ExecuteAbilityAlongLine(LineStart, LineEnd);
	FinishClickedExecution();
}

bool UGlobalAbility::TryStartClickedExecution()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		CancelAbilityActivation();
		return false;
	}
	if (not EnsureIsValidGlobalAbilityManager())
	{
		return false;
	}
	if (IsBlocked())
	{
		CancelAbilityActivation();
		return false;
	}
	if (IsOwnedByPlayer() && not M_GlobalAbilitiesManager.Get()->TryPayForAbility(this))
	{
		CancelAbilityActivation();
		return false;
	}
	ResetAbilityEndedBroadcast();
	return true;
}

void UGlobalAbility::BroadcastPlayerAbilityAimed(const FVector& LineStart, const FVector& LineEnd)
{
	if (not IsOwnedByPlayer() || not M_GlobalAbilitiesManager.IsValid())
	{
		return;
	}
	M_GlobalAbilitiesManager->OnPlayerAbilityAimed.Broadcast(this, LineStart, LineEnd);
	URTSMatchEventSubsystem::ReportStrike(*M_GlobalAbilitiesManager, GetAbilityType(), GetOwningPlayer(), LineStart);
}

void UGlobalAbility::FinishClickedExecution()
{
	M_AbilityState = EGlobalAbilityState::NotActivated;
	if (EnsureIsValidGlobalAbilityManager())
	{
		M_GlobalAbilitiesManager.Get()->OnAbilityFinishedExecuting(this);
	}
}

void UGlobalAbility::ActivateAbility()
{
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld())) && not FRTSPlayers::HasMatchRoles())
	{
		CancelAbilityActivation();
		return;
	}
	if (M_AbilityState == EGlobalAbilityState::Activated)
	{
		// Already Active!
		return;
	}
	if (IsBlocked())
	{
		return;
	}
	M_AbilityState = EGlobalAbilityState::Activated;
	if (IsOwnedByPlayer() && EnsureIsValidPlayerController())
	{
		M_PlayerController.Get()->OnGlobaAbilityActivated(M_AimSettings, M_AbilitySoundSettings, this);
	}
}

void UGlobalAbility::ExecuteAbilityAtLocation(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		NetNoteCast(TargetLocation);
	}
	PlayExecutionLook(TargetLocation);
}

void UGlobalAbility::PlayExecutionLook(const FVector& TargetLocation)
{
	CreateMarker(TargetLocation);
	const bool bLocal = (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
		? FRTSPlayerStates::IsLocalPlayer(this, GetOwningPlayer()) : IsOwnedByPlayer();
	if (bLocal && EnsureIsValidPlayerController() && IsValid(M_AbilitySoundSettings.Sound2DOnExecute))
	{
		UPlayerAudioController* PlayerAudioController = M_PlayerController->GetPlayerAudioController();
		if (IsValid(PlayerAudioController))
		{
			PlayerAudioController->PlayCustomOneShot2DSound(M_AbilitySoundSettings.Sound2DOnExecute);
		}
	}
}

void UGlobalAbility::ExecuteAbilityAlongLine(const FVector& LineStart, const FVector& LineEnd)
{
	ExecuteAbilityAtLocation((LineStart + LineEnd) * 0.5f);
}

void UGlobalAbility::GetStripDropPoints(const FVector& LineStart, const FVector& LineEnd,
                                        TArray<FVector>& OutDropPoints) const
{
}

EGlobalAbility UGlobalAbility::GetAbilityType() const
{
	return M_AbilityType;
}

const FGLobalAbilityCostState& UGlobalAbility::GetAbilityCosts() const
{
	return M_AbilityCosts;
}

const FGlobalAbilityUISettings& UGlobalAbility::GetUISettings() const
{
	return M_UISettings;
}

int32 UGlobalAbility::GetOwningPlayer() const
{
	return M_OwningPlayer;
}

void UGlobalAbility::OnInit(AActor* WorldContextActor)
{
}

void UGlobalAbility::BeginDestroy()
{
	DestroyAllMarkers();
	UObject::BeginDestroy();
}

void UGlobalAbility::CreateMarker(const FVector& ExecuteLocation)
{
	if (not IsValid(M_AbilityMarker.MarkerEffect)
		|| (M_AbilityMarker.EffectTotalTime <= 0))
	{
		// not all abilities use markers.
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	// Spawns, plays once, and is explicitly removed by a per-marker timer so overlapping ability executions cannot orphan it.
	UNiagaraComponent* SpawnedMarkerEffect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		World,
		M_AbilityMarker.MarkerEffect,
		ExecuteLocation, // World Position
		FRotator::ZeroRotator, // World Rotation
		FVector(1.0f), // Scale
		false, // bAutoDestroy
		true // bAutoActivate
	);
	if (not IsValid(SpawnedMarkerEffect))
	{
		return;
	}

	M_SpawnedMarkerEffects.Add(SpawnedMarkerEffect);
	OnValidMarkerSpawned(SpawnedMarkerEffect);

	TWeakObjectPtr<UGlobalAbility> WeakThis(this);
	TWeakObjectPtr<UNiagaraComponent> WeakMarkerEffect(SpawnedMarkerEffect);
	FTimerDelegate TimerDelegate;
	TimerDelegate.BindLambda([WeakThis, WeakMarkerEffect]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}

		UGlobalAbility* StrongThis = WeakThis.Get();
		StrongThis->DestroyMarker(WeakMarkerEffect.Get());
	});

	FTimerHandle MarkerTimerHandle;
	World->GetTimerManager().SetTimer(MarkerTimerHandle, TimerDelegate, M_AbilityMarker.EffectTotalTime, false);
}

void UGlobalAbility::OnValidMarkerSpawned(UNiagaraComponent* MarkerEffect)
{
	if (not IsValid(MarkerEffect))
	{
		return;
	}

	MarkerEffect->SetColorParameter("MarkerColor", M_AbilityMarker.MarkerColor);
}

void UGlobalAbility::DestroyMarker(UNiagaraComponent* MarkerEffect)
{
	if (not IsValid(MarkerEffect))
	{
		RemoveTrackedMarker(MarkerEffect);
		return;
	}

	MarkerEffect->DestroyComponent();
	RemoveTrackedMarker(MarkerEffect);
}

void UGlobalAbility::DestroyAllMarkers()
{
	// Detach the batch before destruction callbacks can change the tracked markers.
	TArray<TObjectPtr<UNiagaraComponent>> MarkerEffectsToDestroy;
	Swap(MarkerEffectsToDestroy, M_SpawnedMarkerEffects);
	for (UNiagaraComponent* MarkerEffect : MarkerEffectsToDestroy)
	{
		if (not IsValid(MarkerEffect))
		{
			continue;
		}
		MarkerEffect->DestroyComponent();
	}
}

void UGlobalAbility::RemoveTrackedMarker(UNiagaraComponent* MarkerEffect)
{
	M_SpawnedMarkerEffects.RemoveAll([MarkerEffect](const TObjectPtr<UNiagaraComponent>& TrackedMarkerEffect)
	{
		return not IsValid(TrackedMarkerEffect) || TrackedMarkerEffect == MarkerEffect;
	});
}

bool UGlobalAbility::IsOwnedByPlayer() const
{
	return FRTSPlayers::IsHumanPlayer(M_OwningPlayer);
}

bool UGlobalAbility::GetIsValidGlobalAbilityManager() const
{
	return EnsureIsValidGlobalAbilityManager();
}

UGlobalAbilitiesManager* UGlobalAbility::GetGlobalAbilityManager() const
{
	return M_GlobalAbilitiesManager.Get();
}

void UGlobalAbility::BroadcastAbilityEnded()
{
	if (bM_HasBroadcastAbilityEnded)
	{
		return;
	}

	bM_HasBroadcastAbilityEnded = true;
	OnGlobalAbilityEnded.Broadcast(this);
}

void UGlobalAbility::ResetAbilityEndedBroadcast()
{
	bM_HasBroadcastAbilityEnded = false;
}

bool UGlobalAbility::EnsureIsValidGlobalAbilityManager() const
{
	if (not M_GlobalAbilitiesManager.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this,
			TEXT("M_GlobalAbilitiesManager"),
			TEXT("UGlobalAbility::EnsureIsValidGlobalAbilityManager"),
			this
		);
		return false;
	}
	return true;
}

bool UGlobalAbility::IsBlocked()
{
	// A mission-granted ability whose charges are used up stays blocked even if something still holds it.
	const bool bHasNoChargesLeft = M_RemainingCharges == 0;
	if (bHasNoChargesLeft || IsBlockedByRequirements() || IsBlockedByCooldown() || IsBlockedByCosts())
	{
		return true;
	}
	return false;
}

bool UGlobalAbility::IsBlockedByRequirements()
{
	if (not EnsureIsValidGlobalAbilityManager())
	{
		return true;
	}
	return not M_GlobalAbilitiesManager.Get()->QueryRequirementForAbility(this);
}

bool UGlobalAbility::IsBlockedByCosts()
{
	if (not IsOwnedByPlayer())
	{
		// Enemy controller does not use costs.
		return false;
	}
	if (not EnsureIsValidGlobalAbilityManager())
	{
		return true;
	}
	return not M_GlobalAbilitiesManager.Get()->QueryCostsForAbility(this);
}

bool UGlobalAbility::EnsureIsValidPlayerController() const
{
	if (M_PlayerController.IsValid())
	{
		return true;
	}
	if (M_GlobalAbilitiesManager.IsValid() && M_GlobalAbilitiesManager->GetIsAbilityPreviewManager())
	{
		// The commander screen's ability preview runs without an RTS player controller (no aim, no 2D feedback).
		return false;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_PlayerController"),
		TEXT("UGlobalAbility::EnsureIsValidPlayerController"),
		this
	);
	return false;
}

bool UGlobalAbility::IsBlockedByCooldown()
{
	return M_AbilityCosts.CoolDownRemaining > 0;
}

void UGlobalAbility::NetNoteCast(const FVector& Point, const TOptional<FVector> End, const uint8 Variant,
                                 const bool bAssured) const
{
	FRTSNetAbilityCast CastData;
	CastData.World = GetWorld();
	CastData.Point = Point;
	CastData.Ability = uint8(GetAbilityType());
	CastData.Player = uint8(GetOwningPlayer());
	CastData.LineEnd = End;
	CastData.CastId = Variant;
	CastData.bMustArrive = bAssured;
	FRTSNetEventNotes::NoteAbilityCast(CastData);
}

void UGlobalAbility::NetCopy_Marker(const FVector& Point, const uint8 Player)
{
	CreateMarker(Point);
	if (not FRTSPlayerStates::IsLocalPlayer(this, Player) || not IsValid(M_AbilitySoundSettings.Sound2DOnExecute))
	{
		return;
	}
	auto* Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	auto* Audio = Controller ? Controller->GetPlayerAudioController() : nullptr;
	if (IsValid(Audio))
	{
		Audio->PlayCustomOneShot2DSound(M_AbilitySoundSettings.Sound2DOnExecute);
	}
}
