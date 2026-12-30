// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Audio/Ambience/RTSHostBoundSpotSubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "IpConnection.h"
#include "IpNetDriver.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinBreakMotion.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallMotion.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionModel.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkLayout.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Game/Net/Resume/RTSFacetReadback.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderDeveloperSettings.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/WeaponTargetingData/WeaponTargetingData.h"
#include "StaticMeshResources.h"
#include "TimerManager.h"

// A small house: three bays of 4 x 3.5 m on the ground (0-2), three above them (3-5), a chimney (6) and old rubble (7).
namespace RuinFallTests
{
	constexpr float TankHit = 210.f;
	constexpr int32 Chimney = 6;
	constexpr int32 Heap = 7;

	/** @brief The squares under a wall, as paris_section_feet.py counts them, all on one carrier. */
	void AddFeet(FRuinSectionRow& Row, const int32 Carrier)
	{
		constexpr double Square = 50.;
		for (int32 X = FMath::FloorToInt32(Row.BoundsMin.X / Square); X * Square < Row.BoundsMax.X; ++X)
		{
			for (int32 Y = FMath::FloorToInt32(Row.BoundsMin.Y / Square); Y * Square < Row.BoundsMax.Y; ++Y)
			{
				++Row.Cells;
				Row.Feet.Emplace((X + 50) * 100 + Y + 50, Carrier);
			}
		}
	}

	void AddWall(TArray<FRuinSectionRow>& Rows, const double Left, const double Bottom, const bool bOnGround)
	{
		FRuinSectionRow& Row = Rows.AddDefaulted_GetRef();
		Row.BoundsMin = FVector(-25., Left, Bottom);
		Row.BoundsMax = FVector(25., Left + 400., Bottom + 350.);
		Row.WallArea = 14.f;
		Row.bOnGround = bOnGround;
		Row.Outward = FVector::ForwardVector;
		if (bOnGround)
		{
			AddFeet(Row, INDEX_NONE);
		}
	}

	void Join(TArray<FRuinSectionRow>& Rows, const int32 A, const int32 B)
	{
		Rows[A].Beside.Add(B);
		Rows[A].BesideArea.Add(1.f);
		Rows[B].Beside.Add(A);
		Rows[B].BesideArea.Add(1.f);
	}

	TArray<FRuinSectionRow> MakeRows()
	{
		TArray<FRuinSectionRow> Rows;
		for (int32 Index = 0; Index < 6; ++Index)
		{
			AddWall(Rows, -600. + 400. * (Index % 3), 350. * (Index / 3), Index < 3);
		}
		for (int32 Upper = 3; Upper < 6; ++Upper)
		{
			Rows[Upper].RestsOn = {Upper - 3};
			Rows[Upper].RestsOnArea = {2.f};
			AddFeet(Rows[Upper], Upper - 3);
		}
		Join(Rows, 0, 1);
		Join(Rows, 1, 2);
		Join(Rows, 3, 4);
		Join(Rows, 4, 5);
		FRuinSectionRow& Stack = Rows.AddDefaulted_GetRef();
		Stack.Kind = ERuinSectionKind::Chimney;
		Stack.BoundsMin = FVector(-30., -40., 700.);
		Stack.BoundsMax = FVector(30., 40., 900.);
		Stack.WallArea = 1.6f;
		Stack.RestsOn = {4};
		Stack.RestsOnArea = {.4f};
		AddFeet(Stack, 4);
		FRuinSectionRow& Rubble = Rows.AddDefaulted_GetRef();
		Rubble.Kind = ERuinSectionKind::Heap;
		Rubble.BoundsMin = FVector(-300., -600., 0.);
		Rubble.BoundsMax = FVector(-30., 600., 120.);
		return Rows;
	}

	/** @return Falls until nothing is without support, in the order they come down. */
	TArray<int32> Settle(FRuinSectionModel& Model)
	{
		TArray<int32> Order;
		TArray<int32> Loose = Model.GetUnsupported();
		while (not Loose.IsEmpty())
		{
			for (const int32 Section : Loose)
			{
				Model.SetFallen(Section);
				Order.Add(Section);
			}
			Loose = Model.GetUnsupported();
		}
		return Order;
	}

	FRuinFall MakeFall(const int32 Section, const ERuinFallMode Mode)
	{
		FRuinFall Fall;
		Fall.Section = Section;
		Fall.Mode = Mode;
		return Fall;
	}

	/** Houses in a game world without assets; the sections have no meshes, everything else is real. */
	class FHouseWorld
	{
	public:
		FHouseWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->SetBegunPlay(true);
			Falls = World->GetSubsystem<URuinFallSubsystem>();
			Set = NewObject<URuinSectionSet>(World);
			Set->Sections = MakeRows();
			Settings = NewObject<URuinFallSettings>(World);
			// The tests count in plain damage, whatever strength the game has.
			Settings->ShellFactor = 1.f;
		}

		~FHouseWorld()
		{
			if (Driver != nullptr)
			{
				--FRTSPlayerStates::NetworkWorlds;
				World->SetNetDriver(nullptr);
				Driver->ServerConnection = nullptr;
			}
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		/** @brief From now on this world belongs to a guest. */
		void MakeGuest()
		{
			Driver = NewObject<UIpNetDriver>();
			Driver->ServerConnection = NewObject<UIpConnection>(Driver);
			World->SetNetDriver(Driver);
			// A real match registers here (RTSMatchRegistration.cpp); without it no actor takes itself for a guest's.
			++FRTSPlayerStates::NetworkWorlds;
		}

		/** @brief Hole component as the Paris houses have it: no grid, the house ends by itself. */
		void AddHoles(ADestructableEnvActor& House, UStaticMeshComponent& Mesh) const
		{
			if (Walls == nullptr)
			{
				// The cube reaches from -50 to 50; the holes only ask for the bounds.
				Walls = DuplicateObject<UStaticMesh>(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), GetTransientPackage());
				Walls->SetPositiveBoundsExtension(FVector(-25., 550., 850.));
				Walls->SetNegativeBoundsExtension(FVector(-25., 550., -50.));
				Walls->CalculateExtendedBounds();
			}
			Mesh.SetStaticMesh(Walls);
			Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
			UWallHoleDamageComponent* const Holes = NewObject<UWallHoleDamageComponent>(&House);
			UClass* const Class = UWallHoleDamageComponent::StaticClass();
			FindFProperty<FStructProperty>(Class, TEXT("GridSettings"))->ContainerPtrToValuePtr<FWallHoleGridSettings>(Holes)->GridAxis = EWallHoleGridAxis::NoGrid;
			FindFProperty<FStructProperty>(Class, TEXT("CollapseSettings"))->ContainerPtrToValuePtr<FWallChunkCollapseSettings>(Holes)->bCollapseIntoChunksOnDeath = false;
			Holes->RegisterComponent();
		}

		URuinSectionComponent* AddHouse(const FVector& Place, const bool bWithHoles = false, const double Yaw = 0.) const
		{
			ADestructableEnvActor* const House = World->SpawnActor<ADestructableEnvActor>();
			UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>(House, TEXT("StaticMesh"));
			Mesh->SetMobility(EComponentMobility::Movable);
			if (House->GetRootComponent() == nullptr)
			{
				House->SetRootComponent(Mesh);
			}
			else
			{
				Mesh->SetupAttachment(House->GetRootComponent());
			}
			Mesh->RegisterComponent();
			House->SetActorLocationAndRotation(Place, FRotator(0., Yaw, 0.));
			if (bWithHoles)
			{
				AddHoles(*House, *Mesh);
			}
			URuinSectionComponent* const Sections = NewObject<URuinSectionComponent>(House);
			Sections->SectionSet = Set;
			Sections->Settings = Settings;
			Sections->RegisterComponent();
			return Sections;
		}

		void Run(const float Seconds) const
		{
			constexpr float StepSeconds = 0.05f;
			for (float Time = 0.f; Time < Seconds; Time += StepSeconds)
			{
				++GFrameCounter;
				World->GetTimerManager().Tick(StepSeconds);
				if (Falls->IsTickable())
				{
					Falls->Tick(StepSeconds);
				}
			}
		}

		UWorld* World = nullptr;
		URuinFallSubsystem* Falls = nullptr;
		URuinSectionSet* Set = nullptr;
		URuinFallSettings* Settings = nullptr;
		UIpNetDriver* Driver = nullptr;

