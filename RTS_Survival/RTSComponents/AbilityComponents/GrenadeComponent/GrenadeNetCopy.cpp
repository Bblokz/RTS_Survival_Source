// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/RifleGrenade/RifleGrenadeComponent.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "NiagaraComponent.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/FlashbangComponent.h"

struct FRTSNetGrenadeCast
{
	static constexpr uint8 Shaped = 128;
	uint16 Id = 0;
	uint8 Type = 0;
	FVector Target = FVector::ZeroVector;
	float Delay = 0.f;
	uint32 Stamp = 0;
	uint32 ReleaseStamp = 0;
	uint64 Key = 0;
	TWeakObjectPtr<const ARTSNetStateChannel> Channel;
	TWeakPtr<FRTSNetClientEvents::FHand> PendingHand;
	bool bPlayThrow = false;
};

void UGrenadeComponent::NetCopy_NoteThrow(ASquadUnit& Soldier, AGrenadeActor& Grenade) const
{
	auto* const Host = FRTSPlayerStates::NetworkWorlds ? FRTSNetHostEvents::Find(GetWorld()) : nullptr;
	if (not Host)
	{
		return;
	}
	Soldier.NetCopy_SetThrowing(true);
	Grenade.M_NetThrowId = Host->NextShot();
	const bool bShaped = IsA<URifleGrenadeComponent>() && IsValid(GetOrderedTargetVehicle());
	const uint8 Type = uint8(GetGrenadeAbilityType()) | (bShaped ? FRTSNetGrenadeCast::Shaped : 0);
	FRTSNetEventNotes::NoteGrenadeThrow(Soldier, Grenade.M_NetThrowId, Type,
		M_ThrowSequenceState.TargetLocation, GetReleaseDelaySeconds());
}

void UGrenadeComponent::NetCopy_Throw(const FRTSNetEventPlayArgs& Args)
{
	auto* const Soldier = Cast<ASquadUnit>(Args.Target);
	if (not FRTSNetRole::GetIsConnectedClient(Args.World) || not IsValid(Soldier) || Args.bEndStateOnly)
	{
		return;
	}
	ASquadController* const Squad = Soldier->GetSquadControllerChecked();
	if (not IsValid(Squad))
	{
		return;
	}
	FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
	FRTSNetGrenadeCast Data;
	Data.Id = uint16(Reader.Take(2));
	Data.Type = uint8(Reader.Take());
	Data.Target = Reader.ReadPoint();
	constexpr float Milliseconds = 1000.f;
	const uint32 DelayMs = Reader.Take(2);
	Data.Delay = float(DelayMs) / Milliseconds - Args.LateSeconds;
	Data.Channel = Args.Channel;
	Data.Key = Args.Event ? Args.Event->Address.Key() : 0;
	Data.ReleaseStamp = Args.Event ? Args.Event->StampMs + DelayMs : 0;
	// PlayThrowAnimation cancels cover. Preserve the hand, release and flight even
	// when the newer SoldierState already owns the full-body slot.
	Data.Stamp = Args.Event ? Args.Event->StampMs : 0;
	Data.bPlayThrow = Args.Event && Data.Delay > 0.f && not Args.HasNewerSoldierState();
	if (not Reader.Good() || not Data.Id)
	{
		return;
	}
	// The squad can lose its grenade pool before the release timer runs. Death owns
	// cancellation even when the ability or the held presentation has been destroyed.
	if (Args.ClientEvents)
	{
		auto PendingHand = MakeShared<FRTSNetClientEvents::FHand>();
		PendingHand->Shot = Data.Id;
		PendingHand->Stamp = Data.Stamp;
		Args.ClientEvents->Hands.Add(Data.Key, PendingHand);
		Data.PendingHand = PendingHand;
	}
	const auto Ability = EGrenadeAbilityType(Data.Type & ~FRTSNetGrenadeCast::Shaped);
	TInlineComponentArray<UGrenadeComponent*> Components(Squad);
	for (auto* const Component : Components)
	{
		if (IsValid(Component) && Component->GetGrenadeAbilityType() == Ability)
		{
			Component->NetCopy_StartThrow(*Soldier, Data);
			return;
		}
	}
	// The rifle kit is normally installed by a technology reward, which a puppet never earns.
	if (Ability == EGrenadeAbilityType::RifleGrenadeVolley)
	{
		UGrenadeComponent* const Kit = NewObject<URifleGrenadeComponent>(Squad);
		Kit->M_SquadController = Squad;
		Kit->RegisterComponent();
		Kit->NetCopy_StartThrow(*Soldier, Data);
		return;
	}
	// The host adds the bottle once the squad's data is loaded, which a puppet never does.
	if (Ability == EGrenadeAbilityType::RusVehicleMolotov)
	{
		UGrenadeComponent* const Bottle = NewObject<UGrenadeComponent>(Squad);
		Bottle->ConfigureVehicleMolotov();
		Bottle->M_SquadController = Squad;
		Bottle->RegisterComponent();
		Bottle->NetCopy_StartThrow(*Soldier, Data);
		FRTSNetCues::ProofSome(Squad, TEXT("vehicle_molotov"));
	}
}

