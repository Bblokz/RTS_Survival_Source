// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisFilmCatalogue.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisFilmCataloguePrivate
{
	const TCHAR* const AssetPath =
		TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris/DataAssets/DA_CoopParis_Films.DA_CoopParis_Films");
}

UCoopParisFilmCatalogue* UCoopParisFilmCatalogue::Load()
{
	UCoopParisFilmCatalogue* const Catalogue =
		LoadObject<UCoopParisFilmCatalogue>(nullptr, CoopParisFilmCataloguePrivate::AssetPath);
	if (not IsValid(Catalogue))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: DA_CoopParis_Films is missing, the match runs without films."));
	}
	return Catalogue;
}

const FCoopFilmCut* UCoopParisFilmCatalogue::FindCut(const ECoopParisFilm Film) const
{
	const FCoopFilmCut* const Cuts[] = {
		nullptr, &Opening, &TurnArc, &TurnInvalides, &TurnTower, &Break, &Victory, &DefeatSouth, &DefeatNorth};
	static_assert(UE_ARRAY_COUNT(Cuts) == static_cast<int32>(ECoopParisFilm::DefeatNorth) + 1);
	const int32 Index = static_cast<int32>(Film);
	const FCoopFilmCut* const Cut = Index < UE_ARRAY_COUNT(Cuts) ? Cuts[Index] : nullptr;
	return Cut && not Cut->Shots.IsEmpty() ? Cut : nullptr;
}
