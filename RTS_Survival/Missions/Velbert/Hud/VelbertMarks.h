// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertHudModel.h"

class AFowManager;
class UVelbertLayout;
struct FTacticalMapPlaceMark;

/** @brief Keeps the icons on both maps equal to the marks of the model, also those that move. */
class FVelbertMarks
{
public:
	void Show(AFowManager& Fog, const UVelbertLayout& Layout, const TArray<FVelbertMark>& Marks);

	/** @return The rings with names, which only the tactical map draws. */
	TArray<FTacticalMapPlaceMark> MakeRings(const UVelbertLayout& Layout, const TArray<FVelbertMark>& Marks);

private:
	struct FShown
	{
		EMinimapIconType Icon = EMinimapIconType::None;
		FVector2D Place = FVector2D::ZeroVector;
		float Yaw = 0.f;
	};

	/** @return False when the layout has no such point; that is logged once. The maps only look at x and y. */
	bool TryGetPlace(const UVelbertLayout& Layout, const FVelbertMark& Mark, FVector2D& OutPlace);
	void Add(AFowManager& Fog, const FVelbertMark& Mark, const FVector2D& Place);
	static void Change(AFowManager& Fog, FShown& Shown, const FVelbertMark& Mark, const FVector2D& Place);

	TMap<FName, FShown> M_Shown;
	TSet<FName> M_MissingPoints;
};
