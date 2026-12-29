// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "UObject/UObjectGlobals.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevour.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevourRubble.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevourStreets.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevourTypes.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathMeshes.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

constexpr EAutomationTestFlags PurpleDeathDevourTestFlags =
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

namespace PurpleDeathDevourTests
{
	using EState = EPurpleDeathVehicleState;
	using ESize = EPurpleDeathVehicleSize;
	constexpr float Exact = 0.001f;

	FPurpleDeathVehicleClock MakeClock(const ESize Size, const EState State)
	{
		FPurpleDeathVehicleClock Clock;
		Clock.Size = Size;
		Clock.SetState(State, 0.f);
		return Clock;
	}

	/** A house 16 m wide, 12 m deep and 15 m high whose pivot stands on its front wall. */
	FPurpleDeathClimb MakeClimb()
	{
		FPurpleDeathClimb Climb;
		Climb.FootZ = 200.f;
		Climb.TopZ = 1700.f;
		Climb.NearCm = 0.f;
		Climb.FarCm = 1200.f;
		return Climb;
	}

	FPurpleDeathDevourNews MakeNews()
	{
		FPurpleDeathDevourNews News;
		for (int32 Index = 0; Index < 10; ++Index)
		{
			FPurpleDeathVehicleEntry& Vehicle = News.Vehicles.AddDefaulted_GetRef();
			Vehicle.Key = uint16(Index + 1);
			Vehicle.Address = 40000000000ull + Index;
			Vehicle.Clock = MakeClock(ESize(Index % 3), EState::Standing);
			FPurpleDeathTakenEntry& Taken = News.Taken.AddDefaulted_GetRef();
			Taken.Key = uint16(100 + Index);
			Taken.Size = ESize::Heavy;
			Taken.Time = 3.f;
			Taken.Location = FVector(100.f * Index, -60000.f, 40.f);
			Taken.Rotation = FRotator(5.f, 120.f, -3.f);
			FPurpleDeathHouseEntry& House = News.Houses.AddDefaulted_GetRef();
			House.Location = FVector(-3000.f, 500.f * Index, 12.f);
			House.Direction = uint8(20 * Index);
			House.ClimbTime = 4.f;
			News.Strains.Add({FVector(1.f, 2.f, 3.f), 9.f});
		}
		return News;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathClockTest, "RTS.PurpleDeath.Devour.VehicleClock", PurpleDeathDevourTestFlags)

bool FPurpleDeathClockTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	const TPair<ESize, float> Sizes[] = {{ESize::Light, 30.f}, {ESize::Medium, 45.f}, {ESize::Heavy, 60.f}};
	for (const TPair<ESize, float>& Size : Sizes)
	{
		const FPurpleDeathVehicleClock Standing = MakeClock(Size.Key, EState::Standing);
		TestTrue(TEXT("not taken a second early"), Standing.GetShare(Size.Value - 1.f) < 1.f);
		TestEqual(TEXT("taken in its time"), Standing.GetShare(Size.Value), 1.f, Exact);
		const FPurpleDeathVehicleClock Driving = MakeClock(Size.Key, EState::Driving);
		TestEqual(TEXT("driving is three times as long"), Driving.GetShare(3.f * Size.Value), 1.f, Exact);
	}
	FPurpleDeathVehicleClock Clock = MakeClock(ESize::Light, EState::Standing);
	Clock.SetState(EState::Free, 15.f);
	TestEqual(TEXT("half full"), Clock.GetShare(15.f), 0.5f, Exact);
	TestEqual(TEXT("runs back twice as fast"), Clock.GetShare(18.75f), 0.25f, Exact);
	TestEqual(TEXT("and ends at nothing"), Clock.GetShare(100.f), 0.f, Exact);
	Clock.SetState(EState::Standing, 100.f);
	TestEqual(TEXT("then starts afresh"), Clock.GetShare(130.f), 1.f, Exact);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathHeldTest, "RTS.PurpleDeath.Devour.CaughtOnce", PurpleDeathDevourTestFlags)

