// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BridgeLayerTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationData.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Navigation/NavQueryFilterSettings/RTSNavQueryFilterSettings.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/Tanks/BridgeLayer/BridgeLayerComponent.h"
#include "RTS_Survival/Units/Tanks/BridgeLayer/LaidAssaultBridge.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"

namespace BridgeLayerTestPrivate
{
	const TCHAR* const SiteSwitch = TEXT("BridgeTestSite=");
	const TCHAR* const YawSwitch = TEXT("BridgeTestYaw=");
	const TCHAR* const KillSwitch = TEXT("BridgeTestKillAt=");
	const TCHAR* const LightSwitch = TEXT("BridgeTestLight=");
	constexpr uint8 PlayerOwner = 1;

	// Game seconds.
	constexpr float SettleSeconds = 3.f;
	constexpr float InterruptAtSeconds = 3.f;
	constexpr float MaxDriveSeconds = 90.f;
	constexpr float MaxLaySeconds = 60.f;
	// Links and footprints rebuild their navmesh tiles in the background.
	constexpr float MaxNavSeconds = 15.f;
	constexpr float AfterDeathSeconds = 5.f;

	// Layout from the bridge centre, in centimetres.
	constexpr float PathEndDistance = 800.f;
	constexpr float RetreatDistance = 2400.f;
	constexpr float RetreatSide = 900.f;
	constexpr float CrosserDistance = 1800.f;
	constexpr float CrosserSide = -600.f;
	constexpr float OutOfTheWayDistance = 1500.f;

	// Pass limits.
	constexpr float MaxBridgeOffsetCm = 100.f;
	// Longer than this went round the ditch and says nothing about the bridge.
	constexpr float MaxDetourMlt = 1.4f;
	constexpr float BridgeDamage = 300.f;
	constexpr float HealthTolerance = 1.f;

	const ANavigationData* FindNavData(const UNavigationSystemV1& Navigation, const ERTSNavAgents Agent)
	{
		const FString AgentName = Global_GetRTSNavAgentName(Agent);
		for (const ANavigationData* const NavData : Navigation.NavDataSet)
		{
			if (IsValid(NavData) && NavData->GetConfig().Name.ToString() == AgentName)
			{
				return NavData;
			}
		}
		return nullptr;
	}
}

void UBridgeLayerTestSubsystem::TickTest()
{
	constexpr int32 PickUpStep = 5;
	constexpr int32 SecondLayStep = 7;
	if (bM_HasKilledVehicle)
	{
		TickAfterVehicleDeath();
		return;
	}
	const UBridgeLayerComponent* const Layer = IsValid(GetVehicle())
		                                           ? GetVehicle()->GetBridgeLayerComponent()
		                                           : nullptr;
	if (not IsValid(Layer))
	{
		Check(false, TEXT("vehicle_alive_with_bridge_layer"));
		Finish(TEXT("wrong_vehicle"));
		return;
	}
	if (GetStep() < PickUpStep)
	{
		TickFirstLay(*Layer);
		return;
	}
	if (GetStep() < SecondLayStep)
	{
		TickPickUp(*Layer);
		return;
	}
	TickSecondLay(*Layer);
}

void UBridgeLayerTestSubsystem::TickFirstLay(const UBridgeLayerComponent& Layer)
{
	using namespace BridgeLayerTestPrivate;
	switch (GetStep())
	{
	case 0:
		StartTest();
		break;
	case 1:
		(void)WaitFor(Layer.GetPhase() == EBridgeLayerPhase::Launching, MaxDriveSeconds, TEXT("launch_starts"));
		break;
	case 2:
		InterruptLaunch();
		break;
	case 3:
		if (WaitFor(Layer.GetPhase() == EBridgeLayerPhase::Empty, MaxLaySeconds, TEXT("launch_ends")))
		{
			CheckBridgeCount(1, TEXT("one_bridge_after_launch"));
		}
		break;
	default:
		if (WaitFor(GetHasPathAcross(ERTSNavAgents::Character), MaxNavSeconds, TEXT("infantry_path_opens")))
		{
			CheckFirstBridge();
		}
		break;
	}
}

void UBridgeLayerTestSubsystem::TickPickUp(const UBridgeLayerComponent& Layer)
{
	using namespace BridgeLayerTestPrivate;
	constexpr int32 DriveOffStep = 5;
	if (GetStep() == DriveOffStep)
	{
		// The move that was ordered during the launch must still be carried out after it.
		const float Distance = FVector::Dist2D(GetVehicle()->GetActorLocation(), M_Site);
		if (WaitFor(Distance > OutOfTheWayDistance, MaxDriveSeconds, TEXT("waiting_move_carried_out")))
		{
			DamageBridgeAndOrderPickUp();
		}
		return;
	}
	if (WaitFor(Layer.GetPhase() == EBridgeLayerPhase::Carrying, MaxDriveSeconds + MaxLaySeconds,
	            TEXT("bridge_picked_up")))
	{
		CheckBridgeCount(0, TEXT("no_bridge_after_pick_up"));
	}
}

