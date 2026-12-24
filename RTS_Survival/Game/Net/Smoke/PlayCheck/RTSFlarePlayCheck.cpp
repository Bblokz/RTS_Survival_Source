#include "RTSFlarePlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Orders/RTSPlacementValidator.h"
#include "RTS_Survival/Game/Net/Players/RTSSeatAuthority.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UObject/UObjectIterator.h"

namespace RTSFlareProbe
{
	constexpr float FirstCastAt = 30.f;
	constexpr float CastInterval = 1.5f;
	constexpr float GuestOrderAt = 60.f;
	constexpr float OrderRetry = 5.f;
	// Shorter than the smoke lives, long enough to show that it was not removed at once.
	constexpr float HeldAfter = 3.f;

	// The marker is protected. Reading it by reflection keeps test code out of the ability class.
	const FGlobalAbilityMarker* Marker(const UGlobalAbility& Ability)
	{
		static const auto* const Property = FindFProperty<FStructProperty>(UGlobalAbility::StaticClass(), TEXT("M_AbilityMarker"));
		return Property ? Property->ContainerPtrToValuePtr<FGlobalAbilityMarker>(&Ability) : nullptr;
	}

	bool HasMarker(const UGlobalAbility& Ability)
	{
		const auto* const Settings = Marker(Ability);
		return Settings && IsValid(Settings->MarkerEffect) && Settings->EffectTotalTime > 0;
	}

	bool IsStrip(const UGlobalAbility& Ability)
	{
		return Ability.GetAimSettings().AreaAim.Shape == EGlobalAbilityAimShape::Strip;
	}
}

void URTSFlarePlayCheck::FindMarkerSystems()
{
	// Templates count too: a side that never loaded the other kit must still recognise its smoke.
	for (TObjectIterator<UGlobalAbility> It; It; ++It)
	{
		const auto* const Settings = RTSFlareProbe::Marker(**It);
		if (Settings && IsValid(Settings->MarkerEffect))
		{
			M_MarkerSystems.Add(Settings->MarkerEffect);
		}
	}
}

void URTSFlarePlayCheck::Scan(const TCHAR* const Side)
{
	for (TObjectIterator<UNiagaraComponent> It; It; ++It)
	{
		if (It->GetWorld() != GetWorld() || not It->IsActive() || not M_MarkerSystems.Contains(It->GetAsset())
			|| M_Seen.ContainsByPredicate([&It](const FSeen& Seen) { return Seen.Smoke == *It; }))
		{
			continue;
		}
		const FVector Location = It->GetComponentLocation();
		M_Seen.Add(FSeen{*It, Location, M_Elapsed});
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FLARE seen side=%s at=%.0f,%.0f,%.0f asset=%s"), Side,
			Location.X, Location.Y, Location.Z, *GetNameSafe(It->GetAsset()));
	}
}

void URTSFlarePlayCheck::LogHeld(const TCHAR* const Side)
{
	for (FSeen& Seen : M_Seen)
	{
		if (Seen.bHeldLogged || M_Elapsed - Seen.At < RTSFlareProbe::HeldAfter)
		{
			continue;
		}
		Seen.bHeldLogged = true;
		const auto* const Smoke = Seen.Smoke.Get();
		const bool bHeld = IsValid(Smoke) && Smoke->IsActive() && Smoke->IsVisible();
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FLARE held side=%s at=%.0f,%.0f,%.0f held=%d"), Side,
			Seen.Location.X, Seen.Location.Y, Seen.Location.Z, int32(bHeld));
	}
}

bool URTSFlarePlayCheck::GetTarget(const int32 Index, FVector& OutTarget) const
{
	const auto* const Map = FRTS_Statics::GetFowManager(this);
	if (not IsValid(Map))
	{
		return false;
	}
	constexpr int32 Columns = 5;
	constexpr double Spacing = 2500.;
	OutTarget = Map->GetActorLocation() + FVector((Index % Columns) * Spacing, (Index / Columns) * Spacing, 0);
	return FRTSPlacementValidator::Ground(*GetWorld(), OutTarget);
}

void URTSFlarePlayCheck::CastAbility(UGlobalAbility& Ability, const int32 Seat)
{
	FVector Target;
	const bool bGround = GetTarget(M_NextCast, Target);
	const int32 Before = M_Seen.Num();
	if (bGround && RTSFlareProbe::IsStrip(Ability))
	{
		const FVector Line = FVector::ForwardVector * Ability.GetAimSettings().AreaAim.MinStripLength;
		Ability.ExecuteAbilityAlongLine(Target, Target + Line);
	}
	else if (bGround)
	{
		Ability.ExecuteAbilityAtLocation(Target);
	}
	Scan(TEXT("host"));
	const FVector At = M_Seen.Num() > Before ? M_Seen.Last().Location : Target;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FLARE cast seat=%d ability=%s marker=%d new=%d ground=%d at=%.0f,%.0f,%.0f"),
		Seat, *UEnum::GetValueAsString(Ability.GetAbilityType()), int32(RTSFlareProbe::HasMarker(Ability)),
		M_Seen.Num() - Before, int32(bGround), At.X, At.Y, At.Z);
}