void UGrenadeComponent::NetCopy_StartThrow(ASquadUnit& Soldier, const FRTSNetGrenadeCast& CastData)
{
	AGrenadeActor* Grenade = AcquireGrenade();
	if (not IsValid(Grenade))
	{
		Grenade = SpawnFallbackGrenade();
	}
	if (not IsValid(Grenade))
	{
		return;
	}
	FGrenadeThrowerState Hand;
	Hand.M_SquadUnit = &Soldier;
	if (CastData.bPlayThrow && Soldier.NetCopy_BeginPoseLook(CastData.Stamp))
	{
		PlayThrowAnimation(Soldier);
	}
	AttachGrenadeToThrower(Hand, Grenade);
	const auto* const Rifle = Cast<URifleGrenadeComponent>(this);
	Grenade->M_NetThrowId = CastData.Id;
	Grenade->M_ThrowSettings = Rifle ? Rifle->NetCopy_RifleSettings((CastData.Type & FRTSNetGrenadeCast::Shaped) != 0)
		: M_Settings;
	Grenade->CacheEffectData(Grenade->M_ThrowSettings);
	Grenade->M_EndLocation = CastData.Target;
	Grenade->M_ThrowOwningPlayer = Soldier.GetOwningPlayer();
	Grenade->M_State = EGrenadeActorState::InHand;
	if (const auto PendingHand = CastData.PendingHand.Pin())
	{
		PendingHand->Cancel = [Weak = MakeWeakObjectPtr(Grenade), Shot = CastData.Id]()
		{
			auto* Held = Weak.Get();
			if (Held && Held->M_NetThrowId == Shot && Held->M_State == EGrenadeActorState::InHand)
			{
				Held->NetCopy_Expire();
			}
		};
	}
	auto Release = FTimerDelegate::CreateWeakLambda(Grenade,
		[WeakGrenade = MakeWeakObjectPtr(Grenade), WeakAbility = MakeWeakObjectPtr(this), Hand, CastData]()
		{
			auto* const Copy = WeakGrenade.Get();
			auto* const Ability = WeakAbility.Get();
			auto* const Thrower = Hand.M_SquadUnit.Get();
			if (not Copy || Copy->M_NetThrowId != CastData.Id)
			{
				return;
			}
			if (const auto PendingHand = CastData.PendingHand.Pin())
			{
				PendingHand->Shot = 0;
				PendingHand->Cancel = nullptr;
			}
			// Death can leave a valid corpse until after the hand-release timer fires.
			FRTSNetEventPlayArgs Timeline;
			Timeline.Channel = CastData.Channel.Get();
			if (not Thrower || not Thrower->IsUnitAlive()
				|| Timeline.HasScheduledDeath(CastData.Key, CastData.Stamp, CastData.ReleaseStamp))
			{
#if RTS_WITH_MAP_TESTS
				FRTSNetLaunchTrace::ThrowerDied(CastData.Id);
#endif
				Copy->NetCopy_Expire();
				return;
			}
			if (Ability)
			{
				Copy->SetActorLocation(Ability->GetThrowStartLocation(Hand));
				Ability->PresentGrenadeLaunch(*Thrower, Copy->GetActorLocation(), *Copy);
			}
			Copy->NetCopy_Release(FMath::Max(0.f, -CastData.Delay));
		});
	if (CastData.Delay <= 0.f)
	{
		Release.ExecuteIfBound();
		return;
	}
	GetWorld()->GetTimerManager().SetTimer(Grenade->M_FuseTimerHandle, Release, CastData.Delay, false);
}

