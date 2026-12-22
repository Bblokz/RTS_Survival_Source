// Copyright (C) Bas Blokzijl - All rights reserved.

// The enemy and objective panels of UW_WorldBuilder.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderGroupTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMissionPanels"

namespace WorldBuilderMissionPanelsPrivate
{
	constexpr float UnitTileSize = 84.f;
	constexpr float UnitTileGap = 6.f;

	FText FormatMinutes(const float Value)
	{
		FNumberFormattingOptions Options;
		Options.SetMaximumFractionalDigits(1);
		return FText::Format(LOCTEXT("Minutes", "{0} min"), FText::AsNumber(Value, &Options));
	}

	/** Half minutes are fine enough, and they read well. */
	float RoundMinutes(const float Value)
	{
		constexpr float Step = 0.5f;
		return FMath::RoundToFloat(Value / Step) * Step;
	}

	FText FormatRepeats(const float Value)
	{
		const int32 Repeats = FMath::RoundToInt32(Value);
		return Repeats == 0 ? LOCTEXT("Endless", "endless") : FText::AsNumber(Repeats);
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
	if (Settings.Tool == EWorldBuilderTool::Objects && Entry)
	{
		return Entry->DisplayName;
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
		Count += Entry && Entry->Category == EWorldBuilderCategory::EnemyBuildings ? 1 : 0;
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
	const bool bHasEnemy = Document.Mission.Groups.Num() > 0 || Document.Mission.Objectives.Num() > 0 || CountEnemyBuildings() > 0;
	if (Type == EWorldBuilderMapType::Skirmish && bHasEnemy)
	{
		AskChangeToSkirmish();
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
	if (Current == EWorldBuilderMapType::Mission)
	{
		Parts().AddNote(Body, LOCTEXT("MissionNote",
			"One player against the enemy forces that you place. Use Enemy and Objectives in the bar above."));
	}
	if (Current == EWorldBuilderMapType::Coop)
	{
		Parts().AddNote(Body, LOCTEXT("CoopNote",
			"Two players together against the enemy. Starts 1 and 2 are the players, start 3 is the enemy base."));
	}
}

// ---------------------------------------------------------------------------------------------------------- Enemy

void UW_WorldBuilder::BuildEnemyPanel(UPanelWidget& Body)
{
	using namespace WorldBuilderMissionPanelsPrivate;
	const FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const int32 GroupCount = M_Editor->GetDocument()->Mission.Groups.Num();
	M_PanelNote->SetText(FText::Format(LOCTEXT("GroupCount", "{0} / {1}"), GroupCount, WorldBuilderMissionLimits::MaxGroups));
	TArray<UWorldBuilderButton*> Buttons;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderGroupType::Count); ++Index)
	{
		const EWorldBuilderGroupType Type = static_cast<EWorldBuilderGroupType>(Index);
		const bool bIsPlacing = Mission.GetClick() == EWorldBuilderEnemyClick::PlaceGroup && Mission.GetPlacedType() == Type;
		Buttons.Add(Parts().MakeToolTile(WorldBuilderGroupTexts::GetTypeName(Type), LoadIcon(WorldBuilderGroupTexts::GetIcon(Type)), bIsPlacing, [this, Type]
		{
			M_Editor->GetMission().StartPlacing(Type);
			bM_NeedsRefresh = true;
		}));
	}
	Parts().AddButtonRow(Body, Buttons);
	if (Mission.GetClick() == EWorldBuilderEnemyClick::PlaceGroup)
	{
		Parts().AddNote(Body, WorldBuilderGroupTexts::GetTypeNote(Mission.GetPlacedType()));
		Parts().AddNote(Body, LOCTEXT("ClickGround", "Click the ground where it should stand."));
	}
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
		Parts().AddNote(Body, LOCTEXT("NoGroups",
			"No enemy forces yet. Enemy buildings are in Objects, under Enemy."));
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
			M_Editor->GetMission().SelectGroup(Key);
			bM_NeedsRefresh = true;
		})});
	}
}

