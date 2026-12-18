// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "EngineUtils.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace RTSWorldDock
{
	constexpr int32 BayBits = 2;
	constexpr int32 ResourceBits = 4;
	constexpr int32 FillShift = BayBits + ResourceBits;
	constexpr int32 FillLevels = 4;
	constexpr int32 BayMask = (1 << BayBits) - 1;
	constexpr int32 ResourceMask = (1 << ResourceBits) - 1;

	UHarvester* FindHarvester(UWorld* World, const FVector& Point)
	{
		constexpr double MaxErrorCm = 500.;
		double Best = FMath::Square(MaxErrorCm);
		UHarvester* Found = nullptr;
		for (TActorIterator<ATankMaster> It(World); It; ++It)
		{
			if (not It->IsUnitAlive())
			{
				continue;
			}
			auto* const Candidate = It->FindComponentByClass<UHarvester>();
			if (not IsValid(Candidate))
			{
				continue;
			}
			const double Distance = FVector::DistSquared(Candidate->GetCargoWorldLocation(), Point);
			if (Distance < Best)
			{
				Found = Candidate;
				Best = Distance;
			}
		}
		return Found;
	}
}

void AResourceUnloadStation::NetNoteDock(const int32 BayIndex, const ERTSResourceType Resource,
                                       const UHarvester& Harvester, const float TimeFraction) const
{
	using namespace RTSWorldDock;
	if (BayIndex > BayMask)
	{
		return;
	}
	const uint8 Fill = FMath::Clamp(FMath::RoundToInt(FillLevels * TimeFraction), 1, FillLevels) - 1;
	const uint8 Param = BayIndex | (uint8(Resource) << BayBits) | (Fill << FillShift);
	FRTSNetEventNotes::NoteOneShot(ERTSNetOneShot::Docked, GetOwner(), Harvester.GetCargoWorldLocation(), Param);
}

void AResourceUnloadStation::NetCopy_Dock(const uint8 PackedBay, const FVector& CargoPoint)
{
	using namespace RTSWorldDock;
	const int32 BayIndex = PackedBay & BayMask;
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not M_Bays.IsValidIndex(BayIndex))
	{
		return;
	}
	auto& Bay = M_Bays[BayIndex];
	Bay.Resource = ERTSResourceType((PackedBay >> BayBits) & ResourceMask);
	Bay.Harvester = Bay.Resource == ERTSResourceType::Resource_None ? nullptr : FindHarvester(GetWorld(), CargoPoint);
	Bay.bIsDocked = Bay.Harvester.IsValid();
	Bay.RigTimeScale = Bay.bIsDocked ? float(FillLevels) / ((PackedBay >> FillShift) + 1) : 1.f;
}
