#pragma once

#include "../Events/RTSNetEventTypes.h"

class ARTSNetStateChannel;

struct FRTSResumeFlight
{
	FRTSNetShellLaunch Launch;
	TWeakObjectPtr<const AActor> Shell, Source, Target;
	double EndSeconds = 0;
};

namespace RTSResumeFlights
{
	void Track(const AActor& Shell, const FRTSNetShellLaunch& Data);
	void Bind(const AActor& Shell, uint16 Shot, const AActor* Source, const AActor* Target);
	void Impact(UWorld* World, uint16 Shot, ERTSNetShellResult Result);
	AActor* Restore(ARTSNetStateChannel& Stream, const FRTSNetEvent& Event, double Stamp);
}
