// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathField.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGround.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathMeshes.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathOrganism.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathSpineView.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace PurpleDeathSpineTests
{
	const FName Nest(TEXT("Nest_Arc"));
	constexpr float TickSeconds = 0.1f;
	constexpr float ReachCm = 7000.f;
	constexpr float FrontCmPerSecond = 120.f;

	/** Two worlds, a host and a guest that gets every row of the host. */
	class FTwoWorlds
	{
	public:
		FTwoWorlds()
		{
			Host = Make();
			Guest = Make();
			Growth(Host).OnHostEvent.AddLambda([this](const TConstArrayView<uint8> Row)
			{
				bAllRead &= Growth(Guest).ApplyHostEvent(Row);
				++NumRows;
				NumBytes += Row.Num();
			});
		}

		~FTwoWorlds()
		{
			for (UWorld* const World : {Host, Guest})
			{
				World->DestroyWorld(false);
				GEngine->DestroyWorldContext(World);
			}
		}

		static UPurpleDeathGrowthSubsystem& Growth(const UWorld* World)
		{
			return *World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
		}

		void Run(const float Seconds) const
		{
			for (float Done = 0.f; Done < Seconds; Done += TickSeconds)
			{
				Growth(Host).Tick(TickSeconds);
				Growth(Guest).Tick(TickSeconds);
			}
		}

		UWorld* Host = nullptr;
		UWorld* Guest = nullptr;
		bool bAllRead = true;
		int32 NumRows = 0;
		int32 NumBytes = 0;

	private:
		static UWorld* Make()
		{
			UWorld* const World = UWorld::CreateWorld(EWorldType::Game, false);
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
			return World;
		}
	};

	TArray<uint16> GetRoots(const UPurpleDeathGrowthSubsystem& Growth)
	{
		TArray<uint16> Roots;
		for (const FPurpleDeathSpine& Spine : Growth.GetSpines().GetAll())
		{
			if (Spine.bIsRoot && not Spine.GetIsDying())
			{
				Roots.Add(Spine.Id);
			}
		}
		return Roots;
	}

	FString Describe(const UPurpleDeathGrowthSubsystem& Growth)
	{
		TArray<FString> Lines;
		for (const FPurpleDeathSpine& Spine : Growth.GetSpines().GetAll())
		{
			Lines.Add(FString::Printf(TEXT("%d/%d/%d/%d/%d/%.1f,%.1f,%.1f/%.2f/%.1f"), Spine.Id, int32(Spine.Kind), Spine.bIsRoot, Spine.bIsQuick, Spine.bComesBack,
			                          Spine.Location.X, Spine.Location.Y, Spine.Location.Z, Spine.StartTime,
			                          FMath::Min(Spine.DeathTime, 99999.f)));
		}
		Lines.Sort();
		return FString::Join(Lines, TEXT(" "));
	}

	/** Shoots the target that stands on this spine. */
	bool Shoot(const UWorld* World, const FPurpleDeathSpine& Spine, const float Damage)
	{
		APurpleDeathTarget* const Target = FTwoWorlds::Growth(World).GetSpineHost().FindTarget(Spine.Id);
		if (IsValid(Target))
		{
			(void)Target->TakeDamage(Damage, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
			return true;
		}
		return false;
	}
}

constexpr EAutomationTestFlags PurpleDeathSpineTestFlags =
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineRowTest, "RTS.PurpleDeath.Spines.Rows", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpineRowTest::RunTest(const FString& Parameters)
{
	FPurpleDeathOp Attack;
	Attack.Type = EPurpleDeathOp::SpineAttack;
	Attack.Time = 71.3f;
	Attack.Thorn.Id = 513;
	Attack.Thorn.AttackTime = 71.45f;
	Attack.Thorn.Yaw = 123.f;
	for (int32 Needle = 0; Needle < FPurpleDeathSpine::NumNeedles; ++Needle)
	{
		Attack.Thorn.Needles.Add({3500.f - Needle * 200.f, -300.f + Needle * 50.f});
	}
	TArray<uint8> Row;
	Attack.Encode(Row);
	AddInfo(FString::Printf(TEXT("a volley is a row of %d bytes"), Row.Num()));
	TestTrue(TEXT("a volley is small"), Row.Num() <= 40);
	FPurpleDeathOp Read;
	TestTrue(TEXT("reads its own row"), FPurpleDeathOp::Decode(Row, Read));
	TestTrue(TEXT("same attack"), Read.Thorn.Id == 513 && Read.Thorn.AttackTime == 71.45f && Read.Thorn.Needles.Num() == 9 &&
		FMath::IsNearlyEqual(FRotator::NormalizeAxis(Read.Thorn.Yaw), 123.f, 0.1f));
	TestTrue(TEXT("needle within 10 cm"), FMath::Abs(Read.Thorn.Needles[8].ReachCm - 1900.f) <= 10.f &&
		FMath::Abs(Read.Thorn.Needles[8].RiseCm - 100.f) <= 5.f);
	for (int32 Length = 0; Length < Row.Num(); ++Length)
	{
		TestFalse(TEXT("a cut off row is refused"), FPurpleDeathOp::Decode(MakeArrayView(Row.GetData(), Length), Read));
	}

	FPurpleDeathOp Grow;
	Grow.Type = EPurpleDeathOp::SpineGrow;
	Grow.Location = FVector(-23456.f, 98765.f, -321.f);
	Grow.Thorn.Id = 7;
	Grow.Thorn.Kind = EPurpleDeathSpineKind::Quill;
	Grow.Thorn.bIsRoot = true;
	Grow.Thorn.bIsQuick = true;
	Grow.Thorn.Source = 3;
	Grow.Encode(Row);
	TestTrue(TEXT("reads a new spine"), FPurpleDeathOp::Decode(Row, Read) && Read.Thorn.bIsRoot && Read.Thorn.bIsQuick && Read.Thorn.Source == 3 &&
		Read.Thorn.Kind == EPurpleDeathSpineKind::Quill && FVector::Dist(Read.Location, Grow.Location) < 10.f);

	FPurpleDeathOp Devour;
	Devour.Type = EPurpleDeathOp::Devour;
	Devour.Payload = {1, 2, 3, 250};
	Devour.Encode(Row);
	TestTrue(TEXT("passes bytes on"), FPurpleDeathOp::Decode(Row, Read) && Read.Payload == Devour.Payload);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpinePoseTest, "RTS.PurpleDeath.Spines.Poses", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpinePoseTest::RunTest(const FString& Parameters)
{
	FPurpleDeathSpineSet Set;
	FPurpleDeathSpineRow Row;
	Row.Id = 1;
	Row.Kind = EPurpleDeathSpineKind::Lancet;
	Set.Grow(Row, FVector::ZeroVector, 100.f);
	const auto Pose = [&Set](const uint16 Id, const float Time) { return FPurpleDeathSpineSet::GetPose(*Set.Find(Id), Time); };
	TestTrue(TEXT("first the ground swells and tips feel through it"), Pose(1, 100.5f).bHasBulge && Pose(1, 100.5f).Out <= 0.f &&
		Pose(1, 100.5f).Frame > 58.f && Pose(1, 100.5f).Frame < 82.f);
	TestTrue(TEXT("hurts when the thorns are out"), FMath::IsNearlyEqual(Pose(1, 100.9f).Frame, 3.f, 0.1f));
	TestTrue(TEXT("holds"), Pose(1, 103.f).Frame >= 83.f && Pose(1, 103.f).Frame <= 170.f);
	TestFalse(TEXT("gone"), Pose(1, 104.7f).bIsSeen);

	Row.Id = 2;
	Row.Kind = EPurpleDeathSpineKind::Scythe;
	Row.Source = 0;
	Set.Grow(Row, FVector(1000.f, 0.f, 0.f), 200.f);
	TestEqual(TEXT("one stands"), Set.CountStanding(), 1);
	TestTrue(TEXT("idle after it came out"), FMath::IsNearlyEqual(Pose(2, 203.1f).Frame, 322.f, 0.1f));
	Row.AttackTime = Set.Find(2)->RestTime + 7.f;
	Row.Yaw = 90.f;
	const float YawBefore = Set.Find(2)->GetYaw(Row.AttackTime - 0.001f);
	Set.Attack(Row);
	TestTrue(TEXT("turns from where it looked"), FMath::Abs(FMath::FindDeltaAngleDegrees(YawBefore, Set.Find(2)->GetYaw(Row.AttackTime))) < 0.5f);
	TestTrue(TEXT("looks at the victim when it cuts"), FMath::IsNearlyEqual(Set.Find(2)->GetYaw(Row.AttackTime + 1.4f), 90.f, 0.1f));
	TestTrue(TEXT("blade frame at the blow"), FMath::IsNearlyEqual(Pose(2, Row.AttackTime + 1.4f).Frame, 210.f, 0.1f));
	TestTrue(TEXT("rests again"), FMath::IsNearlyEqual(Pose(2, Row.AttackTime + 2.6f).Frame, 322.f, 0.1f));

	Set.DieWithSource(0, FVector::ZeroVector, 300.f);
	TestTrue(TEXT("dies one second after a nest 10 m away"), FMath::IsNearlyEqual(Set.Find(2)->DeathTime, 301.f, 0.01f));
	TestTrue(TEXT("dries out"), Pose(2, 302.f).Wither > 0.f && not Pose(2, 302.f).bIsStump);
	TestTrue(TEXT("leaves a stump"), Pose(2, 304.f).bIsStump);
	TestTrue(TEXT("the lancet is forgotten first"), Set.Prune(310.f) && Set.GetAll().Num() == 1);
	TestTrue(TEXT("then the stump"), Set.Prune(317.f) && Set.GetIsEmpty());
	for (int32 Id = 1; Id < 2 * FPurpleDeathSpineSet::MaxSpines; ++Id)
	{
		Row.Id = uint16(Id);
		Set.Grow(Row, FVector::ZeroVector, 0.f);
	}
	TestEqual(TEXT("never more than the limit"), Set.GetAll().Num(), FPurpleDeathSpineSet::MaxSpines);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathTuskWarningTest, "RTS.PurpleDeath.Spines.TuskWarning", PurpleDeathSpineTestFlags)

bool FPurpleDeathTuskWarningTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	constexpr float Warning = 3.6f;
	constexpr float Tolerance = TickSeconds + 0.05f;
	const FTwoWorlds Map;
	const FTwoWorlds Later;
	UPurpleDeathGrowthSubsystem& Host = FTwoWorlds::Growth(Map.Host);
	// Somebody who comes back in the middle of the warning.
	UPurpleDeathGrowthSubsystem& Returned = FTwoWorlds::Growth(Later.Guest);
	Host.SetDangerous(true);
	(void)Host.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	Map.Run(45.f);
	Host.GrowSpineForTest(int32(EPurpleDeathSpineKind::Tusk), FVector(1500.f, 0.f, 0.f));
	const FPurpleDeathSpine First = Host.GetSpines().GetAll().Last();
	if (not TestTrue(TEXT("a tusk"), First.Kind == EPurpleDeathSpineKind::Tusk))
	{
		return true;
	}
	const UPurpleDeathGrowthSubsystem* const Sides[] = {&Host, &FTwoWorlds::Growth(Map.Guest), &Returned};
	float OutAfter[] = {0.f, 0.f, 0.f};
	float StruckAfter = 0.f;
	float LastSwell = 0.f;
	for (float Done = 0.f; Done < Warning + 1.f; Done += TickSeconds)
	{
		Map.Run(TickSeconds);
		Returned.Tick(TickSeconds);
		if (Done > 0.5f * Warning && Returned.GetSpines().GetIsEmpty())
		{
			TArray<uint8> State;
			Host.CaptureState(State);
			TestTrue(TEXT("reads the state"), Returned.ApplyState(State));
		}
		for (int32 Side = 0; Side < UE_ARRAY_COUNT(Sides); ++Side)
		{
			const FPurpleDeathSpine* const Tusk = Sides[Side]->GetSpines().Find(First.Id);
			if (Tusk == nullptr)
			{
				TestTrue(TEXT("only the one who is away does not see it"), Side == 2 && Done <= 0.6f * Warning);
				continue;
			}
			const FPurpleDeathSpinePose Pose = FPurpleDeathSpineSet::GetPose(*Tusk, Sides[Side]->GetGrowthTime());
			TestTrue(TEXT("the ground rises until it comes out"), Pose.bIsSeen || Pose.bHasBulge);
			// Its tip feels through the ground before; that is not the hit.
			OutAfter[Side] = Pose.bIsSeen && Pose.Out > 0.f && OutAfter[Side] == 0.f ? Sides[Side]->GetGrowthTime() - Tusk->StartTime : OutAfter[Side];
		}
		const FPurpleDeathSpine& Tusk = *Host.GetSpines().Find(First.Id);
		const float Swell = FPurpleDeathSpineSet::GetPose(Tusk, Host.GetGrowthTime()).BulgeFrame;
		TestTrue(TEXT("the ground never sinks before the hit"), Swell >= LastSwell);
		LastSwell = Swell;
		StruckAfter = Tusk.bHasStruck && StruckAfter == 0.f ? Host.GetGrowthTime() - Tusk.StartTime : StruckAfter;
	}
	TestTrue(TEXT("no hit before the warning ends"), StruckAfter >= Warning);
	TestTrue(TEXT("and none later"), StruckAfter > 0.f && StruckAfter < Warning + Tolerance);
	for (const float Out : OutAfter)
	{
		TestTrue(TEXT("comes out at the same moment for everybody"), Out >= PurpleDeathSpineTimes::TuskBulge && Out < PurpleDeathSpineTimes::TuskBulge + Tolerance);
	}
	const auto GetSwell = [&First](const float Age) { return FPurpleDeathSpineSet::GetPose(First, First.StartTime + Age).BulgeFrame; };
	constexpr float OldSwellPerSecond = 45.f / 2.5f;
	TestTrue(TEXT("rises in the first second"), GetSwell(0.5f) > 1.f && GetSwell(1.f) > GetSwell(0.5f));
	for (const float BeforeOut : {1.5f, 1.f, 0.5f, 0.1f})
	{
		TestTrue(TEXT("the end of the warning is as it was"),
		         FMath::IsNearlyEqual(GetSwell(PurpleDeathSpineTimes::TuskBulge - BeforeOut), 45.f - BeforeOut * OldSwellPerSecond, 0.05f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathTuskFlanksTest, "RTS.PurpleDeath.Spines.TuskFlanks", PurpleDeathSpineTestFlags)

bool FPurpleDeathTuskFlanksTest::RunTest(const FString& Parameters)
{
	constexpr float Tolerance = 60.f;
	const FVector2D HalfSize(330.f, 150.f);
	const FVector Middle(1000.f, -500.f, 40.f);
	for (const float HullYaw : {0.f, 70.f, 215.f})
	{
		for (const float Side : {-1.f, 1.f})
		{
			const FRotator Hull(0.f, HullYaw, 0.f);
			FPurpleDeathSpine Tusk;
			Tusk.Kind = EPurpleDeathSpineKind::Tusk;
			Tusk.Location = Middle + Hull.RotateVector(FVector(-0.75f * HalfSize.X, 0.85f * Side * HalfSize.Y, 0.f));
			Tusk.RestYaw = HullYaw - 90.f * Side;
			TestEqual(TEXT("none without a hull"), FPurpleDeathTuskHull::GetFlanks(Tusk).Num(), 0);
			Tusk.Variant = FPurpleDeathTuskHull::Pack(Side > 0.f, HalfSize);
			const auto Flanks = FPurpleDeathTuskHull::GetFlanks(Tusk);
			if (not TestEqual(TEXT("front and both sides"), Flanks.Num(), FPurpleDeathTuskHull::NumFlanks))
			{
				return false;
			}
			const FVector Front = Hull.UnrotateVector(Flanks[0] - Middle);
			const FVector Right = Hull.UnrotateVector(Flanks[1] - Middle);
			const FVector Left = Hull.UnrotateVector(Flanks[2] - Middle);
			TestTrue(TEXT("in front of the hull"), Front.Equals(FVector(HalfSize.X + 60.f, 0.f, 0.f), Tolerance));
			TestTrue(TEXT("at its right"), Right.Equals(FVector(0.f, HalfSize.Y + 60.f, 0.f), Tolerance));
			TestTrue(TEXT("at its left"), Left.Equals(FVector(0.f, -HalfSize.Y - 60.f, 0.f), Tolerance));
		}
	}
	TestTrue(TEXT("well up after half a second"), FPurpleDeathTuskHull::GetFlankFrame(0.f, 0.5f) > 20.f);
	TestEqual(TEXT("then goes with the foot"), FPurpleDeathTuskHull::GetFlankFrame(70.f, 9.f), 70.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineOffTest, "RTS.PurpleDeath.Spines.OffByDefault", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpineOffTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	const FTwoWorlds Map;
	UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
	(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	const float Before = Growth.FindBody(Nest)->Target->GetMaxHealth();
	TestEqual(TEXT("with the health it always had"), Before,
	          UPurpleDeathGrowthSettings::HitsToHealth(UPurpleDeathGrowthSettings::Get().Normal.NestHits));
	APurpleDeathTarget& Safe = *Growth.FindBody(Nest)->Target;
	const auto GetLoss = [&Safe](const ERTSDamageType Type)
	{
		const float Health = Safe.GetHealth();
		(void)Safe.TakeDamage(20.f, FRTSWeaponHelpers::MakeBasicDamageEvent(Type), nullptr, nullptr);
		return Health - Safe.GetHealth();
	};
	// Fire only heats a cold target, as on every unit; from here on each hit costs health.
	constexpr float Heat = 100.f;
	(void)Safe.TakeDamage(Heat, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Fire), nullptr, nullptr);
	const float FireLoss = GetLoss(ERTSDamageType::Fire);
	TestTrue(TEXT("a hit of fire costs health"), FireLoss > 0.f);
	TestEqual(TEXT("without danger fire does what it always did"), FireLoss, GetLoss(ERTSDamageType::Kinetic), 0.5f);
	Map.Run(60.f);
	TestFalse(TEXT("nobody switched it on"), Growth.GetIsDangerous());
	TestTrue(TEXT("no spine"), Growth.GetSpines().GetIsEmpty());
	TestEqual(TEXT("nothing is counted"), Growth.GetCoveredSquareMetres(), 0.f);
	const UPurpleDeathGrowthSettings& Settings = UPurpleDeathGrowthSettings::Get();
	TestTrue(TEXT("beginners meet one ambusher at a time, rarely"), Settings.NewToRTS.bAmbushes &&
		Settings.NewToRTS.MostAmbushers == 1 && Settings.NewToRTS.AmbushSeconds >= 15.f);
	TestTrue(TEXT("on from normal, at most three"), Settings.Normal.bAmbushes && Settings.Hard.bAmbushes &&
		Settings.Brutal.bAmbushes && Settings.Brutal.MostAmbushers == 3);
	TestEqual(TEXT("the nest keeps its health"), Growth.FindBody(Nest)->Target->GetMaxHealth(), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineAmbushTest, "RTS.PurpleDeath.Spines.Ambush", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpineAmbushTest::RunTest(const FString& Parameters)
{
	// The numbers as built, whatever the ini says.
	const FPurpleDeathDifficulty Normal;
	const TArray<FIntVector> Groups = {{3, 0, 6000}, {4, 3, 6000}, {6, 5, 4000}, {10, 6, 3000}};
	for (const FIntVector& Group : Groups)
	{
		TestEqual(*FString::Printf(TEXT("%d units, at once"), Group.X), Normal.GetMostAmbushers(Group.X), Group.Y);
		TestEqual(*FString::Printf(TEXT("%d units, seconds"), Group.X), Normal.GetAmbushSeconds(Group.X), Group.Z / 1000.f, 0.001f);
	}
	const UPurpleDeathGrowthSettings& Settings = UPurpleDeathGrowthSettings::Get();
	TestEqual(TEXT("three meet none on hard"), Settings.Hard.GetMostAmbushers(3), 0);
	TestEqual(TEXT("three meet none on brutal"), Settings.Brutal.GetMostAmbushers(3), 0);
	for (const int32 NumUnits : {1, 4, 10})
	{
		TestEqual(TEXT("beginners meet one at a time"), Settings.NewToRTS.GetMostAmbushers(NumUnits), 1);
		TestEqual(TEXT("beginners, seconds"), Settings.NewToRTS.GetAmbushSeconds(NumUnits), 15.f, 0.001f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineLooksTest, "RTS.PurpleDeath.Spines.Looks", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpineLooksTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* const Part : {TEXT("NestBud"), TEXT("NestBody"), TEXT("NestFlap"), TEXT("NestHusk"), TEXT("Boil"), TEXT("HeartBody"),
	                                TEXT("HeartCore"), TEXT("HeartShell"), TEXT("HeartHusk"), TEXT("ArterySegment"), TEXT("ArteryWeakSpot")})
	{
		const FString Name = FString::Printf(TEXT("Organisms/MI_PD_%sWet"), Part);
		TestNotNull(*Name, FPurpleDeathMeshes::FindMaterial(*Name));
	}
	constexpr float JerkEnds = 0.12f;
	constexpr float Later = 30.f;
	const auto GetClench = [](const int32 Wounds, const float Seconds) { return APurpleDeathOrganism::GetClench(Wounds, Seconds); };
	TestEqual(TEXT("a healthy nest is wide"), GetClench(0, Later), 0.f);
	TestEqual(TEXT("at half its health it jerks together"), GetClench(1, JerkEnds), 1.f);
	TestTrue(TEXT("and stays narrower"), GetClench(1, Later) > 0.f && GetClench(1, Later) < GetClench(2, Later));
	TestEqual(TEXT("the second jerk starts where the first ended"), GetClench(2, 0.f), GetClench(1, Later));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineRootTest, "RTS.PurpleDeath.Spines.Roots", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpineRootTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	const FTwoWorlds Map;
	UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
	UPurpleDeathGrowthSubsystem& Guest = FTwoWorlds::Growth(Map.Guest);
	const UPurpleDeathGrowthSettings& Settings = UPurpleDeathGrowthSettings::Get();
	TestTrue(TEXT("a flamethrower burns a root from outside its reach"), FPurpleDeathSpineHost::GetScytheReachCm(Settings.Spines, true) <
		DeveloperSettings::GameBalance::Ranges::LightFlameRange);
	TestTrue(TEXT("a free one reaches further"), FPurpleDeathSpineHost::GetScytheReachCm(Settings.Spines, false) >
		FPurpleDeathSpineHost::GetScytheReachCm(Settings.Spines, true));
	FPurpleDeathSpine Drawn;
	Drawn.Kind = EPurpleDeathSpineKind::Scythe;
	TestEqual(TEXT("a free scythe has its full size"), Drawn.GetSize(), 1.f);
	Drawn.bIsRoot = true;
	constexpr float Alike = 0.05f;
	const float ReachShare = FPurpleDeathSpineHost::GetScytheReachCm(Settings.Spines, true) /
		FPurpleDeathSpineHost::GetScytheReachCm(Settings.Spines, false);
	TestTrue(TEXT("a root scythe is drawn as far as it hits"), FMath::IsNearlyEqual(Drawn.GetSize(), ReachShare, Alike));
	Drawn.Kind = EPurpleDeathSpineKind::Quill;
	TestEqual(TEXT("a root quill keeps its size"), Drawn.GetSize(), 1.f);
	Growth.SetDangerous(true);
	TestTrue(TEXT("the guest knows"), Guest.GetIsDangerous());
	(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	const FPurpleDeathBody& Body = *Growth.FindBody(Nest);
	const float Own = Body.Target->GetMaxHealth();
	const float Safe = UPurpleDeathGrowthSettings::HitsToHealth(Settings.Normal.NestHits);
	TestTrue(TEXT("a dangerous nest is tougher"), FMath::IsNearlyEqual(Own, Safe * Settings.Normal.DangerousNestMlt, 1.f));
	const int32 Wanted = Settings.Normal.RootSpines;
	Map.Run(16.f);
	TestTrue(TEXT("three roots while the nest opens"), GetRoots(Growth).Num() >= 3);
	TestEqual(TEXT("nothing else yet"), Growth.GetSpines().GetAll().Num(), GetRoots(Growth).Num());
	Map.Run(14.f);
	TestEqual(TEXT("all within half a minute"), GetRoots(Growth).Num(), Wanted);
	Map.Run(29.f);
	const TArray<uint16> Roots = GetRoots(Growth);
	TestEqual(TEXT("all roots stand"), Roots.Num(), Wanted);
	const float Share = Settings.Spines.RootHealthShare;
	TestTrue(TEXT("each adds its part"), FMath::IsNearlyEqual(Body.Target->GetMaxHealth(), Own * (1.f + Share * Wanted), 1.f));
	TestTrue(TEXT("also to what is left"), FMath::IsNearlyEqual(Body.Target->GetHealth(), Body.Target->GetMaxHealth(), 1.f));
	for (const uint16 Id : Roots)
	{
		const float Distance = FVector::Dist2D(Growth.GetSpines().Find(Id)->Location, Body.Location);
		TestTrue(TEXT("8 to 22 m from the nest"), Distance > 800.f && Distance < 2200.f);
	}
	TestEqual(TEXT("the guest has the same spines"), Describe(Guest), Describe(Growth));
	for (const uint16 Id : Roots)
	{
		const FPurpleDeathSpine& Root = *Growth.GetSpines().Find(Id);
		const APurpleDeathTarget* const Target = Growth.GetSpineHost().FindTarget(Id);
		TestTrue(TEXT("a root scythe has the small target"), IsValid(Target) &&
			Target->IsA<APurpleDeathRootScytheTarget>() == (Root.Kind == EPurpleDeathSpineKind::Scythe));
	}
	TestTrue(TEXT("smaller than that of a free one"), GetDefault<APurpleDeathRootScytheTarget>()->GetHalfSize().Z <
		GetDefault<APurpleDeathScytheTarget>()->GetHalfSize().Z);

	const auto GetLossOf = [](APurpleDeathTarget& Target, const ERTSDamageType Type, const float Damage)
	{
		const float Before = Target.GetHealth();
		(void)Target.TakeDamage(Damage, FRTSWeaponHelpers::MakeBasicDamageEvent(Type), nullptr, nullptr);
		return Before - Target.GetHealth();
	};
	constexpr float Burned = 20.f;
	{
		// Looked up each time: the list may move while the growth runs.
		const auto GetMayAttack = [&Growth](const uint16 Id)
		{
			return Growth.GetSpines().Find(Id)->GetMayAttack(Growth.GetGrowthTime(), 0.f);
		};
		APurpleDeathTarget& Target = *Growth.GetSpineHost().FindTarget(Roots[0]);
		(void)GetLossOf(Target, ERTSDamageType::Kinetic, Burned);
		Map.Run(0.2f);
		TestTrue(TEXT("a shell does not stop its blows"), GetMayAttack(Roots[0]));
		(void)GetLossOf(Target, ERTSDamageType::Fire, Burned);
		Map.Run(0.2f);
		TestFalse(TEXT("fire does"), GetMayAttack(Roots[0]));
		TestTrue(TEXT("only the one that burns"), GetMayAttack(Roots[1]));
		Map.Run(Settings.Spines.SpineBurnSeconds);
		TestTrue(TEXT("and not for long"), GetMayAttack(Roots[0]));
	}
	// Enough to heat a cold target, also behind the shield of the roots; before that fire costs no health.
	constexpr float Heat = 60.f;
	constexpr float NestHeat = 600.f;
	APurpleDeathTarget& RootTarget = *Growth.GetSpineHost().FindTarget(Roots[0]);
	(void)GetLossOf(RootTarget, ERTSDamageType::Fire, Heat);
	const float RootLoss = GetLossOf(RootTarget, ERTSDamageType::Kinetic, Burned);
	TestEqual(TEXT("fire burns a root faster than shells of the same damage"), GetLossOf(RootTarget, ERTSDamageType::Fire, Burned),
	          RootLoss * Settings.Spines.SpineFlameMlt, 0.5f);
	(void)GetLossOf(*Body.Target, ERTSDamageType::Fire, NestHeat);
	const float NestFireLoss = GetLossOf(*Body.Target, ERTSDamageType::Fire, Burned);
	TestTrue(TEXT("fire costs the nest health"), NestFireLoss > 0.f);
	TestEqual(TEXT("but no more than shells do"), NestFireLoss, GetLossOf(*Body.Target, ERTSDamageType::Kinetic, Burned), 0.5f);
	Body.Target->SetHealthPoints(Body.Target->GetMaxHealth(), Body.Target->GetMaxHealth());

	const auto GetLoss = [&Body](const float Damage)
	{
		const float Before = Body.Target->GetHealth();
		(void)Body.Target->TakeDamage(Damage, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
		return Before - Body.Target->GetHealth();
	};
	constexpr float Tried = 100.f;
	const float Shield = FMath::Min(Settings.Spines.RootShield * Wanted, Settings.Spines.MostRootShield);
	TestTrue(TEXT("the roots take the hits off the nest"), FMath::IsNearlyEqual(GetLoss(Tried), Tried * (1.f - Shield), 0.5f));
	Body.Target->SetHealthPoints(Body.Target->GetMaxHealth(), Body.Target->GetMaxHealth());

	const float Lethal = 5000.f;
	TestTrue(TEXT("a root can be shot"), Shoot(Map.Host, *Growth.GetSpines().Find(Roots[0]), Lethal));
	TestTrue(TEXT("its part is gone at once"), FMath::IsNearlyEqual(Body.Target->GetHealth(), Own * (1.f + Share * (Wanted - 1)), 1.f));
	const float ShieldLeft = FMath::Min(Settings.Spines.RootShield * (Wanted - 1), Settings.Spines.MostRootShield);
	TestTrue(TEXT("and it takes no more hits"), FMath::IsNearlyEqual(GetLoss(Tried), Tried * (1.f - ShieldLeft), 0.5f));
	TestTrue(TEXT("dying on the guest too"), Guest.GetSpines().Find(Roots[0])->GetIsDying());

	// Almost dead: the next root takes more than there is.
	Body.Target->SetHealthPoints(Body.Target->GetMaxHealth(), Own * 0.1f);
	(void)Shoot(Map.Host, *Growth.GetSpines().Find(Roots[1]), Lethal);
	TestTrue(TEXT("losing a root never kills"), Growth.GetHealthShare(Nest) > 0.f && Body.Target->GetHealth() > 0.f);
	TestTrue(TEXT("healing stops at the maximum"), Growth.HealBody(Nest, 10.f) &&
		Body.Target->GetHealth() <= Body.Target->GetMaxHealth() + 0.1f);

	Map.Run(Settings.Normal.GetRootReturnSeconds(0, Settings.Spines.RootReturnSeconds) - 5.f);
	TestEqual(TEXT("no root comes back at once"), GetRoots(Growth).Num(), Wanted - 2);
	Map.Run(8.f);
	TestEqual(TEXT("then one does"), GetRoots(Growth).Num(), Wanted - 1);
	constexpr float NearlyDead = 0.3f;
	Body.Target->SetHealthPoints(Body.Target->GetMaxHealth(), Body.Target->GetMaxHealth() * NearlyDead);
	Map.Run(Settings.Spines.RootPauseSeconds + 15.f);
	TestEqual(TEXT("none to a nest that is nearly dead"), GetRoots(Growth).Num(), Wanted - 1);
	Body.Target->SetHealthPoints(Body.Target->GetMaxHealth(), Body.Target->GetMaxHealth());
	Map.Run(10.f);
	TestEqual(TEXT("then the next"), GetRoots(Growth).Num(), Wanted);
	TestTrue(TEXT("and the health with them"), FMath::IsNearlyEqual(Body.Target->GetMaxHealth(), Own * (1.f + Share * Wanted), 1.f));
	Growth.KillGrowth(Nest);
	TestEqual(TEXT("all die with the nest"), Growth.GetSpines().CountStanding(), 0);
	Map.Run(0.3f);
	TestEqual(TEXT("and cannot be shot any more"), Growth.GetSpineHost().GetNumTargets(), 0);
	TestTrue(TEXT("the guest read every row"), Map.bAllRead);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineReturnTest, "RTS.PurpleDeath.Spines.Returns", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpineReturnTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	const FTwoWorlds Map;
	UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
	const UPurpleDeathGrowthSettings& Settings = UPurpleDeathGrowthSettings::Get();
	const FPurpleDeathDifficulty& Normal = Settings.Normal;
	TestTrue(TEXT("harder levels bring more back"), Settings.NewToRTS.RootReturns < Normal.RootReturns &&
		Normal.RootReturns < Settings.Hard.RootReturns && Settings.Hard.RootReturns < Settings.Brutal.RootReturns);
	Growth.SetDangerous(true);
	(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	Map.Run(40.f);
	const FPurpleDeathBody& Body = *Growth.FindBody(Nest);
	TSet<uint16> Seen;
	int32 NumLast = 0;
	// One root is cut at a time, by an army that never hits the nest itself.
	const int32 Total = Normal.RootSpines + Normal.RootReturns;
	const int32 MostRounds = Total * 3;
	constexpr float Lethal = 5000.f;
	for (int32 Round = 0; Round < MostRounds && not GetRoots(Growth).IsEmpty(); ++Round)
	{
		const TArray<uint16> Roots = GetRoots(Growth);
		Seen.Append(Roots);
		TestTrue(TEXT("shot"), Shoot(Map.Host, *Growth.GetSpines().Find(Roots[0]), Lethal));
		const FPurpleDeathSpine* const Dead = Growth.GetSpines().Find(Roots[0]);
		const FPurpleDeathSpine* const DeadOnGuest = FTwoWorlds::Growth(Map.Guest).GetSpines().Find(Roots[0]);
		TestTrue(TEXT("the guest knows whether it comes back"), DeadOnGuest != nullptr && DeadOnGuest->bComesBack == Dead->bComesBack);
		NumLast += Dead->bComesBack ? 0 : 1;
		Body.Target->SetHealthPoints(Body.Target->GetMaxHealth(), Body.Target->GetMaxHealth());
		// Nobody is near: that is a small group.
		Map.Run(Normal.GetRootReturnSeconds(0, Settings.Spines.RootReturnSeconds) + 10.f);
	}
	TestEqual(TEXT("as many as it starts with and its returns"), Seen.Num(), Total);
	TestEqual(TEXT("each that nobody replaces dries out"), NumLast, Normal.RootSpines);
	TestEqual(TEXT("none stands"), GetRoots(Growth).Num(), 0);

	// Somebody comes in now: the host goes on counting, and both stay without roots.
	TArray<uint8> State;
	Growth.CaptureState(State);
	UPurpleDeathGrowthSubsystem& Guest = FTwoWorlds::Growth(Map.Guest);
	TestTrue(TEXT("reads the state"), Guest.ApplyState(State));
	TestEqual(TEXT("the same stumps after a rejoin"), Describe(Guest), Describe(Growth));
	Map.Run(120.f);
	TestEqual(TEXT("no root ever again"), GetRoots(Growth).Num(), 0);
	TestEqual(TEXT("nor for the guest"), GetRoots(Guest).Num(), 0);
	TestTrue(TEXT("the nest lives on without them"), Growth.GetHealthShare(Nest) > 0.f);
	TestTrue(TEXT("the guest read every row"), Map.bAllRead);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineEmergencyTest, "RTS.PurpleDeath.Spines.Emergency", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpineEmergencyTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	const UPurpleDeathGrowthSettings& Settings = UPurpleDeathGrowthSettings::Get();
	const float LargeGroup = Settings.Spines.RootReturnSeconds;
	TestTrue(TEXT("a small group has more time before a root comes back"),
	         Settings.Normal.GetRootReturnSeconds(3, LargeGroup) > LargeGroup && Settings.Normal.GetRootReturnSeconds(4, LargeGroup) == LargeGroup);
	TestEqual(TEXT("beginners never meet emergency roots"), Settings.NewToRTS.GetNumEmergencyRoots(10), 0);

	const auto CountQuick = [](const UPurpleDeathGrowthSubsystem& Growth)
	{
		int32 Count = 0;
		for (const FPurpleDeathSpine& Spine : Growth.GetSpines().GetAll())
		{
			Count += Spine.bIsRoot && Spine.bIsQuick ? 1 : 0;
		}
		return Count;
	};
	const auto SetShare = [](const FPurpleDeathBody& Body, const float Share)
	{
		Body.Target->SetHealthPoints(Body.Target->GetMaxHealth(), Body.Target->GetMaxHealth() * Share);
	};
	// Attackers and the roots of one clench.
	const TArray<FIntPoint> Groups = {{4, 0}, {5, 1}, {6, 2}, {7, 3}, {8, 3}, {10, 3}};
	for (const FIntPoint& Group : Groups)
	{
		const FTwoWorlds Map;
		UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
		const UPurpleDeathGrowthSubsystem& Guest = FTwoWorlds::Growth(Map.Guest);
		const auto Say = [&Group](const TCHAR* const What) { return FString::Printf(TEXT("%d attackers: %s"), Group.X, What); };
		Growth.SetDangerous(true);
		(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
		Map.Run(45.f);
		Growth.SetNumAttackersForTest(Group.X);
		const FPurpleDeathBody& Body = *Growth.FindBody(Nest);
		const int32 NumBefore = Body.NumRootsJoined;
		SetShare(Body, 0.6f);
		Map.Run(2.f);
		TestEqual(*Say(TEXT("none before the clench")), CountQuick(Growth), 0);
		SetShare(Body, 0.45f);
		Map.Run(2.f);
		TestEqual(*Say(TEXT("the first wave")), CountQuick(Growth), Group.Y);
		Map.Run(3.f);
		TestEqual(*Say(TEXT("they hold on to the nest soon")), Body.NumRootsJoined, NumBefore + Group.Y);
		SetShare(Body, 0.45f);
		Map.Run(3.f);
		TestEqual(*Say(TEXT("not twice for one clench")), CountQuick(Growth), Group.Y);
		SetShare(Body, 0.2f);
		Map.Run(6.f);
		TestEqual(*Say(TEXT("the second wave")), CountQuick(Growth), 2 * Group.Y);
		TestTrue(*Say(TEXT("within the limit of a nest")), Growth.GetSpines().CountStanding() <= Settings.Spines.MaxStandingPerNest);
		TestEqual(*Say(TEXT("the guest has the same")), Describe(Guest), Describe(Growth));
		TArray<uint8> State;
		Growth.CaptureState(State);
		TestTrue(*Say(TEXT("reads the state")), FTwoWorlds::Growth(Map.Guest).ApplyState(State));
		TestEqual(*Say(TEXT("also after a rejoin")), Describe(Guest), Describe(Growth));
		TestTrue(*Say(TEXT("the guest read every row")), Map.bAllRead);
	}

	const FTwoWorlds Map;
	UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
	Growth.SetDangerous(true);
	(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	Map.Run(45.f);
	Growth.SetNumAttackersForTest(6);
	SetShare(*Growth.FindBody(Nest), 0.1f);
	Map.Run(8.f);
	TestEqual(TEXT("one hit past both marks brings one wave"), CountQuick(Growth), Settings.Normal.GetNumEmergencyRoots(6));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathTargetsInTurnTest, "RTS.PurpleDeath.Spines.TargetsInTurn", PurpleDeathSpineTestFlags)

bool FPurpleDeathTargetsInTurnTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	const FTwoWorlds Map;
	UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
	const FPurpleDeathSpineHost& SpineHost = Growth.GetSpineHost();
	Growth.SetDangerous(true);
	(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	Map.Run(45.f);
	// Three that rise in the same frame.
	constexpr float PlaceCm = 1500.f;
	const int32 NumSpines = Growth.GetSpines().GetAll().Num();
	for (const FVector& Place : {FVector(PlaceCm, 0.f, 0.f), FVector(0.f, PlaceCm, 0.f), FVector(-PlaceCm, 0.f, 0.f)})
	{
		Growth.GrowSpineForTest(int32(EPurpleDeathSpineKind::Quill), Place);
	}
	TArray<uint16> Together;
	for (const FPurpleDeathSpine& Spine : Growth.GetSpines().GetAll().RightChop(NumSpines))
	{
		Together.Add(Spine.Id);
	}
	TestEqual(TEXT("three rose together"), Together.Num(), 3);

	const auto CountReady = [&SpineHost, &Together]()
	{
		int32 Count = 0;
		for (const uint16 Id : Together)
		{
			Count += IsValid(SpineHost.FindTarget(Id)) ? 1 : 0;
		}
		return Count;
	};
	int32 NumBefore = 0;
	int32 MostInOneFrame = 0;
	for (float Done = 0.f; Done < PurpleDeathSpineTimes::StandReady; Done += TickSeconds)
	{
		Map.Run(TickSeconds);
		const int32 NumReady = CountReady();
		MostInOneFrame = FMath::Max(MostInOneFrame, NumReady - NumBefore);
		NumBefore = NumReady;
	}
	TestEqual(TEXT("never two targets in one frame"), MostInOneFrame, 1);
	TestEqual(TEXT("all can be shot before they stand upright"), CountReady(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathRootsInSightTest, "RTS.PurpleDeath.Spines.EmergencyInSight", PurpleDeathSpineTestFlags)

bool FPurpleDeathRootsInSightTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	FPurpleDeathSpineNumbers& Numbers = GetMutableDefault<UPurpleDeathGrowthSettings>()->Spines;
	TestFalse(TEXT("off until it is decided"), Numbers.bEmergencyRootsInSight);
	const TGuardValue<bool> InSight(Numbers.bEmergencyRootsInSight, true);
	const FVector Gun(-3500.f, 0.f, 0.f);
	for (const bool bHasWall : {false, true})
	{
		const FTwoWorlds Map;
		UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
		Growth.SetDangerous(true);
		(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
		Growth.SetShootersForTest({{nullptr, Gun, 4850.f, EPurpleDeathOrders::Busy}});
		Growth.SetNumAttackersForTest(8);
		Map.Run(45.f);
		if (bHasWall)
		{
			AActor* const House = Map.Host->SpawnActor<AActor>();
			UBoxComponent* const Wall = NewObject<UBoxComponent>(House);
			House->SetRootComponent(Wall);
			Wall->SetBoxExtent(FVector(20.f, 6000.f, 2000.f));
			Wall->SetWorldLocation(FVector(-2600.f, 0.f, 0.f));
			Wall->SetCollisionObjectType(ECC_WorldStatic);
			Wall->SetCollisionResponseToAllChannels(ECR_Block);
			Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Wall->RegisterComponent();
		}
		const FPurpleDeathBody& Body = *Growth.FindBody(Nest);
		Body.Target->SetHealthPoints(Body.Target->GetMaxHealth(), Body.Target->GetMaxHealth() * 0.45f);
		Map.Run(2.f);
		int32 NumRoots = 0;
		int32 NumHidden = 0;
		for (const FPurpleDeathSpine& Spine : Growth.GetSpines().GetAll())
		{
			const bool bIsEmergency = Spine.bIsRoot && Spine.bIsQuick;
			NumRoots += bIsEmergency ? 1 : 0;
			NumHidden += bIsEmergency && FPurpleDeathSpineHost::GetIsNestBetween(Gun, Body.Location, Spine.Location,
				Body.Target->GetHalfSize().X) ? 1 : 0;
		}
		TestEqual(bHasWall ? TEXT("behind a wall the wave comes all the same") : TEXT("the whole wave comes"), NumRoots, 3);
		TestTrue(TEXT("in sight none stands behind the nest"), bHasWall || NumHidden == 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineAreaTest, "RTS.PurpleDeath.Spines.Area", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpineAreaTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	const FTwoWorlds Map;
	UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
	const FPurpleDeathSpineNumbers& Numbers = UPurpleDeathGrowthSettings::Get().Spines;
	Growth.SetDangerous(true);
	(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	float FirstArea[int32(EPurpleDeathSpineKind::Count)] = {};
	int32 MostStanding = 0;
	for (int32 Second = 0; Second < 200; ++Second)
	{
		Map.Run(1.f);
		for (const FPurpleDeathSpine& Spine : Growth.GetSpines().GetAll())
		{
			float& First = FirstArea[int32(Spine.Kind)];
			First = First == 0.f && not Spine.bIsRoot ? Growth.GetCoveredSquareMetres() : First;
		}
		MostStanding = FMath::Max(MostStanding, Growth.GetSpines().CountStanding());
	}
	AddInfo(FString::Printf(TEXT("area %.0f, first scythe at %.0f, first quill at %.0f, most standing %d, %d rows, %d bytes"),
	                        Growth.GetCoveredSquareMetres(), FirstArea[2], FirstArea[3], MostStanding, Map.NumRows, Map.NumBytes));
	TestTrue(TEXT("scythes from their area on"), FirstArea[2] >= Numbers.ScytheArea);
	TestTrue(TEXT("quills later"), FirstArea[3] >= Numbers.QuillArea);
	TestTrue(TEXT("never more than allowed"), MostStanding <= Numbers.MaxStandingPerNest);
	TestTrue(TEXT("but many"), MostStanding >= 10);
	TestTrue(TEXT("the area is right"), FMath::IsNearlyEqual(Growth.GetCoveredSquareMetres(),
		Growth.GetField().CountCovered(Growth.GetGrowthTime()) * 4.f, 100.f));

	// A shell beside a standing spine leaves the ground under it.
	const FPurpleDeathSpine* const Standing = Growth.GetSpines().GetAll().FindByPredicate([](const FPurpleDeathSpine& Spine)
	{
		return Spine.GetStands() && not Spine.GetIsDying();
	});
	if (not TestNotNull(TEXT("one stands"), Standing))
	{
		return false;
	}
	const FVector Foot = Standing->Location;
	UPurpleDeathGrowthSubsystem::NoteExplosion(Map.Host, Foot + FVector(300.f, 0.f, 0.f), 150.f);
	Map.Run(1.f);
	TestTrue(TEXT("its foot stays covered"), Growth.IsCovered(Foot) && FTwoWorlds::Growth(Map.Guest).IsCovered(Foot));
	TestFalse(TEXT("the ground beside it does not"), Growth.IsCovered(Foot + FVector(600.f, 0.f, 0.f)));

	// Somebody comes in now and gets the state.
	TArray<uint8> State;
	Growth.CaptureState(State);
	const FTwoWorlds Late;
	UPurpleDeathGrowthSubsystem& Joined = FTwoWorlds::Growth(Late.Guest);
	// The nests come with the world, before the state.
	const APurpleDeathTarget* const NestThere = Late.Guest->SpawnActor<APurpleDeathNestTarget>();
	TestTrue(TEXT("reads the state"), Joined.ApplyState(State));
	TestTrue(TEXT("sees wounds of a nest that stood before the state came"), IsValid(NestThere) && Joined.GetIsWatched(*NestThere));
	TestTrue(TEXT("dangerous after a rejoin"), Joined.GetIsDangerous());
	TestEqual(TEXT("the same spines after a rejoin"), Describe(Joined), Describe(Growth));
	State.SetNum(State.Num() - 1);
	TestFalse(TEXT("half a state is refused"), Joined.ApplyState(State));
	TestTrue(TEXT("the guest read every row"), Map.bAllRead);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpinePartsTest, "RTS.PurpleDeath.Spines.LooksInParts", PurpleDeathSpineTestFlags)

bool FPurpleDeathSpinePartsTest::RunTest(const FString& Parameters)
{
	const PurpleDeathSpineTests::FTwoWorlds Map;
	APurpleDeathGround* const Ground = Map.Host->SpawnActor<APurpleDeathGround>();
	APurpleDeathSpineView* const View = Map.Host->SpawnActor<APurpleDeathSpineView>();
	if (not TestNotNull(TEXT("the cover"), Ground) || not TestNotNull(TEXT("the spines"), View))
	{
		return false;
	}
	constexpr int32 MostParts = 100;
	int32 NumGroundParts = 0;
	while (NumGroundParts < MostParts && Ground->MakeNextPart())
	{
		++NumGroundParts;
	}
	int32 NumLayers = 0;
	while (NumLayers < MostParts && View->MakeNextLayer())
	{
		++NumLayers;
	}
	TestEqual(TEXT("the tiles and seven kinds of small pieces"), NumGroundParts, 8);
	TestEqual(TEXT("twelve kinds of spines, stumps, bulges and needles"), NumLayers, 12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathDryCoatTest, "RTS.PurpleDeath.Spines.DryCoat", PurpleDeathSpineTestFlags)

bool FPurpleDeathDryCoatTest::RunTest(const FString& Parameters)
{
	const PurpleDeathSpineTests::FTwoWorlds Map;
	APurpleDeathGround* const Ground = Map.Host->SpawnActor<APurpleDeathGround>();
	if (not TestNotNull(TEXT("the cover"), Ground))
	{
		return false;
	}
	Ground->SetIsWet(true);
	constexpr float ReachCm = 3000.f;
	constexpr float DeathTime = 60.f;
	FPurpleDeathField Field;
	float Now = 0.f;
	const auto RunTo = [&Field, &Now, Ground](const float Until)
	{
		for (; Now <= Until; Now += PurpleDeathSpineTests::TickSeconds)
		{
			(void)Field.Advance(Now);
			Ground->Update(Field, Now);
		}
	};
	const int32 Source = Field.OpenSource(0.f, FVector(100.f, 100.f, 0.f), ReachCm, ReachCm, 200.f);
	RunTo(DeathTime - 10.f);
	const int32 Dry = Field.FindCell(FVector2D(1500.f, 100.f));
	const int32 Hole = Field.FindCell(FVector2D(-1500.f, 100.f));
	const FPurpleDeathCut Cut{FVector2D(-1500.f, 100.f), 300.f, 500.f};
	Field.Cut(Now, MakeArrayView(&Cut, 1));
	RunTo(DeathTime - 5.f);
	TestEqual(TEXT("a shell hole goes at once"), Ground->GetPainted(Hole).Arrival, uint16(MAX_uint16));
	RunTo(DeathTime);
	Field.KillSource(DeathTime, Source, FPurpleDeathWither());
	const float Leave = Field.GetCell(Dry).Leave;
	RunTo(Leave + 20.f);
	TestTrue(TEXT("the ground is free for a neighbour"), Field.GetCell(Dry).Source == PurpleDeath::NoSource);
	TestTrue(TEXT("the picture keeps the dry coat"), Ground->GetPainted(Dry).Arrival != MAX_uint16);
	TestEqual(TEXT("not in the hole"), Ground->GetPainted(Hole).Arrival, uint16(MAX_uint16));
	// The last cell of this nest dries some twelve seconds after the first.
	RunTo(Leave + 45.f);
	TestEqual(TEXT("then it is gone, without any news from the growth"), Ground->GetPainted(Dry).Arrival, uint16(MAX_uint16));

	// A new nest far off makes the field larger while the coat of the last one is still there.
	const int32 Second = Field.OpenSource(Now, FVector(100.f, 100.f, 0.f), ReachCm, ReachCm, 200.f);
	const float SecondDeath = Now + 40.f;
	RunTo(SecondDeath);
	Field.KillSource(Now, Second, FPurpleDeathWither());
	const float SecondLeave = Field.GetCell(Dry).Leave;
	RunTo(SecondLeave + 15.f);
	(void)Field.OpenSource(Now, FVector(-12000.f, 100.f, 0.f), ReachCm, ReachCm, 200.f);
	RunTo(SecondLeave + 17.f);
	const int32 Moved = Field.FindCell(FVector2D(1500.f, 100.f));
	TestNotEqual(TEXT("the field has grown"), Moved, Dry);
	TestTrue(TEXT("the coat moves along"), Ground->GetPainted(Moved).Arrival != MAX_uint16);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathOfferTest, "RTS.PurpleDeath.Spines.NestBehindRoots", PurpleDeathSpineTestFlags)

bool FPurpleDeathOfferTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	TestTrue(TEXT("a nest without roots is found"), FPurpleDeathSpineHost::GetMustOfferNest(false, 6, 0, 6));
	TestFalse(TEXT("not while nobody is there"), FPurpleDeathSpineHost::GetMustOfferNest(true, 0, 0, 0));
	TestFalse(TEXT("not while all reach a root"), FPurpleDeathSpineHost::GetMustOfferNest(true, 6, 6, 0));
	TestFalse(TEXT("not while half of them do"), FPurpleDeathSpineHost::GetMustOfferNest(true, 6, 3, 0));
	TestTrue(TEXT("when most reach no root it is better than nothing"), FPurpleDeathSpineHost::GetMustOfferNest(true, 6, 2, 0));

	TestTrue(TEXT("nor while one without an order would stand idle"), FPurpleDeathSpineHost::GetMustOfferNest(true, 6, 5, 1));

	FPurpleDeathSpine Root;
	Root.bIsRoot = true;
	Root.bIsQuick = true;
	Root.StartTime = 10.f;
	TestFalse(TEXT("a root without its cord hides nothing"), FPurpleDeathSpineHost::GetHidesNest(Root, Root.GetJoinTime() - 0.1f));
	TestTrue(TEXT("a joined root hides its nest"), FPurpleDeathSpineHost::GetHidesNest(Root, Root.GetJoinTime()));
	Root.DeathTime = Root.GetJoinTime() + 1.f;
	TestFalse(TEXT("a root that was cut frees it"), FPurpleDeathSpineHost::GetHidesNest(Root, Root.DeathTime));
	Root.DeathTime = PurpleDeath::Never;
	Root.bIsRoot = false;
	TestFalse(TEXT("a free spine never does"), FPurpleDeathSpineHost::GetHidesNest(Root, Root.GetJoinTime()));

	constexpr float Close = 0.1f;
	TestTrue(TEXT("the second stands opposite"), FMath::IsNearlyEqual(FPurpleDeathSpineHost::GetWidestGap({30.f}), 210.f, Close));
	TestTrue(TEXT("the gap over north"), FMath::IsNearlyEqual(FPurpleDeathSpineHost::GetWidestGap({-170.f, 100.f, 60.f}), 305.f, Close));

	const FTwoWorlds Map;
	UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
	Growth.SetDangerous(true);
	(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	Map.Run(45.f);
	TArray<float> Angles;
	for (const FPurpleDeathSpine& Spine : Growth.GetSpines().GetAll())
	{
		if (Spine.bIsRoot)
		{
			Angles.Add(FRotator::ClampAxis(Spine.Location.Rotation().Yaw));
		}
	}
	Angles.Sort();
	float Widest = 0.f;
	for (int32 Index = 0; Index < Angles.Num(); ++Index)
	{
		const float Next = Index + 1 < Angles.Num() ? Angles[Index + 1] : Angles[0] + 360.f;
		Widest = FMath::Max(Widest, Next - Angles[Index]);
	}
	TestTrue(TEXT("all four stand"), Angles.Num() >= 4);
	TestTrue(TEXT("no side of an open place is without a root"), Widest < 170.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathJoinedRootTest, "RTS.PurpleDeath.Spines.JoinedRootsHideNest", PurpleDeathSpineTestFlags)

bool FPurpleDeathJoinedRootTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	const FTwoWorlds Map;
	UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
	Growth.SetDangerous(true);
	(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	const auto GetIsOffered = [&Growth]
	{
		const FPurpleDeathBody* const Body = Growth.FindBody(Nest);
		return Body != nullptr && Body->Target.IsValid() && Body->Target->GetIsOffered();
	};
	constexpr float Step = 0.5f;
	for (float Done = 0.f; Done < 45.f && GetRoots(Growth).IsEmpty(); Done += Step)
	{
		Map.Run(Step);
	}
	const TArray<uint16> First = GetRoots(Growth);
	if (not TestFalse(TEXT("a root came up"), First.IsEmpty()))
	{
		return false;
	}
	Map.Run(Step);
	TestTrue(TEXT("a root without its cord leaves the nest in the list"), GetIsOffered());
	Map.Run(45.f);
	TestFalse(TEXT("joined roots take it out"), GetIsOffered());

	for (const uint16 Id : GetRoots(Growth))
	{
		const FPurpleDeathSpine* const Root = Growth.GetSpines().Find(Id);
		constexpr float Enough = 100000.f;
		TestTrue(TEXT("a root can be shot"), Root != nullptr && Shoot(Map.Host, *Root, Enough));
	}
	Map.Run(Step);
	TestTrue(TEXT("no root is left"), GetRoots(Growth).IsEmpty());
	TestTrue(TEXT("the nest is back in the list at once"), GetIsOffered());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathWhoFightsTest, "RTS.PurpleDeath.Spines.WhoFights", PurpleDeathSpineTestFlags)

bool FPurpleDeathWhoFightsTest::RunTest(const FString& Parameters)
{
	using FHost = FPurpleDeathSpineHost;
	const TArray<FHost::FAim> Aims = {{FVector::ZeroVector, 1}, {FVector(1000.f, 0.f, 0.f), 2}};
	const FHost::FAim Spine = {FVector(-3000.f, 0.f, 0.f), 3};
	constexpr float Range = 4000.f;
	const FHost::FShooter Near = {nullptr, FVector(-3500.f, 0.f, 0.f), Range, EPurpleDeathOrders::Busy};
	const FHost::FShooter Far = {nullptr, FVector(-6500.f, 0.f, 0.f), Range, EPurpleDeathOrders::Busy};
	FHost::FShooter Ordered = Near;
	Ordered.Orders = EPurpleDeathOrders::Attacks;
	TestTrue(TEXT("one on an attack move fights the nest"), FHost::GetIsFought(Aims, {Near}));
	TestFalse(TEXT("one that only reaches the spine does not"), FHost::GetIsFought(Aims, {Far}));
	TestFalse(TEXT("one that attacks what its player named does not count"), FHost::GetIsFought(Aims, {Ordered}));
	TestFalse(TEXT("nobody there"), FHost::GetIsFought(Aims, {}));
	TestFalse(TEXT("nothing of the nest can be shot"), FHost::GetIsFought({}, {Near}));
	TestNull(TEXT("all have something better"), FHost::FindWithoutAim(Spine, Aims, {Near, Ordered}));
	TestNotNull(TEXT("one that reaches only the spine would stand idle"), FHost::FindWithoutAim(Spine, Aims, {Near, Far}));
	Ordered.Place = Far.Place;
	TestNull(TEXT("one with a direct order does not search"), FHost::FindWithoutAim(Spine, Aims, {Near, Ordered}));
	TestNull(TEXT("one that does not reach the spine either is no reason"),
	         FHost::FindWithoutAim(Spine, Aims, {Near, {nullptr, FVector(-20000.f, 0.f, 0.f), Range, EPurpleDeathOrders::None}}));
	FHost::FShooter BehindWall = Near;
	BehindWall.Blocked = {1, 2};
	TestFalse(TEXT("one behind a wall does not fight the nest"), FHost::GetIsFought(Aims, {BehindWall}));
	TestNotNull(TEXT("it gets the spine that it can hit"), FHost::FindWithoutAim(Spine, Aims, {Near, BehindWall}));
	BehindWall.bHasTarget = true;
	TestNull(TEXT("not while it shoots at the nest into that wall"), FHost::FindWithoutAim(Spine, Aims, {Near, BehindWall}));
	BehindWall.bHasTarget = false;
	FHost::FShooter Busy = Near;
	Busy.bHasTarget = true;
	const TArray<FHost::FShooter> Six = {Busy, Busy, Busy, Busy, Busy, BehindWall};
	TestTrue(TEXT("one idle gun among six brings the spine back"), FHost::FindWithoutAim(Spine, Aims, Six) == &Six.Last());
	TestEqual(TEXT("and the other five have to leave it"), FHost::FindWithAim(Aims, Six).Num(), 5);
	BehindWall.Blocked = {1, 2, 3};
	TestNull(TEXT("but not one that stands behind the wall too"), FHost::FindWithoutAim(Spine, Aims, {Near, BehindWall}));
	const FVector Root(1500.f, 0.f, 0.f);
	TestTrue(TEXT("a root behind the nest is hidden"), FHost::GetIsNestBetween(Near.Place, FVector::ZeroVector, Root, 330.f));
	TestFalse(TEXT("one before it is not"), FHost::GetIsNestBetween(Near.Place, FVector::ZeroVector, -Root, 330.f));
	TestFalse(TEXT("nor one beside it"), FHost::GetIsNestBetween(Near.Place, FVector::ZeroVector, FVector(0.f, 1500.f, 0.f), 330.f));
	Ordered.Place = Near.Place;
	TestEqual(TEXT("only one that chooses for itself and has something better leaves a hidden spine"),
	          FHost::FindWithAim(Aims, {Near, Far, Ordered, BehindWall}).Num(), 1);
	TestEqual(TEXT("nobody leaves it for nothing"), FHost::FindWithAim({}, {Near, Far}).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathFreeSpinesTest, "RTS.PurpleDeath.Spines.FreeSpinesHideInFight", PurpleDeathSpineTestFlags)

bool FPurpleDeathFreeSpinesTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineTests;
	using FShooter = FPurpleDeathSpineHost::FShooter;
	const FName OtherNest(TEXT("Nest_Tower"));
	const FVector OtherPlace(40000.f, 0.f, 0.f);
	const FTwoWorlds Map;
	UPurpleDeathGrowthSubsystem& Growth = FTwoWorlds::Growth(Map.Host);
	Growth.SetDangerous(true);
	(void)Growth.OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
	(void)Growth.OpenNest(OtherNest, OtherPlace, ReachCm, FrontCmPerSecond);
	// Nobody is there; a list with one far away also keeps the look from asking for real units.
	const FShooter Nobody = {nullptr, FVector(0.f, -100000.f, 0.f), 100.f, EPurpleDeathOrders::None};
	Growth.SetShootersForTest({Nobody});
	Map.Run(45.f);
	const int32 Scythe = int32(EPurpleDeathSpineKind::Scythe);
	const FVector Place(-2500.f, 0.f, 0.f);
	Growth.GrowSpineForTest(Scythe, Place);
	Growth.GrowSpineForTest(Scythe, OtherPlace + Place);
	const auto FindAt = [&Growth](const FVector& Wanted) -> APurpleDeathTarget*
	{
		const FPurpleDeathSpine* const Spine = Growth.GetSpines().GetAll().FindByPredicate([&Wanted](const FPurpleDeathSpine& Each)
		{
			return not Each.bIsRoot && Each.GetStands() && FVector::Dist2D(Each.Location, Wanted) < 10.f;
		});
		return Spine != nullptr ? Growth.GetSpineHost().FindTarget(Spine->Id) : nullptr;
	};
	Map.Run(PurpleDeathSpineTimes::StandReady);
	const APurpleDeathTarget* const Ours = FindAt(Place);
	const APurpleDeathTarget* const Theirs = FindAt(OtherPlace + Place);
	if (not TestNotNull(TEXT("a free one at this nest"), Ours) || not TestNotNull(TEXT("and at the other"), Theirs))
	{
		return false;
	}
	TestTrue(TEXT("while nobody fights both are in the list"), Ours->GetIsOffered() && Theirs->GetIsOffered());

	constexpr float Look = 0.4f;
	const FShooter Tank = {nullptr, FVector(-3500.f, 0.f, 0.f), 4850.f, EPurpleDeathOrders::Busy};
	Growth.SetShootersForTest({Tank});
	Map.Run(Look);
	TestFalse(TEXT("withheld while a tank fights its nest"), Ours->GetIsOffered());
	TestTrue(TEXT("the one of the other nest is not touched"), Theirs->GetIsOffered());
	TestFalse(TEXT("a direct order still finds it: it is seen"), Ours->IsHidden());

	Growth.GrowSpineForTest(Scythe, Place + FVector(0.f, 1200.f, 0.f));
	Map.Run(PurpleDeathSpineTimes::StandBulge + TickSeconds);
	const APurpleDeathTarget* const New = FindAt(Place + FVector(0.f, 1200.f, 0.f));
	TestTrue(TEXT("a new one is withheld from its first moment"), New != nullptr && not New->GetIsOffered());

	// Rifles that reach the spine and nothing of the nest.
	const FShooter Squad = {nullptr, FVector(-4500.f, 0.f, 0.f), 2500.f, EPurpleDeathOrders::Busy};
	Growth.SetShootersForTest({Tank, Squad});
	Map.Run(Look);
	TestTrue(TEXT("a squad that reaches nothing else brings it back"), Ours->GetIsOffered());
	FShooter BusySquad = Squad;
	BusySquad.bHasTarget = true;
	Growth.SetShootersForTest({Tank, BusySquad});
	Map.Run(Look);
	TestFalse(TEXT("once the squad has taken it, it hides from the others again"), Ours->GetIsOffered());
	Growth.SetShootersForTest({Tank, Squad});
	Map.Run(Look);
	TestTrue(TEXT("and comes back when the squad has nothing again"), Ours->GetIsOffered());
	Growth.SetShootersForTest({Tank});
	Map.Run(Look);
	TestFalse(TEXT("and it goes again with the squad"), Ours->GetIsOffered());

	FShooter Ordered = Tank;
	Ordered.Orders = EPurpleDeathOrders::Attacks;
	Growth.SetShootersForTest({Ordered});
	Map.Run(Look);
	TestTrue(TEXT("a direct order alone withholds nothing"), Ours->GetIsOffered());

	Growth.SetShootersForTest({Tank, {nullptr, OtherPlace + Tank.Place, Tank.RangeCm, EPurpleDeathOrders::None}});
	Map.Run(Look);
	TestTrue(TEXT("two nests, each fought by its own group"), not Ours->GetIsOffered() && not Theirs->GetIsOffered());
	TestEqual(TEXT("the guest has the same spines"), Describe(FTwoWorlds::Growth(Map.Guest)), Describe(Growth));
	TestTrue(TEXT("the guest read every row"), Map.bAllRead);

	// A house between the tank and the nest with all its roots. The spine stands before it on the same line: it hides no wall.
	Growth.SetShootersForTest({Tank});
	Map.Run(Look);
	TestFalse(TEXT("withheld again"), Ours->GetIsOffered());
	AActor* const House = Map.Host->SpawnActor<AActor>();
	UBoxComponent* const Wall = NewObject<UBoxComponent>(House);
	House->SetRootComponent(Wall);
	Wall->SetBoxExtent(FVector(20.f, 6000.f, 2000.f));
	Wall->SetWorldLocation(FVector(-2250.f, 0.f, 0.f));
	Wall->SetCollisionObjectType(ECC_WorldStatic);
	Wall->SetCollisionResponseToAllChannels(ECR_Block);
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Wall->RegisterComponent();
	Map.Run(4.f);
	TestTrue(TEXT("shells that end in a wall fight no nest"), Ours->GetIsOffered());
	const FShooter Aside = {nullptr, Tank.Place + FVector(0.f, 600.f, 0.f), Tank.RangeCm, EPurpleDeathOrders::Busy};
	Growth.SetShootersForTest({Aside});
	Map.Run(4.f);
	TestTrue(TEXT("nor from beside the spine"), Ours->GetIsOffered());

	// The fight that stalled with a nest at 2 %: five guns past the house reach the nest, the sixth behind it shoots into the wall.
	// Lines of fire are kept for each unit, so these have actors of their own.
	FShooter Shoots = {Map.Host->SpawnActor<AActor>(), FVector(-2000.f, 3000.f, 0.f), 4850.f, EPurpleDeathOrders::Busy};
	Shoots.bHasTarget = true;
	FShooter IntoWall = {Map.Host->SpawnActor<AActor>(), Tank.Place, Tank.RangeCm, EPurpleDeathOrders::Busy};
	IntoWall.bHasTarget = true;
	constexpr float AllLines = 3.f;
	const FPurpleDeathBody& Weak = *Growth.FindBody(Nest);
	Weak.Target->SetHealthPoints(Weak.Target->GetMaxHealth(), Weak.Target->GetMaxHealth() * 0.02f);
	Growth.SetShootersForTest({Shoots, Shoots, Shoots, Shoots, Shoots, IntoWall});
	Map.Run(AllLines);
	TestFalse(TEXT("no spine comes between six guns and a nest that is nearly dead"), Ours->GetIsOffered());
	IntoWall.bHasTarget = false;
	Growth.SetShootersForTest({Shoots, Shoots, Shoots, Shoots, Shoots, IntoWall});
	Map.Run(AllLines);
	TestTrue(TEXT("only when the sixth has nothing at all"), Ours->GetIsOffered());
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Growth.SetShootersForTest({Tank});
	Map.Run(4.f);
	TestFalse(TEXT("without the house it is withheld, through the spine on the line"), Ours->GetIsOffered());

	Growth.SetShootersForTest({Nobody});
	Map.Run(Look);
	TestTrue(TEXT("offered again when nobody reaches the nests"), Ours->GetIsOffered() && Theirs->GetIsOffered());
	return true;
}

#endif
