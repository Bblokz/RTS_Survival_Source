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
 * draws the unit and reports back what it took over. Measures how far the drawn unit is from the real one, how
 * it jumps and what it cost.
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
	// The reports travel on their own random numbers, so switching them on leaves the packets' jitter as it was.
	constexpr uint32 AckJitterSeed = JitterSeed + 1;
	constexpr double NeverSeconds = 1000000000.0;
	constexpr int32 NumRouteLegs = 4;
	constexpr double RouteLegAlongXCm = 3001.0;
	constexpr double RouteLegAlongYCm = 2503.0;
	constexpr int32 BitsPerByte = 8;
	// The host's clock never restarts in these runs.
	constexpr uint8 HostTimeEpoch = 0;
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
			TArray<FVector> Staircase;
			// Off the 2 cm wire grid on purpose, so the wire's rounding shows in the measured error.
			Staircase.Add(FVector(1013.0, 977.0, 31.0));
			for (int32 Leg = 0; Leg < NumRouteLegs; ++Leg)
			{
				Staircase.Add(Staircase.Last() + FVector(RouteLegAlongXCm, 0.0, 0.0));
				Staircase.Add(Staircase.Last() + FVector(0.0, RouteLegAlongYCm, 0.0));
			}
			SetPoints(Staircase);
		}

		/** Drives these points instead; at least two. */
		void SetPoints(const TArray<FVector>& NewPoints)
		{
			Points = NewPoints;
			LegLengths.Reset();
			LegHeadings.Reset();
			TotalLength = 0.0;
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
			const double SecondsIntoLeg = SpeedCmPerSecond > 0.0 ? DistanceIntoLeg / SpeedCmPerSecond : 0.0;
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

	/**
	 * A curved route as a path follower hands it out, a point every StepCm: 15 m straight, a quarter circle to
	 * the left of 10 m radius, 10 m straight, a quarter to the right of 5 m, 15 m straight, a half circle to the
	 * left of 8 m, 10 m straight, a quarter to the right of 3 m, 20 m straight.
	 */
	inline TArray<FVector> MakeCurvedRoutePoints(const double StepCm)
	{
		constexpr int32 NumParts = 9;
		// A radius of zero is a straight part of that length; an arc turns by its angle, left is positive.
		constexpr double PartRadiusCm[NumParts] = {0.0, 1000.0, 0.0, 500.0, 0.0, 800.0, 0.0, 300.0, 0.0};
		constexpr double PartLengthCm[NumParts] = {1500.0, 0.0, 1000.0, 0.0, 1500.0, 0.0, 1000.0, 0.0, 2000.0};
		constexpr double PartTurnDegrees[NumParts] = {0.0, 90.0, 0.0, -90.0, 0.0, 180.0, 0.0, -90.0, 0.0};
		TArray<FVector> Points;
		Points.Add(FVector(1013.0, 977.0, 31.0));
		double Heading = 0.0;
		for (int32 Part = 0; Part < NumParts; ++Part)
		{
			const double TurnRadians = FMath::DegreesToRadians(PartTurnDegrees[Part]);
			const bool bIsArc = PartRadiusCm[Part] > 0.0;
			const double LengthCm = bIsArc ? FMath::Abs(TurnRadians) * PartRadiusCm[Part] : PartLengthCm[Part];
			const int32 NumSteps = FMath::RoundToInt32(LengthCm / StepCm);
			const double TurnPerStep = TurnRadians / NumSteps;
			const double ChordCm = bIsArc ? 2.0 * PartRadiusCm[Part] * FMath::Sin(FMath::Abs(TurnPerStep) * 0.5) : StepCm;
			for (int32 Step = 0; Step < NumSteps; ++Step)
			{
				Heading += TurnPerStep * 0.5;
				Points.Add(Points.Last() + FVector(ChordCm * FMath::Cos(Heading), ChordCm * FMath::Sin(Heading), 0.0));
				Heading += TurnPerStep * 0.5;
			}
		}
		return Points;
	}

	/** One packet per host tick: always a time stamp, sometimes a prediction. */
	struct FSimPacket
	{
		double HostArrivalTime = 0.0;
		double HostTimeStamp = 0.0;
		FRTSMovePrediction Prediction;
	};

	/** The client's report of the newest prediction it holds, on its way to the host. */
	struct FSimAck
	{
		double HostArrivalTime = 0.0;
		uint8 Epoch = 0;
		uint16 Sequence = 0;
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
		// Of the messages, how many were sent because a prediction stayed unreported.
		int32 NumResends = 0;
		// How far the drawn unit was off in the last frame.
		double FinalErrorCm = 0.0;
		// The most keyframes the client's timeline held after a frame.
		int32 MaxKeyframesHeld = 0;
	};

	struct FKeyframeSimulation
	{
		FTestRoute Route;
		RTSKeyframeTestHelpers::FTestHostSender Host;
		FRTSMoveTimeline ClientTimeline;
		FRTSHostClockEstimate ClientClock;
		TArray<FSimPacket> InFlight;
		TArray<FSimAck> AcksInFlight;
		FSimResult Result;
		uint32 RandomState = JitterSeed;
		uint32 AckRandomState = AckJitterSeed;
		int32 NumHostTicksDone = 0;
		int32 NumAcksMade = 0;
		double SecondsToRun = SimulatedSeconds;
		// Whether the host knows the route ahead or only the unit's velocity.
		bool bHostKnowsPath = true;
		// Whether the host is told the unit's true turn rate. False: it has to measure it, like a caller that
		// only has the unit's transform.
		bool bHostKnowsYawRate = true;
		// False: the client reports nothing and the host does not resend.
		bool bClientAcks = true;
		// Travel time of a packet or report: the base plus up to the jitter. From LaterTravelFromTime on the base
		// is LaterBaseTravel.
		double BaseTravel = BaseTravelSeconds;
		double Jitter = JitterSeconds;
		double LaterBaseTravel = BaseTravelSeconds;
		double LaterTravelFromTime = NeverSeconds;
		// Frames before this host time are not measured (the lost-prediction recovery is).
		double MeasureFromTime = 0.0;
		// The reports with these numbers never arrive (1 is the first report made); 0 is none.
		int32 FirstLostAckNumber = 0;
		int32 LastLostAckNumber = 0;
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

		static double GetRandomFraction(uint32& InOutRandomState)
		{
			InOutRandomState = InOutRandomState * 1664525u + 1013904223u;
			return static_cast<double>(InOutRandomState >> 8) / 16777216.0;
		}

		double GetTravelSeconds(const double HostTime, uint32& InOutRandomState) const
		{
			const double Base = HostTime < LaterTravelFromTime ? BaseTravel : LaterBaseTravel;
			return Base + Jitter * GetRandomFraction(InOutRandomState);
		}

		FRTSUnitMoveState MakeHostState(const double HostTime) const
		{
			const FRouteTruth Truth = Route.GetTruthAt(HostTime);
			FRTSUnitMoveState State = RTSKeyframeTestHelpers::MakeUnitState(HostTime, Truth.Position,
			                                                                Truth.YawDegrees, Truth.Velocity);
			if (bHostKnowsYawRate)
			{
				State.bHasYawRate = true;
				State.YawRateDegreesPerSecond = Truth.YawRateDegreesPerSecond;
			}
			if (bHostKnowsPath && Truth.bIsMoving)
			{
				State.PathPointsAhead = TConstArrayView<FVector>(Route.Points).RightChop(Truth.NextPointIndex);
				State.PathSpeedCmPerSecond = static_cast<float>(Route.SpeedCmPerSecond);
				State.MaxTurnRateDegreesPerSecond = Route.TurnRateDegreesPerSecond;
			}
			return State;
		}

		/** Hands the host every report that has arrived. */
		void ReceiveAcks(const double HostTime)
		{
			int32 Index = 0;
			while (Index < AcksInFlight.Num())
			{
				if (AcksInFlight[Index].HostArrivalTime > HostTime)
				{
					++Index;
					continue;
				}
				FRTSKeyframeSendRules::NoteAck(Host.Record, AcksInFlight[Index].Epoch, AcksInFlight[Index].Sequence,
				                               HostTime);
				AcksInFlight.RemoveAt(Index);
			}
		}

		void HostTick(const double HostTime)
		{
			ReceiveAcks(HostTime);
			FSimPacket Packet;
			Packet.HostTimeStamp = HostTime;
			Packet.HostArrivalTime = HostTime + GetTravelSeconds(HostTime, RandomState);
			if (Host.Tick(MakeHostState(HostTime)))
			{
				Packet.Prediction = Host.LastWirePrediction;
				++Result.NumMessages;
				Result.NumResends += Host.LastDecision.Reason == ERTSKeyframeSendReason::ResendUnacked ? 1 : 0;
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
					LostAtTime = bHasLostMessage ? LostAtTime : HostTime;
					bHasLostMessage = true;
				}
			}
			InFlight.Add(Packet);
		}

		/** The client reports the newest prediction its timeline holds, as the game's client does per packet. */
		void SendAck(const double HostTime)
		{
			++NumAcksMade;
			const double TravelSeconds = GetTravelSeconds(HostTime, AckRandomState);
			const bool bIsLost = NumAcksMade >= FirstLostAckNumber && NumAcksMade <= LastLostAckNumber;
			if (bIsLost || not bClientAcks || not ClientTimeline.GetHasAppliedPrediction())
			{
				return;
			}
			FSimAck Ack;
			Ack.HostArrivalTime = HostTime + TravelSeconds;
			Ack.Epoch = ClientTimeline.GetLastEpoch();
			Ack.Sequence = ClientTimeline.GetLastSequence();
			AcksInFlight.Add(Ack);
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
				ClientClock.AddSample(HostTimeEpoch, InFlight[Index].HostTimeStamp,
				                      InFlight[Index].HostArrivalTime + LocalClockAheadSeconds);
				if (not InFlight[Index].Prediction.GetIsEmpty())
				{
					ReceivePrediction(InFlight[Index].Prediction);
					SendAck(HostTime);
				}
				InFlight.RemoveAt(Index);
			}
		}

		void MeasureFrame(const double RenderTime, const FRTSMoveSample& Drawn, const bool bCountsInMaxima)
		{
			const FRouteTruth Truth = Route.GetTruthAt(RenderTime);
			const double ErrorCm = FVector::Dist(Drawn.Position, Truth.Position);
			const double YawError = FMath::Abs(FRotator3f::NormalizeAxis(Drawn.YawDegrees - Truth.YawDegrees));
			++Result.NumMeasuredFrames;
			Result.FinalErrorCm = ErrorCm;
			Result.NumBeforeFirstFrames += Drawn.bIsBeforeFirst ? 1 : 0;
			if (bHasLostMessage && ErrorCm > RecoveredWithinCm)
			{
				bWasOffAfterLoss = true;
				LastOffRenderTime = RenderTime;
			}
			if (bCountsInMaxima)
			{
				Result.MaxErrorCm = FMath::Max(Result.MaxErrorCm, ErrorCm);
				Result.MaxYawErrorDegrees = FMath::Max(Result.MaxYawErrorDegrees, YawError);
				Result.NumHeldFrames += (Drawn.bIsPastLast && Truth.bIsMoving) ? 1 : 0;
			}
			if (bHasPreviousFrame && bCountsInMaxima)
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
			MeasureFrame(LastRenderTime, Drawn, HostTime >= MeasureFromTime);
			ClientTimeline.PruneOlderThan(LastRenderTime, ClientPruneMarginSeconds);
			Result.MaxKeyframesHeld = FMath::Max(Result.MaxKeyframesHeld, ClientTimeline.GetNumKeyframes());
		}

		FSimResult Run()
		{
			Host.bAutoAck = false;
			if (not bClientAcks)
			{
				Host.Settings.ResendAfterSeconds = 0.0;
			}
			const int32 NumFrames = FMath::RoundToInt32(SecondsToRun * ClientFramesPerSecond);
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

	// The client's clock needs its first packet: the first frames of a run have nothing to measure.
	constexpr int32 MaxUnmeasuredFrames = 100;
	// The client draws 0.1 s behind, so for the first 0.1 s it shows the unit at its first position.
	constexpr int32 MaxBeforeFirstFrames = 8;

	/** What every run must show: the client drew the unit nearly all the time and lost no keyframe it drew from. */
	inline void TestRunWasMeasured(FAutomationTestBase& Test, const FSimResult& Result, const double SecondsRun)
	{
		const int32 MinMeasuredFrames = FMath::RoundToInt32(SecondsRun * ClientFramesPerSecond) - MaxUnmeasuredFrames;
		Test.TestTrue(TEXT("The client drew the unit for nearly the whole run"),
		              Result.NumMeasuredFrames >= MinMeasuredFrames);
		Test.TestTrue(TEXT("Something was sent"), Result.NumKeyframes > 0);
		RTSKeyframeTestHelpers::TestAtMost(Test, TEXT("Only the first frames are drawn before the first keyframe"),
		                                   Result.NumBeforeFirstFrames, MaxBeforeFirstFrames);
		Test.TestEqual(TEXT("The client never lost a keyframe it was drawing from"), Result.NumDroppedNeeded, 0);
	}

	/** For a run of the default length. */
	inline double GetAverageBytesPerSecond(const FSimResult& Result)
	{
		return static_cast<double>(Result.PredictionBits) / BitsPerByte / SimulatedSeconds;
	}

	/** The one line per simulation that the result of a run is read from. */
	inline void LogResult(const TCHAR* Tag, const FSimResult& Result)
	{
		UE_LOG(LogTemp, Display,
		       TEXT("%s keyframes=%d messages=%d max_error_cm=%.2f max_pop_cm=%.2f max_yaw_error_deg=%.2f held_frames=%d before_first_frames=%d measured_frames=%d stale=%d dropped_needed=%d recovery_s=%.2f resends=%d final_error_cm=%.2f max_keyframes_held=%d avg_payload_bytes_per_s=%.1f"),
		       Tag, Result.NumKeyframes, Result.NumMessages, Result.MaxErrorCm, Result.MaxPopCm,
		       Result.MaxYawErrorDegrees, Result.NumHeldFrames, Result.NumBeforeFirstFrames,
		       Result.NumMeasuredFrames, Result.NumStalePredictions, Result.NumDroppedNeeded, Result.RecoverySeconds,
		       Result.NumResends, Result.FinalErrorCm, Result.MaxKeyframesHeld, GetAverageBytesPerSecond(Result));
	}
}

#endif
