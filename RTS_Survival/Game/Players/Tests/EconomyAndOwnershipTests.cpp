// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/SupplyCratePickup.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Game/Players/EconomyAndOwnership.h"
#include "RTS_Survival/Missions/PlayerAirDrop/PlayerResourceSafetyNetSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSEconomyOwnerTest, "RTS.Net.PlayerOne.EconomyAndOwnership.Seats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSEconomyOwnerTest::RunTest(const FString&)
{
	using namespace RTSEconomyAndOwnership;
	if (FRTSPlayers::HasMatchRoles())
	{
		AddError(TEXT("Run outside a live match"));
		return false;
	}
	constexpr int32 Host = FRTSMatchSlots::Host;
	constexpr int32 Guest = FRTSMatchSlots::Guest;
	constexpr int32 Enemy = FRTSMatchSlots::Soviet;
	TArray<int32> Recipients;
	const auto Collect = [&Recipients](const uint8 Player)
	{
		Recipients.Add(Player);
	};
	ForEachHuman(Collect);
	TestTrue(TEXT("Solo grants once"), Recipients == TArray<int32>{Host});
	TestEqual(TEXT("Solo missing recipient"), FRTSPlayers::CommandOwner(INDEX_NONE), Host);
	TestEqual(TEXT("Solo neutral weapon"), WeaponOwner(RTSPlayers::NeutralOwner), Host);
	TestTrue(TEXT("Solo enemy wall"), CanBreachWall(Host, RTSPlayers::FirstAIPlayer, false));
	TestFalse(TEXT("Skirmish AI cannot breach"), CanBreachWall(RTSPlayers::FirstAIPlayer, Host, false));
	TestTrue(TEXT("Solo explicit neutral retains legacy rule"), CanBreachWall(Host, RTSPlayers::NeutralOwner, false));

	FRTSPlayers::InstallMatchRoles(FRTSMatchSlots::Roles);
	Recipients.Reset();
	ForEachHuman(Collect);
	TestTrue(TEXT("Both economies once"), Recipients == TArray<int32>{Host, Guest});
	for (const int32 Player : Recipients)
	{
		TestTrue(TEXT("Trainer and converter eligible"), FRTSPlayers::IsHumanPlayer(Player));
		TestEqual(TEXT("Scavenge, reinforcement and delivery owner"), FRTSPlayers::CommandOwner(Player), Player);
		TestEqual(TEXT("Weapon owner"), WeaponOwner(Player), Player);
		TestTrue(TEXT("Breach enemy"), CanBreachWall(Player, Enemy, false));
		TestFalse(TEXT("Protect host"), CanBreachWall(Player, Host, true));
		TestFalse(TEXT("Protect guest"), CanBreachWall(Player, Guest, true));
		TestTrue(TEXT("Unowned ruin"), CanBreachWall(Player, INDEX_NONE, true));
		TestFalse(TEXT("Protected neutral"), CanBreachWall(Player, RTSPlayers::NeutralOwner, false));
	}
	TestFalse(TEXT("Enemy cannot breach"), CanBreachWall(Enemy, Guest, true));
	TestEqual(TEXT("Missing recipient"), FRTSPlayers::CommandOwner(INDEX_NONE), INDEX_NONE);
	TestFalse(TEXT("Unowned mine cannot trigger"), FRTSPlayers::CanPlayerDamageOwner(INDEX_NONE, Enemy));
	TestEqual(TEXT("Neutral weapon rejected"), WeaponOwner(RTSPlayers::NeutralOwner), INDEX_NONE);
	TestEqual(TEXT("Inactive weapon rejected"), WeaponOwner(RTSPlayers::MaxPlayers), INDEX_NONE);
	TestEqual(TEXT("Enemy weapon"), WeaponOwner(Enemy), Enemy);
	FRTSPlayers::ClearMatchRoles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSEconomyCollisionTest, "RTS.Net.PlayerOne.EconomyAndOwnership.Collision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSEconomyCollisionTest::RunTest(const FString&)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		AddError(TEXT("Run outside a live match"));
		return false;
	}
	const auto CheckVehicle = [this](const uint8 Player, const ECollisionResponse Placement)
	{
		UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>();
		// Side A enables physics, which requires an actual mesh asset.
		if (FRTSPlayers::IsCollisionSideB(Player))
		{
			FRTS_CollisionSetup::SetupVehicleMovementMeshCollision(Mesh, Player);
			TestTrue(TEXT("Movement placement"),
				Mesh->GetCollisionResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT) == Placement);
		}
		FRTS_CollisionSetup::SetupArmorCalculationMeshCollision(Mesh, Player, false);
		TestTrue(TEXT("Armor placement"), Mesh->GetCollisionResponseToChannel(COLLISION_OBJ_BUILDING_PLACEMENT) == Placement);
		TestEqual(TEXT("Owner mask"), FRTSPlayerCollision::GetOwningPlayerOfHit(nullptr, Mesh), int32(Player));
		TestTrue(TEXT("Physical side unchanged"), Mesh->GetCollisionObjectType() ==
			(Player == FRTSMatchSlots::Host ? COLLISION_OBJ_PLAYER : COLLISION_OBJ_ENEMY));
	};
	CheckVehicle(FRTSMatchSlots::Host, ECR_Ignore);
	CheckVehicle(RTSPlayers::FirstAIPlayer, ECR_Overlap);
	FRTSPlayers::InstallMatchRoles(FRTSMatchSlots::Roles);
	CheckVehicle(FRTSMatchSlots::Host, ECR_Ignore);
	CheckVehicle(FRTSMatchSlots::Guest, ECR_Ignore);
	CheckVehicle(FRTSMatchSlots::Soviet, ECR_Overlap);
	TestTrue(TEXT("Guest trench ignores human weapons"),
		FRTSPlayerCollision::GetWeaponTraceChannel(FRTSMatchSlots::Guest) == COLLISION_TRACE_HUMAN_WEAPONS);
	TestTrue(TEXT("Enemy weapons still hit cover"),
		FRTSPlayerCollision::GetWeaponTraceChannel(FRTSMatchSlots::Soviet) == COLLISION_TRACE_AI_WEAPONS);
	FRTSPlayers::ClearMatchRoles();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSChassisOverlapUpdateTest, "RTS.Units.CollisionSetup.ChassisOverlapsOnlyOnMove",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSChassisOverlapUpdateTest::RunTest(const FString&)
{
	// An enemy chassis: the setup of the human side enables physics, which requires an actual mesh asset.
	const auto CheckChassis = [this](const TCHAR* What, void (*SetupCollision)(UMeshComponent*, int32))
	{
		USkeletalMeshComponent* const Chassis = NewObject<USkeletalMeshComponent>();
		SetupCollision(Chassis, RTSPlayers::FirstAIPlayer);
		TestFalse(What, bool(Chassis->bUpdateOverlapsOnAnimationFinalize));
		TestTrue(TEXT("Moves still report overlaps"), Chassis->GetGenerateOverlapEvents());
	};
	CheckChassis(TEXT("Vehicle pose updates skip overlaps"), &FRTS_CollisionSetup::SetupVehicleMovementMeshCollision);
	CheckChassis(TEXT("Nomadic pose updates skip overlaps"), &FRTS_CollisionSetup::SetupNomadicMovementMeshCollision);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSEconomySafetyNetTest, "RTS.Net.PlayerOne.EconomyAndOwnership.SafetyNet",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSEconomySafetyNetTest::RunTest(const FString&)
{
	// Read only the seat routing on the default object. Exercise the timers on independent local copies.
	UPlayerResourceSafetyNetSubsystem* const SafetyNet = GetMutableDefault<UPlayerResourceSafetyNetSubsystem>();
	TestTrue(TEXT("Solo and host state"), &SafetyNet->SeatFor(FRTSMatchSlots::Host) == &SafetyNet->M_Host);
	TestTrue(TEXT("Guest state"), &SafetyNet->SeatFor(FRTSMatchSlots::Guest) == &SafetyNet->M_Guest);
	const FPlayerResourceSafetyNetSettings Settings;
	FPlayerResourceSafetyNetSeat Host;
	FPlayerResourceSafetyNetSeat Guest;
	Host.FallingCrates.AddDefaulted();
	TestEqual(TEXT("Expired payloads do not block recovery"), SafetyNet->CountCrates(Host), 0);
	const float Delay = Settings.ShortfallSeconds;
	constexpr float Start = 0.f;
	TestFalse(TEXT("Solo waits"), Host.HasSustainedShortfall(true, Start, Delay));
	TestTrue(TEXT("Solo threshold"), Host.HasSustainedShortfall(true, Delay, Delay));
	TestTrue(TEXT("First drop"), Host.CanDrop(Delay, Settings));
	Host.LastDropWorldSeconds = Delay;
	TestFalse(TEXT("Host on cooldown"), Host.CanDrop(Delay, Settings));
	TestFalse(TEXT("Guest starts independently"), Guest.HasSustainedShortfall(true, Delay, Delay));
	TestTrue(TEXT("Guest eligible during host cooldown"), Guest.CanDrop(Delay, Settings));
	TestTrue(TEXT("Guest threshold"), Guest.HasSustainedShortfall(true, Delay + Delay, Delay));
	TestFalse(TEXT("Recovered"), Guest.HasSustainedShortfall(false, Delay + Delay, Delay));
	TestFalse(TEXT("Recovery resets timer"), Guest.HasSustainedShortfall(true, Delay + Delay, Delay));
	const float NextDrop = Delay + Settings.MinSecondsBetweenDrops;
	TestTrue(TEXT("Cooldown expires"), Host.CanDrop(NextDrop, Settings));
	Guest.DropCount = Settings.MaxDrops;
	TestFalse(TEXT("Guest cap"), Guest.CanDrop(NextDrop, Settings));
	TestTrue(TEXT("Host cap independent"), Host.CanDrop(NextDrop, Settings));
	return true;
}

namespace RTSEconomyConversionTest
{
	struct FWallet
	{
		int32 Metal = 0;
		int32 Radixite = 0;
		int32 Capacity = 0;

		int32 GetResourceAmount(const ERTSResourceType Resource) const
		{
			return Resource == ERTSResourceType::Resource_Metal ? Metal : Radixite;
		}

		int32 GetResourceStorage(ERTSResourceType) const
		{
			return Capacity;
		}

		bool PayForCosts(const TMap<ERTSResourceType, int32>& Costs)
		{
			const int32 Cost = Costs.FindRef(ERTSResourceType::Resource_Metal);
			if (Cost < 0 || Cost > Metal || Costs.Num() != 1)
			{
				return false;
			}
			Metal -= Cost;
			return true;
		}

		bool RefundCosts(const TMap<ERTSResourceType, int32>& Gains)
		{
			Radixite += Gains.FindRef(ERTSResourceType::Resource_Radixite);
			return Gains.Num() == 1;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSEconomyConversionTest, "RTS.Net.PlayerOne.EconomyAndOwnership.Conversion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSEconomyConversionTest::RunTest(const FString&)
{
	using namespace RTSEconomyAndOwnership;
	constexpr int32 Cost = 5;
	constexpr int32 Gain = 3;
	TMap<ERTSResourceType, int32> Deltas;
	Deltas.Add(ERTSResourceType::Resource_Metal, -Cost);
	Deltas.Add(ERTSResourceType::Resource_Radixite, Gain);
	RTSEconomyConversionTest::FWallet Host;
	Host.Metal = Cost;
	Host.Capacity = Gain;
	RTSEconomyConversionTest::FWallet Guest = Host;
	TestTrue(TEXT("Guest exchange"), ApplyMatchConversion(Guest, Deltas));
	TestEqual(TEXT("Guest paid"), Guest.Metal, 0);
	TestEqual(TEXT("Guest credited"), Guest.Radixite, Gain);
	TestEqual(TEXT("Host unchanged"), Host.Metal, Cost);
	Guest.Radixite = 0;
	TestFalse(TEXT("No credit without payment"), ApplyMatchConversion(Guest, Deltas));
	TestEqual(TEXT("No free output"), Guest.Radixite, 0);
	Host.Radixite = Gain;
	TestFalse(TEXT("Full storage"), ApplyMatchConversion(Host, Deltas));
	TestEqual(TEXT("No input loss"), Host.Metal, Cost);
	Deltas.Add(ERTSResourceType::Resource_Metal, MIN_int32);
	Host.Radixite = 0;
	TestFalse(TEXT("Unrepresentable cost"), ApplyMatchConversion(Host, Deltas));
	return true;
}

#endif
