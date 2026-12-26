// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCraneYardStation.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/ShieldRail/Storage/ShieldRailStorageSettings.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailCartStation.h"
#include "ShieldRailDropOffSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailCraneYard, Log, All);

namespace ShieldRailCraneYardStationPrivate
{
	constexpr ERTSResourceType Radixite = ERTSResourceType::Resource_Radixite;
	// Radixite per second, for the piles that are shown.
	constexpr double ShownPerSecond = 700.0;

	const UShieldRailDropOffSettings& GetSettings()
	{
		return *GetDefault<UShieldRailDropOffSettings>();
	}
}

AShieldRailCraneYardStation::AShieldRailCraneYardStation()
{
	using namespace ShieldRailCraneYardLayout;
	RailControlPoints = {FVector(-600.0, HoldAcross, 0.0), FVector(0.0, HoldAcross, 0.0), FVector(600.0, HoldAcross, 0.0)};
	bRailIsClosedLoop = false;
	RailHeight = RailTop;
	FUnloadBaySettings Bay;
	Bay.PickPoint = FVector(0.0, HoldAcross, 0.0);
	Bay.DockYaw = 180.f;
	Bay.ApproachDistance = -ApproachDistance;
	BaySettings = {Bay};
	FUnloadBinSettings Bin;
	Bin.Resource = ERTSResourceType::Resource_Radixite;
	// The station only has to know that radixite can go in; the crane finds the bay itself.
	Bin.FallbackLocation = FVector(BayCentres[2], HoldAcross, Floor);
	BinSettings = {Bin};
	bUseOverflowDropOffPoint = true;
	OverflowDropOffPoint = WaitingPlace;
	ExpectedUnloadSeconds = 17.f;
	M_SmallGrab.Speeds = {450.0, 400.0, 400.0, 2.5};
	M_BigGrab.Speeds = {450.0, 450.0, 350.0, 1.6};
}

