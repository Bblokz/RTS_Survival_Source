bool ASurrenderingCargoTruck::GetCanBeCapturedNow(int32& OutCaptor) const
{
	if (not GetIsHealthEnoughToSurrender())
	{
		return false;
	}
	if (not SurrenderSettings.bRequireCaptorNearby)
	{
		return true;
	}
	const bool bVehiclesCapture = SurrenderSettings.Captors == ESurrenderingTruckCaptors::SquadsAndVehicles;
	return GetIsCaptorUnitWithin(SurrenderSettings.CaptorSearchRadius, bVehiclesCapture, OutCaptor);
}

bool ASurrenderingCargoTruck::GetIsHealthEnoughToSurrender() const
{
	if (SurrenderSettings.MinHealthFractionToSurrender <= 0.f)
	{
		return true;
	}
	const UHealthComponent* TruckHealth = GetHealthComponent();
	if (not IsValid(TruckHealth) or TruckHealth->GetMaxHealth() <= 0.f)
	{
		return true;
	}
	return TruckHealth->GetHealthPercentage() >= SurrenderSettings.MinHealthFractionToSurrender;
}

namespace SupplyCapture
{
	int32 FindClosestCaptor(const UGameUnitManager& UnitManager, const uint8 Mask, const FVector& TruckLocation,
	                        const float RadiusSquared, const bool bIncludeVehicles)
	{
		FCaptor Closest{RadiusSquared};
		const auto Consider = [&Closest, Mask, TruckLocation](const AActor* Unit)
		{
			if (not IsValid(Unit) || Unit->IsA<ASurrenderingCargoTruck>())
			{
				return;
			}
			const double DistanceSquared = FVector::DistSquared2D(Unit->GetActorLocation(), TruckLocation);
			if (DistanceSquared <= Closest.DistanceSquared)
			{
				Closest.Consider(FRTSPlayers::GetOwningPlayerOfActor(Unit), DistanceSquared, Mask);
			}
		};
		const TArray<ASquadUnit*> Soldiers = UnitManager.GetSquadUnitsOfPlayers(Mask);
		for (const ASquadUnit* Soldier : Soldiers)
		{
			Consider(Soldier);
		}
		if (bIncludeVehicles)
		{
			const TArray<ATankMaster*> Tanks = UnitManager.GetTanksOfPlayers(Mask);
			for (const ATankMaster* Tank : Tanks)
			{
				Consider(Tank);
			}
		}
		return Closest.Owner;
	}
}

bool ASurrenderingCargoTruck::GetIsCaptorUnitWithin(const float Radius, const bool bIncludeVehicles,
                                                    int32& OutCaptor) const
{
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(UnitManager))
	{
		return false;
	}
	const FVector TruckLocation = GetActorLocation();
	const float RadiusSquared = FMath::Square(Radius);
	if (FRTSPlayers::HasMatchRoles())
	{
		const uint8 Mask = SupplyCapture::CaptorMask(SurrenderSettings.CapturingPlayer, FRTSPlayers::CaptureRoles());
		OutCaptor = SupplyCapture::FindClosestCaptor(*UnitManager, Mask, TruckLocation, RadiusSquared, bIncludeVehicles);
		return OutCaptor != INDEX_NONE;
	}
	const uint8 CaptorMask = FRTSPlayers::GetPlayerBit(SurrenderSettings.CapturingPlayer);
	const TArray<ASquadUnit*> CaptorSoldiers = UnitManager->GetSquadUnitsOfPlayers(CaptorMask);
	for (const ASquadUnit* Soldier : CaptorSoldiers)
	{
		if (IsValid(Soldier) and FVector::DistSquared2D(Soldier->GetActorLocation(), TruckLocation) <= RadiusSquared)
		{
			return true;
		}
	}
	if (not bIncludeVehicles)
	{
		return false;
	}
	const TArray<ATankMaster*> CaptorTanks = UnitManager->GetTanksOfPlayers(CaptorMask);
	for (const ATankMaster* Tank : CaptorTanks)
	{
		// A truck that surrendered earlier drives for the captor but captures nothing.
		const bool bIsCaptor = IsValid(Tank) and not Tank->IsA<ASurrenderingCargoTruck>();
		if (bIsCaptor and FVector::DistSquared2D(Tank->GetActorLocation(), TruckLocation) <= RadiusSquared)
		{
			return true;
		}
	}
	return false;
}
