// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Environment/Net/RTSNetWorldPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "TimerManager.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceDepletion/ResourceDepletionComponent.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/ResourcePickup.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

void UResourceComponent::NetNoteAmount()
{
	AActor* const Owner = GetOwner();
	UWorld* const World = GetWorld();
	if (not IsValid(Owner) || not World || not FRTSNetMapIds::Find(*Owner))
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	auto& Timers = World->GetTimerManager();
	if (Now < M_NetNextAmount && TotalAmount > 0)
	{
		if (not Timers.IsTimerActive(M_NetAmountTimer))
		{
			Timers.SetTimer(M_NetAmountTimer, this, &UResourceComponent::NetNoteAmount, float(M_NetNextAmount - Now), false);
		}
		return;
	}
	Timers.ClearTimer(M_NetAmountTimer);
	constexpr double Interval = 1.;
	M_NetNextAmount = Now + Interval;
	const int32 Fraction = FMath::RoundToInt(GetFractionLeft() * MAX_uint8);
	const uint8 Amount[] = {uint8(FMath::Clamp(Fraction, TotalAmount > 0 ? 1 : 0, int32(MAX_uint8)))};
	FRTSNetEventNotes::NoteObjectState(*Owner, uint8(ERTSNetFacet::Amount), Amount);
}

void UResourceComponent::NetCopy_SetFractionLeft(const float Fraction)
{
	const int32 Shown = FMath::RoundToInt32(M_OriginalTotalAmount * FMath::Clamp(Fraction, 0.f, 1.f));
	// Rounding must not make a resource look empty that the host still harvests.
	TotalAmount = Fraction > 0.f ? FMath::Max(Shown, 1) : 0;
}

void UResourceDepletionComponent::NetCopy_Amount(const uint8 Amount)
{
	if (bM_HasCollapsedStump || not EnsureInitialised())
	{
		return;
	}
	const uint8 State[] = {Amount};
	RTSWorldEvent::Report(*GetOwner(), ERTSNetFacet::Amount, State);
	ApplyHarvestedShare(1.f - float(Amount) / MAX_uint8, true);
	const bool bEmptiedDuringMatch = Amount == 0 && M_InstalledAmount.IsSet();
	M_InstalledAmount = Amount;
	if (Amount != 0)
	{
		return;
	}
	auto* const Resource = Cast<ACPPResourceMaster>(GetOwner());
	if (bEmptiedDuringMatch && IsValid(Resource))
	{
		// The crash and its dust sit in the Blueprint's empty event, so take the same way as the host.
		Resource->OnResourceStorageEmpty();
		FRTSNetCues::ProofSome(Resource, TEXT("field_empty"));
		return;
	}
	if (not TryHandleEmptyInsteadOfBlueprint())
	{
		CollapseStandingChunkMeshes();
	}
}

bool RTSNetWorldPlayers::HoldRemovedPickup(AActor& Actor, const uint32 Id)
{
	auto* const Pickup = Cast<AResourcePickup>(&Actor);
	return IsValid(Pickup) && Pickup->NetCopy_HoldPickup(Id);
}

bool AResourcePickup::NetCopy_HoldPickup(const uint32 Id)
{
	if (bM_HasBeenCollected || not FRTSNetRole::GetIsConnectedClient(*this) || not FRTSNetHostEvents::Enabled(GetWorld()))
	{
		return false;
	}
	auto* const Ledger = FRTSNetDeathLedger::Get(GetWorld());
	if (not Ledger || Id == 0)
	{
		return false;
	}
	M_NetRemovedId = Id;
	const FRTSNetAddress Address{Id, ERTSNetAddressKind::Runtime};
	Ledger->Departed.Add(FRTSNetDeparture{Address, 0, 0, this});
	FRTSNetDeathLedger::Hide(*this);
	FRTSNetEvent Pickup;
	Pickup.Type = ERTSNetEventType::OneShot;
	Pickup.Body[0] = uint8(ERTSNetOneShot::PickupTaken);
	constexpr float MillisecondsPerSecond = 1000.f;
	SetLifeSpan(Pickup.LifetimeMs() / MillisecondsPerSecond);
	return true;
}

void AResourcePickup::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (M_NetRemovedId != 0)
	{
		if (auto* const Ledger = FRTSNetDeathLedger::Get(GetWorld()))
		{
			const FRTSNetAddress Address{M_NetRemovedId, ERTSNetAddressKind::Runtime};
			Ledger->Departed.RemoveAllSwap([Address](const FRTSNetDeparture& Entry)
			{
				return Entry.Address.Key() == Address.Key();
			});
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AResourcePickup::NetCopy_Pickup(const uint8 Player)
{
	if (not FRTSPlayerStates::IsLocalPlayer(this, Player))
	{
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		if (bM_HasBeenCollected)
		{
			return;
		}
		bM_HasBeenCollected = true;
	}
	PlayPickupSoundAtActorLocation();
	SpawnPickupNiagaraAtActorLocation();
	ShowVerticalResourceGainText();
}
