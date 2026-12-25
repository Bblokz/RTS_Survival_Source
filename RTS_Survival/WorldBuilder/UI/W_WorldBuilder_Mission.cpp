// Copyright (C) Bas Blokzijl - All rights reserved.

// The enemy panels of UW_WorldBuilder; the objectives are in W_WorldBuilder_Objectives.cpp.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderGroupTexts.h"
#include "WorldBuilderNumberRow.h"
#include "WorldBuilderPanelParts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMissionPanels"

namespace WorldBuilderMissionPanelsPrivate
{
	constexpr float UnitTileSize = 84.f;
	constexpr float UnitTileGap = 6.f;

	/** Choices of the lowest difficulty at which a force comes. */
	FText GetDifficultyText(const ERTSGameDifficulty Lowest)
	{
		switch (Lowest)
		{
		case ERTSGameDifficulty::Normal: return LOCTEXT("FromNormal", "Normal and up");
		case ERTSGameDifficulty::Hard: return LOCTEXT("FromHard", "Hard and up");
		case ERTSGameDifficulty::Brutal: return LOCTEXT("FromBrutal", "Brutal and up");
		default: return LOCTEXT("Always", "Always");
		}
	}

	constexpr float MinutesStep = 0.5f;

	/** @return A row for a time that is kept in minutes, for the caller to complete. */
	FWorldBuilderNumberSetup MakeMinutes(const FText& Label, const float Min, const float Max, const float Value)
	{
		FWorldBuilderNumberSetup Setup;
		Setup.Label = Label;
		Setup.Min = Min;
		Setup.Max = Max;
		Setup.Step = MinutesStep;
		Setup.Value = Value;
		Setup.bIsTime = true;
		Setup.BoxScale = WorldBuilderNumberRow::MinutesScale;
		return Setup;
	}

	/** @return For a number whose zero has a meaning of its own. */
	TFunction<FText(float)> MakeZeroWord(const FText& Word)
	{
		return [Word](const float Value) { return FMath::RoundToInt32(Value) == 0 ? Word : FText(); };
	}
}

FText UW_WorldBuilder::GetGroupName(const int32 Key) const
{
	const TArray<FWorldBuilderGroup>& Groups = M_Editor->GetDocument()->Mission.Groups;
	const FWorldBuilderGroup* const Wanted = M_Editor->GetDocument()->Mission.FindGroup(Key);
	int32 Number = 0;
	for (const FWorldBuilderGroup& Group : Groups)
	{
		Number += Wanted && Group.Type == Wanted->Type ? 1 : 0;
		if (Group.Key == Key)
		{
			break;
		}
	}
	return Wanted ? FText::Format(LOCTEXT("GroupName", "{0} {1}"),
	                              WorldBuilderGroupTexts::GetTypeName(Wanted->Type), Number)
	              : FText();
}

FText UW_WorldBuilder::GetPlacingText() const
{
	const FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	const FWorldBuilderCatalogEntry* const Entry = M_Editor->GetCatalog()->FindEntry(Settings.PlaceId);
	if (M_Editor->GetIsPlacing() && Entry)
	{
		const int32 Others = M_Editor->GetBrushMembers().Num() - 1;
		return Others > 0 ? FText::Format(LOCTEXT("PlacingSet", "{0} and {1} more"), Entry->DisplayName, Others) : Entry->DisplayName;
	}
	const FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const bool bIsPlacing = Mission.GetClick() == EWorldBuilderEnemyClick::PlaceGroup;
	return Settings.Tool == EWorldBuilderTool::Enemy && bIsPlacing
		       ? WorldBuilderGroupTexts::GetTypeName(Mission.GetPlacedType())
		       : LOCTEXT("PlacingNothing", "nothing");
}

int32 UW_WorldBuilder::CountEnemyBuildings() const
{
	int32 Count = 0;
	for (const FWorldBuilderObject& Object : M_Editor->GetDocument()->Objects)
	{
		const FWorldBuilderCatalogEntry* const Entry = M_Editor->GetCatalog()->FindEntry(Object.CatalogId);
		const bool bIsOfEnemy = Entry && Entry->GetPalette() == EWorldBuilderPalette::Units
			&& Object.Owner == EWorldBuilderOwner::Enemy;
		Count += bIsOfEnemy ? 1 : 0;
	}
	return Count;
}

