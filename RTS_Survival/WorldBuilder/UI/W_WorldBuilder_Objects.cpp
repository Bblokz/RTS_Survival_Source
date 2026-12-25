// Copyright (C) Bas Blokzijl - All rights reserved.

// The panels of UW_WorldBuilder that place things of the catalog: objects, units and buildings with an owner, and decals
// and doodads.

#include "W_WorldBuilder.h"

#include "Algo/Sort.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCameraPawn.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderFactBadges.h"
#include "WorldBuilderPanelParts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderObjects"

namespace WorldBuilderObjectsPrivate
{
	using namespace WorldBuilderPanelParts;

	constexpr float ObjectTileSize = 84.f;
	// More tiles than this do not help anyone who searches by name.
	constexpr int32 MaxFoundTiles = 60;
	constexpr float CategoryWidth = 206.f;
	constexpr float SearchWidth = 196.f;
	constexpr float IconRowGap = 5.f;
	constexpr int32 OwnersPerRow = 2;
	// The first look at a long list loads its pictures over several frames.
	constexpr double FillSecondsPerFrame = 0.03;

	FText GetObjectCategoryLabel(const EWorldBuilderCategory Category)
	{
		switch (Category)
		{
		case EWorldBuilderCategory::Resources: return LOCTEXT("CatResources", "Resources");
		case EWorldBuilderCategory::CapturePoints: return LOCTEXT("CatCapture", "Capture");
		case EWorldBuilderCategory::Garrisons: return LOCTEXT("CatGarrisons", "Garrisons");
		case EWorldBuilderCategory::Buildings: return LOCTEXT("CatBuildings", "Buildings");
		case EWorldBuilderCategory::Ruins: return LOCTEXT("CatRuins", "Ruins");
		case EWorldBuilderCategory::Industrial: return LOCTEXT("CatIndustrial", "Industry");
		case EWorldBuilderCategory::Military: return LOCTEXT("CatMilitary", "Military");
		case EWorldBuilderCategory::Farm: return LOCTEXT("CatFarm", "Farm");
		case EWorldBuilderCategory::Walls: return LOCTEXT("CatWalls", "Walls");
		case EWorldBuilderCategory::Obstacles: return LOCTEXT("CatObstacles", "Obstacles");
		case EWorldBuilderCategory::Trees: return LOCTEXT("CatTrees", "Trees");
		case EWorldBuilderCategory::Plants: return LOCTEXT("CatPlants", "Plants");
		case EWorldBuilderCategory::Rocks: return LOCTEXT("CatRocks", "Rocks");
		case EWorldBuilderCategory::Props: return LOCTEXT("CatProps", "Props");
		default: return LOCTEXT("CatWrecks", "Wrecks");
		}
	}

	FText GetCategoryLabel(const EWorldBuilderCategory Category)
	{
		switch (Category)
		{
		case EWorldBuilderCategory::EnemyBuildings: return LOCTEXT("CatBases", "Buildings");
		case EWorldBuilderCategory::Expansions: return LOCTEXT("CatExpansions", "Expansions");
		case EWorldBuilderCategory::WeaponPits: return LOCTEXT("CatPits", "Weapon pits");
		case EWorldBuilderCategory::Barriers: return LOCTEXT("CatBarriers", "Barriers");
		case EWorldBuilderCategory::Trenches: return LOCTEXT("CatTrenches", "Trenches");
		case EWorldBuilderCategory::Tanks: return LOCTEXT("CatTanks", "Tanks");
		case EWorldBuilderCategory::Vehicles: return LOCTEXT("CatVehicles", "Cars and trucks");
		case EWorldBuilderCategory::Infantry: return LOCTEXT("CatInfantry", "Infantry");
		case EWorldBuilderCategory::TeamWeapons: return LOCTEXT("CatTeamWeapons", "Team weapons");
		case EWorldBuilderCategory::Aircraft: return LOCTEXT("CatAircraft", "Aircraft");
		case EWorldBuilderCategory::Doodads: return LOCTEXT("CatDoodads", "Doodads");
		case EWorldBuilderCategory::DecalsCraters: return LOCTEXT("CatDecalsCraters", "Craters");
		case EWorldBuilderCategory::DecalsFire: return LOCTEXT("CatDecalsFire", "Fire and soot");
		case EWorldBuilderCategory::DecalsRubble: return LOCTEXT("CatDecalsRubble", "Rubble and debris");
		case EWorldBuilderCategory::DecalsGround: return LOCTEXT("CatDecalsGround", "Dirt, tracks and water");
		case EWorldBuilderCategory::DecalsFloors: return LOCTEXT("CatDecalsFloors", "Floors and cracks");
		case EWorldBuilderCategory::DecalsStains: return LOCTEXT("CatDecalsStains", "Stains and wall damage");
		case EWorldBuilderCategory::DecalsMarkings: return LOCTEXT("CatDecalsMarkings", "Signs and markings");
		case EWorldBuilderCategory::DecalsSpecial: return LOCTEXT("CatDecalsSpecial", "Radixite, frost and light");
		default: return GetObjectCategoryLabel(Category);
		}
	}

