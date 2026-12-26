// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMagazineRig.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ShieldRailMagazineCycle.h"
#include "ShieldRailMagazineSettings.h"

namespace ShieldRailMagazineRigPrivate
{
	using namespace ShieldRailMagazineLayout;

	const FName KindSlot(TEXT("MI_RailMag_Kind"));
	// The post beside the track; a disc sticks out on both sides of its box.
	const FVector LampPost(-1490.0, -395.0, 367.0);
	constexpr double LampSpacing = 66.0;
	constexpr double LampOffset = 9.0;
	// On the roof at both ends of the hatch of the crane.
	const FVector BeaconPlaces[] = {FVector(-690.0, -695.0, RoofHeight), FVector(570.0, -695.0, RoofHeight)};

	void Put(const TWeakObjectPtr<UStaticMeshComponent>& Part, const FVector& Location, const double Yaw = 0.0)
	{
		if (Part.IsValid())
		{
			Part->SetRelativeLocationAndRotation(Location, FRotator(0.0, Yaw, 0.0));
		}
	}

	void Show(const TWeakObjectPtr<UStaticMeshComponent>& Part, const bool bIsShown)
	{
		if (Part.IsValid())
		{
			Part->SetVisibility(bIsShown);
		}
	}

	void Paint(const TWeakObjectPtr<UStaticMeshComponent>& Part, const TSoftObjectPtr<UMaterialInterface>& Material)
	{
		if (Part.IsValid())
		{
			Part->SetMaterialByName(KindSlot, Material.LoadSynchronous());
		}
	}
}

void FShieldRailMagazineRig::Create(AActor& Owner, UStaticMeshComponent& Root)
{
	using namespace ShieldRailMagazineRigPrivate;
	const UShieldRailMagazineSettings& Settings = *GetDefault<UShieldRailMagazineSettings>();
	const auto Add = [&](const TSoftObjectPtr<UStaticMesh>& Mesh) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Owner);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetStaticMesh(Mesh.LoadSynchronous());
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetGenerateOverlapEvents(false);
		Part->SetReceivesDecals(false);
		Part->SetupAttachment(&Root);
		Part->RegisterComponent();
		Owner.AddInstanceComponent(Part);
		M_All.Add(Part);
		return Part;
	};
	for (int32 Kind = 0; Kind < KindCount && Settings.Shells.IsValidIndex(Kind); ++Kind)
	{
		const FShieldRailShellLook& Look = Settings.Shells[Kind];
		M_Lifts[Kind] = Add(Settings.Lift);
		M_Held[Kind] = Add(Look.Tray);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			M_WellLeaves[Kind][Side] = Add(Settings.WellLeaf);
			Paint(M_WellLeaves[Kind][Side], Look.Paint);
		}
		for (FPart& Tray : M_Trays[Kind])
		{
			Tray = Add(Look.Tray);
		}
		M_KindLamps[Kind] = Add(Settings.KindLamp);
		Put(M_KindLamps[Kind], LampPost + FVector(-LampOffset, (1 - Kind) * LampSpacing, 0.0));
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		M_PitLeaves[Side] = Add(Settings.PitLeaf);
		M_Beacons[Side] = Add(Settings.Beacon);
		Put(M_Beacons[Side], BeaconPlaces[Side]);
	}
	M_MastLow = Add(Settings.MastLow);
	M_MastHigh = Add(Settings.MastHigh);
	M_Jib = Add(Settings.Jib);
	M_Trolley = Add(Settings.Trolley);
	M_Rope = Add(Settings.Rope);
	M_Spreader = Add(Settings.Spreader);
	ShowWarning(false);
}

void FShieldRailMagazineRig::Destroy()
{
	for (const FPart& Part : M_All)
	{
		if (Part.IsValid())
		{
			Part->DestroyComponent();
		}
	}
	M_All.Reset();
}

void FShieldRailMagazineRig::Place(const FShieldRailMagazinePose& Pose, const EShieldRailShellKind HeldKind) const
{
	using namespace ShieldRailMagazineRigPrivate;
	for (int32 Kind = 0; Kind < KindCount; ++Kind)
	{
		const bool bIsOpen = Pose.Well[Kind] > 0.0;
		const double Travel = Pose.Well[Kind] * WellLeafTravel;
		Put(M_WellLeaves[Kind][0], FVector(WellX[Kind] + Travel, WellY, LeafBottom));
		Put(M_WellLeaves[Kind][1], FVector(WellX[Kind] - Travel, WellY, LeafBottom), 180.0);
		Put(M_Lifts[Kind], FVector(WellX[Kind], WellY, Pose.GetLiftHeight(Kind)));
		Show(M_Lifts[Kind], bIsOpen);
		for (int32 Tray = 0; Tray < TraysPerLift; ++Tray)
		{
			Put(M_Trays[Kind][Tray], FVector(WellX[Kind], TrayY[Tray], Pose.GetLiftHeight(Kind)));
			Show(M_Trays[Kind][Tray], bIsOpen && Pose.Trays[Kind][Tray]);
		}
	}
	PlaceCrane(Pose, HeldKind);
}

