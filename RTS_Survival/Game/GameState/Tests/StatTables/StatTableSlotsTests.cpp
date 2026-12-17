// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for the per-player stat tables of ACPPGameState: players 2-4 and the neutral / unset owners read one shared set
// until one of players 2-4 is written, and from then on that player's stats are its own.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/UnitData/NomadicVehicleData.h"
#include "RTS_Survival/UnitData/SquadData.h"
#include "RTS_Survival/UnitData/VehicleData.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

namespace StatTableSlotsTestsPrivate
{
	constexpr float Tolerance = 0.01f;
	// What a test adds to a stat to tell a written table from the others.
	constexpr float StatChange = 123.f;
	constexpr int32 UnsetOwner = 222;
	constexpr int32 OwnerCount = 6;
	// Every player slot, then the neutral and the unset owner.
	constexpr int32 AllOwners[OwnerCount] = {1, 2, 3, 4, RTSPlayers::NeutralOwner, UnsetOwner};

	constexpr ETankSubtype TestTank = ETankSubtype::Tank_T34_76;
	constexpr ESquadSubtype TestSquad = ESquadSubtype::Squad_Ger_Scavengers;
	constexpr ENomadicSubtype TestNomadic = ENomadicSubtype::Nomadic_GerHq;
	constexpr EWeaponName TestWeapon = EWeaponName::KwK36_88MM;

	/** @return A game state of its own for one test: a divergence cannot be undone, so the class default stays out. */
	ACPPGameState* MakeGameState()
	{
		return NewObject<ACPPGameState>(GetTransientPackage());
	}

	float ReadTankHealth(const ACPPGameState& GameState, const int32 Owner)
	{
		return GameState.GetTankDataOfPlayer(Owner, TestTank).MaxHealth;
	}

	float ReadSquadHealth(const ACPPGameState& GameState, const int32 Owner)
	{
		return GameState.GetSquadDataOfPlayer(Owner, TestSquad).MaxHealth;
	}

	float ReadNomadicHealth(const ACPPGameState& GameState, const int32 Owner)
	{
		return GameState.GetNomadicDataOfPlayer(Owner, TestNomadic).MaxHealthVehicle;
	}

	float ReadWeaponDamage(ACPPGameState& GameState, const int32 Owner)
	{
		const FWeaponData* const WeaponData = GameState.GetWeaponDataOfPlayer(Owner, TestWeapon);
		return WeaponData == nullptr ? -1.f : WeaponData->BaseDamage;
	}

	bool WriteTankHealth(ACPPGameState& GameState, const int32 Owner)
	{
		FTankData TankData = GameState.GetTankDataOfPlayer(Owner, TestTank);
		TankData.MaxHealth += StatChange;
		return GameState.UpgradeTankDataForPlayer(Owner, TestTank, TankData);
	}

	bool WriteSquadHealth(ACPPGameState& GameState, const int32 Owner)
	{
		FSquadData SquadData = GameState.GetSquadDataOfPlayer(Owner, TestSquad);
		SquadData.MaxHealth += StatChange;
		return GameState.UpgradeSquadDataForPlayer(Owner, TestSquad, SquadData);
	}

	bool WriteNomadicHealth(ACPPGameState& GameState, const int32 Owner)
	{
		FNomadicData NomadicData = GameState.GetNomadicDataOfPlayer(Owner, TestNomadic);
		NomadicData.MaxHealthVehicle += StatChange;
		return GameState.UpgradeNomadicDataForPlayer(Owner, TestNomadic, NomadicData);
	}

	bool WriteWeaponDamage(ACPPGameState& GameState, const int32 Owner)
	{
		const FWeaponData* const StoredData = GameState.GetWeaponDataOfPlayer(Owner, TestWeapon);
		if (StoredData == nullptr)
		{
			return false;
		}
		FWeaponData WeaponData = *StoredData;
		WeaponData.BaseDamage += StatChange;
		return GameState.UpgradeWeaponDataForPlayer(Owner, TestWeapon, WeaponData);
	}

	using FReadStat = float (*)(ACPPGameState&, int32);
	using FWriteStat = bool (*)(ACPPGameState&, int32);

	float ReadTankHealthMutable(ACPPGameState& GameState, const int32 Owner)
	{
		return ReadTankHealth(GameState, Owner);
	}

	float ReadSquadHealthMutable(ACPPGameState& GameState, const int32 Owner)
	{
		return ReadSquadHealth(GameState, Owner);
	}

	float ReadNomadicHealthMutable(ACPPGameState& GameState, const int32 Owner)
	{
		return ReadNomadicHealth(GameState, Owner);
	}