	private:
		mutable UStaticMesh* Walls = nullptr;
	};

	void Shoot(URuinSectionComponent& House, const FVector& LocalPlace, const float Damage)
	{
		FHitResult Hit;
		Hit.ImpactPoint = House.GetHouseTransform().TransformPosition(LocalPlace);
		Hit.Location = Hit.ImpactPoint;
		const FPointDamageEvent Event(Damage, Hit, -FVector::ForwardVector, nullptr);
		House.HostTakeDamage(Damage, Damage, Event, nullptr);
	}

	/** @return The standing wall that an aim point 2 m behind it, seen from outside, belongs to. */
	int32 FindAimedWall(const URuinSectionComponent& House, const FVector& Aim)
	{
		constexpr double Behind = 200.;
		const FVector Local = House.GetHouseTransform().InverseTransformPosition(Aim);
		for (int32 Section = 0; Section < House.GetModel().Num(); ++Section)
		{
			const FRuinSectionRow& Row = House.GetRow(Section);
			if (House.GetModel().GetIsWallStanding(Section)
				&& Row.GetBounds().ExpandBy(1.).IsInside(Local + Row.Outward.GetSafeNormal2D() * Behind))
			{
				return Section;
			}
		}
		return INDEX_NONE;
	}

	/** What the guest check compares, facet by facet (FRTSResumeStream::ObserveRecord). */
	const TPair<ERTSNetFacet, const TCHAR*> Facets[] =
	{
		{ERTSNetFacet::Dead, TEXT("dead")}, {ERTSNetFacet::Holes, TEXT("holes")},
		{ERTSNetFacet::MoreHoles, TEXT("more holes")}, {ERTSNetFacet::ChunkMask, TEXT("sections")}
	};
	using FRows = TMap<ERTSNetFacet, TArray<uint8>>;

	/** @return Every byte that differs, not only the first; empty when both are the same. */
	FString ListDifferences(const TArray<uint8>& Host, const TArray<uint8>& Guest)
	{
		FString Text = Host.Num() == Guest.Num() ? FString() : FString::Printf(TEXT("%d bytes against %d "), Host.Num(), Guest.Num());
		for (int32 Index = 0; Index < FMath::Min(Host.Num(), Guest.Num()); ++Index)
		{
			Text += Host[Index] == Guest[Index] ? FString() : FString::Printf(TEXT("[%d] %d/%d "), Index, Host[Index], Guest[Index]);
		}
		return Text;
	}

	/** One house of the host with the same house of a guest who is there all the time; others come back and go through the check. */
	class FHouseOnBothSides
	{
	public:
		FHouseOnBothSides(FAutomationTestBase& InTest, const FHouseWorld& InTown, const FHouseWorld& InAway, const FVector& InPlace, const double InYaw)
			: Test(InTest), Town(InTown), Away(InAway), Place(InPlace), Yaw(InYaw)
		{
			constexpr bool bWithHoles = true;
			House = InTown.AddHouse(Place, bWithHoles, Yaw);
			Live = InAway.AddHouse(Place, bWithHoles, Yaw);
			House->SetReceiverForTest([this](const TArray<uint8>& State, const TArray<uint8>& Delta) { Receive(State, Delta); });
		}

		~FHouseOnBothSides()
		{
			House->SetReceiverForTest(nullptr);
		}

		/** @brief All groups for the guest who was there and for two who come back, with the records in either order. */
		void Check(const FString& When)
		{
			// On a slow machine a break may wait for the next frame.
			Away.Falls->ApplyWaitingBreaks(*Live);
			FRows Rows = ReadHost();
			Compare(When + TEXT(", record of the host"), ERTSNetFacet::ChunkMask, TEXT("sections"), Rows[ERTSNetFacet::ChunkMask], LastState);
			TArray<uint8> Seen;
			Test.TestTrue(TEXT("readable"), FRTSFacetReadback::Read(*Live->GetOwner(), ERTSNetFacet::ChunkMask, Seen));
			Compare(When + TEXT(", guest who was there"), ERTSNetFacet::ChunkMask, TEXT("sections"), Rows[ERTSNetFacet::ChunkMask], Seen);
			for (const bool bSectionsFirst : {false, true})
			{
				CheckReturn(When + (bSectionsFirst ? TEXT(", returns, sections first") : TEXT(", returns, sections last")), Rows, bSectionsFirst);
			}
		}

		URuinSectionComponent* House = nullptr;

	private:
		void Receive(const TArray<uint8>& State, const TArray<uint8>& Delta)
		{
			if (LastState.IsEmpty())
			{
				// The holes of the whole house went out before; from here on they do not change any more.
				(void)FRTSFacetReadback::Read(*House->GetOwner(), ERTSNetFacet::Holes, HolesBefore);
				Install(*Live, ERTSNetFacet::Holes, HolesBefore);
			}
			LastState = State;
			constexpr bool bDelta = true;
			constexpr bool bEffects = true;
			Live->NetCopy_ApplyBreak(Delta, bDelta, bEffects);
		}

		FRows ReadHost() const
		{
			FRows Rows;
			for (const auto& Facet : Facets)
			{
				(void)FRTSFacetReadback::Read(*House->GetOwner(), Facet.Key, Rows.Add(Facet.Key));
			}
			// This world has no network, so the death left no record: as NetNoteDeath writes it.
			const bool bIsDead = not CastChecked<ADestructableEnvActor>(House->GetOwner())->IsUnitAlive();
			Rows[ERTSNetFacet::Dead] = bIsDead ? TArray<uint8>{1, 77} : TArray<uint8>();
			Rows[ERTSNetFacet::Holes] = LastState.IsEmpty() ? Rows[ERTSNetFacet::Holes] : HolesBefore;
			return Rows;
		}

		static void Install(URuinSectionComponent& Guest, const ERTSNetFacet Facet, const TArray<uint8>& Row)
		{
			constexpr bool bDelta = false;
			constexpr bool bEffects = false;
			if (Facet == ERTSNetFacet::Dead)
			{
				CastChecked<ADestructableEnvActor>(Guest.GetOwner())->NetCopy_ApplyDead(Row);
				return;
			}
			if (Facet == ERTSNetFacet::ChunkMask)
			{
				Guest.NetCopy_ApplyBreak(Row, bDelta, bEffects);
				return;
			}
			Guest.GetHoleComponent()->NetCopy_ApplyHoles(Row, bDelta, bEffects, Facet == ERTSNetFacet::MoreHoles);
		}

		/** @return The rows after the real messages: written as the host does, read as the guest does. */
		FRows SendOverTheLine(const FRows& Rows) const
		{
			FRTSNetHostWorldRecords Host;
			for (const TPair<ERTSNetFacet, TArray<uint8>>& Row : Rows)
			{
				if (Row.Value.IsEmpty())
				{
					continue;
				}
				FRTSNetWorldRecord Record;
				Record.Kind = ERTSNetWorldRecordKind::ObjectState;
				Record.Address = FRTSNetAddress{7, ERTSNetAddressKind::Map}.Key();
				Record.Facet = uint8(Row.Key);
				Record.Version = 1;
				Record.Body = Row.Value;
				Host.AddObjectState(Record);
			}
			FRows Arrived;
			TArray<uint8> Message;
			while (Host.GetHasUnsent() && Host.BuildMessage(Message))
			{
				TArray<FRTSNetWorldRecord> Records;
				Test.TestTrue(TEXT("the message is readable"), FRTSNetWorldRecordWire::TryRead(Message.GetData(), Message.Num(), Records));
				for (const FRTSNetWorldRecord& Record : Records)
				{
					Arrived.Add(ERTSNetFacet(Record.Facet), Record.Body);
				}
			}
			return Arrived;
		}

		void CheckReturn(const FString& When, const FRows& Rows, const bool bSectionsFirst) const
		{
			constexpr bool bWithHoles = true;
			URuinSectionComponent* const Guest = Away.AddHouse(Place, bWithHoles, Yaw);
			const FRows Arrived = SendOverTheLine(Rows);
			TArray<ERTSNetFacet> Order = {ERTSNetFacet::Dead, ERTSNetFacet::Holes, ERTSNetFacet::MoreHoles};
			Order.Insert(ERTSNetFacet::ChunkMask, bSectionsFirst ? 0 : Order.Num());
			for (const ERTSNetFacet Facet : Order)
			{
				if (const TArray<uint8>* const Row = Arrived.Find(Facet))
				{
					Install(*Guest, Facet, *Row);
				}
			}
			for (const auto& Facet : Facets)
			{
				TArray<uint8> Seen;
				const bool bIsReadable = FRTSFacetReadback::Read(*Guest->GetOwner(), Facet.Key, Seen);
				Test.TestEqual(When + TEXT(": readable, ") + Facet.Value, bIsReadable, Facet.Key != ERTSNetFacet::Dead || not Rows[Facet.Key].IsEmpty());
				Compare(When, Facet.Key, Facet.Value, Rows[Facet.Key], Seen);
			}
			for (int32 Section = 0; Section < House->GetModel().Num(); ++Section)
			{
				Test.TestEqual(When + TEXT(": same walls stand"), Guest->GetModel().GetIsWallStanding(Section), House->GetModel().GetIsWallStanding(Section));
			}
			Test.TestEqual(When + TEXT(": as many holes"), Guest->GetHoleCount(), House->GetHoleCount());
			CompareBodies(When, *Guest->GetOwner());
			Guest->GetOwner()->Destroy();
		}

		/** @brief What the records do not say: a house can have the right bytes and still be hidden or without its blockers. */
		void CompareBodies(const FString& When, const AActor& Guest) const
		{
			const AActor& Host = *House->GetOwner();
			Test.TestEqual(When + TEXT(": hidden"), Guest.IsHidden(), Host.IsHidden());
			Test.TestEqual(When + TEXT(": collision"), Guest.GetActorEnableCollision(), Host.GetActorEnableCollision());
			if (Town.Falls->GetActiveFalls() > 0)
			{
				// Pieces in the air belong to the host only.
				return;
			}
			Test.TestEqual(When + TEXT(": bodies and navigation"), DescribeBodies(Guest), DescribeBodies(Host));
		}

		/** @return Every part that blocks something or shapes the navigation, with its place, in a fixed order. */
		static FString DescribeBodies(const AActor& Owner)
		{
			TArray<FString> Lines;
			TInlineComponentArray<UPrimitiveComponent*> Parts(&Owner);
			for (const UPrimitiveComponent* const Part : Parts)
			{
				if (Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision && not Part->CanEverAffectNavigation())
				{
					continue;
				}
				Lines.Add(FString::Printf(TEXT("%s collision=%d navigation=%d at=%s"), *Part->GetClass()->GetName(), int32(Part->GetCollisionEnabled()),
				                          Part->CanEverAffectNavigation(), *Part->GetRelativeLocation().ToCompactString()));
			}
			Lines.Sort();
			return FString::Join(Lines, TEXT("; "));
		}

		void Compare(const FString& When, const ERTSNetFacet Facet, const TCHAR* const Name, const TArray<uint8>& Host, const TArray<uint8>& Guest) const
		{
			const FString Differences = ListDifferences(Host, Guest);
			if (not Differences.IsEmpty())
			{
				Test.AddError(FString::Printf(TEXT("%s: facet %d (%s) differs, host/guest: %s"), *When, int32(Facet), Name, *Differences));
			}
		}

		FAutomationTestBase& Test;
		const FHouseWorld& Town;
		const FHouseWorld& Away;
		FVector Place;
		double Yaw = 0.;
		URuinSectionComponent* Live = nullptr;
		TArray<uint8> LastState;
		TArray<uint8> HolesBefore;
	};

	/** @return Walls for which a hole counts with its own numbers and not with those that are sent, or the other way round. */
	int32 CountEdgeCases(const URuinSectionComponent& House, const FRuinHole& Hole)
	{
		const FRuinHole Sent = Hole.GetRounded();
		int32 Count = 0;
		for (int32 Section = 0; Section < House.GetModel().Num(); ++Section)
		{
			const FBox Bounds = House.GetRow(Section).GetBounds();
			const bool bBefore = Bounds.ComputeSquaredDistanceToPoint(Hole.Centre) < FMath::Square(Hole.Radius);
			const bool bAfter = Bounds.ComputeSquaredDistanceToPoint(Sent.Centre) < FMath::Square(Sent.Radius);
			Count += House.GetModel().GetIsWallStanding(Section) && bBefore != bAfter ? 1 : 0;
		}
		return Count;
	}
}