void UW_WorldBuilder::ChooseMapType(const EWorldBuilderMapType Type)
{
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	if (Document.Header.Type == Type)
	{
		return;
	}
	const bool bHasEnemy = Document.Mission.Groups.Num() > 0 || Document.Mission.Objectives.Num() > 0
		|| Document.Mission.Triggers.Num() > 0 || Document.Mission.Shots.Num() > 0 || CountEnemyBuildings() > 0;
	if (Type == EWorldBuilderMapType::Skirmish && bHasEnemy)
	{
		AskChangeToSkirmish();
		return;
	}
	if (Type == EWorldBuilderMapType::Coop)
	{
		AskCoopFaction();
		return;
	}
	ApplyMapType(Type);
}

void UW_WorldBuilder::ApplyMapType(const EWorldBuilderMapType Type)
{
	M_Editor->SetMapType(Type);
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	const int32 Needed = Document.GetNeededStarts();
	if (Document.Header.Starts.Num() < Needed)
	{
		ShowMessage(FText::Format(LOCTEXT("KindNeedsStarts", "This kind of map needs {0} starts. Place them with Starts."), Needed));
	}
}

void UW_WorldBuilder::AddMapTypeButtons(UPanelWidget& Body)
{
	const EWorldBuilderMapType Current = M_Editor->GetDocument()->Header.Type;
	const EWorldBuilderMapType Types[] = {EWorldBuilderMapType::Skirmish, EWorldBuilderMapType::Coop, EWorldBuilderMapType::Mission};
	TArray<UWorldBuilderButton*> Tiles;
	for (const EWorldBuilderMapType Type : Types)
	{
		Tiles.Add(Parts().MakeToolTile(GetKindName(Type), LoadKindIcon(Type), Current == Type, [this, Type]
		{
			RunNextTick([this, Type] { ChooseMapType(Type); });
		}));
	}
	Parts().AddHeading(Body, LOCTEXT("MapType", "Kind of map"));
	Parts().AddButtonRow(Body, Tiles);
}

// ---------------------------------------------------------------------------------------------------------- Enemy

void UW_WorldBuilder::AddForceTiles(UPanelWidget& Body, const EWorldBuilderGroupType Active,
                                    TFunction<void(EWorldBuilderGroupType)> Action)
{
	TArray<UWorldBuilderButton*> Tiles;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderGroupType::Own); ++Index)
	{
		const EWorldBuilderGroupType Type = static_cast<EWorldBuilderGroupType>(Index);
		Tiles.Add(Parts().MakeToolTile(WorldBuilderGroupTexts::GetTypeName(Type), LoadIcon(WorldBuilderGroupTexts::GetIcon(Type)),
		                               Active == Type, [Action, Type] { Action(Type); }));
		Parts().AddTip(*Tiles.Last(), WorldBuilderGroupTexts::GetTypeNote(Type));
	}
	Parts().AddButtonRow(Body, Tiles);
	constexpr EWorldBuilderGroupType Own = EWorldBuilderGroupType::Own;
	UWorldBuilderButton* const OwnTile = Parts().MakePictureTextButton(
		WorldBuilderGroupTexts::GetTypeName(Own), LoadIcon(WorldBuilderGroupTexts::GetIcon(Own)), Active == Own,
		[Action] { Action(Own); });
	Parts().AddTip(*OwnTile, WorldBuilderGroupTexts::GetTypeNote(Own));
	Parts().AddButtonRow(Body, {OwnTile});
}

void UW_WorldBuilder::BuildEnemyPanel(UPanelWidget& Body)
{
	const FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const int32 GroupCount = M_Editor->GetDocument()->Mission.Groups.Num();
	M_PanelNote->SetText(FText::Format(LOCTEXT("GroupCount", "{0} / {1}"), GroupCount, WorldBuilderMissionLimits::MaxGroups));
	const bool bIsPlacing = Mission.GetClick() == EWorldBuilderEnemyClick::PlaceGroup;
	AddForceTiles(Body, bIsPlacing ? Mission.GetPlacedType() : EWorldBuilderGroupType::Count, [this](const EWorldBuilderGroupType Type)
	{
		M_Editor->GetMission().StartPlacing(Type);
		bM_NeedsRefresh = true;
	});
	if (M_PlaceList.GroupKey != Mission.GetSelectedKey())
	{
		M_PlaceList = {Mission.GetSelectedKey(), FWorldBuilderPlaceList::Closed};
	}
	if (const FWorldBuilderGroup* const Selected = Mission.GetSelectedGroup())
	{
		AddGroupSettings(Body, *Selected);
	}
	AddGroupList(Body);
}

