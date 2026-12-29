// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWheelStation.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailGrabRig.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailStock.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "ShieldRailHarvestCartSettings.h"

namespace ShieldRailWheelStationPrivate
{
	constexpr ERTSResourceType Radixite = ERTSResourceType::Resource_Radixite;
	// Of ore, at least: a field shows every change of its amount.
	constexpr double SmallestCut = 8.0;
	// Enough to never be the limit; the capacity that goes with it is.
	constexpr int32 AnyYield = 10000;
	constexpr double BeltSpeed = 95.0;
	constexpr double LumpSpacing = 46.0;
	// From the end of the belt through the house to the steep belt before the hopper, and that one.
	constexpr double HiddenWay = 70.0;
	const FVector SteepStart(-120.0, 0.0, 172.0);
	const FVector SteepEnd(-222.0, 0.0, 296.0);
	constexpr int32 LargestLumpCount = 40;
	const FVector LumpScale(0.21, 0.24, 0.3);
	const FVector BucketLumpScale(0.19, 0.4, 0.34);
	constexpr double BucketRadius = 158.0;
	// Of the material of the belt: primitive data after the team colour.
	constexpr int32 ScrollData = 8;
	constexpr int32 MoreTilesData = 9;
	constexpr double StayLength = 100.0;
	constexpr double PileAlong = 0.6;
	constexpr double PileAcross = 1.06;
	constexpr double SmallestPile = 0.2;
	constexpr double PileSpeed = 0.5;

	const UShieldRailHarvestCartSettings& GetSettings()
	{
		return *GetDefault<UShieldRailHarvestCartSettings>();
	}
}

AShieldRailWheelStation* AShieldRailWheelStation::SpawnWheel(
	AShieldRailCar& Car, UShieldRailStock& Stock, const int32 Player)
{
	const FTransform Place(Car.GetActorRotation(), Car.GetActorLocation());
	FActorSpawnParameters Parameters;
	Parameters.Owner = &Car;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldRailWheelStation* Station = Car.GetWorld()->SpawnActor<AShieldRailWheelStation>(StaticClass(), Place, Parameters);
	if (not IsValid(Station))
	{
		RTSFunctionLibrary::ReportError(TEXT("Bucket wheel cart: could not make its machine."));
		return nullptr;
	}
	Station->M_Cargo.RadixiteLoad = ShieldRailWheelStationPrivate::GetSettings().HopperLoad / FShieldRailCartCargo::BinCount;
	Station->M_Cargo.MetalLoad = 0;
	Station->M_Stock = &Stock;
	Station->AttachToComponent(Car.GetChassis(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Station->InitUnloadStation(&Stock, Car.GetChassis());
	if (IsValid(Car.GetTurret()) && IsValid(Station->M_House))
	{
		// The gun turns with the house that it stands on.
		Car.GetTurret()->AttachToComponent(Station->M_House, FAttachmentTransformRules::KeepWorldTransform);
	}
	FRTS_TeamColor::RefreshTeamColorForOwningPlayer(Station, Player);
	FRTS_TeamColor::RefreshTeamColorForOwningPlayer(&Car, Player);
	return Station;
}

void AShieldRailWheelStation::OnUnloadStationReady()
{
	using namespace ShieldRailWheelStationPrivate;
	const UShieldRailHarvestCartSettings& Settings = GetSettings();
	M_House = ShieldRailParts::Add(*this, Settings.House.LoadSynchronous());
	M_BoomRoot = ShieldRailParts::Add(*this, Settings.BoomRoot.LoadSynchronous());
	M_BoomMid = ShieldRailParts::Add(*this, Settings.BoomMid.LoadSynchronous());
	M_BoomTip = ShieldRailParts::Add(*this, Settings.BoomTip.LoadSynchronous());
	M_Wheel = ShieldRailParts::Add(*this, Settings.Wheel.LoadSynchronous());
	M_Belt = ShieldRailParts::Add(*this, Settings.Belt.LoadSynchronous());
	M_Pile = ShieldRailParts::Add(*this, Settings.Pile.LoadSynchronous(), ShieldRailWheelLayout::HopperFloor);
	M_Pile->SetVisibility(false);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		M_Stays.Add(ShieldRailParts::Add(*this, Settings.Stay.LoadSynchronous()));
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		M_JackBeams.Add(ShieldRailParts::Add(*this, Settings.JackBeam.LoadSynchronous()));
		M_JackFeet.Add(ShieldRailParts::Add(*this, Settings.JackFoot.LoadSynchronous()));
	}
	M_OreLumps = ShieldRailParts::AddCopies(*this, Settings.Lump.LoadSynchronous());
	TArray<FTransform> Hidden;
	Hidden.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), LargestLumpCount);
	M_OreLumps->AddInstances(Hidden, false);
	UpdateRoom();
	ShowMachine();
	ShowJacks();
}