#define RUIN_FALL_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "RTS.RuinFall." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

RUIN_FALL_TEST(FRuinFallDamageTest, "Damage")
bool FRuinFallDamageTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const TArray<FRuinSectionRow> Rows = MakeRows();
	FRuinSectionModel Model;
	Model.Init(Rows, FRuinSectionRules());
	TestTrue(TEXT("the heap has no health"), Model.GetMaxHealth(Heap) == 0.f);
	int32 Hits = 0;
	while (Model.GetBroken().IsEmpty() && Hits < 20)
	{
		Model.ApplyHit(4, 500.f, TankHit, 0.15f);
		++Hits;
	}
	TestTrue(FString::Printf(TEXT("a bay needs 3 to 5 tank hits, took %d"), Hits), Hits >= 3 && Hits <= 5);
	TestTrue(TEXT("neighbours feel a little"), Model.GetHealth(3) < Model.GetMaxHealth(3) && Model.GetHealth(3) > 0.8f * Model.GetMaxHealth(3));
	TestEqual(TEXT("nobody else"), Model.GetHealth(0), Model.GetMaxHealth(0));

	FRuinSectionModel Foot;
	Foot.Init(Rows, FRuinSectionRules());
	Foot.ApplyHit(0, 50.f, 100.f, 0.f);
	Foot.ApplyHit(2, 300.f, 100.f, 0.f);
	TestTrue(TEXT("a hit at the foot counts more"), Foot.GetHealth(0) < Foot.GetHealth(2));
	return true;
}

RUIN_FALL_TEST(FRuinFallSupportTest, "Support")
bool FRuinFallSupportTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const TArray<FRuinSectionRow> Rows = MakeRows();
	FRuinSectionModel Model;
	Model.Init(Rows, FRuinSectionRules());
	TestTrue(TEXT("a whole house rests"), Model.GetUnsupported().IsEmpty());
	Model.SetFallen(1);
	const TArray<int32> Order = Settle(Model);
	TestEqual(TEXT("bay above, then chimney"), Order, TArray<int32>({4, Chimney}));
	TestTrue(TEXT("the bays beside it stand"), Model.GetIsStanding(3) && Model.GetIsStanding(5));
	Model.SetFallen(0);
	Model.SetFallen(2);
	Settle(Model);
	TestFalse(TEXT("nothing floats"), Model.GetHasStandingWall());
	TestTrue(TEXT("old rubble is no wall"), Model.GetIsStanding(Heap));
	TestEqual(TEXT("share"), Model.GetStandingShare(), 0.f);
	return true;
}

// A wall over two bays: the seam under it may be anywhere.
RUIN_FALL_TEST(FRuinFallOverhangTest, "Overhang")
bool FRuinFallOverhangTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	struct FCase
	{
		double Left;
		double Width;
		bool bFalls;
		const TCHAR* What;
	};
	// Bay 0 falls: it reaches from -600 to -200. Neighbouring squares count, so half a metre is forgiven.
	for (const FCase& Case : {FCase{-600., 500., true, TEXT("four fifths over the air")}, FCase{-400., 600., false, TEXT("one third over the air")},
	                          FCase{-600., 1000., true, TEXT("less than half, but four metres of it")}, FCase{-600., 150., true, TEXT("nothing below, nothing beside")}})
	{
		TArray<FRuinSectionRow> Rows = MakeRows();
		Rows.SetNum(3);
		AddWall(Rows, Case.Left, 350., false);
		FRuinSectionRow& Upper = Rows.Last();
		Upper.BoundsMax.Y = Case.Left + Case.Width;
		AddFeet(Upper, 0);
		for (FIntPoint& Foot : Upper.Feet)
		{
			const int32 Bay = (Foot.X % 100 - 50) * 50 >= 200 ? 2 : (Foot.X % 100 - 50) * 50 >= -200 ? 1 : 0;
			Foot.Y = Bay;
			Upper.RestsOn.AddUnique(Bay);
		}
		FRuinSectionModel Model;
		Model.Init(Rows, FRuinSectionRules());
		TestTrue(TEXT("rests while all stands"), Model.GetUnsupported().IsEmpty());
		Model.SetFallen(0);
		TestEqual(Case.What, Model.GetUnsupported().Contains(3), Case.bFalls);
		if (Case.bFalls && Case.Width > 200.)
		{
			TestTrue(TEXT("the open side is where bay 0 stood"), Model.GetOpenSide(3).Y < -0.9);
		}
	}
	return true;
}

namespace RuinFallTests
{
	/** @return Every section set the Paris houses use. */
	TArray<URuinSectionSet*> LoadSets()
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		const FString Folder = TEXT("/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Sections");
		Registry.ScanPathsSynchronous({Folder}, true);
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(*Folder), Assets);
		TArray<URuinSectionSet*> Sets;
		for (const FAssetData& Asset : Assets)
		{
			if (URuinSectionSet* const Set = Cast<URuinSectionSet>(Asset.GetAsset()))
			{
				Sets.Add(Set);
			}
		}
		return Sets;
	}

	/** @return The corners of the visible mesh. */
	TArray<FVector> GetMeshPoints(const UStaticMesh& Mesh)
	{
		TArray<FVector> Points;
		const FStaticMeshRenderData* const Data = Mesh.GetRenderData();
		if (Data == nullptr || Data->LODResources.IsEmpty())
		{
			return Points;
		}
		const FPositionVertexBuffer& Corners = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
		for (uint32 Index = 0; Index < Corners.GetNumVertices(); ++Index)
		{
			Points.Add(FVector(Corners.VertexPosition(Index)));
		}
		return Points;
	}

	/** @return True when any other section is so near, by its corners or by its wall points, that the place could belong to it. */
	bool GetHasOtherWallNear(const URuinSectionSet& Set, const TArray<TArray<FVector>>& Walls, const int32 Own, const FVector& Place, const double Near)
	{
		for (int32 Section = 0; Section < Walls.Num(); ++Section)
		{
			const bool bNear = Section != Own && (Set.Sections[Section].GetSquaredWallDistance(Place) < Near * Near
				|| Walls[Section].ContainsByPredicate([&Place, Near](const FVector& Corner) { return FVector::DistSquared(Corner, Place) < Near * Near; }));
			if (bNear)
			{
				return true;
			}
		}
		return false;
	}

	/** @brief Counts without the model's own bookkeeping: squares whose carrier has fallen. */
	bool GetHangsInTheAir(const FRuinSectionModel& Model, const FRuinSectionRow& Row)
	{
		TSet<int32> All;
		TSet<int32> Carried;
		for (const FIntPoint& Foot : Row.Feet)
		{
			All.Add(Foot.X);
			if (Foot.Y == INDEX_NONE || Model.GetIsStanding(Foot.Y))
			{
				Carried.Add(Foot.X);
			}
		}
		const FVector Size = Row.GetBounds().GetSize();
		const double Lost = All.IsEmpty() ? 0. : FMath::Max(Size.X, Size.Y) * (All.Num() - Carried.Num()) / FMath::Max(1, Row.Cells);
		return Lost > 300. || (Lost > 150. && Carried.Num() * 2 < All.Num() * 0.9);
	}

	int32 CountHanging(const FRuinSectionModel& Model, const TArray<FRuinSectionRow>& Rows)
	{
		int32 Hanging = 0;
		for (int32 Section = 0; Section < Rows.Num(); ++Section)
		{
			Hanging += Model.GetIsWallStanding(Section) && GetHangsInTheAir(Model, Rows[Section]) ? 1 : 0;
		}
		return Hanging;
	}

	/** @return Walls left hanging after one fall, or after two in any order. */
	int32 TryAllPairs(const TArray<FRuinSectionRow>& Rows)
	{
		int32 Hanging = 0;
		for (int32 First = 0; First < Rows.Num(); ++First)
		{
			for (int32 Second = 0; Second < Rows.Num(); ++Second)
			{
				FRuinSectionModel Model;
				Model.Init(Rows, FRuinSectionRules());
				for (const int32 Section : {First, Second})
				{
					if (Model.GetIsWallStanding(Section))
					{
						Model.SetFallen(Section);
						Settle(Model);
					}
				}
				Hanging += CountHanging(Model, Rows);
			}
		}
		return Hanging;
	}
}

// The cuts of every house piece as they are in the game.
RUIN_FALL_TEST(FRuinFallAllHousesTest, "AllHouses")
bool FRuinFallAllHousesTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const TArray<URuinSectionSet*> Sets = LoadSets();
	TestTrue(TEXT("section sets found"), Sets.Num() >= 5);
	bool bSawFilmedHouse = false;
	for (const URuinSectionSet* const Set : Sets)
	{
		FRuinSectionModel Model;
		Model.Init(Set->Sections, FRuinSectionRules());
		TestTrue(Set->GetName() + TEXT(": knows what it stands on"), Set->Sections.ContainsByPredicate([](const FRuinSectionRow& Row) { return Row.Cells > 0; }));
		TestEqual(Set->GetName() + TEXT(": nothing hangs while it is whole"), CountHanging(Model, Set->Sections), 0);
		TestEqual(Set->GetName() + TEXT(": nothing hangs after any two falls"), TryAllPairs(Set->Sections), 0);
		if (Set->GetName() != TEXT("DA_ParisSections_F3_Facade20b"))
		{
			continue;
		}
		// The first film: with the shop front (1) and the wall over it (7) down, the wall with the balcony (10) hung in the air.
		bSawFilmedHouse = true;
		Model.SetFallen(1);
		Model.SetFallen(7);
		TestEqual(TEXT("the wall with the balcony comes down"), Settle(Model), TArray<int32>({10}));
	}
	TestTrue(TEXT("the filmed house is among them"), bSawFilmedHouse);
	return true;
}

