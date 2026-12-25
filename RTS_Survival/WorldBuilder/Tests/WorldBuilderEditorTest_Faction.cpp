// Copyright (C) Bas Blokzijl - All rights reserved.

// The steps of the automatic builder test for who the enemy of a co-op map is.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "WorldBuilderEditorTestButtons.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorFactionStepsPrivate
{
	using EFaction = EWorldBuilderEnemyFaction;
	using WorldBuilderEditorTestButtons::FindButtons;

	constexpr EFaction ChosenFaction = EFaction::Breakthrough;
	const TCHAR* const GermanTank = TEXT("Tiger H1");
	const TCHAR* const SovietTank = TEXT("IS-1");
	const TCHAR* const OtherGermanTank = TEXT("E 100");
	const TCHAR* const PartOfAll = TEXT("1");

	/** @return The units of the enemy forces that the faction does not have. */
	FString ListMisfits(const FWorldBuilderMission& Mission, const UWorldBuilderCatalog& Catalog, const EFaction Faction)
	{
		constexpr bool bIsEnemy = true;
		FString Misfits;
		for (const FWorldBuilderGroup& Group : Mission.Groups)
		{
			for (const FWorldBuilderUnits& Kind : Group.Units)
			{
				const FWorldBuilderUnitEntry* const Unit = Catalog.FindUnit(Kind.UnitId);
				const bool bFits = Group.GetIsOwn() || (Unit && WorldBuilderRosters::GetFits(*Unit, bIsEnemy, Faction));
				Misfits += bFits ? FString() : Kind.UnitId.ToString() + TEXT(" ");
			}
		}
		return Misfits;
	}
}

void UWorldBuilderEditorTestSubsystem::AddFactionSteps()
{
	using namespace WorldBuilderEditorFactionStepsPrivate;
	constexpr bool bPicture = true;
	M_Steps.Add({TEXT("faction_question"), [this]
	{
		M_Widget->OpenNewMapDialog();
		const TArray<UWorldBuilderButton*> Next = FindButtons(*M_Widget, TEXT("Next"));
		Check(Next.Num() == 1, TEXT("kind_dialog_has_next"));
		if (Next.Num() == 1)
		{
			Next[0]->OnClicked.Broadcast();
		}
	}, false});
	M_Steps.Add({TEXT("17b_faction"), [this] { StepFactionDialog(); }, bPicture});
	M_Steps.Add({TEXT("faction_next"), [this]
	{
		const TArray<UWorldBuilderButton*> Next = FindButtons(*M_Widget, TEXT("Next"));
		if (Next.Num() == 1)
		{
			Next[0]->OnClicked.Broadcast();
		}
	}, false});
	M_Steps.Add({TEXT("17c_faction_details"), [this]
	{
		Check(M_Widget->GetIsDialogOpen() && FindButtons(*M_Widget, TEXT("Create map")).Num() == 1, TEXT("faction_leads_to_the_details"));
	}, bPicture});
	M_Steps.Add({TEXT("17d_enemy_panel"), [this] { M_Widget->CloseDialog(); StepChooseFaction(); }, bPicture});
	M_Steps.Add({TEXT("17e_enemy_force"), [this]
	{
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
		M_Editor->ApplySettings();
		AddGermanAttacks();
	}, bPicture});
	M_Steps.Add({TEXT("17e2_enemy_force_units"), [this] { M_Widget->ScrollPanel(1.f); }, bPicture});
	M_Steps.Add({TEXT("player_palette"), [this] { ShowTanks(EWorldBuilderOwner::Player1); }, false});
	M_Steps.Add({TEXT("player_palette_check"), [this] { CheckPalette(EWorldBuilderOwner::Player1); }, false});
	M_Steps.Add({TEXT("enemy_palette"), [this] { ShowTanks(EWorldBuilderOwner::Enemy); }, false});
	M_Steps.Add({TEXT("17f_enemy_palette"), [this] { CheckPalette(EWorldBuilderOwner::Enemy); }, bPicture});
	M_Steps.Add({TEXT("save_german"), [this] { StepSaveGermanMap(); }, false});
}

void UWorldBuilderEditorTestSubsystem::StepFactionDialog()
{
	using namespace WorldBuilderEditorFactionStepsPrivate;
	const auto GetHasRow = [this](const EFaction Faction)
	{
		return FindButtons(*M_Widget, WorldBuilderEnemyFactions::GetName(Faction).ToString()).Num() > 0;
	};
	const TArray<UWorldBuilderButton*> Next = FindButtons(*M_Widget, TEXT("Next"));
	Check(M_Widget->GetIsDialogOpen() && Next.Num() == 1 && GetHasRow(EFaction::Soviet) && GetHasRow(EFaction::StrikeDivision)
	      && GetHasRow(EFaction::Breakthrough), TEXT("coop_asks_for_the_enemy"));
}

