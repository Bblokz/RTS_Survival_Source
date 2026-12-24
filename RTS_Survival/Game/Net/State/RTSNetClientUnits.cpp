// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetClientUnits.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSAircraftAttachment.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PawnMovementComponent.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Tanks/ChassisAnimationBase/ChassisAnimInstance.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/TrainUnit/TrainSplineMovementComponent.h"

namespace RTSNetClientUnitsPrivate
{
	// History a timeline keeps behind the drawn moment (keyframe note, client rule 4).
	constexpr double PruneMarginSeconds = 0.25;
	// Below both a vehicle stands: rounding of what the host sent, not a movement.
	constexpr double StandingSpeedCms = 3.0;
	constexpr float StandingYawRateDegrees = 1.f;

	bool UsesAircraftAttachmentFrame(const AActor& Actor)
	{
		const USceneComponent* const Root = Actor.GetRootComponent();
		if (not IsValid(Root) || not Actor.IsA<AAircraftMaster>())
		{
			return false;
		}
		for (const USceneComponent* const Child : Root->GetAttachChildren())
		{
			const AActor* const Payload = IsValid(Child) ? Child->GetOwner() : nullptr;
			if (not IsValid(Payload) || Payload->GetRootComponent() != Child || not Payload->IsA<ATankMaster>()
				|| not Child->GetAttachSocketName().IsNone())
			{
				continue;
			}
			const FRTSMatchStart* const Match = FRTSMatchStart::Find(Actor.GetWorld());
			return Match && Match->GetIsCoopMatch();
		}
		return false;
	}
}

bool FRTSNetClientUnits::SetWireSetup(const FRTSNetWireSetup& Setup)
{
	M_Grid = FRTSWirePositionGrid();
	if (Setup.ProtocolVersion != FRTSNetWireSetup::CurrentProtocolVersion)
	{
		return false;
	}
	return Setup.MakeGrid(M_Grid);
}

bool FRTSNetClientUnits::ReadMoveBatch(const uint8* EntryBytes, const int32 NumEntryBytes, const int32 NumEntries,
                                       const uint32 BatchStampMs, const double NowLocalSeconds)
{
	if (not GetCanReadMovement() || EntryBytes == nullptr)
	{
		++M_Stats.MoveBatchesRefused;
		return false;
	}
	int32 Offset = 0;
	for (int32 EntryIndex = 0; EntryIndex < NumEntries; ++EntryIndex)
	{
		FRTSNetUnitId UnitId;
		FRTSMovePrediction Prediction;
		int32 NumBytesRead = 0;
		// The reader never looks past the bytes it is given, whatever the entry claims to hold.
		if (not FRTSNetMoveEntry::TryRead(EntryBytes + Offset, NumEntryBytes - Offset, M_Grid, BatchStampMs, UnitId,
		                                  Prediction, NumBytesRead))
		{
			++M_Stats.MoveBatchesRefused;
			return false;
		}
		Offset += NumBytesRead;
		++M_Stats.EntriesRead;
		if (not UnitId.GetIsValid())
		{
			// Never bound to anything; the entry's length was known, so the batch reads on.
			++M_Stats.EntriesWithoutUnit;
			continue;
		}
		// A prediction the timeline refuses (stale, out of order) is the timeline's business, not a broken batch.
		M_Table.ApplyPrediction(UnitId, Prediction, bM_HasRenderTime, M_RenderHostSeconds, NowLocalSeconds);
	}
	++M_Stats.MoveBatchesRead;
	return true;
}

AActor* FRTSNetClientUnits::FindActorOfUnit(UWorld& World, FRTSNetClientUnit& Unit) const
{
	if (AActor* const BoundActor = Cast<AActor>(Unit.BoundObject.Get()))
	{
		return BoundActor;
	}
	const UNetDriver* const NetDriver = World.GetNetDriver();
	FNetGUIDCache* const GuidCache = NetDriver != nullptr ? NetDriver->GuidCache.Get() : nullptr;
	if (GuidCache == nullptr || not Unit.UnitId.GetIsValid())
	{
		return nullptr;
	}
	FNetworkGUID NetGuid;
	NetGuid.ObjectId = Unit.UnitId.Value;
	// Null without a word for an id this client has not been told of yet.
	AActor* const Actor = Cast<AActor>(GuidCache->GetObjectFromNetGUID(NetGuid, true));
	// Only what the host can have meant: an id must never move another kind of actor.
	return IsValid(Actor) && FRTSNetHostPawnRegistry::GetIsUnitPawn(*Actor) ? Actor : nullptr;
}