/** Counts what the shells of one gun do that stands on one side of a house. */
struct FRuinAimCount
{
	int32 Shells = 0;
	// Shells whose straight line to the aim point and beyond meets no wall.
	int32 InAir = 0;
	// Arcing shells that burst before they met a wall.
	int32 Missed = 0;
	bool bIsDown = false;
};

/** @return The first place where the line meets something of the house that stands. */
TOptional<FVector> FindWallOnLine(const URuinSectionComponent& House, const FVector& From, const FVector& To)
{
	TArray<UStaticMeshComponent*> Walls;
	House.GetVisibleMeshes(Walls);
	TOptional<FVector> Struck;
	double Nearest = TNumericLimits<double>::Max();
	for (UStaticMeshComponent* const Mesh : Walls)
	{
		FHitResult Hit;
		if (Mesh->LineTraceComponent(Hit, From, To, FCollisionQueryParams()) && Hit.Distance < Nearest)
		{
			Nearest = Hit.Distance;
			Struck = Hit.ImpactPoint;
		}
	}
	return Struck;
}

/** @brief One order of a Panzer IV F1: its shells come down at 33 degrees and burst up to 1.9 m beside the aim point. */
FRuinAimCount ShootFromOneSide(const RuinFallTests::FHouseWorld& Town, URuinSectionComponent& House, const FVector& Gun, FRandomStream& Random)
{
	// What a hit of its gun leaves after the reduction of the houses.
	constexpr float ArcingHit = 167.f;
	constexpr double Spread = 192.;
	constexpr double LastWay = 600.;
	constexpr double LastDrop = 390.;
	constexpr double Beyond = 300.;
	constexpr int32 MostShells = 250;
	FRuinAimCount Count;
	TArray<FVector> Points;
	for (; Count.Shells < MostShells && House.GetAimPointsFrom(&Gun, Points); ++Count.Shells)
	{
		const FVector Aim = House.GetOwner()->GetActorTransform().TransformPosition(Points[0]);
		Count.InAir += FindWallOnLine(House, Gun, Aim + (Aim - Gun).GetSafeNormal() * Beyond).IsSet() ? 0 : 1;
		const FVector Burst = Aim + FVector(Random.FRandRange(-Spread, Spread), Random.FRandRange(-Spread, Spread), 0.);
		const FVector From = Burst - (Burst - Gun).GetSafeNormal2D() * LastWay + FVector(0., 0., LastDrop);
		const TOptional<FVector> Struck = FindWallOnLine(House, From, Burst);
		if (not Struck.IsSet())
		{
			++Count.Missed;
			continue;
		}
		RuinFallTests::Shoot(House, House.GetHouseTransform().InverseTransformPosition(*Struck), ArcingHit);
		Town.Run(1.5f);
	}
	Count.bIsDown = not House.GetModel().GetHasStandingWall();
	return Count;
}

namespace RuinFallTests
{
	/** One house of a real set with things hung on it by tag, as on the map. */
	class FHungHouse
	{
	public:
		FHungHouse(URuinSectionSet& Set, const TArray<FVector>& Places, const bool bIsGuest)
		{
			Town.Set = &Set;
			if (bIsGuest)
			{
				Town.MakeGuest();
			}
			House = Town.AddHouse(FVector(211.4, -90.7, 33.3), false, 31.9);
			// GetSectionAt looks the house up by the name of its class; set after AddHouse, or the house gets its sections twice.
			URuinFallCatalog* const Catalog = NewObject<URuinFallCatalog>(Town.World);
			Catalog->Settings = Town.Settings;
			Catalog->Pieces.Add(House->GetOwner()->GetClass()->GetFName()).Sets.Add(&Set);
			Town.Falls->SetCatalogForTest(*Catalog);
			House->GetOwner()->Tags.Add(TEXT("SpotHost_Test"));
			for (const FVector& Place : Places)
			{
				AActor* const Thing = Town.World->SpawnActor<AActor>();
				USceneComponent* const Root = NewObject<USceneComponent>(Thing);
				Thing->SetRootComponent(Root);
				Root->RegisterComponent();
				Thing->SetActorLocation(House->GetHouseTransform().TransformPosition(Place));
				Thing->Tags.Add(TEXT("SpotOf_Test"));
				Things.Add(Thing);
			}
		}

		/** @return Per thing the section that fires and other systems get for it. */
		TArray<int32> AskSections() const
		{
			TArray<int32> Sections;
			for (const TWeakObjectPtr<AActor>& Thing : Things)
			{
				Sections.Add(Town.Falls->GetSectionAt(*House->GetOwner(), Thing->GetActorLocation()));
			}
			return Sections;
		}

		/** @return Per thing the section it really was hung on. */
		TArray<int32> GetHungSections() const
		{
			TArray<int32> Sections;
			for (const TWeakObjectPtr<AActor>& Thing : Things)
			{
				Sections.Add(House->GetHangerSectionForTest(Thing));
			}
			return Sections;
		}

		/** @return One letter per thing: is it there or gone. */
		FString ListThings() const
		{
			FString Text;
			for (const TWeakObjectPtr<AActor>& Thing : Things)
			{
				Text += Thing.IsValid() ? TEXT("+") : TEXT("-");
			}
			return Text;
		}

		FHouseWorld Town;
		URuinSectionComponent* House = nullptr;

	private:
		TArray<TWeakObjectPtr<AActor>> Things;
	};

	/** @brief Wears down one wall and waits until nothing falls any more and all that hung there is gone. */
	void FellOneWall(const FHungHouse& Host, const FHungHouse& Guest, const FVector& LocalPlace)
	{
		constexpr float AllHealth = 1.e8f;
		constexpr float QuietSeconds = 12.f;
		(void)Host.House->HostWearDown(Host.House->GetHouseTransform().TransformPosition(LocalPlace), 0.f, AllHealth);
		TArray<uint8> Before;
		do
		{
			Before = Host.House->NetPackState();
			Host.Town.Run(QuietSeconds);
			Guest.Town.Run(QuietSeconds);
		}
		while (Before != Host.House->NetPackState());
	}

	/** @return Places on, in and beside the house, also where two walls are equally near. */
	TArray<FVector> PickPlaces(const FBox& Bounds, FRandomStream& Random)
	{
		constexpr int32 NumPlaces = 60;
		TArray<FVector> Places;
		for (int32 Index = 0; Index < NumPlaces; ++Index)
		{
			const double X = Random.FRandRange(Bounds.Min.X, Bounds.Max.X);
			const double Y = Random.FRandRange(Bounds.Min.Y, Bounds.Max.Y);
			const double Z = Random.FRandRange(Bounds.Min.Z, Bounds.Max.Z);
			Places.Add(FVector(X, Y, Z));
		}
		return Places;
	}

	/** @brief One thing on another section than the data says is enough to fail, also when both walls stand or both are down. */
	void CompareThings(FAutomationTestBase& Test, const FString& What, const FHungHouse& Side, const TArray<int32>& Sections, const FString& Expected)
	{
		const FString Things = Side.ListThings();
		Test.TestTrue(FString::Printf(TEXT("%s: things %s, expected %s"), *What, *Things, *Expected), Things == Expected);
		const TArray<int32> Hung = Side.GetHungSections();
		for (int32 Thing = 0; Thing < Sections.Num(); ++Thing)
		{
			Test.TestEqual(FString::Printf(TEXT("%s: section of thing %d"), *What, Thing), Hung[Thing], Sections[Thing]);
		}
	}

	/** @brief Host, a guest who is there and a guest who comes back: the same things go, each with the wall that everybody gets for it. */
	void CheckHangersOnAllSides(FAutomationTestBase& Test, URuinSectionSet& Set, FRandomStream& Random, int32& OutGone, int32& OutLeft)
	{
		constexpr bool bIsGuest = true;
		constexpr bool bDelta = true;
		constexpr bool bEffects = true;
		FBox Bounds(ForceInit);
		for (const FRuinSectionRow& Row : Set.Sections)
		{
			Bounds += Row.GetBounds();
		}
		const TArray<FVector> Places = PickPlaces(Bounds, Random);
		const FHungHouse Host(Set, Places, not bIsGuest);
		const FHungHouse Guest(Set, Places, bIsGuest);
		Host.House->SetReceiverForTest([&Guest](const TArray<uint8>&, const TArray<uint8>& Delta)
		{
			Guest.House->NetCopy_ApplyBreak(Delta, bDelta, bEffects);
		});
		const TArray<int32> Sections = Host.AskSections();
		Test.TestFalse(Set.GetName() + TEXT(": a thing without a section"), Sections.Contains(INDEX_NONE));
		Test.TestTrue(Set.GetName() + TEXT(": the guest gets the same sections"), Sections == Guest.AskSections());
		for (const FVector& End : {Bounds.Min, Bounds.Max})
		{
			FellOneWall(Host, Guest, End);
			FString Expected;
			for (const int32 Section : Sections)
			{
				const bool bIsThere = Host.House->GetModel().GetIsWallStanding(Section);
				Expected += bIsThere ? TEXT("+") : TEXT("-");
				OutLeft += bIsThere ? 1 : 0;
				OutGone += bIsThere ? 0 : 1;
			}
			const FHungHouse Returned(Set, Places, bIsGuest);
			Returned.House->NetCopy_ApplyBreak(Host.House->NetPackState(), not bDelta, not bEffects);
			CompareThings(Test, Set.GetName() + TEXT(", host"), Host, Sections, Expected);
			CompareThings(Test, Set.GetName() + TEXT(", guest"), Guest, Sections, Expected);
			CompareThings(Test, Set.GetName() + TEXT(", guest who comes back"), Returned, Sections, Expected);
		}
		Host.House->SetReceiverForTest(nullptr);
	}
}

