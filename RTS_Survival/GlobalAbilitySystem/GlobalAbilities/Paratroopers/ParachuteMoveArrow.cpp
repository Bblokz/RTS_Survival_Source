// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ParachuteMoveArrow.h"

#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Utils/DashedLines/RTSDashedLine.h"

namespace ParachuteMoveArrowPrivate
{
	// Lifted off the navmesh so the ground does not swallow the arrow head.
	constexpr float TipHeightAboveGround = 40.f;
	constexpr float HeadLength = 230.f;
	constexpr float HeadHalfAngleDegrees = 32.f;
	// The dashes grow on a very long arrow, so its line count stays bounded.
	constexpr float MaxDashCount = 100.f;

	FRTSDashPattern MakePattern(const float ArrowLength)
	{
		FRTSDashPattern Pattern;
		Pattern.DashLength = 90.f;
		Pattern.DashGap = 60.f;
		// Seen from the height of the game camera; the grenade path is as thin as 5 but lies near the cursor.
		Pattern.Thickness = 18.f;
		// The blue of the ring that marks a move order on the minimap; amber disappears against sand.
		Pattern.Color = FLinearColor(0.15f, 0.55f, 1.0f);
		const float Stretch = FMath::Max(
			1.f, ArrowLength / (MaxDashCount * (Pattern.DashLength + Pattern.DashGap)));
		Pattern.DashLength *= Stretch;
		Pattern.DashGap *= Stretch;
		return Pattern;
	}
}

void FParachuteMoveArrow::Show(UWorld& World, const FVector& From, const FVector& Destination)
{
	using namespace ParachuteMoveArrowPrivate;
	if (not IsValid(M_Lines))
	{
		M_Lines = NewObject<ULineBatchComponent>(&World);
		// The arrow changes every frame; a fixed giant bounds avoids recomputing it.
		M_Lines->bCalculateAccurateBounds = false;
		M_Lines->RegisterComponentWithWorld(&World);
	}
	const FVector Tip = Destination + FVector::UpVector * TipHeightAboveGround;
	const FRTSDashPattern Pattern = MakePattern(FVector::Dist(From, Tip));
	TArray<FBatchedLine> Lines;
	// Laid from the tip, so the dashes stand still while the soldier comes down.
	float PatternPosition = 0.f;
	RTSDashedLine::AddSegment(Tip, From, Pattern, PatternPosition, Lines);

	// The head lies flat, so it reads as an arrow from the camera above whatever height the soldier has.
	const FVector FlatBack = (From - Tip).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	for (const float Side : {-1.f, 1.f})
	{
		const FVector Barb = FlatBack.RotateAngleAxis(Side * HeadHalfAngleDegrees, FVector::UpVector) * HeadLength;
		Lines.Add(RTSDashedLine::MakeLine(Tip, Tip + Barb, Pattern));
	}
	M_Lines->Flush();
	M_Lines->DrawLines(Lines);
}

void FParachuteMoveArrow::Hide()
{
	// Nullable by design: nothing was drawn yet for a soldier without an order.
	if (GetShownLineCount() > 0)
	{
		M_Lines->Flush();
	}
}

void FParachuteMoveArrow::Destroy()
{
	if (IsValid(M_Lines))
	{
		M_Lines->DestroyComponent();
	}
	M_Lines = nullptr;
}

int32 FParachuteMoveArrow::GetShownLineCount() const
{
	return IsValid(M_Lines) ? M_Lines->BatchedLines.Num() : 0;
}
