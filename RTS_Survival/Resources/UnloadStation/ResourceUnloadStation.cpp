// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
DEFINE_LOG_CATEGORY_STATIC(LogRTSUnloadStation, Log, All);
namespace UnloadStationPrivate
{
	// A rail pass counts as "over a bin" when it comes this close to the bin socket (cm, horizontal).
	constexpr float BinPassTolerance = 260.f;
	constexpr float BinSearchStep = 8.f;
	constexpr float ArrivalTolerance = 1.f;
	constexpr float Gravity = 980.f;
	// Falling items stop this far above the bin socket, inside the fill.
	constexpr float ItemStopAboveBin = 45.f;
	constexpr float MinTrolleySpeedFraction = 0.2f;

	// The station has no RTS component: it wears the team colour of the building it is attached to. Called once the
	// rig's parts exist, because the building coloured itself long before it spawned the station.
	void SetupTeamColor(AResourceUnloadStation& Station)
	{
		FRTS_TeamColor::RefreshTeamColorForOwningPlayer(&Station, FRTS_TeamColor::ResolveOwner(&Station));
		const AActor* const Building = Station.GetAttachParentActor();
		URTSComponent* const OwnerComponent = IsValid(Building) ? Building->FindComponentByClass<URTSComponent>() : nullptr;
		if (not IsValid(OwnerComponent))
		{
			return;
		}
		OwnerComponent->OnOwningPlayerChanged.RemoveAll(&Station);
		OwnerComponent->OnOwningPlayerChanged.AddWeakLambda(&Station, [&Station](uint8, uint8)
		{
			FRTS_TeamColor::RefreshTeamColorForOwningPlayer(&Station, FRTS_TeamColor::ResolveOwner(&Station));
		});
	}
}
AResourceUnloadStation::AResourceUnloadStation()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	StationRoot = CreateDefaultSubobject<USceneComponent>(TEXT("StationRoot"));
	SetRootComponent(StationRoot);
	RailSpline = CreateDefaultSubobject<USplineComponent>(TEXT("RailSpline"));
	RailSpline->SetupAttachment(StationRoot);
	RailMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RailMesh"));
	RailMeshComponent->SetupAttachment(StationRoot);
	RailMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RailMeshComponent->SetCanEverAffectNavigation(false);
	BuildDefaults();
}
void AResourceUnloadStation::BuildDefaults()
{
	// The Strike Division HQ's loop (concept B, _AssetSource/HQUnloadCrane): outer leg over the bins, round both bays,
	// back across the hood, inner leg over the bins, hairpin above the radixite bin.
	RailControlPoints = {
		FVector(-400.f, -335.f, 0.f), FVector(-43.f, -335.f, 0.f), FVector(300.f, -335.f, 0.f),
		FVector(520.f, -275.f, 0.f), FVector(731.f, -205.f, 0.f), FVector(880.f, -130.f, 0.f),
		FVector(935.f, 30.f, 0.f), FVector(880.f, 200.f, 0.f), FVector(731.f, 262.f, 0.f),
		FVector(560.f, 250.f, 0.f), FVector(445.f, 150.f, 0.f), FVector(385.f, 0.f, 0.f),
		FVector(305.f, -185.f, 0.f), FVector(-43.f, -195.f, 0.f), FVector(-400.f, -195.f, 0.f),
		FVector(-470.f, -265.f, 0.f)
	};
	FUnloadBaySettings LeftBay;
	LeftBay.PickPoint = FVector(731.f, -205.f, 0.f);
	LeftBay.RunDirection = EUnloadTrolleyRunDirection::AgainstRail;
	FUnloadBaySettings RightBay;
	RightBay.PickPoint = FVector(731.f, 262.f, 0.f);
	RightBay.RunDirection = EUnloadTrolleyRunDirection::AlongRail;
	BaySettings = {LeftBay, RightBay};
	FUnloadBinSettings Radixite;
	Radixite.Resource = ERTSResourceType::Resource_Radixite;
	Radixite.SocketName = TEXT("Radixite");
	Radixite.FallbackLocation = FVector(-322.f, -232.f, 25.f);
	FUnloadBinSettings Metal;
	Metal.Resource = ERTSResourceType::Resource_Metal;
	Metal.SocketName = TEXT("Metal");
	Metal.FallbackLocation = FVector(-43.f, -232.f, 25.f);
	BinSettings = {Radixite, Metal};
	// Pz I crystal (34 cm) and Pz I ingot (107 cm) meshes, scaled to a grab-sized load.
	const FVector CrystalScale(0.8f);
	const FVector IngotScale(0.5f);
	CrystalSlots = {
		FTransform(FRotator(15.f, 0.f, 10.f), FVector(-9.f, 0.f, -42.f), CrystalScale),
		FTransform(FRotator(-10.f, 70.f, 0.f), FVector(2.f, 5.f, -38.f), CrystalScale),
		FTransform(FRotator(5.f, 140.f, -15.f), FVector(10.f, -4.f, -44.f), CrystalScale)
	};
	BarSlots = {
		FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, -44.f), IngotScale),
		FTransform(FRotator(0.f, 8.f, 0.f), FVector(2.f, 1.f, -36.f), IngotScale)
	};
}
void AResourceUnloadStation::BeginPlay()
{
	Super::BeginPlay();
	if (IsValid(RailMesh))
	{
		RailMeshComponent->SetStaticMesh(RailMesh);
	}
	BuildRailSpline();
}
void AResourceUnloadStation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// The cargo still on docked harvesters was never credited; they take it elsewhere (not when the world closes).
	for (int32 BayIndex = 0; EndPlayReason == EEndPlayReason::Destroyed && BayIndex < M_Bays.Num(); ++BayIndex)
	{
		if (M_Bays[BayIndex].Harvester.IsValid())
		{
			EndBayUnload(BayIndex, EUnloadEndReason::StationGone);
		}
	}
	Super::EndPlay(EndPlayReason);
}
void AResourceUnloadStation::BuildRailSpline()
{
	using namespace UnloadStationPrivate;
	RailSpline->ClearSplinePoints(false);
	const int32 PointCount = RailControlPoints.Num();
	if (PointCount < 3)
	{
		RTSFunctionLibrary::ReportError("Unload station rail needs at least 3 control points: " + GetName());
		return;
	}
	// Catmull-Rom through the control points, the same formula as build_monorail.py's catmull().
	const int32 SpanCount = bRailIsClosedLoop ? PointCount : PointCount - 1;
	auto PointAt = [this, PointCount](const int32 Index)
	{
		const int32 Wrapped = bRailIsClosedLoop
			                      ? (Index % PointCount + PointCount) % PointCount
			                      : FMath::Clamp(Index, 0, PointCount - 1);
		return FVector2D(RailControlPoints[Wrapped].X, RailControlPoints[Wrapped].Y);
	};
	int32 SplineIndex = 0;
	for (int32 Span = 0; Span < SpanCount; ++Span)
	{
		const FVector2D P0 = PointAt(Span - 1), P1 = PointAt(Span), P2 = PointAt(Span + 1), P3 = PointAt(Span + 2);
		for (int32 Step = 0; Step < RailSubdivisions; ++Step)
		{
			const float T = static_cast<float>(Step) / RailSubdivisions;
			const float T2 = T * T, T3 = T2 * T;
			const FVector2D Point = 0.5f * (2.f * P1 + (-P0 + P2) * T + (2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * T2
				+ (-P0 + 3.f * P1 - 3.f * P2 + P3) * T3);
			RailSpline->AddSplinePoint(FVector(Point.X, Point.Y, RailHeight), ESplineCoordinateSpace::Local, false);
			RailSpline->SetSplinePointType(SplineIndex++, ESplinePointType::Linear, false);
		}
	}
	if (not bRailIsClosedLoop)
	{
		const FVector2D Last = PointAt(PointCount - 1);
		RailSpline->AddSplinePoint(FVector(Last.X, Last.Y, RailHeight), ESplineCoordinateSpace::Local, false);
		RailSpline->SetSplinePointType(SplineIndex, ESplinePointType::Linear, false);
	}
	RailSpline->SetClosedLoop(bRailIsClosedLoop, false);
	RailSpline->UpdateSpline();
}
UResourceDropOff* AResourceUnloadStation::GetDropOff() const
{
	return M_DropOff.Get();
}
void AResourceUnloadStation::InitUnloadStation(UResourceDropOff* DropOff, UStaticMeshComponent* BuildingMesh)
{
	M_DropOff = DropOff;
	M_BuildingMesh = BuildingMesh;
	if (not GetIsValidDropOff())
	{
		return;
	}
	if (RailSpline->GetNumberOfSplinePoints() == 0)
	{
		// Initialised before our own BeginPlay ran (spawned while the world itself begins play).
		if (IsValid(RailMesh))
		{
			RailMeshComponent->SetStaticMesh(RailMesh);
		}
		BuildRailSpline();
	}
	SetupBays();
	M_Trolleys.Reset();
	for (int32 BayIndex = 0; GetUsesTrolleys() && BayIndex < M_Bays.Num(); ++BayIndex)
	{
		CreateTrolley(BayIndex);
	}
	bM_IsStationReady = M_Bays.Num() > 0;
	if (bM_IsStationReady)
	{
		OnUnloadStationReady();
	}
	UnloadStationPrivate::SetupTeamColor(*this);
	UE_LOG(LogRTSUnloadStation, Log, TEXT("RTS_UNLOAD ready station=%s bays=%d rail_cm=%.0f"), *GetName(), M_Bays.Num(),
	       RailSpline->GetSplineLength());
}
FVector AResourceUnloadStation::GetBinWorldLocation(const FUnloadBinSettings& Bin) const
{
	const UStaticMeshComponent* BuildingMesh = M_BuildingMesh.Get();
	if (IsValid(BuildingMesh) && Bin.SocketName != NAME_None && BuildingMesh->DoesSocketExist(Bin.SocketName))
	{
		return BuildingMesh->GetSocketLocation(Bin.SocketName);
	}
	return GetActorTransform().TransformPositionNoScale(Bin.FallbackLocation);
}
void AResourceUnloadStation::SetupBays()
{
	M_Bays.Reset();
	const float RailLength = RailSpline->GetSplineLength();
	for (const FUnloadBaySettings& Settings : BaySettings)
	{
		FUnloadBayState Bay;
		const FVector PickWorld = GetActorTransform().TransformPositionNoScale(Settings.PickPoint);
		const float Key = RailSpline->FindInputKeyClosestToWorldLocation(PickWorld);
		Bay.BayRailDistance = RailSpline->GetDistanceAlongSplineAtSplineInputKey(Key);
		for (const FUnloadBinSettings& Bin : BinSettings)
		{
			FVector BinWorld = GetBinWorldLocation(Bin);
			if (Settings.bUseDropPoint)
			{
				// This bay's own stop on a rail it shares with another crane; the drop height stays the bin's.
				const FVector DropWorld = GetActorTransform().TransformPositionNoScale(Settings.DropPoint);
				BinWorld = FVector(DropWorld.X, DropWorld.Y, BinWorld.Z);
			}
			const float Offset = FindBinOffsetForBay(Bay, Settings, BinWorld);
			if (Offset < 0.f)
			{
				RTSFunctionLibrary::ReportError(FString::Printf(
					TEXT("Unload station %s: the rail never passes over the %s bin for a bay."), *GetName(),
					*Global_GetResourceTypeAsString(Bin.Resource)));
				continue;
			}
			Bay.BinOffsets.Add(Bin.Resource, Offset);
			Bay.BinWorldLocations.Add(Bin.Resource, BinWorld);
		}
		UE_LOG(LogRTSUnloadStation, Log, TEXT("RTS_UNLOAD bay=%d rail_distance=%.0f of %.0f bins=%d"), M_Bays.Num(),
		       Bay.BayRailDistance, RailLength, Bay.BinOffsets.Num());
		M_Bays.Add(MoveTemp(Bay));
	}
}
float AResourceUnloadStation::FindBinOffsetForBay(const FUnloadBayState& Bay, const FUnloadBaySettings& Settings,
                                                  const FVector& BinWorld) const
{
	using namespace UnloadStationPrivate;
	// Walk from the bay in its run direction; the first pass over the bin (closest point of that pass) is the stop.
	const float RailLength = RailSpline->GetSplineLength();
	const float Sign = Settings.RunDirection == EUnloadTrolleyRunDirection::AlongRail ? 1.f : -1.f;
	float BestDistance = TNumericLimits<float>::Max();
	float BestOffset = -1.f;
	for (float Offset = 0.f; Offset < RailLength; Offset += BinSearchStep)
	{
		const float RailDistance = WrapRailDistance(Bay.BayRailDistance + Sign * Offset);
		const FVector Point = RailSpline->GetLocationAtDistanceAlongSpline(RailDistance, ESplineCoordinateSpace::World);
		const float Distance2D = FVector::Dist2D(Point, BinWorld);
		if (Distance2D < BestDistance && Distance2D < BinPassTolerance)
		{
			BestDistance = Distance2D;
			BestOffset = Offset;
			continue;
		}
		if (BestOffset >= 0.f && Distance2D > BestDistance)
		{
			// Moving away again: the first pass is over.
			return BestOffset;
		}
	}
	return BestOffset;
}

UStaticMeshComponent* AResourceUnloadStation::CreatePart(UStaticMesh* Mesh, USceneComponent* Parent, const FName Name)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, Name);
	Part->SetStaticMesh(Mesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->SetupAttachment(Parent);
	Part->RegisterComponent();
	AddInstanceComponent(Part);
	return Part;
}