FVector AShieldRailWheelStation::GetBinLocation(int32 BinIndex) const
{
	return GetActorTransform().TransformPositionNoScale(ShieldRailWheelLayout::HopperFloor);
}

ACPPResourceMaster* AShieldRailWheelStation::GetField() const
{
	const UResourceComponent* Ore = M_Field.IsValid() ? M_Field->GetResourceComponent() : nullptr;
	return IsValid(Ore) && Ore->StillContainsResources() ? M_Field.Get() : nullptr;
}

void AShieldRailWheelStation::SetField(ACPPResourceMaster* Field)
{
	M_Field = Field;
	if (not IsValid(Field))
	{
		M_Arm.Stow();
		return;
	}
	M_Arm.DigAt(FVector2D(GetActorTransform().InverseTransformPositionNoScale(Field->GetActorLocation())));
}

void AShieldRailWheelStation::TickUnloadStation(float DeltaSeconds)
{
	// Not the time it was given: that runs faster with the field kit for unloading harvesters.
	DeltaSeconds = GetWorld()->GetDeltaSeconds();
	M_SecondsSinceLastLoad += DeltaSeconds;
	const bool bWasStowed = M_Arm.GetIsStowed();
	M_Arm.Tick(DeltaSeconds);
	Dig(DeltaSeconds);
	ShowHopper(DeltaSeconds);
	if (bWasStowed && M_Arm.GetIsStowed() && M_Lumps.IsEmpty())
	{
		return;
	}
	MoveOre(DeltaSeconds);
	ShowMachine();
	ShowJacks();
	ShowOre();
}

void AShieldRailWheelStation::Dig(const double Seconds)
{
	using namespace ShieldRailWheelStationPrivate;
	const ACPPResourceMaster* Field = GetField();
	if (not M_Arm.GetIsDigging() || not IsValid(Field))
	{
		return;
	}
	UResourceComponent* Ore = Field->GetResourceComponent();
	M_DigDebt += GetSettings().DigPerSecond * Seconds;
	if (M_DigDebt < SmallestCut)
	{
		return;
	}
	const int32 Room = M_Cargo.GetRoom(Radixite);
	const int32 Wanted = FMath::Min(Room, ShieldRailWheelRules::TakeWholePart(M_DigDebt));
	const int32 Dug = Wanted > 0 ? Ore->HarvestResource(Wanted, AnyYield) : 0;
	if (Dug <= 0)
	{
		return;
	}
	const int32 Lost = PutBack(Radixite, Dug);
	M_DugAmount += Dug - Lost;
	M_SecondsSinceLastLoad = 0.0;
	if (Lost > 0)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("Bucket wheel cart dug %d more than its hopper holds."), Lost));
	}
}

double AShieldRailWheelStation::GetBeltLength() const
{
	// It ends under the chute beside the wheel.
	constexpr double ChuteBeforeHub = 45.0;
	return ShieldRailWheelLayout::ShortBoom + M_Arm.GetPose().Slide - ChuteBeforeHub - ShieldRailWheelLayout::BeltStart;
}

