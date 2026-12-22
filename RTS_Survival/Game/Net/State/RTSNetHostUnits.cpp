// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetHostUnits.h"
#include "RTS_Survival/Game/Net/Events/RTSNetStateSender.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace RTSNetHostUnitsPrivate
{
	// A frame longer than this (a hitch, a breakpoint) does not count as time the units moved in.
	constexpr double MaxCountedFrameSeconds = 0.5;
	// Wall time one turn-rate measurement spans: long enough that a frame of yaw noise is not a spin, short
	// enough that the rate is the turn the vehicle makes now.
	constexpr double YawRateWindowSeconds = 0.15;
	// A window longer than this (a hitch) measures an old turn: the rate starts again from nothing.
	constexpr double MaxYawRateWindowSeconds = 0.5;

	bool RegisterPawn(UNetConnection& Connection, AActor& Actor, FRTSNetMoveSender& Sender,
	                  const double RoundTripSeconds, FRTSNetUnitId& UnitId)
	{
		// Before its actor channel is open the client cannot know the pawn by any id.
		const bool bHasChannel = Connection.FindActorChannelRef(TWeakObjectPtr<AActor>(&Actor)) != nullptr;
		UnitId = bHasChannel ? FRTSNetHostUnits::GetUnitIdOfActor(Connection, Actor) : FRTSNetUnitId();
		if (Sender.AddUnit(UnitId, RoundTripSeconds))
		{
			return true;
		}
		UnitId = FRTSNetUnitId();
		return false;
	}
}

bool FRTSNetAttachHold::Update(const bool bIsAttached, const double NowSeconds)
{
	if (bIsAttached)
	{
		bM_IsAttached = true;
		bM_IsHolding = false;
		return true;
	}
	if (bM_IsAttached)
	{
		bM_IsAttached = false;
		bM_IsHolding = true;
		M_DetachedAtSeconds = NowSeconds;
	}
	// Also over when the clock went back: a hold must never last for good.
	const double SinceDetach = NowSeconds - M_DetachedAtSeconds;
	bM_IsHolding = bM_IsHolding && SinceDetach >= 0.0 && SinceDetach < HoldSeconds;
	return bM_IsHolding;
}

void FRTSNetHostUnits::FillInYawRate(const AActor& Actor, FRTSUnitMoveState& InOutState, FPawnRow& Row,
                                     const double WallSpeedScale)
{
	using namespace RTSNetHostUnitsPrivate;
	InOutState.bHasYawRate = true;
	const float MaxTurnRate = InOutState.MaxTurnRateDegreesPerSecond;
	// A paused pawn does not turn, and one that was just put somewhere has no turn to go on with.
	const bool bStandsStill = WallSpeedScale <= 0.0 || InOutState.bIsTeleport;
	const UPrimitiveComponent* const Root = Cast<UPrimitiveComponent>(Actor.GetRootComponent());
	if (Root != nullptr && Root->IsSimulatingPhysics() && not bStandsStill)
	{
		// What the chassis turns at now, about the world's up axis; the simulation runs in game time, the
		// stamps in wall time. Held to the turn the vehicle can make: a knock is not a turn to predict.
		const float ChassisRate = static_cast<float>(Root->GetPhysicsAngularVelocityInDegrees().Z * WallSpeedScale);
		InOutState.YawRateDegreesPerSecond = MaxTurnRate > 0.f
			                                     ? FMath::Clamp(ChassisRate, -MaxTurnRate, MaxTurnRate)
			                                     : ChassisRate;
		Row.YawRateDegreesPerSecond = InOutState.YawRateDegreesPerSecond;
		Row.bHasYawSample = false;
		return;
	}
	if (bStandsStill || not Row.bHasYawSample)
	{
		Row.YawRateDegreesPerSecond = bStandsStill ? 0.f : Row.YawRateDegreesPerSecond;
		Row.YawSampleSeconds = InOutState.TimeSeconds;
		Row.YawSampleDegrees = InOutState.YawDegrees;
		Row.bHasYawSample = true;
		InOutState.YawRateDegreesPerSecond = Row.YawRateDegreesPerSecond;
		return;
	}
	const double Elapsed = InOutState.TimeSeconds - Row.YawSampleSeconds;
	if (Elapsed >= YawRateWindowSeconds)
	{
		const float Turned = FRotator3f::NormalizeAxis(InOutState.YawDegrees - Row.YawSampleDegrees);
		float YawRate = Elapsed <= MaxYawRateWindowSeconds ? static_cast<float>(static_cast<double>(Turned) / Elapsed) : 0.f;
		YawRate = MaxTurnRate > 0.f ? FMath::Clamp(YawRate, -MaxTurnRate, MaxTurnRate) : YawRate;
		Row.YawRateDegreesPerSecond = YawRate;
		Row.YawSampleSeconds = InOutState.TimeSeconds;
		Row.YawSampleDegrees = InOutState.YawDegrees;
	}
	InOutState.YawRateDegreesPerSecond = Row.YawRateDegreesPerSecond;
}

