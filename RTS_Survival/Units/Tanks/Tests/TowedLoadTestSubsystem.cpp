// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TowedLoadTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RocketTable/RocketTableComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/StarterTow/VehicleStarterTowComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Units/Tanks/FuelTrailer/InfernusFuelTrailer.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"

namespace TowedLoadTestPrivate
{
	// Game seconds.
	constexpr float SettleSeconds = 3.f;
	constexpr float MaxHookSeconds = 30.f;
	constexpr float MaxDriveSeconds = 40.f;
	constexpr float MaxDetachSeconds = 20.f;
	constexpr float AfterLossSeconds = 3.f;

	constexpr float DrivenDistance = 1500.f;
	// Longest gun plus its trail; a load further away is not on the hook.
	constexpr float MaxLoadDistance = 1100.f;
	// A drive over ground moves a load that hangs on a hook at least this much.
	constexpr float MinSwayDegrees = 0.1f;
	constexpr float TableOpenTime = 6.f;
	constexpr float TrailerHealthShare = 0.25f;
	constexpr float HealthShareTolerance = 0.02f;
}

// ---------------------------------------------------------------------------------------------------------------
// Starter tow

void UStarterTowTestSubsystem::TickTest()
{
	using namespace TowedLoadTestPrivate;
	constexpr int32 AfterDeathStep = 5;
	if (not IsValid(GetVehicle()) && GetStep() < AfterDeathStep)
	{
		Check(false, TEXT("vehicle_alive"));
		Finish(TEXT("vehicle_lost"));
		return;
	}
	switch (GetStep())
	{
	case 0:
		CheckHooked();
		break;
	case 1:
		WatchDrive();
		break;
	case 2:
		OrderDetach();
		break;
	case 3:
		CheckDetached();
		break;
	case 4:
		GetVehicle()->TakeFatalDamage();
		EnterNextStep();
		break;
	default:
		if (GetSecondsInStep() > AfterLossSeconds)
		{
			Check(CountGunSquads() == 1, TEXT("gun_squad_outlives_the_vehicle"));
			Finish(TEXT("all_steps_done"));
		}
		break;
	}
}

void UStarterTowTestSubsystem::CheckHooked()
{
	const UVehicleStarterTowComponent* const StarterTow =
		GetVehicle()->FindComponentByClass<UVehicleStarterTowComponent>();
	if (not IsValid(StarterTow))
	{
		Check(false, TEXT("vehicle_has_starter_tow"));
		Finish(TEXT("wrong_vehicle"));
		return;
	}
	if (not WaitFor(StarterTow->GetHasHookedStarterGun(), TowedLoadTestPrivate::MaxHookSeconds, TEXT("gun_hooked")))
	{
		return;
	}
	Check(IsValid(GetTowedActor()), TEXT("vehicle_tows_an_actor"), GetNameSafe(GetTowedActor()));
	Check(CountGunSquads() == 1, TEXT("one_gun_squad"), FString::Printf(TEXT("squads=%d"), CountGunSquads()));
	OrderVehicleAway();
}

void UStarterTowTestSubsystem::WatchDrive()
{
	using namespace TowedLoadTestPrivate;
	const AActor* const Gun = GetTowedActor();
	if (IsValid(Gun))
	{
		const FRotator OnHook = (Gun->GetActorRotation() - GetVehicle()->GetActorRotation()).GetNormalized();
		// A gun rides trail first, so its yaw counts from the opposite heading.
		const float Yaw = FMath::Min(FMath::Abs(OnHook.Yaw), 180.f - FMath::Abs(OnHook.Yaw));
		M_MaxTurnOnHook = FMath::Max3(M_MaxTurnOnHook, Yaw, static_cast<float>(FMath::Abs(OnHook.Pitch)));
	}
	const bool bIsAway = FVector::Dist2D(GetVehicle()->GetActorLocation(), GetCentre()) > DrivenDistance;
	if (not WaitFor(bIsAway, MaxDriveSeconds, TEXT("drives_with_gun")))
	{
		return;
	}
	const float Distance = IsValid(Gun)
		                       ? FVector::Dist2D(Gun->GetActorLocation(), GetVehicle()->GetActorLocation())
		                       : MAX_flt;
	Check(Distance < MaxLoadDistance, TEXT("gun_follows"), FString::Printf(TEXT("distance=%.0f"), Distance));
	Check(M_MaxTurnOnHook > MinSwayDegrees, TEXT("gun_sways"), FString::Printf(TEXT("max=%.2f"), M_MaxTurnOnHook));
	Check(FMath::IsNearlyZero(GetTableAlpha()), TEXT("table_folded_while_towing"));
}

void UStarterTowTestSubsystem::OrderDetach()
{
	const ECommandQueueError Error = GetVehicle()->DetachTow(true);
	Check(Error == ECommandQueueError::NoError, TEXT("detach_ordered"), UEnum::GetValueAsString(Error));
	EnterNextStep();
}

void UStarterTowTestSubsystem::CheckDetached()
{
	using namespace TowedLoadTestPrivate;
	const bool bHasTable = IsValid(GetVehicle()->FindComponentByClass<URocketTableComponent>());
	const bool bIsReady = not IsValid(GetTowedActor()) && (not bHasTable || GetTableAlpha() >= 1.f);
	if (WaitFor(bIsReady, MaxDetachSeconds + TableOpenTime, TEXT("gun_let_go_and_table_down")))
	{
		Check(CountGunSquads() == 1, TEXT("gun_squad_stays"));
	}
}

