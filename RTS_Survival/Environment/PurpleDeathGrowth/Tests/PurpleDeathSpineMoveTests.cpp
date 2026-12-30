// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Math/Float16Color.h"
#include "Misc/AutomationTest.h"
#include "PurpleDeathSpineTestVictim.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathSpineMotion.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathSpineView.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace PurpleDeathSpineMoveTests
{
	constexpr float MostLate = 0.05f;
	constexpr int32 NumColumns = 48;

	/** The pose strip of a mesh, read from the texture that the game draws with. */
	class FStrip
	{
	public:
		explicit FStrip(const TCHAR* Name)
		{
			const FString Path = FString::Printf(TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/Textures/T_PD_%s_Pose.T_PD_%s_Pose"), Name, Name);
			UTexture2D* const Texture = LoadObject<UTexture2D>(nullptr, *Path);
			const bool bIsStrip = IsValid(Texture) && Texture->Source.GetFormat() == TSF_RGBA16F;
			if (bIsStrip && Texture->Source.GetMipData(M_Texels, 0))
			{
				M_Width = int32(Texture->Source.GetSizeX());
				NumFrames = int32(Texture->Source.GetSizeY()) - 1;
			}
		}

		FVector Get(const int32 Column, const FPurpleDeathSpinePose& Pose) const
		{
			return FVector(GetRow(Column, -1) + FMath::Lerp(GetFrame(Column, Pose.Frame), GetFrame(Column, Pose.OtherFrame), Pose.Blend));
		}

		int32 NumFrames = 0;

	private:
		// Half floats, row after row.
		TArray64<uint8> M_Texels;
		int32 M_Width = 0;

		FVector3f GetRow(const int32 Column, const int32 Frame) const
		{
			const FFloat16Color* const Texels = reinterpret_cast<const FFloat16Color*>(M_Texels.GetData());
			const FFloat16Color& Texel = Texels[int64(Frame + 1) * M_Width + Column];
			return FVector3f(Texel.R.GetFloat(), Texel.G.GetFloat(), Texel.B.GetFloat());
		}

		FVector3f GetFrame(const int32 Column, const float Frame) const
		{
			const float Clamped = FMath::Clamp(Frame, 0.f, float(NumFrames - 1));
			const int32 First = FMath::FloorToInt32(Clamped);
			return FMath::Lerp(GetRow(Column, First), GetRow(Column, FMath::Min(First + 1, NumFrames - 1)), Clamped - First);
		}
	};

	/** @return Where a spine with this pose and yaw has a place of its body, from its foot. */
	FVector GetPlace(const FStrip& Strip, const int32 Column, const FPurpleDeathSpinePose& Pose, const float Yaw)
	{
		return FRotator(0.f, Yaw, 0.f).RotateVector(Strip.Get(Column, Pose));
	}

	/** @return Direction of the blade seen from the foot, in degrees beside the aim. */
	float GetBladeDegrees(const FStrip& Scythe, const float SinceAttack)
	{
		constexpr float DrawFrame = 168.f;
		constexpr float FramesPerSecond = 30.f;
		constexpr int32 FirstOfBlade = 24;
		FPurpleDeathSpinePose Pose;
		Pose.Frame = DrawFrame + SinceAttack * FramesPerSecond;
		FVector Sum = FVector::ZeroVector;
		for (int32 Column = FirstOfBlade; Column < NumColumns; ++Column)
		{
			Sum += Scythe.Get(Column, Pose);
		}
		return float(Sum.Rotation().Yaw);
	}

	/** @return Way in which the drawn blade moves over the ground at this distance from the foot, for a scythe that aims along X. */
	FVector GetBladeWay(const FStrip& Scythe, const float SinceAttack, const float DistanceCm)
	{
		constexpr float DrawFrame = 168.f;
		constexpr float FramesPerSecond = 30.f;
		constexpr float Step = 0.01f;
		FPurpleDeathSpinePose Before;
		FPurpleDeathSpinePose After;
		Before.Frame = DrawFrame + (SinceAttack - Step) * FramesPerSecond;
		After.Frame = DrawFrame + (SinceAttack + Step) * FramesPerSecond;
		int32 Nearest = 0;
		for (int32 Column = 1; Column < NumColumns; ++Column)
		{
			const bool bIsNearer = FMath::Abs(Scythe.Get(Column, Before).Size2D() - DistanceCm) < FMath::Abs(Scythe.Get(Nearest, Before).Size2D() - DistanceCm);
			Nearest = bIsNearer ? Column : Nearest;
		}
		return (Scythe.Get(Nearest, After) - Scythe.Get(Nearest, Before)).GetSafeNormal2D();
	}

	/** @return Seconds after the start of the attack at which the drawn blade passes this direction. */
	float FindBladeSeconds(const FStrip& Scythe, const float DegreesBeside)
	{
		constexpr float Step = 0.002f;
		for (float Since = 1.25f; Since < 1.7f; Since += Step)
		{
			if (GetBladeDegrees(Scythe, Since) >= DegreesBeside)
			{
				return Since;
			}
		}
		return PurpleDeath::Never;
	}

	/**
	 * @brief Looks for a jump: one step that is much longer than the steps before and after it. A fast move is many long steps.
	 * @param GetPoseAt Pose and yaw at a time.
	 * @return The longest such step in centimetres, 0 without any.
	 */
	float FindJump(const FStrip& Strip, const float From, const float To,
	               const TFunctionRef<TPair<FPurpleDeathSpinePose, float>(float)> GetPoseAt)
	{
		constexpr float Step = 1.f / 120.f;
		constexpr float StillCm = 6.f;
		constexpr float MostRatio = 2.5f;
		TArray<float> Steps;
		TArray<FVector> Before;
		for (float Time = From; Time < To; Time += Step)
		{
			const TPair<FPurpleDeathSpinePose, float> Now = GetPoseAt(Time);
			TArray<FVector> Places;
			float Longest = 0.f;
			for (int32 Column = 0; Column < NumColumns; ++Column)
			{
				Places.Add(GetPlace(Strip, Column, Now.Key, Now.Value));
				Longest = Before.IsEmpty() ? 0.f : FMath::Max(Longest, float(FVector::Dist(Places.Last(), Before[Column])));
			}
			Steps.Add(Longest);
			Before = MoveTemp(Places);
		}
		float Jump = 0.f;
		for (int32 Index = 1; Index + 1 < Steps.Num(); ++Index)
		{
			const bool bIsJump = Steps[Index] > StillCm + MostRatio * FMath::Max(Steps[Index - 1], Steps[Index + 1]);
			Jump = bIsJump ? FMath::Max(Jump, Steps[Index]) : Jump;
		}
		return Jump;
	}

	FPurpleDeathSpineRow MakeRow(const EPurpleDeathSpineKind Kind)
	{
		FPurpleDeathSpineRow Row;
		Row.Id = 5;
		Row.Kind = Kind;
		Row.Source = 0;
		return Row;
	}

	/** One world with a floor and an open nest. */
	class FOneWorld
	{
	public:
		FOneWorld()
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
		}

		~FOneWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		UPurpleDeathGrowthSubsystem& Growth() const { return *World->GetSubsystem<UPurpleDeathGrowthSubsystem>(); }

		void Run(const float Seconds, const float Step) const
		{
			for (float Done = 0.f; Done < Seconds; Done += Step)
			{
				Growth().Tick(Step);
			}
		}

		UWorld* World = nullptr;
	};

	/** @brief Grows one spine beside these victims and waits until its first attack is over. @return The spine as it attacked. */
	FPurpleDeathSpine WatchAttack(const FOneWorld& Map, const EPurpleDeathSpineKind Kind, const FVector& Place,
	                              const TArray<FVector>& Around, TArray<APurpleDeathSpineTestVictim*>& OutVictims)
	{
		constexpr float SpreadSeconds = 45.f;
		constexpr float LongestWait = 25.f;
		constexpr float CoarseStep = 0.1f;
		constexpr float FrameStep = 1.f / 60.f;
		UPurpleDeathGrowthSubsystem& Growth = Map.Growth();
		Growth.SetDangerous(true);
		(void)Growth.OpenNest(FName(TEXT("Nest_Arc")), FVector::ZeroVector, 7000.f, 120.f);
		Map.Run(SpreadSeconds, CoarseStep);
		TArray<AActor*> Units;
		for (const FVector& Offset : Around)
		{
			OutVictims.Add(Map.World->SpawnActor<APurpleDeathSpineTestVictim>(Place + Offset, FRotator::ZeroRotator));
			Units.Add(OutVictims.Last());
		}
		Growth.GrowSpineForTest(int32(Kind), Place);
		const uint16 Id = Growth.GetSpines().GetAll().Last().Id;
		// The nest has spines of its own, which would hit the same units.
		Growth.SetVictimsForTest(Units, Id);
		for (float Done = 0.f; Done < LongestWait; Done += FrameStep)
		{
			Growth.Tick(FrameStep);
			const FPurpleDeathSpine* const Spine = Growth.GetSpines().Find(Id);
			if (Spine == nullptr || (Spine->AttackTime < PurpleDeath::Never && Growth.GetGrowthTime() > Spine->AttackTime + PurpleDeathSpineTimes::AttackEnd))
			{
				return Spine != nullptr ? *Spine : FPurpleDeathSpine();
			}
		}
		return FPurpleDeathSpine();
	}
}