void FRTSNetHostUnits::UpdateEngineMovement(AActor& Actor, FPawnRow& Row, FRTSNetMoveSender& Sender,
                                            const double HostNowSeconds)
{
	const bool bWasAttached = Row.AttachHold.GetIsAttached();
	const bool bEngineMoves = Row.AttachHold.Update(Actor.GetAttachParentActor() != nullptr, HostNowSeconds);
	if (bWasAttached != Row.AttachHold.GetIsAttached())
	{
		// What the client held is void on both changes: an attached pawn gets no keyframes, and one that came
		// loose starts a new stay where it is now.
		Sender.ResetUnit(Row.UnitId);
		Row.bHasLastPosition = false;
		Row.bHasYawSample = false;
		// The engine tells the client what the pawn hangs on, or that it hangs on nothing, without waiting for
		// the pawn's next slow update.
		Actor.ForceNetUpdate();
	}
	// Against what the actor really does, not against what this list did last: every client has a list of its
	// own, and the registry of a later client must not be able to leave an attached pawn switched off.
	if (Actor.IsReplicatingMovement() == bEngineMoves)
	{
		return;
	}
	Actor.SetReplicatingMovement(bEngineMoves);
	Actor.ForceNetUpdate();
	++M_Stats.AttachSwitches;
}

void FRTSNetHostUnits::AddPawn(AActor* Actor)
{
	if (not IsValid(Actor) || not FRTSNetHostPawnRegistry::GetIsUnitPawn(*Actor))
	{
		return;
	}
	for (const FPawnRow& Row : M_Pawns)
	{
		if (Row.Actor.Get() == Actor)
		{
			return;
		}
	}
	FPawnRow& Row = M_Pawns.AddDefaulted_GetRef();
	Row.Actor = Actor;
}

void FRTSNetHostUnits::AddAllOf(UWorld& World)
{
	for (TActorIterator<APawn> Iterator(&World); Iterator; ++Iterator)
	{
		AddPawn(*Iterator);
	}
}

FRTSNetUnitId FRTSNetHostUnits::GetUnitIdOfActor(const UNetConnection& Connection, const AActor& Actor)
{
	const UNetDriver* const NetDriver = Connection.GetDriver();
	const FNetGUIDCache* const GuidCache = NetDriver != nullptr ? NetDriver->GuidCache.Get() : nullptr;
	if (GuidCache == nullptr)
	{
		return FRTSNetUnitId();
	}
	const FNetworkGUID NetGuid = GuidCache->GetNetGUID(&Actor);
	FRTSNetUnitId UnitId;
	UnitId.Value = NetGuid.IsValid() ? NetGuid.ObjectId : 0;
	// An id that names no unit (FRTSNetUnitId::GetIsValid) is never handed out.
	return UnitId.GetIsValid() ? UnitId : FRTSNetUnitId();
}

