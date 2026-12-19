// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "../Garrison/RTSGarrison.h"

void FRTSNetClientSquads::DrawPuppet(ASquadUnit& Puppet, FRTSNetClientSoldier& Soldier, const FRTSMoveSample& Sample)
{
	if (Puppet.NetCopy_IsSeated())
	{
		return;
	}
	using namespace RTSNetClientSquadsPrivate;
	const FVector DrawPosition = FRTSGarrison::Position(Puppet, Sample.Position);
	const bool bIsJumpDue = Soldier.bHasJumpPending && M_RenderHostSeconds >= Soldier.JumpAtHostSeconds;
	const bool bJumps = bIsJumpDue || Soldier.bJumpsAtNextDraw;
	Soldier.bHasJumpPending = Soldier.bHasJumpPending && not bIsJumpDue;
	Soldier.bJumpsAtNextDraw = false;
	const bool bIsMoving = Sample.Velocity.SizeSquared() > FMath::Square(StandingSpeedCmPerSecond);
	const bool bIsWhereDrawn = Soldier.bHasDrawn && not Soldier.bWasDrawnMoving
		&& DrawPosition.Equals(Soldier.DrawnPosition, StandingRedrawCm)
		&& FMath::Abs(FRotator3f::NormalizeAxis(Sample.YawDegrees - Soldier.DrawnYawDegrees)) <= StandingRedrawDegrees;
	// A soldier that stands where he was put costs nothing: most soldiers of a match stand.
	if (bIsWhereDrawn && not bIsMoving && not bJumps)
	{
		return;
	}
	M_Stats.Jumps += bJumps ? 1 : 0;
	if (Soldier.bIsPuppetHidden)
	{
		const auto* const Ledger = FRTSNetDeathLedger::Get(Puppet.GetWorld());
		if (Ledger && Ledger->ShowAfter.FindRef(FObjectKey(FindSquadActor(Soldier.SlotId.SquadId))) > M_RenderHostSeconds)
		{
			Soldier.bJumpsAtNextDraw = true;
			return;
		}
		// The first keyframe after the soldier's return: here it is.
		SetPuppetHidden(Soldier, Puppet, false);
	}
	// A soldier stands upright: a keyframe carries no pitch or roll.
	const FRotator NewRotation(0.0, Sample.YawDegrees, 0.0);
	Puppet.SetActorLocationAndRotation(DrawPosition, NewRotation, false, nullptr,
	                                   bJumps ? ETeleportType::TeleportPhysics : ETeleportType::None);
	// What GetVelocity answers for a character, and with it what the soldier's animation walks and runs on.
	if (UCharacterMovementComponent* const Movement = Puppet.GetCharacterMovement())
	{
		Movement->Velocity = Sample.Velocity;
	}
	Puppet.UpdateAnimationStateFromVelocity();
	Soldier.DrawnPosition = DrawPosition;
	Soldier.DrawnYawDegrees = Sample.YawDegrees;
	Soldier.bWasDrawnMoving = bIsMoving;
	Soldier.bHasDrawn = true;
	if (FRTSVisionBindings::Matches)
	{
		if (auto* Vision = FRTSVisionBindings::Find(Puppet.GetWorld()))
		{
			Vision->Sample(Puppet, true);
		}
	}
}