constexpr EAutomationTestFlags PurpleDeathSpineMoveTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineShowsTest, "RTS.PurpleDeath.Spines.StrikeShows", PurpleDeathSpineMoveTestFlags)

/** What is drawn at the moment of the damage: the blade is there, the thorns are out. */
bool FPurpleDeathSpineShowsTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineMoveTests;
	const FStrip Scythe(TEXT("Scythe"));
	const FStrip Quill(TEXT("Quill"));
	const FStrip Tusk(TEXT("Tusk"));
	const FStrip Lancet(TEXT("Lancet_B"));
	const bool bAreNew = TestEqual(TEXT("frames of the scythe"), Scythe.NumFrames, 564) &
		TestEqual(TEXT("frames of the quill"), Quill.NumFrames, 564) &
		TestEqual(TEXT("frames of the tusk"), Tusk.NumFrames, 309) & TestEqual(TEXT("frames of the lancet"), Lancet.NumFrames, 171);
	if (not bAreNew)
	{
		return false;
	}
	float WorstNow = 0.f;
	float WorstAtOnce = 0.f;
	for (const float Beside : {-55.f, -40.f, -20.f, 0.f, 20.f, 40.f, 55.f})
	{
		const float Drawn = FindBladeSeconds(Scythe, Beside);
		WorstNow = FMath::Max(WorstNow, FMath::Abs(FPurpleDeathSpine::GetScytheHitSeconds(Beside) - Drawn));
		WorstAtOnce = FMath::Max(WorstAtOnce, FMath::Abs(PurpleDeathSpineTimes::ScytheHit - Drawn));
	}
	AddInfo(FString::Printf(TEXT("damage beside the drawn blade: at most %.3f s; with one moment for all it was %.3f s"), WorstNow, WorstAtOnce));
	TestTrue(TEXT("the damage goes with the blade"), WorstNow <= MostLate);
	TestTrue(TEXT("this test sees one moment for the whole arc"), WorstAtOnce > MostLate);

	FPurpleDeathSpinePose Blow;
	Blow.Frame = 168.f + PurpleDeathSpineTimes::ScytheHit * 30.f;
	float Furthest = 0.f;
	for (int32 Column = 0; Column < NumColumns; ++Column)
	{
		Furthest = FMath::Max(Furthest, float(Scythe.Get(Column, Blow).Size2D()));
	}
	const UPurpleDeathGrowthSettings& Settings = UPurpleDeathGrowthSettings::Get();
	const float Reach = Settings.Spines.ScytheReachCm;
	TestTrue(FString::Printf(TEXT("the tip reaches the edge of the reach: %.0f of %.0f cm"), Furthest, Reach), FMath::Abs(Furthest - Reach) < 80.f);

	const auto GetRise = [](const FStrip& Strip, const EPurpleDeathSpineKind Kind, const float Age)
	{
		FPurpleDeathSpine Spine;
		Spine.Kind = Kind;
		return Strip.Get(0, FPurpleDeathSpineSet::GetPose(Spine, Age)).Z;
	};
	constexpr float Before = 0.1f;
	constexpr float OutCm = -45.f;
	constexpr float HiddenCm = -200.f;
	TestTrue(TEXT("the tusk is out when it hurts"), GetRise(Tusk, EPurpleDeathSpineKind::Tusk, PurpleDeathSpineTimes::TuskHit) > OutCm);
	TestTrue(TEXT("and was not just before"), GetRise(Tusk, EPurpleDeathSpineKind::Tusk, PurpleDeathSpineTimes::TuskHit - Before) < HiddenCm);
	TestTrue(TEXT("the lancet is out when it hurts"), GetRise(Lancet, EPurpleDeathSpineKind::Lancet, PurpleDeathSpineTimes::LancetHit) > OutCm);
	TestTrue(TEXT("and was not just before"), GetRise(Lancet, EPurpleDeathSpineKind::Lancet, PurpleDeathSpineTimes::LancetHit - Before) < HiddenCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineJumpTest, "RTS.PurpleDeath.Spines.NoJumps", PurpleDeathSpineMoveTestFlags)

bool FPurpleDeathSpineJumpTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineMoveTests;
	for (const EPurpleDeathSpineKind Kind : {EPurpleDeathSpineKind::Scythe, EPurpleDeathSpineKind::Quill})
	{
		const bool bIsScythe = Kind == EPurpleDeathSpineKind::Scythe;
		const FString Name = bIsScythe ? TEXT("scythe") : TEXT("quill");
		const FStrip Strip(bIsScythe ? TEXT("Scythe") : TEXT("Quill"));
		if (not TestEqual(Name + TEXT(" frames"), Strip.NumFrames, 564))
		{
			return false;
		}
		// It is hit now and then, attacks in the middle of its idling, again later, and dies in the middle of the second attack.
		constexpr float FirstAttack = 3.1f + 3.f;
		constexpr float SecondAttack = FirstAttack + 7.6f;
		constexpr float Death = SecondAttack + 1.35f;
		constexpr float End = Death + 2.45f;
		const auto Play = [&](const bool bBlends)
		{
			FPurpleDeathSpineSet Set;
			FPurpleDeathSpineRow Row = MakeRow(Kind);
			Set.Grow(Row, FVector::ZeroVector, 0.f);
			FPurpleDeathSpineMotion Motion;
			return FindJump(Strip, 1.6f, End, [&, NumAttacks = 0, bIsDead = false](const float Time) mutable
			{
				const float Attacks[] = {FirstAttack, SecondAttack};
				if (NumAttacks < 2 && Time >= Attacks[NumAttacks] - 0.15f)
				{
					Row.AttackTime = Attacks[NumAttacks];
					Row.Yaw = NumAttacks == 0 ? 100.f : -120.f;
					Set.Attack(Row);
					++NumAttacks;
				}
				if (not bIsDead && Time >= Death)
				{
					Set.Die(Row.Id, Death, true, false);
					bIsDead = true;
				}
				const FPurpleDeathSpine& Spine = *Set.Find(Row.Id);
				Motion.Tick(Spine, Time, FVector(1500.f, 800.f, 0.f));
				Motion.NoteHurt(Time);
				FPurpleDeathSpinePose Pose = Motion.GetPose(Spine, Time);
				Pose.Blend = bBlends ? Pose.Blend : 0.f;
				return TPair<FPurpleDeathSpinePose, float>(Pose, Motion.GetYaw());
			});
		};
		const float Jump = Play(true);
		const float WithoutBlend = Play(false);
		AddInfo(FString::Printf(TEXT("%s: longest jump %.1f cm; without the blending %.1f cm"), *Name, Jump, WithoutBlend));
		TestTrue(Name + TEXT(" moves without a jump"), Jump <= 0.f);
		TestTrue(Name + TEXT(": this test sees a jump"), WithoutBlend > 20.f);
	}
	for (const EPurpleDeathSpineKind Kind : {EPurpleDeathSpineKind::Lancet, EPurpleDeathSpineKind::Tusk})
	{
		const bool bIsLancet = Kind == EPurpleDeathSpineKind::Lancet;
		const FStrip Strip(bIsLancet ? TEXT("Lancet_B") : TEXT("Tusk"));
		FPurpleDeathSpine Spine;
		Spine.Kind = Kind;
		const float Gone = bIsLancet ? PurpleDeathSpineTimes::LancetGone : PurpleDeathSpineTimes::TuskGone;
		const float Jump = FindJump(Strip, 0.f, Gone, [&Spine](const float Time)
		{
			return TPair<FPurpleDeathSpinePose, float>(FPurpleDeathSpineSet::GetPose(Spine, Time), 0.f);
		});
		TestTrue(FString::Printf(TEXT("%s moves without a jump, %.1f cm"), bIsLancet ? TEXT("lancet") : TEXT("tusk"), Jump), Jump <= 0.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineGuestPoseTest, "RTS.PurpleDeath.Spines.SameOnGuest", PurpleDeathSpineMoveTestFlags)

bool FPurpleDeathSpineGuestPoseTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineMoveTests;
	constexpr float AttackTime = 12.1f;
	FPurpleDeathSpineSet Host;
	FPurpleDeathSpineSet Guest;
	FPurpleDeathSpineRow Row = MakeRow(EPurpleDeathSpineKind::Scythe);
	Host.Grow(Row, FVector::ZeroVector, 0.f);
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	Host.Serialize(Writer);
	FMemoryReader Reader(Bytes);
	Guest.Serialize(Reader);
	FPurpleDeathSpineMotion OnHost;
	FPurpleDeathSpineMotion OnGuest;
	const auto Tick = [&](const float Time)
	{
		// The two see somebody else near, and the guest hears of the attack late.
		OnHost.Tick(*Host.Find(Row.Id), Time, FVector(1000.f, 0.f, 0.f));
		OnGuest.Tick(*Guest.Find(Row.Id), Time, FVector(-300.f, -900.f, 0.f));
	};
	constexpr float Step = 1.f / 60.f;
	constexpr float GuestHears = AttackTime + 0.08f;
	Row.AttackTime = AttackTime;
	Row.Yaw = 77.f;
	bool bGuestKnows = false;
	float MostYaw = 0.f;
	float MostFrame = 0.f;
	float YawApartBefore = 0.f;
	Host.Attack(Row);
	for (float Time = 1.6f; Time < AttackTime + PurpleDeathSpineTimes::AttackEnd - Step; Time += Step)
	{
		if (not bGuestKnows && Time >= GuestHears)
		{
			Guest.Attack(Row);
			bGuestKnows = true;
		}
		Tick(Time);
		const float YawApart = FMath::Abs(FMath::FindDeltaAngleDegrees(OnHost.GetYaw(), OnGuest.GetYaw()));
		YawApartBefore = Time < AttackTime ? YawApart : YawApartBefore;
		if (Time < AttackTime + PurpleDeathSpineTimes::Turn + Step)
		{
			continue;
		}
		const FPurpleDeathSpinePose A = OnHost.GetPose(*Host.Find(Row.Id), Time);
		const FPurpleDeathSpinePose B = OnGuest.GetPose(*Guest.Find(Row.Id), Time);
		MostYaw = FMath::Max(MostYaw, YawApart);
		MostFrame = FMath::Max(MostFrame, FMath::Abs(A.Frame - B.Frame) + FMath::Abs(A.Blend - B.Blend));
	}
	TestTrue(TEXT("they looked elsewhere before"), YawApartBefore > 45.f);
	TestTrue(FString::Printf(TEXT("the same direction from the wind-up on, %.2f degrees"), MostYaw), MostYaw < 0.1f);
	TestTrue(TEXT("the same pose"), MostFrame < 0.01f);
	TestTrue(TEXT("aims at the victim"), FMath::IsNearlyEqual(OnGuest.GetYaw(), 77.f, 0.1f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineWatchTest, "RTS.PurpleDeath.Spines.WatchAndFlinch", PurpleDeathSpineMoveTestFlags)

bool FPurpleDeathSpineWatchTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineMoveTests;
	constexpr float Step = 1.f / 60.f;
	FPurpleDeathSpineSet Set;
	FPurpleDeathSpineRow Row = MakeRow(EPurpleDeathSpineKind::Quill);
	Set.Grow(Row, FVector::ZeroVector, 0.f);
	const FPurpleDeathSpine& Spine = *Set.Find(Row.Id);
	FPurpleDeathSpineMotion Motion;
	const FVector Enemy(0.f, 2000.f, 0.f);
	float Before = 0.f;
	float Fastest = 0.f;
	for (float Time = 0.f; Time < 12.f; Time += Step)
	{
		Motion.Tick(Spine, Time, Enemy);
		Fastest = FMath::Max(Fastest, FMath::Abs(FMath::FindDeltaAngleDegrees(Before, Motion.GetYaw())) / Step);
		Before = Motion.GetYaw();
	}
	TestTrue(FString::Printf(TEXT("turns to the enemy, %.0f degrees"), Motion.GetYaw()), FMath::Abs(FMath::FindDeltaAngleDegrees(Motion.GetYaw(), 90.f)) < 15.f);
	TestTrue(FString::Printf(TEXT("without haste, %.0f degrees per second"), Fastest), Fastest < 50.f);

	int32 NumFlinches = 0;
	float Strongest = 0.f;
	bool bWasStill = true;
	for (float Time = 12.f; Time < 22.f; Time += Step)
	{
		Motion.Tick(Spine, Time, Enemy);
		Motion.NoteHurt(Time);
		const float Blend = Motion.GetPose(Spine, Time).Blend;
		NumFlinches += bWasStill && Blend > 0.f ? 1 : 0;
		bWasStill = Blend <= 0.f;
		Strongest = FMath::Max(Strongest, Blend);
	}
	TestTrue(FString::Printf(TEXT("flinches %d times in ten seconds of fire"), NumFlinches), NumFlinches >= 8 && NumFlinches <= 11);
	TestTrue(TEXT("and one sees it"), Strongest > 0.6f);

	Row.AttackTime = 22.1f;
	Set.Attack(Row);
	bool bFlinchesInAttack = false;
	for (float Time = 22.f; Time < 22.1f + PurpleDeathSpineTimes::AttackEnd; Time += Step)
	{
		Motion.Tick(Spine, Time, Enemy);
		Motion.NoteHurt(Time);
		const FPurpleDeathSpinePose Pose = Motion.GetPose(Spine, Time);
		bFlinchesInAttack |= Time > Row.AttackTime && Pose.Blend > 0.f && Pose.OtherFrame == PurpleDeathSpineFrames::Hurt;
	}
	TestFalse(TEXT("no hit spoils its attack"), bFlinchesInAttack);
	return true;
}

#if RTS_WITH_MAP_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineMomentTest, "RTS.PurpleDeath.Spines.DamageMoment", PurpleDeathSpineMoveTestFlags)

/** The real host strikes real actors: everybody once, for the damage of the settings, when the blade or the needle is there. */
bool FPurpleDeathSpineMomentTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineMoveTests;
	const FVector Place(2000.f, 0.f, 0.f);
	constexpr float ChestCm = 90.f;
	constexpr float FrameSeconds = 1.f / 60.f;
	const auto At = [](const float Degrees, const float Away) { return FRotator(0.f, Degrees, 0.f).Vector() * Away + FVector(0.f, 0.f, ChestCm); };
	{
		const FOneWorld Map;
		const FStrip Scythe(TEXT("Scythe"));
		TArray<APurpleDeathSpineTestVictim*> Victims;
		const FPurpleDeathSpine Spine = WatchAttack(Map, EPurpleDeathSpineKind::Scythe, Place,
			{At(20.f, 500.f), At(-32.f, 800.f), At(-10.f, 900.f), At(45.f, 900.f), At(75.f, 900.f), At(140.f, 700.f)}, Victims);
		if (not TestTrue(TEXT("the scythe attacks"), Spine.AttackTime < PurpleDeath::Never))
		{
			return false;
		}
		TestTrue(TEXT("aims at the nearest"), FMath::IsNearlyEqual(Spine.AttackYaw, 20.f, 0.5f));
		const float Damage = Map.Growth().GetBalance().Spines.ScytheInfantryDamage * Map.Growth().GetBalance().GetDifficulty(ERTSGameDifficulty::Normal).SpineDamageMlt;
		for (const APurpleDeathSpineTestVictim* const Victim : Victims)
		{
			const float Beside = FMath::FindDeltaAngleDegrees(Spine.AttackYaw, float((Victim->GetActorLocation() - Place).Rotation().Yaw));
			const bool bIsInArc = FMath::Abs(Beside) <= 60.f;
			if (not TestEqual(FString::Printf(TEXT("hits at %.0f degrees"), Beside), Victim->Hits.Num(), bIsInArc ? 1 : 0) || not bIsInArc)
			{
				continue;
			}
			const float Drawn = FindBladeSeconds(Scythe, Beside);
			const float Late = Victim->Hits[0].Time - Spine.AttackTime - Drawn;
			TestTrue(FString::Printf(TEXT("at %.0f degrees the damage lands %.3f s after the blade"), Beside, Late), FMath::Abs(Late) <= MostLate);
			TestEqual(TEXT("damage as it was"), Victim->Hits[0].Damage, Damage, 0.1f);
			const FVector Way = FRotator(0.f, Spine.AttackYaw, 0.f).RotateVector(GetBladeWay(Scythe, Drawn, float(FVector::Dist2D(Victim->GetActorLocation(), Place))));
			const float Apart = FMath::RadiansToDegrees(FMath::Acos(float(FVector::DotProduct(Way, Victim->Hits[0].Push))));
			TestTrue(FString::Printf(TEXT("at %.0f degrees the dead fall %.0f degrees beside the way of the blade"), Beside, Apart), Apart < 45.f);
		}
		TestFalse(TEXT("throws nobody down until the owner wants it"), Map.Growth().GetBalance().Spines.bScytheThrowsDown);
	}
	const FOneWorld Map;
	TArray<APurpleDeathSpineTestVictim*> Victims;
	const FPurpleDeathSpine Quill = WatchAttack(Map, EPurpleDeathSpineKind::Quill, Place, {At(0.f, 900.f), At(10.f, 2800.f)}, Victims);
	if (not TestTrue(TEXT("the quill attacks"), Quill.AttackTime < PurpleDeath::Never))
	{
		return false;
	}
	const float Damage = Map.Growth().GetBalance().Spines.NeedleInfantryDamage * Map.Growth().GetBalance().GetDifficulty(ERTSGameDifficulty::Normal).SpineDamageMlt;
	for (const APurpleDeathSpineTestVictim* const Victim : Victims)
	{
		TestTrue(TEXT("a needle hits"), Victim->Hits.Num() > 0);
		for (const APurpleDeathSpineTestVictim::FHit& Hit : Victim->Hits)
		{
			const float Since = Hit.Time - Quill.AttackTime - PurpleDeathSpineTimes::Throw;
			const float Away = FMath::Max(Since - FrameSeconds, 0.f) * PurpleDeathSpineTimes::NeedleCmPerSecond;
			const float Distance = FVector::Dist2D(Victim->GetActorLocation(), Place);
			TestTrue(FString::Printf(TEXT("a needle to %.0f cm lands %.3f s after the throw"), Distance, Since),
			         FMath::Abs(Away - Distance) / PurpleDeathSpineTimes::NeedleCmPerSecond <= MostLate);
			TestEqual(TEXT("damage as it was"), Hit.Damage, Damage, 0.1f);
			TestTrue(TEXT("a needle pushes nobody"), Hit.Push.IsNearlyZero());
		}
	}
	return true;
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathSpineCostTest, "RTS.PurpleDeath.Spines.ViewCost", PurpleDeathSpineMoveTestFlags)

