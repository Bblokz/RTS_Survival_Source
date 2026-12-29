ESquadPathFindingError ASquadController::GeneratePaths_Assign(const FVector& MoveToLocation,
                                                              const FNavPathSharedPtr& SquadPath)
{
	auto* Wave = FCoopWavePath::Active;
	if (Wave && Wave->Recipient.Get() == this)
	{
		// Consume once. A nested move from a callback cannot reuse these buffers.
		TGuardValue<FCoopWavePath*> Suspend(FCoopWavePath::Active, nullptr);
#if RTS_WITH_MAP_TESTS
		Wave->AssignStart = FPlatformTime::Seconds();
#endif
		const int32 PathCount = M_TSquadUnits.Num();
		Wave->Paths.Reserve(PathCount);
		Wave->Points.Reserve(PathCount * SquadPath->GetPathPoints().Num());
		M_SquadUnitPaths.Reserve(PathCount);
		int32 Ordinal = 0;
		for (ASquadUnit* Soldier : M_TSquadUnits)
		{
			if (not GetIsValidSquadUnit(Soldier))
			{
				continue;
			}
			FNavPathSharedPtr Copy = MakeShared<FNavigationPath>(*SquadPath);
			M_SquadUnitPaths.Add(Soldier, Copy);
			if (Ordinal++ == 0)
			{
				continue;
			}
			const int32 OffsetCount = M_SqPath_Offsets.Num();
			const FVector Offset = OffsetCount ? M_SqPath_Offsets[(Ordinal - 1) % OffsetCount] : FVector::ZeroVector;
			Wave->AddOffsetPath(Copy, Offset, GetFinalPathPointOffset(Offset));
		}
		Wave->Project(*GetWorld());
#if RTS_WITH_MAP_TESTS
		Wave->AssignEnd = FPlatformTime::Seconds();
#endif
		return ESquadPathFindingError::NoError;
	}
	const UClimbableRuinSubsystem* const Ruins = GetWorld()->GetSubsystem<UClimbableRuinSubsystem>();
	const TArray<FNavPathPoint>& SquadPoints = SquadPath->GetPathPoints();
	if (IsValid(Ruins) && not SquadPoints.IsEmpty()
		&& (Ruins->GetIsUpstairs(SquadPoints[0].Location) || Ruins->GetIsUpstairs(SquadPoints.Last().Location)))
	{
		GeneratePaths_AssignOwnPaths(*SquadPath);
		return ESquadPathFindingError::NoError;
	}
	int32 Counter = 0;
	const int32 N = M_SqPath_Offsets.Num();

	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (!GetIsValidSquadUnit(SquadUnit)) { continue; }

		FNavPathSharedPtr UnitPath = MakeShared<FNavigationPath>(*SquadPath);

		if (Counter > 0)
		{
			const FVector UnitOffset = (N > 0) ? M_SqPath_Offsets[Counter % N] : FVector::ZeroVector;
			for (int32 i = 0; i < UnitPath->GetPathPoints().Num(); ++i)
			{
				if (FRTSNavigationHelpers::GetIsLinkPoint(UnitPath->GetPathPoints(), i))
				{
					continue;
				}
				const bool bLast = (i == UnitPath->GetPathPoints().Num() - 1);
				const FVector PointOffset = bLast
					                            ? GetFinalPathPointOffset(UnitOffset)
					                            : (UnitOffset * FMath::FRandRange(0.8f, 1.2f));
				FNavPathPoint& P = UnitPath->GetPathPoints()[i];
				P.Location += PointOffset;
				P.Location = ProjectLocationOnNavMesh(P.Location, 200.f, false);
			}
		}

		M_SquadUnitPaths.Add(SquadUnit, UnitPath);
		++Counter;
	}
	return ESquadPathFindingError::NoError;
}

void ASquadController::GeneratePaths_AssignOwnPaths(const FNavigationPath& SquadPath)
{
	UNavigationSystemV1* const NavSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	if (not IsValid(NavSystem) || SquadPath.GetPathPoints().IsEmpty())
	{
		return;
	}
	const FVector OnSameFloor(200., 200., 60.);
	const FVector SquadGoal = SquadPath.GetPathPoints().Last().Location;
	int32 Order = 0;
	for (ASquadUnit* const Soldier : M_TSquadUnits)
	{
		if (not GetIsValidSquadUnit(Soldier))
		{
			continue;
		}
		const FVector Offset = Order > 0 && not M_SqPath_Offsets.IsEmpty() ? M_SqPath_Offsets[Order % M_SqPath_Offsets.Num()] : FVector::ZeroVector;
		++Order;
		// Hardly any search up or down: his place is on the same floor. A goal off the navmesh would end on the floor below.
		FNavLocation OwnPlace;
		const FVector Goal = NavSystem->ProjectPointToNavigation(SquadGoal + GetFinalPathPointOffset(Offset), OwnPlace, OnSameFloor)
			                     ? OwnPlace.Location
			                     : SquadGoal;
		FPathFindingQuery Query;
		FNavPathSharedPtr OwnPath;
		const bool bHasOwnPath = BuildSoldierPathQuery(*Soldier, Goal, *NavSystem, Query) == ESquadPathFindingError::NoError
			&& GeneratePaths_ExeQuery(NavSystem, Query, OwnPath) == ESquadPathFindingError::NoError
			&& OwnPath.IsValid() && (not OwnPath->IsPartial() || SquadPath.IsPartial());
		if (not bHasOwnPath)
		{
			OwnPath = MakeShared<FNavigationPath>(SquadPath);
		}
		M_SquadUnitPaths.Add(Soldier, OwnPath);
	}
}
