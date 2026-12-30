// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGround.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathMeshes.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Environment/Velbert/Death/VelbertDeathCover.h"
#include "RTS_Survival/Environment/Velbert/Death/VelbertDeathRoots.h"
#include "RTS_Survival/Environment/Velbert/Death/VelbertDeathSubsystem.h"
#include "RTS_Survival/Environment/Velbert/Death/VelbertDeathTuning.h"
#include "RTS_Survival/Environment/Velbert/Death/VelbertDemeterSite.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawGrainBloom.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace VelbertDeathTests
{
	constexpr float TickSeconds = 0.1f;
	constexpr float ReferenceHit = 221.4f;
	const FVector Place(2240.f, -1240.f, 0.f);
	const FVector OtherPlace(-19000.f, 9200.f, 0.f);

	/** A game world with a flat floor and two sites, ticked by hand. */
	class FNight
	{
	public:
		FNight()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			AActor* const Floor = World->SpawnActor<AActor>();
			UBoxComponent* const Slab = NewObject<UBoxComponent>(Floor);
			Floor->SetRootComponent(Slab);
			Slab->SetBoxExtent(FVector(60000.f, 60000.f, 100.f));
			Slab->SetWorldLocation(FVector(0.f, 0.f, -100.f));
			Slab->SetCollisionObjectType(ECC_WorldStatic);
			Slab->SetCollisionResponseToAllChannels(ECR_Block);
			Slab->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Slab->RegisterComponent();
			World->InitializeActorsForPlay(FURL());
			World->SetBegunPlay(true);
			Growth = World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
			Death = World->GetSubsystem<UVelbertDeathSubsystem>();
			Tuning = NewObject<UVelbertDeathTuning>(World);
			Tuning->BloomClass = AWarsawGrainBloom::StaticClass();
			Site = Spawn(Place, 1);
			Other = Spawn(OtherPlace, 2);
		}

		~FNight()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		void Run(const float Seconds) const
		{
			for (float Done = 0.f; Done < Seconds - KINDA_SMALL_NUMBER; Done += TickSeconds)
			{
				// Timers run once per engine frame.
				++GFrameCounter;
				World->TimeSeconds += TickSeconds;
				World->GetTimerManager().Tick(TickSeconds);
				Growth->Tick(TickSeconds);
			}
		}

		APurpleDeathTarget* GetTarget() const
		{
			const FPurpleDeathBody* const Body = Growth->FindBody(Site->GetGrowthId());
			return Body != nullptr ? Body->Target.Get() : nullptr;
		}

		float GetCover(const float RadiusCm = 1700.f) const { return Growth->GetCoveredFraction(Place, RadiusCm); }

		UWorld* World = nullptr;
		UPurpleDeathGrowthSubsystem* Growth = nullptr;
		UVelbertDeathSubsystem* Death = nullptr;
		UVelbertDeathTuning* Tuning = nullptr;
		AVelbertDemeterSite* Site = nullptr;
		AVelbertDemeterSite* Other = nullptr;

	private:
		AVelbertDemeterSite* Spawn(const FVector& At, const int32 Number) const
		{
			AVelbertDemeterSite* const New = World->SpawnActorDeferred<AVelbertDemeterSite>(
				AVelbertDemeterSite::StaticClass(), FTransform(At));
			New->Setup(Tuning, Number);
			New->FinishSpawning(FTransform(At));
			return New;
		}
	};
}

constexpr EAutomationTestFlags VelbertDeathTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathLifeTest, "RTS.VelbertDeath.FromBasketToHusk", VelbertDeathTestFlags)

