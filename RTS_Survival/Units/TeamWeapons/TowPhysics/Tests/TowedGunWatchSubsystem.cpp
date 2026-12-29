// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TowedGunWatchSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSComponents/TowMechanic/StarterTow/VehicleStarterTowComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TowPhysics/TowedCarriageComponent.h"

#endif

DEFINE_LOG_CATEGORY_STATIC(LogRTSTowedGunWatch, Log, All);

bool UTowedGunWatchSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("TowGunWatch"));
#else
	return false;
#endif
}

TStatId UTowedGunWatchSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTowedGunWatchSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS

namespace TowedGunWatchPrivate
{
	constexpr double SecondsBetweenLogs = 10.0;
	// The jump onto the hook is not driving.
	constexpr double SecondsOnHookBeforeWatching = 1.0;
	constexpr float MaxGapCm = 5.f;
}

void UTowedGunWatchSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	if (World->GetNetMode() != NM_Client)
	{
		HangGuns(*World);
	}
	const double NowSeconds = World->GetTimeSeconds();
	for (TActorIterator<ATeamWeapon> Gun(World); Gun; ++Gun)
	{
		if (IsValid(Gun->GetAttachParentActor()))
		{
			WatchGun(**Gun, NowSeconds);
		}
	}
	if (NowSeconds >= M_NextLogSeconds)
	{
		M_NextLogSeconds = NowSeconds + TowedGunWatchPrivate::SecondsBetweenLogs;
		LogGuns(*World);
	}
}

void UTowedGunWatchSubsystem::HangGuns(UWorld& World)
{
	FString Names;
	if (not FParse::Value(FCommandLine::Get(), TEXT("TowGunHang="), Names, false))
	{
		return;
	}
	TArray<FString> Squads;
	Names.ParseIntoArray(Squads, TEXT(","));
	for (TActorIterator<ATrackedTankMaster> Tank(&World); Tank; ++Tank)
	{
		bool bIsSeen = false;
		M_SeenVehicles.Add(*Tank, &bIsSeen);
		// What stands on the map from the start is not from the test.
		if (bIsSeen || Tank->IsNetStartupActor() || Tank->FindComponentByClass<UVehicleStarterTowComponent>())
		{
			continue;
		}
		const int64 Squad = StaticEnum<ESquadSubtype>()->GetValueByNameString(Squads[M_NumHung++ % Squads.Num()]);
		auto* const StarterTow = NewObject<UVehicleStarterTowComponent>(*Tank);
		const FProperty* const Property = StarterTow->GetClass()->FindPropertyByName(TEXT("M_SquadToTow"));
		if (Squad == INDEX_NONE || Property == nullptr)
		{
			UE_LOG(LogRTSTowedGunWatch, Error, TEXT("RTS_TOW_WATCH no such squad in %s"), *Names);
			return;
		}
		*Property->ContainerPtrToValuePtr<ESquadSubtype>(StarterTow) = static_cast<ESquadSubtype>(Squad);
		StarterTow->RegisterComponent();
	}
}

void UTowedGunWatchSubsystem::WatchGun(const ATeamWeapon& Gun, const double NowSeconds)
{
	using namespace TowedGunWatchPrivate;
	auto* const Mesh = Gun.FindComponentByClass<USkeletalMeshComponent>();
	if (not IsValid(Mesh))
	{
		return;
	}
	FWatchedGun* Watched = M_Guns.FindByPredicate([&Gun](const FWatchedGun& Entry) { return Entry.Gun == &Gun; });
	if (Watched == nullptr)
	{
		Watched = &M_Guns.AddDefaulted_GetRef();
		Watched->Gun = &Gun;
		Watched->FirstSeconds = NowSeconds;
		// A game without a screen would leave the bones where they are.
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
	if (NowSeconds < Watched->FirstSeconds + SecondsOnHookBeforeWatching)
	{
		return;
	}
	Watched->Probe.Sample(Gun, *Mesh);
	const UTowedCarriageComponent* const Carriage = Gun.GetTowedCarriage();
	const USceneComponent* const Root = Gun.GetRootComponent();
	if (IsValid(Carriage))
	{
		const FVector Eye = Carriage->GetWheelMesh()->GetComponentTransform().TransformPosition(Carriage->GetMeshLayout().TowEye);
		const FVector Hook = Root->GetAttachParent()->GetSocketLocation(Root->GetAttachSocketName());
		Watched->LargestHookGap = FMath::Max(Watched->LargestHookGap, static_cast<float>(FVector::Dist(Eye, Hook)));
	}
	const float Angle = static_cast<float>(FMath::Abs(FMath::FindDeltaAngleDegrees(
		Gun.GetAttachParentActor()->GetActorRotation().Yaw, Gun.GetActorRotation().Yaw)));
	// A gun hangs on the truck by its trail and looks the other way.
	Watched->LargestAngle = FMath::Max(Watched->LargestAngle, FMath::Min(Angle, 180.f - Angle));
}

void UTowedGunWatchSubsystem::LogGuns(const UWorld& World) const
{
	for (const FWatchedGun& Watched : M_Guns)
	{
		if (not Watched.Gun.IsValid() || not Watched.Probe.GetHasSamples())
		{
			continue;
		}
		UE_LOG(LogRTSTowedGunWatch, Display, TEXT("RTS_TOW_WATCH side=%s t=%.0f gun=%s hook_gap=%.1f angle=%.0f off=%.3f roll=%.2f %s"),
			World.GetNetMode() == NM_Client ? TEXT("guest") : TEXT("host"), World.GetTimeSeconds(),
			*GetNameSafe(Watched.Gun->GetClass()), Watched.LargestHookGap, Watched.LargestAngle,
			Watched.Probe.GetShareOffGround(TowedGunWatchPrivate::MaxGapCm), Watched.Probe.GetRolledShare(),
			*Watched.Probe.Describe());
	}
}

#else

void UTowedGunWatchSubsystem::Tick(const float DeltaTime) { Super::Tick(DeltaTime); }

#endif // RTS_WITH_MAP_TESTS