void UBridgeLayerTestSubsystem::TickSecondLay(const UBridgeLayerComponent& Layer)
{
	using namespace BridgeLayerTestPrivate;
	switch (GetStep())
	{
	case 7:
		if (WaitFor(not GetHasPathAcross(ERTSNavAgents::Character), MaxNavSeconds, TEXT("path_closed_by_pick_up")))
		{
			CheckNoPathForAnyone(TEXT("no_path_after_pick_up"));
			OrderLay();
		}
		break;
	case 8:
		if (WaitFor(Layer.GetPhase() == EBridgeLayerPhase::Empty, MaxDriveSeconds + MaxLaySeconds, TEXT("laid_again")))
		{
			CheckSecondBridge();
		}
		break;
	case 9:
		if (WaitFor(FVector::Dist2D(GetVehicle()->GetActorLocation(), M_Site) > OutOfTheWayDistance, MaxDriveSeconds,
		            TEXT("vehicle_out_of_the_way")))
		{
			SpawnCrosser();
		}
		break;
	case 10:
		DestroyBridge();
		break;
	default:
		if (WaitFor(not GetHasPathAcross(ERTSNavAgents::Character), MaxNavSeconds, TEXT("path_closed_by_death")))
		{
			CheckBridgeCount(0, TEXT("no_living_bridge_left"));
			Finish(TEXT("all_steps_done"));
		}
		break;
	}
}

void UBridgeLayerTestSubsystem::TickAfterVehicleDeath()
{
	if (GetSecondsInStep() < BridgeLayerTestPrivate::AfterDeathSeconds)
	{
		return;
	}
	const bool bWasStillLaunching = M_KillAtSeconds < AssaultBridgeShape::LaunchSeconds;
	CheckBridgeCount(bWasStillLaunching ? 0 : 1, TEXT("bridge_count_after_vehicle_death"));
	Check(GetHasPathAcross(ERTSNavAgents::Character) != bWasStillLaunching, TEXT("path_after_vehicle_death"));
	Finish(TEXT("vehicle_killed"));
}

void UBridgeLayerTestSubsystem::StartTest()
{
	if (GetSecondsInStep() < BridgeLayerTestPrivate::SettleSeconds)
	{
		return;
	}
	if (not ReadSite())
	{
		Check(false, TEXT("site_argument"), TEXT("pass -BridgeTestSite=X,Y and -BridgeTestYaw=Degrees"));
		Finish(TEXT("no_arguments"));
		return;
	}
	CheckNoPathForAnyone(TEXT("no_path_before"));
	OrderLay();
	EnterNextStep();
}

bool UBridgeLayerTestSubsystem::ReadSite()
{
	using namespace BridgeLayerTestPrivate;
	FString SiteText;
	FString X;
	FString Y;
	// The comma belongs to the value.
	if (not FParse::Value(FCommandLine::Get(), SiteSwitch, SiteText, false) || not SiteText.Split(TEXT(","), &X, &Y))
	{
		return false;
	}
	(void)FParse::Value(FCommandLine::Get(), YawSwitch, M_SiteYaw);
	(void)FParse::Value(FCommandLine::Get(), KillSwitch, M_KillAtSeconds);
	M_Site = FVector(FCString::Atod(*X), FCString::Atod(*Y), GetCentre().Z);
	// Paths and distances count from the side the vehicle stands on.
	const FVector ToSite = M_Site - GetVehicle()->GetActorLocation();
	if (FVector::DotProduct(ToSite, FRotator(0.f, M_SiteYaw, 0.f).Vector()) < 0.f)
	{
		M_SiteYaw += 180.f;
	}
	return true;
}

void UBridgeLayerTestSubsystem::OrderLay()
{
	const ECommandQueueError Error = GetVehicle()->FieldConstruction(
		EFieldConstructionType::GerAssaultBridge, true, M_Site, FRotator(0.f, M_SiteYaw, 0.f), nullptr);
	Check(Error == ECommandQueueError::NoError, TEXT("lay_ordered"), UEnum::GetValueAsString(Error));
}

