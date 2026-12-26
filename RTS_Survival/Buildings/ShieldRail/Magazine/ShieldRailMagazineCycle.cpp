// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMagazineCycle.h"

namespace ShieldRailMagazineCyclePrivate
{
	using namespace ShieldRailMagazineLayout;

	constexpr double Tiny = 0.001;

	bool GetIsUp(const double Share)
	{
		return Share >= 1.0 - Tiny;
	}

	bool GetIsDown(const double Share)
	{
		return Share <= Tiny;
	}

	void Move(double& InOutValue, const double Target, const double Step)
	{
		InOutValue = FMath::FInterpConstantTo(InOutValue, Target, 1.0, Step);
	}

	double GetYawTo(const FVector2D& Place)
	{
		const FVector2D Way = Place - Mast;
		return FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X));
	}

	FVector2D GetLiftPlace(const int32 Kind, const int32 Tray)
	{
		return FVector2D(WellX[Kind], TrayY[Tray]);
	}
}

double FShieldRailMagazinePose::GetJibHeight() const
{
	return ShieldRailMagazineLayout::JibLow + 2.0 * ShieldRailMagazineLayout::MastStep * Mast;
}

double FShieldRailMagazinePose::GetTravelHook() const
{
	return GetJibHeight() - ShieldRailMagazineLayout::HookBelowJib;
}

double FShieldRailMagazinePose::GetLiftHeight(const int32 Kind) const
{
	return FMath::Lerp(ShieldRailMagazineLayout::LiftLow, ShieldRailMagazineLayout::LiftHigh, Lift[Kind]);
}

FVector FShieldRailMagazinePose::GetHookLocation() const
{
	return FVector(ShieldRailMagazineLayout::Mast + FVector2D(Reach, 0.0).GetRotated(Yaw), Hook);
}

bool FShieldRailMagazinePose::GetIsClosed() const
{
	using namespace ShieldRailMagazineCyclePrivate;
	bool bIsClosed = GetIsDown(Pit) && GetIsDown(Mast);
	for (int32 Kind = 0; Kind < KindCount; ++Kind)
	{
		bIsClosed = bIsClosed && GetIsDown(Well[Kind]) && GetIsDown(Lift[Kind]);
	}
	return bIsClosed;
}

FShieldRailMagazineCycle::FShieldRailMagazineCycle(const FShieldRailMagazineSpeeds& Speeds)
	: M_Speeds(Speeds)
{
}

void FShieldRailMagazineCycle::Open(const EShieldRailShellKind Kind)
{
	bM_IsWanted = true;
	const bool bHasStarted = M_Cart.IsSet() && (M_LoadedCount > 0 || M_Pose.bIsHolding);
	M_NextKind = bHasStarted ? M_NextKind : static_cast<int32>(Kind);
}

void FShieldRailMagazineCycle::StartLoad(const FVector2D& Location, const int32 AlreadyLoaded)
{
	M_Cart = Location;
	M_LoadedCount = AlreadyLoaded;
}

void FShieldRailMagazineCycle::StopLoad()
{
	M_Cart.Reset();
	M_LoadedCount = 0;
}

int32 FShieldRailMagazineCycle::FindTray() const
{
	for (int32 Tray = 0; Tray < ShieldRailMagazineLayout::TraysPerLift; ++Tray)
	{
		if (M_Pose.Trays[M_Kind][Tray])
		{
			return Tray;
		}
	}
	return INDEX_NONE;
}

bool FShieldRailMagazineCycle::GetIsLiftReady() const
{
	return ShieldRailMagazineCyclePrivate::GetIsUp(M_Pose.Lift[M_Kind]);
}

bool FShieldRailMagazineCycle::GetIsAnyLiftOut() const
{
	for (int32 Kind = 0; Kind < ShieldRailMagazineLayout::KindCount; ++Kind)
	{
		if (not ShieldRailMagazineCyclePrivate::GetIsDown(M_Pose.Well[Kind]))
		{
			return true;
		}
	}
	return false;
}

bool FShieldRailMagazineCycle::GetIsStowed() const
{
	using namespace ShieldRailMagazineCyclePrivate;
	return not M_Pose.bIsHolding && FMath::IsNearlyZero(FRotator::NormalizeAxis(M_Pose.Yaw), 0.01) &&
		FMath::IsNearlyEqual(M_Pose.Reach, StowedReach, 0.1) && FMath::IsNearlyEqual(M_Pose.Turn, StowedTurn, 0.1);
}