bool FPurpleDeathHeldTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	constexpr float TickSeconds = 0.05f;
	constexpr float LeavesAt = 34.f;
	constexpr float EdgeFrom = 80.f;
	constexpr float EdgeUntil = 100.f;
	FPurpleDeathVehicleClock Clock = MakeClock(ESize::Medium, EState::Standing);
	bool bIsHeld = false;
	int32 NumCaught = 0;
	int32 NumFreed = 0;
	for (float Time = 0.f; Time < 130.f; Time += TickSeconds)
	{
		// Stands, leaves with three quarters on the clock, comes back and then stands on the edge: in and out twice a second.
		const bool bIsOnEdge = Time > EdgeFrom && Time < EdgeUntil;
		const bool bIsOut = bIsOnEdge ? FMath::Fmod(Time, 0.5f) > 0.25f : (Time > LeavesAt && Time < 70.f) || Time >= EdgeUntil;
		const EState State = bIsOut ? EState::Free : EState::Standing;
		if (State != Clock.State)
		{
			Clock.SetState(State, Time);
		}
		const bool bWasHeld = bIsHeld;
		bIsHeld = Clock.GetIsHeld(bWasHeld, Time);
		NumCaught += not bWasHeld && bIsHeld ? 1 : 0;
		NumFreed += bWasHeld && not bIsHeld ? 1 : 0;
	}
	TestEqual(TEXT("caught once for each stay"), NumCaught, 2);
	TestEqual(TEXT("freed once for each stay"), NumFreed, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathWaveringEdgeTest, "RTS.PurpleDeath.Devour.WaveringEdge", PurpleDeathDevourTestFlags)

bool FPurpleDeathWaveringEdgeTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	// As the host looks at each vehicle.
	constexpr float LookSeconds = 0.4f;
	constexpr float WaversFrom = 10.f;
	constexpr float LeavesAt = 30.f;
	constexpr float Step = LookSeconds + Exact;
	FPurpleDeathVehicleClock Clock = MakeClock(ESize::Heavy, EState::Standing);
	FPurpleDeathSteadyState Steady;
	int32 NumChanges = 0;
	bool bIsUnderCover = true;
	for (float Time = LookSeconds; Time < 40.f; Time += LookSeconds)
	{
		// The cover comes and goes with every look, then it is gone.
		bIsUnderCover = Time < WaversFrom || (Time < LeavesAt && not bIsUnderCover);
		NumChanges += Steady.Look(Clock, bIsUnderCover ? EState::Standing : EState::Free, Time) ? 1 : 0;
		if (Time < LeavesAt)
		{
			TestEqual(TEXT("still held on the edge"), int32(Clock.State), int32(EState::Standing));
		}
	}
	TestEqual(TEXT("one change of state, so one row"), NumChanges, 1);
	TestTrue(TEXT("free from the moment it was out"), FMath::Abs(Clock.Since - LeavesAt) <= 2.f * Step);
	const float AtLeaving = Clock.Since / 60.f;
	TestEqual(TEXT("the clock runs back twice as fast from there"), Clock.GetShare(Clock.Since + 6.f), AtLeaving - 0.2f, 0.01f);
	return true;
}

namespace PurpleDeathDevourTests
{
	/** A Panzer IV in the cover, 22 m from the edge, that is ordered out. Turning and speed as measured in a played nest. */
	struct FWayOutTrial
	{
		float ShareAtOrder = 0.f;
		float TurnSeconds = 0.f;
		bool bIsBlocked = false;

		// Filled by Run.
		bool bGotOut = false;
		float SecondsToSpare = 0.f;
		float EndedAfter = 0.f;