void AResourceUnloadStation::CreateTrolley(const int32 BayIndex)
{
	FUnloadTrolley Trolley;
	Trolley.BayIndex = BayIndex;
	Trolley.Offset = BaySettings[BayIndex].ParkOffset;
	Trolley.TargetOffset = Trolley.Offset;
	const FString Prefix = FString::Printf(TEXT("Trolley%d_"), BayIndex);
	UStaticMeshComponent* Body = CreatePart(TrolleyBodyMesh, StationRoot, FName(Prefix + TEXT("Body")));
	UStaticMeshComponent* Rope = CreatePart(RopeMesh, Body, FName(Prefix + TEXT("Rope")));
	UStaticMeshComponent* Head = CreatePart(GrabHeadMesh, Body, FName(Prefix + TEXT("Head")));
	UStaticMeshComponent* JawRight = CreatePart(JawMesh, Head, FName(Prefix + TEXT("JawR")));
	UStaticMeshComponent* JawLeft = CreatePart(JawMesh, Head, FName(Prefix + TEXT("JawL")));
	Body->SetUsingAbsoluteRotation(true);
	Rope->SetRelativeLocation(FVector(0.f, 0.f, -RopeTopBelowRail));
	JawRight->SetRelativeLocation(FVector(0.f, JawHingeSpread, -JawHingeBelowHead));
	JawLeft->SetRelativeLocation(FVector(0.f, -JawHingeSpread, -JawHingeBelowHead));
	Trolley.Body = Body;
	Trolley.Rope = Rope;
	Trolley.Head = Head;
	Trolley.JawLeft = JawLeft;
	Trolley.JawRight = JawRight;
	for (int32 Index = 0; Index < CrystalSlots.Num(); ++Index)
	{
		UStaticMeshComponent* Item = CreatePart(CrystalMesh, Head, FName(Prefix + FString::Printf(TEXT("Crystal%d"), Index)));
		Item->SetRelativeTransform(CrystalSlots[Index]);
		Item->SetVisibility(false);
		Trolley.Crystals.Add(Item);
	}
	for (int32 Index = 0; Index < BarSlots.Num(); ++Index)
	{
		UStaticMeshComponent* Item = CreatePart(BarMesh, Head, FName(Prefix + FString::Printf(TEXT("Bar%d"), Index)));
		Item->SetRelativeTransform(BarSlots[Index]);
		Item->SetVisibility(false);
		Trolley.Bars.Add(Item);
	}
	M_Trolleys.Add(MoveTemp(Trolley));
	OnTrolleyCreated(M_Trolleys.Last());
	UpdateTrolleyVisuals(M_Trolleys.Last());
}

