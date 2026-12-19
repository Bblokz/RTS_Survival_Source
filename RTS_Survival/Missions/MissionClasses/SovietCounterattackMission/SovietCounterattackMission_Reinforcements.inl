FVector USovietCounterattackMission::BaseReinforcements_GetLandingPoint(const uint8 Player) const
{
	const FSovietCounterattackBaseReinforcementSettings& Reinforcements = Settings->BaseReinforcements;
	return BaseReinforcements_GetDropPoint(Player, Reinforcements.LandingOffsetFromHQ, Reinforcements.BuildingClearanceRadius);
}

FVector USovietCounterattackMission::BaseReinforcements_GetDropPoint(const uint8 Player, const FVector& OffsetFromHQ,
                                                                     const float ClearanceRadius) const
{
	const FSovietCounterattackBaseReinforcementSettings& Reinforcements = Settings->BaseReinforcements;
	FVector Point = Reinforcements.FallbackLandingPoint;
	const ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	ANomadicVehicle* const HQ = FRTSPlayers::HasMatchRoles() ? EnemyMissionPlayers::LivingHQ(this, Player)
		: IsValid(PlayerController) ? PlayerController->GetPlayerHq() : nullptr;
	if (RTSFunctionLibrary::RTSIsValid(HQ))
	{
		Point = HQ->GetActorLocation() + FVector(OffsetFromHQ.X, OffsetFromHQ.Y, 0.f);
		Point.Z = 0.f;
	}
	const FVector Ground = Spawn_GetGroundLocation(Point);
	// The first aircraft (or the glider) stops on this exact point: keep it on the navmesh (off buildings).
	bool bProjected = false;
	const FVector Projected = RTSFunctionLibrary::GetLocationProjected(GetMissionManagerChecked(), Ground, true,
	                                                                   bProjected);
	const FVector OnNavMesh = bProjected ? Projected : Ground;
	if (ClearanceRadius <= 0.f)
	{
		return OnNavMesh;
	}
	// The same spot the cargo plane ability would pick for its first aircraft, so the minimap ping matches it.
	FVector BuildingFree = OnNavMesh;
	if (not FBuildingFreeDropSpots::FindBuildingFreeSpot(GetMissionManagerChecked(), OnNavMesh, ClearanceRadius,
	                                                     BuildingFree))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": no drop point clear of "
			"the player's buildings near the HQ; the reinforcements use the offset point.");
	}
	return BuildingFree;
}

FPlayerAirDropPayload USovietCounterattackMission::BaseReinforcements_BuildPayload(const bool bStrikeDivision) const
{
	const FSovietCounterattackBaseReinforcementSettings& Reinforcements = Settings->BaseReinforcements;
	const TArray<ETankSubtype>& Subtypes = bStrikeDivision
		                                       ? Reinforcements.StrikeDivisionVehicles
		                                       : Reinforcements.BreakthroughVehicles;
	const TArray<TSoftClassPtr<ATankMaster>>& Classes = bStrikeDivision
		                                                    ? Reinforcements.StrikeDivisionVehicleClasses
		                                                    : Reinforcements.BreakthroughVehicleClasses;
	FPlayerAirDropPayload Payload;
	for (int32 Index = 0; Index < Subtypes.Num(); ++Index)
	{
		if (Subtypes[Index] == ETankSubtype::Tank_None)
		{
			continue;
		}
		Payload.Vehicles.Add(Subtypes[Index]);
		Payload.VehicleClassOverrides.Add(Classes.IsValidIndex(Index)
			                                  ? Classes[Index]
			                                  : TSoftClassPtr<ATankMaster>());
	}
	Payload.CargoPlaneAbility = Reinforcements.CargoPlaneAbility;
	Payload.BuildingClearanceRadius = Reinforcements.BuildingClearanceRadius;
	return Payload;
}

