// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"

/** Shared by the RTS.Net.Keyframes.HostClock tests: a client that renders while a host sends it stamps. */
namespace RTSHostClockTestHarness
{
	constexpr double FrameSeconds = 1.0 / 60.0;
	constexpr double DefaultPacketIntervalSeconds = 0.1;
	// The two PCs' clocks have nothing to do with each other: host clock = local clock + this.
	constexpr double TrueOffsetSeconds = -4321.5;
	constexpr double LocalStartSeconds = 9000.0;
	constexpr double Tolerance = 0.000001;
	constexpr uint32 JitterSeed = 20261217;
	// A host time step at or below this counts as standing still.
	constexpr double StandStillStep = 0.000000000001;

	struct FPacketInFlight
	{
		double HostTimeStamp = 0.0;
		double LocalArrivalTime = 0.0;
		uint8 HostTimeEpoch = 0;
	};

	/**
	 * A client that renders at 60 Hz while a host sends it a stamped packet every interval over a line with a
	 * base travel time and a random extra (same numbers every run). Records how the estimate moved.
	 */
	struct FClockHarness
	{
		FRTSHostClockEstimate Clock;
		TArray<FPacketInFlight> InFlight;
		double LocalNow = LocalStartSeconds;
		double PacketIntervalSeconds = DefaultPacketIntervalSeconds;
		// Added to the host's stamps and to the true host time: a jump of the host's time base.
		double HostTimeShiftSeconds = 0.0;
		// The epoch the host stamps its packets with from now on.
		uint8 HostTimeEpoch = 0;
		int32 NumPacketsSent = 0;
		// Packets whose stamp the clock refused.
		int32 NumRefusedPackets = 0;
		uint32 RandomState = JitterSeed;

		double LastHostTime = 0.0;
		double LastRenderTime = 0.0;
		bool bHasAnswer = false;
		// Over the frames since ResetStats.
		double SmallestHostStep = (std::numeric_limits<double>::max)();
		double LargestHostStep = 0.0;
		double SmallestRenderStep = (std::numeric_limits<double>::max)();
		double LargestRenderStep = 0.0;
		// True host time minus estimated host time: the travel time the estimate has settled on.
		double SmallestLag = (std::numeric_limits<double>::max)();
		double LargestLag = -(std::numeric_limits<double>::max)();
		// The longest unbroken time the host time did not advance.
		double LongestStallSeconds = 0.0;
		double CurrentStallSeconds = 0.0;

		double GetRandomFraction()
		{
			RandomState = RandomState * 1664525u + 1013904223u;
			return static_cast<double>(RandomState >> 8) / 16777216.0;
		}

		double GetLag() const { return (LocalNow + TrueOffsetSeconds + HostTimeShiftSeconds) - LastHostTime; }

		void ResetStats()
		{
			SmallestHostStep = (std::numeric_limits<double>::max)();
			LargestHostStep = 0.0;
			SmallestRenderStep = (std::numeric_limits<double>::max)();
			LargestRenderStep = 0.0;
			SmallestLag = (std::numeric_limits<double>::max)();
			LargestLag = -(std::numeric_limits<double>::max)();
			LongestStallSeconds = 0.0;
			CurrentStallSeconds = 0.0;
		}

		void SendDuePackets(const double BaseTravelSeconds, const double JitterSeconds)
		{
			while (LocalStartSeconds + NumPacketsSent * PacketIntervalSeconds <= LocalNow)
			{
				const double SendLocalTime = LocalStartSeconds + NumPacketsSent * PacketIntervalSeconds;
				FPacketInFlight Packet;
				Packet.HostTimeStamp = SendLocalTime + TrueOffsetSeconds + HostTimeShiftSeconds;
				Packet.HostTimeEpoch = HostTimeEpoch;
				Packet.LocalArrivalTime = SendLocalTime + BaseTravelSeconds + JitterSeconds * GetRandomFraction();
				InFlight.Add(Packet);
				++NumPacketsSent;
			}
		}

		void ReceiveArrivedPackets()
		{
			for (int32 Index = InFlight.Num() - 1; Index >= 0; --Index)
			{
				if (InFlight[Index].LocalArrivalTime > LocalNow)
				{
					continue;
				}
				const bool bWasTaken = Clock.AddSample(InFlight[Index].HostTimeEpoch, InFlight[Index].HostTimeStamp,
				                                       InFlight[Index].LocalArrivalTime);
				NumRefusedPackets += bWasTaken ? 0 : 1;
				InFlight.RemoveAtSwap(Index);
			}
		}

		void RecordSteps(const double HostStep, const double RenderStep)
		{
			SmallestHostStep = FMath::Min(SmallestHostStep, HostStep);
			LargestHostStep = FMath::Max(LargestHostStep, HostStep);
			SmallestRenderStep = FMath::Min(SmallestRenderStep, RenderStep);
			LargestRenderStep = FMath::Max(LargestRenderStep, RenderStep);
			CurrentStallSeconds = HostStep <= StandStillStep ? CurrentStallSeconds + FrameSeconds : 0.0;
			LongestStallSeconds = FMath::Max(LongestStallSeconds, CurrentStallSeconds);
		}

		void RecordAnswers()
		{
			const double HostTime = Clock.GetHostTime(LocalNow);
			const double RenderTime = Clock.GetRenderTime(LocalNow);
			if (bHasAnswer)
			{
				RecordSteps(HostTime - LastHostTime, RenderTime - LastRenderTime);
			}
			LastHostTime = HostTime;
			LastRenderTime = RenderTime;
			bHasAnswer = true;
			SmallestLag = FMath::Min(SmallestLag, GetLag());
			LargestLag = FMath::Max(LargestLag, GetLag());
		}

		/** One client frame: the host sends what is due, the client takes what arrived and reads its clock. */
		void StepFrame(const double BaseTravelSeconds, const double JitterSeconds)
		{
			LocalNow += FrameSeconds;
			SendDuePackets(BaseTravelSeconds, JitterSeconds);
			ReceiveArrivedPackets();
			if (Clock.GetHasSample())
			{
				RecordAnswers();
			}
		}

		void Run(const double Seconds, const double BaseTravelSeconds, const double JitterSeconds)
		{
			const int32 NumFrames = FMath::RoundToInt32(Seconds / FrameSeconds);
			for (int32 Frame = 0; Frame < NumFrames; ++Frame)
			{
				StepFrame(BaseTravelSeconds, JitterSeconds);
			}
		}

		/**
		 * Runs the given time and reports how long it took until the estimate stayed within ToleranceSeconds of
		 * the wanted lag behind the host clock.
		 * @return Seconds from the start of this run to the last frame the lag was off.
		 */
		double RunAndMeasureSettleSeconds(const double Seconds, const double BaseTravelSeconds, const double WantedLag,
		                                  const double ToleranceSeconds)
		{
			const int32 NumFrames = FMath::RoundToInt32(Seconds / FrameSeconds);
			double LastOffSeconds = 0.0;
			for (int32 Frame = 1; Frame <= NumFrames; ++Frame)
			{
				StepFrame(BaseTravelSeconds, 0.0);
				if (FMath::Abs(GetLag() - WantedLag) > ToleranceSeconds)
				{
					LastOffSeconds = Frame * FrameSeconds;
				}
			}
			return LastOffSeconds;
		}
	};
}

#endif
