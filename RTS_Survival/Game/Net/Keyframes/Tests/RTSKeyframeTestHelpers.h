// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeQuantization.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeRing.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"

/** Shared by the RTS.Net.Keyframes tests: checks that print both numbers, short builders and a host stand-in. */
namespace RTSKeyframeTestHelpers
{
	/** Fails the test when Actual lies further than Tolerance from Expected. */
	inline bool TestNear(FAutomationTestBase& Test, const TCHAR* What, const double Actual, const double Expected,
	                     const double Tolerance)
	{
		if (FMath::Abs(Actual - Expected) <= Tolerance)
		{
			return true;
		}
		Test.AddError(FString::Printf(TEXT("%s: expected %.6f, got %.6f (tolerance %.6f)"),
		                              What, Expected, Actual, Tolerance));
		return false;
	}

	/** Fails the test when Actual lies above Limit. */
	inline bool TestAtMost(FAutomationTestBase& Test, const TCHAR* What, const double Actual, const double Limit)
	{
		if (Actual <= Limit)
		{
			return true;
		}
		Test.AddError(FString::Printf(TEXT("%s: %.6f is above the limit %.6f"), What, Actual, Limit));
		return false;
	}

	inline bool TestNearPosition(FAutomationTestBase& Test, const TCHAR* What, const FVector& Actual,
	                             const FVector& Expected, const double ToleranceCm)
	{
		if (FVector::Dist(Actual, Expected) <= ToleranceCm)
		{
			return true;
		}
		Test.AddError(FString::Printf(TEXT("%s: expected %s, got %s (tolerance %.4f cm)"),
		                              What, *Expected.ToString(), *Actual.ToString(), ToleranceCm));
		return false;
	}

	inline FRTSMoveKeyframe MakeKeyframe(const double TimeSeconds, const FVector& Position, const float YawDegrees)
	{
		FRTSMoveKeyframe Keyframe;
		Keyframe.TimeSeconds = TimeSeconds;
		Keyframe.Position = Position;
		Keyframe.YawDegrees = YawDegrees;
		return Keyframe;
	}

	inline bool GetWasStored(const ERTSKeyframeAddResult Result)
	{
		return Result == ERTSKeyframeAddResult::Added || Result == ERTSKeyframeAddResult::AddedDroppedOldest
			|| Result == ERTSKeyframeAddResult::AddedDroppedNeeded;
	}

	inline FRTSUnitMoveState MakeUnitState(const double TimeSeconds, const FVector& Position, const float YawDegrees,
	                                       const FVector& Velocity)
	{
		FRTSUnitMoveState State;
		State.TimeSeconds = TimeSeconds;
		State.Position = Position;
		State.YawDegrees = YawDegrees;
		State.Velocity = Velocity;
		return State;
	}

	/** A unit whose turn rate the caller knows. */
	inline FRTSUnitMoveState MakeUnitStateWithYawRate(const double TimeSeconds, const FVector& Position,
	                                                  const float YawDegrees, const FVector& Velocity,
	                                                  const float YawRateDegreesPerSecond)
	{
		FRTSUnitMoveState State = MakeUnitState(TimeSeconds, Position, YawDegrees, Velocity);
		State.bHasYawRate = true;
		State.YawRateDegreesPerSecond = YawRateDegreesPerSecond;
		return State;
	}

	/**
	 * The host's side for one unit and one client, the way the game is meant to use the pieces: decide, commit
	 * (wire form, sequence number, "what the client holds"), count what went out. Unless told otherwise the
	 * client reports every prediction the moment it is sent, as on a line without delay or loss.
	 */
	struct FTestHostSender
	{
		FRTSMoveSendRecord Record;
		FRTSWirePositionGrid Grid;
		FRTSKeyframeSendSettings Settings;
		// The decision of the last tick, and the decision and wire form of the last tick that sent something.
		FRTSKeyframeSendDecision LastDecision;
		FRTSKeyframeSendDecision LastSendDecision;
		FRTSMovePrediction LastWirePrediction;
		int32 NumSends = 0;
		int32 NumKeyframesSent = 0;
		int32 NumRefused = 0;
		// Sends made because a prediction stayed unreported.
		int32 NumResends = 0;
		// False: the test delivers the client's reports itself with FRTSKeyframeSendRules::NoteAck, or never.
		bool bAutoAck = true;

		FTestHostSender()
		{
			// A map of 2 km x 2 km with 300 m of height, in steps of 2 cm.
			Grid.Init(FVector(-100000.0, -100000.0, -5000.0), FVector(100000.0, 100000.0, 25000.0));
		}

		/** @return Whether this tick sent a prediction. */
		bool Tick(const FRTSUnitMoveState& State)
		{
			LastDecision = FRTSKeyframeSendRules::Decide(Record, State, Settings, Grid);
			NumRefused += LastDecision.GetWasRefused() ? 1 : 0;
			const FRTSMovePrediction WirePrediction = FRTSKeyframeSendRules::Commit(Record, LastDecision, Grid);
			if (WirePrediction.GetIsEmpty())
			{
				return false;
			}
			LastSendDecision = LastDecision;
			LastWirePrediction = WirePrediction;
			++NumSends;
			NumKeyframesSent += LastWirePrediction.NumKeyframes;
			NumResends += LastDecision.Reason == ERTSKeyframeSendReason::ResendUnacked ? 1 : 0;
			if (bAutoAck)
			{
				FRTSKeyframeSendRules::NoteAck(Record, WirePrediction.Epoch, WirePrediction.Sequence, State.TimeSeconds);
			}
			return true;
		}
	};
}

#endif