void UWorldBuilderEditorTestSubsystem::StepChooseFaction()
{
	using namespace WorldBuilderEditorFactionStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Mission;
	const UWorldBuilderCatalog& Catalog = *M_Editor->GetCatalog();
	Check(ListMisfits(Mission, Catalog, EFaction::Soviet).IsEmpty(), TEXT("enemy_starts_soviet"));
	M_Editor->GetSettings().Tool = EWorldBuilderTool::EnemyAI;
	M_Editor->ApplySettings();
	M_Widget->ChooseFaction(ChosenFaction);
	const FString Misfits = ListMisfits(Mission, Catalog, ChosenFaction);
	Check(Mission.EnemyAI.Faction == ChosenFaction && Misfits.IsEmpty() && not (Mission.Groups == Before.Groups),
	      TEXT("enemy_forces_follow_the_faction"), Misfits);
	M_Editor->Undo();
	Check(Mission == Before, TEXT("undo_faction"));
	M_Editor->Redo();
	Check(Mission.EnemyAI.Faction == ChosenFaction, TEXT("redo_faction"));
}

void UWorldBuilderEditorTestSubsystem::AddGermanAttacks()
{
	using namespace WorldBuilderEditorFactionStepsPrivate;
	using namespace WorldBuilderEditorTestPlaces;
	constexpr float SoonMinutes = 0.2f;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const auto SetSoon = [&Mission]
	{
		Mission.EditSelectedGroup(FText::GetEmpty(), [](FWorldBuilderGroup& Group) { Group.FirstMinutes = SoonMinutes; });
	};
	PlaceGroup(EWorldBuilderGroupType::AirDrop, GermanDropPlace);
	SetSoon();
	const int32 Wave = PlaceGroup(EWorldBuilderGroupType::AttackWave, GermanWavePlace);
	SetSoon();
	Check(Wave != INDEX_NONE && ListMisfits(M_Editor->GetDocument()->Mission, *M_Editor->GetCatalog(), ChosenFaction).IsEmpty(),
	      TEXT("new_forces_are_german"));
	const int32 Place = PlacePoint(TEXT("Strike"), GermanStrikePlace);
	Mission.Edit(FText::GetEmpty(), [Place](FWorldBuilderMission& Changed)
	{
		if (Changed.Triggers.IsEmpty())
		{
			return;
		}
		FWorldBuilderStatement& Strike = Changed.Triggers[0].Actions.AddDefaulted_GetRef();
		Strike.Kind = EWorldBuilderStatementKind::CallStrike;
		Strike.Side = EWorldBuilderTriggerSide::Enemy;
		Strike.Strike = EWorldBuilderStrike::FireBarrage;
		Strike.PointKey = Place;
	});
	Mission.SelectGroup(Wave);
}

void UWorldBuilderEditorTestSubsystem::ShowTanks(const EWorldBuilderOwner Owner)
{
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Units;
	M_Editor->GetSettings().PlaceOwner = Owner;
	M_Editor->ApplySettings();
	M_Widget->SearchObjects(WorldBuilderEditorFactionStepsPrivate::PartOfAll);
}

void UWorldBuilderEditorTestSubsystem::CheckPalette(const EWorldBuilderOwner Owner)
{
	using namespace WorldBuilderEditorFactionStepsPrivate;
	const int32 Own = FindButtons(*M_Widget, GermanTank).Num();
	const int32 Soviets = FindButtons(*M_Widget, SovietTank).Num();
	const int32 OfOthers = FindButtons(*M_Widget, OtherGermanTank).Num();
	// A player can have everything.
	const int32 Expected = Owner == EWorldBuilderOwner::Enemy ? 0 : 1;
	Check(M_Editor->GetSettings().PlaceOwner == Owner && Own == 1 && Soviets == Expected && OfOthers == Expected,
	      TEXT("palette_follows_the_faction"), FString::Printf(TEXT("%d, %d Soviet, %d of the other Germans"), Own, Soviets, OfOthers));
}

void UWorldBuilderEditorTestSubsystem::StepSaveGermanMap()
{
	FWorldBuilderDocument& Document = *M_Editor->GetMutableDocument();
	Document.Header.Id = FGuid::NewGuid();
	Document.Header.Name = WorldBuilderEditorTestPlaces::GermanEnemyName;
	DeleteMapsNamed(Document.Header.Name);
	Check(M_Widget->Save(), TEXT("save_german_enemy"));
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = WorldBuilderMapLibrary::LoadById(Document.Header.Id, Error);
	const bool bIsSame = Loaded.IsValid() && Loaded->Header.bIsPlayable && Loaded->UnknownObjects == 0
		&& Loaded->Mission.EnemyAI == Document.Mission.EnemyAI && Loaded->Mission.Groups.Num() == Document.Mission.Groups.Num();
	Check(bIsSame, TEXT("load_german_enemy"), Error.ToString());
	M_Editor->GetSettings().PlaceOwner = EWorldBuilderOwner::Player1;
	M_Widget->SearchObjects(FString());
}

#endif
