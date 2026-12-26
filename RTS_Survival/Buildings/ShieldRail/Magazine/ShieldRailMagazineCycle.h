// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailMagazineLayout.h"
#include "ShieldRailShells.h"

/** @brief Where every moving part of the magazine is. */
struct FShieldRailMagazinePose
{
	// 0 is closed, 1 is open.
	double Pit = 0.0;
	double Well[ShieldRailMagazineLayout::KindCount] = {};
	// 0 is down, 1 is up.
	double Mast = 0.0;
	double Lift[ShieldRailMagazineLayout::KindCount] = {};
	// Of the jib, in degrees; it lies along +X in its pit.
	double Yaw = 0.0;
	// From the mast to the trolley.
	double Reach = ShieldRailMagazineLayout::StowedReach;
	// The underside of the beam under the trolley, from the ground.
	double Hook = ShieldRailMagazineLayout::JibLow - ShieldRailMagazineLayout::HookBelowJib;
	// Of the beam, in the axes of the building.
	double Turn = ShieldRailMagazineLayout::StowedTurn;
	// Which of the trays stand on each lift.
	bool Trays[ShieldRailMagazineLayout::KindCount][ShieldRailMagazineLayout::TraysPerLift] = {
		{true, true}, {true, true}, {true, true}};
	// The crane holds a tray.
	bool bIsHolding = false;

	double GetJibHeight() const;
	double GetTravelHook() const;
	double GetLiftHeight(int32 Kind) const;
	FVector GetHookLocation() const;
	/** @return Whether everything is down and every hatch is shut. */
	bool GetIsClosed() const;
};

/** @brief The speeds of the magazine; one factor for all of them comes from the settings. */
struct FShieldRailMagazineSpeeds
{
	double HatchSeconds = 1.0;
	double MastSeconds = 1.8;
	double LiftSeconds = 1.6;
	double DegreesPerSecond = 100.0;
	double ReachPerSecond = 520.0;
	double HookPerSecond = 320.0;
	double GripSeconds = 0.35;
	double WarnSeconds = 1.2;
};

/**
 * @brief What the sunken magazine does, without anything of the world: hatches, lifts and crane. The owner of this class only
 * says which kind is wanted, whether a cart stands at its place, and lets time pass.
 *
 * Every part moves only when it is safe (Advance), whatever was asked: a lift or the crane goes up when its hatch is fully open,
 * a hatch closes when what is under it is down, and the crane turns only at its full height. So a cycle that is broken off at any
 * moment ends closed.
 */
class FShieldRailMagazineCycle
{
public:
	explicit FShieldRailMagazineCycle(const FShieldRailMagazineSpeeds& Speeds = FShieldRailMagazineSpeeds());

	/** @brief Opens for a cart that is coming, or stays open. A cart that has a tray gets no other kind. */
	void Open(EShieldRailShellKind Kind);
	/** Puts everything away and closes. A tray on the hook goes back to its lift first. */
	void Close() { bM_IsWanted = false; }
	/**
	 * @brief Starts to fill a cart at its place.
	 * @param Location The middle of the cart in the axes of the building.
	 * @param AlreadyLoaded How many trays it has from a load that was broken off.
	 */
	void StartLoad(const FVector2D& Location, int32 AlreadyLoaded = 0);
	/** The cart is gone, or it leaves with what it has. */
	void StopLoad();

	void Advance(double Seconds);

	const FShieldRailMagazinePose& GetPose() const { return M_Pose; }
	EShieldRailShellKind GetKind() const { return static_cast<EShieldRailShellKind>(M_Kind); }
	int32 GetLoadedCount() const { return M_LoadedCount; }
	bool GetIsLoading() const { return M_Cart.IsSet(); }
	bool GetIsLoadDone() const { return M_Cart.IsSet() && M_LoadedCount >= ShieldRailMagazineLayout::TraysPerCart; }
	bool GetIsClosed() const { return M_Pose.GetIsClosed() && M_WarnedSeconds <= 0.0; }
	/** @return Whether the red lamps are on: from the warning until the last hatch is shut. */
	bool GetIsWarning() const { return not GetIsClosed(); }

private:
	/** @brief Where the parts should go; Advance takes them there as far as that is safe. */
	struct FWanted
	{
		bool bIsCraneOut = false;
		bool bIsLiftUp = false;
		FVector2D Hook = FVector2D::ZeroVector;
		// Unset for the travelling height.
		TOptional<double> HookHeight;
	};

	FShieldRailMagazineSpeeds M_Speeds;
	FShieldRailMagazinePose M_Pose;
	TOptional<FVector2D> M_Cart;
	int32 M_Kind = 0;
	int32 M_NextKind = 0;
	int32 M_LoadedCount = 0;
	// The place on the lift that the tray on the hook came from.
	int32 M_HeldFrom = 0;
	double M_WarnedSeconds = 0.0;
	double M_GripLeft = 0.0;
	bool bM_IsWanted = false;
	// An empty lift goes down for two new trays, out of sight.
	bool bM_IsRefilling = false;

	/** @return The first full place on the lift that is out; INDEX_NONE without one. */
	int32 FindTray() const;
	bool GetIsLiftReady() const;
	FWanted ThinkCrane();
	/** @brief Lets go of a tray or takes one, when the beam has been at it for a moment. */
	void GripAt(const FVector2D& Place, double Height, double Seconds, FWanted& OutWanted, TFunctionRef<void()> OnDone);
	FWanted Think(double Seconds);
	void ThinkRefill();
	void AdvanceLifts(double Seconds, bool bIsLiftUp);
	void AdvanceCrane(double Seconds, const FWanted& Wanted);
	/** @return Whether the crane stands over the place. */
	bool Swing(double Seconds, const FVector2D& Place, double Turn);
	bool GetIsStowed() const;
	bool GetIsAnyLiftOut() const;
};