void UW_WorldBuilder::AddGroupList(UPanelWidget& Body)
{
	const TArray<FWorldBuilderGroup>& Groups = M_Editor->GetDocument()->Mission.Groups;
	if (Groups.IsEmpty())
	{
		return;
	}
	Parts().AddHeading(Body, LOCTEXT("AllGroups", "On this map"));
	for (const FWorldBuilderGroup& Group : Groups)
	{
		const int32 Key = Group.Key;
		const FText Label = FText::Format(LOCTEXT("GroupLine", "{0}: {1} {1}|plural(one=unit,other=units)"), GetGroupName(Key),
		                                  Group.GetUnitCount());
		const bool bIsSelected = Key == M_Editor->GetMission().GetSelectedKey();
		UTexture2D* const Picture = LoadIcon(WorldBuilderGroupTexts::GetIcon(Group.Type));
		Parts().AddButtonRow(Body, {Parts().MakePictureTextButton(Label, Picture, bIsSelected, [this, Key]
		{
			M_Editor->ShowLayersFor(EWorldBuilderTool::Enemy);
			M_Editor->GetMission().SelectGroup(Key);
			bM_NeedsRefresh = true;
		})});
	}
}

void UW_WorldBuilder::AddGroupSettings(UPanelWidget& Body, const FWorldBuilderGroup& Group)
{
	using namespace WorldBuilderMissionPanelsPrivate;
	Parts().AddHeading(Body, GetGroupName(Group.Key));
	AddGroupPlaces(Body, Group);
	if (Group.GetHasTiming())
	{
		AddGroupTiming(Body, Group);
	}
	if (Group.GetIsOwn())
	{
		AddGroupOwner(Body, Group);
	}
	else
	{
		AddGroupDifficulty(Body, Group);
	}
	AddGroupUnits(Body, Group);
	AddTriggerUsers(Body, EWorldBuilderField::Target, Group.Key);
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("DeleteGroup", "Delete this force"), false, [this]
	{
		M_Editor->GetMission().DeleteSelectedGroup();
		bM_NeedsRefresh = true;
	})});
}

void UW_WorldBuilder::AddGroupTiming(UPanelWidget& Body, const FWorldBuilderGroup& Group)
{
	using namespace WorldBuilderMissionPanelsPrivate;
	const FText Label = LOCTEXT("Timing", "Timing");
	const auto Toggle = [this, Label](bool FWorldBuilderGroup::* Flag)
	{
		return [this, Label, Flag]
		{
			M_Editor->GetMission().EditSelectedGroup(Label, [Flag](FWorldBuilderGroup& Changed)
			{
				Changed.*Flag = not (Changed.*Flag);
			});
		};
	};
	const auto SetMinutes = [this, Label](float FWorldBuilderGroup::* Field)
	{
		return [this, Label, Field](const float Value, const bool bIsFinal)
		{
			M_Editor->GetMission().EditSelectedGroup(Label, [Field, Value](FWorldBuilderGroup& Changed)
			{
				Changed.*Field = Value;
			}, bIsFinal);
		};
	};
	constexpr float LongestWait = 30.f;
	constexpr float LongestInterval = 15.f;
	const bool bIsHeld = WorldBuilderTriggers::GetIsForceHeld(M_Editor->GetDocument()->Mission, Group.Key);
	const bool bCanStandThere = Group.GetIsOwn() && not bIsHeld;
	FWorldBuilderNumberSetup First = MakeMinutes(
		bIsHeld ? LOCTEXT("FirstHeld", "First one after the trigger") : LOCTEXT("First", "First one after"), 0.f,
		WorldBuilderMissionLimits::MaxMinutes, Group.FirstMinutes);
	First.SliderMax = LongestWait;
	First.Word = [bCanStandThere](const float Value)
	{
		return bCanStandThere && Value <= 0.f ? LOCTEXT("FromTheStart", "at the start") : FText();
	};
	First.Action = SetMinutes(&FWorldBuilderGroup::FirstMinutes);
	WorldBuilderNumberRow::Add(Parts(), Body, First);

	AddGroupRepeats(Body, Group);
	FWorldBuilderNumberSetup Interval = MakeMinutes(LOCTEXT("Interval", "Time between"), WorldBuilderMissionLimits::MinIntervalMinutes,
	                                                WorldBuilderMissionLimits::MaxMinutes, Group.IntervalMinutes);
	Interval.SliderMax = LongestInterval;
	Interval.Action = SetMinutes(&FWorldBuilderGroup::IntervalMinutes);
	WorldBuilderNumberRow::Add(Parts(), Body, Interval);
	if (Group.Type == EWorldBuilderGroupType::AttackWave)
	{
		Parts().AddCheck(Body, LOCTEXT("ToBase", "Go on to the player's base"), Group.bGoToPlayerBase,
		                 Toggle(&FWorldBuilderGroup::bGoToPlayerBase));
	}
	if (Group.Type == EWorldBuilderGroupType::AirDrop)
	{
		Parts().AddCheck(Body, LOCTEXT("Parachute", "Squads jump with parachutes"), Group.bParachute,
		                 Toggle(&FWorldBuilderGroup::bParachute));
	}
}

