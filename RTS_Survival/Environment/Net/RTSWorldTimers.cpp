// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSWorldTimers.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/SupplyPoints/SupplyTruckComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/WorldSubSystem/RTSTimedProgressBarWorldSubsystem.h"

namespace RTSWorldTimerPrivate
{
	constexpr int32 PlayerShift = 4;
	constexpr uint8 PlayerMask = 15;

	int32 ReadBar(const AActor& Actor, const FTimerHandle& Handle, const float Duration, const int32 Player,
	              const uint8 Kind, TArrayView<uint8> Out)
	{
		const auto& Timers = Actor.GetWorld()->GetTimerManager();
		const float Remaining = Timers.GetTimerRemaining(Handle);
		const bool bActive = Duration > 0 && Remaining > 0;
		return FRTSWorldTimers::Pack(Out, Kind, bActive ? uint8(Player) : 0,
		                             bActive ? 1.f - Remaining / Duration : 0.f,
		                             bActive && Timers.IsTimerActive(Handle) ? 1.f / Duration : 0.f);
	}

	ATankMaster* FindTruck(UWorld* World, const FVector& Point)
	{
		constexpr double MaxErrorCm = 500.;
		double Best = FMath::Square(MaxErrorCm);
		ATankMaster* Found = nullptr;
		for (TActorIterator<ATankMaster> It(World); It; ++It)
		{
			if (not It->IsUnitAlive())
			{
				continue;
			}
			const double Distance = FVector::DistSquared(It->GetActorLocation(), Point);
			if (Distance < Best && It->FindComponentByClass<USupplyTruckComponent>())
			{
				Best = Distance;
				Found = *It;
			}
		}
		return Found;
	}
}

int32 FRTSWorldTimers::Read(const AActor& Actor, const uint8 Field, TArrayView<uint8> Out)
{
	using namespace RTSWorldTimerPrivate;
	if (const auto* const Point = Cast<ASupplyPoint>(&Actor))
	{
		if (Point->M_CoopBay)
		{
			return 0;
		}
		const auto& State = Point->M_CaptureState;
		const uint8 Players = State.ProgressPlayer | (Point->M_NetCapturer << PlayerShift);
		return Pack(Out, Flag, Players, State.ShownProgress, Point->M_NetFlagRate);
	}
	if (const auto* const Target = Cast<ACaptureActor>(&Actor))
	{
		return ReadBar(Actor, Target->M_CaptureTimerHandle, Target->CaptureSettings.CaptureDuration,
		               Target->M_CurrentCapturingPlayer, Capture, Out);
	}
	if (const auto* const Object = Cast<AScavengeableObject>(&Actor))
	{
		return ReadBar(Actor, Object->M_ScavengeTimerHandle, Object->M_NetDuration,
		               Object->M_ScavengingPlayer, Scavenge, Out);
	}
	return 0;
}

void FRTSWorldTimers::Apply(AActor& Actor, const TConstArrayView<uint8> Bytes, const float Late)
{
	using namespace RTSWorldTimerPrivate;
	if (Bytes.Num() != Size || not FRTSNetRole::GetIsConnectedClient(Actor))
	{
		return;
	}
	const float Rate = int16(RTSWorldEvent::Read16(Bytes, 3)) / RateScale;
	const float Value = Predict(float(Bytes[2]) / MAX_uint8, Rate, Late);
	if (auto* const Point = Cast<ASupplyPoint>(&Actor))
	{
		Point->M_NetCapturer = Bytes[1] >> PlayerShift;
		Point->M_CaptureState.ProgressPlayer = Bytes[1] & PlayerMask;
		Point->M_CaptureState.Progress = Value;
		Point->M_CaptureState.ShownProgress = Value;
		Point->M_NetFlagRate = Rate;
		Point->ApplyFlagFaction();
		Point->ApplyShownFlagProgress();
		Point->UpdateCaptureProgressBar(Rate != 0 && Point->IsFriendlyCapture(Bytes[1] >> PlayerShift));
		Point->SetActorTickEnabled(Rate != 0);
		return;
	}
	const bool bShowsProgress = RTSPlayerOneUI::ShowsProgressOf(&Actor, Bytes[1]);
	if (auto* const Object = Cast<AScavengeableObject>(&Actor))
	{
		if (not Object->EnsureIsValidProgressBarWidget())
		{
			return;
		}
		if (Rate <= 0.f || not bShowsProgress)
		{
			Object->M_ProgressBarWidget->StopProgressBar();
			return;
		}
		Object->M_ProgressBarWidget->SyncProgressBar(1.f / Rate, Value / Rate, false);
		return;
	}
	auto* const Target = Cast<ACaptureActor>(&Actor);
	if (not Target)
	{
		return;
	}
	auto* const Pool = Actor.GetWorld()->GetSubsystem<URTSTimedProgressBarWorldSubsystem>();
	if (not Pool || not IsValid(Actor.GetRootComponent()))
	{
		return;
	}
	if (Target->M_NetBarId != INDEX_NONE)
	{
		Pool->ForceProgressBarDormant(Target->M_NetBarId);
		Target->M_NetBarId = INDEX_NONE;
	}
	if (bShowsProgress && Rate > 0.f && Value < 1.f)
	{
		Target->M_NetBarId = Pool->ActivateTimedProgressBarAnchored(Actor.GetRootComponent(), FVector::ZeroVector,
			Value, (1.f - Value) / Rate, true, ERTSProgressBarType::Default, true,
			Target->CaptureProgressText.ToString(), Target->CaptureSettings.CaptureProgressBarScale);
	}
}