float AResourceUnloadStation::WrapRailDistance(const float Distance) const
{
	const float RailLength = RailSpline->GetSplineLength();
	if (RailLength <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	if (not bRailIsClosedLoop)
	{
		return FMath::Clamp(Distance, 0.f, RailLength);
	}
	return FMath::Fmod(FMath::Fmod(Distance, RailLength) + RailLength, RailLength);
}

float AResourceUnloadStation::GetRailDistanceForOffset(const FUnloadTrolley& Trolley) const
{
	const FUnloadBaySettings& Settings = BaySettings[Trolley.BayIndex];
	const float Sign = Settings.RunDirection == EUnloadTrolleyRunDirection::AlongRail ? 1.f : -1.f;
	return WrapRailDistance(M_Bays[Trolley.BayIndex].BayRailDistance + Sign * Trolley.Offset);
}

float AResourceUnloadStation::GetTravelHeadZ(const int32 BayIndex) const
{
	const float BayRaise = BaySettings.IsValidIndex(BayIndex) ? BaySettings[BayIndex].RailHeightOffset : 0.f;
	return GetActorLocation().Z + RailHeight + BayRaise - HeadTravelBelowRail;
}

// ---------------------------------------------------------------------------------------------------------------- bays

EUnloadBayReservation AResourceUnloadStation::TryReserveBay(UHarvester& Harvester, int32& OutBayIndex)
{
	if (not bM_IsStationReady)
	{
		// Not set up yet (it pops in after the deploy): wait for it. Set up without bays: the drop-off's old way.
		return M_DropOff.IsValid() ? EUnloadBayReservation::Unavailable : EUnloadBayReservation::AllBaysTaken;
	}
	for (int32 BayIndex = 0; BayIndex < M_Bays.Num(); ++BayIndex)
	{
		if (M_Bays[BayIndex].Harvester.Get() == &Harvester)
		{
			OutBayIndex = BayIndex;
			return EUnloadBayReservation::Reserved;
		}
	}
	PurgeWaitQueue();
	const int32 QueuePosition = M_WaitingHarvesters.IndexOfByPredicate([&Harvester](const FUnloadStationWaiter& Waiter)
	{
		return Waiter.Harvester.Get() == &Harvester;
	});
	// Harvesters that queued earlier get the free bays first; one that is not queued comes after all of them.
	const int32 HarvestersAhead = QueuePosition == INDEX_NONE ? M_WaitingHarvesters.Num() : QueuePosition;
	if (HarvestersAhead >= GetFreeBayCount())
	{
		return EUnloadBayReservation::AllBaysTaken;
	}
	// The bay whose pick point is nearest, so harvesters from the left take the left bay.
	int32 BestBay = INDEX_NONE;
	float BestDistance = TNumericLimits<float>::Max();
	const FVector HarvesterLocation = IsValid(Harvester.GetOwner()) ? Harvester.GetOwner()->GetActorLocation() : FVector::ZeroVector;
	for (int32 BayIndex = 0; BayIndex < M_Bays.Num(); ++BayIndex)
	{
		if (M_Bays[BayIndex].Harvester.IsValid())
		{
			continue;
		}
		const float Distance = FVector::DistSquared2D(GetBayPickWorldLocation(BayIndex), HarvesterLocation);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			BestBay = BayIndex;
		}
	}
	if (BestBay == INDEX_NONE)
	{
		return EUnloadBayReservation::AllBaysTaken;
	}
	FUnloadBayState& Bay = M_Bays[BestBay];
	Bay.Harvester = &Harvester;
	Bay.bIsDocked = false;
	Bay.ChunkAmount = 0;
	OutBayIndex = BestBay;
	LeaveWaitQueue(&Harvester);
	UE_LOG(LogRTSUnloadStation, Log, TEXT("RTS_UNLOAD reserved bay=%d harvester=%s waited=%d still_waiting=%d"), BestBay,
	       *GetNameSafe(Harvester.GetOwner()), QueuePosition == INDEX_NONE ? 0 : 1, M_WaitingHarvesters.Num());
	return EUnloadBayReservation::Reserved;
}

bool AResourceUnloadStation::GetUnloadsResourceByCrane(const ERTSResourceType Resource) const
{
	if (bM_IsStationReady)
	{
		return GetCanUnloadResource(Resource);
	}
	if (M_DropOff.IsValid())
	{
		// Set up, but without bays (TryReserveBay says Unavailable).
		return false;
	}
	return BinSettings.ContainsByPredicate([Resource](const FUnloadBinSettings& Bin)
	{
		return Bin.Resource == Resource;
	});
}

bool AResourceUnloadStation::GetRefusesHarvesterCargo(const ERTSResourceType Resource) const
{
	if (bM_IsStationReady)
	{
		return not GetCanUnloadResource(Resource);
	}
	if (M_DropOff.IsValid())
	{
		// Set up without bays: the drop-off point takes every cargo.
		return false;
	}
	return not BinSettings.ContainsByPredicate([Resource](const FUnloadBinSettings& Bin)
	{
		return Bin.Resource == Resource;
	});
}

int32 AResourceUnloadStation::JoinWaitQueue(UHarvester& Harvester)
{
	PurgeWaitQueue();
	const FUnloadStationWaiter* Existing = M_WaitingHarvesters.FindByPredicate(
		[&Harvester](const FUnloadStationWaiter& Waiter)
		{
			return Waiter.Harvester.Get() == &Harvester;
		});
	if (Existing != nullptr)
	{
		return Existing->Slot;
	}
	// The lowest slot nobody stands in: a slot freed by a harvester that got its bay is filled again.
	int32 Slot = 0;
	while (M_WaitingHarvesters.ContainsByPredicate([Slot](const FUnloadStationWaiter& Waiter)
	{
		return Waiter.Slot == Slot;
	}))
	{
		++Slot;
	}
	FUnloadStationWaiter Waiter;
	Waiter.Harvester = &Harvester;
	Waiter.Slot = Slot;
	M_WaitingHarvesters.Add(Waiter);
	UE_LOG(LogRTSUnloadStation, Log, TEXT("RTS_UNLOAD queued harvester=%s slot=%d waiting=%d"),
	       *GetNameSafe(Harvester.GetOwner()), Slot, M_WaitingHarvesters.Num());
	return Slot;
}

void AResourceUnloadStation::LeaveWaitQueue(const UHarvester* Harvester)
{
	M_WaitingHarvesters.RemoveAll([Harvester](const FUnloadStationWaiter& Waiter)
	{
		return Waiter.Harvester.Get() == Harvester;
	});
}

