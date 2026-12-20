namespace SkirmishWallComponentFilePrivate
{
	bool OverlapsMuster(const FSkirmishWallBox& Site, const FBox2D& Muster)
	{
		FSkirmishWallBox Reserved;
		Reserved.Centre = Muster.GetCenter();
		Reserved.HalfExtent = Muster.GetExtent();
		return Wall_DoBoxesOverlap(Site, Reserved);
	}
}

void USkirmishWallComponent::ReserveCoopMuster(const FBox2D& Area)
{
	if (M_CoopMuster.IsSet())
	{
		M_CoopMuster.GetValue() += Area;
		return;
	}
	M_CoopMuster = Area;
}

void USkirmishWallComponent::ThinkKeepRing(const ASkirmishEnemyController& Controller)
{
	const AActor* HQ = FindDeployedHQ(Controller);
	if (not IsValid(HQ))
	{
		if (M_Keep.bHasRing)
		{
			ClearRing(M_Keep, TEXT("hq_gone"));
		}
		return;
	}
	constexpr float GridYaw = 0.f;
	FBox2D HQBox(ForceInit);
	const FBox Bounds = HQ->GetComponentsBoundingBox(false);
	SkirmishWallComponentFilePrivate::Wall_AddBoxCorners(FTransform::Identity, FVector2D(Bounds.GetCenter()), FVector2D(Bounds.GetExtent()), GridYaw, HQBox);
	FSkirmishWallContain Contain;
	Contain.Add(HQBox);
	if (M_CoopMuster.IsSet())
	{
		Contain.Add(M_CoopMuster.GetValue());
	}
	if (const TOptional<SkirmishSiteChecks::FTrainingExitPose> Exit = SkirmishSiteChecks::FindBuiltTrainingExit(*HQ))
	{
		const SkirmishSiteChecks::FExitLane Lane = SkirmishSiteChecks::MakeExitLane(Exit->Transform, Exit->bVehicle);
		FBox2D LaneBox(ForceInit);
		SkirmishWallComponentFilePrivate::Wall_AddBoxCorners(Lane.ToTransform(0.0), FVector2D::ZeroVector, FVector2D(Lane.HalfLength, Lane.HalfWidth), GridYaw,
		                   LaneBox);
		Contain.Add(LaneBox);
	}
	AddBuildingsOnKeepLine(Controller, Contain);
	if (M_Keep.bHasRing)
	{
		const bool bHQStillInside = SkirmishWallLayout::GetIsInside(M_Keep.Ring, HQBox.Min)
			&& SkirmishWallLayout::GetIsInside(M_Keep.Ring, HQBox.Max);
		if (bHQStillInside)
		{
			GrowRingIfNeeded(M_Keep, Contain, M_KeepMargin);
			return;
		}
		// The HQ packed up and set down elsewhere: its old keep goes, a new one is planned around it.
		ClearRing(M_Keep, TEXT("hq_moved"));
	}
	PlanFirstRing(M_Keep, GetEnemyDirection(Controller), Contain, ESkirmishWallRingStyle::Keep, M_KeepMargin);
}