void AGrenadeActor::NetCopy_Release(const float Late)
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	const FVector Start = GetActorLocation();
	const FVector Target = M_EndLocation;
	ThrowAndExplode(M_ThrowSettings, Start, Target, M_ThrowOwningPlayer, M_ThrowSettings.GrenadeMesh);
	auto& Timers = GetWorld()->GetTimerManager();
	if (Late > 0.f && M_State == EGrenadeActorState::Flying)
	{
		if (Late >= M_ThrowDuration)
		{
			Timers.ClearTimer(M_LandingTimerHandle);
			OnLanded();
		}
		else
		{
			Timers.SetTimer(M_LandingTimerHandle, this, &AGrenadeActor::OnLanded, M_ThrowDuration,
				false, M_ThrowDuration - Late);
			OnTickThrow();
		}
	}
	constexpr float Grace = 2.f;
	const float Timeout = Grace + M_ThrowSettings.FuseSecondsAfterLanding + FMath::Max(0.f, M_ThrowDuration - Late);
	Timers.SetTimer(M_NetExpireTimerHandle, this, &AGrenadeActor::NetCopy_Expire, Timeout, false);
}

void AGrenadeActor::NetCopy_Expire()
{
	ResetGrenade();
	DestroyIfReleased();
}

void AGrenadeActor::NetCopy_Impact(const FVector& Point)
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorLocation(Point);
	if (M_ThrowSettings.GrenadeAbility == EGrenadeAbilityType::Flashbang)
	{
		UFlashbangComponent::NetCopy_Flash(*GetWorld(), Point, M_ThrowSettings.AoeRange);
	}
	UNiagaraComponent* const FX = PlayExplosionFX(Point);
	const auto& Burn = M_ThrowSettings.BurnArea;
	constexpr float VehicleFlame = 0.8f;
	const float Duration = M_ThrowSettings.GrenadeAbility == EGrenadeAbilityType::RusVehicleMolotov
		? VehicleFlame : Burn.GetIsBurnAreaEnabled() ? Burn.BurnDuration : 0.f;
	if (Duration > 0.f && IsValid(FX))
	{
		FTimerHandle Stop;
		GetWorld()->GetTimerManager().SetTimer(Stop, FX, &UNiagaraComponent::Deactivate, Duration, false);
	}
	NetCopy_Expire();
}

void UGrenadeComponent::NetCopy_VehicleImpact(const FRTSNetCuePlayArgs& Args)
{
	if (Args.bEndStateOnly || not Args.Cue.Point.IsSet() || Args.Cue.Amount <= 0 || Args.Cue.Amount > MAX_uint16)
	{
		return;
	}
	constexpr int32 Retries = 10;
	NetCopy_FindImpact(Args.World, uint16(Args.Cue.Amount), Args.Cue.Point.GetValue(), Retries);
}

namespace VehicleGrenadeImpactReplay
{
	const bool Registered = []()
	{
		FRTSNetCues::Register(ERTSNetCue::VehicleGrenadeExplode, UGrenadeComponent::NetCopy_VehicleImpact);
		return true;
	}();
}

void UGrenadeComponent::NetCopy_Explode(const FRTSNetEventPlayArgs& Args)
{
	FRTSNetEventBytes Reader(Args.Body, Args.NumBytes);
	const uint16 Id = uint16(Reader.Take(2));
	const FVector Point = Reader.ReadPoint();
	if (Reader.Good() && Id && FRTSNetRole::GetIsConnectedClient(Args.World))
	{
		constexpr int32 Retries = 10;
		NetCopy_FindImpact(*Args.World, Id, Point, Retries);
	}
}

void UGrenadeComponent::NetCopy_FindImpact(UWorld& World, const uint16 Id, const FVector Point, const int32 Retries)
{
	for (TActorIterator<AGrenadeActor> Grenade(&World); Grenade; ++Grenade)
	{
		if (Grenade->M_NetThrowId == Id)
		{
			Grenade->NetCopy_Impact(Point);
			return;
		}
	}
	if (Retries <= 0)
	{
		return;
	}
	// A soldier address can still be waiting for the roster when the unaddressed explosion plays.
	constexpr float RetrySeconds = 0.1f;
	FTimerHandle Retry;
	const auto Callback = FTimerDelegate::CreateWeakLambda(&World, [WeakWorld = MakeWeakObjectPtr(&World), Id, Point, Retries]()
	{
		if (auto* const Active = WeakWorld.Get(); FRTSNetRole::GetIsConnectedClient(Active))
		{
			NetCopy_FindImpact(*Active, Id, Point, Retries - 1);
		}
	});
	World.GetTimerManager().SetTimer(Retry, Callback, RetrySeconds, false);
}