// A thing on a wall hangs on that wall: asked for places on the visible mesh, far enough from every other section to be sure.
RUIN_FALL_TEST(FRuinFallHolderTest, "Holder")
bool FRuinFallHolderTest::RunTest(const FString& Parameters)
{
	constexpr double SureDistance = 60.;
	constexpr int32 PlacesPerSection = 40;
	int32 Asked = 0;
	int32 Wrong = 0;
	for (URuinSectionSet* const Set : RuinFallTests::LoadSets())
	{
		TArray<TArray<FVector>> Walls;
		for (const FRuinSectionRow& Row : Set->Sections)
		{
			TestTrue(Set->GetName() + TEXT(": the section has wall points"), Row.GetIsHeap() || not Row.WallPoints.IsEmpty());
			Walls.Add(RuinFallTests::GetMeshPoints(*Row.Mesh));
		}
		const auto GetMayHold = [Set](const int32 Section) { return not Set->Sections[Section].GetIsHeap(); };
		for (int32 Section = 0; Section < Walls.Num(); ++Section)
		{
			const int32 Step = FMath::Max(1, Walls[Section].Num() / PlacesPerSection);
			for (int32 Index = 0; GetMayHold(Section) && Index < Walls[Section].Num(); Index += Step)
			{
				const FVector Place = Walls[Section][Index];
				if (RuinFallTests::GetHasOtherWallNear(*Set, Walls, Section, Place, SureDistance))
				{
					continue;
				}
				++Asked;
				Wrong += Set->FindHolder(Place, GetMayHold) == Section ? 0 : 1;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d places asked, %d on the wrong wall"), Asked, Wrong));
	TestTrue(TEXT("enough places"), Asked > 1000);
	TestEqual(TEXT("places on the wrong wall"), Wrong, 0);

	FRandomStream Random(2612);
	int32 Gone = 0;
	int32 Left = 0;
	for (URuinSectionSet* const Set : RuinFallTests::LoadSets())
	{
		RuinFallTests::CheckHangersOnAllSides(*this, *Set, Random, Gone, Left);
	}
	AddInfo(FString::Printf(TEXT("host and guests: %d things gone with their wall, %d still there"), Gone, Left));
	TestTrue(TEXT("both kinds were seen"), Gone > 100 && Left > 100);
	return true;
}

// Every kind of house from the street, from the court behind it, from both ends and from a corner.
RUIN_FALL_TEST(FRuinFallAimSolidTest, "AimSolid")
bool FRuinFallAimSolidTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	constexpr double Away = 2600.;
	constexpr double GunHeight = 200.;
	const TArray<TPair<const TCHAR*, double>> Sides = {
		{TEXT("street"), 0.}, {TEXT("left end"), 90.}, {TEXT("court"), 180.}, {TEXT("right end"), 270.}, {TEXT("corner"), 45.}};
	FRandomStream Random(1226);
	for (URuinSectionSet* const Set : LoadSets())
	{
		for (const TPair<const TCHAR*, double>& Side : Sides)
		{
			FHouseWorld Town;
			Town.Set = Set;
			URuinSectionComponent* const House = Town.AddHouse(FVector::ZeroVector);
			// Only the sections have collision in this test world, so one wall falls first.
			(void)House->HostWearDown(FVector::ZeroVector, 0.f, 1.e8f);
			Town.Run(1.5f);
			const FVector Gun = FRotator(0., Side.Value, 0.).Vector() * Away + FVector(0., 0., GunHeight);
			const FRuinAimCount Count = ShootFromOneSide(Town, *House, Gun, Random);
			const FString What = Set->GetName() + TEXT(" from the ") + Side.Key;
			TestTrue(What + TEXT(": it was in sections"), House->GetIsSplit());
			TestTrue(What + TEXT(": the line to the aim point meets a wall"), Count.InAir * 20 <= Count.Shells);
			TestTrue(What + TEXT(": one order brings it down"), Count.bIsDown);
			AddInfo(FString::Printf(TEXT("%s: down after %d shells, %d without a wall on the line, %d arcing shells missed"),
			                        *What, Count.Shells, Count.InAir, Count.Missed));
		}
	}
	return true;
}

RUIN_FALL_TEST(FRuinFallWearTest, "Wear")
bool FRuinFallWearTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const TArray<FRuinSectionRow> Rows = MakeRows();
	FRuinSectionModel Model;
	Model.Init(Rows, FRuinSectionRules());
	TArray<int32> Order;
	const FVector Middle(0., 0., 0.);
	const float Bite = Model.GetTotalHealth() / 40.f;
	float Taken = 0.f;
	for (int32 Turn = 0; Turn < 200 && Model.GetHasStandingWall(); ++Turn)
	{
		const int32 Section = Model.PickForWear(Middle, 0.f);
		Taken += Model.TakeHealth(Section, Bite);
		TestEqual(TEXT("stays on one section until it is down"), Model.PeekForWear(Middle, 0.f), Section);
		for (const int32 Broken : Model.GetBroken())
		{
			Model.SetFallen(Broken);
			Order.Add(Broken);
			TestTrue(TEXT("growth never pulls the floor away"), Model.GetUnsupported().IsEmpty());
		}
	}
	TestEqual(TEXT("every wall in turn"), Order.Num(), 7);
	TestTrue(TEXT("the free chimney goes first"), not Order.IsEmpty() && Order[0] == Chimney);
	TestNearlyEqual(TEXT("the whole health was taken"), Taken, Model.GetTotalHealth(), 1.f);
	return true;
}

RUIN_FALL_TEST(FRuinFallMotionTest, "Motion")
bool FRuinFallMotionTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const TArray<FRuinSectionRow> Rows = MakeRows();
	const FTransform House(FRotator(0., 30., 0.), FVector(1000., 500., 0.), FVector(1.1));
	struct FWay
	{
		ERuinFallMode Mode;
		int32 Section;
		uint8 Yaw;
	};
	// The third one tips along its own length: 90 degrees to the way it faces.
	for (const FWay& Way : {FWay{ERuinFallMode::Topple, 1, 0}, FWay{ERuinFallMode::Follow, 4, 0}, FWay{ERuinFallMode::Topple, 4, 85}, FWay{ERuinFallMode::Slump, 1, 0}})
	{
		const ERuinFallMode Mode = Way.Mode;
		const int32 Section = Way.Section;
		FRuinFall Fall = MakeFall(Section, Mode);
		Fall.Yaw = Way.Yaw;
		FRuinFallMotion Fine;
		FRuinFallMotion Coarse;
		Fine.Start(Rows[Section].GetBounds(), House, Fall, 0.f, Rows[Section].bOnGround);
		Coarse.Start(Rows[Section].GetBounds(), House, Fall, 0.f, Rows[Section].bOnGround);
		TestTrue(TEXT("starts where the wall stood"), Fine.GetPieceTransform().Equals(House, 0.01f));
		const double Top = Fine.GetWorldBox().Max.Z;
		float Seconds = 0.f;
		while (Seconds < 10.f && not Fine.Advance(1.f / 120.f))
		{
			Seconds += 1.f / 120.f;
		}
		while (not Coarse.Advance(0.05f) && Coarse.GetStage() != ERuinFallStage::Landed)
		{
		}
		TestTrue(FString::Printf(TEXT("way %d lands after 0.8 to 4.5 s, took %.2f"), int32(Mode), Seconds), Seconds > 0.8f && Seconds < 4.5f);
		TestTrue(TEXT("frame rate changes nothing"), Fine.GetPieceTransform().Equals(Coarse.GetPieceTransform(), 0.01f));
		TestTrue(TEXT("it came down"), Fine.GetWorldBox().Max.Z < Top - 100.);
		FRuinBreakMotion Break;
		const FBox Bounds = Rows[Section].GetBounds();
		const TArray<FBox> Halves = {FBox(Bounds.Min, FVector(Bounds.Max.X, Bounds.GetCenter().Y, Bounds.Max.Z)),
		                             FBox(FVector(Bounds.Min.X, Bounds.GetCenter().Y, Bounds.Min.Z), Bounds.Max)};
		Break.Start(Halves, Fine, 5);
		TestTrue(TEXT("no jump when it breaks"), Break.GetTransform(0).Equals(Fine.GetPieceTransform(), 0.1f));
		while (not Break.GetIsSinking())
		{
			Break.Advance(0.05f);
		}
		TestTrue(TEXT("the pieces drift apart"), not Break.GetTransform(0).Equals(Break.GetTransform(1), 1.f));
		while (not Break.GetIsDone())
		{
			Break.Advance(0.05f);
		}
		TestTrue(TEXT("both pieces sank below the ground"), Break.Num() == 2 && Break.GetWorldBox().Max.Z <= 0.);
	}
	return true;
}

RUIN_FALL_TEST(FRuinFallHouseTest, "House")
bool FRuinFallHouseTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	FHouseWorld Town;
	URuinSectionComponent* const House = Town.AddHouse(FVector::ZeroVector);
	if (not TestTrue(TEXT("usable"), House->GetIsUsable()))
	{
		return false;
	}
	TArray<int32> Loosened;
	TArray<int32> Landed;
	int32 LastCount = 0;
	// Without a catalog the calls of other systems do nothing; an empty one leaves the houses as built here.
	Town.Falls->SetCatalogForTest(*NewObject<URuinFallCatalog>(Town.World));
	Town.Falls->OnSectionLoosened.AddLambda([&](const FRuinSectionEvent& Event)
	{
		Loosened.Add(Event.Section);
		LastCount += Event.bWasLast ? 1 : 0;
	});
	Town.Falls->OnSectionLanded.AddLambda([&](const FRuinSectionEvent& Event) { Landed.Add(Event.Section); });
	const FVector UpperBay(25., 0., 520.);
	Shoot(*House, UpperBay, 8.f);
	TestEqual(TEXT("rifles do nothing"), House->GetModel().GetHealthLeft(), House->GetModel().GetTotalHealth());
	Shoot(*House, UpperBay, TankHit);
	TestFalse(TEXT("still one mesh"), House->GetIsSplit());
	for (int32 Hit = 0; Hit < 4; ++Hit)
	{
		Shoot(*House, UpperBay, TankHit);
	}
	TestTrue(TEXT("in sections now"), House->GetIsSplit());
	TestTrue(TEXT("the bay broke loose first"), Loosened.Num() == 1 && Loosened[0] == 4);
	Town.Run(6.f);
	TestTrue(TEXT("the chimney came after it"), Loosened.Contains(Chimney) && Landed.Contains(Chimney) && Landed.Contains(4));
	TestTrue(TEXT("the rest stands"), House->GetModel().GetIsStanding(0) && House->GetModel().GetIsStanding(3));

	// The guest gets the state and has the same house.
	URuinSectionComponent* const Copy = Town.AddHouse(FVector(5000., 0., 0.));
	Copy->NetCopy_ApplyBreak(House->NetPackState(), false, false);
	for (int32 Section = 0; Section < House->GetModel().Num(); ++Section)
	{
		TestEqual(TEXT("same sections stand"), Copy->GetModel().GetIsStanding(Section), House->GetModel().GetIsStanding(Section));
	}
	TestEqual(TEXT("same record"), Copy->NetPackState(), House->NetPackState());

	TestTrue(TEXT("takes damage without a place"), House->HostTakeDamageWithoutPlace(1.f) > 0.f);
	for (int32 Turn = 0; Turn < 60 && House->GetModel().GetHasStandingWall(); ++Turn)
	{
		Town.Falls->WearDownRuinNear(*House->GetOwner(), FVector::ZeroVector, 0.f, 400.f);
		Town.Run(0.5f);
	}
	Town.Run(8.f);
	TestFalse(TEXT("worn down to the ground"), House->GetModel().GetHasStandingWall());
	TestEqual(TEXT("one last wall"), LastCount, 1);
	TestEqual(TEXT("the clock stops"), Town.Falls->GetActiveFalls(), 0);
	return true;
}

