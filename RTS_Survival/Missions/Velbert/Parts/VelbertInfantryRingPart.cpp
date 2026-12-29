// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertInfantryRingPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Components/DecalComponent.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertInfantryRingPrivate
{
	FVelbertSoldierFacts ReadFacts(ASquadUnit& Soldier)
	{
		FVelbertSoldierFacts Facts;
		Facts.Owner = FRTSPlayers::GetOwningPlayerOfActor(&Soldier);
		Facts.bIsAlive = RTSFunctionLibrary::RTSIsValid(&Soldier);
		// Whoever takes a seat is attached to the thing he sits in.
		Facts.bIsSeated = IsValid(Soldier.GetAttachParentActor());
		return Facts;
	}
}

bool VelbertInfantryRing::GetIsShown(const USelectionComponent& Selection, const UMaterialInterface& Ring)
{
	const UDecalComponent* const Decal = Selection.GetSelectedDecal();
	return IsValid(Decal) && Decal->GetVisibleFlag() && not Decal->bHiddenInGame && Decal->GetDecalMaterial() == &Ring;
}

void VelbertInfantryRing::Show(USelectionComponent& Selection, UMaterialInterface& Ring)
{
	constexpr bool bShowsRing = true;
	// No first material: the ring of a selected soldier stays as it is.
	Selection.UpdateSelectionMaterials(nullptr, &Ring);
	Selection.SetDeselectedDecalSetting(bShowsRing);
}

void VelbertInfantryRing::GiveBack(USelectionComponent& Selection, UMaterialInterface* const OwnMaterial, const bool bIsAlive,
                                   const bool bIsPlayersOptionOn)
{
	if (bIsAlive)
	{
		// Not for a body: it can still count as selected, and then this would light the selected ring under it.
		Selection.UpdateSelectionMaterials(nullptr, OwnMaterial);
	}
	Selection.SetDeselectedDecalSetting(bIsAlive && bIsPlayersOptionOn);
}

void UVelbertInfantryRingPart::OnBegin()
{
	M_Ring = GetDirector()->GetTuning().World.InfantryRingMaterial.LoadSynchronous();
	if (not IsValid(M_Ring))
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT infantry_rings: no material in DA_Velbert_Tuning, so there are none"));
	}
}

void UVelbertInfantryRingPart::Match(const FVelbertState& State, const bool bInstant)
{
	Refresh();
}

void UVelbertInfantryRingPart::Step(const float Seconds)
{
	Refresh();
}

void UVelbertInfantryRingPart::Refresh()
{
	if (not IsValid(M_Ring))
	{
		return;
	}
	const FVelbertInfantryRingSwitches Switches = ReadSwitches();
	TakeRings(Switches);
	GiveRings(Switches);
	LogChange(Switches);
}

FVelbertInfantryRingSwitches UVelbertInfantryRingPart::ReadSwitches() const
{
	FVelbertInfantryRingSwitches Switches;
	Switches.Viewer = UVelbertSitesPart::HumanPlayer;
	Switches.bIsOn = GetDirector()->GetTuning().World.bShowsInfantryRings;
	const ACPPGameState* const Game = GetWorld()->GetGameState<ACPPGameState>();
	Switches.bIsPlayersOptionOn = IsValid(Game) && Game->GetGameSettings().bUseDeselectedDecals;
	return Switches;
}

void UVelbertInfantryRingPart::TakeRings(const FVelbertInfantryRingSwitches& Switches)
{
	for (auto It = M_OwnMaterials.CreateIterator(); It; ++It)
	{
		ASquadUnit* const Soldier = It->Key.Get();
		if (not IsValid(Soldier))
		{
			It.RemoveCurrent();
			continue;
		}
		const FVelbertSoldierFacts Facts = VelbertInfantryRingPrivate::ReadFacts(*Soldier);
		if (FVelbertInfantryRingRule::GetHasRing(Facts, Switches))
		{
			continue;
		}
		if (USelectionComponent* const Selection = Soldier->GetSelectionComponent(); IsValid(Selection))
		{
			VelbertInfantryRing::GiveBack(*Selection, It->Value.Get(), Facts.bIsAlive, Switches.bIsPlayersOptionOn);
		}
		It.RemoveCurrent();
	}
}

void UVelbertInfantryRingPart::GiveRings(const FVelbertInfantryRingSwitches& Switches)
{
	const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not Switches.bIsOn || not IsValid(Manager))
	{
		return;
	}
	for (ASquadUnit* const Soldier : Manager->GetSquadUnitsOfPlayerView(static_cast<uint8>(Switches.Viewer)))
	{
		if (IsValid(Soldier) && FVelbertInfantryRingRule::GetHasRing(VelbertInfantryRingPrivate::ReadFacts(*Soldier), Switches))
		{
			GiveRing(*Soldier);
		}
	}
}

void UVelbertInfantryRingPart::GiveRing(ASquadUnit& Soldier)
{
	USelectionComponent* const Selection = Soldier.GetSelectionComponent();
	// The Blueprint of the soldier hands its decal over a moment after he appears.
	if (not IsValid(Selection) || not IsValid(Selection->GetSelectedDecal()))
	{
		return;
	}
	if (not M_OwnMaterials.Contains(&Soldier))
	{
		M_OwnMaterials.Add(&Soldier, Selection->GetMaterials().Value);
		VelbertInfantryRing::Show(*Selection, *M_Ring);
		return;
	}
	// A new soldier reads the player's option up to two seconds after he appears, and that takes the ring away again.
	if (not Selection->GetIsSelected() && not VelbertInfantryRing::GetIsShown(*Selection, *M_Ring))
	{
		VelbertInfantryRing::Show(*Selection, *M_Ring);
	}
}

void UVelbertInfantryRingPart::LogChange(const FVelbertInfantryRingSwitches& Switches)
{
	const bool bIsKnown = M_Logged.IsSet() && M_Logged->bIsOn == Switches.bIsOn
		&& M_Logged->bIsPlayersOptionOn == Switches.bIsPlayersOptionOn;
	// The first soldiers come a moment after the start; before them the line would say nothing.
	const bool bIsTooEarly = Switches.bIsOn && not Switches.bIsPlayersOptionOn && M_OwnMaterials.IsEmpty();
	if (bIsKnown || bIsTooEarly)
	{
		return;
	}
	M_Logged = Switches;
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT infantry_rings on=%d players_option=%d soldiers=%d"), Switches.bIsOn,
	       Switches.bIsPlayersOptionOn, M_OwnMaterials.Num());
}