	/**
	 * @brief Writes one stat for one owner on a game state of its own and checks which owners see the change.
	 * @param Test Test that receives the results.
	 * @param KindName Names the kind of table in the result lines.
	 * @param WritingOwner Owner the stat is written for.
	 * @param OwnersSeeingWrite The owners that must read the changed stat; every other owner must read the old one.
	 */
	void CheckWriteReach(FAutomationTestBase& Test, const TCHAR* KindName, const FReadStat ReadStat,
	                     const FWriteStat WriteStat, const int32 WritingOwner, const TArray<int32>& OwnersSeeingWrite)
	{
		ACPPGameState* const GameState = MakeGameState();
		float StatBefore[OwnerCount];
		for (int32 OwnerIndex = 0; OwnerIndex < OwnerCount; ++OwnerIndex)
		{
			StatBefore[OwnerIndex] = ReadStat(*GameState, AllOwners[OwnerIndex]);
		}
		Test.TestTrue(*FString::Printf(TEXT("%s: the write for owner %d succeeds"), KindName, WritingOwner),
		              WriteStat(*GameState, WritingOwner));
		for (int32 OwnerIndex = 0; OwnerIndex < OwnerCount; ++OwnerIndex)
		{
			const int32 Owner = AllOwners[OwnerIndex];
			const bool bSeesWrite = OwnersSeeingWrite.Contains(Owner);
			const float ExpectedStat = StatBefore[OwnerIndex] + (bSeesWrite ? StatChange : 0.f);
			Test.TestEqual(*FString::Printf(TEXT("%s written for owner %d: owner %d %s"), KindName, WritingOwner, Owner,
			                               bSeesWrite ? TEXT("reads the new value") : TEXT("keeps the old value")),
			               ReadStat(*GameState, Owner), ExpectedStat, Tolerance);
		}
	}

