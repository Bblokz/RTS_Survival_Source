// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailMagazineLayout.h"
#include "ShieldRailShells.h"

class AActor;
class UStaticMeshComponent;
struct FShieldRailMagazinePose;

/** @brief The moving parts of a sunken magazine in the world: hatches, lifts with trays, crane and lamps. */
class FShieldRailMagazineRig
{
public:
	/** @param Root The mesh of the bunker; every part hangs on it. */
	void Create(AActor& Owner, UStaticMeshComponent& Root);
	/** Takes every part away again. */
	void Destroy();
	bool GetIsMade() const { return M_Jib.IsValid(); }
	/** Puts every part where the pose says. Parts that are under closed hatches are not drawn. */
	void Place(const FShieldRailMagazinePose& Pose, EShieldRailShellKind HeldKind) const;
	void ShowKind(EShieldRailShellKind Kind) const;
	/** @param bIsOn Whether the red lamps shine now; the caller lets them blink. */
	void ShowWarning(bool bIsOn) const;
	/** @return How high the crane, the lifts and the trays reach now, from the ground of the building; also what is not drawn. */
	double GetHighestSinkingPart() const;

private:
	using FPart = TWeakObjectPtr<UStaticMeshComponent>;

	TArray<FPart> M_All;
	FPart M_WellLeaves[ShieldRailMagazineLayout::KindCount][2];
	FPart M_PitLeaves[2];
	FPart M_Lifts[ShieldRailMagazineLayout::KindCount];
	FPart M_Trays[ShieldRailMagazineLayout::KindCount][ShieldRailMagazineLayout::TraysPerLift];
	FPart M_Held[ShieldRailMagazineLayout::KindCount];
	FPart M_KindLamps[ShieldRailMagazineLayout::KindCount];
	FPart M_Beacons[2];
	FPart M_MastLow;
	FPart M_MastHigh;
	FPart M_Jib;
	FPart M_Trolley;
	FPart M_Rope;
	FPart M_Spreader;

	void PlaceCrane(const FShieldRailMagazinePose& Pose, EShieldRailShellKind HeldKind) const;
};
