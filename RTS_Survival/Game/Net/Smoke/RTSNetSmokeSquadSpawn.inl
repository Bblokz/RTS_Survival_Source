	// The squad's randomized 250 cm spawn grid extends 125 + 82.5 cm either side of the centre.
	bool HasSpawnRoom(UNavigationSystemV1& NavigationSystem, const FVector& Centre)
	{
		constexpr float Radius = 210.f;
		const FVector Extent(20.f, 20.f, 200.f);
		FNavLocation Projected;
		for (const FVector& Offset : {FVector(-Radius, -Radius, 0), FVector(-Radius, Radius, 0),
			FVector(Radius, -Radius, 0), FVector(Radius, Radius, 0), FVector(0, -Radius, 0),
			FVector(0, Radius, 0), FVector(-Radius, 0, 0), FVector(Radius, 0, 0)})
		{
			if (not NavigationSystem.ProjectPointToNavigation(Centre + Offset, Projected, Extent))
			{
				return false;
			}
		}
		return true;
	}

	bool IsReadyForFirstOrder(const ASquadController& Squad)
	{
		const auto& Soldiers = Squad.GetSquadUnitsForNetRoster();
		if (not Squad.GetIsSquadFullyLoadedAndInitialized() || Soldiers.IsEmpty())
		{
			return false;
		}
		for (const ASquadUnit* const Soldier : Soldiers)
		{
			const auto* const Movement = IsValid(Soldier) ? Soldier->GetCharacterMovement() : nullptr;
			if (not IsValid(Movement) || not Movement->IsMovingOnGround())
			{
				return false;
			}
		}

		// Match GeneratePaths_GenerateQuery. The spawn callback can precede both landing and nav readiness.
		const FVector PathExtent(100.f, 100.f, 500.f);
		auto* const Navigation = UNavigationSystemV1::GetCurrent(Squad.GetWorld());
		FNavLocation Projected;
		return Navigation && Navigation->ProjectPointToNavigation(Soldiers[0]->GetPathStartLocation(), Projected, PathExtent);
	}