	EWorldBuilderCategory GetFirstCategory(const EWorldBuilderPalette Palette)
	{
		switch (Palette)
		{
		case EWorldBuilderPalette::Units: return EWorldBuilderCategory::EnemyBuildings;
		case EWorldBuilderPalette::Doodads: return EWorldBuilderCategory::Doodads;
		default: return EWorldBuilderCategory::Resources;
		}
	}
}

EWorldBuilderPalette UW_WorldBuilder::GetPalette() const
{
	return WorldBuilderTools::GetPalette(M_Editor->GetSettings().Tool).Get(EWorldBuilderPalette::Objects);
}

EWorldBuilderCategory UW_WorldBuilder::GetCategory() const
{
	const EWorldBuilderCategory* const Chosen = M_Categories.Find(GetPalette());
	return Chosen ? *Chosen : WorldBuilderObjectsPrivate::GetFirstCategory(GetPalette());
}

void UW_WorldBuilder::ShowCategory(const EWorldBuilderCategory Category)
{
	M_Categories.Add(WorldBuilderPalettes::Get(Category), Category);
	bM_ShowsAll = false;
	RefillPalette();
}

void UW_WorldBuilder::ShowAllObjects()
{
	bM_ShowsAll = true;
	RefillPalette();
}

void UW_WorldBuilder::RefillPalette()
{
	M_Search.Reset();
	bM_IsCategoryListOpen = false;
	// The search is not part of the panel's key.
	M_PanelKey.Reset();
	bM_NeedsRefresh = true;
}

void UW_WorldBuilder::BuildObjectsPanel(UPanelWidget& Body)
{
	const FWorldBuilderCatalogEntry* const Chosen =
		M_Editor->GetIsPlacing() ? M_Editor->GetCatalog()->FindEntry(M_Editor->GetSettings().PlaceId) : nullptr;
	if (GetPalette() == EWorldBuilderPalette::Units)
	{
		AddUnitOptions(Body, Chosen);
	}
	if (Chosen)
	{
		AddPlacementOptions(Body, *Chosen);
	}
	else if (M_Editor->GetIsReplacing())
	{
		AddReplaceChoice(Body);
	}
	else if (not M_Editor->GetSelection().IsEmpty())
	{
		AddSelectionActions(Body);
	}
	else
	{
		if (M_Editor->GetHasCopied())
		{
			Parts().AddButtonRow(Body, {MakePasteButton()});
		}
		AddKeptBrushSets(Body);
	}
	AddCategoryRow(Body);
	if (bM_IsCategoryListOpen)
	{
		AddCategoryList(Body);
	}
	AddPalette(Body);
}

// ----------------------------------------------------------------------------------------------- Palette