FRTSUnitMoveState FRTSNetHostUnits::ReadMoveState(const AActor& Actor, const double HostNowSeconds)
{
	FRTSUnitMoveState State;
	State.TimeSeconds = HostNowSeconds;
	State.Position = Actor.GetActorLocation();
	State.YawDegrees = static_cast<float>(Actor.GetActorRotation().Yaw);
	State.Velocity = Actor.GetVelocity();
	const ATankMaster* const Tank = Cast<ATankMaster>(&Actor);
	State.MaxTurnRateDegreesPerSecond = Tank != nullptr ? FMath::Max(Tank->GetTurnRate(), 0.f) : 0.f;
	return State;
}

void FRTSNetHostUnits::PollPresentation(FRTSNetStateSender& Sender)
{
	for (const FPawnRow& Row : M_Pawns)
	{
		if (const AActor* const Actor = Row.Actor.Get(); Actor && Row.UnitId.GetIsValid())
		{
			Sender.Poll(*Actor, {Row.UnitId.Value, ERTSNetAddressKind::Pawn});
		}
	}
}

void FRTSNetHostUnits::ReadInto(UNetConnection& Connection, FRTSNetMoveSender& Sender, const double HostNowSeconds,
                                const double WallSpeedScale, const double RoundTripSeconds)
{
	using namespace RTSNetHostUnitsPrivate;
	const double FrameSeconds = bM_HasRead
		                            ? FMath::Clamp(HostNowSeconds - M_LastReadHostSeconds, 0.0, MaxCountedFrameSeconds)
		                            : 0.0;
	M_LastReadHostSeconds = HostNowSeconds;
	bM_HasRead = true;
	M_Stats.NumWithId = 0;
	M_Stats.NumEngineMoved = 0;
	M_Stats.NumMoving = 0;
	const double MovingSpeed = static_cast<double>(Sender.GetSettings().MovingSpeedCmPerSecond);
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(Connection.GetWorld());
	const bool bCoopVehicle = Match && Match->GetIsCoopMatch();
	Sender.BeginFrame();
	for (int32 RowIndex = M_Pawns.Num() - 1; RowIndex >= 0; --RowIndex)
	{
		FPawnRow& Row = M_Pawns[RowIndex];
		AActor* const Actor = Row.Actor.Get();
		if (not IsValid(Actor))
		{
			Sender.RemoveUnit(Row.UnitId);
			M_Pawns.RemoveAtSwap(RowIndex, 1, EAllowShrinking::No);
			continue;
		}
		UpdateEngineMovement(*Actor, Row, Sender, HostNowSeconds);
		M_Stats.NumEngineMoved += Actor->IsReplicatingMovement() ? 1 : 0;
		if (Row.AttachHold.GetIsAttached()
			|| (not Row.UnitId.GetIsValid() && not RegisterPawn(Connection, *Actor, Sender, RoundTripSeconds, Row.UnitId)))
		{
			continue;
		}
		++M_Stats.NumWithId;
		FRTSUnitMoveState State = ReadMoveState(*Actor, HostNowSeconds);
		FRTSNetWallTimeRule::Apply(State, WallSpeedScale);
		if (Row.bHasLastPosition)
		{
			// Measured over wall time, so after the scaling; over the whole time since the last read.
			const FVector ReportedVelocity = State.Velocity;
			FRTSNetMeasuredMotion::Apply(State, Row.LastPosition, HostNowSeconds - Row.LastReadSeconds,
			                             Actor->IsA(ATankMaster::StaticClass()), MovingSpeed);
			M_Stats.MeasuredVelocityReads += State.Velocity != ReportedVelocity ? 1 : 0;
			M_Stats.Teleports += State.bIsTeleport ? 1 : 0;
		}
		Row.LastPosition = State.Position;
		Row.LastReadSeconds = HostNowSeconds;
		Row.bHasLastPosition = true;
		FillInYawRate(*Actor, State, Row, WallSpeedScale);
		Sender.SetUnitState(Row.UnitId, State, bCoopVehicle);
		if (State.Velocity.SizeSquared() > FMath::Square(MovingSpeed))
		{
			++M_Stats.NumMoving;
			M_Stats.MovingUnitSeconds += FrameSeconds;
		}
	}
	M_Stats.NumPawns = M_Pawns.Num();
}