void URTSFlarePlayCheck::CastNext()
{
	TArray<TPair<int32, UGlobalAbility*>> Kits;
	const auto* const Controller = FRTSPlayerStates::GetControllerOfPlayer(GetWorld(), FRTSMatchSlots::Host);
	const auto* const Seat = ARTSSeatAuthority::Find(GetWorld());
	const UGlobalAbilitiesManager* const Managers[] = {
		Controller ? Controller->GetGlobalAbilitiesManager() : nullptr, Seat ? Seat->Abilities.Get() : nullptr};
	const int32 Seats[] = {FRTSMatchSlots::Host, FRTSMatchSlots::Guest};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Managers); ++Index)
	{
		if (not IsValid(Managers[Index]))
		{
			continue;
		}
		for (const auto& Ability : Managers[Index]->GetLoadedAbilities())
		{
			Kits.Emplace(Seats[Index], Ability.Get());
		}
	}
	if (not Kits.IsValidIndex(M_NextCast))
	{
		return;
	}
	const auto Next = Kits[M_NextCast];
	if (IsValid(Next.Value))
	{
		CastAbility(*Next.Value, Next.Key);
	}
	++M_NextCast;
	if (M_NextCast == Kits.Num())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FLARE casts=%d"), Kits.Num());
	}
}

bool URTSFlarePlayCheck::TryOrderOwnAbility()
{
	auto* const Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	auto* const Manager = Controller ? Controller->GetGlobalAbilitiesManager() : nullptr;
	const auto* const Match = FRTSMatchStart::Find(GetWorld());
	if (not IsValid(Manager) || not Match || not Match->Orders)
	{
		return false;
	}
	constexpr int32 OrderTarget = 30;
	for (const auto& Ability : Manager->GetLoadedAbilities())
	{
		if (not IsValid(Ability) || not RTSFlareProbe::HasMarker(*Ability) || RTSFlareProbe::IsStrip(*Ability)
			|| not Manager->QueryRequirementForAbility(Ability) || not Manager->QueryCostsForAbility(Ability)
			|| not Manager->QueryCooldownForAbility(Ability))
		{
			continue;
		}
		FRTSPlayerCommand Command;
		if (not GetTarget(OrderTarget, Command.Location))
		{
			return false;
		}
		Command.Type = ERTSPlayerCommandType::ExecuteGlobalAbility;
		Command.SubObject.Owner.Actor = Controller;
		Command.SubObject.LocalObjectPointer = Ability.Get();
		FRTSPlayerCommandResult Result;
		const uint32 Before = Match->Orders->NextId;
		FRTSPlayerCommandRouter::Submit(*Controller, Command, Result);
		if (Match->Orders->NextId == Before)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FLARE not_sent side=guest film=%d paused=%d time=%.1f"),
				int32(Match->CoopBlocked()), int32(GetWorld()->IsPaused()), M_Elapsed);
			return false;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FLARE order side=guest ability=%s at=%.0f,%.0f,%.0f"),
			*UEnum::GetValueAsString(Ability->GetAbilityType()), Command.Location.X, Command.Location.Y, Command.Location.Z);
		return true;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE FLARE not_sent side=guest ability=none time=%.1f"), M_Elapsed);
	return false;
}
#endif

bool URTSFlarePlayCheck::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const auto* const World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("NetSmokeFlareCheck"))
		&& Super::ShouldCreateSubsystem(Outer);
#else
	return false;
#endif
}

TStatId URTSFlarePlayCheck::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSFlarePlayCheck, STATGROUP_Tickables);
}

void URTSFlarePlayCheck::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	const auto* const Match = FRTSMatchStart::Find(GetWorld());
	if (not Match || not Match->bReleased || FRTSStartGate::Held(GetWorld()))
	{
		return;
	}
	if (M_MarkerSystems.IsEmpty())
	{
		FindMarkerSystems();
	}
	const TCHAR* const Side = Match->bHost ? TEXT("host") : TEXT("guest");
	M_Elapsed += DeltaTime;
	Scan(Side);
	LogHeld(Side);
	if (Match->bHost && M_Elapsed >= RTSFlareProbe::FirstCastAt + M_NextCast * RTSFlareProbe::CastInterval)
	{
		CastNext();
	}
	if (not Match->bHost && not bM_Ordered && M_Elapsed >= FMath::Max(RTSFlareProbe::GuestOrderAt, M_NextOrder))
	{
		M_NextOrder = M_Elapsed + RTSFlareProbe::OrderRetry;
		bM_Ordered = TryOrderOwnAbility();
	}
#endif
}