void UBridgeLayerTestSubsystem::OrderVehicleBack()
{
	using namespace BridgeLayerTestPrivate;
	const ECommandQueueError Error = GetVehicle()->MoveToLocation(GetPointFromSite(-RetreatDistance, RetreatSide), true,
	                                                              GetVehicle()->GetActorRotation());
	Check(Error == ECommandQueueError::NoError, TEXT("move_back_ordered"), UEnum::GetValueAsString(Error));
}

void UBridgeLayerTestSubsystem::InterruptLaunch()
{
	const bool bKills = M_KillAtSeconds > 0.f;
	if (GetSecondsInStep() < (bKills ? M_KillAtSeconds : BridgeLayerTestPrivate::InterruptAtSeconds))
	{
		return;
	}
	EnterNextStep();
	if (bKills)
	{
		bM_HasKilledVehicle = true;
		GetVehicle()->TakeFatalDamage();
		return;
	}
	CheckNoPathForAnyone(TEXT("no_path_during_launch"));
	OrderVehicleBack();
}

void UBridgeLayerTestSubsystem::CheckFirstBridge()
{
	Check(GetHasPathAcross(ERTSNavAgents::LightTank), TEXT("light_vehicles_have_a_path"));
	Check(not GetHasPathAcross(ERTSNavAgents::MediumTank), TEXT("medium_vehicles_have_no_path"));
	Check(not GetHasPathAcross(ERTSNavAgents::HeavyTank), TEXT("heavy_vehicles_have_no_path"));
	int32 Count = 0;
	const ALaidAssaultBridge* const Bridge = FindLivingBridge(Count);
	const float Offset = Bridge ? FVector::Dist2D(Bridge->GetActorLocation(), M_Site) : MAX_flt;
	Check(Offset <= BridgeLayerTestPrivate::MaxBridgeOffsetCm, TEXT("bridge_on_the_spot"),
	      FString::Printf(TEXT("offset=%.0f cm"), Offset));
}

void UBridgeLayerTestSubsystem::DamageBridgeAndOrderPickUp()
{
	int32 Count = 0;
	ALaidAssaultBridge* const Bridge = FindLivingBridge(Count);
	if (not Bridge)
	{
		Check(false, TEXT("bridge_still_there"));
		Finish(TEXT("bridge_lost"));
		return;
	}
	const float HealthBefore = Bridge->GetCurrentHealth();
	// TakeDamage is only public in the engine's own class.
	AActor* const BridgeActor = Bridge;
	BridgeActor->TakeDamage(BridgeLayerTestPrivate::BridgeDamage, FDamageEvent(), nullptr, nullptr);
	M_DamagedHealth = Bridge->GetCurrentHealth();
	Check(M_DamagedHealth < HealthBefore, TEXT("bridge_takes_damage"),
	      FString::Printf(TEXT("%.0f to %.0f"), HealthBefore, M_DamagedHealth));
	const ECommandQueueError Error = GetVehicle()->PickUpBridge(true);
	Check(Error == ECommandQueueError::NoError, TEXT("pick_up_ordered"), UEnum::GetValueAsString(Error));
}

void UBridgeLayerTestSubsystem::CheckSecondBridge()
{
	CheckBridgeCount(1, TEXT("one_bridge_after_second_launch"));
	int32 Count = 0;
	const ALaidAssaultBridge* const Bridge = FindLivingBridge(Count);
	const float NewHealth = Bridge ? Bridge->GetCurrentHealth() : 0.f;
	Check(FMath::IsNearlyEqual(NewHealth, M_DamagedHealth, BridgeLayerTestPrivate::HealthTolerance),
	      TEXT("damage_kept"), FString::Printf(TEXT("%.0f, was %.0f"), NewHealth, M_DamagedHealth));
	OrderVehicleBack();
}

void UBridgeLayerTestSubsystem::SpawnCrosser()
{
	using namespace BridgeLayerTestPrivate;
	FString LightPath;
	if (not FParse::Value(FCommandLine::Get(), LightSwitch, LightPath))
	{
		return;
	}
	const FTransform Start(FRotator(0.f, M_SiteYaw, 0.f), GetPointFromSite(-CrosserDistance, CrosserSide));
	ATrackedTankMaster* const Crosser = Cast<ATrackedTankMaster>(
		FGrenadeTestHelpers::SpawnUnitForPlayer(*GetWorld(), *LightPath, Start, PlayerOwner));
	Check(IsValid(Crosser), TEXT("crosser_spawned"), LightPath);
	M_Crosser = Crosser;
	if (not IsValid(Crosser))
	{
		return;
	}
	const ECommandQueueError Error = Crosser->MoveToLocation(GetPointFromSite(CrosserDistance, 0.f), true,
	                                                         Start.Rotator());
	Check(Error == ECommandQueueError::NoError, TEXT("crossing_ordered"), UEnum::GetValueAsString(Error));
}