		void Run()
		{
			constexpr float LookSeconds = 0.4f;
			constexpr float EdgeCm = 2200.f;
			constexpr float CmPerSecond = 250.f;
			FPurpleDeathVehicleClock Clock = MakeClock(ESize::Medium, EState::Standing);
			FPurpleDeathSteadyState Steady;
			FPurpleDeathWayOut WayOut;
			const float Full = FPurpleDeathVehicleClock::GetStandingSeconds(ESize::Medium);
			const float Order = ShareAtOrder * Full;
			(void)WayOut.Look(false, FVector2D::ZeroVector, Order - LookSeconds);
			for (float Time = Order; Clock.GetShare(Time) < 1.f && not bGotOut; Time += LookSeconds)
			{
				const float RolledCm = bIsBlocked ? 0.f : FMath::Max(Time - Order - TurnSeconds, 0.f) * CmPerSecond;
				const bool bCounts = WayOut.Look(true, FVector2D(RolledCm, 0.f), Time) || RolledCm > 0.f;
				(void)Steady.Look(Clock, bCounts ? EState::Driving : EState::Standing, Time);
				bGotOut = RolledCm >= EdgeCm;
				EndedAfter = Time - Order;
				SecondsToSpare = (1.f - Clock.GetShare(Time)) * Full;
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathWayOutTest, "RTS.PurpleDeath.Devour.WayOut", PurpleDeathDevourTestFlags)

bool FPurpleDeathWayOutTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	// Measured with the slowed turn; at full speed it takes less.
	constexpr float SlowTurnSeconds = 13.6f;
	const auto GetTurnSeconds = [](const float Share)
	{
		return SlowTurnSeconds * PurpleDeathDevour::SlowedSpeed / PurpleDeathDevour::GetTurnSpeed(Share);
	};
	constexpr float JustSlowed = 0.6f;
	FWayOutTrial InTime{JustSlowed, GetTurnSeconds(JustSlowed)};
	InTime.Run();
	TestTrue(TEXT("nose to the nest, ordered at 0.60: gets out"), InTime.bGotOut);
	constexpr float WantedSpare = 5.f;
	TestTrue(TEXT("with time to spare"), InTime.SecondsToSpare >= WantedSpare);
	constexpr float Late = 0.85f;
	FWayOutTrial TooLate{Late, GetTurnSeconds(Late)};
	TooLate.Run();
	TestFalse(TEXT("nose to the nest, ordered at 0.85: lost"), TooLate.bGotOut);

	FWayOutTrial Blocked{JustSlowed, 0.f, true};
	Blocked.Run();
	// 15 s at a third of the pace, the rest at the full one.
	constexpr float Expected = 28.f;
	constexpr float Looks = 1.5f;
	TestFalse(TEXT("a blocked one is taken"), Blocked.bGotOut);
	TestEqual(TEXT("after 15 s of patience and the rest of the clock"), Blocked.EndedAfter, Expected, Looks);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathOrderTrickTest, "RTS.PurpleDeath.Devour.OrdersAloneWinNothing", PurpleDeathDevourTestFlags)

bool FPurpleDeathOrderTrickTest::RunTest(const FString& Parameters)
{
	const FVector2D Here(1000.f, 500.f);
	FPurpleDeathWayOut WayOut;
	TestFalse(TEXT("without an order it stands"), WayOut.Look(false, Here, 0.f));
	TestTrue(TEXT("standing long before the order costs nothing"), WayOut.Look(true, Here, 40.f));
	TestTrue(TEXT("still turning"), WayOut.Look(true, Here, 54.f));
	TestFalse(TEXT("a stop ends it"), WayOut.Look(false, Here, 54.5f));
	TestTrue(TEXT("a new order goes on with what is left"), WayOut.Look(true, Here, 60.f));
	TestFalse(TEXT("and gets no new patience"), WayOut.Look(true, Here, 62.f));
	const FVector2D There = Here + FVector2D(210.f, 0.f);
	TestTrue(TEXT("two metres on it does"), WayOut.Look(true, There, 63.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathLimitTest, "RTS.PurpleDeath.Devour.DamageLimit", PurpleDeathDevourTestFlags)

bool FPurpleDeathLimitTest::RunTest(const FString& Parameters)
{
	constexpr float Max = 1000.f;
	constexpr float Hit = 20.f;
	constexpr bool bDrives = true;
	constexpr bool bStands = false;
	TestEqual(TEXT("a healthy vehicle takes all of it"), PurpleDeathDevour::LimitDamage(Max, Max, Hit, bStands), Hit);
	TestEqual(TEXT("one that stands keeps a last bit"), PurpleDeathDevour::LimitDamage(60.f, Max, Hit, bStands), 10.f);
	TestEqual(TEXT("one that was shot below that gets nothing, and no health back"), PurpleDeathDevour::LimitDamage(30.f, Max, Hit, bStands), 0.f);
	TestEqual(TEXT("one that drives dies as before"), PurpleDeathDevour::LimitDamage(10.f, Max, Hit, bDrives), Hit);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineLimitTest, "RTS.PurpleDeath.Devour.SpineLimit", PurpleDeathDevourTestFlags)

bool FPurpleDeathSpineLimitTest::RunTest(const FString& Parameters)
{
	constexpr float Max = 440.f;
	constexpr float Tusk = 65.f;
	constexpr float LastBit = 22.f;
	FPurpleDeathVehicleClock Clock;
	Clock.Size = EPurpleDeathVehicleSize::Light;
	Clock.SetState(EPurpleDeathVehicleState::Standing, 0.f);
	const float Full = FPurpleDeathVehicleClock::GetStandingSeconds(Clock.Size);
	const auto HitAt = [&](const float Share, const float Health)
	{
		return Health - PurpleDeathDevour::LimitSpineDamage(Health, Max, Tusk, Clock.GetShare(Share * Full));
	};
	TestTrue(TEXT("at 0.59 a spine kills it"), HitAt(0.59f, 40.f) <= 0.f);
	TestEqual(TEXT("at 0.59 a healthy one takes all of it"), HitAt(0.59f, Max), Max - Tusk);
	constexpr float JustSlowed = 0.601f;
	float Health = Max;
	for (int32 Hit = 0; Hit < 20; ++Hit)
	{
		Health = HitAt(JustSlowed, Health);
	}
	TestEqual(TEXT("from 0.60 on twenty spines leave the last bit"), Health, LastBit, 0.01f);
	TestEqual(TEXT("one that was shot below that loses nothing, and gets nothing back"), HitAt(JustSlowed, 10.f), 10.f);
	TestTrue(TEXT("and the clock takes it at its time"), Clock.GetShare(Full) >= 1.f && Clock.GetShare(Full - 1.f) < 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathClimbTest, "RTS.PurpleDeath.Devour.Climb", PurpleDeathDevourTestFlags)

bool FPurpleDeathClimbTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	const FPurpleDeathClimb Climb = MakeClimb();
	const float Start = Climb.GetFrontZ(0.f);
	TestEqual(TEXT("starts at the foot on the near side"), FPurpleDeathClimb::GetHeightAt(Start, Climb.NearCm), Climb.FootZ, Exact);
	TestTrue(TEXT("the far side is still free"), FPurpleDeathClimb::GetHeightAt(Start, Climb.FarCm) < Climb.FootZ);
	const float Later = Climb.GetFrontZ(10.f);
	TestEqual(TEXT("30 cm each second"), Later - Start, 300.f, 0.1f);
	const float Wrap = Climb.GetWrapSeconds();
	AddInfo(FString::Printf(TEXT("a house of 15 m is wrapped after %.0f s"), Wrap));
	TestTrue(TEXT("wrapped in a minute or so"), Wrap > 50.f && Wrap < 100.f);
	const float End = Climb.GetFrontZ(Wrap);
	TestTrue(TEXT("wrapped is over the top on the far side"), FPurpleDeathClimb::GetHeightAt(End, Climb.FarCm) >= Climb.TopZ);
	TestEqual(TEXT("and climbs no further"), Climb.GetFrontZ(Wrap + 500.f), End, Exact);

	FPurpleDeathHouseEntry Coat;
	Coat.ClimbTime = 10.f;
	Coat.StopTime = 30.f;
	TestEqual(TEXT("a dead growth climbs no more"), Coat.GetClimbedSeconds(100.f), 20.f, Exact);
	TestEqual(TEXT("dry in time"), Coat.GetDryness(30.f + PurpleDeathDevour::DrySeconds), 1.f, Exact);
	Coat.StopTime = PurpleDeath::Never;
	TestEqual(TEXT("a living one is wet"), Coat.GetDryness(100.f), 0.f, Exact);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathFurnitureTest, "RTS.PurpleDeath.Devour.Furniture", PurpleDeathDevourTestFlags)

bool FPurpleDeathFurnitureTest::RunTest(const FString& Parameters)
{
	const FString Paris = TEXT("/Game/RTS_Survival/Blueprints/Environment/Paris/");
	const auto GetIsFurniture = [&Paris](const TCHAR* const Name) { return FPurpleDeathDevourStreets::GetIsFurniture(Paris + Name); };
	TestTrue(TEXT("a lamp breaks"), GetIsFurniture(TEXT("Streets/BP_Paris_LampCluster.BP_Paris_LampCluster_C")));
	TestTrue(TEXT("a dead tree breaks"), GetIsFurniture(TEXT("Streets/BP_Paris_TreeDead.BP_Paris_TreeDead_C")));
	TestFalse(TEXT("a metro entrance stays"), GetIsFurniture(TEXT("Streets/BP_Paris_MetroEntrance.BP_Paris_MetroEntrance_C")));
	TestFalse(TEXT("the last station stays"), GetIsFurniture(TEXT("Streets/BP_ParisMetroStation.BP_ParisMetroStation_C")));
	TestFalse(TEXT("a house is no furniture"), GetIsFurniture(TEXT("Haussmann/Blueprints/BP_ParisHaus_L1.BP_ParisHaus_L1_C")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathNewsTest, "RTS.PurpleDeath.Devour.Rows", PurpleDeathDevourTestFlags)

bool FPurpleDeathNewsTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	constexpr float Now = 12.f;
	const FPurpleDeathDevourNews News = MakeNews();
	TArray<uint8> Bytes;
	News.Encode(Bytes, Now);
	FPurpleDeathDevourNews Read;
	TestTrue(TEXT("reads its own row"), FPurpleDeathDevourNews::Decode(Bytes, Now, Read));
	TestEqual(TEXT("all entries"), Read.CountEntries(), News.CountEntries());
	if (Read.CountEntries() != News.CountEntries())
	{
		return false;
	}
	TestTrue(TEXT("address"), Read.Vehicles[3].Address == News.Vehicles[3].Address && Read.Vehicles[3].Key == News.Vehicles[3].Key);
	constexpr float OneStep = 0.001f;
	TestEqual(TEXT("the clock goes on"), Read.Vehicles[3].Clock.GetShare(20.f), News.Vehicles[3].Clock.GetShare(20.f), OneStep);
	TestTrue(TEXT("mound"), Read.Taken[4].Location.Equals(News.Taken[4].Location, 0.1) && Read.Taken[4].Rotation.Equals(News.Taken[4].Rotation, 1.5));
	TestTrue(TEXT("house"), Read.Houses[5].Direction == News.Houses[5].Direction && not Read.Houses[5].GetIsStopped());
	for (int32 Length = 0; Length < Bytes.Num(); ++Length)
	{
		if (FPurpleDeathDevourNews::Decode(MakeArrayView(Bytes.GetData(), Length), Now, Read))
		{
			AddError(FString::Printf(TEXT("a row cut to %d bytes was read"), Length));
		}
	}
	FPurpleDeathDevourNews Rest = News;
	int32 NumEntries = 0;
	int32 LargestRow = 0;
	while (not Rest.GetIsEmpty())
	{
		FPurpleDeathDevourNews Row;
		Row.TakeRowFrom(Rest);
		Row.Encode(Bytes, Now);
		NumEntries += Row.CountEntries();
		LargestRow = FMath::Max(LargestRow, Bytes.Num());
	}
	AddInfo(FString::Printf(TEXT("largest row %d bytes"), LargestRow));
	TestEqual(TEXT("rows carry everything"), NumEntries, News.CountEntries());
	TestTrue(TEXT("no row is too long"), LargestRow <= 1024);
	return true;
}

namespace PurpleDeathDevourTests
{
	const FName Nest(TEXT("Nest_Test"));

	/** A game world with a flat floor and a growth. */
	class FDevourWorld
	{
	public:
		FDevourWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			Growth = World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
			AActor* const Floor = World->SpawnActor<AActor>();
			UBoxComponent* const Slab = NewObject<UBoxComponent>(Floor);
			Floor->SetRootComponent(Slab);
			Slab->SetBoxExtent(FVector(60000.f, 60000.f, 100.f));
			Slab->SetWorldLocation(FVector(0.f, 0.f, -100.f));
			Slab->SetCollisionProfileName(TEXT("BlockAll"));
			Slab->RegisterComponent();
			World->InitializeActorsForPlay(FURL());
			World->SetBegunPlay(true);
		}

		~FDevourWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		void Run(const float Seconds) const
		{
			constexpr float TickSeconds = 0.1f;
			for (float Done = 0.f; Done < Seconds; Done += TickSeconds)
			{
				Growth->Tick(TickSeconds);
			}
		}

		FPurpleDeathDevourNews Read() const
		{
			TArray<uint8> Bytes;
			Growth->GetDevour().Capture(Bytes, Growth->GetGrowthTime());
			FPurpleDeathDevourNews News;
			(void)FPurpleDeathDevourNews::Decode(Bytes, Growth->GetGrowthTime(), News);
			return News;
		}

		UWorld* World = nullptr;
		UPurpleDeathGrowthSubsystem* Growth = nullptr;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathDevourSharedTest, "RTS.PurpleDeath.Devour.HostGuestLate", PurpleDeathDevourTestFlags)

bool FPurpleDeathDevourSharedTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	const FDevourWorld Host;
	const FDevourWorld Guest;
	const FDevourWorld Late;
	Host.Growth->OnHostEvent.AddLambda([&Guest](const TConstArrayView<uint8> Row) { (void)Guest.Growth->ApplyHostEvent(Row); });
	Host.Growth->SetDangerous(true);
	TestTrue(TEXT("nest opens"), Host.Growth->OpenNest(Nest, FVector::ZeroVector, 4000.f, 50.f));
	Host.Run(5.f);
	Guest.Run(5.f);

	FPurpleDeathDevourNews News;
	FPurpleDeathTakenEntry& Taken = News.Taken.AddDefaulted_GetRef();
	Taken.Key = 7;
	Taken.Size = ESize::Medium;
	Taken.Time = Host.Growth->GetGrowthTime();
	Taken.Location = FVector(500.f, 300.f, 0.f);
	Taken.Rotation = FRotator(0.f, 45.f, 0.f);
	TArray<uint8> Row;
	News.Encode(Row, Host.Growth->GetGrowthTime());
	Host.Growth->SendDevourRow(Row);
	Host.Growth->SendDevourRow(Row);
	TestEqual(TEXT("the host keeps one mound"), Host.Read().Taken.Num(), 1);
	TestEqual(TEXT("so does the guest"), Guest.Read().Taken.Num(), 1);
	TestEqual(TEXT("told once"), Guest.Growth->GetDevour().GetStats().NumTaken, 1);
	Host.Run(20.f);
	Guest.Run(20.f);

	TArray<uint8> State;
	Host.Growth->CaptureState(State);
	TestTrue(TEXT("a late guest reads the state"), Late.Growth->ApplyState(State));
	Late.Run(1.f);
	TestTrue(TEXT("and reads it again"), Late.Growth->ApplyState(State));
	const FPurpleDeathDevourNews Known = Late.Read();
	TestTrue(TEXT("same mound at the same place"), Known.Taken.Num() == 1 && Known.Taken[0].Key == Taken.Key &&
	         Known.Taken[0].Size == Taken.Size && Known.Taken[0].Location.Equals(Taken.Location, 1.0));
	TestEqual(TEXT("history makes no noise"), Late.Growth->GetDevour().GetStats().NumTaken, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathPrepareTest, "RTS.PurpleDeath.Devour.PrepareLooks", PurpleDeathDevourTestFlags)

bool FPurpleDeathPrepareTest::RunTest(const FString& Parameters)
{
	for (const FString& Name : FPurpleDeathDevour::GetBodyNames())
	{
		TestNotNull(*Name, FPurpleDeathMeshes::Find(*Name));
	}
	const PurpleDeathDevourTests::FDevourWorld World;
	FPurpleDeathDevour Devour;
	// The loading of the looks may take a while; after that a few hundred steps are plenty for an empty world.
	constexpr int32 MostSteps = 5000;
	int32 Steps = 0;
	while (Steps < MostSteps && Devour.PrepareNextLook(*World.World))
	{
		++Steps;
		FPlatformProcess::Sleep(0.001f);
		(void)ProcessAsyncLoading(true, false, 0.01f);
	}
	TestTrue(TEXT("it comes to an end"), Steps < MostSteps);
	TestFalse(TEXT("and stays there"), Devour.PrepareNextLook(*World.World));
	Devour.Reset();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathLateSinkingTest, "RTS.PurpleDeath.Devour.LateGuestWhileSinking", PurpleDeathDevourTestFlags)

bool FPurpleDeathLateSinkingTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	const FDevourWorld Host;
	const FDevourWorld Late;
	Host.Growth->SetDangerous(true);
	TestTrue(TEXT("nest opens"), Host.Growth->OpenNest(Nest, FVector::ZeroVector, 4000.f, 50.f));
	Host.Run(5.f);
	FPurpleDeathDevourNews News;
	FPurpleDeathTakenEntry& Taken = News.Taken.AddDefaulted_GetRef();
	Taken.Key = 9;
	Taken.Address = 1234567;
	Taken.Time = Host.Growth->GetGrowthTime();
	Taken.Location = FVector(400.f, 0.f, 0.f);
	TArray<uint8> Row;
	News.Encode(Row, Host.Growth->GetGrowthTime());
	Host.Growth->SendDevourRow(Row);
	Host.Run(0.4f * PurpleDeathDevour::SinkSeconds);

	TArray<uint8> State;
	Host.Growth->CaptureState(State);
	TestTrue(TEXT("a late guest reads the state"), Late.Growth->ApplyState(State));
	Late.Run(0.5f);
	const FPurpleDeathDevourNews Known = Late.Read();
	TestEqual(TEXT("it still sees the vehicle sink"), Late.Growth->GetDevour().GetStats().NumTaken, 1);
	TestTrue(TEXT("knows which vehicle"), Known.Taken.Num() == 1 && Known.Taken[0].Address == Taken.Address);
	TestTrue(TEXT("and since when"), Known.Taken.Num() == 1 && FMath::Abs(Known.Taken[0].Time - Taken.Time) < 0.5f);
	TestTrue(TEXT("the next state changes nothing"), Late.Growth->ApplyState(State));
	Late.Run(0.5f);
	TestEqual(TEXT("one vehicle, told once"), Late.Growth->GetDevour().GetStats().NumTaken, 1);
	Host.Run(31.f);
	Late.Run(31.f);
	State.Reset();
	Host.Growth->CaptureState(State);
	TestTrue(TEXT("a state after the end"), Late.Growth->ApplyState(State));
	Late.Run(0.5f);
	TestEqual(TEXT("is history"), Late.Growth->GetDevour().GetStats().NumTaken, 1);
	TestEqual(TEXT("one mound is left"), Late.Read().Taken.Num(), 1);
	return true;
}

/** Opens the ordinary death of a gun for the test below. */
struct FPurpleDeathGunDeath : ATeamWeapon
{
	static void Shoot(ATeamWeapon& Gun) { (Gun.*(&FPurpleDeathGunDeath::UnitDies))(ERTSDeathType::Kinetic); }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathCrewlessGunTest, "RTS.PurpleDeath.Devour.GunWithoutCrew", PurpleDeathDevourTestFlags)

bool FPurpleDeathCrewlessGunTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	const FDevourWorld Host;
	// Never finished: a gun without its blueprint has no parts, and nobody mans it.
	ATeamWeapon* const Swallowed = Host.World->SpawnActorDeferred<ATeamWeapon>(ATeamWeapon::StaticClass(), FTransform::Identity);
	ATeamWeapon* const Shot = Host.World->SpawnActorDeferred<ATeamWeapon>(ATeamWeapon::StaticClass(), FTransform::Identity);
	if (not TestNotNull(TEXT("a gun to swallow"), Swallowed) || not TestNotNull(TEXT("a gun to shoot"), Shot))
	{
		return false;
	}
	int32 NumDeaths = 0;
	Swallowed->OnUnitDies.AddLambda([&NumDeaths] { ++NumDeaths; });
	// One report only: the shot gun still asks for its crew, the swallowed one does not.
	AddExpectedError(TEXT("M_TeamWeaponController"), EAutomationExpectedErrorFlags::Contains, 1);
	RTSFunctionLibrary::PushModalDialogSuppression();
	Swallowed->BeginSwallowed();
	Swallowed->DieSwallowed();
	Swallowed->DieSwallowed();
	FPurpleDeathGunDeath::Shoot(*Shot);
	RTSFunctionLibrary::PopModalDialogSuppression();
	TestEqual(TEXT("it dies once"), NumDeaths, 1);
	TestFalse(TEXT("and is gone"), IsValid(Swallowed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathHouseLookTest, "RTS.PurpleDeath.Devour.HouseLook", PurpleDeathDevourTestFlags)

bool FPurpleDeathHouseLookTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevour;
	TestEqual(TEXT("no weakness while it is climbed"), GetWeakness(-10.f, 0.5f), 0.f);
	TestEqual(TEXT("none when just wrapped"), GetWeakness(1.f, 1.f), 0.f);
	TestEqual(TEXT("grows with the time"), GetWeakness(0.5f * EatHouseSeconds, 1.f), 0.5f, PurpleDeathDevourTests::Exact);
	TestEqual(TEXT("shells help"), GetWeakness(1.f, 0.25f), 0.75f, PurpleDeathDevourTests::Exact);
	TestEqual(TEXT("ends at 1"), GetWeakness(10.f * EatHouseSeconds, 0.1f), 1.f);

	const FString Kit = TEXT("/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/");
	TestTrue(TEXT("a skirt is rubble"), FPurpleDeathDevourRubble::GetIsRubble(Kit + TEXT("Footprints/SM_ParisFoot_F7_Stub8")));
	TestTrue(TEXT("so is a heap"), FPurpleDeathDevourRubble::GetIsRubble(Kit + TEXT("Meshes/SM_ParisHaus_Heap_L")));
	TestTrue(TEXT("and a stone in the street"), FPurpleDeathDevourRubble::GetIsRubble(
		TEXT("/Game/RTS_Survival/Blueprints/Environment/Paris/Streets/Meshes/SM_Paris_Debris_Stone_1")));
	TestTrue(TEXT("and a low wall for soldiers"), FPurpleDeathDevourRubble::GetIsRubble(
		TEXT("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/Meshes/SM_BerlinCover_01_WallRun")));
	TestFalse(TEXT("a house is not"), FPurpleDeathDevourRubble::GetIsRubble(Kit + TEXT("Meshes/SM_ParisHaus_F7_Stub8")));
	constexpr float SkirtCm = 3500.f;
	UPurpleDeathGrowthSettings& Settings = *GetMutableDefault<UPurpleDeathGrowthSettings>();
	const TGuardValue<float> Shorter(Settings.SkirtCoatDistanceCm, SkirtCm);
	TestEqual(TEXT("a skirt has its own distance"), FPurpleDeathDevourRubble::GetCoatDistanceCm(
		Kit + TEXT("Footprints/SM_ParisFoot_F7_Stub8")), SkirtCm);
	TestEqual(TEXT("a heap has that of all others"), FPurpleDeathDevourRubble::GetCoatDistanceCm(
		Kit + TEXT("Meshes/SM_ParisHaus_Heap_L")), Settings.RubbleCoatDistanceCm);
	TestEqual(TEXT("a single piece in the world has the distance of its mesh"), FPurpleDeathDevourRubble::GetCoatDistanceCm(
		*NewObject<UStaticMeshComponent>()), Settings.RubbleCoatDistanceCm);
	TestEqual(TEXT("fallen stones share one component and have none"), FPurpleDeathDevourRubble::GetCoatDistanceCm(
		*NewObject<UInstancedStaticMeshComponent>()), 0.f);
	TestFalse(TEXT("nor is Berlin"), FPurpleDeathDevourRubble::GetIsRubble(TEXT("/Game/Berlin/SM_ParisFoot_F7_Stub8")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathDevourOffTest, "RTS.PurpleDeath.Devour.OffByDefault", PurpleDeathDevourTestFlags)

bool FPurpleDeathDevourOffTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathDevourTests;
	const FDevourWorld Warsaw;
	(void)Warsaw.Growth->OpenNest(Nest, FVector::ZeroVector, 4000.f, 50.f);
	Warsaw.Run(60.f);
	TestFalse(TEXT("not dangerous by itself"), Warsaw.Growth->GetIsDangerous());
	TestTrue(TEXT("climbs and takes nothing"), Warsaw.Read().GetIsEmpty());
	return true;
}

#endif