void UW_WorldBuilder::AddGroupSettings(UPanelWidget& Body, const FWorldBuilderGroup& Group)
{
	using namespace WorldBuilderMissionPanelsPrivate;
	Parts().AddHeading(Body, GetGroupName(Group.Key));
	Parts().AddNote(Body, WorldBuilderGroupTexts::GetTypeNote(Group.Type));
	AddGroupPlaces(Body, Group);
	if (Group.GetHasTiming())
	{
		AddGroupTiming(Body, Group);
	}
	AddGroupUnits(Body, Group);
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
				Changed.*Field = RoundMinutes(Value);
			}, bIsFinal);
		};
	};
	const auto FormatRounded = [](const float Value) { return FormatMinutes(RoundMinutes(Value)); };
	constexpr float LongestWait = 30.f;
	constexpr float LongestInterval = 15.f;
	Parts().AddSlider(Body, {LOCTEXT("First", "First one after"), 0.f, LongestWait, Group.FirstMinutes, FormatRounded,
		SetMinutes(&FWorldBuilderGroup::FirstMinutes)});
	Parts().AddSlider(Body, {LOCTEXT("Repeats", "How often"), 0.f, static_cast<float>(WorldBuilderMissionLimits::MaxRepeats),
		static_cast<float>(Group.Repeats), &FormatRepeats, [this, Label](const float Value, const bool bIsFinal)
		{
			M_Editor->GetMission().EditSelectedGroup(Label, [Value](FWorldBuilderGroup& Changed)
			{
				Changed.Repeats = FMath::RoundToInt32(Value);
			}, bIsFinal);
		}});
	Parts().AddSlider(Body, {LOCTEXT("Interval", "Time between"), WorldBuilderMissionLimits::MinIntervalMinutes, LongestInterval,
		Group.IntervalMinutes, FormatRounded, SetMinutes(&FWorldBuilderGroup::IntervalMinutes)});
	if (Group.Type == EWorldBuilderGroupType::AttackWave)
	{
		Parts().AddCheck(Body, LOCTEXT("ToBase", "Go on to the player's base"), Group.bGoToPlayerBase,
		                 Toggle(&FWorldBuilderGroup::bGoToPlayerBase));
		return;
	}
	Parts().AddCheck(Body, LOCTEXT("Parachute", "Squads jump with parachutes"), Group.bParachute,
	                 Toggle(&FWorldBuilderGroup::bParachute));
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
	Parts().AddNote(Body, LOCTEXT("PickUnit", "Click a unit to add it."));
	UWrapBox* const Tiles = WidgetTree->ConstructWidget<UWrapBox>();
	Tiles->SetInnerSlotPadding(FVector2D(UnitTileGap));
	Parts().AddSpaced(Body, *Tiles, UnitTileGap);
	for (const FWorldBuilderUnitEntry& Unit : Catalog.Units)
	{
		const FName Id = Unit.Id;
		const bool bIsUsed = Group.Units.ContainsByPredicate([Id](const FWorldBuilderUnits& Kind) { return Kind.UnitId == Id; });
		Tiles->AddChildToWrapBox(Parts().MakeTile(Unit.DisplayName, LoadPicture(Unit.Icon), UnitTileSize, bIsUsed,
		                                          [this, Id] { ChangeUnitCount(Id, 1); }));
	}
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

// ----------------------------------------------------------------------------------------------------- Objectives

void UW_WorldBuilder::EditObjectiveTitle(const int32 Index, const FText& Text)
{
	constexpr bool bIsFinal = false;
	M_Editor->GetMission().Edit(LOCTEXT("ObjectiveTitleEdit", "Objective text"), [&](FWorldBuilderMission& Mission)
	{
		if (Mission.Objectives.IsValidIndex(Index))
		{
			Mission.Objectives[Index].Title = Text.ToString();
		}
	}, bIsFinal);
}