TArray<FVector> AResourceUnloadStation::GetWaitingHarvesterLocations() const
{
	TArray<FVector> Locations;
	Locations.Reserve(M_WaitingHarvesters.Num());
	for (const FUnloadStationWaiter& Waiter : M_WaitingHarvesters)
	{
		const UHarvester* Harvester = Waiter.Harvester.Get();
		if (not IsValid(Harvester) || Harvester->GetWaitingUnloadStation() != this)
		{
			continue;
		}
		const AActor* Vehicle = Harvester->GetOwner();
		if (IsValid(Vehicle))
		{
			Locations.Add(Vehicle->GetActorLocation());
		}
	}
	return Locations;
}

void AResourceUnloadStation::PurgeWaitQueue()
{
	M_WaitingHarvesters.RemoveAll([this](const FUnloadStationWaiter& Waiter)
	{
		const UHarvester* Harvester = Waiter.Harvester.Get();
		return not IsValid(Harvester) || not Harvester->GetIsQueuedAtUnloadStation(*this);
	});
}

int32 AResourceUnloadStation::GetFreeBayCount() const
{
	int32 FreeBays = 0;
	for (const FUnloadBayState& Bay : M_Bays)
	{
		FreeBays += Bay.Harvester.IsValid() ? 0 : 1;
	}
	return FreeBays;
}

FVector AResourceUnloadStation::GetWaitingLocation(const int32 Slot) const
{
	const FTransform StationTransform(GetActorRotation(), GetActorLocation());
	// A station whose old drop-off point lies in its bay picked the overflow point clear of the bay: wait there.
	const FVector FirstSlotLocal = bUseOverflowDropOffPoint ? OverflowDropOffPoint : WaitingPoint;
	FVector Location = StationTransform.TransformPosition(FirstSlotLocal);
	FVector AwayFromStation = (Location - GetActorLocation()).GetSafeNormal2D();
	if (AwayFromStation.IsNearlyZero())
	{
		AwayFromStation = GetActorForwardVector().GetSafeNormal2D();
	}
	Location += AwayFromStation * WaitingSlotSpacing * FMath::Max(0, Slot);
	// The harvester projects it onto its navmesh, as it does the bay approach.
	Location.Z = GetActorLocation().Z;
	return Location;
}

namespace UnloadStationWaitEstimatePrivate
{
	// From claiming a bay to docking in it: the drive to the approach, the reverse and the guided slide (~10 s measured).
	constexpr float BayDockingSeconds = 12.f;
}

void AResourceUnloadStation::RegisterInboundHarvester(UHarvester& Harvester)
{
	M_InboundHarvesters.RemoveAll([this](const TWeakObjectPtr<UHarvester>& Inbound)
	{
		return not Inbound.IsValid() || not Inbound->GetIsDrivingInToUnloadStation(*this);
	});
	M_InboundHarvesters.AddUnique(&Harvester);
}

float AResourceUnloadStation::GetEstimatedBayWaitSeconds(const UHarvester& Harvester) const
{
	using namespace UnloadStationWaitEstimatePrivate;
	if (not bM_IsStationReady)
	{
		// Popping in after the deploy, or set up without bays (the drop-off's old way, no wait).
		return M_DropOff.IsValid() ? 0.f : GetExpectedUnloadSeconds();
	}
	if (M_Bays.Num() == 0 || M_Bays.ContainsByPredicate([&Harvester](const FUnloadBayState& Bay)
	{
		return Bay.Harvester.Get() == &Harvester;
	}))
	{
		return 0.f;
	}
	TArray<float> SecondsUntilFree = GetSecondsUntilBaysFree();
	const float SecondsPerHarvester = GetExpectedUnloadSeconds() + BayDockingSeconds;
	const int32 HarvestersAhead = GetHarvestersAheadOf(Harvester);
	for (int32 Ahead = 0; Ahead < HarvestersAhead; ++Ahead)
	{
		int32 FirstFreeBay = 0;
		for (int32 BayIndex = 1; BayIndex < SecondsUntilFree.Num(); ++BayIndex)
		{
			FirstFreeBay = SecondsUntilFree[BayIndex] < SecondsUntilFree[FirstFreeBay] ? BayIndex : FirstFreeBay;
		}
		SecondsUntilFree[FirstFreeBay] += SecondsPerHarvester;
	}
	return FMath::Min(SecondsUntilFree);
}

TArray<float> AResourceUnloadStation::GetSecondsUntilBaysFree() const
{
	using namespace UnloadStationWaitEstimatePrivate;
	const float UnloadSeconds = GetExpectedUnloadSeconds();
	TArray<float> SecondsUntilFree;
	SecondsUntilFree.Reserve(M_Bays.Num());
	for (const FUnloadBayState& Bay : M_Bays)
	{
		const UHarvester* BayHarvester = Bay.Harvester.Get();
		if (not IsValid(BayHarvester))
		{
			SecondsUntilFree.Add(0.f);
			continue;
		}
		// Docked: the cargo left on board says how much of the unload remains. Still on the way: docking and all of it.
		SecondsUntilFree.Add(Bay.bIsDocked
			                     ? UnloadSeconds * BayHarvester->GetCraneCargoFillFraction()
			                     : BayDockingSeconds + UnloadSeconds);
	}
	return SecondsUntilFree;
}

int32 AResourceUnloadStation::GetHarvestersAheadOf(const UHarvester& Harvester) const
{
	int32 WaitersAhead = 0;
	for (const FUnloadStationWaiter& Waiter : M_WaitingHarvesters)
	{
		const UHarvester* Waiting = Waiter.Harvester.Get();
		if (Waiting == &Harvester)
		{
			// Queued: free bays go to those who queued earlier, in order (TryReserveBay).
			return WaitersAhead;
		}
		WaitersAhead += IsValid(Waiting) && Waiting->GetIsQueuedAtUnloadStation(*this) ? 1 : 0;
	}
	const FVector StationLocation = GetActorLocation();
	const float AskerDistance = IsValid(Harvester.GetOwner())
		                            ? FVector::Dist2D(Harvester.GetOwner()->GetActorLocation(), StationLocation)
		                            : 0.f;
	int32 InboundAhead = 0;
	for (const TWeakObjectPtr<UHarvester>& Inbound : M_InboundHarvesters)
	{
		const UHarvester* Driving = Inbound.Get();
		if (not IsValid(Driving) || Driving == &Harvester || not Driving->GetIsDrivingInToUnloadStation(*this)
			|| not IsValid(Driving->GetOwner()))
		{
			continue;
		}
		InboundAhead += FVector::Dist2D(Driving->GetOwner()->GetActorLocation(), StationLocation) < AskerDistance ? 1 : 0;
	}
	return WaitersAhead + InboundAhead;
}

bool AResourceUnloadStation::GetIsHarvesterComing() const
{
	return GetWaitingHarvesterCount() > 0 ||
		M_InboundHarvesters.ContainsByPredicate([this](const TWeakObjectPtr<UHarvester>& Inbound)
		{
			return Inbound.IsValid() && Inbound->GetIsDrivingInToUnloadStation(*this);
		});
}

int32 AResourceUnloadStation::GetWaitingHarvesterCount() const
{
	int32 Count = 0;
	for (const FUnloadStationWaiter& Waiter : M_WaitingHarvesters)
	{
		const UHarvester* Harvester = Waiter.Harvester.Get();
		Count += IsValid(Harvester) && Harvester->GetIsQueuedAtUnloadStation(*this) ? 1 : 0;
	}
	return Count;
}

