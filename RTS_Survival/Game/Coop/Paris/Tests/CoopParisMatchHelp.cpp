// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisMatchHelp.h"

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace CoopParisMatchHelpPrivate
{
	// The nests open at the first three; at the last one the Soviets break.
	constexpr float Ceilings[] = {0.75f, 0.5f, 0.25f, 0.f};
	constexpr int32 CeilingCount = UE_ARRAY_COUNT(Ceilings);
	// The step of a long match ends after 4500 s: what is left after the second help is enough for the last film.
	constexpr double DefaultHoldTime = 3600.0;
	constexpr double DefaultHeartTime = 4200.0;

	TArray<double> ReadHoldTimes()
	{
		FString Text;
		FParse::Value(FCommandLine::Get(), TEXT("ParisHoldHelp="), Text);
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT("/"));
		TArray<double> Times;
		for (const FString& Part : Parts)
		{
			Times.Add(FCString::Atod(*Part));
		}
		return Times.IsEmpty() ? TArray<double>{DefaultHoldTime} : Times;
	}

	double ReadHeartTime()
	{
		double Time = DefaultHeartTime;
		FParse::Value(FCommandLine::Get(), TEXT("ParisHeartHelp="), Time);
		return Time;
	}
}

FCoopParisMatchHelp::FCoopParisMatchHelp()
	: FCoopParisMatchHelp(CoopParisMatchHelpPrivate::ReadHoldTimes(), CoopParisMatchHelpPrivate::ReadHeartTime())
{
}

FCoopParisMatchHelp::FCoopParisMatchHelp(const TArray<double>& HoldTimes, const double HeartTime)
	: M_HoldTimes(HoldTimes), M_HeartTime(HeartTime)
{
	M_HoldTimes.SetNum(FMath::Min(HoldTimes.Num(), CoopParisMatchHelpPrivate::CeilingCount));
}

float FCoopParisMatchHelp::GetHoldCeiling(const double Seconds) const
{
	using namespace CoopParisMatchHelpPrivate;
	int32 Passed = 0;
	for (const double Time : M_HoldTimes)
	{
		Passed += Seconds > Time ? 1 : 0;
	}
	// The last time always empties the hold, also when fewer are given.
	return Passed == 0 ? 1.f : Ceilings[CeilingCount - M_HoldTimes.Num() + Passed - 1];
}