/** @return The first wall that breaks loose under these shells; INDEX_NONE when none does. */
int32 ShootUntilLoose(URuinSectionComponent& House)
{
	constexpr int32 MostShells = 20;
	for (int32 Shell = 0; Shell < MostShells; ++Shell)
	{
		RuinFallTests::Shoot(House, FVector(25., 0., 520.), RuinFallTests::TankHit);
		for (int32 Section = 0; Section < House.GetModel().Num(); ++Section)
		{
			if (not House.GetModel().GetIsStanding(Section))
			{
				return Section;
			}
		}
	}
	return INDEX_NONE;
}

// A wall that breaks loose keeps the coat it wore: another height would paint all of it purple until the next painting.
RUIN_FALL_TEST(FRuinFallCoatTest, "CoatOfFallingWall")
bool FRuinFallCoatTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	// The slots of FPurpleDeathDevourHouses::Paint: height + 100000, amount, dryness, direction.
	const TPair<int32, float> Coat[] = {{5, 100250.f}, {6, 1.f}, {7, 0.5f}, {35, 2.f}};
	UStaticMesh* const Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	FHouseWorld Town;
	for (FRuinSectionRow& Row : Town.Set->Sections)
	{
		Row.Mesh = Cube;
	}
	URuinSectionComponent* const Coated = Town.AddHouse(FVector::ZeroVector);
	URuinSectionComponent* const Bare = Town.AddHouse(FVector(5000., 0., 0.));
	for (const TPair<int32, float>& Slot : Coat)
	{
		Coated->GetHouseMesh()->SetCustomPrimitiveDataFloat(Slot.Key, Slot.Value);
	}
	// All walls have the hull of the same cube here, so the place of the shot does not say which one gets it.
	const int32 Loose = ShootUntilLoose(*Coated);
	const int32 BareLoose = ShootUntilLoose(*Bare);
	const UStaticMeshComponent* const Falling = Coated->GetSectionMesh(Loose);
	if (not TestTrue(TEXT("a wall broke loose at both houses"), Loose != INDEX_NONE && BareLoose != INDEX_NONE)
		|| not TestNotNull(TEXT("the falling wall is still there"), Falling)
		|| not TestNotNull(TEXT("the bare one too"), Bare->GetSectionMesh(BareLoose)))
	{
		return false;
	}
	TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	Coated->MakeChunkMeshes(Loose, {Cube}, {Coated->GetHouseTransform()}, Pieces);
	for (const TPair<int32, float>& Slot : Coat)
	{
		const TArray<float>& OnWall = Falling->GetCustomPrimitiveData().Data;
		const TArray<float>& OnPiece = Pieces[0]->GetCustomPrimitiveData().Data;
		TestTrue(FString::Printf(TEXT("the wall keeps slot %d"), Slot.Key), OnWall.IsValidIndex(Slot.Key) && OnWall[Slot.Key] == Slot.Value);
		TestTrue(FString::Printf(TEXT("its pieces keep slot %d"), Slot.Key), OnPiece.IsValidIndex(Slot.Key) && OnPiece[Slot.Key] == Slot.Value);
	}
	TestTrue(TEXT("still a coated wall for dust and sound"), Coated->GetHasCoat(Loose));
	TestFalse(TEXT("a bare wall stays bare"), Bare->GetHasCoat(BareLoose));
	return true;
}

// A piece must be where it is seen first before the renderer hears of it: moved afterwards it is smeared across the picture for one frame.
RUIN_FALL_TEST(FRuinFallFirstPlaceTest, "PiecesStartInPlace")
bool FRuinFallFirstPlaceTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	UStaticMesh* const Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	FHouseWorld Town;
	for (FRuinSectionRow& Row : Town.Set->Sections)
	{
		Row.Mesh = Cube;
	}
	URuinSectionComponent* const House = Town.AddHouse(FVector(3000., -2000., 100.));
	const FTransform Place(FRotator(70., 25., 10.), FVector(3400., -1700., 180.), FVector(1., 1., 1.));

	// The physics state is made while a mesh is registered: that is the moment the renderer hears of it too.
	UStaticMeshComponent* const Seen = NewObject<UStaticMeshComponent>(House->GetOwner(), NAME_None, RF_Transient);
	Seen->SetMobility(EComponentMobility::Movable);
	Seen->SetStaticMesh(Cube);
	Seen->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TArray<FTransform> AtRegistration;
	const FDelegateHandle Listener = UActorComponent::GlobalCreatePhysicsDelegate.AddLambda([Seen, &AtRegistration](const UActorComponent* const Made)
	{
		if (Made == Seen)
		{
			AtRegistration.Add(Seen->GetComponentTransform());
		}
	});
	URuinSectionComponent::RegisterAt(*Seen, *House->GetHouseMesh(), Place);
	UActorComponent::GlobalCreatePhysicsDelegate.Remove(Listener);
	if (not TestTrue(TEXT("the registration was seen"), AtRegistration.Num() > 0))
	{
		return false;
	}
	TestTrue(TEXT("in place when it is registered"), AtRegistration[0].Equals(Place, 0.1));

	const int32 Loose = ShootUntilLoose(*House);
	if (not TestTrue(TEXT("a wall broke loose"), Loose != INDEX_NONE))
	{
		return false;
	}
	TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	const FTransform Other(FRotator(-20., 90., 0.), FVector(2500., -2600., 40.), FVector(1., 1., 1.));
	House->MakeChunkMeshes(Loose, {Cube, Cube}, {Place, Other}, Pieces);
	if (TestEqual(TEXT("one mesh for each piece"), Pieces.Num(), 2))
	{
		TestTrue(TEXT("first piece in place"), Pieces[0]->GetComponentTransform().Equals(Place, 0.1));
		TestTrue(TEXT("second piece in place"), Pieces[1]->GetComponentTransform().Equals(Other, 0.1));
	}
	return true;
}

// One packet brings the falls of many houses to a guest: they may wait for later frames, but nothing gets lost and the record is the same.
RUIN_FALL_TEST(FRuinFallPacketTest, "Packet")
bool FRuinFallPacketTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const FHouseWorld Town;
	URuinSectionComponent* const House = Town.AddHouse(FVector::ZeroVector);
	const FVector UpperBay(25., 0., 520.);
	for (int32 Hit = 0; Hit < 5; ++Hit)
	{
		Shoot(*House, UpperBay, TankHit);
	}
	Town.Run(8.f);
	const TArray<uint8> State = House->NetPackState();
	constexpr int32 MaskBytes = URuinSectionSet::MaxSections / 8;
	TArray<uint8> Break = {0, 1};
	int32 Offset = MaskBytes;
	for (int32 Section = 0; Section < House->GetModel().Num(); ++Section)
	{
		if ((State[Section / 8] >> (Section % 8)) & 1)
		{
			Break.Append({uint8(Section), State[Offset], State[Offset + 1]});
			Offset += 2;
		}
	}
	Break[0] = uint8(Break.Num() - 1);
	TestTrue(TEXT("something fell"), Break.Num() > 2);
	TArray<URuinSectionComponent*> Copies;
	for (int32 Index = 0; Index < 12; ++Index)
	{
		Copies.Add(Town.AddHouse(FVector(5000. * (Index + 1), 0., 0.)));
		constexpr bool bDelta = true;
		constexpr bool bEffects = true;
		Copies.Last()->NetCopy_ApplyBreak(Break, bDelta, bEffects);
	}
	Town.Run(10.f);
	for (const URuinSectionComponent* const Copy : Copies)
	{
		for (int32 Section = 0; Section < House->GetModel().Num(); ++Section)
		{
			TestEqual(TEXT("same sections stand"), Copy->GetModel().GetIsStanding(Section), House->GetModel().GetIsStanding(Section));
		}
	}
	TestEqual(TEXT("the clock stops"), Town.Falls->GetActiveFalls(), 0);
	return true;
}

RUIN_FALL_TEST(FRuinFallOtherMapTest, "OtherMap")
bool FRuinFallOtherMapTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const FHouseWorld Town;
	ADestructableEnvActor* const House = Town.World->SpawnActor<ADestructableEnvActor>();
	TestNull(TEXT("no catalog, no sections"), URuinFallSubsystem::AddSectionsTo(*House));
	TestFalse(TEXT("no section ruin"), URuinFallSubsystem::GetIsSectionRuin(*House));
	TestTrue(TEXT("a point is on no section"), Town.Falls->GetSectionAt(*House, FVector::ZeroVector) == INDEX_NONE);
	TestTrue(TEXT("counts as standing"), Town.Falls->GetIsSectionStanding(*House, 0));
	TestEqual(TEXT("cannot be worn"), Town.Falls->WearDownRuinNear(*House, FVector::ZeroVector, 0.f, 100.f), 0.f);

	URuinFallCatalog* const Catalog = NewObject<URuinFallCatalog>(Town.World);
	TestNull(TEXT("a house the catalog does not name"), Catalog->FindSet(*House));
	FRuinPatterns& Patterns = Catalog->Pieces.Add(ADestructableEnvActor::StaticClass()->GetFName());
	Patterns.Sets = {Town.Set, NewObject<URuinSectionSet>(Town.World)};
	TSet<URuinSectionSet*> Seen;
	// Without a root an actor stays at zero.
	USceneComponent* const Root = NewObject<USceneComponent>(House);
	House->SetRootComponent(Root);
	Root->RegisterComponent();
	for (int32 Step = 0; Step < 24; ++Step)
	{
		House->SetActorLocation(FVector(Step * 1700., Step * 900., 0.));
		TestTrue(TEXT("the house moved"), House->GetActorLocation().Equals(FVector(Step * 1700., Step * 900., 0.)));
		URuinSectionSet* const First = Catalog->FindSet(*House);
		TestTrue(TEXT("the same place gives the same cracks"), First != nullptr && First == Catalog->FindSet(*House));
		Seen.Add(First);
	}
	TestEqual(TEXT("both patterns are used"), Seen.Num(), 2);
	return true;
}