void AResourceUnloadStation::ReleaseBay(const int32 BayIndex, const UHarvester* Harvester)
{
	if (not M_Bays.IsValidIndex(BayIndex) || M_Bays[BayIndex].Harvester.Get() != Harvester)
	{
		return;
	}
	FUnloadBayState& Bay = M_Bays[BayIndex];
	if ((FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld())) && Bay.bIsDocked && IsValid(Bay.Harvester.Get()))
	{
		NetNoteDock(BayIndex, ERTSResourceType::Resource_None, *Bay.Harvester.Get(), 1.f);
	}
	Bay.Harvester.Reset();
	Bay.DropOff.Reset();
	Bay.bIsDocked = false;
	Bay.ChunkAmount = 0;
	UE_LOG(LogRTSUnloadStation, Log, TEXT("RTS_UNLOAD released bay=%d"), BayIndex);
}

bool AResourceUnloadStation::GetDockTransform(const int32 BayIndex, const UHarvester& Harvester,
                                              FTransform& OutDock) const
{
	const AActor* HarvesterActor = Harvester.GetOwner();
	if (not BaySettings.IsValidIndex(BayIndex) || not IsValid(HarvesterActor))
	{
		return false;
	}
	const FUnloadBaySettings& Settings = BaySettings[BayIndex];
	const FVector2D DockPoint = GetHarvesterDockPoint(Harvester);
	const FRotator DockRotationLocal(0.f, Settings.DockYaw, 0.f);
	const FVector DockLocal = Settings.PickPoint - DockRotationLocal.RotateVector(FVector(DockPoint.X, DockPoint.Y, 0.f));
	const FTransform StationTransform(GetActorRotation(), GetActorLocation());
	FVector DockWorld = StationTransform.TransformPosition(DockLocal);
	DockWorld.Z = HarvesterActor->GetActorLocation().Z;
	const FRotator DockRotationWorld(0.f, (StationTransform.GetRotation() * DockRotationLocal.Quaternion()).Rotator().Yaw,
	                                 0.f);
	OutDock = FTransform(DockRotationWorld, DockWorld);
	return true;
}

FVector2D AResourceUnloadStation::GetHarvesterDockPoint(const UHarvester& Harvester) const
{
	const AActor* HarvesterActor = Harvester.GetOwner();
	if (not IsValid(HarvesterActor))
	{
		return FVector2D::ZeroVector;
	}
	const FVector CargoOffset = HarvesterActor->GetActorTransform().InverseTransformPositionNoScale(
		Harvester.GetCargoWorldLocation());
	return FVector2D(CargoOffset.X, CargoOffset.Y);
}

FVector AResourceUnloadStation::GetApproachLocation(const int32 BayIndex, const UHarvester& Harvester) const
{
	FTransform Dock;
	if (not GetDockTransform(BayIndex, Harvester, Dock))
	{
		return GetActorLocation();
	}
	FVector Approach = Dock.GetLocation() + Dock.GetRotation().GetForwardVector() * BaySettings[BayIndex].ApproachDistance;
	// The dock takes the harvester's height, which is far off while it still drives up from a field below the station
	// (Ger_IntroMission's hilltop HQ): the approach is at the station's height instead; the harvester projects it onto
	// its navmesh.
	Approach.Z = GetActorLocation().Z;
	return Approach;
}

void AResourceUnloadStation::OnHarvesterDocked(const int32 BayIndex, UHarvester& Harvester, UResourceDropOff& DropOff,
                                               const ERTSResourceType Resource, const int32 CargoAmount)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not M_Bays.IsValidIndex(BayIndex) || M_Bays[BayIndex].Harvester.Get() != &Harvester)
	{
		Harvester.Crane_OnUnloadEnded(EUnloadEndReason::StationGone);
		return;
	}
	FUnloadBayState& Bay = M_Bays[BayIndex];
	if (not Bay.BinOffsets.Contains(Resource) || CargoAmount <= 0)
	{
		// No bin for this cargo: hand it back to the old drop-off path.
		EndBayUnload(BayIndex, EUnloadEndReason::StationGone);
		return;
	}
	Bay.bIsDocked = true;
	Bay.DropOff = &DropOff;
	Bay.Resource = Resource;
	Bay.ChunkAmount = FMath::DivideAndRoundUp(CargoAmount, FMath::Max(1, TripsPerUnload));
	// A half-full harvester unloads in half the time: the same trips, the rig running twice as fast.
	const float TimeFraction = GetUnloadTimeFraction(Harvester);
	Bay.RigTimeScale = 1.f / TimeFraction;
	if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
	{
		NetNoteDock(BayIndex, Resource, Harvester, TimeFraction);
	}
	Bay.DockedRigSeconds = 0.0;
	// The bay's rig clock runs at RigTimeScale, so any fill measures a full unload's time. Only tiny cargos, which take
	// fewer trips (chunks round up), would measure short.
	const int32 Trips = FMath::DivideAndRoundUp(CargoAmount, FMath::Max(1, Bay.ChunkAmount));
	Bay.bIsMeasuredUnload = Trips == FMath::Max(1, TripsPerUnload);
	UE_LOG(LogRTSUnloadStation, Log, TEXT("RTS_UNLOAD docked bay=%d resource=%s cargo=%d chunk=%d time_fraction=%.3f"),
	       BayIndex, *Global_GetResourceTypeAsString(Resource), CargoAmount, Bay.ChunkAmount, TimeFraction);
}

void AResourceUnloadStation::EndBayUnload(const int32 BayIndex, const EUnloadEndReason Reason)
{
	if (not M_Bays.IsValidIndex(BayIndex))
	{
		return;
	}
	FUnloadBayState& Bay = M_Bays[BayIndex];
	UHarvester* Harvester = Bay.Harvester.Get();
	if (Reason == EUnloadEndReason::CargoEmpty && Bay.bIsDocked && Bay.bIsMeasuredUnload)
	{
		M_MeasuredUnloadSeconds = static_cast<float>(Bay.DockedRigSeconds);
	}
	// Clear first: the harvester's reaction may release the bay or reserve it again.
	if ((FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld())) && Bay.bIsDocked && IsValid(Bay.Harvester.Get()))
	{
		NetNoteDock(BayIndex, ERTSResourceType::Resource_None, *Bay.Harvester.Get(), 1.f);
	}
	Bay.Harvester.Reset();
	Bay.DropOff.Reset();
	Bay.bIsDocked = false;
	Bay.ChunkAmount = 0;
	// The rig parks at normal speed.
	Bay.RigTimeScale = 1.f;
	Bay.bIsMeasuredUnload = false;
	UE_LOG(LogRTSUnloadStation, Log, TEXT("RTS_UNLOAD ended bay=%d reason=%d"), BayIndex, static_cast<int32>(Reason));
	if (not FRTSNetRole::GetIsConnectedClient(*this) && IsValid(Harvester))
	{
		Harvester->Crane_OnUnloadEnded(Reason);
	}
}

float AResourceUnloadStation::GetExpectedUnloadSeconds() const
{
	const float NormalSpeedSeconds = M_MeasuredUnloadSeconds > 0.f ? M_MeasuredUnloadSeconds : ExpectedUnloadSeconds;
	return NormalSpeedSeconds / GetUnloadSpeedMultiplier();
}

float AResourceUnloadStation::GetUnloadSpeedMultiplier() const
{
	// Silent fallback: this runs every tick, and a station without its drop-off is already reported elsewhere.
	if (not M_DropOff.IsValid())
	{
		return M_BaseUnloadSpeedMultiplier;
	}
	return M_BaseUnloadSpeedMultiplier * M_DropOff->GetUnloadSpeedMultiplier();
}