AShieldRailCraneYardStation* AShieldRailCraneYardStation::SpawnStation(
	AActor& Building, UStaticMeshComponent& BuildingMesh, UResourceDropOff& DropOff)
{
	FActorSpawnParameters Parameters;
	Parameters.Owner = &Building;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform Place(BuildingMesh.GetComponentRotation(), BuildingMesh.GetComponentLocation());
	AShieldRailCraneYardStation* Station =
		Building.GetWorld()->SpawnActor<AShieldRailCraneYardStation>(StaticClass(), Place, Parameters);
	if (not IsValid(Station))
	{
		RTSFunctionLibrary::ReportError(TEXT("Crane yard: could not make its crane."));
		return nullptr;
	}
	Station->TripsPerUnload = ShieldRailCraneYardStationPrivate::GetSettings().HarvesterBites;
	Station->AttachToComponent(&BuildingMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Station->InitUnloadStation(&DropOff, &BuildingMesh);
	DropOff.SetUnloadStation(Station);
	return Station;
}

void AShieldRailCraneYardStation::OnUnloadStationReady()
{
	using namespace ShieldRailCraneYardLayout;
	const UShieldRailDropOffSettings& Settings = ShieldRailCraneYardStationPrivate::GetSettings();
	const UShieldRailStorageSettings& Storage = *GetDefault<UShieldRailStorageSettings>();
	const FVector OnFloor(0.0, 0.0, Floor);
	M_Portal = ShieldRailParts::Add(*this, Settings.YardPortal.LoadSynchronous(), OnFloor);
	M_Girder = ShieldRailParts::Add(*this, Settings.YardGirder.LoadSynchronous(), OnFloor);
	M_GirderLong = ShieldRailParts::Add(*this, Settings.YardGirderLong.LoadSynchronous(), OnFloor);
	M_CrabSmall = ShieldRailParts::Add(*this, Settings.YardCrabSmall.LoadSynchronous());
	M_CrabBig = ShieldRailParts::Add(*this, Settings.YardCrabBig.LoadSynchronous());
	for (const double Along : BayCentres)
	{
		M_Piles.Add(ShieldRailParts::Add(*this, Settings.YardPile.LoadSynchronous(), FVector(Along, BayAcross, Floor)));
	}
	M_Lamps = ShieldRailParts::AddCopies(*this, Settings.LampRadixite.LoadSynchronous());
	FShieldRailGrabDesign Small;
	Small.Head = Storage.GrabHead.LoadSynchronous();
	Small.Jaw = Storage.Jaw.LoadSynchronous();
	Small.Rope = Storage.Rope.LoadSynchronous();
	Small.RadixiteLoad = Settings.GrabLoad.LoadSynchronous();
	Small.Scale = SmallGrabScale;
	M_SmallRig.Create(*this, Small);
	FShieldRailGrabDesign Big;
	Big.Head = Settings.YardClamHead.LoadSynchronous();
	Big.Jaw = Settings.YardClamShell.LoadSynchronous();
	Big.Rope = Storage.Rope.LoadSynchronous();
	Big.RadixiteLoad = Settings.GrabLoad.LoadSynchronous();
	Big.HingeBelowHead = 135.0;
	Big.HingeSpread = 0.0;
	Big.OpenDegrees = 48.0;
	Big.LoadBelowHead = 175.0;
	M_BigRig.Create(*this, Big);
	M_SmallGrab.SetPose({0.0, HoldAcross, SmallTravelHeight, 0.0});
	M_BigGrab.SetPose({0.0, BigRestAcross, BigTravelHeight, 0.0});
	SetCartStop(M_Stop);
	ShowPiles(0.0);
	ShowParts();
}

void AShieldRailCraneYardStation::SetCartStop(const TOptional<FShieldRailCartStop>& Stop)
{
	M_Stop = Stop;
	const bool bNeedsLongGirder = Stop.IsSet() && Stop->bNeedsLongGirder;
	if (IsValid(M_Girder) && IsValid(M_GirderLong))
	{
		M_Girder->SetVisibility(not bNeedsLongGirder);
		M_GirderLong->SetVisibility(bNeedsLongGirder);
	}
}

void AShieldRailCraneYardStation::SetCart(AShieldRailCartStation* Cart)
{
	if (M_Cart.Get() == Cart)
	{
		return;
	}
	if (AShieldRailCartStation* Last = M_Cart.Get())
	{
		Last->KeepClearOfBin(INDEX_NONE);
	}
	M_Cart = Cart;
}

int32 AShieldRailCraneYardStation::GetStored() const
{
	const UResourceDropOff* DropOff = GetDropOff();
	return IsValid(DropOff) ? DropOff->GetDropOffAmountStored(ShieldRailCraneYardStationPrivate::Radixite) : 0;
}

double AShieldRailCraneYardStation::GetDropAlong(const int32 Extra) const
{
	using namespace ShieldRailCraneYardLayout;
	const int32 BayCapacity = ShieldRailCraneYardStationPrivate::GetSettings().BayCapacity;
	const double Centre = BayCentres[GetBayToFill(GetStored() + Extra, BayCapacity)];
	return FMath::Clamp(Centre, -LargestAlong, LargestAlong);
}

void AShieldRailCraneYardStation::TickUnloadStation(const float DeltaSeconds)
{
	if (M_SmallGrab.GetIsIdle() && M_BigGrab.GetIsIdle())
	{
		bM_IsBigGrabBusy = false;
		StartNextJob();
	}
	FShieldRailGrab& Working = bM_IsBigGrabBusy ? M_BigGrab : M_SmallGrab;
	const EShieldRailGrabEvent Event = Working.Tick(DeltaSeconds);
	if (Event == EShieldRailGrabEvent::Bite)
	{
		bM_IsBigGrabBusy ? BiteFromCart() : M_SmallGrab.SetIsCarrying(GetIsBayDocked(0));
	}
	if (Event == EShieldRailGrabEvent::Release)
	{
		if (bM_IsBigGrabBusy)
		{
			DropCartLoad();
		}
		else
		{
			DeliverBayChunk(0, GetActorTransform().TransformPositionNoScale(
				                FVector(M_SmallGrab.GetPose().Along, M_SmallGrab.GetPose().Across,
				                        ShieldRailCraneYardLayout::SmallDropHeight)));
		}
	}
	// The other grab rides along on the same portal, back to its own end of the girder.
	FShieldRailGrab& Resting = bM_IsBigGrabBusy ? M_SmallGrab : M_BigGrab;
	const double BigRest = M_Stop.IsSet() ? M_Stop->Across : ShieldRailCraneYardLayout::BigRestAcross;
	const double RestAcross = bM_IsBigGrabBusy ? ShieldRailCraneYardLayout::HoldAcross : BigRest;
	FShieldRailGrabPose Pose = Resting.GetPose();
	Pose.Along = Working.GetPose().Along;
	Pose.Across = FMath::FInterpConstantTo(Pose.Across, RestAcross, 1.0, Resting.Speeds.Across * DeltaSeconds);
	Resting.SetPose(Pose);
	ShowPiles(DeltaSeconds);
	ShowParts();
}

void AShieldRailCraneYardStation::StartNextJob()
{
	const bool bHasStarted = bM_WasHarvesterLast
		                         ? TryStartCartJob() || TryStartHarvesterJob()
		                         : TryStartHarvesterJob() || TryStartCartJob();
	const FShieldRailGrabPose& Pose = M_SmallGrab.GetPose();
	const bool bIsHome = FMath::IsNearlyZero(Pose.Along, 1.0) &&
		FMath::IsNearlyEqual(Pose.Across, ShieldRailCraneYardLayout::HoldAcross, 1.0);
	if (not bHasStarted && not bIsHome)
	{
		// Over the lane, ready for the next one.
		M_SmallGrab.GoTo(0.0, ShieldRailCraneYardLayout::HoldAcross, ShieldRailCraneYardLayout::SmallTravelHeight);
	}
}

bool AShieldRailCraneYardStation::TryStartHarvesterJob()
{
	using namespace ShieldRailCraneYardLayout;
	const UHarvester* Harvester = GetIsBayDocked(0) ? GetBayHarvester(0) : nullptr;
	if (Harvester == nullptr)
	{
		return false;
	}
	const FVector Hold = GetActorTransform().InverseTransformPositionNoScale(Harvester->GetCargoWorldLocation());
	FShieldRailGrabJob Job;
	Job.PickAlong = FMath::Clamp(Hold.X, -LargestAlong, LargestAlong);
	Job.PickAcross = Hold.Y;
	Job.PickHeight = Hold.Z + SmallHeadAboveHold;
	Job.DropAlong = GetDropAlong(0);
	Job.DropAcross = BayAcross;
	Job.DropHeight = SmallDropHeight;
	Job.TravelHeight = SmallTravelHeight;
	M_SmallGrab.StartJob(Job);
	bM_WasHarvesterLast = true;
	return true;
}

bool AShieldRailCraneYardStation::TryStartCartJob()
{
	using namespace ShieldRailCraneYardLayout;
	AShieldRailCartStation* Cart = M_Cart.Get();
	const UResourceDropOff* DropOff = GetDropOff();
	if (not IsValid(Cart) || not IsValid(DropOff) ||
		DropOff->GetDropOffCapacity(ShieldRailCraneYardStationPrivate::Radixite) <= 0)
	{
		return false;
	}
	for (int32 Bin = 0; Bin < FShieldRailCartCargo::BinCount; ++Bin)
	{
		const FShieldRailCartLoad& Load = Cart->GetCargo().Bins[Bin];
		if (Load.GetIsEmpty() || Load.Resource != ShieldRailCraneYardStationPrivate::Radixite)
		{
			continue;
		}
		Cart->KeepClearOfBin(Bin);
		if (not Cart->GetIsAtRest())
		{
			// Its own portal still has to get out of the way.
			return false;
		}
		const FVector Place = GetActorTransform().InverseTransformPositionNoScale(Cart->GetBinLocation(Bin));
		FShieldRailGrabJob Job;
		Job.PickAlong = FMath::Clamp(Place.X, -LargestAlong, LargestAlong);
		Job.PickAcross = Place.Y;
		Job.PickHeight = BigPickHeight;
		Job.DropAlong = GetDropAlong(0);
		Job.DropAcross = BayAcross;
		Job.DropHeight = BigDropHeight;
		Job.TravelHeight = BigTravelHeight;
		M_BigBin = Bin;
		M_BigGrab.StartJob(Job);
		bM_IsBigGrabBusy = true;
		bM_WasHarvesterLast = false;
		return true;
	}
	return false;
}

void AShieldRailCraneYardStation::BiteFromCart()
{
	AShieldRailCartStation* Cart = M_Cart.Get();
	const UResourceDropOff* DropOff = GetDropOff();
	if (not IsValid(Cart) || not IsValid(DropOff))
	{
		return;
	}
	M_BigLoad = Cart->TakeOut(M_BigBin, DropOff->GetDropOffCapacity(ShieldRailCraneYardStationPrivate::Radixite));
	M_BigGrab.SetIsCarrying(M_BigLoad > 0);
}

void AShieldRailCraneYardStation::DropCartLoad()
{
	UResourceDropOff* DropOff = GetDropOff();
	if (M_BigLoad <= 0 || not IsValid(DropOff))
	{
		return;
	}
	const FShieldRailGrabPose& Pose = M_BigGrab.GetPose();
	const FVector Place = GetActorTransform().TransformPositionNoScale(FVector(Pose.Along, Pose.Across, Pose.Height));
	const int32 Total = M_BigLoad;
	M_BigLoad = DropOff->DropOffResourcesFromCrane(ShieldRailCraneYardStationPrivate::Radixite, Total, Place);
	UE_LOG(LogShieldRailCraneYard, Log, TEXT("SHIELD_RAIL_YARD_FROM_CART yard=%s amount=%d left=%d stored=%d"),
	       *GetNameSafe(GetOwner()), Total - M_BigLoad, M_BigLoad, GetStored());
	GiveBackLoad();
}

void AShieldRailCraneYardStation::GiveBackLoad()
{
	if (M_BigLoad <= 0)
	{
		return;
	}
	if (AShieldRailCartStation* Cart = M_Cart.Get())
	{
		M_BigLoad = Cart->PutBack(ShieldRailCraneYardStationPrivate::Radixite, M_BigLoad);
	}
	if (M_BigLoad > 0)
	{
		UHarvester::SpawnPack(*GetWorld(), ShieldRailCraneYardStationPrivate::Radixite, M_BigLoad, GetActorLocation());
	}
	M_BigLoad = 0;
}

void AShieldRailCraneYardStation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		GiveBackLoad();
		SetCart(nullptr);
	}
	Super::EndPlay(EndPlayReason);
}

