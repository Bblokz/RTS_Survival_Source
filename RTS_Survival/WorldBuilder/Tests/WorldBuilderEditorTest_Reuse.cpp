// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for select alike, replace, the brush set and the recovery copy.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutosave.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"

namespace WorldBuilderEditorReuseStepsPrivate
{
	const FVector2D RockPlace(9000.0, -9000.0);
	const FVector2D ForestPlace(-9000.0, -9000.0);
	constexpr double SpacingCm = 1500.0;
	constexpr int32 RockCount = 3;
	// Outside the small screen of the double click.
	const FVector2D FarPlace(-9000.0, 9000.0);

	FString GetFolder()
	{
		return FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / TEXT("RecoveryTest");
	}

	/** @return Entries of a category that a brush can scatter, or null. */
	const FWorldBuilderCatalogEntry* Find(const UWorldBuilderEditor& Editor, const EWorldBuilderCategory Category)
	{
		const FName Landscape = Editor.GetDocument()->Header.LandscapeId;
		return Editor.GetCatalog()->Entries.FindByPredicate([Category, Landscape](const FWorldBuilderCatalogEntry& Entry)
		{
			return Entry.Category == Category && (Entry.bCanScatter || Entry.GetHasOwner())
				&& (Entry.Landscapes.IsEmpty() || Entry.Landscapes.Contains(Landscape));
		});
	}

	/** @param Around Counts only what is nearer to the rocks than this to the north and to the east. */
	int32 Count(const UWorldBuilderEditor& Editor, const FName Id, const double Around = TNumericLimits<double>::Max())
	{
		int32 Found = 0;
		for (const FWorldBuilderObject& Object : Editor.GetDocument()->Objects)
		{
			const bool bIsNear = (Object.Position - RockPlace).GetAbsMax() <= Around;
			Found += Object.CatalogId == Id && bIsNear ? 1 : 0;
		}
		return Found;
	}
}

void UWorldBuilderEditorTestSubsystem::AddReuseSteps()
{
	constexpr bool bPicture = true;
	M_Steps.Add({TEXT("11a_select_alike"), [this] { M_Widget->CloseDialog(); StepSelectAlike(); }, bPicture});
	M_Steps.Add({TEXT("11a1_replace_choice"), [this] { StepReplaceChoice(); }, bPicture});
	M_Steps.Add({TEXT("11a2_replaced"), [this] { StepReplaced(); }, bPicture});
	M_Steps.Add({TEXT("11a3_brush_set"), [this] { StepBrushSet(); }, bPicture});
	M_Steps.Add({TEXT("11a4_recovery"), [this] { StepRecovery(); }, bPicture});
	M_Steps.Add({TEXT("reuse_off"), [this] { StepReuseOff(); }, false});
}

void UWorldBuilderEditorTestSubsystem::ClickObject(const FVector2D& Position)
{
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Objects;
	M_Editor->GetSettings().PlaceId = NAME_None;
	M_Editor->ApplySettings();
	M_Editor->Cancel();
	Drag(Position, Position);
}

void UWorldBuilderEditorTestSubsystem::StepSelectAlike()
{
	using namespace WorldBuilderEditorReuseStepsPrivate;
	M_CountBeforeReuse = M_Editor->GetHistory().GetUndoCount();
	const FWorldBuilderCatalogEntry* const Rock = Find(*M_Editor, EWorldBuilderCategory::Rocks);
	const FWorldBuilderCatalogEntry* const Tank = Find(*M_Editor, EWorldBuilderCategory::Tanks);
	Check(Rock && Tank, TEXT("catalog_has_a_rock_and_a_tank"));
	if (not Rock || not Tank)
	{
		return;
	}
	for (int32 Index = 0; Index < RockCount; ++Index)
	{
		Place(Rock->Id, RockPlace + FVector2D(0.0, Index * SpacingCm));
	}
	Place(Rock->Id, FarPlace);
	ClickObject(RockPlace);
	Check(M_Editor->GetSelection().Num() == 1, TEXT("click_selects_the_rock"));
	M_Editor->SelectAlike();
	Check(M_Editor->GetSelection().Num() == Count(*M_Editor, Rock->Id), TEXT("select_alike"),
	      FString::FromInt(M_Editor->GetSelection().Num()));
	LookAt(RockPlace);
}