void ASupplyPoint::NetCopy_Supply(const uint8 Stage, const FVector& TruckLocation, const float Late)
{
	const float Prepare = FMath::Max(0.f, SupplyPointSettings.SuppliesReadyTime - Late);
	const float Load = FMath::Max(0.f, SupplyPointSettings.TruckLoadingTime - Late);
	StopProgressBar();
	if (Stage == 0)
	{
		BP_OnSuppliesPreparing(Prepare);
		OnSuppliesPreparingNative.Broadcast(Prepare);
		StartProgressBar(Prepare, NSLOCTEXT("SupplyPoint", "PreparingSupplies", "Supplies"));
		return;
	}
	if (Stage == 1)
	{
		BP_OnSuppliesReady();
		OnSuppliesReadyNative.Broadcast();
		return;
	}
	if (Stage == 2)
	{
		ATankMaster* const Truck = RTSWorldTimerPrivate::FindTruck(GetWorld(), TruckLocation);
		if (not IsValid(Truck))
		{
			return;
		}
		BP_OnTruckLoadingStarted(Truck, Load, SupplyPointSettings.SuppliesPerTrip);
		OnTruckLoadingStartedNative.Broadcast(Truck, Load, SupplyPointSettings.SuppliesPerTrip);
		StartProgressBar(Load, NSLOCTEXT("SupplyPoint", "LoadingTruck", "Loading"));
		return;
	}
	BP_OnTruckLoadingFinished(Stage == 3);
	OnTruckLoadingFinishedNative.Broadcast(Stage == 3);
}

// Additive denominations keep independently resent reward parts order-independent.
void AScavengeableObject::NetNoteReward(const int32 Player) const
{
	if (not FRTSPlayerStates::HasPlayerState(this, Player) || FRTSPlayerStates::IsLocalPlayer(this, Player))
	{
		return;
	}
	constexpr uint8 MaxExponent = 15;
	constexpr int32 MaxParts = MAX_uint8;
	uint8 Count = 0;
	for (const auto& Pair : M_PlayerResourceAmountRewards)
	{
		int32 Remaining = Pair.Value;
		while (Remaining > 0 && Count < MaxParts)
		{
			const uint8 Exponent = uint8(FMath::Min(uint32(MaxExponent), FMath::FloorLog2(uint32(Remaining))));
			const uint8 Part = uint8(Pair.Key) << 4 | Exponent;
			FRTSNetEventNotes::NotePlayerNotice(uint8(Player), ERTSNetNoticeKind::Reward, Part, this);
			Remaining -= 1 << Exponent;
			++Count;
		}
	}
	RTSWorldEvent::OwnerOneShot(*this, uint8(Player), ERTSNetOneShot::Reward, Count);
}

void AScavengeableObject::NetCopy_Reward(const uint8 Part)
{
	M_PlayerResourceAmountRewards.FindOrAdd(ERTSResourceType(Part >> 4)) += 1 << (Part & 15);
	++M_NetReceivedParts;
	NetCopy_ShowReward();
}

void AScavengeableObject::NetCopy_RewardReady(const uint8 Expected)
{
	M_NetExpectedParts = Expected;
	NetCopy_ShowReward();
}

void AScavengeableObject::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float LateSeconds)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (EnsureIsValidProgressBarWidget())
	{
		M_ProgressBarWidget->StopProgressBar();
	}
	if (not M_PlayerResourceAmountRewards.IsEmpty())
	{
		NetCopy_ShowReward();
	}
	Super::NetCopy_PlayDeath(Look, LateSeconds);
}

void AScavengeableObject::NetCopy_ShowReward()
{
	if (bM_NetRewardShown || M_NetReceivedParts != M_NetExpectedParts)
	{
		return;
	}
	bM_NetRewardShown = true;
	if (not M_PlayerResourceAmountRewards.IsEmpty())
	{
		PlayRewardSound();
	}
	AsyncLoadAndCreateRewardWidget();
}
