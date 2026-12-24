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