void UW_WorldBuilder::AddCategoryRow(UPanelWidget& Body)
{
	using namespace WorldBuilderObjectsPrivate;
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UWorldBuilderButton* const Dropdown = Parts().MakeDropdown(
		bM_ShowsAll ? LOCTEXT("AllLabel", "All, A to Z") : GetCategoryLabel(GetCategory()), [this] { ToggleCategoryList(); });
	Parts().AddTip(*Dropdown, LOCTEXT("CategoryTip", "Pick a category, or everything sorted by name"));
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Dropdown, CategoryWidth, 0.f));
	UWorldBuilderField* const Search = Parts().MakeField(FText::FromString(M_Search));
	Search->SetHintText(LOCTEXT("SearchHint", "Search"));
	Parts().AddTip(*Search, GetPalette() == EWorldBuilderPalette::Objects
		                        ? LOCTEXT("SearchObjectsTip", "Search all categories of this panel by name, or for \"sound\"")
		                        : LOCTEXT("SearchTip", "Search all categories of this panel by name"));
	Search->InitAction(WorldBuilderLimits::MaxNameLength, [this](const FText& Text) { SearchObjects(Text.ToString()); }, nullptr);
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Search, SearchWidth, RTSSteel::FieldHeight))
	   ->SetPadding(FMargin(TileGap, 0.f, 0.f, 0.f));
	Parts().AddSpaced(Body, *Row, RTSSteel::SectionGap);
}

void UW_WorldBuilder::SearchObjects(const FString& Text)
{
	M_Search = Text.TrimStartAndEnd();
	if (IsValid(M_PaletteTiles))
	{
		FillPalette();
	}
}

void UW_WorldBuilder::AddCategoryList(UPanelWidget& Body)
{
	using namespace WorldBuilderObjectsPrivate;
	Parts().AddButtonRow(Body, {
		Parts().MakeButton(LOCTEXT("AllObjects", "All, A to Z"), bM_ShowsAll, [this] { ShowAllObjects(); })
	});
	TArray<UWorldBuilderButton*> Categories;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderCategory::Count); ++Index)
	{
		const EWorldBuilderCategory Category = static_cast<EWorldBuilderCategory>(Index);
		if (WorldBuilderPalettes::Get(Category) != GetPalette())
		{
			continue;
		}
		const bool bIsActive = not bM_ShowsAll && Category == GetCategory();
		Categories.Add(Parts().MakeButton(GetCategoryLabel(Category), bIsActive, [this, Category] { ShowCategory(Category); }));
	}
	AddButtonGrid(Parts(), Body, Categories);
}

void UW_WorldBuilder::AddPalette(UPanelWidget& Body)
{
	M_PaletteTiles = WorldBuilderPanelParts::AddTileBox(Parts(), Body);
	FillPalette();
}

bool UW_WorldBuilder::GetIsInPalette(const FWorldBuilderCatalogEntry& Entry) const
{
	const FWorldBuilderMapHeader& Header = M_Editor->GetDocument()->Header;
	const bool bFitsLandscape = Entry.Landscapes.IsEmpty() || Entry.Landscapes.Contains(Header.LandscapeId);
	if (not bFitsLandscape || Entry.GetPalette() != GetPalette())
	{
		return false;
	}
	const bool bIsForEnemy = GetPalette() == EWorldBuilderPalette::Units
		&& WorldBuilderOwners::Fit(M_Editor->GetSettings().PlaceOwner, Header.Type) == EWorldBuilderOwner::Enemy;
	const EWorldBuilderEnemyFaction Faction = M_Editor->GetDocument()->Mission.EnemyAI.Faction;
	if (bIsForEnemy && not WorldBuilderRosters::GetFitsEnemy(Entry, *M_Editor->GetCatalog(), Faction))
	{
		return false;
	}
	if (not M_Search.IsEmpty())
	{
		const bool bIsFoundBySound = WorldBuilderObjectFacts::GetHasSound(Entry.GetFacts())
			&& WorldBuilderObjectFacts::GetIsSoundSearch(M_Search);
		return bIsFoundBySound || Entry.DisplayName.ToString().Contains(M_Search);
	}
	return bM_ShowsAll || Entry.Category == GetCategory();
}