float AResourceUnloadStation::GetUnloadTimeFraction(const UHarvester& Harvester) const
{
	// Matches the UPROPERTY's ClampMin: the rig never runs more than 20x its normal speed.
	constexpr float LowestUnloadTimeFraction = 0.05f;
	const float MinFraction = FMath::Clamp(MinUnloadTimeFraction, LowestUnloadTimeFraction, 1.f);
	return FMath::Clamp(Harvester.GetCraneCargoFillFraction(), MinFraction, 1.f);
}

float AResourceUnloadStation::GetBayRigTimeScale(const int32 BayIndex) const
{
	return M_Bays.IsValidIndex(BayIndex) ? M_Bays[BayIndex].RigTimeScale : 1.f;
}

bool AResourceUnloadStation::GetIsValidBay(const int32 BayIndex) const
{
	return M_Bays.IsValidIndex(BayIndex) && M_Trolleys.IsValidIndex(BayIndex);
}

bool AResourceUnloadStation::GetIsValidDropOff() const
{
	if (M_DropOff.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_DropOff", "GetIsValidDropOff", this);
	return false;
}

bool AResourceUnloadStation::GetCanUnloadResource(const ERTSResourceType Resource) const
{
	for (const FUnloadBayState& Bay : M_Bays)
	{
		if (Bay.BinOffsets.Contains(Resource))
		{
			return true;
		}
	}
	return false;
}

bool AResourceUnloadStation::GetOverflowDropOffLocation(FVector& OutLocation) const
{
	if (not bUseOverflowDropOffPoint)
	{
		return false;
	}
	OutLocation = FTransform(GetActorRotation(), GetActorLocation()).TransformPosition(OverflowDropOffPoint);
	return true;
}

bool AResourceUnloadStation::GetOverflowDropOffPointLocal(FVector& OutLocalPoint) const
{
	if (not bUseOverflowDropOffPoint)
	{
		return false;
	}
	OutLocalPoint = OverflowDropOffPoint;
	return true;
}

const FUnloadBayState* AResourceUnloadStation::GetBayState(const int32 BayIndex) const
{
	return M_Bays.IsValidIndex(BayIndex) ? &M_Bays[BayIndex] : nullptr;
}

bool AResourceUnloadStation::GetIsBayDocked(const int32 BayIndex) const
{
	return M_Bays.IsValidIndex(BayIndex) && M_Bays[BayIndex].bIsDocked;
}

const UHarvester* AResourceUnloadStation::GetBayHarvester(const int32 BayIndex) const
{
	return M_Bays.IsValidIndex(BayIndex) ? M_Bays[BayIndex].Harvester.Get() : nullptr;
}

EUnloadTrolleyPhase AResourceUnloadStation::GetTrolleyPhase(const int32 BayIndex) const
{
	return M_Trolleys.IsValidIndex(BayIndex) ? M_Trolleys[BayIndex].Phase : EUnloadTrolleyPhase::Idle;
}

FVector AResourceUnloadStation::GetTrolleyWorldLocation(const int32 BayIndex) const
{
	if (not GetIsValidBay(BayIndex))
	{
		return FVector::ZeroVector;
	}
	return RailSpline->GetLocationAtDistanceAlongSpline(GetRailDistanceForOffset(M_Trolleys[BayIndex]),
	                                                    ESplineCoordinateSpace::World);
}

FVector AResourceUnloadStation::GetGrabWorldLocation(const int32 BayIndex) const
{
	if (not M_Trolleys.IsValidIndex(BayIndex) || not M_Trolleys[BayIndex].Head.IsValid())
	{
		return FVector::ZeroVector;
	}
	return M_Trolleys[BayIndex].Head->GetComponentLocation();
}

FVector AResourceUnloadStation::GetBayPickWorldLocation(const int32 BayIndex) const
{
	if (not BaySettings.IsValidIndex(BayIndex))
	{
		return GetActorLocation();
	}
	return FTransform(GetActorRotation(), GetActorLocation()).TransformPosition(BaySettings[BayIndex].PickPoint);
}

bool AResourceUnloadStation::GetBayBinWorldLocation(const int32 BayIndex, FVector& OutBinLocation) const
{
	if (not M_Bays.IsValidIndex(BayIndex))
	{
		return false;
	}
	const FUnloadBayState& Bay = M_Bays[BayIndex];
	const FVector* BinWorld = Bay.BinWorldLocations.Find(Bay.Resource);
	if (BinWorld == nullptr)
	{
		return false;
	}
	OutBinLocation = *BinWorld;
	return true;
}

// ------------------------------------------------------------------------------------------------------------ trolleys

void AResourceUnloadStation::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not bM_IsStationReady)
	{
		return;
	}
	// Every rig motion (trolleys, cranes, belt, falling loads) runs on this one scaled time, so the Fast Unload field
	// kit speeds the whole unload up evenly and each load is still credited when it lands. On top of that each bay's
	// rig runs at its RigTimeScale (1 / the docked harvester's cargo fill): a half-full harvester unloads in half the time.
	const float StationDeltaSeconds = DeltaSeconds * GetUnloadSpeedMultiplier();
	M_StationClockSeconds += StationDeltaSeconds;
	for (FUnloadBayState& Bay : M_Bays)
	{
		if (Bay.bIsDocked)
		{
			Bay.DockedRigSeconds += StationDeltaSeconds * Bay.RigTimeScale;
		}
	}
	for (FUnloadTrolley& Trolley : M_Trolleys)
	{
		TickTrolley(Trolley, StationDeltaSeconds * GetBayRigTimeScale(Trolley.BayIndex));
		UpdateTrolleyVisuals(Trolley);
	}
	// Stations without trolleys have one bay (bucket elevator, Soviet crane): their rig runs at its scale.
	TickUnloadStation(StationDeltaSeconds * (GetUsesTrolleys() ? 1.f : GetBayRigTimeScale(0)));
	TickFallingItems(StationDeltaSeconds);
}

void AResourceUnloadStation::EnterPhase(FUnloadTrolley& Trolley, const EUnloadTrolleyPhase NewPhase)
{
	Trolley.Phase = NewPhase;
	Trolley.PhaseSeconds = 0.f;
}

void AResourceUnloadStation::TickTrolley(FUnloadTrolley& Trolley, const float DeltaSeconds)
{
	Trolley.PhaseSeconds += DeltaSeconds;
	const FUnloadBayState& Bay = M_Bays[Trolley.BayIndex];
	const bool bIsPickPhase = Trolley.Phase == EUnloadTrolleyPhase::LoweringToPick
		|| Trolley.Phase == EUnloadTrolleyPhase::Grabbing;
	if (not Bay.bIsDocked && (bIsPickPhase || Trolley.bIsCarryingLoad))
	{
		// The harvester left (new order, died, station gone): nothing was credited for this load, so it vanishes.
		ShowLoad(Trolley, Trolley.LoadResource, false);
		Trolley.bIsCarryingLoad = false;
		Trolley.JawAlpha = 0.f;
		Trolley.TargetHookDrop = 0.f;
		Trolley.TargetOffset = BaySettings[Trolley.BayIndex].ParkOffset;
		EnterPhase(Trolley, EUnloadTrolleyPhase::ReturningToPark);
	}
	if (Trolley.Phase == EUnloadTrolleyPhase::Idle)
	{
		TickTrolleyIdle(Trolley);
		return;
	}
	if (Trolley.Phase == EUnloadTrolleyPhase::Grabbing)
	{
		Trolley.JawAlpha = FMath::Min(1.f, Trolley.JawAlpha + DeltaSeconds / GrabSeconds);
		if (Trolley.JawAlpha >= 0.5f && not Trolley.bIsCarryingLoad)
		{
			Trolley.bIsCarryingLoad = true;
			Trolley.LoadResource = Bay.Resource;
			ShowLoad(Trolley, Bay.Resource, true);
		}
	}
	else if (Trolley.Phase == EUnloadTrolleyPhase::Releasing)
	{
		Trolley.JawAlpha = FMath::Max(0.f, Trolley.JawAlpha - DeltaSeconds / ReleaseSeconds);
	}
	const bool bOffsetArrived = MoveOffsetTowardsTarget(Trolley, DeltaSeconds);
	const bool bHookArrived = MoveHookTowardsTarget(Trolley, DeltaSeconds);
	const bool bJawsDone = (Trolley.Phase != EUnloadTrolleyPhase::Grabbing || Trolley.JawAlpha >= 1.f)
		&& (Trolley.Phase != EUnloadTrolleyPhase::Releasing || Trolley.JawAlpha <= 0.f);
	if (bOffsetArrived && bHookArrived && bJawsDone)
	{
		TickTrolleyArrivals(Trolley);
	}
}