bool FVelbertDeathLifeTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	const FNight Night;
	const UVelbertDeathTuning& Numbers = *Night.Tuning;
	TestEqual(TEXT("two sites are known"), Night.Death->GetSites().Num(), 2);
	TestEqual(TEXT("dark at first"), Night.Site->GetGlow(), 0);
	TestTrue(TEXT("it can be lit"), Night.Site->LightBasket());
	TestTrue(TEXT("brighter than a full lie"), Night.Site->GetGlow() > 100);
	TestNull(TEXT("a salvo on the lie does nothing"), Night.Death->NoteSalvo(Place - FVector(22000.f, 0.f, 0.f)));
	TestNull(TEXT("nor one just outside"), Night.Death->NoteSalvo(Place + FVector(Numbers.SalvoRadiusCm + 100.f, 0.f, 0.f)));
	TestTrue(TEXT("a salvo beside it tears the canister"), Night.Death->NoteSalvo(Place + FVector(1500.f, 0.f, 0.f)) == Night.Site);
	TestEqual(TEXT("the fire is out"), Night.Site->GetGlow(), 0);
	Night.Run(Numbers.WarnSeconds - 0.3f);
	TestEqual(TEXT("nothing grows during the warning"), Night.GetCover(), 0.f);
	Night.Run(1.f);
	TestTrue(TEXT("it lives after the warning"), Night.Site->GetIsGrowing() && Night.Growth->IsCovered(Place));
	Night.Run(25.f);
	TestTrue(TEXT("it covers its reach"), Night.GetCover() > 0.9f);
	TestFalse(TEXT("and stops there"), Night.Growth->IsCovered(Place + FVector(Numbers.ReachCm + 500.f, 0.f, 0.f)));
	Night.Run(Numbers.LifeSeconds - 26.5f);
	TestTrue(TEXT("alive until its time is over"), Night.Site->GetIsGrowing());
	Night.Run(2.f);
	TestTrue(TEXT("starved"), Night.Site->GetState() == EVelbertDemeterState::Dead);
	Night.Run(15.f);
	TestEqual(TEXT("the ground is free again"), Night.GetCover(), 0.f);
	TestFalse(TEXT("used up: no fire"), Night.Site->LightBasket());
	TestNull(TEXT("used up: no second growth"), Night.Death->NoteSalvo(Place));
	TestTrue(TEXT("the other one is untouched"), Night.Other->GetCanLight());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathBasketTest, "RTS.VelbertDeath.BasketBurnsOut", VelbertDeathTestFlags)

bool FVelbertDeathBasketTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	const FNight Night;
	(void)Night.Site->LightBasket();
	TestFalse(TEXT("not twice"), Night.Site->LightBasket());
	Night.Run(Night.Tuning->BurnSeconds - 1.f);
	TestTrue(TEXT("burns for two flights"), Night.Site->GetGlow() > 0);
	Night.Run(2.f);
	TestEqual(TEXT("then it is dark"), Night.Site->GetGlow(), 0);
	TestTrue(TEXT("and can be lit again"), Night.Site->LightBasket());
	Night.Site->PutOutBasket();
	TestTrue(TEXT("put out by hand"), Night.Site->GetCanLight());
	TestTrue(TEXT("shells on their way still find the canister"), Night.Death->NoteSalvo(Place) == Night.Site);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathKillTest, "RTS.VelbertDeath.Hits", VelbertDeathTestFlags)

bool FVelbertDeathKillTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	const FNight Night;
	(void)Night.Death->NoteSalvo(Place);
	Night.Run(Night.Tuning->WarnSeconds + 1.f);
	const FDamageEvent Shell = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	const int32 NumHits = FMath::RoundToInt(Night.Tuning->BloomHits);
	for (int32 Hit = 1; Hit <= NumHits; ++Hit)
	{
		TestTrue(FString::Printf(TEXT("alive before hit %d"), Hit), Night.Site->GetIsGrowing());
		if (APurpleDeathTarget* const Target = Night.GetTarget())
		{
			(void)Target->TakeDamage(ReferenceHit, Shell, nullptr, nullptr);
		}
		Night.Run(TickSeconds);
	}
	TestTrue(TEXT("dead after the last"), Night.Site->GetState() == EVelbertDemeterState::Dead);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathWayOutTest, "RTS.VelbertDeath.WayOut", VelbertDeathTestFlags)

bool FVelbertDeathWayOutTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	// Runners from the middle: the last moment at which a player may give the order, for each speed.
	for (const float Speed : {250.f, 350.f, 500.f})
	{
		float LatestOrder = -1.f;
		for (float Order = 0.f; Order <= 16.f; Order += 0.5f)
		{
			const FNight Night;
			(void)Night.Death->NoteSalvo(Place);
			bool bWasCaught = false;
			for (float Time = 0.f; Time < 26.f && not bWasCaught; Time += TickSeconds)
			{
				Night.Run(TickSeconds);
				const float Gone = FMath::Max(Time - Order, 0.f) * Speed;
				bWasCaught = Night.Growth->IsCovered(Place + FVector(0.f, Gone, 0.f));
			}
			if (bWasCaught)
			{
				break;
			}
			LatestOrder = Order;
		}
		AddInfo(FString::Printf(TEXT("a man at %.0f cm/s who stands at the canister stays clean when he leaves up to %.1f s after it burst"),
		                        Speed, LatestOrder));
		TestTrue(FString::Printf(TEXT("at least 4 s to think at %.0f cm/s"), Speed), LatestOrder >= 4.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathEndTest, "RTS.VelbertDeath.EndAll", VelbertDeathTestFlags)

bool FVelbertDeathEndTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	const FNight Night;
	(void)Night.Death->NoteSalvo(Place);
	Night.Run(Night.Tuning->WarnSeconds + 20.f);
	(void)Night.Other->LightBasket();
	Night.Death->EndAll(false);
	TestTrue(TEXT("the growth dies"), Night.Site->GetState() == EVelbertDemeterState::Dead);
	TestFalse(TEXT("the other fire is out and stays out"), Night.Other->LightBasket() || Night.Other->GetGlow() > 0);
	float Seconds = 0.f;
	while (Night.GetCover() > 0.f && Seconds < 60.f)
	{
		Night.Run(1.f);
		Seconds += 1.f;
	}
	AddInfo(FString::Printf(TEXT("the road is clean %.0f s after EndAll"), Seconds));
	TestTrue(TEXT("long before the column comes (60 s)"), Seconds < 30.f);

	const FNight Early;
	(void)Early.Death->NoteSalvo(Place);
	Early.Run(3.f);
	Early.Death->EndAll(false);
	Early.Run(20.f);
	TestEqual(TEXT("ended during the warning: it never opens"), Early.GetCover(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathStatesTest, "RTS.VelbertDeath.Checkpoints", VelbertDeathTestFlags)

bool FVelbertDeathStatesTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	const FNight Night;
	const auto Set = [](AVelbertDemeterSite* Site, const int32 State, const bool bInstant)
	{
		IVelbertStateful::Execute_SetVelbertState(Site, State, bInstant);
		return IVelbertStateful::Execute_GetVelbertState(Site);
	};
	TestEqual(TEXT("0 changes nothing"), Set(Night.Site, 0, true), 0);
	TestEqual(TEXT("a number from nowhere changes nothing"), Set(Night.Site, 7, true), 0);
	TestEqual(TEXT("lit"), Set(Night.Site, 1, true), 1);
	TestEqual(TEXT("dark again"), Set(Night.Site, 0, true), 0);
	TestEqual(TEXT("husk of an earlier stage"), Set(Night.Other, 3, true), 3);
	TestEqual(TEXT("which stays in play"), Set(Night.Other, 0, false), 3);
	TestFalse(TEXT("and cannot be lit"), Night.Other->LightBasket());
	TestEqual(TEXT("but a checkpoint makes it whole"), Set(Night.Other, 0, true), 0);
	TestTrue(TEXT("ready to be used"), Night.Other->GetCanLight());
	TestEqual(TEXT("alive at once"), Set(Night.Site, 2, true), 2);
	Night.Run(1.f);
	TestTrue(TEXT("without a warning"), Night.Site->GetIsGrowing());
	TestEqual(TEXT("and dead by the mission"), Set(Night.Site, 3, false), 3);
	Night.Run(TickSeconds);
	TestFalse(TEXT("really"), Night.Site->GetIsGrowing());
	Night.Run(20.f);
	TestEqual(TEXT("back to the whole canister"), Set(Night.Site, 0, true), 0);
	TestTrue(TEXT("which works a second time"), Night.Death->NoteSalvo(Place) == Night.Site);
	Night.Run(Night.Tuning->WarnSeconds + 20.f);
	TestTrue(TEXT("with a real growth"), Night.Site->GetIsGrowing() && Night.GetCover() > 0.8f);
	TestEqual(TEXT("a checkpoint in the middle of it"), Set(Night.Site, 0, true), 0);
	Night.Run(20.f);
	TestEqual(TEXT("leaves clean ground"), Night.GetCover(), 0.f);
	return true;
}

namespace VelbertDeathTests
{
	/** What the skin does with the ground at one moment. */
	struct FSkinCount
	{
		int32 NumHurting = 0;
		// Hurts, but no skin is sure to be drawn there.
		int32 NumNaked = 0;
		int32 NumFringe = 0;
		float WidestCm = 0.f;
		float FurthestCm = 0.f;
	};

	FSkinCount CountSkin(const FNight& Night, const UVelbertDeathCover& Cover)
	{
		constexpr float StepCm = 25.f;
		constexpr int32 HalfSteps = 104;
		// The ragged edge of the material only touches harmless ground; this is for the rounding of the shader.
		constexpr float SurelyShown = UVelbertDeathCover::LeastShown + 0.02f;
		const float Time = Night.Growth->GetGrowthTime();
		FSkinCount Count;
		TArray<FVector2D> Hurting, Fringe;
		for (int32 Y = -HalfSteps; Y <= HalfSteps; ++Y)
		{
			for (int32 X = -HalfSteps; X <= HalfSteps; ++X)
			{
				const FVector2D Point = FVector2D(Place) + FVector2D(X + 0.5, Y + 0.5) * StepCm;
				if (Night.Growth->GetField().GetThickness(Point, Time) > 0.f)
				{
					Hurting.Add(Point);
					Count.NumNaked += Cover.GetShownAt(Night.Growth->GetField(), Point, Time, 0.f) < SurelyShown ? 1 : 0;
				}
				else if (Cover.GetShownAt(Night.Growth->GetField(), Point, Time, 1.f) >= UVelbertDeathCover::LeastShown)
				{
					Fringe.Add(Point);
					Count.FurthestCm = FMath::Max(Count.FurthestCm, float(FVector2D::Distance(Point, FVector2D(Place))));
				}
			}
		}
		Count.NumHurting = Hurting.Num();
		Count.NumFringe = Fringe.Num();
		for (int32 Index = 0; Index < Fringe.Num() && not Hurting.IsEmpty(); Index += 2)
		{
			double Nearest = MAX_dbl;
			for (const FVector2D& Point : Hurting)
			{
				Nearest = FMath::Min(Nearest, FVector2D::DistSquared(Point, Fringe[Index]));
			}
			Count.WidestCm = FMath::Max(Count.WidestCm, float(FMath::Sqrt(Nearest)));
		}
		return Count;
	}

	/** @brief Many roots of both kinds, none past its limit, none with a body. */
	void TestRoots(FAutomationTestBase& Test, const FNight& Night, const UVelbertDeathCover& Cover)
	{
		int32 Num = 0;
		double Furthest = 0.0;
		double Shortest = MAX_dbl;
		double Longest = 0.0;
		constexpr int32 NumSectors = 16;
		TSet<int32> Sectors;
		Test.TestEqual(TEXT("both kinds of roots"), Cover.GetRoots().Num(), UVelbertDeathRoots::NumKinds);
		for (const UVelbertDeathRoots* const Roots : Cover.GetRoots())
		{
			Test.TestTrue(TEXT("roots have no body"), Roots->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
			              not Roots->CanEverAffectNavigation());
			Test.TestTrue(TEXT("each kind stands somewhere"), Roots->GetInstanceCount() > 0);
			Num += Roots->GetInstanceCount();
			const double ModelTip = Roots->GetStaticMesh()->GetBoundingBox().Max.X;
			for (int32 Index = 0; Index < Roots->GetInstanceCount(); ++Index)
			{
				FTransform At;
				(void)Roots->GetInstanceTransform(Index, At, true);
				const double Tip = FVector::Dist2D(At.TransformPosition(FVector(ModelTip, 0.0, 0.0)), Place);
				Furthest = FMath::Max(Furthest, Tip);
				const FVector Foot = At.GetLocation() - Place;
				Sectors.Add(FMath::FloorToInt32((FMath::Atan2(Foot.Y, Foot.X) / UE_DOUBLE_TWO_PI + 0.5) * NumSectors) % NumSectors);
				// A root in the middle of the growth would mean that a hole or its death was taken for an edge.
				Test.TestTrue(TEXT("a root stands at the edge"), Foot.Size2D() > 0.7 * Night.Tuning->ReachCm);
				Shortest = FMath::Min(Shortest, ModelTip * At.GetScale3D().X);
				Longest = FMath::Max(Longest, ModelTip * At.GetScale3D().X);
			}
		}
		Test.AddInfo(FString::Printf(TEXT("%d roots, %.1f to %.1f m long with the foot, furthest tip %.1f m"), Num, Shortest / 100.0,
		                             Longest / 100.0, Furthest / 100.0));
		Test.TestTrue(TEXT("many roots, but not too many"), Num >= 50 && Num <= 150);
		Test.TestEqual(TEXT("roots on every side"), Sectors.Num(), NumSectors);
		Test.TestTrue(TEXT("no root past its limit"), Furthest <= UVelbertDeathRoots::FurthestTipCm + 1.0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathSkinTest, "RTS.VelbertDeath.SkinOverAllThatHurts", VelbertDeathTestFlags)

bool FVelbertDeathSkinTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	const FNight Plain;
	(void)Plain.Death->NoteSalvo(Place);
	Plain.Run(Plain.Tuning->WarnSeconds + 5.f);
	TestTrue(TEXT("without a skin of the map the growth keeps its own"), Plain.Death->FindCover(1) == nullptr);

	const FNight Night;
	// Any skin will do here: what the shader draws comes from the same formula as GetShownAt.
	Night.Tuning->CoverMaterial = FPurpleDeathMeshes::FindMaterial(TEXT("M_PD_Ground"));
	(void)Night.Death->NoteSalvo(Place);
	Night.Run(Night.Tuning->WarnSeconds + 0.5f);
	const UVelbertDeathCover* const Cover = Night.Death->FindCover(1);
	TestTrue(TEXT("the skin is there"), Cover != nullptr);
	if (Cover == nullptr)
	{
		return false;
	}
	const auto Check = [this, &Night, Cover](const FString& When)
	{
		const FSkinCount Count = CountSkin(Night, *Cover);
		AddInfo(FString::Printf(TEXT("%s: %d points hurt, %d of them without sure skin, %d harmless ones with skin, widest %.2f m, furthest %.1f m"),
		                        *When, Count.NumHurting, Count.NumNaked, Count.NumFringe, Count.WidestCm / 100.f,
		                        Count.FurthestCm / 100.f));
		TestTrue(When + TEXT(": all ground that hurts has skin"), Count.NumNaked == 0);
		TestTrue(When + TEXT(": nothing past 22 m"), Count.FurthestCm <= UVelbertDeathCover::MostRadiusCm);
		return Count;
	};
	(void)Check(TEXT("0.5 s after the burst"));
	Night.Run(2.f);
	const FSkinCount Young = Check(TEXT("2.5 s"));
	Night.Run(5.f);
	(void)Check(TEXT("7.5 s"));
	Night.Run(32.f);
	const FSkinCount Grown = Check(TEXT("fully grown"));
	TestTrue(TEXT("it spread"), Grown.NumHurting > Young.NumHurting);
	TestRoots(*this, Night, *Cover);
	// Measured between points of a 25 cm grid, so it reads up to half a diagonal more than it is.
	constexpr float GridErrorCm = 18.f;
	TestTrue(TEXT("the fringe is 2 to 3 m at its widest"), Grown.WidestCm >= 200.f && Grown.WidestCm <= 300.f + GridErrorCm);

	for (TActorIterator<APurpleDeathGround> Ground(Night.World); Ground; ++Ground)
	{
		const UPrimitiveComponent* const Tiles = Cast<UPrimitiveComponent>(Ground->GetRootComponent());
		const UMaterialInterface* const TheirSkin = Tiles->GetMaterial(0);
		const UMaterialInterface* const OurSkin = Cover->GetMaterial(0);
		UTexture* Theirs = nullptr;
		UTexture* Ours = nullptr;
		const bool bHaveBoth = IsValid(TheirSkin) && IsValid(OurSkin) &&
			TheirSkin->GetTextureParameterValue(FName(TEXT("Field")), Theirs) &&
			OurSkin->GetTextureParameterValue(FName(TEXT("Field")), Ours);
		TestTrue(TEXT("both read the same field"), bHaveBoth && Theirs != nullptr && Theirs == Ours);
		TestTrue(TEXT("only one of them is drawn"), Cover->GetVisibleFlag() && not Tiles->GetVisibleFlag());
	}

	UPurpleDeathGrowthSubsystem::NoteExplosion(Night.World, Place + FVector(1300.f, 0.f, 0.f), 150.f);
	Night.Run(0.5f);
	const FSkinCount Cut = Check(TEXT("0.5 s after a shell of 15 cm"));
	TestTrue(TEXT("the shell burnt a hole"), Cut.NumHurting < Grown.NumHurting);
	Night.Run(6.f);
	(void)Check(TEXT("6.5 s after it"));

	Night.Death->EndAll(false);
	for (int32 Step = 1; Step <= 6; ++Step)
	{
		Night.Run(1.5f);
		(void)Check(FString::Printf(TEXT("%.1f s after the end"), 1.5f * Step));
	}
	TestRoots(*this, Night, *Cover);
	Night.Run(30.f);
	TestTrue(TEXT("no skin is left"), Night.Death->FindCover(1) == nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathTwoSkinsTest, "RTS.VelbertDeath.SkinHidesNoOtherSite", VelbertDeathTestFlags)

bool FVelbertDeathTwoSkinsTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	const FNight Night;
	UVelbertDeathTuning* const Bare = DuplicateObject<UVelbertDeathTuning>(Night.Tuning, Night.World);
	Night.Tuning->CoverMaterial = FPurpleDeathMeshes::FindMaterial(TEXT("M_PD_Ground"));
	Night.Other->Setup(Bare, 2);
	const auto GetIsAllUnder = [&Night](const TArray<int32>& Numbers)
	{
		TArray<UVelbertDeathCover*> Covers;
		for (const int32 Number : Numbers)
		{
			if (const UVelbertDeathCover* const Cover = Night.Death->FindCover(Number))
			{
				Covers.Add(const_cast<UVelbertDeathCover*>(Cover));
			}
		}
		return UVelbertDeathSubsystem::GetIsAllUnder(*Night.Growth, Covers);
	};
	// Tiles only exist where something can be drawn; there this also looks at what is really shown.
	const auto CheckTiles = [this, &Night](const TCHAR* When, const bool bTheirsShow)
	{
		for (TActorIterator<APurpleDeathGround> Ground(Night.World); Ground; ++Ground)
		{
			const UVelbertDeathCover* const Cover = Night.Death->FindCover(1);
			TestEqual(When, Cast<UPrimitiveComponent>(Ground->GetRootComponent())->GetVisibleFlag(), bTheirsShow);
			TestTrue(TEXT("never both skins"), Cover == nullptr || Cover->GetVisibleFlag() != bTheirsShow);
		}
	};
	(void)Night.Death->NoteSalvo(Place);
	Night.Run(Night.Tuning->WarnSeconds + 5.f);
	TestNotNull(TEXT("the first site has a skin"), Night.Death->FindCover(1));
	TestTrue(TEXT("alone it takes over"), GetIsAllUnder({1}));
	TestFalse(TEXT("not without a skin that is ready"), GetIsAllUnder({}));
	CheckTiles(TEXT("the growth's own tiles make room"), false);

	(void)Night.Death->NoteSalvo(OtherPlace);
	Night.Run(Bare->WarnSeconds + 5.f);
	TestTrue(TEXT("both grow"), Night.Site->GetIsGrowing() && Night.Other->GetIsGrowing());
	TestNull(TEXT("the second site has no skin"), Night.Death->FindCover(2));
	TestFalse(TEXT("so the growth's own tiles have to show"), GetIsAllUnder({1}));
	CheckTiles(TEXT("the growth's own tiles are back"), true);

	Night.Other->End(false);
	Night.Run(Night.Tuning->WarnSeconds + 20.f);
	TestTrue(TEXT("when the second one is gone the skin takes over again"), Night.Site->GetIsGrowing() && GetIsAllUnder({1}));
	CheckTiles(TEXT("the growth's own tiles make room again"), false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathShortWarningTest, "RTS.VelbertDeath.SkinAfterShortWarning", VelbertDeathTestFlags)

bool FVelbertDeathShortWarningTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	for (const float WarnSeconds : {0.1f, 1.f})
	{
		const FNight Night;
		Night.Tuning->CoverMaterial = FPurpleDeathMeshes::FindMaterial(TEXT("M_PD_Ground"));
		Night.Tuning->WarnSeconds = WarnSeconds;
		(void)Night.Death->NoteSalvo(Place);
		Night.Run(WarnSeconds + 0.3f);
		const UVelbertDeathCover* const Cover = Night.Death->FindCover(1);
		TestTrue(TEXT("it grows"), Night.Site->GetIsGrowing());
		TestTrue(FString::Printf(TEXT("all ground is known at the opening after a warning of %.1f s"), WarnSeconds),
		         Cover != nullptr && Cover->GetInstanceCount() > 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertDeathNavigationTest, "RTS.VelbertDeath.LeavesNavigationAlone", VelbertDeathTestFlags)

bool FVelbertDeathNavigationTest::RunTest(const FString& Parameters)
{
	using namespace VelbertDeathTests;
	const FNight Night;
	(void)Night.Death->NoteSalvo(Place);
	Night.Run(Night.Tuning->WarnSeconds + 25.f);
	int32 NumBlocking = 0;
	const auto Count = [&NumBlocking, this](const AActor* Actor)
	{
		if (not IsValid(Actor))
		{
			return;
		}
		Actor->ForEachComponent<UPrimitiveComponent>(false, [&NumBlocking, Actor, this](const UPrimitiveComponent* Part)
		{
			if (Part->CanEverAffectNavigation())
			{
				++NumBlocking;
				AddInfo(Actor->GetName() + TEXT(" ") + Part->GetName());
			}
		});
	};
	Count(Night.GetTarget());
	Count(Night.Site->GetBloom());
	TestNotNull(TEXT("the target stands"), Night.GetTarget());
	TestEqual(TEXT("parts of the growth that cut the navigation"), NumBlocking, 0);
	return true;
}

#endif