void UW_WorldBuilder::FillPalette()
{
	using namespace WorldBuilderObjectsPrivate;
	M_PaletteTiles->ClearChildren();
	M_TilesToAdd.Reset();
	TArray<const FWorldBuilderCatalogEntry*> Shown;
	for (const FWorldBuilderCatalogEntry& Entry : M_Editor->GetCatalog()->Entries)
	{
		if (GetIsInPalette(Entry))
		{
			Shown.Add(&Entry);
		}
	}
	if (bM_ShowsAll || not M_Search.IsEmpty())
	{
		// The names are looked at many times, and CompareTo knows how the player's language sorts them.
		Algo::Sort(Shown, [](const FWorldBuilderCatalogEntry* First, const FWorldBuilderCatalogEntry* Second)
		{
			return First->DisplayName.CompareToCaseIgnored(Second->DisplayName) < 0;
		});
	}
	const bool bShowsEveryTile = M_Search.IsEmpty() || WorldBuilderObjectFacts::GetIsSoundSearch(M_Search);
	const int32 Count = bShowsEveryTile ? Shown.Num() : FMath::Min(Shown.Num(), MaxFoundTiles);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		M_TilesToAdd.Add(Shown[Index]->Id);
	}
	if (Count == 0)
	{
		M_PaletteTiles->AddChildToWrapBox(Parts().Steel().MakeText(LOCTEXT("NothingFound", "Nothing has this name."),
		                                                          RTSSteel::SmallSize, M_Skin.Muted()));
	}
	AddWaitingTiles();
}

void UW_WorldBuilder::AddWaitingTiles()
{
	if (M_TilesToAdd.IsEmpty() || not IsValid(M_PaletteTiles))
	{
		return;
	}
	const double Until = FPlatformTime::Seconds() + WorldBuilderObjectsPrivate::FillSecondsPerFrame;
	int32 Added = 0;
	while (Added < M_TilesToAdd.Num() && FPlatformTime::Seconds() < Until)
	{
		const FWorldBuilderCatalogEntry* const Entry = M_Editor->GetCatalog()->FindEntry(M_TilesToAdd[Added]);
		++Added;
		if (Entry)
		{
			AddPaletteTile(*Entry);
		}
	}
	M_TilesToAdd.RemoveAt(0, Added);
	// Only the whole list is long enough for the place where the player had scrolled to.
	if (M_TilesToAdd.IsEmpty() && M_KeptScroll > 0.f)
	{
		M_PanelBody->SetScrollOffset(M_KeptScroll);
		M_KeptScroll = 0.f;
	}
}

void UW_WorldBuilder::AddPaletteTile(const FWorldBuilderCatalogEntry& Entry)
{
	const FName Id = Entry.Id;
	const bool bIsChosen = M_Editor->GetSettings().PlaceId == Id || M_Editor->GetBrushMembers().Contains(Id);
	const bool bHasBadges = Entry.GetPalette() == EWorldBuilderPalette::Objects;
	const EWorldBuilderObjectFact Facts = bHasBadges ? Entry.GetFacts() : EWorldBuilderObjectFact::None;
	UWidget* const Badges = WorldBuilderFactBadges::Make(Parts(), Facts, [this](const TCHAR* Icon) { return LoadIcon(Icon); });
	constexpr int32 NameLines = 3;
	UWorldBuilderButton* const Tile = Parts().MakeTile(Entry.DisplayName, LoadPicture(Entry.Icon),
	                                                   WorldBuilderObjectsPrivate::ObjectTileSize, bIsChosen,
	                                                   [this, Id] { ClickPaletteTile(Id); }, NameLines, Badges);
	if (Badges)
	{
		Parts().AddTip(*Tile, WorldBuilderFactBadges::GetTip(Entry.DisplayName, Facts));
	}
	M_PaletteTiles->AddChildToWrapBox(Tile);
}

// ------------------------------------------------------------------------------------- Placing and selection

void UW_WorldBuilder::AddOwnerButtons(UPanelWidget& Body, const EWorldBuilderOwner Chosen,
                                      TFunction<void(EWorldBuilderOwner)> Choose)
{
	const EWorldBuilderMapType Type = M_Editor->GetDocument()->Header.Type;
	TArray<UWorldBuilderButton*> Owners;
	for (const EWorldBuilderOwner Owner : WorldBuilderOwners::Get(Type))
	{
		Owners.Add(Parts().MakeButton(WorldBuilderOwners::GetName(Owner, Type), Owner == Chosen,
		                              [Owner, Choose] { Choose(Owner); }));
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Owners, WorldBuilderObjectsPrivate::OwnersPerRow);
}