void FRTSNetClientUnits::SetUpPuppet(AActor& Actor) const
{
	if (ATrackedTankMaster* const TrackedTank = Cast<ATrackedTankMaster>(&Actor))
	{
		// Chaos would let the hull fall and roll between two keyframes.
		TrackedTank->SetIsDrivenByHostKeyframes(true);
		return;
	}
	if (AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(&Actor))
	{
		// The actor's tick stays on: it places the selection decal on the ground and turns the propeller. It
		// also runs the copy's own flight states (a copy without orders circles), so the movement component
		// that would carry those out is switched off and the copy is drawn after its tick, which overwrites
		// what the tick turned.
		if (UPawnMovementComponent* const FlightMovement = Aircraft->GetMovementComponent())
		{
			FlightMovement->SetComponentTickEnabled(false);
		}
		if (AActor* const TickOwner = M_TickOwner.Get())
		{
			TickOwner->AddTickPrerequisiteActor(Aircraft);
		}
		return;
	}
	if (UTrainSplineMovementComponent* const TrainMovement = Actor.FindComponentByClass<UTrainSplineMovementComponent>())
	{
		TrainMovement->SetComponentTickEnabled(false);
	}
}

void FRTSNetClientUnits::DetachWhenHostLetGo(AActor& Actor)
{
	if (Actor.IsReplicatingMovement() || Actor.GetAttachParentActor() == nullptr)
	{
		return;
	}
	Actor.DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	++M_Stats.Detached;
}

void FRTSNetClientUnits::KeepPuppet(AActor& Actor)
{
	const UPrimitiveComponent* const Root = Cast<UPrimitiveComponent>(Actor.GetRootComponent());
	if (Root == nullptr || not Root->IsSimulatingPhysics())
	{
		return;
	}
	// Something of the copy's own start-up handed the chassis back to the simulation.
	SetUpPuppet(Actor);
	++M_Stats.PhysicsSwitchedOffAgain;
}

void FRTSNetClientUnits::DrawUnit(AActor& Actor, const FRTSMoveSample& Sample, const bool bJumps) const
{
	// Keep local pitch and roll except when the host already folded them into the cargo attachment.
	const FRotator OldRotation = Actor.GetActorRotation();
	const FRotator NewRotation = RTSNetClientUnitsPrivate::UsesAircraftAttachmentFrame(Actor)
		? RTSAircraftAttachment::RenderRotation(Sample.YawDegrees)
		: FRotator(OldRotation.Pitch, Sample.YawDegrees, OldRotation.Roll);
	// Moved as a kinematic body, the chassis carries its velocity into what it touches and its attached parts
	// follow smoothly; only a jump resets the physics state.
	Actor.SetActorLocationAndRotation(Sample.Position, NewRotation, false, nullptr,
	                                  bJumps ? ETeleportType::TeleportPhysics : ETeleportType::None);
	USceneComponent* const Root = Actor.GetRootComponent();
	if (Root == nullptr)
	{
		return;
	}
	// What GetVelocity answers for a pawn without a moving movement component.
	Root->ComponentVelocity = Sample.Velocity;
	if (const AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(&Actor))
	{
		// And for an aircraft, whose propeller speed is read from it: its movement component does not tick.
		if (UPawnMovementComponent* const FlightMovement = Aircraft->GetMovementComponent())
		{
			FlightMovement->Velocity = Sample.Velocity;
		}
		return;
	}
	const USkeletalMeshComponent* const ChassisMesh = Cast<USkeletalMeshComponent>(Root);
	UChassisAnimInstance* const ChassisAnimation =
		ChassisMesh != nullptr ? Cast<UChassisAnimInstance>(ChassisMesh->GetAnimInstance()) : nullptr;
	if (ChassisAnimation == nullptr)
	{
		return;
	}
	if (Sample.Velocity.IsNearlyZero(RTSNetClientUnitsPrivate::StandingSpeedCms)
		&& FMath::Abs(Sample.YawRateDegreesPerSecond) < RTSNetClientUnitsPrivate::StandingYawRateDegrees)
	{
		// As at the end of a path on the host: speed zero alone keeps the tracks and their dust going.
		ChassisAnimation->SetChassisAnimToIdle();
		return;
	}
	const bool bIsMovingForward = FVector::DotProduct(Sample.Velocity, Actor.GetActorForwardVector()) >= 0.0;
	ChassisAnimation->SetMovementParameters(static_cast<float>(Sample.Velocity.Size()),
	                                        Sample.YawRateDegreesPerSecond, bIsMovingForward);
}