void FShieldRailMagazineRig::PlaceCrane(const FShieldRailMagazinePose& Pose, const EShieldRailShellKind HeldKind) const
{
	using namespace ShieldRailMagazineRigPrivate;
	// Of the tubes when they are down, from the ground.
	constexpr double HighTubeFoot = MastFoot + 2.0;
	constexpr double RopeUnderJib = 20.0;
	const FVector2D PitCentre = (PitMin + PitMax) * 0.5;
	const double PitTravel = Pose.Pit * PitLeafTravel;
	Put(M_PitLeaves[0], FVector(PitCentre.X, PitCentre.Y + PitTravel, LeafBottom));
	Put(M_PitLeaves[1], FVector(PitCentre.X, PitCentre.Y - PitTravel, LeafBottom), 180.0);

	const double Jib = Pose.GetJibHeight();
	const double Raised = Pose.Mast * MastStep;
	const FVector Hook = Pose.GetHookLocation();
	const double RopeTop = Jib - RopeUnderJib;
	Put(M_MastLow, FVector(Mast, MastFoot + Raised));
	Put(M_MastHigh, FVector(Mast, HighTubeFoot + 2.0 * Raised));
	Put(M_Jib, FVector(Mast, Jib), Pose.Yaw);
	Put(M_Trolley, FVector(Hook.X, Hook.Y, Jib), Pose.Yaw);
	Put(M_Rope, FVector(Hook.X, Hook.Y, RopeTop), Pose.Yaw);
	if (M_Rope.IsValid())
	{
		M_Rope->SetRelativeScale3D(FVector(1.0, 1.0, FMath::Max(1.0, RopeTop - Pose.Hook - SpreaderHeight)));
	}
	Put(M_Spreader, Hook, Pose.Turn);
	for (const FPart& Part : {M_MastLow, M_MastHigh, M_Jib, M_Trolley, M_Rope, M_Spreader})
	{
		Show(Part, Pose.Pit > 0.0);
	}
	for (int32 Kind = 0; Kind < KindCount; ++Kind)
	{
		Put(M_Held[Kind], Hook - FVector(0.0, 0.0, HookAboveTray), Pose.Turn);
		Show(M_Held[Kind], Pose.bIsHolding && Kind == static_cast<int32>(HeldKind));
	}
}

double FShieldRailMagazineRig::GetHighestSinkingPart() const
{
	TArray<FPart> Sinking = {M_MastLow, M_MastHigh, M_Jib, M_Trolley, M_Rope, M_Spreader};
	Sinking.Append(M_Lifts, ShieldRailMagazineLayout::KindCount);
	Sinking.Append(M_Held, ShieldRailMagazineLayout::KindCount);
	for (const auto& Trays : M_Trays)
	{
		Sinking.Append(Trays, ShieldRailMagazineLayout::TraysPerLift);
	}
	double Highest = 0.0;
	for (const FPart& Part : Sinking)
	{
		if (Part.IsValid() && IsValid(Part->GetStaticMesh()))
		{
			const FBox Box = Part->GetStaticMesh()->GetBoundingBox().TransformBy(Part->GetRelativeTransform());
			Highest = FMath::Max(Highest, Box.Max.Z);
		}
	}
	return Highest;
}

void FShieldRailMagazineRig::ShowKind(const EShieldRailShellKind Kind) const
{
	using namespace ShieldRailMagazineRigPrivate;
	const UShieldRailMagazineSettings& Settings = *GetDefault<UShieldRailMagazineSettings>();
	for (int32 Index = 0; Index < KindCount && Settings.Shells.IsValidIndex(Index); ++Index)
	{
		Paint(M_KindLamps[Index], Index == static_cast<int32>(Kind) ? Settings.Shells[Index].Lamp : Settings.LampOff);
	}
}

void FShieldRailMagazineRig::ShowWarning(const bool bIsOn) const
{
	for (const FPart& Beacon : M_Beacons)
	{
		ShieldRailMagazineRigPrivate::Show(Beacon, bIsOn);
	}
}