// A weapon ordered at a house turns to the walls that still stand; at any other target it keeps the points it got.
RUIN_FALL_TEST(FRuinFallAimTest, "Aim")
bool FRuinFallAimTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const FHouseWorld Town;
	URuinFallCatalog* const Catalog = NewObject<URuinFallCatalog>(Town.World);
	Catalog->Settings = Town.Settings;
	const auto AddHouse = [&Town](const FVector& Place)
	{
		ADestructableEnvActor* const House = Town.World->SpawnActorDeferred<ADestructableEnvActor>(
			ADestructableEnvActor::StaticClass(), FTransform(Place));
		UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>(House, TEXT("StaticMesh"));
		Mesh->SetMobility(EComponentMobility::Movable);
		House->SetRootComponent(Mesh);
		House->FinishSpawning(FTransform(Place));
		House->SetActorLocation(Place);
		return House;
	};

	// Not in the catalog: the points of the first look stay, whatever happens to them later.
	Town.Falls->SetCatalogForTest(*Catalog);
	ADestructableEnvActor* const Ordinary = AddHouse(FVector(9000., 0., 0.));
	TestFalse(TEXT("an ordinary house says no"), Ordinary->GetDoAimOffsetPointsChange());
	FWeaponTargetingData OrdinaryAim;
	OrdinaryAim.SetTargetActor(Ordinary);
	const FVector FirstAim = OrdinaryAim.GetActiveTargetLocation();
	const FArrayProperty* const Points = FindFProperty<FArrayProperty>(Ordinary->GetClass(), TEXT("AimOffsetPoints"));
	if (not TestNotNull(TEXT("the points of a house"), Points))
	{
		return false;
	}
	*Points->ContainerPtrToValuePtr<TArray<FVector>>(Ordinary) = {FVector(0., 0., 9999.)};
	TestEqual(TEXT("an ordinary house keeps the first points"), OrdinaryAim.GetActiveTargetLocation(), FirstAim);
	constexpr int32 Looks = 200;
	for (int32 Look = 0; Look < Looks; ++Look)
	{
		OrdinaryAim.TickAimSelection();
		TestTrue(TEXT("also while it switches between them"), OrdinaryAim.GetActiveTargetLocation().Z < 1000.);
	}

	Catalog->Pieces.Add(ADestructableEnvActor::StaticClass()->GetFName()).Sets = {Town.Set};
	ADestructableEnvActor* const House = AddHouse(FVector::ZeroVector);
	URuinSectionComponent* const Sections = House->FindComponentByClass<URuinSectionComponent>();
	if (not TestTrue(TEXT("sections"), Sections != nullptr && Sections->GetIsUsable()))
	{
		return false;
	}
	FWeaponTargetingData Ordered;
	Ordered.SetTargetActor(House);
	TestTrue(TEXT("a house that falls in sections is asked again"), House->GetDoAimOffsetPointsChange());
	const auto GetAimedWall = [&Ordered, Sections]() { return FindAimedWall(*Sections, Ordered.GetActiveTargetLocation()); };
	// The order never switches its point; each wall it brings down has to hand it the next one.
	constexpr int32 MostShells = 100;
	int32 Shells = 0;
	for (; Shells < MostShells && Sections->GetModel().GetHasStandingWall(); ++Shells)
	{
		if (Sections->GetIsSplit())
		{
			const int32 Aimed = GetAimedWall();
			TestTrue(TEXT("aims at a wall that stands"), Aimed != INDEX_NONE);
			TestEqual(TEXT("asked again, the same wall"), GetAimedWall(), Aimed);
		}
		Shoot(*Sections, Ordered.GetActiveTargetLocation(), TankHit);
		Town.Run(0.5f);
	}
	TestFalse(TEXT("one order brings the whole house down"), Sections->GetModel().GetHasStandingWall());
	TestFalse(TEXT("then it is dead and the order can end"), House->IsUnitAlive());
	TestFalse(TEXT("no weapon shoots at it any more"), Ordered.GetIsTargetValid());
	Town.Run(8.f);
	return true;
}

// The row an ordinary chunk wall (Berlin, Warsaw, bases) sends and saves, byte for byte: 100 chunks, one bit each.
/** Soldiers in cover: at the bay that fell, at the bay beside it, at a floor below the fallen one, at another house. */
RUIN_FALL_TEST(FRuinFallCoverTest, "Cover")
bool FRuinFallCoverTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	FHouseWorld Town;
	AActor* const House = Town.AddHouse(FVector::ZeroVector)->GetOwner();
	AActor* const Other = Town.AddHouse(FVector(2000., 0., 0.))->GetOwner();
	URTSCoverFinderWorldSubsystem* const Cover = Town.World->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	if (not TestNotNull(TEXT("cover finder"), Cover))
	{
		return false;
	}
	const auto MakePoint = [](const int64 Id, const FVector& Place)
	{
		FRTSCoverPoint Point;
		Point.PointId = Id;
		Point.Location = Place;
		Point.CoverNormal = FVector::ForwardVector;
		return Point;
	};
	const TArray<FVector> Places = {FVector(80., 0., 0.), FVector(80., 400., 0.), FVector(2080., 0., 0.)};
	(void)Cover->RegisterAuthoredCoverProvider(House, {MakePoint(1, Places[0]), MakePoint(2, Places[1])});
	(void)Cover->RegisterAuthoredCoverProvider(Other, {MakePoint(3, Places[2])});
	// The finder may number the points anew: a soldier is known by his place.
	TArray<ASquadUnit*> Soldiers;
	TArray<int64> PointIds;
	Soldiers.Init(nullptr, Places.Num());
	PointIds.Init(0, Places.Num());
	for (const FRTSCoverPoint& Point : Cover->GetCoverPoints())
	{
		FActorSpawnParameters Deferred;
		Deferred.bDeferConstruction = true;
		Deferred.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASquadUnit* const Soldier = Town.World->SpawnActor<ASquadUnit>(Point.Location, FRotator::ZeroRotator, Deferred);
		Cover->RegisterSquadUnit(Soldier);
		TestTrue(TEXT("takes cover"), Soldier->SetCoverAssignment(Point, ESquadUnitCoverUseReason::Attack));
		const int32 Index = Places.IndexOfByPredicate([&Point](const FVector& Place) { return FVector::Dist2D(Place, Point.Location) < 50.; });
		if (TestTrue(TEXT("a place of mine"), Index != INDEX_NONE))
		{
			Soldiers[Index] = Soldier;
			PointIds[Index] = Point.PointId;
		}
	}
	if (not TestFalse(TEXT("a soldier at each of the three points"), Soldiers.Contains(nullptr)))
	{
		return false;
	}
	const FBox Bay(FVector(-25., -200., 0.), FVector(25., 200., 350.));
	TestEqual(TEXT("an upper floor protects nobody on the ground"), Cover->ForgetCoverAtFallenPart(*House, Bay.ShiftBy(FVector(0., 0., 350.))), 0);
	TestTrue(TEXT("he stays below it"), Soldiers[0]->GetHasCoverAssignment());
	TestEqual(TEXT("one soldier stood at the fallen bay"), Cover->ForgetCoverAtFallenPart(*House, Bay), 1);
	TestFalse(TEXT("he leaves at once"), Soldiers[0]->GetHasCoverAssignment());
	// Nobody else hears of it: same points, same assignment, nothing revoked.
	for (const int32 Index : {1, 2})
	{
		TestTrue(TEXT("the others stay"), Soldiers[Index]->GetHasCoverAssignment());
		TestFalse(TEXT("their cover is not revoked"), Cover->GetWasCoverPointRevoked(PointIds[Index]));
	}
	TestEqual(TEXT("the published points are the same"), Cover->GetCoverPoints().Num(), 3);
	TestEqual(TEXT("ordinary walls keep their tolerance"), GetDefault<URTSCoverFinderDeveloperSettings>()->M_CoverPointLossToleranceSeconds, 12.f);
	return true;
}

RUIN_FALL_TEST(FRuinFallOrdinaryWallTest, "OrdinaryWallBytes")
bool FRuinFallOrdinaryWallTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const FHouseWorld Town;
	UStaticMesh* const Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (not TestNotNull(TEXT("cube"), Cube))
	{
		return false;
	}
	UStaticMesh* const WallMesh = DuplicateObject<UStaticMesh>(Cube, GetTransientPackage());
	UWallChunkLayout* const Layout = NewObject<UWallChunkLayout>(WallMesh);
	TArray<FWallChunk> Chunks;
	Chunks.SetNum(50);
	Layout->SetLayout(Chunks, {}, {}, 10.f);
	WallMesh->AddAssetUserData(Layout);

	ADestructableEnvActor* const Wall = Town.World->SpawnActor<ADestructableEnvActor>();
	UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>(Wall);
	Mesh->SetStaticMesh(WallMesh);
	Mesh->RegisterComponent();
	UWallChunkDamageComponent* const Holes = NewObject<UWallChunkDamageComponent>(Wall);
	Holes->RegisterComponent();
	TestNull(TEXT("no sections"), Wall->FindComponentByClass<URuinSectionComponent>());

	TArray<uint8> Row;
	TArray<uint8> Expected;
	Expected.SetNumZeroed(13);
	TestTrue(TEXT("whole wall is readable"), FRTSFacetReadback::Read(*Wall, ERTSNetFacet::ChunkMask, Row));
	TestEqual(TEXT("whole wall"), Row, Expected);

	const TArray<uint8> Break = {4, 0, 7, 9, 49};
	Holes->NetCopy_ApplyBreak(Break, true, false);
	Expected[0] = 0x81;
	Expected[1] = 0x02;
	Expected[6] = 0x02;
	TestTrue(TEXT("broken wall is readable"), FRTSFacetReadback::Read(*Wall, ERTSNetFacet::ChunkMask, Row));
	TestEqual(TEXT("chunks 0, 7, 9 and 49 gone"), Row, Expected);
	return true;
}