void UW_WorldBuilder::AddGroupRepeats(UPanelWidget& Body, const FWorldBuilderGroup& Group)
{
	using namespace WorldBuilderMissionPanelsPrivate;
	FWorldBuilderNumberSetup Repeats;
	Repeats.Label = LOCTEXT("Repeats", "How often");
	Repeats.Max = static_cast<float>(WorldBuilderMissionLimits::MaxRepeats);
	Repeats.Value = static_cast<float>(Group.Repeats);
	Repeats.Word = MakeZeroWord(LOCTEXT("Endless", "endless"));
	Repeats.Action = [this](const float Value, const bool bIsFinal)
	{
		M_Editor->GetMission().EditSelectedGroup(LOCTEXT("Timing", "Timing"), [Value](FWorldBuilderGroup& Changed)
		{
			Changed.Repeats = FMath::RoundToInt32(Value);
		}, bIsFinal);
	};
	WorldBuilderNumberRow::Add(Parts(), Body, Repeats);
}

void UW_WorldBuilder::AddGroupOwner(UPanelWidget& Body, const FWorldBuilderGroup& Group)
{
	if (M_Editor->GetDocument()->Header.Type != EWorldBuilderMapType::Coop)
	{
		return;
	}
	const auto MakeChoice = [this, &Group](const FText& Label, const bool bForSecondPlayer)
	{
		return Parts().MakeButton(Label, Group.bForSecondPlayer == bForSecondPlayer, [this, bForSecondPlayer]
		{
			M_Editor->GetMission().EditSelectedGroup(LOCTEXT("Owner", "Player of the units"), [bForSecondPlayer](FWorldBuilderGroup& Changed)
			{
				Changed.bForSecondPlayer = bForSecondPlayer;
			});
		});
	};
	Parts().AddHeading(Body, LOCTEXT("BelongsTo", "Belongs to"));
	Parts().AddButtonRow(Body, {MakeChoice(LOCTEXT("FirstPlayer", "Player 1"), false), MakeChoice(LOCTEXT("SecondPlayer", "Player 2"), true)});
}

void UW_WorldBuilder::AddGroupDifficulty(UPanelWidget& Body, const FWorldBuilderGroup& Group)
{
	using namespace WorldBuilderMissionPanelsPrivate;
	const auto MakeChoice = [this, &Group](const ERTSGameDifficulty Lowest)
	{
		return Parts().MakeButton(GetDifficultyText(Lowest), Group.MinDifficulty == Lowest, [this, Lowest]
		{
			M_Editor->GetMission().EditSelectedGroup(LOCTEXT("Difficulty", "Difficulty"), [Lowest](FWorldBuilderGroup& Changed)
			{
				Changed.MinDifficulty = Lowest;
			});
		});
	};
	Parts().AddHeading(Body, LOCTEXT("ComesAt", "Comes at difficulty"));
	Parts().AddButtonRow(Body, {MakeChoice(ERTSGameDifficulty::NewToRTS), MakeChoice(ERTSGameDifficulty::Normal)});
	Parts().AddButtonRow(Body, {MakeChoice(ERTSGameDifficulty::Hard), MakeChoice(ERTSGameDifficulty::Brutal)});
}