void AResourceUnloadStation::TickTrolleyIdle(FUnloadTrolley& Trolley)
{
	const FUnloadBayState& Bay = M_Bays[Trolley.BayIndex];
	if (Bay.bIsDocked)
	{
		Trolley.TargetOffset = 0.f;
		Trolley.TargetHookDrop = 0.f;
		EnterPhase(Trolley, EUnloadTrolleyPhase::MovingToBay);
	}
}

void AResourceUnloadStation::TickTrolleyArrivals(FUnloadTrolley& Trolley)
{
	switch (Trolley.Phase)
	{
	case EUnloadTrolleyPhase::MovingToBay:
		StartPickAtBay(Trolley);
		return;
	case EUnloadTrolleyPhase::LoweringToPick:
		EnterPhase(Trolley, EUnloadTrolleyPhase::Grabbing);
		return;
	case EUnloadTrolleyPhase::Grabbing:
		Trolley.TargetHookDrop = 0.f;
		EnterPhase(Trolley, EUnloadTrolleyPhase::HoistingFromPick);
		return;
	case EUnloadTrolleyPhase::HoistingFromPick:
		StartRunToBin(Trolley);
		return;
	case EUnloadTrolleyPhase::MovingToBin:
		{
			const FVector* BinWorld = M_Bays[Trolley.BayIndex].BinWorldLocations.Find(Trolley.LoadResource);
			const float BinZ = BinWorld ? BinWorld->Z : GetActorLocation().Z;
			Trolley.TargetHookDrop = FMath::Max(0.f, GetTravelHeadZ(Trolley.BayIndex) - (BinZ + DropHeadAboveBin));
			EnterPhase(Trolley, EUnloadTrolleyPhase::LoweringToDrop);
			return;
		}
	case EUnloadTrolleyPhase::LoweringToDrop:
		EnterPhase(Trolley, EUnloadTrolleyPhase::Releasing);
		ReleaseLoadIntoBin(Trolley);
		return;
	case EUnloadTrolleyPhase::Releasing:
		Trolley.TargetHookDrop = 0.f;
		EnterPhase(Trolley, EUnloadTrolleyPhase::HoistingFromDrop);
		return;
	case EUnloadTrolleyPhase::HoistingFromDrop:
		AfterDropHoisted(Trolley);
		return;
	case EUnloadTrolleyPhase::ReturningToPark:
		EnterPhase(Trolley, EUnloadTrolleyPhase::Idle);
		return;
	case EUnloadTrolleyPhase::Idle:
		return;
	}
}

void AResourceUnloadStation::StartPickAtBay(FUnloadTrolley& Trolley)
{
	const FUnloadBayState& Bay = M_Bays[Trolley.BayIndex];
	const UHarvester* Harvester = Bay.Harvester.Get();
	if (not Bay.bIsDocked || not IsValid(Harvester))
	{
		Trolley.TargetOffset = BaySettings[Trolley.BayIndex].ParkOffset;
		EnterPhase(Trolley, EUnloadTrolleyPhase::ReturningToPark);
		return;
	}
	const float CargoZ = Harvester->GetCargoWorldLocation().Z;
	Trolley.TargetHookDrop = FMath::Max(0.f, GetTravelHeadZ(Trolley.BayIndex) - (CargoZ + PickHeadAboveCargo));
	EnterPhase(Trolley, EUnloadTrolleyPhase::LoweringToPick);
}

void AResourceUnloadStation::StartRunToBin(FUnloadTrolley& Trolley)
{
	const float* BinOffset = M_Bays[Trolley.BayIndex].BinOffsets.Find(Trolley.LoadResource);
	if (BinOffset == nullptr)
	{
		ShowLoad(Trolley, Trolley.LoadResource, false);
		Trolley.bIsCarryingLoad = false;
		Trolley.TargetOffset = BaySettings[Trolley.BayIndex].ParkOffset;
		EnterPhase(Trolley, EUnloadTrolleyPhase::ReturningToPark);
		return;
	}
	Trolley.TargetOffset = *BinOffset;
	EnterPhase(Trolley, EUnloadTrolleyPhase::MovingToBin);
}

void AResourceUnloadStation::ReleaseLoadIntoBin(FUnloadTrolley& Trolley)
{
	const FUnloadBayState& Bay = M_Bays[Trolley.BayIndex];
	DropLoadItems(Trolley);
	Trolley.bIsCarryingLoad = false;
	const FVector* BinWorld = Bay.BinWorldLocations.Find(Trolley.LoadResource);
	const FVector TextLocation = (BinWorld ? *BinWorld : GetActorLocation()) + FVector(0.f, 0.f, BinTextHeight);
	// On CargoEmpty the harvester can drive off while the empty grab goes back up.
	DeliverBayChunk(Trolley.BayIndex, TextLocation);
}

EUnloadChunkResult AResourceUnloadStation::DeliverBayChunk(const int32 BayIndex, const FVector& TextLocation,
                                                           const bool bDeliverAll)
{
	if (not M_Bays.IsValidIndex(BayIndex))
	{
		return EUnloadChunkResult::Stopped;
	}
	const FUnloadBayState& Bay = M_Bays[BayIndex];
	UHarvester* Harvester = Bay.Harvester.Get();
	if (not Bay.bIsDocked || not IsValid(Harvester))
	{
		return EUnloadChunkResult::Stopped;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return EUnloadChunkResult::Delivered;
	}
	bool bStorageFull = false;
	const int32 ChunkAmount = bDeliverAll ? TNumericLimits<int32>::Max() : Bay.ChunkAmount;
	const int32 Delivered = Harvester->Crane_DeliverChunk(ChunkAmount, TextLocation, bStorageFull);
	const int32 CargoLeft = Harvester->GetCraneCargoAmount();
	UE_LOG(LogRTSUnloadStation, Log, TEXT("RTS_UNLOAD delivered bay=%d amount=%d left=%d full=%d"), BayIndex,
	       Delivered, CargoLeft, bStorageFull ? 1 : 0);
	if (bStorageFull)
	{
		EndBayUnload(BayIndex, EUnloadEndReason::StorageFull);
		return EUnloadChunkResult::Stopped;
	}
	if (CargoLeft <= 0)
	{
		EndBayUnload(BayIndex, EUnloadEndReason::CargoEmpty);
		return EUnloadChunkResult::CargoEmpty;
	}
	return EUnloadChunkResult::Delivered;
}

void AResourceUnloadStation::AfterDropHoisted(FUnloadTrolley& Trolley)
{
	const FUnloadBayState& Bay = M_Bays[Trolley.BayIndex];
	if (Bay.bIsDocked && Bay.Harvester.IsValid())
	{
		Trolley.TargetOffset = 0.f;
		EnterPhase(Trolley, EUnloadTrolleyPhase::MovingToBay);
		return;
	}
	Trolley.TargetOffset = BaySettings[Trolley.BayIndex].ParkOffset;
	EnterPhase(Trolley, EUnloadTrolleyPhase::ReturningToPark);
}

