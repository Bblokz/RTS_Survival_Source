// Copyright (C) Bas Blokzijl - All rights reserved.

// The window of UW_WorldBuilder for units on the map: a click on one opens it, and it changes whose they are.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderUnits"

namespace WorldBuilderUnitsPrivate
{
	constexpr int32 WindowGaps = 2;
	constexpr int32 WindowTurns = 48;
	const FVector2D WindowPosition(-8.0, 78.0);
	constexpr float TurnStep = 45.f;
}

FWorldBuilderUnitChoice UW_WorldBuilder::FindUnitChoice() const
{
	FWorldBuilderUnitChoice Choice;
	if (M_Editor->GetSettings().Tool != EWorldBuilderTool::Units || M_Editor->GetIsPlacing())
	{
		return Choice;
	}
	const EWorldBuilderMapType Type = M_Editor->GetDocument()->Header.Type;
	for (const int32 Key : M_Editor->GetSelection())
	{
		const FWorldBuilderObject* const Object = M_Editor->GetDocument()->FindObject(Key);
		const FWorldBuilderCatalogEntry* const Entry = Object ? M_Editor->GetCatalog()->FindEntry(Object->CatalogId) : nullptr;
		if (not Entry || Entry->GetPalette() != EWorldBuilderPalette::Units)
		{
			continue;
		}
		const EWorldBuilderOwner Owner = WorldBuilderOwners::Fit(Object->Owner, Type);
		const bool bIsAircraft = Entry->Category == EWorldBuilderCategory::Aircraft;
		Choice.Name = Entry->DisplayName;
		Choice.Owner = Choice.Count == 0 || Choice.Owner == Owner ? Owner : EWorldBuilderOwner::None;
		Choice.bHasAircraft |= bIsAircraft;
		Choice.bIsAirborne |= bIsAircraft && Object->bIsAirborne;
		++Choice.Count;
	}
	return Choice;
}

void UW_WorldBuilder::RefreshUnitWindow()
{
	const FWorldBuilderUnitChoice Choice = FindUnitChoice();
	const FString Key = FString::Printf(TEXT("%d|%d|%d|%d|%s"), Choice.Count, static_cast<int32>(Choice.Owner),
	                                    Choice.bHasAircraft, Choice.bIsAirborne, *Choice.Name.ToString());
	if (Key == M_UnitWindowKey)
	{
		return;
	}
	M_UnitWindowKey = Key;
	if (IsValid(M_UnitWindow))
	{
		M_UnitWindow->RemoveFromParent();
	}
	M_UnitWindow = nullptr;
	if (Choice.Count > 0)
	{
		BuildUnitWindow(Choice);
	}
}

void UW_WorldBuilder::BuildUnitWindow(const FWorldBuilderUnitChoice& Choice)
{
	using namespace WorldBuilderUnitsPrivate;
	UVerticalBox* Body = nullptr;
	const FText Title = Choice.Count == 1 ? Choice.Name : FText::Format(LOCTEXT("ManyUnits", "{0} units"), Choice.Count);
	M_UnitWindow = Parts().Steel().MakePanel(Title, FText(), RTSSteel::PanelSize(WindowGaps, WindowTurns), Body);
	UCanvasPanelSlot* const WindowSlot = M_Canvas->AddChildToCanvas(M_UnitWindow);
	WindowSlot->SetAnchors(FAnchors(1.f, 0.f));
	WindowSlot->SetAlignment(FVector2D(1.0, 0.0));
	WindowSlot->SetPosition(WindowPosition);
	WindowSlot->SetAutoSize(true);

	Parts().AddHeading(*Body, LOCTEXT("Owner", "Belongs to"));
	AddOwnerButtons(*Body, Choice.Owner, [this](const EWorldBuilderOwner Owner) { M_Editor->SetSelectionOwner(Owner); });
	if (Choice.bHasAircraft)
	{
		Parts().AddCheck(*Body, LOCTEXT("Airborne", "Starts in the air"), Choice.bIsAirborne,
		                 [this, bIsAirborne = Choice.bIsAirborne] { M_Editor->SetSelectionAirborne(not bIsAirborne); });
	}
	Parts().AddHeading(*Body, LOCTEXT("Change", "Change"));
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("TurnLeft", "< Turn"), false, [this] { M_Editor->RotateSelection(-TurnStep); }),
		Parts().MakeButton(LOCTEXT("TurnRight", "Turn >"), false, [this] { M_Editor->RotateSelection(TurnStep); })
	});
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("Duplicate", "Duplicate"), false, [this] { M_Editor->DuplicateSelection(); }),
		Parts().MakeButton(LOCTEXT("Delete", "Delete"), false, [this] { M_Editor->DeleteSelection(); })
	});
	Parts().AddButtonRow(*Body, {Parts().MakeButton(LOCTEXT("Close", "Close"), true, [this] { M_Editor->Cancel(); })});
}

#undef LOCTEXT_NAMESPACE