/** Times the picture of the largest area on the game thread; without a graphics card nothing else ever runs it. */
bool FPurpleDeathSpineCostTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSpineMoveTests;
	constexpr int32 NumSpines = 24;
	constexpr int32 NumRounds = 600;
	constexpr double MsPerSecond = 1000.0;
	const FOneWorld Map;
	FPurpleDeathSpineSet Set;
	TArray<FVector> Units;
	for (int32 Index = 0; Index < NumSpines; ++Index)
	{
		FPurpleDeathSpineRow Row = MakeRow(Index % 2 == 0 ? EPurpleDeathSpineKind::Scythe : EPurpleDeathSpineKind::Quill);
		Row.Id = uint16(Index + 1);
		Set.Grow(Row, FVector(Index % 6 * 1200.f, Index / 6 * 1200.f, 0.f), 0.f);
	}
	for (int32 Index = 0; Index < 120; ++Index)
	{
		Units.Add(FVector(Index % 12 * 700.f, Index / 12 * 700.f, 90.f));
	}
	APurpleDeathSpineView* const View = Map.World->SpawnActor<APurpleDeathSpineView>();
	View->SetUnitsForTest(Units);
	const auto Show = [&](const float Time)
	{
		View->Update(Set.GetAll(), Time, [](const FPurpleDeathSpine&) { return TArray<FVector>(); }, [](const FPurpleDeathSpine&) { return PurpleDeath::Never; },
		             [](const FVector&) { return 0.f; }, [](const FVector&) { return TOptional<float>(); });
	};
	Show(3.f);
	const double Start = FPlatformTime::Seconds();
	for (int32 Round = 0; Round < NumRounds; ++Round)
	{
		Show(3.2f + Round / 60.f);
	}
	const double Total = (FPlatformTime::Seconds() - Start) * MsPerSecond / NumRounds;
	// What this version adds to each frame, on its own: whom they look at, the turning and the second pose.
	TArray<FPurpleDeathSpineMotion> Motions;
	Motions.SetNum(NumSpines);
	float Used = 0.f;
	const double StartAdded = FPlatformTime::Seconds();
	for (int32 Round = 0; Round < NumRounds; ++Round)
	{
		const float Time = 3.2f + Round / 60.f;
		for (int32 Index = 0; Index < NumSpines; ++Index)
		{
			const FPurpleDeathSpine& Spine = Set.GetAll()[Index];
			Motions[Index].Tick(Spine, Time, View->FindNear(Spine));
			Used += Motions[Index].GetPose(Spine, Time).Blend + Motions[Index].GetYaw();
		}
	}
	const double Added = (FPlatformTime::Seconds() - StartAdded) * MsPerSecond / NumRounds;
	AddInfo(FString::Printf(TEXT("PD_COST view of %d spines, %d units: %.4f ms per frame, of which looking and turning %.4f ms (%.0f)"),
	                        NumSpines, Units.Num(), Total, Added, Used));
	constexpr double MostMs = 0.5;
	TestTrue(TEXT("stays cheap"), Total < MostMs);
	return true;
}

#endif