void UW_WorldBuilder::BuildObjectivesPanel(UPanelWidget& Body)
{
	const TArray<FWorldBuilderObjective>& Objectives = M_Editor->GetDocument()->Mission.Objectives;
	const int32 Selected = M_Editor->GetMission().GetSelectedObjective();
	M_PanelNote->SetText(FText::Format(LOCTEXT("ObjectiveCount", "{0} / {1}"), Objectives.Num(),
	                                   WorldBuilderMissionLimits::MaxObjectives));
	const bool bIsCoop = M_Editor->GetDocument()->Header.Type == EWorldBuilderMapType::Coop;
	Parts().AddNote(Body, bIsCoop
		                      ? LOCTEXT("ObjectivesCoop", "The players win when every objective is done. Without objectives they "
		                                "must destroy the enemy base. They lose when either headquarters falls.")
		                      : LOCTEXT("ObjectivesNote", "The player wins when every objective is done, and loses when the "
		                                "headquarters falls."));
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		const FText Label = FText::Format(LOCTEXT("ObjectiveLine", "{0} ({1} {1}|plural(one=target,other=targets))"),
		                                  FText::FromString(Objectives[Index].Title), Objectives[Index].Targets.Num());
		Parts().AddButtonRow(Body, {Parts().MakeButton(Label, Index == Selected, [this, Index]
		{
			M_Editor->GetMission().FinishEdit();
			M_Editor->GetMission().SelectObjective(Index);
			bM_NeedsRefresh = true;
		})});
	}
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("AddObjective", "Add an objective"), false, [this]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().AddObjective();
	})});
	if (not Objectives.IsValidIndex(Selected))
	{
		return;
	}
	Parts().AddHeading(Body, LOCTEXT("ObjectiveText", "Text the player reads"));
	UWorldBuilderField* const Title = Parts().MakeField(FText::FromString(Objectives[Selected].Title));
	Title->InitAction(WorldBuilderMissionLimits::MaxTitleLength, [this, Selected](const FText& Text)
	{
		EditObjectiveTitle(Selected, Text);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Parts().AddSpaced(Body, *Title, RTSSteel::SectionGap);
	Parts().AddNote(Body, LOCTEXT("TargetsNote",
		"Click enemy buildings, guards and patrols on the map: everything in a yellow frame must be destroyed."));
	Parts().AddButtonRow(Body, {Parts().MakeButton(LOCTEXT("RemoveObjective", "Remove this objective"), false, [this, Selected]
	{
		M_Editor->GetMission().FinishEdit();
		M_Editor->GetMission().RemoveObjective(Selected);
	})});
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
	if (bIsCoop)
	{
		Parts().AddNote(Body, LOCTEXT("CoopBase", "The enemy builds its base at start 3 and trains units there."));
	}
	else
	{
		Parts().AddCheck(Body, LOCTEXT("HasBase", "The enemy builds a base"), Enemy.bHasBase, [this]
		{
			EditEnemyAI([](FWorldBuilderEnemyAI& Changed) { Changed.bHasBase = not Changed.bHasBase; });
		});
		Parts().AddNote(Body, Enemy.bHasBase
			                      ? LOCTEXT("BaseAtStart", "It starts at start 2, with harvesters and a few units.")
			                      : LOCTEXT("NoBase", "Only the forces that you place yourself fight the player."));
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
	Parts().AddHeading(Body, LOCTEXT("Director", "Director"));
	Parts().AddButtonRow(Body, {MakeDirector(LOCTEXT("Shield", "Shield"), false), MakeDirector(LOCTEXT("Forge", "Forge"), true)});
}

void UW_WorldBuilder::AddEnemyAINumbers(UPanelWidget& Body, const FWorldBuilderEnemyAI& Enemy)
{
	using namespace WorldBuilderMissionPanelsPrivate;
	using namespace WorldBuilderMissionLimits;
	constexpr float ArmyStep = 5.f;
	const auto RoundArmy = [](const float Value) { return FMath::RoundToInt32(Value / ArmyStep) * static_cast<int32>(ArmyStep); };
	Parts().AddHeading(Body, LOCTEXT("Strength", "Strength"));
	Parts().AddSlider(Body, {LOCTEXT("Quiet", "Quiet at the start"), 0.f, MaxQuietMinutes, Enemy.QuietMinutes,
		[](const float Value) { return FormatMinutes(RoundMinutes(Value)); }, [this](const float Value, const bool bIsFinal)
		{
			EditEnemyAI([Value](FWorldBuilderEnemyAI& Changed) { Changed.QuietMinutes = RoundMinutes(Value); }, bIsFinal);
		}});
	Parts().AddSlider(Body, {LOCTEXT("Economy", "Economy"), MinEconomySpeed, MaxEconomySpeed, Enemy.EconomySpeed,
		[](const float Value) { return FText::AsPercent(Value); }, [this](const float Value, const bool bIsFinal)
		{
			EditEnemyAI([Value](FWorldBuilderEnemyAI& Changed) { Changed.EconomySpeed = Value; }, bIsFinal);
		}});
	Parts().AddSlider(Body, {LOCTEXT("ArmyLimit", "Most units at once"), 0.f, static_cast<float>(MaxArmyLimit),
		static_cast<float>(Enemy.ArmyLimit), [RoundArmy](const float Value)
		{
			return RoundArmy(Value) == 0 ? LOCTEXT("NoLimit", "no limit") : FText::AsNumber(RoundArmy(Value));
		}, [this, RoundArmy](const float Value, const bool bIsFinal)
		{
			EditEnemyAI([Value, RoundArmy](FWorldBuilderEnemyAI& Changed) { Changed.ArmyLimit = RoundArmy(Value); }, bIsFinal);
		}});
	Parts().AddNote(Body, LOCTEXT("DifficultyNote", "The difficulty that the player picks in the lobby comes on top of this."));
}

#undef LOCTEXT_NAMESPACE