void FShieldRailMagazineCycle::GripAt(
	const FVector2D& Place, const double Height, const double Seconds, FWanted& OutWanted, TFunctionRef<void()> OnDone)
{
	using namespace ShieldRailMagazineCyclePrivate;
	const double HookHeight = Height + HookAboveTray;
	OutWanted.Hook = Place;
	OutWanted.HookHeight = HookHeight;
	const FVector Here = M_Pose.GetHookLocation();
	const bool bIsThere = FVector2D(Here).Equals(Place, 0.5) && FMath::IsNearlyEqual(Here.Z, HookHeight, 0.1);
	if (not bIsThere)
	{
		M_GripLeft = M_Speeds.GripSeconds;
		return;
	}
	M_GripLeft -= Seconds;
	if (M_GripLeft <= 0.0)
	{
		M_GripLeft = M_Speeds.GripSeconds;
		OnDone();
	}
}

FShieldRailMagazineCycle::FWanted FShieldRailMagazineCycle::Think(const double Seconds)
{
	using namespace ShieldRailMagazineCyclePrivate;
	FWanted Wanted;
	Wanted.bIsCraneOut = bM_IsWanted || M_Pose.bIsHolding;
	Wanted.bIsLiftUp = Wanted.bIsCraneOut && not bM_IsRefilling;
	const int32 Tray = FindTray();
	// It waits over the lift, so that its load does not hang over the cart longer than it has to.
	Wanted.Hook = GetLiftPlace(M_Kind, Tray == INDEX_NONE ? 0 : Tray);
	if (M_Pose.bIsHolding && M_Cart.IsSet())
	{
		const FVector2D Row = M_Cart.GetValue() + FVector2D(Rows[M_LoadedCount], 0.0);
		GripAt(Row, PlateTop + DeckHeight, Seconds, Wanted, [this]()
		{
			M_Pose.bIsHolding = false;
			++M_LoadedCount;
		});
		return Wanted;
	}
	if (M_Pose.bIsHolding)
	{
		// The cart is gone: the tray goes back to where it came from.
		Wanted.Hook = GetLiftPlace(M_Kind, M_HeldFrom);
		if (GetIsLiftReady())
		{
			GripAt(Wanted.Hook, LiftHigh, Seconds, Wanted, [this]()
			{
				M_Pose.bIsHolding = false;
				M_Pose.Trays[M_Kind][M_HeldFrom] = true;
			});
		}
		return Wanted;
	}
	const bool bHasWork = bM_IsWanted && not bM_IsRefilling && M_Cart.IsSet() && M_LoadedCount < TraysPerCart;
	if (bHasWork && Tray != INDEX_NONE && GetIsLiftReady())
	{
		GripAt(Wanted.Hook, LiftHigh, Seconds, Wanted, [this, Tray]()
		{
			M_Pose.bIsHolding = true;
			M_Pose.Trays[M_Kind][Tray] = false;
			M_HeldFrom = Tray;
		});
	}
	return Wanted;
}

void FShieldRailMagazineCycle::ThinkRefill()
{
	using namespace ShieldRailMagazineCyclePrivate;
	for (int32 Kind = 0; Kind < KindCount; ++Kind)
	{
		const bool bIsShut = GetIsDown(M_Pose.Well[Kind]);
		const bool bIsHeldFromHere = M_Pose.bIsHolding && Kind == M_Kind;
		if (bIsShut && not bIsHeldFromHere)
		{
			// Nobody sees the new trays come.
			M_Pose.Trays[Kind][0] = true;
			M_Pose.Trays[Kind][1] = true;
		}
	}
	const bool bIsEmpty = FindTray() == INDEX_NONE;
	const bool bIsNewKind = M_Kind != M_NextKind;
	bM_IsRefilling = not M_Pose.bIsHolding && (bIsEmpty || bIsNewKind);
	if (bIsNewKind && not M_Pose.bIsHolding && not GetIsAnyLiftOut())
	{
		M_Kind = M_NextKind;
		bM_IsRefilling = false;
	}
}

void FShieldRailMagazineCycle::AdvanceLifts(const double Seconds, const bool bIsLiftUp)
{
	using namespace ShieldRailMagazineCyclePrivate;
	// The beam goes up out of the way before a lift moves under it.
	const bool bIsHookClear = M_Pose.Hook >= M_Pose.GetTravelHook() - 0.5;
	for (int32 Kind = 0; Kind < KindCount; ++Kind)
	{
		const bool bIsWanted = bIsLiftUp && Kind == M_Kind;
		const bool bCanRise = bIsWanted && GetIsUp(M_Pose.Well[Kind]);
		if (bIsHookClear && (bCanRise || not bIsWanted))
		{
			Move(M_Pose.Lift[Kind], bCanRise ? 1.0 : 0.0, Seconds / M_Speeds.LiftSeconds);
		}
		if (bIsWanted || GetIsDown(M_Pose.Lift[Kind]))
		{
			Move(M_Pose.Well[Kind], bIsWanted ? 1.0 : 0.0, Seconds / M_Speeds.HatchSeconds);
		}
	}
}

