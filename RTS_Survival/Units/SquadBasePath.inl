ESquadPathFindingError ASquadController::GeneratePathsForSquadUnits(const FVector& MoveToLocation)
{
#if RTS_WITH_MAP_TESTS
	auto* const Trace = FCoopWavePath::Active;
	const bool bTraceWave = Trace && Trace->Recipient.Get() == this;
	if (bTraceWave)
	{
		Trace->QueryStart = FPlatformTime::Seconds();
	}
#endif
	FNavPathSharedPtr SquadPath;
	const ESquadPathFindingError Error = GenerateBaseSquadPath(MoveToLocation, SquadPath);
#if RTS_WITH_MAP_TESTS
	if (bTraceWave)
	{
		Trace->BaseEnd = FPlatformTime::Seconds();
		Trace->PathStatus = int32(Error);
	}
#endif
	if (Error != ESquadPathFindingError::NoError)
	{
		return Error;
	}

	return GeneratePaths_Assign(MoveToLocation, SquadPath);
}

ESquadPathFindingError ASquadController::GenerateBaseSquadPath(const FVector& MoveToLocation,
                                                               FNavPathSharedPtr& OutSquadPath)
{
	OutSquadPath.Reset();

	UWorld* World = nullptr;
	UNavigationSystemV1* NavSystem = nullptr;
	AAIController* AIController = nullptr;

	// Step 1: Setup pointers and perform checks
	ESquadPathFindingError Error = GeneratePaths_SetupNav(World, NavSystem, AIController);
	if (Error != ESquadPathFindingError::NoError)
	{
		return Error;
	}

	// Step 2: Create move request and pathfinding query
	FPathFindingQuery PFQuery;
	Error = GeneratePaths_GenerateQuery(MoveToLocation, NavSystem, AIController, PFQuery);
	if (Error != ESquadPathFindingError::NoError)
	{
		return Error;
	}
#if RTS_WITH_MAP_TESTS
	auto* const Trace = FCoopWavePath::Active;
	if (Trace && Trace->Recipient.Get() == this)
	{
		Trace->SearchStart = FPlatformTime::Seconds();
	}
#endif
	// Step 3: Find path and perform error checking
	Error = GeneratePaths_ExeQuery(NavSystem, PFQuery, OutSquadPath);
	if (Error != ESquadPathFindingError::NoError)
	{
		return Error;
	}
	if (not OutSquadPath.IsValid())
	{
		return ESquadPathFindingError::PathResultIsInvalid;
	}

	return ESquadPathFindingError::NoError;
}
