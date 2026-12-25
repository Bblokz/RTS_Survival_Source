// Copyright (C) Bas Blokzijl - All rights reserved.

// Who the enemy of a map is, in the dialogs and panels of UW_WorldBuilder.

#include "W_WorldBuilder.h"

#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderFaction"

namespace WorldBuilderFactionPrivate
{
	// The pictures of the lobby.
	const TCHAR* const PicturePath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/FactionFlags/T_Faction_");
	constexpr int32 DialogGaps = 5;
	constexpr int32 DialogTurns = 70;
	constexpr float RowGap = 8.f;
	const EWorldBuilderEnemyFaction Factions[] = {
		EWorldBuilderEnemyFaction::Soviet, EWorldBuilderEnemyFaction::StrikeDivision, EWorldBuilderEnemyFaction::Breakthrough
	};

	FText GetAbout(const EWorldBuilderEnemyFaction Faction)
	{
		switch (Faction)
		{
		case EWorldBuilderEnemyFaction::StrikeDivision:
			return LOCTEXT("StrikeAbout", "Fast Germans: armoured cars, Panzer III, StuG, Panther and E 100.");
		case EWorldBuilderEnemyFaction::Breakthrough:
			return LOCTEXT("BreakthroughAbout", "Heavy Germans: Panzer IV, Tiger, King Tiger and Maus.");
		default:
			return LOCTEXT("SovietAbout", "Bunkers and trench lines, T-34, KV and IS tanks.");
		}
	}
}

UTexture2D* UW_WorldBuilder::LoadFactionIcon(const EWorldBuilderEnemyFaction Faction)
{
	const TCHAR* const Name = Faction == EWorldBuilderEnemyFaction::StrikeDivision ? TEXT("StrikeDivision")
		                          : Faction == EWorldBuilderEnemyFaction::Breakthrough ? TEXT("Breakthrough")
		                          : TEXT("SovietStar");
	return LoadPicture(TSoftObjectPtr<UTexture2D>(FSoftObjectPath(
		FString::Printf(TEXT("%s%s.T_Faction_%s"), WorldBuilderFactionPrivate::PicturePath, Name, Name))));
}

void UW_WorldBuilder::BuildFactionDialog(const bool bIsNewMap)
{
	using namespace WorldBuilderFactionPrivate;
	UVerticalBox* const Body = OpenDialog(LOCTEXT("FactionTitle", "The enemy"), RTSSteel::PanelSize(DialogGaps, DialogTurns));
	Parts().AddHeading(*Body, LOCTEXT("ChooseFaction", "Who do the two players fight?"));
	for (const EWorldBuilderEnemyFaction Faction : Factions)
	{
		AddChoiceRow(*Body, {WorldBuilderEnemyFactions::GetName(Faction), GetAbout(Faction), LoadFactionIcon(Faction),
			Faction == M_NewFaction, [this, Faction, bIsNewMap]
			{
				M_NewFaction = Faction;
				RunNextTick([this, bIsNewMap] { BuildFactionDialog(bIsNewMap); });
			}});
	}
	Parts().AddSpaced(*Body, *WidgetTree->ConstructWidget<USizeBox>(), RowGap);
	UWorldBuilderButton* const Cancel =
		Parts().MakeButton(LOCTEXT("Cancel", "Cancel"), false, [this] { RunNextTick([this] { CloseDialog(); }); });
	if (bIsNewMap)
	{
		Parts().AddButtonRow(*Body, {
			Parts().MakeButton(LOCTEXT("Back", "Back"), false, [this] { RunNextTick([this] { BuildMapTypeDialog(); }); }),
			Parts().MakeButton(LOCTEXT("Next", "Next"), true, [this] { RunNextTick([this] { BuildNewMapDialog(); }); }), Cancel
		});
		return;
	}
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("MakeCoop", "Change to co-op"), true, [this]
		{
			RunNextTick([this]
			{
				CloseDialog();
				ApplyMapType(EWorldBuilderMapType::Coop);
				ChooseFaction(M_NewFaction);
			});
		}), Cancel
	});
}

void UW_WorldBuilder::AskCoopFaction()
{
	constexpr bool bIsNewMap = false;
	M_NewFaction = M_Editor->GetDocument()->Mission.EnemyAI.Faction;
	BuildFactionDialog(bIsNewMap);
}

void UW_WorldBuilder::ChooseFaction(const EWorldBuilderEnemyFaction Faction)
{
	if (M_Editor->GetDocument()->Mission.EnemyAI.Faction == Faction)
	{
		return;
	}
	const int32 Changed = M_Editor->GetMission().SetEnemyFaction(Faction);
	FVector2D First = FVector2D::ZeroVector;
	const int32 Strangers = WorldBuilderRosters::CountStrangers(*M_Editor->GetDocument(), *M_Editor->GetCatalog(), First);
	const FText Name = WorldBuilderEnemyFactions::GetName(Faction);
	if (Strangers > 0)
	{
		ShowMessage(FText::Format(LOCTEXT("StrangersLeft", "The enemy is now: {0}. {1} {1}|plural(one=building or unit,other=buildings and "
		                                  "units) of the enemy on the map {1}|plural(one=is,other=are) still of the other army."), Name, Strangers));
		return;
	}
	if (Changed > 0)
	{
		ShowMessage(FText::Format(LOCTEXT("ForcesChanged", "The enemy forces now have units of the {0}."), Name));
	}
}

void UW_WorldBuilder::AddFactionTiles(UPanelWidget& Body)
{
	const EWorldBuilderEnemyFaction Current = M_Editor->GetDocument()->Mission.EnemyAI.Faction;
	TArray<UWorldBuilderButton*> Tiles;
	for (const EWorldBuilderEnemyFaction Faction : WorldBuilderFactionPrivate::Factions)
	{
		Tiles.Add(Parts().MakeToolTile(WorldBuilderEnemyFactions::GetName(Faction), LoadFactionIcon(Faction), Faction == Current, [this, Faction]
		{
			RunNextTick([this, Faction] { ChooseFaction(Faction); });
		}));
		Parts().AddTip(*Tiles.Last(), WorldBuilderFactionPrivate::GetAbout(Faction));
	}
	Parts().AddHeading(Body, LOCTEXT("Faction", "Faction"));
	Parts().AddButtonRow(Body, Tiles);
}

#undef LOCTEXT_NAMESPACE
