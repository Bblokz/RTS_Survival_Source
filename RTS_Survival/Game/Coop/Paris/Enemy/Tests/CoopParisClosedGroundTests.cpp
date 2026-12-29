// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisClosedGround.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "Components/BoxComponent.h"
#include "CoopParisBaseGroundTable.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "NavAreas/NavArea_Null.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSiteChecks.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace CoopParisClosedGroundTestsPrivate
{
	using namespace CoopParisBaseGroundTable;
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FVector Base(8500.0, -28500.0, 15.0);
	const FVector2D DropFieldHalf(2085.0, 1150.0);
	const FVector DropFieldOffset(1120.0, 0.0, 0.0);

	/** @brief The houses of the map round the Soviet base, without the map. */
	class FBaseWorld
	{
	public:
		FBaseWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			for (const FHouse& Row : Houses)
			{
				const FString Name = FPaths::GetBaseFilename(Row.Class);
				UClass* const Class = LoadClass<ADestructableEnvActor>(nullptr, *FString::Printf(
					TEXT("/Game/RTS_Survival/Blueprints/Environment/%s.%s_C"), Row.Class, *Name));
				const FTransform Place(FRotator(0.0, Row.Yaw, 0.0), FVector(Row.X, Row.Y, Row.Z), FVector(Row.Scale));
				FActorSpawnParameters Always;
				Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (ADestructableEnvActor* const House = Class ? World->SpawnActor<ADestructableEnvActor>(Class, Place, Always) : nullptr)
				{
					Actors.Add(House);
				}
			}
		}

		~FBaseWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		UWorld* World = nullptr;
		TArray<ADestructableEnvActor*> Actors;
	};

	bool GetIsClear(const UWorld& World, const FTransform& Site, const FVector2D& Half)
	{
		return SkirmishSiteChecks::IsSiteClear(World, Site, Half, {});
	}

	/** @return Whether two upright boxes overlap, seen from above. */
	bool GetOverlaps(const FTransform& Site, const FVector2D& Half, const UBoxComponent& Part)
	{
		const FVector Extent = Part.GetScaledBoxExtent();
		const FVector Sides[] = {Site.GetUnitAxis(EAxis::X), Site.GetUnitAxis(EAxis::Y), Part.GetComponentTransform().GetUnitAxis(EAxis::X),
		                         Part.GetComponentTransform().GetUnitAxis(EAxis::Y)};
		const FVector Between = Part.GetComponentLocation() - Site.GetLocation();
		for (const FVector& Axis : Sides)
		{
			const double Reach = Half.X * FMath::Abs(Sides[0] | Axis) + Half.Y * FMath::Abs(Sides[1] | Axis)
				+ Extent.X * FMath::Abs(Sides[2] | Axis) + Extent.Y * FMath::Abs(Sides[3] | Axis);
			if (FMath::Abs(Between | Axis) >= Reach)
			{
				return false;
			}
		}
		return true;
	}

	/** @return Whether a building with this footprint stands on ground that a house closes, asked of the houses themselves. */
	bool GetIsOnHouse(const FBaseWorld& World, const FTransform& Site, const FVector2D& Half)
	{
		// Not a query of the world: most house meshes answer none before the match begins. RTS.ParisMap.BaseYard asks the real map.
		for (const ADestructableEnvActor* const House : World.Actors)
		{
			TInlineComponentArray<UBoxComponent*> Parts(House);
			for (const UBoxComponent* const Part : Parts)
			{
				const TSubclassOf<UNavAreaBase> Area = Part->GetDesiredAreaClass();
				if (Area && Area->IsChildOf<UNavArea_Null>() && GetOverlaps(Site, Half, *Part))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** @brief Swaps a block for two halves, as URuinSectionComponent::SplitNavigation makes one for each section. */
	void AddHalves(UWorld& World, const UBoxComponent& Old, TArray<UBoxComponent*>& OutHalves)
	{
		const FVector Extent = Old.GetUnscaledBoxExtent();
		for (const double Side : {-0.5, 0.5})
		{
			UBoxComponent* const Half = NewObject<UBoxComponent>(Old.GetOwner(), NAME_None, RF_Transient);
			Half->SetBoxExtent(Extent * FVector(0.5, 1.0, 1.0), false);
			Half->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Half->SetCanEverAffectNavigation(true);
			Half->bDynamicObstacle = true;
			Half->SetAreaClassOverride(UNavArea_Null::StaticClass());
			Half->SetWorldTransform(FTransform(FVector(Extent.X * Side, 0.0, 0.0)) * Old.GetComponentTransform());
			Half->RegisterComponentWithWorld(&World);
			OutHalves.Add(Half);
		}
	}

	FTransform GetDropFieldSite(const FPlace& Place)
	{
		const FTransform Actor(FRotator(0.0, Place.Yaw, 0.0), FVector(Place.X, Place.Y, Place.Z));
		return FTransform(Actor.GetRotation(), Actor.TransformPosition(DropFieldOffset));
	}

	struct FCount
	{
		int32 Free = 0;
		int32 OnHouse = 0;
	};

	/** @brief Every site that the search of the skirmish AI asks for round its base, from three first angles. */
	FCount Sweep(const FBaseWorld& World, const FSize& Size)
	{
		constexpr double RingStep = 1150.0;
		constexpr int32 SitesPerRing = 12;
		constexpr int32 FirstAngles = 3;
		constexpr double FullCircle = 360.0;
		const double First = Size.bIsDefence ? 3300.0 : 1800.0;
		const double Last = Size.bIsDefence ? 6900.0 : 9000.0;
		const FVector2D Half(Size.HalfX, Size.HalfY);
		FCount Count;
		for (double Radius = First; Radius <= Last; Radius += RingStep)
		{
			for (int32 Site = 0; Site < SitesPerRing * FirstAngles; ++Site)
			{
				const double Angle = FullCircle * Site / (SitesPerRing * FirstAngles);
				const FVector Centre = Base + FRotator(0.0, Angle, 0.0).Vector() * Radius;
				const double Yaw = Size.bIsDefence ? Angle : FullCircle / 4.0 * (Site % 2);
				const FTransform Place(FRotator(0.0, Yaw, 0.0), Centre);
				const bool bIsFree = GetIsClear(*World.World, Place, Half);
				Count.Free += bIsFree ? 1 : 0;
				Count.OnHouse += bIsFree && GetIsOnHouse(World, Place, Half) ? 1 : 0;
			}
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisClosedGroundTest, "RTS.Coop.Paris.Enemy.ClosedGround", CoopParisClosedGroundTestsPrivate::Flags)
bool FCoopParisClosedGroundTest::RunTest(const FString&)
{
	using namespace CoopParisClosedGroundTestsPrivate;
	const FBaseWorld World;
	TestEqual(TEXT("every house of the table is there"), World.Actors.Num(), static_cast<int32>(UE_ARRAY_COUNT(Houses)));
	TArray<FCount> Before;
	for (const FSize& Size : Sizes)
	{
		Before.Add(Sweep(World, Size));
	}
	for (const FPlace& Place : DropFields)
	{
		const FTransform Site = GetDropFieldSite(Place);
		const FString Name = FString::Printf(TEXT("drop field at %.0f, %.0f"), Place.X, Place.Y);
		TestTrue(Name + TEXT(": it stood on a house"), GetIsOnHouse(World, Site, DropFieldHalf));
		TestTrue(Name + TEXT(": the site check did not see it"), GetIsClear(*World.World, Site, DropFieldHalf));
	}

	FCoopParisClosedGround Ground;
	Ground.Start(*World.World);
	const int32 All = Ground.GetCount();
	TestTrue(TEXT("the houses have closed ground"), All >= World.Actors.Num());
	Ground.Start(*World.World);
	TestEqual(TEXT("a second start adds nothing"), Ground.GetCount(), All);
	for (const FPlace& Place : DropFields)
	{
		TestFalse(FString::Printf(TEXT("no drop field at %.0f, %.0f"), Place.X, Place.Y),
		          GetIsClear(*World.World, GetDropFieldSite(Place), DropFieldHalf));
	}
	int32 FreeBefore = 0;
	int32 FreeAfter = 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Sizes); ++Index)
	{
		const FCount After = Sweep(World, Sizes[Index]);
		FreeBefore += Before[Index].Free;
		FreeAfter += After.Free;
		AddInfo(FString::Printf(TEXT("%s: %d free sites before, %d of them on a house; %d now, %d on a house"), Sizes[Index].Name,
		                        Before[Index].Free, Before[Index].OnHouse, After.Free, After.OnHouse));
		TestEqual(FString(Sizes[Index].Name) + TEXT(": free sites on a house"), After.OnHouse, 0);
		TestTrue(FString(Sizes[Index].Name) + TEXT(": the base keeps sites"), After.Free > 0);
	}
	AddInfo(FString::Printf(TEXT("all sizes: %d free sites before, %d now"), FreeBefore, FreeAfter));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisClosedGroundSectionsTest, "RTS.Coop.Paris.Enemy.ClosedGroundOfSections", CoopParisClosedGroundTestsPrivate::Flags)
bool FCoopParisClosedGroundSectionsTest::RunTest(const FString&)
{
	using namespace CoopParisClosedGroundTestsPrivate;
	const FBaseWorld World;
	FCoopParisClosedGround Ground;
	Ground.Start(*World.World);
	const int32 All = Ground.GetCount();
	Ground.Step();
	TestEqual(TEXT("nothing changes while nothing falls"), Ground.GetCount(), All);
	const TInlineComponentArray<UBoxComponent*> Parts(World.Actors[0]);
	TArray<UBoxComponent*> Halves;
	int32 Blocks = 0;
	for (UBoxComponent* const Old : Parts)
	{
		if (not Old->bDynamicObstacle || not Old->CanEverAffectNavigation())
		{
			continue;
		}
		++Blocks;
		AddHalves(*World.World, *Old, Halves);
		Old->DestroyComponent();
	}
	if (not TestTrue(TEXT("the first house has a block"), Blocks > 0))
	{
		return false;
	}
	const FVector2D Small(20.0, 20.0);
	const FTransform Place(Halves[0]->GetComponentLocation());
	Ground.Step();
	TestEqual(TEXT("the first fall gives no ground back"), Ground.GetCount(), All);
	Halves[0]->DestroyComponent();
	Ground.Step();
	TestFalse(TEXT("no site on a house that has lost one section"), GetIsClear(*World.World, Place, Small));
	for (UBoxComponent* const Half : Halves)
	{
		if (IsValid(Half))
		{
			Half->DestroyComponent();
		}
	}
	Ground.Step();
	TestEqual(TEXT("the ground is free after the last section"), Ground.GetCount(), All - Blocks);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisClosedGroundHiddenTest, "RTS.Coop.Paris.Enemy.ClosedGroundIsHidden", CoopParisClosedGroundTestsPrivate::Flags)
bool FCoopParisClosedGroundHiddenTest::RunTest(const FString&)
{
	using namespace CoopParisClosedGroundTestsPrivate;
	const FBaseWorld World;
	if (not TestTrue(TEXT("there are houses"), not World.Actors.IsEmpty()))
	{
		return false;
	}
	const FCollisionShape Everything = FCollisionShape::MakeBox(FVector(20000.0, 20000.0, 5000.0));
	const auto CountSeen = [&World, &Everything](const ECollisionChannel Channel)
	{
		TArray<FOverlapResult> Found;
		World.World->OverlapMultiByChannel(Found, Base, FQuat::Identity, Channel, Everything);
		return Found.Num();
	};
	TArray<int32> Before;
	for (int32 Channel = 0; Channel < ECC_OverlapAll_Deprecated; ++Channel)
	{
		Before.Add(CountSeen(static_cast<ECollisionChannel>(Channel)));
	}
	FCoopParisClosedGround Ground;
	Ground.Start(*World.World);
	for (int32 Channel = 0; Channel < ECC_OverlapAll_Deprecated; ++Channel)
	{
		TestEqual(FString::Printf(TEXT("channel %d finds nothing new"), Channel), CountSeen(static_cast<ECollisionChannel>(Channel)), Before[Channel]);
	}

	ADestructableEnvActor* const House = World.Actors[0];
	const int32 All = Ground.GetCount();
	Ground.Step();
	TestEqual(TEXT("nothing goes while the houses stand"), Ground.GetCount(), All);
	TInlineComponentArray<UBoxComponent*> Parts(House);
	const int32 PartsOfHouse = Parts.FilterByPredicate([](const UBoxComponent* const Part)
	{
		return Part->GetDesiredAreaClass() && Part->GetDesiredAreaClass()->IsChildOf<UNavArea_Null>();
	}).Num();
	House->Destroy();
	Ground.Step();
	TestEqual(TEXT("the boxes go with their house"), Ground.GetCount(), All - PartsOfHouse);
	TestTrue(TEXT("a house has boxes"), PartsOfHouse > 0);
	return true;
}

#endif
