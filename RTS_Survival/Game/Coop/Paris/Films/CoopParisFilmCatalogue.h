// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmCatalogue.h"

#include "CoopParisFilmCatalogue.generated.h"

/** @brief All films of Coop_Paris, imported from Tools/ParisMap/cinema/shots.json; the property names are its keys. */
UCLASS()
class UCoopParisFilmCatalogue : public UDataAsset
{
	GENERATED_BODY()

public:
	/** @return Null with an error in the log when the asset is missing. */
	static UCoopParisFilmCatalogue* Load();

	/** @return Null for ECoopParisFilm::None and for a film that is not in the asset. */
	const FCoopFilmCut* FindCut(ECoopParisFilm Film) const;

	UPROPERTY(EditAnywhere, Category="Films")
	FCoopFilmCut Opening;
	UPROPERTY(EditAnywhere, Category="Films")
	FCoopFilmCut TurnArc;
	UPROPERTY(EditAnywhere, Category="Films")
	FCoopFilmCut TurnInvalides;
	UPROPERTY(EditAnywhere, Category="Films")
	FCoopFilmCut TurnTower;
	UPROPERTY(EditAnywhere, Category="Films")
	FCoopFilmCut Break;
	UPROPERTY(EditAnywhere, Category="Films")
	FCoopFilmCut Victory;
	UPROPERTY(EditAnywhere, Category="Films")
	FCoopFilmCut DefeatSouth;
	UPROPERTY(EditAnywhere, Category="Films")
	FCoopFilmCut DefeatNorth;
	UPROPERTY(EditAnywhere, Category="Films")
	TSoftClassPtr<UW_HoldToSkip> Hold;
	UPROPERTY(EditAnywhere, Category="Films")
	TSoftClassPtr<UCoopFilmOverlay> Overlay;
};
