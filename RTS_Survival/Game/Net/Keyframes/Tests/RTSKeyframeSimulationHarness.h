// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeQuantization.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSMoveTimeline.h"
#include "RTS_Survival/Game/Net/Keyframes/Tests/RTSKeyframeTestHelpers.h"

/**
 * Shared by the RTS.Net.Keyframes.Simulation tests: a unit drives a route on the host for a minute, the host
 * decides at 10 Hz what to send, the packets travel with jitter, a client at 60 Hz estimates the host clock and
 * draws the unit. Measures how far the drawn unit is from the real one, how it jumps and what it cost.
 */
namespace RTSKeyframeSimulationHarness
{
	constexpr double SimulatedSeconds = 60.0;
	constexpr double HostTickSeconds = 0.1;
	constexpr int32 ClientFramesPerSecond = 60;
	constexpr double DefaultSpeedCmPerSecond = 437.0;
	constexpr float DefaultTurnRateDegreesPerSecond = 180.f;
	constexpr double BaseTravelSeconds = 0.05;
	constexpr double JitterSeconds = 0.03;
	// The client's clock has nothing to do with the host's: local clock = host clock + this.
	constexpr double LocalClockAheadSeconds = 100.0;
	constexpr double ClientPruneMarginSeconds = 1.0;
	// Keeps a tick that falls on a frame from slipping to the next frame through rounding.
	constexpr double TickTimeSlack = 0.000000001;
	constexpr uint32 JitterSeed = 13900;
	constexpr int32 NumRouteLegs = 4;
	constexpr double RouteLegAlongXCm = 3001.0;
	constexpr double RouteLegAlongYCm = 2503.0;
	constexpr int32 BitsPerByte = 8;
	// After a lost prediction the client counts as recovered once it draws the unit this close again.
	constexpr double RecoveredWithinCm = 20.0;

	/** Where the unit really is at a moment. */
	struct FRouteTruth
	{
		FVector Position = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float YawDegrees = 0.f;
		float YawRateDegreesPerSecond = 0.f;
		// Index of the first route point still ahead; only meaningful while moving.
		int32 NextPointIndex = 0;
		bool bIsMoving = false;
	};

	/**
	 * A staircase of straight legs driven at constant speed; the unit stops at the end. After each corner the
	 * unit turns into the new leg at the turn rate while it already drives along it, like a tracked vehicle.
	 */
	struct FTestRoute
	{
		TArray<FVector> Points;
		TArray<double> LegLengths;
		TArray<float> LegHeadings;
		double TotalLength = 0.0;
		double SpeedCmPerSecond = DefaultSpeedCmPerSecond;
		// Zero: the unit faces along its leg at once.
		float TurnRateDegreesPerSecond = DefaultTurnRateDegreesPerSecond;