void UW_WorldBuilder::AddGroupUnits(UPanelWidget& Body, const FWorldBuilderGroup& Group)
{
	using namespace WorldBuilderMissionPanelsPrivate;
	const UWorldBuilderCatalog& Catalog = *M_Editor->GetCatalog();
	Parts().AddHeading(Body, FText::Format(LOCTEXT("Units", "Units: {0} of {1}"), Group.GetUnitCount(),
	                                       WorldBuilderMissionLimits::MaxUnitsPerGroup));
	for (const FWorldBuilderUnits& Kind : Group.Units)
	{
		const FWorldBuilderUnitEntry* const Unit = Catalog.FindUnit(Kind.UnitId);
		const FName Id = Kind.UnitId;
		UHorizontalBox* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
		UTextBlock* const Name = Parts().Steel().MakeText(
			FText::Format(LOCTEXT("UnitLine", "{0} x {1}"), Kind.Count, Unit ? Unit->DisplayName : FText::FromName(Id)),
			RTSSteel::SmallSize, M_Skin.Bright());
		Name->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Name->SetClipping(EWidgetClipping::ClipToBounds);
		UHorizontalBoxSlot* const NameSlot = Line->AddChildToHorizontalBox(Name);
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NameSlot->SetVerticalAlignment(VAlign_Center);
		Line->AddChildToHorizontalBox(Parts().MakeSignButton(LOCTEXT("Minus", "-"), LOCTEXT("OneLess", "One less"),
		                                                     [this, Id] { ChangeUnitCount(Id, -1); }));
		Line->AddChildToHorizontalBox(Parts().MakeSignButton(LOCTEXT("Plus", "+"), LOCTEXT("OneMore", "One more"),
		                                                     [this, Id] { ChangeUnitCount(Id, 1); }))
		    ->SetPadding(FMargin(UnitTileGap, 0.f, 0.f, 0.f));
		Parts().AddSpaced(Body, *Line, UnitTileGap);
	}
	const EWorldBuilderUnitFilter Filter = AddUnitFilters(Body, not Group.GetIsOwn());
	UWrapBox* const Tiles = WidgetTree->ConstructWidget<UWrapBox>();
	Tiles->SetInnerSlotPadding(FVector2D(UnitTileGap));
	Parts().AddSpaced(Body, *Tiles, UnitTileGap);
	const EWorldBuilderEnemyFaction Faction = M_Editor->GetDocument()->Mission.EnemyAI.Faction;
	for (const FWorldBuilderUnitEntry& Unit : Catalog.Units)
	{
		const bool bIsShown = WorldBuilderUnitFilters::GetShows(Filter, WorldBuilderUnitFilters::GetOf(Unit));
		if (not bIsShown || not WorldBuilderRosters::GetFits(Unit, not Group.GetIsOwn(), Faction))
		{
			continue;
		}
		const FName Id = Unit.Id;
		const bool bIsUsed = Group.Units.ContainsByPredicate([Id](const FWorldBuilderUnits& Kind) { return Kind.UnitId == Id; });
		Tiles->AddChildToWrapBox(Parts().MakeTile(Unit.DisplayName, LoadPicture(Unit.Icon), UnitTileSize, bIsUsed,
		                                          [this, Id] { ChangeUnitCount(Id, 1); }));
	}
}

