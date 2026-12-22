#include "RTSOwnerLoadout.h"
#include "../Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"

#include "RTSOwnerSession.h"
#include "RTS_Survival/CardSystem/DeckBuilder/DeckCardCatalog.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Variants/UnitVariantSettings.h"
#include "RTS_Survival/Units/Variants/UnitVariantDataAsset.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "Engine/DataTable.h"

const FRTSOwnerLoadout* FRTSOwnerLoadout::Find(const UObject* Context, const int32 Owner)
{
	const auto* Session = Context ? FRTSOwnerSession::Find(Context->GetWorld()) : nullptr;
	return Session && FRTSPlayers::IsHumanPlayer(Owner, FRTSMatchSlots::Roles)
		? &Session->Loadouts[Owner] : nullptr;
}

bool FRTSOwnerLoadout::Resolve(const UDeckCardCatalog& Catalog, const UUnitVariantDataAsset& Variants)
{
	const auto* First = Catalog.FindDefinition(Choices.Support);
	const auto* Second = Catalog.FindDefinition(Choices.Armour);
	if (not Choices.Legal() || not First || not Second)
	{
		return false;
	}
	Support = First->TrainingOption;
	Armour = Second->TrainingOption;
	const auto Squad = Choices.Support == ERTSCard::Card_Train_Scavengers
		? ESquadSubtype::Squad_Ger_Scavengers : ESquadSubtype::Squad_Ger_JagerTruppKar98k;
	if (not (Support == FTrainingOption(EAllUnitType::UNType_Squad, uint8(Squad)))
		|| not (Armour == FTrainingOption(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_Pz38t))))
	{
		return false;
	}
	Classes.Reset();
	for (const auto& Entry : Choices.Variants)
	{
		const auto Class = Variants.FindVariantClass(Entry.Unit, Entry.Variant);
		if (Class.IsNull())
		{
			return false;
		}
		Classes.Add(Entry.Unit, Class);
	}
	return true;
}

bool FRTSOwnerLoadout::Install(UWorld& World)
{
	auto* Session = FRTSOwnerSession::Find(&World);
	const auto* Slots = URTSPlayerStatesSubsystem::Match(&World);
	const auto* Setup = URTSLobbyService::Frozen(&World);
	constexpr auto Cards = TEXT("/Game/RTS_Survival/Blueprints/CardSystem/ProfileCardUI/Cards/DT_RTSCards.DT_RTSCards");
	const auto* Table = LoadObject<UDataTable>(nullptr, Cards, nullptr, LOAD_NoWarn);
	const auto* Settings = UUnitVariantSettings::Get();
	const auto* Variants = IsValid(Settings) ? Settings->LoadVariantDataAsset() : nullptr;
	auto* Catalog = NewObject<UDeckCardCatalog>(&World);
	if (not Session || not Slots || not IsValid(Catalog) || not IsValid(Variants) || not IsValid(Table) || not Catalog->LoadFromTable(Table))
	{
		return false;
	}
	for (const uint8 Owner : {FRTSMatchSlots::Host, FRTSMatchSlots::Guest})
	{
		auto& Loadout = Session->Loadouts[Owner];
		const auto* Row = Slots->Find(Owner);
		if (not Row)
		{
			return false;
		}
		if (Setup)
		{
			Loadout.Choices = Setup->Row(Owner).Choices;
		}
		else
		{
			Loadout.Choices.Faction = Row->Faction;
			Loadout.Choices.Palette = Row->Palette;
		}
		if (Loadout.Choices.Faction != Row->Faction || not Loadout.Resolve(*Catalog, *Variants))
		{
			return false;
		}
	}
	return true;
}

void FRTSOwnerLoadout::GrantStart(UWorld& World, const uint8 Owner)
{
	if (bGranted || World.GetNetMode() == NM_Client)
	{
		return;
	}
	if (const auto* Start = FRTSMatchStart::Find(&World); Start && Start->CustomCoop)
	{
		bGranted = Start->CustomCoop->GetIsSettled(Owner);
		return;
	}
	if (const auto* Start = FRTSMatchStart::Find(&World); Start && Start->Coop && Start->Coop->Berlin)
	{
		bGranted = Start->Coop->Players.Settled(Owner);
		return;
	}
	auto* Manager = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, Owner);
	if (IsValid(Manager) && Manager->bM_CoopStartGranted)
	{
		bGranted = true;
		return;
	}
	auto* HQ = FRTSControllerBinding::Headquarters(&World, Owner);
	if (not IsValid(Manager) || not IsValid(HQ) || not IsValid(HQ->GetResourceDropOff()))
	{
		return;
	}
	Manager->SetupPlayerHQDropOffReference(HQ);
	if (not Manager->GetIsHQDropOffReadyForResources())
	{
		return;
	}
	const auto* Mission = FRTS_Statics::GetGameMissionManager(&World);
	if (not IsValid(Mission))
	{
		return;
	}
	const auto Resources = Mission->GetMissionStartingResources();
	bGranted = true;
	Manager->bM_CoopStartGranted = true;
	TArray<TPair<ERTSResourceType, int32>> Bonuses;
	Bonuses.Emplace(ERTSResourceType::Resource_Radixite, Resources.M_Radixite);
	Bonuses.Emplace(ERTSResourceType::Resource_Metal, Resources.M_Metal);
	Bonuses.Emplace(ERTSResourceType::Resource_VehicleParts, Resources.M_VehicleParts);
	Bonuses.RemoveAll([](const auto& Pair)
	{
		return Pair.Value <= 0;
	});
	Manager->AddCustomResourceBonuses(Bonuses);
	Manager->OnPlayerProfileLoaded_SetupHQResourceBonuses();
	if (Resources.bM_FillHQStorage)
	{
		Manager->FillHQDropOffToCapacity();
	}
}