	void CheckWriteReachAllKinds(FAutomationTestBase& Test, const int32 WritingOwner,
	                             const TArray<int32>& OwnersSeeingWrite)
	{
		CheckWriteReach(Test, TEXT("Tank"), &ReadTankHealthMutable, &WriteTankHealth, WritingOwner, OwnersSeeingWrite);
		CheckWriteReach(Test, TEXT("Squad"), &ReadSquadHealthMutable, &WriteSquadHealth, WritingOwner,
		                OwnersSeeingWrite);
		CheckWriteReach(Test, TEXT("Nomadic"), &ReadNomadicHealthMutable, &WriteNomadicHealth, WritingOwner,
		                OwnersSeeingWrite);
		CheckWriteReach(Test, TEXT("Weapon"), &ReadWeaponDamage, &WriteWeaponDamage, WritingOwner, OwnersSeeingWrite);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStatTableSlotsSharedByDefaultTest, "RTS.Balance.StatTableSlots.SharedByDefault",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStatTableSlotsSharedByDefaultTest::RunTest(const FString& Parameters)
{
	using namespace StatTableSlotsTestsPrivate;
	ACPPGameState* const GameState = MakeGameState();
	const FWeaponData* const SharedWeapon = GameState->GetWeaponDataOfPlayer(UnsetOwner, TestWeapon);
	TestNotNull(TEXT("The test weapon has data"), SharedWeapon);
	TestTrue(TEXT("Player 1 has weapon data of its own"),
	         GameState->GetWeaponDataOfPlayer(RTSPlayers::HumanPlayer, TestWeapon) != SharedWeapon);
	for (const int32 Owner : {2, 3, 4, RTSPlayers::NeutralOwner})
	{
		TestTrue(*FString::Printf(TEXT("Owner %d reads the same weapon data as an unset owner"), Owner),
		         GameState->GetWeaponDataOfPlayer(Owner, TestWeapon) == SharedWeapon);
	}

	// A write for an owner that is no player goes to the shared tables, where players 2-4 still read it.
	CheckWriteReachAllKinds(*this, UnsetOwner, {2, 3, 4, RTSPlayers::NeutralOwner, UnsetOwner});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStatTableSlotsWriteDivergesTest, "RTS.Balance.StatTableSlots.WriteDiverges",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStatTableSlotsWriteDivergesTest::RunTest(const FString& Parameters)
{
	using namespace StatTableSlotsTestsPrivate;
	constexpr int32 DivergingPlayer = 3;
	CheckWriteReachAllKinds(*this, DivergingPlayer, {DivergingPlayer});
	CheckWriteReachAllKinds(*this, RTSPlayers::HumanPlayer, {RTSPlayers::HumanPlayer});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStatTableSlotsLastSharedSlotTest, "RTS.Balance.StatTableSlots.LastSharedSlot",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStatTableSlotsLastSharedSlotTest::RunTest(const FString& Parameters)
{
	using namespace StatTableSlotsTestsPrivate;
	ACPPGameState* const GameState = MakeGameState();
	const float SharedHealth = ReadTankHealth(*GameState, UnsetOwner);
	const float PlayerOneHealth = ReadTankHealth(*GameState, RTSPlayers::HumanPlayer);

	TestTrue(TEXT("Player 3 is written"), WriteTankHealth(*GameState, 3));
	TestTrue(TEXT("Player 4 is written"), WriteTankHealth(*GameState, 4));
	TestEqual(TEXT("Player 3 has its own tank health"), ReadTankHealth(*GameState, 3), SharedHealth + StatChange,
	          Tolerance);
	TestEqual(TEXT("Player 4 has its own tank health"), ReadTankHealth(*GameState, 4), SharedHealth + StatChange,
	          Tolerance);
	TestEqual(TEXT("Player 2 still reads the shared tank health"), ReadTankHealth(*GameState, 2), SharedHealth,
	          Tolerance);
	TestTrue(TEXT("Player 2 still reads the same weapon data as an unset owner"),
	         GameState->GetWeaponDataOfPlayer(2, TestWeapon) == GameState->GetWeaponDataOfPlayer(UnsetOwner, TestWeapon));
	TestTrue(TEXT("Players 3 and 4 read different weapon data"),
	         GameState->GetWeaponDataOfPlayer(3, TestWeapon) != GameState->GetWeaponDataOfPlayer(4, TestWeapon));

	// Player 2 is the last player on the shared tables: it writes them in place, without a set of its own.
	TestTrue(TEXT("Player 2 is written"), WriteTankHealth(*GameState, 2));
	TestTrue(TEXT("Player 2 is written a second time"), WriteTankHealth(*GameState, 2));
	const float TwiceChangedHealth = SharedHealth + 2.f * StatChange;
	TestEqual(TEXT("Player 2 reads its two writes"), ReadTankHealth(*GameState, 2), TwiceChangedHealth, Tolerance);
	TestEqual(TEXT("The unset owner still reads the tables of player 2"), ReadTankHealth(*GameState, UnsetOwner),
	          TwiceChangedHealth, Tolerance);
	TestEqual(TEXT("The neutral owner still reads the tables of player 2"),
	          ReadTankHealth(*GameState, RTSPlayers::NeutralOwner), TwiceChangedHealth, Tolerance);
	TestEqual(TEXT("Player 3 keeps its tank health"), ReadTankHealth(*GameState, 3), SharedHealth + StatChange,
	          Tolerance);
	TestEqual(TEXT("Player 4 keeps its tank health"), ReadTankHealth(*GameState, 4), SharedHealth + StatChange,
	          Tolerance);
	TestEqual(TEXT("Player 1 keeps its tank health"), ReadTankHealth(*GameState, RTSPlayers::HumanPlayer),
	          PlayerOneHealth, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStatTableSlotsVehicleBalanceTest, "RTS.Balance.StatTableSlots.VehicleBalance",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStatTableSlotsVehicleBalanceTest::RunTest(const FString& Parameters)
{
	using namespace StatTableSlotsTestsPrivate;
	using DeveloperSettings::GameBalance::UnitHealth::VehicleHealthMlt;
	ACPPGameState* const GameState = MakeGameState();
	// Writing a tank its own data back changes no stat but gives the player its own tables.
	for (const int32 DivergingPlayer : {3, 4})
	{
		const FTankData SameTankData = GameState->GetTankDataOfPlayer(DivergingPlayer, TestTank);
		TestTrue(*FString::Printf(TEXT("Player %d gets its own tables"), DivergingPlayer),
		         GameState->UpgradeTankDataForPlayer(DivergingPlayer, TestTank, SameTankData));
	}
	TestTrue(TEXT("Players 3 and 4 read different weapon data"),
	         GameState->GetWeaponDataOfPlayer(3, TestWeapon) != GameState->GetWeaponDataOfPlayer(4, TestWeapon));

	float RealisticHealth[OwnerCount];
	for (int32 OwnerIndex = 0; OwnerIndex < OwnerCount; ++OwnerIndex)
	{
		RealisticHealth[OwnerIndex] = ReadTankHealth(*GameState, AllOwners[OwnerIndex]);
	}

	GameState->SetVehicleBalance(ERTSVehicleBalance::Arcade);
	for (int32 OwnerIndex = 0; OwnerIndex < OwnerCount; ++OwnerIndex)
	{
		TestEqual(*FString::Printf(TEXT("Arcade scales the tank health of owner %d once"), AllOwners[OwnerIndex]),
		          ReadTankHealth(*GameState, AllOwners[OwnerIndex]), RealisticHealth[OwnerIndex] / VehicleHealthMlt,
		          Tolerance);
	}

	GameState->SetVehicleBalance(ERTSVehicleBalance::Realistic);
	for (int32 OwnerIndex = 0; OwnerIndex < OwnerCount; ++OwnerIndex)
	{
		TestEqual(*FString::Printf(TEXT("Back to realistic restores the tank health of owner %d"), AllOwners[OwnerIndex]),
		          ReadTankHealth(*GameState, AllOwners[OwnerIndex]), RealisticHealth[OwnerIndex], Tolerance);
	}
	return true;
}

#endif