EWorldBuilderUnitFilter UW_WorldBuilder::AddUnitFilters(UPanelWidget& Body, const bool bIsEnemy)
{
	const EWorldBuilderEnemyFaction Faction = M_Editor->GetDocument()->Mission.EnemyAI.Faction;
	TArray<EWorldBuilderUnitFilter> OfUnits;
	for (const FWorldBuilderUnitEntry& Unit : M_Editor->GetCatalog()->Units)
	{
		if (WorldBuilderRosters::GetFits(Unit, bIsEnemy, Faction))
		{
			OfUnits.Add(WorldBuilderUnitFilters::GetOf(Unit));
		}
	}
	const TArray<EWorldBuilderUnitFilter> Useful = WorldBuilderUnitFilters::ListUseful(OfUnits);
	// The other side may have nothing of the kind that was chosen last.
	const EWorldBuilderUnitFilter Present = Useful.Contains(M_UnitFilter) ? M_UnitFilter : EWorldBuilderUnitFilter::All;
	UWrapBox* const Buttons = WorldBuilderPanelParts::AddTileBox(Parts(), Body, WorldBuilderPanelParts::SmallTileGap);
	for (const EWorldBuilderUnitFilter Filter : Useful)
	{
		Buttons->AddChildToWrapBox(Parts().MakeButton(WorldBuilderUnitFilters::GetName(Filter), Filter == Present, [this, Filter]
		{
			M_UnitFilter = Filter;
			bM_NeedsRefresh = true;
		}));
	}
	return Present;
}

void UW_WorldBuilder::ChangeUnitCount(const FName UnitId, const int32 Delta)
{
	M_Editor->GetMission().EditSelectedGroup(LOCTEXT("ChangeUnits", "Units"), [UnitId, Delta](FWorldBuilderGroup& Group)
	{
		using namespace WorldBuilderMissionLimits;
		if (Delta > 0 && Group.GetUnitCount() >= MaxUnitsPerGroup)
		{
			return;
		}
		const int32 Index = Group.Units.IndexOfByPredicate([UnitId](const FWorldBuilderUnits& Kind) { return Kind.UnitId == UnitId; });
		if (Index != INDEX_NONE)
		{
			Group.Units[Index].Count += Delta;
			Group.Units.RemoveAll([](const FWorldBuilderUnits& Kind) { return Kind.Count <= 0; });
		}
		else if (Delta > 0 && Group.Units.Num() < MaxUnitKinds)
		{
			Group.Units.Add({UnitId, Delta});
		}
	});
}

// ------------------------------------------------------------------------------------------------------- Enemy AI

void UW_WorldBuilder::EditEnemyAI(const TFunctionRef<void(FWorldBuilderEnemyAI&)> Change, const bool bIsFinal)
{
	M_Editor->GetMission().Edit(LOCTEXT("EnemyAIEdit", "Enemy AI"), [&Change](FWorldBuilderMission& Mission)
	{
		Change(Mission.EnemyAI);
	}, bIsFinal);
}

void UW_WorldBuilder::BuildEnemyAIPanel(UPanelWidget& Body)
{
	const FWorldBuilderEnemyAI& Enemy = M_Editor->GetDocument()->Mission.EnemyAI;
	const bool bIsCoop = M_Editor->GetDocument()->Header.Type == EWorldBuilderMapType::Coop;
	AddFactionTiles(Body);
	if (not bIsCoop)
	{
		Parts().AddCheck(Body, LOCTEXT("HasBase", "The enemy builds a base"), Enemy.bHasBase, [this]
		{
			EditEnemyAI([](FWorldBuilderEnemyAI& Changed) { Changed.bHasBase = not Changed.bHasBase; });
		});
	}
	if (M_Editor->GetDocument()->GetHasEnemyBase())
	{
		AddEnemyAIStyle(Body, Enemy);
		AddEnemyAINumbers(Body, Enemy);
	}
}