void UW_WorldBuilder::AddUnitOptions(UPanelWidget& Body, const FWorldBuilderCatalogEntry* Chosen)
{
	const FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Parts().AddHeading(Body, LOCTEXT("NewOwner", "New units belong to"));
	AddOwnerButtons(Body, WorldBuilderOwners::Fit(Settings.PlaceOwner, M_Editor->GetDocument()->Header.Type),
	                [this](const EWorldBuilderOwner Owner)
	{
		M_Editor->GetSettings().PlaceOwner = Owner;
		M_Editor->ApplySettings();
	});
	const bool bIsAircraft = Chosen ? Chosen->Category == EWorldBuilderCategory::Aircraft
		                         : GetCategory() == EWorldBuilderCategory::Aircraft;
	if (bIsAircraft)
	{
		Parts().AddCheck(Body, LOCTEXT("PlaceAirborne", "Starts in the air"), Settings.bPlaceAirborne, [this]
		{
			M_Editor->GetSettings().bPlaceAirborne = not M_Editor->GetSettings().bPlaceAirborne;
			M_Editor->ApplySettings();
		});
	}
}

void UW_WorldBuilder::AddPlacementOptions(UPanelWidget& Body, const FWorldBuilderCatalogEntry& Entry)
{
	using namespace WorldBuilderObjectsPrivate;
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Parts().AddHeading(Body, FText::Format(LOCTEXT("Placing", "Placing: {0}"), GetPlacingText()));
	const auto Toggle = [this](bool FWorldBuilderToolSettings::* Flag)
	{
		return [this, Flag]
		{
			M_Editor->GetSettings().*Flag = not (M_Editor->GetSettings().*Flag);
			M_Editor->ApplySettings();
		};
	};
	Parts().AddCheck(Body, LOCTEXT("RandomYaw", "Random rotation"), Settings.bRandomYaw,
	                 Toggle(&FWorldBuilderToolSettings::bRandomYaw));
	const bool bCanScaleOther = M_Editor->GetBrushMembers().ContainsByPredicate([this](const FName Id)
	{
		const FWorldBuilderCatalogEntry* const Member = M_Editor->GetCatalog()->FindEntry(Id);
		return Member && Member->bCanScale;
	});
	if (Entry.bCanScale || bCanScaleOther)
	{
		Parts().AddCheck(Body, LOCTEXT("RandomScale", "Random size"), Settings.bRandomScale,
		                 Toggle(&FWorldBuilderToolSettings::bRandomScale));
		Parts().AddSlider(Body, {LOCTEXT("PlaceScale", "Size"), WorldBuilderLimits::MinObjectScale,
			WorldBuilderLimits::MaxObjectScale, Settings.PlaceScale, &FormatPercent,
			[&Settings](const float Value, bool) { Settings.PlaceScale = Value; }});
	}
	if (Entry.bCanScatter)
	{
		Parts().AddCheck(Body, LOCTEXT("Scatter", "Scatter with a brush"), Settings.bScatter,
		                 Toggle(&FWorldBuilderToolSettings::bScatter),
		                 LOCTEXT("ScatterTip", "Ctrl + click more pictures to scatter them together"));
	}
	if (Entry.bCanScatter && Settings.bScatter)
	{
		AddScatterOptions(Body);
		AddBrushSet(Body);
		AddKeptBrushSets(Body);
	}
}

void UW_WorldBuilder::AddScatterOptions(UPanelWidget& Body)
{
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	constexpr float MinDensity = 0.1f;
	constexpr float MaxDensity = 10.f;
	constexpr bool bWithStrength = false;
	AddBrushSliders(Body, bWithStrength);
	Parts().AddSlider(Body, {LOCTEXT("Density", "Objects per 100 m²"), MinDensity, MaxDensity, Settings.ScatterDensity,
		[](const float Value)
		{
			FNumberFormattingOptions Options;
			Options.SetMaximumFractionalDigits(1);
			return FText::AsNumber(Value, &Options);
		},
		[&Settings](const float Value, bool) { Settings.ScatterDensity = Value; }});
}