void AShieldRailWheelStation::MoveOre(const double Seconds)
{
	using namespace ShieldRailWheelStationPrivate;
	const bool bIsDigging = M_Arm.GetIsDigging();
	if (not bIsDigging && M_Lumps.IsEmpty())
	{
		return;
	}
	const double Step = BeltSpeed * Seconds;
	// The texture repeats every metre.
	M_BeltTravel = FMath::Fmod(M_BeltTravel + Step, StayLength);
	const double WholeWay = GetBeltLength() + HiddenWay + FVector::Dist(SteepStart, SteepEnd);
	for (double& Lump : M_Lumps)
	{
		Lump += Step;
	}
	M_Lumps.RemoveAll([WholeWay](const double Lump) { return Lump > WholeWay; });
	M_LumpGap += Step;
	if (bIsDigging && M_LumpGap >= LumpSpacing && M_Lumps.Num() < LargestLumpCount - ShieldRailWheelLayout::BucketCount)
	{
		M_LumpGap = 0.0;
		M_Lumps.Add(0.0);
	}
}

FTransform AShieldRailWheelStation::GetHouseTransform() const
{
	return FTransform(FRotator(0.0, M_Arm.GetPose().Yaw, 0.0), FVector(ShieldRailWheelLayout::PivotAlong, 0.0, 0.0));
}

FTransform AShieldRailWheelStation::GetBoomTransform() const
{
	return FTransform(FRotator(M_Arm.GetPose().GetBoomPitch(), 0.0, 0.0), ShieldRailWheelLayout::Hinge) * GetHouseTransform();
}

void AShieldRailWheelStation::ShowMachine() const
{
	using namespace ShieldRailWheelStationPrivate;
	using namespace ShieldRailWheelLayout;
	const FShieldRailWheelPose& Pose = M_Arm.GetPose();
	const FTransform House = GetHouseTransform();
	const FTransform Boom = GetBoomTransform();
	M_House->SetRelativeTransform(House);
	M_BoomRoot->SetRelativeTransform(Boom);
	M_BoomMid->SetRelativeTransform(FTransform(FVector(Pose.Slide * 0.5, 0.0, 0.0)) * Boom);
	M_BoomTip->SetRelativeTransform(FTransform(FVector(Pose.Slide, 0.0, 0.0)) * Boom);
	const FTransform Hub(FVector(ShortBoom + Pose.Slide, HubAcross, 0.0));
	M_Wheel->SetRelativeTransform(FTransform(FRotator(Pose.Turn, 0.0, 0.0)) * Hub * Boom);
	const double BeltTiles = GetBeltLength() / StayLength;
	M_Belt->SetRelativeTransform(
		FTransform(FQuat::Identity, FVector(BeltStart, 0.0, BeltHeight), FVector(BeltTiles, 1.0, 1.0)) * Boom);
	M_Belt->SetCustomPrimitiveDataFloat(ScrollData, M_BeltTravel / StayLength);
	M_Belt->SetCustomPrimitiveDataFloat(MoreTilesData, BeltTiles - 1.0);
	for (int32 Index = 0; Index < M_Stays.Num(); ++Index)
	{
		const double Side = Index == 0 ? -1.0 : 1.0;
		const FVector Top = House.TransformPosition(MastTop + FVector(0.0, 9.0 * Side, 0.0));
		const FVector Lug = Boom.TransformPosition(StayLug * FVector(1.0, Side, 1.0));
		M_Stays[Index]->SetRelativeTransform(FTransform(
			(Lug - Top).Rotation(), Top, FVector(FVector::Dist(Top, Lug) / StayLength, 1.0, 1.0)));
	}
}

