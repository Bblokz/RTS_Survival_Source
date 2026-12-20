void UEnemyFormationController::StartFormationMovement(FFormationData& Formation)
{
	FFormationData* AliveFormation = M_ActiveFormations.Find(Formation.FormationID);
	if (not AliveFormation)
	{
		// we’ve already torn this formation down
		return;
	}
	if (AliveFormation->FormationWaypoints.IsEmpty())
	{
		// remove this formation as no valid waypoitns found.

#if defined(RTS_WITH_ENEMY_AI_SHIPPING_TESTS) && RTS_WITH_ENEMY_AI_SHIPPING_TESTS
		ShippingTest_MarkFormationInactive(
			Formation.FormationID,
			EEnemyAIShippingFormationEndReason::MissingWaypoints);
#endif
		M_ActiveFormations.Remove(Formation.FormationID);
		return;
	}

	if (bM_DeferWaveStart)
	{
		M_StartingWave = Formation.FormationID;
		return;
	}
	// now use *Live* safely, without risk of reinserting
	const FVector& WayPoint = AliveFormation->FormationWaypoints[0];
	const FRotator& Direction = AliveFormation->FormationWaypointDirections[0];
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		DebugDrawFormation(*AliveFormation);
	}

	for (FFormationUnitData& UnitData : AliveFormation->FormationUnits)
	{
		if (UnitData.IsValidFormationUnit())
		{
			MoveUnitToWayPoint(UnitData, WayPoint, Direction, AliveFormation->FormationID);
		}
	}
}

