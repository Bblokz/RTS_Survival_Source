// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawSight.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "UObject/UObjectIterator.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawSitesPart.h"

namespace WarsawSightPrivate
{
	struct FEye
	{
		FVector2D Place = FVector2D::ZeroVector;
		double RadiusSquared = 0.0;
		bool bIsPlayers = false;
	};

	TArray<UFowComp*> GetParticipants(const UWorld& World)
	{
		TArray<UFowComp*> Participants;
		for (TObjectIterator<UFowComp> It; It; ++It)
		{
			// The fog switches the component on when the unit joins it. Before that a new unit of yours would be hidden for good.
			if (It->GetWorld() == &World && IsValid(It->GetOwner()) && not It->Retired() && It->IsActive())
			{
				Participants.Add(*It);
			}
		}
		return Participants;
	}

	bool GetIsPlayers(const UFowComp& Part)
	{
		return Part.GetVisionOwner() == UWarsawSitesPart::HumanPlayer;
	}

	TArray<FEye> GetEyes(const TArray<UFowComp*>& Participants)
	{
		TArray<FEye> Eyes;
		for (const UFowComp* const Part : Participants)
		{
			if (Part->GetIsVisionSource())
			{
				Eyes.Add({FVector2D(Part->GetOwner()->GetActorLocation()), FMath::Square<double>(Part->GetVisionRadius()),
				          GetIsPlayers(*Part)});
			}
		}
		return Eyes;
	}
}

void WarsawSight::Update(UWorld& World)
{
	using namespace WarsawSightPrivate;
	const TArray<UFowComp*> Participants = GetParticipants(World);
	const TArray<FEye> Eyes = GetEyes(Participants);
	for (UFowComp* const Part : Participants)
	{
		const FVector2D Place(Part->GetOwner()->GetActorLocation());
		const bool bIsPlayers = GetIsPlayers(*Part);
		const bool bIsSeen = Eyes.ContainsByPredicate([&Place, bIsPlayers](const FEye& Eye)
		{
			return Eye.bIsPlayers != bIsPlayers && FVector2D::DistSquared(Eye.Place, Place) < Eye.RadiusSquared;
		});
		Part->OnFowVisibilityUpdated(bIsSeen ? 1.f : 0.f);
	}
}