void UWorldBuilderEditorTestSubsystem::StepReplaceChoice()
{
	using namespace WorldBuilderEditorReuseStepsPrivate;
	FWorldBuilderPointer Pointer;
	Pointer.bIsOnGround = true;
	Pointer.bIsDoubleClick = true;
	Pointer.Ground = FVector(RockPlace, GetHeightAt(RockPlace));
	constexpr double EyeHeight = 5000.0;
	Pointer.RayStart = Pointer.Ground + FVector(0.0, 0.0, EyeHeight);
	Pointer.RayDirection = FVector::DownVector;
	// A screen that shows the row of rocks and not the one far away: one pixel for every cm.
	constexpr double ScreenCm = 8000.0;
	Pointer.ScreenSize = FVector2D(ScreenCm);
	Pointer.Project = [ScreenCm](const FVector& World, FVector2D& OutScreen)
	{
		OutScreen = FVector2D(World) - RockPlace + FVector2D(ScreenCm * 0.5);
		return true;
	};
	M_Editor->PressPrimary(Pointer);
	M_Editor->ReleasePrimary(Pointer);
	const FWorldBuilderCatalogEntry* const Rock = Find(*M_Editor, EWorldBuilderCategory::Rocks);
	const int32 OnScreen = Rock ? Count(*M_Editor, Rock->Id, ScreenCm * 0.5) : 0;
	const int32 Everywhere = Rock ? Count(*M_Editor, Rock->Id) : 0;
	Check(M_Editor->GetSelection().Num() == OnScreen && OnScreen >= RockCount && OnScreen < Everywhere,
	      TEXT("double_click_selects_on_the_screen"), FString::Printf(TEXT("%d, %d"), M_Editor->GetSelection().Num(), OnScreen));
	M_Editor->StartReplacing();
	Check(M_Editor->GetIsReplacing(), TEXT("replace_starts"));
	M_Editor->Cancel();
	Check(not M_Editor->GetIsReplacing() && M_Editor->GetSelection().Num() == OnScreen, TEXT("escape_stops_replacing_only"));
	M_Editor->StartReplacing();
	M_Widget->ShowCategory(EWorldBuilderCategory::Trees);
}

void UWorldBuilderEditorTestSubsystem::StepReplaced()
{
	using namespace WorldBuilderEditorReuseStepsPrivate;
	const FWorldBuilderCatalogEntry* const Rock = Find(*M_Editor, EWorldBuilderCategory::Rocks);
	const FWorldBuilderCatalogEntry* const Tree = Find(*M_Editor, EWorldBuilderCategory::Trees);
	const FWorldBuilderCatalogEntry* const Tank = Find(*M_Editor, EWorldBuilderCategory::Tanks);
	Check(Rock && Tree && Tank, TEXT("catalog_can_replace"));
	if (not Rock || not Tree || not Tank)
	{
		return;
	}
	const TSet<int32> Selected = M_Editor->GetSelection();
	const int32 Rocks = Count(*M_Editor, Rock->Id);
	const int32 Trees = Count(*M_Editor, Tree->Id);
	M_Editor->ReplaceSelection(Tree->Id);
	Check(Count(*M_Editor, Tree->Id) == Trees + Selected.Num() && Count(*M_Editor, Rock->Id) == Rocks - Selected.Num(), TEXT("replace"));
	Check(M_Editor->GetSelection().Includes(Selected) && not M_Editor->GetIsReplacing(), TEXT("replace_keeps_the_selection"));
	M_Editor->Undo();
	Check(Count(*M_Editor, Rock->Id) == Rocks && Count(*M_Editor, Tree->Id) == Trees, TEXT("one_undo_takes_replace_back"));
	M_Editor->ReplaceSelection(Tank->Id);
	const FWorldBuilderObject* const Made = Selected.IsEmpty() ? nullptr : M_Editor->GetDocument()->FindObject(*Selected.CreateConstIterator());
	Check(Made && Made->CatalogId == Tank->Id && Made->Owner != EWorldBuilderOwner::None
	      && M_Editor->GetSettings().Tool == EWorldBuilderTool::Units, TEXT("replace_makes_units"));
	M_Editor->Undo();
	M_Editor->ReplaceSelection(Tree->Id);
}