void UW_WorldBuilder::AddSelectionActions(UPanelWidget& Body)
{
	using namespace WorldBuilderObjectsPrivate;
	constexpr float TurnStep = 45.f;
	constexpr float ScaleStep = 1.25f;
	constexpr float LiftStepCm = 25.f;
	Parts().AddHeading(Body, FText::Format(LOCTEXT("Selected", "{0} {0}|plural(one=object,other=objects) selected"),
	                                       M_Editor->GetSelection().Num()));
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	const auto Add = [this, Row](const TCHAR* Icon, const FText& Tooltip, TFunction<void()> Action)
	{
		constexpr bool bHasFrame = true;
		Row->AddChildToHorizontalBox(Parts().MakePictureButton(Tooltip, LoadIcon(Icon), bHasFrame, MoveTemp(Action)))
		   ->SetPadding(FMargin(0.f, 0.f, IconRowGap, 0.f));
	};
	Add(TEXT("TurnLeft"), LOCTEXT("TurnLeft", "Turn left (<)"), [this] { M_Editor->RotateSelection(-TurnStep); });
	Add(TEXT("TurnRight"), LOCTEXT("TurnRight", "Turn right (>)"), [this] { M_Editor->RotateSelection(TurnStep); });
	Add(TEXT("Bigger"), LOCTEXT("Bigger", "Bigger (])"), [this] { M_Editor->ScaleSelection(ScaleStep); });
	Add(TEXT("Smaller"), LOCTEXT("Smaller", "Smaller ([)"), [this] { M_Editor->ScaleSelection(1.f / ScaleStep); });
	Add(TEXT("Lift"), LOCTEXT("Lift", "Lift (Page up)"), [this] { M_Editor->LiftSelection(LiftStepCm); });
	Add(TEXT("Sink"), LOCTEXT("Sink", "Sink (Page down)"), [this] { M_Editor->LiftSelection(-LiftStepCm); });
	Add(TEXT("Deselect"), LOCTEXT("Deselect", "Deselect (Esc)"), [this] { M_Editor->Cancel(); });
	Parts().AddSpaced(Body, *Row, RTSSteel::SectionGap);
	AddClipboardButtons(Body);
	AddAlikeButtons(Body);
}

void UW_WorldBuilder::AddClipboardButtons(UPanelWidget& Body)
{
	const auto Make = [this](const FText& Label, const FText& Tooltip, TFunction<void()> Action)
	{
		UWorldBuilderButton* const Button = Parts().MakeButton(Label, false, MoveTemp(Action));
		Parts().AddTip(*Button, Tooltip);
		return Button;
	};
	Parts().AddButtonRow(Body, {
		Make(LOCTEXT("Cut", "Cut"), LOCTEXT("CutTip", "Cut the selection (Ctrl + X)"), [this] { M_Editor->CutSelection(); }),
		Make(LOCTEXT("Copy", "Copy"), LOCTEXT("CopyTip", "Copy the selection (Ctrl + C)"), [this]
		{
			M_Editor->CopySelection();
			bM_NeedsRefresh = true;
		}),
		MakePasteButton()
	});
	Parts().AddButtonRow(Body, {
		Make(LOCTEXT("Duplicate", "Duplicate"), LOCTEXT("DuplicateTip", "Place a second one beside it (Ctrl + D)"),
		     [this] { M_Editor->DuplicateSelection(); }),
		Make(LOCTEXT("Delete", "Delete"), LOCTEXT("DeleteTip", "Delete the selection (Del)"),
		     [this] { M_Editor->DeleteSelection(); })
	});
	if (M_Editor->GetHasSelectionShape())
	{
		Parts().AddButtonRow(Body, {
			Make(LOCTEXT("ResetShape", "Reset shape"), LOCTEXT("ResetShapeTip", "Take away the tilt, the stretch and the lift"),
			     [this] { M_Editor->ResetSelectionShape(); })
		});
	}
}

UWorldBuilderButton* UW_WorldBuilder::MakePasteButton()
{
	UWorldBuilderButton* const Button = Parts().MakeButton(LOCTEXT("Paste", "Paste"), false, [this]
	{
		const AWorldBuilderCameraPawn* const Camera =
			M_Controller.IsValid() ? Cast<AWorldBuilderCameraPawn>(M_Controller->GetPawn()) : nullptr;
		if (IsValid(Camera))
		{
			M_Editor->Paste(Camera->GetFocus());
		}
	}, M_Editor->GetHasCopied());
	Parts().AddTip(*Button, LOCTEXT("PasteTip", "Paste in the middle of the view. Ctrl + V pastes at the mouse"));
	return Button;
}

#undef LOCTEXT_NAMESPACE
