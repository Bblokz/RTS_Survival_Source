// Copyright (C) Bas Blokzijl - All rights reserved.

// The set of objects that the brush of UW_WorldBuilder scatters together, and the sets that the player keeps.

#include "W_WorldBuilder.h"

#include "Algo/Transform.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderPanelParts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderBrushSet"

namespace WorldBuilderBrushSetPanelPrivate
{
	constexpr int32 SetsPerRow = 2;
	constexpr float RowGap = 6.f;
}

void UW_WorldBuilder::ClickPaletteTile(const FName CatalogId)
{
	if (M_Editor->GetIsReplacing())
	{
		M_Editor->ReplaceSelection(CatalogId);
		return;
	}
	const bool bIsControlDown = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetModifierKeys().IsControlDown();
	if (bIsControlDown)
	{
		M_Editor->ToggleBrushMember(CatalogId);
		return;
	}
	// A second click puts the object down again.
	M_Editor->ChooseObject(M_Editor->GetSettings().PlaceId == CatalogId ? NAME_None : CatalogId);
}

void UW_WorldBuilder::AddBrushSet(UPanelWidget& Body)
{
	const TArray<FName> Members = M_Editor->GetBrushMembers();
	if (Members.Num() < 2)
	{
		return;
	}
	Parts().AddHeading(Body, LOCTEXT("Set", "Brush set"));
	UWrapBox* const Pictures = WorldBuilderPanelParts::AddTileBox(Parts(), Body, WorldBuilderPanelParts::SmallTileGap);
	for (const FName Id : Members)
	{
		const FWorldBuilderCatalogEntry* const Entry = M_Editor->GetCatalog()->FindEntry(Id);
		if (not Entry)
		{
			continue;
		}
		constexpr bool bHasFrame = true;
		Pictures->AddChildToWrapBox(Parts().MakePictureButton(
			FText::Format(LOCTEXT("TakeOut", "Take out: {0}"), Entry->DisplayName), LoadPicture(Entry->Icon), bHasFrame,
			[this, Id] { M_Editor->ToggleBrushMember(Id); }));
	}
	const FWorldBuilderBrushSet* const Kept = FindKeptBrushSet();
	if (Kept)
	{
		const FString Name = Kept->Name;
		UWorldBuilderButton* const Delete = Parts().MakeButton(
			FText::Format(LOCTEXT("Forget", "Delete set: {0}"), FText::FromString(Name)), false,
			[this, Name] { ForgetBrushSet(Name); });
		Parts().AddButtonRow(Body, {Delete});
		return;
	}
	AddBrushSetName(Body);
}

void UW_WorldBuilder::AddBrushSetName(UPanelWidget& Body)
{
	UWorldBuilderField* const Field = Parts().MakeField(FText::FromString(M_BrushSetName));
	Field->SetHintText(LOCTEXT("NameHint", "Name of the set"));
	Field->InitAction(WorldBuilderBrushSets::MaxNameLength, [this](const FText& Text) { M_BrushSetName = Text.ToString(); }, nullptr);
	Parts().AddSpaced(Body, *Field, WorldBuilderBrushSetPanelPrivate::RowGap);
	UWorldBuilderButton* const Save = Parts().MakeButton(LOCTEXT("Keep", "Save set"), false, [this] { KeepBrushSet(M_BrushSetName); });
	Parts().AddTip(*Save, LOCTEXT("KeepTip", "Keep this set for all your maps. A set with the same name is replaced"));
	Parts().AddButtonRow(Body, {Save});
}