void UWorldBuilderEditorTestSubsystem::StepBrushSet()
{
	using namespace WorldBuilderEditorReuseStepsPrivate;
	const EWorldBuilderCategory Categories[] = {
		EWorldBuilderCategory::Trees, EWorldBuilderCategory::Plants, EWorldBuilderCategory::Rocks
	};
	M_Editor->ChooseObject(NAME_None);
	for (const EWorldBuilderCategory Category : Categories)
	{
		const FWorldBuilderCatalogEntry* const Entry = Find(*M_Editor, Category);
		Check(Entry != nullptr, TEXT("catalog_can_scatter"));
		M_Editor->ToggleBrushMember(Entry ? Entry->Id : NAME_None);
	}
	const TArray<FName> Members = M_Editor->GetBrushMembers();
	Check(Members.Num() == UE_ARRAY_COUNT(Categories), TEXT("brush_set"), FString::FromInt(Members.Num()));
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	constexpr float ForestRadiusM = 30.f;
	constexpr double CmPerMetre = 100.0;
	Settings.RadiusM = ForestRadiusM;
	Settings.ScatterDensity = 3.f;
	const int32 Before = M_Editor->GetDocument()->Objects.Num();
	Stroke(ForestPlace, ForestPlace);
	int32 Kinds = 0;
	for (const FName Id : Members)
	{
		const bool bIsThere = M_Editor->GetDocument()->Objects.ContainsByPredicate([Id](const FWorldBuilderObject& Object)
		{
			return Object.CatalogId == Id && FVector2D::Distance(Object.Position, ForestPlace) <= ForestRadiusM * CmPerMetre;
		});
		Kinds += bIsThere ? 1 : 0;
	}
	Check(Kinds > 1, TEXT("brush_mixes"), FString::FromInt(Kinds));
	constexpr bool bShift = true;
	Stroke(ForestPlace, ForestPlace, bShift);
	Check(M_Editor->GetDocument()->Objects.Num() == Before, TEXT("brush_erases_the_whole_set"));
	M_Editor->Undo();
	M_Widget->KeepBrushSet(TEXT("Test forest"));
	LookAt(ForestPlace);
}

void UWorldBuilderEditorTestSubsystem::StepRecovery()
{
	using namespace WorldBuilderEditorReuseStepsPrivate;
	M_Widget->ForgetBrushSet(TEXT("Test forest"));
	M_Editor->Cancel();
	IFileManager::Get().DeleteDirectory(*GetFolder(), false, true);
	FWorldBuilderAutosave Autosave;
	FWorldBuilderRecovery Other(GetFolder());
	Check(M_Editor->GetHasUnsavedChanges() && not Autosave.Tick(*M_Editor, Other, 0.0), TEXT("autosave_waits"));
	Check(Autosave.Tick(*M_Editor, Other, FWorldBuilderAutosave::IntervalSeconds), TEXT("autosave_writes"));
	Other.FinishWriting();
	Check(not Autosave.Tick(*M_Editor, Other, FWorldBuilderAutosave::IntervalSeconds * 3.0), TEXT("autosave_rests_without_changes"));
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (not IsValid(Session))
	{
		Check(false, TEXT("session"));
		return;
	}
	Session->UseRecoveryFolder(GetFolder());
	Check(not Session->GetRecovery()->FindLeftCopy(), TEXT("copy_of_a_running_game_is_not_offered"));
	// As if that game died.
	Other.Abandon();
	constexpr bool bIsFirstMap = false;
	Check(M_Widget->OfferRecovery(bIsFirstMap) && M_Widget->GetIsDialogOpen(), TEXT("recovery_is_offered"));
	const FWorldBuilderRecovery::FLeftCopy* const Left = Session->GetRecovery()->GetLeftCopy();
	Check(Left && Left->Document->Header.Id == M_Editor->GetDocument()->Header.Id
	      && Left->Document->Objects.Num() == M_Editor->GetDocument()->Objects.Num(), TEXT("copy_has_the_map"));
}

void UWorldBuilderEditorTestSubsystem::StepCloseWithChanges()
{
	FString Folder;
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (not FParse::Value(FCommandLine::Get(), TEXT("RTSWorldBuilderCloseCopy="), Folder) || not IsValid(Session))
	{
		return;
	}
	M_Editor->Undo();
	Session->UseRecoveryFolder(Folder);
	Check(M_Editor->GetHasUnsavedChanges(), TEXT("closes_with_changes"));
}

void UWorldBuilderEditorTestSubsystem::StepReuseOff()
{
	using namespace WorldBuilderEditorReuseStepsPrivate;
	M_Widget->CloseDialog();
	if (UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this); IsValid(Session) && Session->GetRecovery())
	{
		Session->GetRecovery()->DiscardLeftCopy();
		Check(not Session->GetRecovery()->FindLeftCopy(), TEXT("discarded_copy_is_gone"));
		Session->UseRecoveryFolder(FString());
	}
	IFileManager::Get().DeleteDirectory(*GetFolder(), false, true);
	M_Editor->ChooseObject(NAME_None);
	while (M_Editor->GetHistory().GetUndoCount() > M_CountBeforeReuse)
	{
		M_Editor->Undo();
	}
	M_Editor->Cancel();
	LookAt(FVector2D::ZeroVector);
}

#endif