bool FShieldRailMagazineCycle::Swing(const double Seconds, const FVector2D& Place, const double Turn)
{
	using namespace ShieldRailMagazineCyclePrivate;
	const double Left = FMath::FindDeltaAngleDegrees(M_Pose.Yaw, GetYawTo(Place));
	const double Step = M_Speeds.DegreesPerSecond * Seconds;
	M_Pose.Yaw = FRotator::NormalizeAxis(M_Pose.Yaw + FMath::Clamp(Left, -Step, Step));
	const double Reach = FVector2D::Distance(Mast, Place);
	Move(M_Pose.Reach, Reach, M_Speeds.ReachPerSecond * Seconds);
	Move(M_Pose.Turn, Turn, M_Speeds.DegreesPerSecond * Seconds);
	return FMath::Abs(Left) < 0.01 && FMath::IsNearlyEqual(M_Pose.Reach, Reach, 0.1) &&
		FMath::IsNearlyEqual(M_Pose.Turn, Turn, 0.1);
}

void FShieldRailMagazineCycle::AdvanceCrane(const double Seconds, const FWanted& Wanted)
{
	using namespace ShieldRailMagazineCyclePrivate;
	const double HookStep = M_Speeds.HookPerSecond * Seconds;
	if (Wanted.bIsCraneOut)
	{
		Move(M_Pose.Pit, 1.0, Seconds / M_Speeds.HatchSeconds);
	}
	else if (GetIsDown(M_Pose.Mast))
	{
		Move(M_Pose.Pit, 0.0, Seconds / M_Speeds.HatchSeconds);
	}
	const bool bIsRising = Wanted.bIsCraneOut && GetIsUp(M_Pose.Pit) && not GetIsUp(M_Pose.Mast);
	const bool bIsSinking = not Wanted.bIsCraneOut && GetIsStowed() && not GetIsDown(M_Pose.Mast);
	if (bIsRising || bIsSinking)
	{
		// The jib goes up from its pit as it lies there, and comes down so.
		Move(M_Pose.Mast, bIsRising ? 1.0 : 0.0, Seconds / M_Speeds.MastSeconds);
		M_Pose.Hook = M_Pose.GetTravelHook();
		return;
	}
	if (not GetIsUp(M_Pose.Mast))
	{
		return;
	}
	const FVector2D Place = Wanted.bIsCraneOut ? Wanted.Hook : Mast + FVector2D(StowedReach, 0.0);
	const FVector Here = M_Pose.GetHookLocation();
	const bool bIsAtPlace = FVector2D(Here).Equals(Place, 0.5) &&
		FMath::IsNearlyEqual(M_Pose.Turn, Wanted.bIsCraneOut ? 0.0 : StowedTurn, 0.1);
	if (bIsAtPlace && Wanted.HookHeight.IsSet())
	{
		Move(M_Pose.Hook, Wanted.HookHeight.GetValue(), HookStep);
		return;
	}
	const bool bIsHookUp = M_Pose.Hook >= M_Pose.GetTravelHook() - 0.5;
	Move(M_Pose.Hook, M_Pose.GetTravelHook(), HookStep);
	if (bIsHookUp)
	{
		Swing(Seconds, Place, Wanted.bIsCraneOut ? 0.0 : StowedTurn);
	}
}

void FShieldRailMagazineCycle::Advance(const double Seconds)
{
	constexpr double LongestStep = 0.05;
	for (double Left = Seconds; Left > 0.0; Left -= LongestStep)
	{
		const double Step = FMath::Min(Left, LongestStep);
		if (bM_IsWanted && M_WarnedSeconds < M_Speeds.WarnSeconds)
		{
			M_WarnedSeconds += Step;
			continue;
		}
		ThinkRefill();
		const FWanted Wanted = Think(Step);
		AdvanceLifts(Step, Wanted.bIsLiftUp);
		AdvanceCrane(Step, Wanted);
		if (not bM_IsWanted && M_Pose.GetIsClosed())
		{
			M_WarnedSeconds = 0.0;
		}
	}
}