void AShieldRailCraneYardStation::ShowParts() const
{
	using namespace ShieldRailCraneYardLayout;
	const FShieldRailGrabPose& Small = M_SmallGrab.GetPose();
	const FShieldRailGrabPose& Big = M_BigGrab.GetPose();
	const FVector OnFloor(Small.Along, 0.0, Floor);
	M_Portal->SetRelativeLocation(OnFloor);
	M_Girder->SetRelativeLocation(OnFloor);
	M_GirderLong->SetRelativeLocation(OnFloor);
	const FVector SmallCrab(Small.Along, Small.Across, RailTop);
	const FVector BigCrab(Small.Along, Big.Across, RailTop);
	M_CrabSmall->SetRelativeLocation(SmallCrab);
	M_CrabBig->SetRelativeLocation(BigCrab);
	const auto GetLoad = [](const FShieldRailGrab& Grab)
	{
		return Grab.GetIsCarrying() ? ERTSResourceType::Resource_Radixite : ERTSResourceType::Resource_None;
	};
	M_SmallRig.Place(SmallCrab, Small.Height, Small.Jaw, GetLoad(M_SmallGrab));
	M_BigRig.Place(BigCrab, Big.Height, Big.Jaw, GetLoad(M_BigGrab));
}

void AShieldRailCraneYardStation::ShowPiles(const double Seconds)
{
	using namespace ShieldRailCraneYardLayout;
	const double Stored = GetStored();
	const double Last = M_ShownStock;
	M_ShownStock = Last < 0.0
		               ? Stored
		               : FMath::FInterpConstantTo(Last, Stored, Seconds, ShieldRailCraneYardStationPrivate::ShownPerSecond);
	if (M_ShownStock == Last)
	{
		return;
	}
	const int32 BayCapacity = ShieldRailCraneYardStationPrivate::GetSettings().BayCapacity;
	int32 LitCount = 0;
	for (int32 Bay = 0; Bay < BayCount; ++Bay)
	{
		const double Fill = GetBayFill(Bay, FMath::RoundToInt32(M_ShownStock), BayCapacity);
		M_Piles[Bay]->SetVisibility(Fill > 0.0);
		M_Piles[Bay]->SetRelativeLocation(FVector(BayCentres[Bay], BayAcross, Floor - (1.0 - Fill) * PileDepth));
		LitCount += FMath::CeilToInt32(Fill * LampCount);
	}
	if (LitCount == M_LitCount)
	{
		return;
	}
	M_LitCount = LitCount;
	M_Lamps->ClearInstances();
	for (int32 Lamp = 0; Lamp < LitCount; ++Lamp)
	{
		const double Along = BayCentres[Lamp / LampCount] + (Lamp % LampCount - (LampCount - 1) * 0.5) * LampSpacing;
		M_Lamps->AddInstance(FTransform(FVector(Along, LampAcross, LampHeight)));
	}
}
