// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailGrab.h"

namespace ShieldRailGrabPrivate
{
	/** @return Whether it has arrived. */
	bool MoveTo(double& InOutValue, const TOptional<double>& Target, const double LargestStep)
	{
		if (not Target.IsSet())
		{
			return true;
		}
		InOutValue = FMath::FInterpConstantTo(InOutValue, Target.GetValue(), 1.0, LargestStep);
		return FMath::IsNearlyEqual(InOutValue, Target.GetValue(), 0.001);
	}
}

void FShieldRailGrab::SetPose(const FShieldRailGrabPose& Pose)
{
	M_Pose = Pose;
	M_Steps.Reset();
}

void FShieldRailGrab::StartJob(const FShieldRailGrabJob& Job)
{
	M_Steps.Reset();
	bM_IsCarrying = false;
	M_Steps.Add({.Height = Job.TravelHeight});
	M_Steps.Add({.Along = Job.PickAlong, .Across = Job.PickAcross, .Jaw = 1.0});
	M_Steps.Add({.Height = Job.PickHeight});
	M_Steps.Add({.Jaw = 0.0, .Event = EShieldRailGrabEvent::Bite});
	M_Steps.Add({.Height = Job.TravelHeight});
	M_Steps.Add({.Along = Job.DropAlong, .Across = Job.DropAcross});
	M_Steps.Add({.Height = Job.DropHeight});
	M_Steps.Add({.Jaw = 1.0, .Event = EShieldRailGrabEvent::Release});
	M_Steps.Add({.Height = Job.TravelHeight, .Jaw = 0.0});
}

void FShieldRailGrab::GoTo(const double Along, const double Across, const double TravelHeight)
{
	M_Steps.Reset();
	bM_IsCarrying = false;
	M_Steps.Add({.Height = TravelHeight, .Jaw = 0.0});
	M_Steps.Add({.Along = Along, .Across = Across});
}

EShieldRailGrabEvent FShieldRailGrab::Tick(const double Seconds)
{
	using ShieldRailGrabPrivate::MoveTo;
	if (M_Steps.IsEmpty())
	{
		return EShieldRailGrabEvent::None;
	}
	const FShieldRailGrabStep Step = M_Steps[0];
	bool bHasArrived = MoveTo(M_Pose.Along, Step.Along, Speeds.Along * Seconds);
	bHasArrived &= MoveTo(M_Pose.Across, Step.Across, Speeds.Across * Seconds);
	bHasArrived &= MoveTo(M_Pose.Height, Step.Height, Speeds.Height * Seconds);
	bHasArrived &= MoveTo(M_Pose.Jaw, Step.Jaw, Speeds.Jaw * Seconds);
	if (not bHasArrived)
	{
		return EShieldRailGrabEvent::None;
	}
	M_Steps.RemoveAt(0);
	if (Step.Event == EShieldRailGrabEvent::Release)
	{
		bM_IsCarrying = false;
	}
	return Step.Event;
}