void FRTSNetClientUnits::Tick(UWorld& World, FRTSHostClockEstimate& HostClock, const double NowLocalSeconds,
                              const bool bHasEvents)
{
	using namespace RTSNetClientUnitsPrivate;
	// The clock's first answer fixes what it slews from: it is not asked before there is something to draw.
	if ((M_Table.Num() == 0 && not bHasEvents) || not HostClock.GetHasSample())
	{
		return;
	}
	M_RenderHostSeconds = HostClock.GetRenderTime(NowLocalSeconds);
	bM_HasRenderTime = true;
	// A jump back within one time base is the clock correcting itself: the keyframes are still right. Only a
	// new time base (the host's clock started again) voids them.
	HostClock.ConsumeDidReset();
	const uint8 ClockEpoch = HostClock.GetHostTimeEpoch();
	if (bM_HasClockEpoch && ClockEpoch != M_ClockEpoch)
	{
		M_Table.ResetTimelines();
	}
	M_ClockEpoch = ClockEpoch;
	bM_HasClockEpoch = true;
	M_DrawnActors.Reset();
	M_Stats.NumDrawn = 0;
	M_Stats.NumNotDrawn = 0;
	M_Stats.NumWithoutActor = 0;
	auto* const Deaths = FRTSNetRole::GetIsConnectedClient(&World) ? FRTSNetDeathLedger::Get(&World) : nullptr;
	for (int32 UnitIndex = 0; UnitIndex < M_Table.Num(); ++UnitIndex)
	{
		FRTSNetClientUnit& Unit = M_Table.GetUnit(UnitIndex);
		AActor* const Actor = FindActorOfUnit(World, Unit);
		const ERTSNetClientBindChange Change = M_Table.NoteActorLookup(UnitIndex, Actor != nullptr, NowLocalSeconds);
		Unit.Timeline.PruneOlderThan(M_RenderHostSeconds, PruneMarginSeconds);
		if (Actor == nullptr)
		{
			++M_Stats.NumWithoutActor;
			continue;
		}
		if (Deaths && Deaths->Stopped.Contains(FObjectKey(Actor)))
		{
			continue;
		}
		if (Change == ERTSNetClientBindChange::Bound)
		{
			if (Deaths)
			{
				Deaths->SeenPawns.Add(Unit.UnitId.Value, Actor);
			}
			Unit.BoundObject = Actor;
			SetUpPuppet(*Actor);
			Unit.bJumpsAtNextDraw = true;
		}
		const FRTSMoveSample Sample = Unit.Timeline.Evaluate(M_RenderHostSeconds);
		// While the engine's movement replication is on, the engine moves the copy: it is attached on the
		// host, or was until a moment ago.
		if (not Sample.bIsValid || Actor->IsReplicatingMovement())
		{
			Unit.bJumpsAtNextDraw = true;
			++M_Stats.NumNotDrawn;
			continue;
		}
		DetachWhenHostLetGo(*Actor);
		KeepPuppet(*Actor);
		const bool bIsJumpDue = Unit.bHasJumpPending && M_RenderHostSeconds >= Unit.JumpAtHostSeconds;
		const bool bJumps = bIsJumpDue || Unit.bJumpsAtNextDraw;
		Unit.bHasJumpPending = Unit.bHasJumpPending && not bIsJumpDue;
		Unit.bJumpsAtNextDraw = false;
		M_Stats.Jumps += bJumps ? 1 : 0;
		DrawUnit(*Actor, Sample, bJumps);
		if (auto* Vision = FRTSVisionBindings::Find(&World))
		{
			Vision->Sample(*Actor, true);
		}
		M_DrawnActors.Add(Actor);
		++M_Stats.NumDrawn;
		// A unit that stands holds one keyframe; more than one and past the last means the unit was still moving
		// when what the host sent ran out.
		M_Stats.DrawnPastLastKeyframe += Sample.bIsPastLast && Unit.Timeline.GetNumKeyframes() > 1 ? 1 : 0;
	}
	M_Table.RemoveExpired(NowLocalSeconds);
}

bool FRTSNetClientUnits::GetIsDrawn(const AActor* Actor) const
{
	for (const TWeakObjectPtr<const AActor>& DrawnActor : M_DrawnActors)
	{
		if (DrawnActor.Get() == Actor)
		{
			return true;
		}
	}
	return false;
}
