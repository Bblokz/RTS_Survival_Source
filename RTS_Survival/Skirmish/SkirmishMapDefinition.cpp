// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishMapDefinition.h"

#include "RTS_Survival/Game/Players/RTSPlayers.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "SkirmishMapDefinition"

int32 USkirmishMapDefinition::GetMaxPlayers() const
{
	return FMath::Min(StartPositions.Num(), RTSPlayers::MaxPlayers);
}

FVector2D USkirmishMapDefinition::WorldToPreviewUV(const FVector& WorldLocation) const
{
	const double SpanX = FMath::Max(PreviewWorldMax.X - PreviewWorldMin.X, 1.0);
	const double SpanY = FMath::Max(PreviewWorldMax.Y - PreviewWorldMin.Y, 1.0);
	// +Y (east) runs to the right, +X (north) runs up.
	const double U = (WorldLocation.Y - PreviewWorldMin.Y) / SpanY;
	const double V = (PreviewWorldMax.X - WorldLocation.X) / SpanX;
	return FVector2D(FMath::Clamp(U, 0.0, 1.0), FMath::Clamp(V, 0.0, 1.0));
}

FSkirmishMatchSetup USkirmishMapDefinition::MakeDefaultSetup() const
{
	FSkirmishMatchSetup Setup;
	Setup.MapDefinition = TSoftObjectPtr<USkirmishMapDefinition>(FSoftObjectPath(this));
	Setup.MapPackageName = Map.ToSoftObjectPath().GetLongPackageName();
	Setup.RandomSeed = FMath::Rand();
	for (int32 Index = 0; Index < GetMaxPlayers(); ++Index)
	{
		FSkirmishSlotSetup& Slot = Setup.Slots.AddDefaulted_GetRef();
		Slot.Occupant = Index == 0 ? ESkirmishSlotOccupant::Human : ESkirmishSlotOccupant::AI;
		Slot.StartPosition = Index;
		Slot.Team = FMath::Clamp(StartPositions[Index].DefaultTeam, 0, RTSPlayers::MaxPlayers);
	}
	return Setup;
}

#if WITH_EDITOR
EDataValidationResult USkirmishMapDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	if (Map.IsNull())
	{
		Context.AddError(LOCTEXT("NoMap", "Skirmish map definition has no Map."));
		Result = EDataValidationResult::Invalid;
	}
	if (StartPositions.Num() < 2)
	{
		Context.AddError(LOCTEXT("NoStarts", "A skirmish map needs at least two start positions."));
		Result = EDataValidationResult::Invalid;
	}
	if (StartPositions.Num() > RTSPlayers::MaxPlayers)
	{
		Context.AddWarning(FText::Format(LOCTEXT("TooManyStarts", "Only the first {0} start positions are used."),
		                                 RTSPlayers::MaxPlayers));
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