void UW_WorldBuilder::AddEnemyAIStyle(UPanelWidget& Body, const FWorldBuilderEnemyAI& Enemy)
{
	const auto MakePersonality = [this, &Enemy](const ESkirmishPersonality Personality)
	{
		return Parts().MakeButton(SkirmishSetup::GetPersonalityName(Personality), Enemy.Personality == Personality, [this, Personality]
		{
			EditEnemyAI([Personality](FWorldBuilderEnemyAI& Changed) { Changed.Personality = Personality; });
		});
	};
	const auto MakeFocus = [this, &Enemy](const ESkirmishBuildFocus Focus)
	{
		return Parts().MakeButton(SkirmishSetup::GetBuildFocusName(Focus), Enemy.BuildFocus == Focus, [this, Focus]
		{
			EditEnemyAI([Focus](FWorldBuilderEnemyAI& Changed) { Changed.BuildFocus = Focus; });
		});
	};
	const auto MakeDirector = [this, &Enemy](const FText& Label, const bool bIsForge)
	{
		return Parts().MakeButton(Label, Enemy.bIsForge == bIsForge, [this, bIsForge]
		{
			EditEnemyAI([bIsForge](FWorldBuilderEnemyAI& Changed) { Changed.bIsForge = bIsForge; });
		});
	};
	Parts().AddHeading(Body, LOCTEXT("Behaviour", "Behaviour"));
	Parts().AddButtonRow(Body, {MakePersonality(ESkirmishPersonality::Balanced), MakePersonality(ESkirmishPersonality::Aggressive)});
	Parts().AddButtonRow(Body, {MakePersonality(ESkirmishPersonality::Defensive), MakePersonality(ESkirmishPersonality::Steamroller)});
	Parts().AddHeading(Body, LOCTEXT("Army", "Army"));
	Parts().AddButtonRow(Body, {MakeFocus(ESkirmishBuildFocus::Normal), MakeFocus(ESkirmishBuildFocus::InfantryAndArmoredCars)});
	Parts().AddButtonRow(Body, {MakeFocus(ESkirmishBuildFocus::TankLover), MakeFocus(ESkirmishBuildFocus::HeavyTankRoller)});
	Parts().AddButtonRow(Body, {MakeFocus(ESkirmishBuildFocus::Turtle)});
	if (WorldBuilderEnemyFactions::GetIsGerman(Enemy.Faction))
	{
		return;
	}
	Parts().AddHeading(Body, LOCTEXT("Director", "Director"));
	Parts().AddButtonRow(Body, {MakeDirector(LOCTEXT("Shield", "Shield"), false), MakeDirector(LOCTEXT("Forge", "Forge"), true)});
}

void UW_WorldBuilder::AddEnemyAINumbers(UPanelWidget& Body, const FWorldBuilderEnemyAI& Enemy)
{
	using namespace WorldBuilderMissionPanelsPrivate;
	using namespace WorldBuilderMissionLimits;
	constexpr float ArmyStep = 5.f;
	constexpr float EconomyStep = 0.05f;
	Parts().AddHeading(Body, LOCTEXT("Strength", "Strength"));
	FWorldBuilderNumberSetup Quiet = MakeMinutes(LOCTEXT("Quiet", "Quiet at the start"), 0.f, MaxQuietMinutes, Enemy.QuietMinutes);
	Quiet.Action = [this](const float Value, const bool bIsFinal)
	{
		EditEnemyAI([Value](FWorldBuilderEnemyAI& Changed) { Changed.QuietMinutes = Value; }, bIsFinal);
	};
	WorldBuilderNumberRow::Add(Parts(), Body, Quiet);

	FWorldBuilderNumberSetup Economy;
	Economy.Label = LOCTEXT("Economy", "Economy");
	Economy.Min = MinEconomySpeed;
	Economy.Max = MaxEconomySpeed;
	Economy.Step = EconomyStep;
	Economy.Value = Enemy.EconomySpeed;
	Economy.BoxScale = WorldBuilderNumberRow::PercentScale;
	Economy.Unit = LOCTEXT("PercentSign", "%");
	Economy.Action = [this](const float Value, const bool bIsFinal)
	{
		EditEnemyAI([Value](FWorldBuilderEnemyAI& Changed) { Changed.EconomySpeed = Value; }, bIsFinal);
	};
	WorldBuilderNumberRow::Add(Parts(), Body, Economy);

	FWorldBuilderNumberSetup Army;
	Army.Label = LOCTEXT("ArmyLimit", "Most units at once");
	Army.Max = static_cast<float>(MaxArmyLimit);
	Army.Step = ArmyStep;
	Army.Value = static_cast<float>(Enemy.ArmyLimit);
	Army.Word = MakeZeroWord(LOCTEXT("NoLimit", "no limit"));
	Army.Action = [this](const float Value, const bool bIsFinal)
	{
		EditEnemyAI([Value](FWorldBuilderEnemyAI& Changed) { Changed.ArmyLimit = FMath::RoundToInt32(Value); }, bIsFinal);
	};
	WorldBuilderNumberRow::Add(Parts(), Body, Army);
}

#undef LOCTEXT_NAMESPACE