bool USovietCounterattackMission::BaseReinforcements_LaunchGlider(const uint8 Player, UPlayerAirDropSubsystem* AirDrop,
                                                                  const bool bStrikeDivision)
{
	const FSovietCounterattackBaseReinforcementSettings& Reinforcements = Settings->BaseReinforcements;
	const EGlobalAbility GliderAbility = bStrikeDivision
		                                     ? Reinforcements.StrikeDivisionGliderAbility
		                                     : Reinforcements.BreakthroughGliderAbility;
	if (GliderAbility == EGlobalAbility::GA_None)
	{
		return false;
	}
	const FVector StopPoint = BaseReinforcements_GetDropPoint(Player, Reinforcements.GliderStopOffsetFromHQ,
	                                                          Reinforcements.GliderBuildingClearanceRadius);
	const bool bLaunched = Player == FRTSMatchSlots::Guest
		? AirDrop->LaunchGuestCounterattackDrop(StopPoint, nullptr, GliderAbility,
			Reinforcements.bGliderUsesFixedApproach, Reinforcements.GliderApproachFromYaw)
		: AirDrop->DeliverPlayerTankByGlider(StopPoint, GliderAbility, Reinforcements.bGliderUsesFixedApproach,
			Reinforcements.GliderApproachFromYaw);
	if (not bLaunched)
	{
		return false;
	}
	if (Reinforcements.MiniMapPingSeconds > 0.f)
	{
		ShowReinforcementsOnMiniMap(StopPoint, Reinforcements.MiniMapPingSeconds);
	}
	return true;
}

void USovietCounterattackMission::DropBaseReinforcements()
{
	if (bM_BaseReinforcementsDropped || not IsValid(Settings) || M_Phase == EPhase::Done)
	{
		return;
	}
	bM_BaseReinforcementsDropped = true;
	DropReinforcementsFor(FRTSMatchSlots::Host);
	if (FRTSPlayers::HasMatchRoles() && IsValid(Settings))
	{
		DropReinforcementsFor(FRTSMatchSlots::Guest);
	}
}

void USovietCounterattackMission::DropReinforcementsFor(const uint8 Player)
{
	const FSovietCounterattackBaseReinforcementSettings& Reinforcements = Settings->BaseReinforcements;
	const auto Faction = FRTSPlayers::HasMatchRoles() ? FRTSPlayerStates::FactionFor(this, Player) : GetPlayerFaction();
	const bool bStrikeDivision = Faction == ERTSFaction::GerStrikeDivision;
	const FPlayerAirDropPayload Payload = BaseReinforcements_BuildPayload(bStrikeDivision);
	const EGlobalAbility GliderAbility = bStrikeDivision
		                                     ? Reinforcements.StrikeDivisionGliderAbility
		                                     : Reinforcements.BreakthroughGliderAbility;
	if (Player == FRTSMatchSlots::Host && Reinforcements.VoiceLine != nullptr)
	{
		PlayPortrait(Reinforcements.VoiceLinePortrait, Reinforcements.VoiceLine);
	}
	if (Payload.GetIsEmpty() && GliderAbility == EGlobalAbility::GA_None)
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": BaseReinforcements has no "
			"vehicles and no glider for the player's faction; nothing is dropped.");
		return;
	}
	UPlayerAirDropSubsystem* const AirDrop = UPlayerAirDropSubsystem::Get(this);
	if (not IsValid(AirDrop))
	{
		RTSFunctionLibrary::ReportError("Soviet counterattack mission " + GetName() + ": no player air drop "
			"subsystem; the base reinforcements are not dropped.");
		return;
	}
	const bool bGliderLaunched = BaseReinforcements_LaunchGlider(Player, AirDrop, bStrikeDivision);
	if (not Payload.GetIsEmpty())
	{
		const FVector LandingPoint = BaseReinforcements_GetLandingPoint(Player);
		const bool bDelivered = Player == FRTSMatchSlots::Guest
			? AirDrop->LaunchGuestCounterattackDrop(LandingPoint, &Payload, EGlobalAbility::GA_None, false, 0.f)
			: AirDrop->DeliverPlayerUnitsByAir(LandingPoint, Payload);
		if (bDelivered && Reinforcements.MiniMapPingSeconds > 0.f)
		{
			ShowReinforcementsOnMiniMap(LandingPoint, Reinforcements.MiniMapPingSeconds);
		}
	}
	RTSFunctionLibrary::PrintString(FString::Printf(
		TEXT("Soviet counterattack: %d base reinforcements flying in%s (%s)"), Payload.Vehicles.Num(),
		bGliderLaunched ? TEXT(" + 1 glider tank") : TEXT(""),
		bStrikeDivision ? TEXT("Strike Division") : TEXT("Breakthrough")));
}