void AShieldRailWheelStation::ShowJacks() const
{
	using namespace ShieldRailWheelLayout;
	// Out first, then down.
	const double Jacks = M_Arm.GetPose().Jacks;
	const double Out = FMath::Clamp(Jacks * 1.6, 0.0, 1.0) * JackReach;
	const double Down = FMath::Clamp((Jacks - 0.6) / 0.4, 0.0, 1.0) * JackDrop;
	for (int32 Index = 0; Index < M_JackBeams.Num(); ++Index)
	{
		const FTransform Side(FRotator(0.0, Index % 2 == 0 ? 0.0 : 180.0, 0.0), FVector(Index < 2 ? JackAlong : -JackAlong, 0.0, 0.0));
		M_JackBeams[Index]->SetRelativeTransform(FTransform(FVector(0.0, Out, 0.0)) * Side);
		M_JackFeet[Index]->SetRelativeTransform(FTransform(FVector(0.0, Out, -Down)) * Side);
	}
}

void AShieldRailWheelStation::ShowOre() const
{
	using namespace ShieldRailWheelStationPrivate;
	using namespace ShieldRailWheelLayout;
	const FShieldRailWheelPose& Pose = M_Arm.GetPose();
	const FTransform Boom = GetBoomTransform();
	const double BeltLength = GetBeltLength();
	TArray<FTransform> Places;
	for (int32 Index = 0; Index < M_Lumps.Num(); ++Index)
	{
		// They keep their look while they travel: the order of the list never changes.
		const double Way = M_Lumps[Index];
		const FRotator Lie(0.0, FMath::Fmod(Way * 0.02, 1.0) * 20.0 + (Index % 2) * 160.0, 0.0);
		if (Way < BeltLength)
		{
			const FVector OnBelt(BeltStart + BeltLength - Way, 0.0, BeltHeight + 8.0);
			Places.Add(FTransform(Lie, OnBelt, LumpScale) * Boom);
		}
		else if (Way > BeltLength + HiddenWay)
		{
			const double Share = (Way - BeltLength - HiddenWay) / FVector::Dist(SteepStart, SteepEnd);
			Places.Emplace(Lie, FMath::Lerp(SteepStart, SteepEnd, Share), LumpScale);
		}
	}
	for (int32 Index = 0; Index < BucketCount && M_Arm.GetIsDigging(); ++Index)
	{
		// Full on the way up; at the top it tips onto the chute.
		const double Angle = FMath::UnwindDegrees(Pose.Turn + Index * 360.0 / BucketCount);
		if (Angle > -50.0 && Angle < 105.0)
		{
			const FTransform Bucket(FVector(BucketRadius, 0.0, 4.0));
			const FTransform Hub(FRotator(Angle, 0.0, 0.0), FVector(ShortBoom + Pose.Slide, HubAcross, 0.0));
			Places.Add(FTransform(FQuat::Identity, FVector::ZeroVector, BucketLumpScale) * Bucket * Hub * Boom);
		}
	}
	const int32 Shown = FMath::Min(Places.Num(), LargestLumpCount);
	Places.SetNum(LargestLumpCount);
	for (int32 Index = Shown; Index < LargestLumpCount; ++Index)
	{
		Places[Index] = FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
	}
	M_OreLumps->BatchUpdateInstancesTransforms(0, Places, false, true, true);
}

void AShieldRailWheelStation::ShowHopper(const double Seconds)
{
	using namespace ShieldRailWheelStationPrivate;
	const double Fill = FMath::Min(
		1.0, static_cast<double>(M_Cargo.GetAmount(Radixite)) / FMath::Max(1, GetSettings().HopperLoad));
	if (FMath::IsNearlyEqual(Fill, M_ShownHopper, 0.0001))
	{
		return;
	}
	M_ShownHopper = FMath::FInterpConstantTo(M_ShownHopper, Fill, Seconds, PileSpeed);
	M_Pile->SetVisibility(M_ShownHopper > 0.001);
	M_Pile->SetRelativeScale3D(FVector(PileAlong, PileAcross, FMath::Lerp(SmallestPile, 1.0, M_ShownHopper)));
}