bool AResourceUnloadStation::MoveOffsetTowardsTarget(FUnloadTrolley& Trolley, const float DeltaSeconds) const
{
	using namespace UnloadStationPrivate;
	const float Remaining = Trolley.TargetOffset - Trolley.Offset;
	if (FMath::Abs(Remaining) <= ArrivalTolerance)
	{
		Trolley.Offset = Trolley.TargetOffset;
		return true;
	}
	// Ease out over the brake distance, and ease in from the last stop the same way.
	const float Fraction = FMath::Clamp(FMath::Abs(Remaining) / TrolleyBrakeDistance, MinTrolleySpeedFraction, 1.f);
	const float Step = FMath::Min(FMath::Abs(Remaining), TrolleySpeed * Fraction * DeltaSeconds);
	Trolley.Offset += FMath::Sign(Remaining) * Step;
	return false;
}

bool AResourceUnloadStation::MoveHookTowardsTarget(FUnloadTrolley& Trolley, const float DeltaSeconds) const
{
	using namespace UnloadStationPrivate;
	const float Remaining = Trolley.TargetHookDrop - Trolley.HookDrop;
	if (FMath::Abs(Remaining) <= ArrivalTolerance)
	{
		Trolley.HookDrop = Trolley.TargetHookDrop;
		return true;
	}
	const float Fraction = FMath::Clamp(FMath::Abs(Remaining) / 60.f, MinTrolleySpeedFraction, 1.f);
	const float BayHoistMultiplier = BaySettings.IsValidIndex(Trolley.BayIndex)
		                                 ? BaySettings[Trolley.BayIndex].HoistSpeedMultiplier
		                                 : 1.f;
	const float Step = FMath::Min(FMath::Abs(Remaining), HoistSpeed * BayHoistMultiplier * Fraction * DeltaSeconds);
	Trolley.HookDrop += FMath::Sign(Remaining) * Step;
	return false;
}

void AResourceUnloadStation::ShowLoad(FUnloadTrolley& Trolley, const ERTSResourceType Resource, const bool bShow) const
{
	TArray<TWeakObjectPtr<UStaticMeshComponent>>& Items = Resource == ERTSResourceType::Resource_Metal
		                                                      ? Trolley.Bars
		                                                      : Trolley.Crystals;
	const TArray<FTransform>& Slots = Resource == ERTSResourceType::Resource_Metal ? BarSlots : CrystalSlots;
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		UStaticMeshComponent* Item = Items[Index].Get();
		if (not IsValid(Item))
		{
			continue;
		}
		if (bShow && Item->GetAttachParent() != Trolley.Head.Get())
		{
			Item->AttachToComponent(Trolley.Head.Get(), FAttachmentTransformRules::KeepRelativeTransform);
		}
		if (bShow && Slots.IsValidIndex(Index))
		{
			Item->SetRelativeTransform(Slots[Index]);
		}
		Item->SetVisibility(bShow);
	}
}

void AResourceUnloadStation::DropLoadItems(FUnloadTrolley& Trolley)
{
	using namespace UnloadStationPrivate;
	TArray<TWeakObjectPtr<UStaticMeshComponent>>& Items = Trolley.LoadResource == ERTSResourceType::Resource_Metal
		                                                      ? Trolley.Bars
		                                                      : Trolley.Crystals;
	const FVector* BinWorld = M_Bays[Trolley.BayIndex].BinWorldLocations.Find(Trolley.LoadResource);
	const float StopZ = (BinWorld ? BinWorld->Z : GetActorLocation().Z) + ItemStopAboveBin;
	for (const TWeakObjectPtr<UStaticMeshComponent>& WeakItem : Items)
	{
		UStaticMeshComponent* Item = WeakItem.Get();
		if (not IsValid(Item) || not Item->IsVisible())
		{
			continue;
		}
		Item->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		FUnloadFallingItem Falling;
		Falling.Component = Item;
		Falling.HomeParent = Trolley.Head;
		Falling.StopZ = StopZ;
		Falling.TimeScale = GetBayRigTimeScale(Trolley.BayIndex);
		M_FallingItems.Add(Falling);
	}
}

void AResourceUnloadStation::TickFallingItems(const float DeltaSeconds)
{
	using namespace UnloadStationPrivate;
	for (int32 Index = M_FallingItems.Num() - 1; Index >= 0; --Index)
	{
		FUnloadFallingItem& Falling = M_FallingItems[Index];
		UStaticMeshComponent* Item = Falling.Component.Get();
		if (not IsValid(Item))
		{
			M_FallingItems.RemoveAtSwap(Index);
			continue;
		}
		// Falls on its bay's rig time, so it lands before the trolley (sped up for a part-full harvester) grabs again.
		const float ItemDeltaSeconds = DeltaSeconds * Falling.TimeScale;
		Falling.VelocityZ -= Gravity * ItemDeltaSeconds;
		FVector Location = Item->GetComponentLocation();
		Location.Z += Falling.VelocityZ * ItemDeltaSeconds;
		if (Location.Z > Falling.StopZ)
		{
			Item->SetWorldLocation(Location);
			continue;
		}
		// Landed in the fill: hide it and hang it back in the grab for the next load.
		Item->SetVisibility(false);
		if (USceneComponent* HomeParent = Falling.HomeParent.Get())
		{
			Item->AttachToComponent(HomeParent, FAttachmentTransformRules::KeepRelativeTransform);
		}
		M_FallingItems.RemoveAtSwap(Index);
	}
}

void AResourceUnloadStation::UpdateTrolleyVisuals(const FUnloadTrolley& Trolley) const
{
	UStaticMeshComponent* Body = Trolley.Body.Get();
	if (not IsValid(Body))
	{
		return;
	}
	const float RailDistance = GetRailDistanceForOffset(Trolley);
	FVector Location = RailSpline->GetLocationAtDistanceAlongSpline(RailDistance, ESplineCoordinateSpace::World);
	if (BaySettings.IsValidIndex(Trolley.BayIndex))
	{
		Location.Z += BaySettings[Trolley.BayIndex].RailHeightOffset;
	}
	const FVector Direction = RailSpline->GetDirectionAtDistanceAlongSpline(RailDistance, ESplineCoordinateSpace::World);
	Body->SetWorldLocationAndRotation(Location, FRotator(0.f, Direction.Rotation().Yaw, 0.f));
	if (UStaticMeshComponent* Rope = Trolley.Rope.Get())
	{
		const float RopeLength = FMath::Max(1.f, HeadTravelBelowRail - RopeTopBelowRail + Trolley.HookDrop);
		Rope->SetRelativeScale3D(FVector(1.f, 1.f, RopeLength / RopeMeshLength));
	}
	if (UStaticMeshComponent* Head = Trolley.Head.Get())
	{
		Head->SetRelativeLocation(FVector(0.f, 0.f, -(HeadTravelBelowRail + Trolley.HookDrop)));
	}
	const float OpenRadians = FMath::DegreesToRadians(JawOpenAngle * (1.f - Trolley.JawAlpha));
	if (UStaticMeshComponent* JawRight = Trolley.JawRight.Get())
	{
		JawRight->SetRelativeRotation(FQuat(FVector::XAxisVector, OpenRadians));
	}
	if (UStaticMeshComponent* JawLeft = Trolley.JawLeft.Get())
	{
		JawLeft->SetRelativeRotation(FQuat(FVector::ZAxisVector, PI) * FQuat(FVector::XAxisVector, OpenRadians));
	}
}