void UBridgeLayerTestSubsystem::DestroyBridge()
{
	int32 Count = 0;
	ALaidAssaultBridge* const Bridge = FindLivingBridge(Count);
	const bool bHasCrosser = M_Crosser.IsValid();
	const bool bIsReady = Bridge && (not bHasCrosser || Bridge->GetHasUnitsOnDeck());
	if (not WaitFor(bIsReady, BridgeLayerTestPrivate::MaxDriveSeconds, TEXT("bridge_ready_to_be_destroyed")))
	{
		return;
	}
	Bridge->TriggerDestroyActor(ERTSDeathType::Kinetic);
	if (bHasCrosser)
	{
		Check(not M_Crosser.IsValid() || not M_Crosser->IsUnitAlive(), TEXT("crosser_dies_with_the_bridge"));
	}
}

FVector UBridgeLayerTestSubsystem::GetPointFromSite(const float Forward, const float Right) const
{
	return M_Site + FRotator(0.f, M_SiteYaw, 0.f).RotateVector(FVector(Forward, Right, 0.f));
}

bool UBridgeLayerTestSubsystem::GetHasPathAcross(const ERTSNavAgents Agent) const
{
	using namespace BridgeLayerTestPrivate;
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* const NavData = IsValid(Navigation) ? FindNavData(*Navigation, Agent) : nullptr;
	if (not NavData)
	{
		return false;
	}
	const FVector Extent(200.f, 200.f, 500.f);
	FNavLocation Start;
	FNavLocation End;
	if (not Navigation->ProjectPointToNavigation(GetPointFromSite(-PathEndDistance, 0.f), Start, Extent, NavData)
		|| not Navigation->ProjectPointToNavigation(GetPointFromSite(PathEndDistance, 0.f), End, Extent, NavData))
	{
		return false;
	}
	const URTSNavQueryFilterSettings* const FilterSettings = URTSNavQueryFilterSettings::Get();
	const TSubclassOf<UNavigationQueryFilter> FilterClass = IsValid(FilterSettings)
		                                                        ? FilterSettings->ResolveFilterClassForAgent(Agent)
		                                                        : nullptr;
	FPathFindingQuery Query(nullptr, *NavData, Start.Location, End.Location,
	                        UNavigationQueryFilter::GetQueryFilter(*NavData, nullptr, FilterClass));
	Query.SetAllowPartialPaths(false);
	const FPathFindingResult Result = Navigation->FindPathSync(Query);
	UE_LOG(LogRTSDeployTest, Verbose, TEXT("RTS_DEPLOY path %s from %s to %s: result %d partial %d length %.0f"),
	       *Global_GetRTSNavAgentName(Agent), *Start.Location.ToCompactString(), *End.Location.ToCompactString(),
	       static_cast<int32>(Result.Result), Result.IsPartial() ? 1 : 0,
	       Result.Path.IsValid() ? Result.Path->GetLength() : 0.f);
	return Result.IsSuccessful() && Result.Path.IsValid() && not Result.IsPartial()
		&& Result.Path->GetLength() < FVector::Dist(Start.Location, End.Location) * MaxDetourMlt;
}

void UBridgeLayerTestSubsystem::CheckNoPathForAnyone(const TCHAR* Description)
{
	for (const ERTSNavAgents Agent : {
		     ERTSNavAgents::Character, ERTSNavAgents::LightTank, ERTSNavAgents::MediumTank, ERTSNavAgents::HeavyTank
	     })
	{
		Check(not GetHasPathAcross(Agent), Description, Global_GetRTSNavAgentName(Agent));
	}
}

ALaidAssaultBridge* UBridgeLayerTestSubsystem::FindLivingBridge(int32& OutCount) const
{
	OutCount = 0;
	ALaidAssaultBridge* Found = nullptr;
	for (TActorIterator<ALaidAssaultBridge> It(GetWorld()); It; ++It)
	{
		if (It->IsUnitAlive())
		{
			Found = *It;
			++OutCount;
		}
	}
	return Found;
}

void UBridgeLayerTestSubsystem::CheckBridgeCount(const int32 Expected, const TCHAR* Description)
{
	int32 Count = 0;
	(void)FindLivingBridge(Count);
	Check(Count == Expected, Description, FString::Printf(TEXT("bridges=%d"), Count));
}

#else

void UBridgeLayerTestSubsystem::TickTest() {}

#endif
