// Copyright (C) Bas Blokzijl - All rights reserved.

void UWeaponStateTrace::FireTrace(const FVector& Direction)
{
	if (not bM_ReplayingRound && FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(FireTrace);
	if (not IsValid(World))
	{
		return;
	}

	const TPair<FVector, FVector> LaunchAndForward = GetLaunchAndForwardVector();
	const FVector LaunchLocation = LaunchAndForward.Key;

	// Use the provided direction for the trace
	FVector TraceEnd;
	TraceEnd = FRTSWeaponHelpers::GetTraceEndWithAccuracy(LaunchLocation, Direction,
	                                                      WeaponData.Range *
	                                                      DeveloperSettings::GameBalance::Ranges::TraceSimulationRangeMlt *
	                                                      GetFlightRangeMltForCurrentTarget(),
	                                                      WeaponData.Accuracy, bIsAircraftWeapon);
	if (0)
	{
		DrawDebugLine(World, LaunchLocation, TraceEnd, FColor::Green, false, 5.f, 0, 2.f);
	}
	const float ProjectileLaunchTime = IsValid(World) ? World->GetTimeSeconds() : 0.f;

	FCollisionQueryParams TraceParams(FName(TEXT("FireTrace")), true, nullptr);
	TraceParams.bTraceComplex = false;
	TraceParams.bReturnPhysicalMaterial = true;
	AppendIgnoredActorsToQuery(TraceParams);

	// Define the delegate using a lambda
	FTraceDelegate TraceDelegate;
	TWeakObjectPtr<UWeaponStateTrace> WeakThis(this);
	TraceDelegate.BindLambda(
		[WeakThis, ProjectileLaunchTime, LaunchLocation, TraceEnd](const FTraceHandle& TraceHandle,
		                                                           FTraceDatum& TraceDatum)-> void
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis.Get()->OnAsyncTraceComplete(
				TraceDatum, ProjectileLaunchTime, LaunchLocation, TraceEnd);
		});
	// Perform the async trace
	World->AsyncLineTraceByChannel(
		EAsyncTraceType::Single,
		LaunchLocation,
		TraceEnd,
		TraceChannel,
		TraceParams,
		FCollisionResponseParams::DefaultResponseParam,
		&TraceDelegate
	);
}
