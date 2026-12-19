// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"
#include "RTS_Survival/Missions/NomadicAirDelivery/NomadicAirDeliveryTypes.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerAirDropSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGlobalAirRosterTest, "RTS.Net.PlayerOne.GlobalAbilities.Roster",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGlobalAirRosterTest::RunTest(const FString&)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		AddError(TEXT("Run outside a live match"));
		return false;
	}
	TGuardValue<FRTSPlayerRoles> Roles(FRTSPlayers::M_Roles, FRTSMatchSlots::Roles);
	UGameUnitManager* Units = NewObject<UGameUnitManager>();
	UGlobalAbilitiesManager* Abilities = NewObject<UGlobalAbilitiesManager>();
	Abilities->M_GameUnitManager = Units;
	FGameUnitsOfPlayer& Host = Units->GetUnitsOfPlayer(FRTSMatchSlots::Host);
	FGameUnitsOfPlayer& Guest = Units->GetUnitsOfPlayer(FRTSMatchSlots::Guest);
	const auto CheckRoster = [this, Abilities, &Host, &Guest](const EAllUnitType Type, const auto Subtype,
	                                                         const auto Counters)
	{
		const FTrainingOption Option(Type, static_cast<uint8>(Subtype));
		(Host.*Counters).Add(Subtype, 1);
		Abilities->M_OwningPlayer = FRTSMatchSlots::Host;
		TestTrue(TEXT("Solo owner's requirement"), Abilities->QueryPlayerUnitRequirementForAbility(Option));
		Abilities->M_OwningPlayer = FRTSMatchSlots::Guest;
		TestFalse(TEXT("Host alone cannot unlock guest"), Abilities->QueryPlayerUnitRequirementForAbility(Option));
		(Guest.*Counters).Add(Subtype, 1);
		TestTrue(TEXT("Both own required subtype"), Abilities->QueryPlayerUnitRequirementForAbility(Option));
		(Host.*Counters).Remove(Subtype);
		TestTrue(TEXT("Guest alone qualifies"), Abilities->QueryPlayerUnitRequirementForAbility(Option));
		Abilities->M_OwningPlayer = FRTSMatchSlots::Host;
		TestFalse(TEXT("Guest alone cannot unlock host"), Abilities->QueryPlayerUnitRequirementForAbility(Option));
	};
	CheckRoster(EAllUnitType::UNType_Squad, ESquadSubtype::Squad_Ger_Scavengers, &FGameUnitsOfPlayer::SquadCountByType);
	CheckRoster(EAllUnitType::UNType_Tank, ETankSubtype::Tank_Sdkfz251, &FGameUnitsOfPlayer::TankCountByType);
	CheckRoster(EAllUnitType::UNType_Nomadic, ENomadicSubtype::Nomadic_GerHq, &FGameUnitsOfPlayer::NomadicCountByType);
	CheckRoster(EAllUnitType::UNType_BuildingExpansion, EBuildingExpansionType::BXT_88mmFlak,
	            &FGameUnitsOfPlayer::BxpCountByType);
	CheckRoster(EAllUnitType::UNType_Aircraft, EAircraftSubtype::Aircraft_Bf109, &FGameUnitsOfPlayer::AircraftCountByType);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGlobalAirDeliveryTest, "RTS.Net.PlayerOne.GlobalAbilities.Delivery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGlobalAirDeliveryTest::RunTest(const FString&)
{
	using namespace GlobalAirDelivery;
	constexpr int32 Host = FRTSMatchSlots::Host;
	constexpr int32 Guest = FRTSMatchSlots::Guest;
	const FNomadicAirDeliverySettings Settings;
	TestEqual(TEXT("Solo mission default"), Recipient(Settings.OwningPlayer, false), Host);
	TestEqual(TEXT("No implicit match HQ"), Recipient(Settings.OwningPlayer, true), INDEX_NONE);
	TestEqual(TEXT("Solo ignores co-op recipient"), Recipient(Guest, false), Host);
	TestEqual(TEXT("Solo keeps aircraft class owner"), SpawnOverride(Host, false), INDEX_NONE);
	TestEqual(TEXT("Standalone AI keeps class owner"), SpawnOverride(Guest, false), INDEX_NONE);
	TestFalse(TEXT("Solo AI has no guest manager"), FRTSMatchSlots::GuestAuthority(false, Guest));
	FPlayerAirDropPayload Payload;
	TestEqual(TEXT("Legacy drop"), Payload.OwningPlayer, Host);
	constexpr FRTSPlayerRoles Match = FRTSMatchSlots::Roles;
	constexpr FRTSPlayerRoles Solo{RTSPlayers::HumanPlayerBit, RTSPlayers::AllPlayersMask};
	TestTrue(TEXT("Solo human"), CanLaunch(Host, Solo, false));
	TestFalse(TEXT("Standalone AI is not a human"), CanLaunch(Guest, Solo, false));
	TestFalse(TEXT("Missing recipient"), CanLaunch(INDEX_NONE, Match, false));
	TestFalse(TEXT("No Soviet mission gift"), CanLaunch(FRTSMatchSlots::Soviet, Match, false));
	const UObject* Context = GetTransientPackage();
	for (const int32 Owner : {Host, Guest})
	{
		TestTrue(TEXT("Host can launch for either human"), CanLaunch(Owner, Match, false));
		TestFalse(TEXT("No client simulation"), CanLaunch(Owner, Match, true));
		Payload.OwningPlayer = Owner;
		TestEqual(TEXT("Mission recipient"), Recipient(Payload.OwningPlayer, true), Owner);
		TestEqual(TEXT("Carrier and payload"), SpawnOverride(Owner, true), Owner);
		TestEqual(TEXT("Manager and strike routing"), FRTSMatchSlots::GuestAuthority(true, Owner), Owner == Guest);
		TestNull(TEXT("Missing world has no manager"), Manager(Context, Owner));
		TestNull(TEXT("Missing world has no damage controller"), HumanDamageCauser(Context, Owner));
	}
	TestEqual(TEXT("Soviet cast"), SpawnOverride(FRTSMatchSlots::Soviet, true), int32(FRTSMatchSlots::Soviet));
	return true;
}

#endif