		FTestRoute()
		{
			// Off the 2 cm wire grid on purpose, so the wire's rounding shows in the measured error.
			Points.Add(FVector(1013.0, 977.0, 31.0));
			for (int32 Leg = 0; Leg < NumRouteLegs; ++Leg)
			{
				Points.Add(Points.Last() + FVector(RouteLegAlongXCm, 0.0, 0.0));
				Points.Add(Points.Last() + FVector(0.0, RouteLegAlongYCm, 0.0));
			}
			for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
			{
				const FVector Along = Points[Index + 1] - Points[Index];
				LegLengths.Add(Along.Size());
				LegHeadings.Add(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X))));
				TotalLength += LegLengths.Last();
			}
		}

		/** Fills the yaw of a unit that is DistanceIntoLeg along a leg: still turning into it, or facing along it. */
		void FillYaw(const int32 Leg, const double DistanceIntoLeg, FRouteTruth& OutTruth) const
		{
			OutTruth.YawDegrees = LegHeadings[Leg];
			if (Leg == 0 || not (TurnRateDegreesPerSecond > 0.f))
			{
				return;
			}
			const float Turn = FRotator3f::NormalizeAxis(LegHeadings[Leg] - LegHeadings[Leg - 1]);
			const double SecondsIntoLeg = DistanceIntoLeg / SpeedCmPerSecond;
			const double TurnSeconds = FMath::Abs(Turn) / TurnRateDegreesPerSecond;
			if (SecondsIntoLeg >= TurnSeconds)
			{
				return;
			}
			const float SignedRate = Turn < 0.f ? -TurnRateDegreesPerSecond : TurnRateDegreesPerSecond;
			OutTruth.YawDegrees = LegHeadings[Leg - 1] + SignedRate * static_cast<float>(SecondsIntoLeg);
			OutTruth.YawRateDegreesPerSecond = SignedRate;
		}

		FRouteTruth GetTruthAt(const double TimeSeconds) const
		{
			const double Wanted = FMath::Max(TimeSeconds, 0.0) * SpeedCmPerSecond;
			double DistanceIntoLeg = FMath::Min(Wanted, TotalLength);
			int32 Leg = 0;
			while (Leg < LegLengths.Num() - 1 && DistanceIntoLeg >= LegLengths[Leg])
			{
				DistanceIntoLeg -= LegLengths[Leg];
				++Leg;
			}
			const FVector Direction = (Points[Leg + 1] - Points[Leg]) / LegLengths[Leg];
			FRouteTruth Truth;
			Truth.bIsMoving = Wanted < TotalLength;
			Truth.Position = Points[Leg] + Direction * DistanceIntoLeg;
			Truth.Velocity = Truth.bIsMoving ? Direction * SpeedCmPerSecond : FVector::ZeroVector;
			Truth.NextPointIndex = Leg + 1;
			FillYaw(Leg, DistanceIntoLeg, Truth);
			return Truth;
		}
	};

	/** One packet per host tick: always a time stamp, sometimes a prediction. */
	struct FSimPacket
	{
		double HostArrivalTime = 0.0;
		double HostTimeStamp = 0.0;
		FRTSMovePrediction Prediction;
	};

	struct FSimResult
	{
		int32 NumKeyframes = 0;
		int32 NumMessages = 0;
		int32 PredictionBits = 0;
		double MaxErrorCm = 0.0;
		// The most the drawn unit moved in one frame beyond what the real unit moved in it.
		double MaxPopCm = 0.0;
		double MaxYawErrorDegrees = 0.0;
		// Client frames in which the unit stood still on an ended prediction while the real one still drove.
		int32 NumHeldFrames = 0;
		// Client frames drawn before the time of the first keyframe: the unit is shown at its first position.
		int32 NumBeforeFirstFrames = 0;
		int32 NumMeasuredFrames = 0;
		// Predictions the client ignored because a newer one had arrived before them.
		int32 NumStalePredictions = 0;
		// Predictions that cost the client a keyframe it was drawing from.
		int32 NumDroppedNeeded = 0;
		// From the sending of a lost prediction to the last frame the drawn unit was off; zero when nothing was lost.
		double RecoverySeconds = 0.0;
	};

	struct FKeyframeSimulation
	{
		FTestRoute Route;
		RTSKeyframeTestHelpers::FTestHostSender Host;
		FRTSMoveTimeline ClientTimeline;
		FRTSHostClockEstimate ClientClock;
		TArray<FSimPacket> InFlight;
		FSimResult Result;
		uint32 RandomState = JitterSeed;
		int32 NumHostTicksDone = 0;
		// Whether the host knows the route ahead or only the unit's velocity.
		bool bHostKnowsPath = true;
		// The message with this number (1 is the first prediction sent) arrives this much later; 0 is none.
		int32 DelayedMessageNumber = 0;
		double MessageDelaySeconds = 0.0;
		// The message with this number never arrives; 0 is none.
		int32 LostMessageNumber = 0;

		double LastRenderTime = 0.0;
		double LostAtTime = 0.0;
		double LastOffRenderTime = 0.0;
		FVector PreviousDrawnPosition = FVector::ZeroVector;
		FVector PreviousTruePosition = FVector::ZeroVector;
		bool bHasRendered = false;
		bool bHasPreviousFrame = false;
		bool bHasLostMessage = false;
		bool bWasOffAfterLoss = false;

		double GetRandomFraction()
		{
			RandomState = RandomState * 1664525u + 1013904223u;
			return static_cast<double>(RandomState >> 8) / 16777216.0;
		}

		FRTSUnitMoveState MakeHostState(const double HostTime) const
		{
			const FRouteTruth Truth = Route.GetTruthAt(HostTime);
			FRTSUnitMoveState State = RTSKeyframeTestHelpers::MakeUnitStateWithYawRate(
				HostTime, Truth.Position, Truth.YawDegrees, Truth.Velocity, Truth.YawRateDegreesPerSecond);
			if (bHostKnowsPath && Truth.bIsMoving)
			{
				State.PathPointsAhead = TConstArrayView<FVector>(Route.Points).RightChop(Truth.NextPointIndex);
				State.PathSpeedCmPerSecond = static_cast<float>(Route.SpeedCmPerSecond);
				State.MaxTurnRateDegreesPerSecond = Route.TurnRateDegreesPerSecond;
			}
			return State;
		}

		void HostTick(const double HostTime)
		{
			FSimPacket Packet;
			Packet.HostTimeStamp = HostTime;
			Packet.HostArrivalTime = HostTime + BaseTravelSeconds + JitterSeconds * GetRandomFraction();
			if (Host.Tick(MakeHostState(HostTime)))
			{
				Packet.Prediction = Host.LastWirePrediction;
				++Result.NumMessages;
				Result.NumKeyframes += Packet.Prediction.NumKeyframes;
				Result.PredictionBits += FRTSKeyframeWire::GetPredictionBits(Host.Grid, Packet.Prediction.NumKeyframes);
				if (Result.NumMessages == DelayedMessageNumber)
				{
					Packet.HostArrivalTime += MessageDelaySeconds;
				}
				if (Result.NumMessages == LostMessageNumber)
				{
					// The stamp still arrives (it rides on every packet); the prediction does not.
					Packet.Prediction = FRTSMovePrediction();
					bHasLostMessage = true;
					LostAtTime = HostTime;
				}
			}
			InFlight.Add(Packet);
		}

		void ReceivePrediction(const FRTSMovePrediction& Prediction)
		{
			// Before the first frame nothing is drawn: the prediction's own start stands in for the render time.
			const double RenderTime = bHasRendered ? LastRenderTime : Prediction.Keyframes[0].TimeSeconds;
			const ERTSPredictionApplyResult ApplyResult = ClientTimeline.ApplyPrediction(Prediction, RenderTime);
			Result.NumStalePredictions += ApplyResult == ERTSPredictionApplyResult::IgnoredStale ? 1 : 0;
			Result.NumDroppedNeeded += ApplyResult == ERTSPredictionApplyResult::AppliedDroppedNeeded ? 1 : 0;
		}

		/** Hands the client every packet that has arrived, in the order they were sent. */
		void DeliverPackets(const double HostTime)
		{
			int32 Index = 0;
			while (Index < InFlight.Num())
			{
				if (InFlight[Index].HostArrivalTime > HostTime)
				{
					++Index;
					continue;
				}
				ClientClock.AddSample(InFlight[Index].HostTimeStamp,
				                      InFlight[Index].HostArrivalTime + LocalClockAheadSeconds);
				if (not InFlight[Index].Prediction.GetIsEmpty())
				{
					ReceivePrediction(InFlight[Index].Prediction);
				}
				InFlight.RemoveAt(Index);
			}
		}

		void MeasureFrame(const double RenderTime, const FRTSMoveSample& Drawn)
		{
			const FRouteTruth Truth = Route.GetTruthAt(RenderTime);
			const double ErrorCm = FVector::Dist(Drawn.Position, Truth.Position);
			const double YawError = FMath::Abs(FRotator3f::NormalizeAxis(Drawn.YawDegrees - Truth.YawDegrees));
			Result.MaxErrorCm = FMath::Max(Result.MaxErrorCm, ErrorCm);
			Result.MaxYawErrorDegrees = FMath::Max(Result.MaxYawErrorDegrees, YawError);
			++Result.NumMeasuredFrames;
			Result.NumBeforeFirstFrames += Drawn.bIsBeforeFirst ? 1 : 0;
			Result.NumHeldFrames += (Drawn.bIsPastLast && Truth.bIsMoving) ? 1 : 0;
			if (bHasLostMessage && ErrorCm > RecoveredWithinCm)
			{
				bWasOffAfterLoss = true;
				LastOffRenderTime = RenderTime;
			}
			if (bHasPreviousFrame)
			{
				const double DrawnStep = FVector::Dist(Drawn.Position, PreviousDrawnPosition);
				const double TrueStep = FVector::Dist(Truth.Position, PreviousTruePosition);
				Result.MaxPopCm = FMath::Max(Result.MaxPopCm, DrawnStep - TrueStep);
			}
			PreviousDrawnPosition = Drawn.Position;
			PreviousTruePosition = Truth.Position;
			bHasPreviousFrame = true;
		}

		void ClientFrame(const double HostTime)
		{
			DeliverPackets(HostTime);
			if (not ClientClock.GetHasSample())
			{
				return;
			}
			LastRenderTime = ClientClock.GetRenderTime(HostTime + LocalClockAheadSeconds);
			bHasRendered = true;
			const FRTSMoveSample Drawn = ClientTimeline.Evaluate(LastRenderTime);
			if (not Drawn.bIsValid)
			{
				return;
			}
			MeasureFrame(LastRenderTime, Drawn);
			ClientTimeline.PruneOlderThan(LastRenderTime, ClientPruneMarginSeconds);
		}

		FSimResult Run()
		{
			const int32 NumFrames = FMath::RoundToInt32(SimulatedSeconds * ClientFramesPerSecond);
			for (int32 Frame = 0; Frame <= NumFrames; ++Frame)
			{
				const double HostTime = static_cast<double>(Frame) / ClientFramesPerSecond;
				while (NumHostTicksDone * HostTickSeconds <= HostTime + TickTimeSlack)
				{
					HostTick(NumHostTicksDone * HostTickSeconds);
					++NumHostTicksDone;
				}
				ClientFrame(HostTime);
			}
			Result.RecoverySeconds = bWasOffAfterLoss ? LastOffRenderTime - LostAtTime : 0.0;
			return Result;
		}
	};

	inline double GetAverageBytesPerSecond(const FSimResult& Result)
	{
		return static_cast<double>(Result.PredictionBits) / BitsPerByte / SimulatedSeconds;
	}

	/** The one line per simulation that the result of a run is read from. */
	inline void LogResult(const TCHAR* Tag, const FSimResult& Result)
	{
		UE_LOG(LogTemp, Display,
		       TEXT("%s keyframes=%d messages=%d max_error_cm=%.2f max_pop_cm=%.2f max_yaw_error_deg=%.2f held_frames=%d before_first_frames=%d measured_frames=%d stale=%d dropped_needed=%d recovery_s=%.2f avg_payload_bytes_per_s=%.1f"),
		       Tag, Result.NumKeyframes, Result.NumMessages, Result.MaxErrorCm, Result.MaxPopCm,
		       Result.MaxYawErrorDegrees, Result.NumHeldFrames, Result.NumBeforeFirstFrames,
		       Result.NumMeasuredFrames, Result.NumStalePredictions, Result.NumDroppedNeeded, Result.RecoverySeconds,
		       GetAverageBytesPerSecond(Result));
	}
}

#endif