void UW_WorldBuilder::AddKeptBrushSets(UPanelWidget& Body)
{
	const FWorldBuilderBrushSet* const Chosen = FindKeptBrushSet();
	TArray<UWorldBuilderButton*> Buttons;
	for (const FWorldBuilderBrushSet& Set : GetBrushSets())
	{
		const TArray<FName> Usable = WorldBuilderBrushSets::GetUsable(Set.Members, *M_Editor->GetCatalog(),
		                                                              M_Editor->GetDocument()->Header.LandscapeId);
		const FWorldBuilderCatalogEntry* const First =
			Usable.IsEmpty() ? nullptr : M_Editor->GetCatalog()->FindEntry(Usable[0]);
		if (First && First->GetPalette() == GetPalette())
		{
			Buttons.Add(Parts().MakeButton(FText::FromString(Set.Name), &Set == Chosen,
			                               [this, Usable] { M_Editor->ChooseBrushMembers(Usable); }));
		}
	}
	if (Buttons.IsEmpty())
	{
		return;
	}
	Parts().AddHeading(Body, LOCTEXT("KeptSets", "Saved brush sets"));
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Buttons, WorldBuilderBrushSetPanelPrivate::SetsPerRow);
}

// ------------------------------------------------------------------------------------------------- The saved sets

const TArray<FWorldBuilderBrushSet>& UW_WorldBuilder::GetBrushSets()
{
	if (not M_BrushSets.IsSet())
	{
		M_BrushSets = WorldBuilderBrushSets::Load(WorldBuilderBrushSets::GetFilePath());
	}
	return M_BrushSets.GetValue();
}

const FWorldBuilderBrushSet* UW_WorldBuilder::FindKeptBrushSet()
{
	TSet<FName> Members;
	Members.Append(M_Editor->GetBrushMembers());
	if (Members.Num() < 2)
	{
		return nullptr;
	}
	return GetBrushSets().FindByPredicate([this, &Members](const FWorldBuilderBrushSet& Set)
	{
		TSet<FName> Kept;
		Kept.Append(WorldBuilderBrushSets::GetUsable(Set.Members, *M_Editor->GetCatalog(),
		                                             M_Editor->GetDocument()->Header.LandscapeId));
		return Kept.Num() == Members.Num() && Kept.Includes(Members);
	});
}

void UW_WorldBuilder::KeepBrushSet(const FString& Name)
{
	// A second game can have kept others meanwhile.
	M_BrushSets.Reset();
	TArray<FWorldBuilderBrushSet> Sets = GetBrushSets();
	constexpr bool bIsProblem = true;
	if (not WorldBuilderBrushSets::Keep({Name, M_Editor->GetBrushMembers()}, Sets))
	{
		ShowMessage(Name.TrimStartAndEnd().IsEmpty()
			            ? LOCTEXT("NoName", "Give the set a name first")
			            : FText::Format(LOCTEXT("TooMany", "You can keep {0} sets"), WorldBuilderBrushSets::MaxSets), bIsProblem);
		return;
	}
	M_BrushSetName.Reset();
	SaveBrushSets(MoveTemp(Sets));
}

void UW_WorldBuilder::ForgetBrushSet(const FString& Name)
{
	M_BrushSets.Reset();
	TArray<FWorldBuilderBrushSet> Sets = GetBrushSets();
	Sets.RemoveAll([&Name](const FWorldBuilderBrushSet& Set) { return Set.Name == Name; });
	SaveBrushSets(MoveTemp(Sets));
}

void UW_WorldBuilder::SaveBrushSets(TArray<FWorldBuilderBrushSet>&& Sets)
{
	M_BrushSets = MoveTemp(Sets);
	++M_BrushSetsRevision;
	bM_NeedsRefresh = true;
	if (not WorldBuilderBrushSets::Save(WorldBuilderBrushSets::GetFilePath(), M_BrushSets.GetValue()))
	{
		constexpr bool bIsProblem = true;
		ShowMessage(LOCTEXT("NotSaved", "The brush sets could not be saved"), bIsProblem);
	}
}

FString UW_WorldBuilder::MakeBrushKey() const
{
	TArray<FString> Names;
	Algo::Transform(M_Editor->GetBrushMembers(), Names, [](const FName Id) { return Id.ToString(); });
	return FString::Printf(TEXT("|%d|%u|%s"), M_Editor->GetIsReplacing(), M_BrushSetsRevision, *FString::Join(Names, TEXT(",")));
}

#undef LOCTEXT_NAMESPACE