// 300 shells into twelve houses, most of them so that the hole just touches or just misses the wall beside it.
RUIN_FALL_TEST(FRuinFallRejoinHolesTest, "RejoinHoles")
bool FRuinFallRejoinHolesTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	constexpr int32 Houses = 12;
	constexpr int32 ShellsPerHouse = 25;
	const FHouseWorld Town;
	FHouseWorld Away;
	Away.MakeGuest();
	Town.Settings->MinHealth = 1.e7f;
	Town.Settings->MaxHealth = 1.e7f;
	FRandomStream Random(1226);
	int32 Holes = 0;
	int32 EdgeCases = 0;
	for (int32 Number = 0; Number < Houses; ++Number)
	{
		FHouseOnBothSides Both(*this, Town, Away, FVector(3000. * Number, 137.31, 12.7), Number * 23.7);
		URuinSectionComponent& House = *Both.House;
		// One wall falls, so the house is in sections; the others take every shell.
		(void)House.HostWearDown(House.GetWorldBounds(5).GetCenter(), 0.f, 1.e8f);
		Town.Run(4.f);
		Away.Run(4.f);
		TestTrue(TEXT("in sections, the rest stands"), House.GetIsSplit() && House.GetModel().GetHasStandingWall());
		for (int32 Shell = 0; Shell < ShellsPerHouse; ++Shell)
		{
			int32 Section = Random.RandHelper(6);
			while (not House.GetModel().GetIsWallStanding(Section))
			{
				Section = (Section + 1) % 6;
			}
			const FBox Bounds = House.GetRow(Section).GetBounds();
			const float Damage = Random.FRandRange(40.f, 210.f);
			const float Radius = 5.f * FMath::Sqrt(Damage);
			const double OffEdge = Random.FRand() < 0.8f ? Radius + Random.FRandRange(-1.2f, 1.2f) : Random.FRandRange(0.f, 200.f);
			const double Y = Random.FRand() < 0.5f ? Bounds.Min.Y + OffEdge : Bounds.Max.Y - OffEdge;
			const FVector LocalPlace(25., Y, Random.FRandRange(Bounds.Min.Z + 80.f, Bounds.Max.Z - 80.f));
			EdgeCases += CountEdgeCases(House, FRuinHole{LocalPlace, Radius});
			Shoot(House, LocalPlace, Damage);
		}
		Holes += House.GetHoleCount();
		Away.Run(1.f);
		Both.Check(FString::Printf(TEXT("house %d"), Number));
	}
	AddInfo(FString::Printf(TEXT("%d holes kept, %d of the shells count differently without rounding"), Holes, EdgeCases));
	TestTrue(TEXT("many holes"), Holes >= 120);
	TestTrue(TEXT("the shells hit the edges"), EdgeCases >= 5);
	return true;
}

// A guest may come back at any moment: holes in the whole house, two falls in one tick, a hole in a wall that falls in the same tick, nothing left.
RUIN_FALL_TEST(FRuinFallRejoinFallsTest, "RejoinFalls")
bool FRuinFallRejoinFallsTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const FHouseWorld Town;
	FHouseWorld Away;
	Away.MakeGuest();
	FHouseOnBothSides Both(*this, Town, Away, FVector(211.4, -90.7, 33.3), 31.9);
	URuinSectionComponent& House = *Both.House;
	const auto RunBoth = [&Town, &Away](const float Seconds)
	{
		Town.Run(Seconds);
		Away.Run(Seconds);
	};
	const auto GetNumFallen = [&House]()
	{
		int32 Fallen = 0;
		for (int32 Section = 0; Section < Heap; ++Section)
		{
			Fallen += House.GetModel().GetIsWallStanding(Section) ? 0 : 1;
		}
		return Fallen;
	};
	// Both upper corners weak; each shell also cuts a hole at the edge of the middle bay.
	const FVector Left(25., -262.3, 520.4);
	const FVector Right(25., 263.6, 531.7);
	const float Weakened = House.GetModel().GetMaxHealth(3) - 60.f;
	for (const FVector& Place : {Left, Right})
	{
		for (float Dealt = 0.f; Dealt < Weakened; Dealt += 60.f)
		{
			Shoot(House, Place + FVector(0., 0., Dealt * 0.2f), 60.f);
		}
	}
	TestTrue(TEXT("whole, with holes"), not House.GetIsSplit() && House.GetHoleComponent()->GetHoleCount() > 0);
	Both.Check(TEXT("whole house"));
	Shoot(House, Left, TankHit);
	Shoot(House, Right, TankHit);
	TestTrue(TEXT("two falls in one tick"), GetNumFallen() == 2);
	RunBoth(0.1f);
	Both.Check(TEXT("two walls falling"));
	RunBoth(6.f);
	Both.Check(TEXT("two walls down"));

	// One tick: a hole in the middle bay and at its foot, then the shell that brings it down.
	Shoot(House, FVector(25., 10.3, 372.4), 90.f);
	Shoot(House, FVector(25., 90.6, 330.2), 90.f);
	for (int32 Hit = 0; Hit < 20 && House.GetModel().GetIsWallStanding(4); ++Hit)
	{
		Shoot(House, FVector(25., -40.7 + 9.3 * Hit, 400.1), TankHit);
	}
	TestFalse(TEXT("the middle bay falls in the tick of its holes"), House.GetModel().GetIsWallStanding(4));
	RunBoth(0.1f);
	Both.Check(TEXT("hole and fall in one tick"));
	RunBoth(6.f);
	Both.Check(TEXT("ground floor left"));

	for (int32 Hit = 0; Hit < 100 && House.GetModel().GetHasStandingWall(); ++Hit)
	{
		Shoot(House, FVector(25., -500.2 + 11.7 * Hit, 200.6), TankHit);
		RunBoth(0.5f);
	}
	TestFalse(TEXT("nothing stands"), House.GetModel().GetHasStandingWall());
	Both.Check(TEXT("last wall falling"));
	RunBoth(8.f);
	Both.Check(TEXT("wholly down"));
	return true;
}

RUIN_FALL_TEST(FRuinFallDeadCheckTest, "DeadCheck")
bool FRuinFallDeadCheckTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	FHouseWorld Away;
	Away.MakeGuest();
	const uint8 Death[] = {1, 77};
	TArray<uint8> Seen;

	ADestructableEnvActor* const Plain = Away.World->SpawnActor<ADestructableEnvActor>();
	TestFalse(TEXT("ordinary object, alive: refused"), FRTSFacetReadback::Read(*Plain, ERTSNetFacet::Dead, Seen));
	Plain->NetCopy_ApplyDead(Death);
	TestTrue(TEXT("ordinary object, dead: accepted"), FRTSFacetReadback::Read(*Plain, ERTSNetFacet::Dead, Seen));
	TestTrue(TEXT("ordinary object, dead: hidden, no collision"), Plain->IsHidden() && not Plain->GetActorEnableCollision());
	Plain->SetActorEnableCollision(true);
	TestFalse(TEXT("ordinary dead object with collision left on is still refused"), FRTSFacetReadback::Read(*Plain, ERTSNetFacet::Dead, Seen));

	const URuinSectionComponent* const Ruin = Away.AddHouse(FVector::ZeroVector);
	ADestructableEnvActor* const House = CastChecked<ADestructableEnvActor>(Ruin->GetOwner());
	House->NetCopy_ApplyDead(Death);
	TestTrue(TEXT("walls stand"), Ruin->GetModel().GetHasStandingWall());
	TestFalse(TEXT("dead ruin whose walls still stand is refused"), FRTSFacetReadback::Read(*House, ERTSNetFacet::Dead, Seen));
	return true;
}

RUIN_FALL_TEST(FRuinFallDeadSpotsTest, "DeadSpots")
bool FRuinFallDeadSpotsTest::RunTest(const FString& Parameters)
{
	using namespace RuinFallTests;
	const uint8 Death[] = {1, 77};
	const auto Spawn = [](UWorld& World, const TCHAR* Tag)
	{
		ADestructableEnvActor* const House = World.SpawnActor<ADestructableEnvActor>();
		House->Tags.Add(FName(FString(TEXT("SpotHost_")) + Tag));
		AActor* const Fire = World.SpawnActor<AActor>();
		Fire->Tags.Add(FName(FString(TEXT("SpotOf_")) + Tag));
		return TPair<ADestructableEnvActor*, AActor*>(House, Fire);
	};

	for (const bool bBoundFirst : {true, false})
	{
		FHouseWorld Away;
		Away.MakeGuest();
		const auto Dead = Spawn(*Away.World, TEXT("Dead"));
		const auto Alive = Spawn(*Away.World, TEXT("Alive"));
		URTSHostBoundSpotSubsystem* const Spots = Away.World->GetSubsystem<URTSHostBoundSpotSubsystem>();
		if (not TestNotNull(TEXT("spot subsystem"), Spots))
		{
			return false;
		}
		if (bBoundFirst)
		{
			Spots->OnWorldBeginPlay(*Away.World);
		}
		Dead.Key->NetCopy_ApplyDead(Death);
		if (not bBoundFirst)
		{
			Spots->OnWorldBeginPlay(*Away.World);
		}
		const FString When = bBoundFirst ? TEXT("bound, then dead") : TEXT("dead, then bound");
		TestTrue(When + TEXT(": the dead house's fire is gone"), Dead.Value->IsActorBeingDestroyed());
		TestFalse(When + TEXT(": the living house keeps its fire"), Alive.Value->IsActorBeingDestroyed());
	}
	return true;
}

#undef RUIN_FALL_TEST

#endif