AActor* UStarterTowTestSubsystem::GetTowedActor() const
{
	const UVehicleTowComponent* const Tow = GetVehicle()->FindComponentByClass<UVehicleTowComponent>();
	// Asked first: the getters report an empty hook as an error.
	return IsValid(Tow) && not Tow->IsTowFree() ? Tow->GetTowedActor() : nullptr;
}

int32 UStarterTowTestSubsystem::CountGunSquads() const
{
	int32 Count = 0;
	for (TActorIterator<ATeamWeaponController> It(GetWorld()); It; ++It)
	{
		// Squads that the map itself placed elsewhere do not count.
		const bool bIsNear = FVector::Dist2D(It->GetActorLocation(), GetCentre())
			< TowedLoadTestPrivate::DrivenDistance * 3.f;
		Count += IsValid(*It) && bIsNear ? 1 : 0;
	}
	return Count;
}

float UStarterTowTestSubsystem::GetTableAlpha() const
{
	const URocketTableComponent* const Table = GetVehicle()->FindComponentByClass<URocketTableComponent>();
	return IsValid(Table) ? Table->GetOpenAlpha() : 0.f;
}

// ---------------------------------------------------------------------------------------------------------------
// Fuel trailer

void UFuelTrailerTestSubsystem::TickTest()
{
	using namespace TowedLoadTestPrivate;
	constexpr int32 AfterDeathStep = 3;
	if (GetStep() >= AfterDeathStep)
	{
		if (GetSecondsInStep() > AfterLossSeconds)
		{
			Check(CountTrailers() == 0, TEXT("no_trailer_left"));
			Finish(TEXT("all_steps_done"));
		}
		return;
	}
	if (not IsValid(GetVehicle()))
	{
		Check(false, TEXT("vehicle_alive"));
		Finish(TEXT("vehicle_lost"));
		return;
	}
	switch (GetStep())
	{
	case 0:
		CheckTrailer();
		break;
	case 1:
		ShootTrailerAway();
		break;
	default:
		CheckTankLivesOn();
		break;
	}
}

void UFuelTrailerTestSubsystem::CheckTrailer()
{
	using namespace TowedLoadTestPrivate;
	if (GetSecondsInStep() < SettleSeconds)
	{
		return;
	}
	const AInfernusFuelTrailer* const Trailer = GetVehicle()->GetFuelTrailer();
	const UHealthComponent* const TrailerHealth = IsValid(Trailer)
		                                              ? Trailer->FindComponentByClass<UHealthComponent>()
		                                              : nullptr;
	const UHealthComponent* const TankHealth = GetVehicle()->GetHealthComponent();
	if (not IsValid(TrailerHealth) || not IsValid(TankHealth))
	{
		Check(false, TEXT("tank_has_trailer_with_health"));
		Finish(TEXT("wrong_vehicle"));
		return;
	}
	const float Share = TrailerHealth->GetMaxHealth() / FMath::Max(TankHealth->GetMaxHealth(), 1.f);
	Check(FMath::IsNearlyEqual(Share, TrailerHealthShare, HealthShareTolerance), TEXT("trailer_health_share"),
	      FString::Printf(TEXT("share=%.3f"), Share));
	M_BehavioursBefore = CountBehaviours();
	OrderVehicleAway();
	EnterNextStep();
}

void UFuelTrailerTestSubsystem::ShootTrailerAway()
{
	using namespace TowedLoadTestPrivate;
	const bool bIsAway = FVector::Dist2D(GetVehicle()->GetActorLocation(), GetCentre()) > DrivenDistance;
	if (not WaitFor(bIsAway, MaxDriveSeconds, TEXT("drives_with_trailer")))
	{
		return;
	}
	AInfernusFuelTrailer* const Trailer = GetVehicle()->GetFuelTrailer();
	if (not IsValid(Trailer))
	{
		Check(false, TEXT("trailer_still_there"));
		Finish(TEXT("trailer_lost"));
		return;
	}
	const float Distance = FVector::Dist2D(Trailer->GetActorLocation(), GetVehicle()->GetActorLocation());
	Check(Distance < MaxLoadDistance, TEXT("trailer_follows"), FString::Printf(TEXT("distance=%.0f"), Distance));
	Trailer->TakeFatalDamage();
}

void UFuelTrailerTestSubsystem::CheckTankLivesOn()
{
	if (GetSecondsInStep() < TowedLoadTestPrivate::AfterLossSeconds)
	{
		return;
	}
	Check(GetVehicle()->IsUnitAlive(), TEXT("tank_lives_on"));
	Check(not IsValid(GetVehicle()->GetFuelTrailer()) && CountTrailers() == 0, TEXT("trailer_gone"));
	Check(CountBehaviours() == M_BehavioursBefore + 1, TEXT("one_lost_trailer_behaviour"),
	      FString::Printf(TEXT("before=%d now=%d"), M_BehavioursBefore, CountBehaviours()));
	GetVehicle()->TakeFatalDamage();
	EnterNextStep();
}

int32 UFuelTrailerTestSubsystem::CountBehaviours() const
{
	const UBehaviourComp* const Behaviours = GetVehicle()->FindComponentByClass<UBehaviourComp>();
	return IsValid(Behaviours) ? Behaviours->GetBehaviours().Num() : 0;
}

int32 UFuelTrailerTestSubsystem::CountTrailers() const
{
	int32 Count = 0;
	for (TActorIterator<AInfernusFuelTrailer> It(GetWorld()); It; ++It)
	{
		++Count;
	}
	return Count;
}

#else

void UStarterTowTestSubsystem::TickTest() {}
void UFuelTrailerTestSubsystem::TickTest() {}

#endif
