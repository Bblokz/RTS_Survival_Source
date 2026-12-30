// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: weight classes, where a struck vehicle may land, and the path of the roll.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_ChargeNumbers.h"
#include "PDAbility_ChargeRules.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityChargeTest, "RTS.PurpleDeath.Abilities.Charge",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPDAbilityChargeTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilityChargeRules;
	using namespace PDAbilityChargeNumbers;

	// Weight.
	TestTrue(TEXT("A Kubelwagen is a car"), GetWeight(ETankSubtype::Tank_Keubel) == EPDRamWeight::Car);
	TestTrue(TEXT("A Pz II is light"), GetWeight(ETankSubtype::Tank_PzII_F) == EPDRamWeight::Light);
	TestTrue(TEXT("A T-34 is medium"), GetWeight(ETankSubtype::Tank_T34_85) == EPDRamWeight::Medium);
	TestTrue(TEXT("A Tiger is heavy"), GetWeight(ETankSubtype::Tank_Tiger) == EPDRamWeight::Heavy);
	TestTrue(TEXT("A Maus is not moved"), GetWeight(ETankSubtype::Tank_Maus) == EPDRamWeight::Fixed);
	TestTrue(TEXT("A train is not moved"), GetWeight(ETankSubtype::Tank_HeavyTrain) == EPDRamWeight::Fixed);
	TestTrue(TEXT("Unlisted is medium"), GetWeight(ETankSubtype::Tank_None) == EPDRamWeight::Medium);
	TestTrue(TEXT("The lighter the further"), GetPushDistanceCm(EPDRamWeight::Car) > GetPushDistanceCm(EPDRamWeight::Light)
	         && GetPushDistanceCm(EPDRamWeight::Light) > GetPushDistanceCm(EPDRamWeight::Medium)
	         && GetPushDistanceCm(EPDRamWeight::Medium) > GetPushDistanceCm(EPDRamWeight::Heavy));
	TestTrue(TEXT("Fixed has no distance to try"), GetTryDistancesCm(EPDRamWeight::Fixed).IsEmpty());
	for (const float Distance : GetTryDistancesCm(EPDRamWeight::Heavy))
	{
		TestTrue(TEXT("No push shorter than the shortest"), Distance >= ShortestPushCm);
	}

	// Sides and directions; rushing along +X, +Y is to the right.
	const FVector2D Rush(1.f, 0.f);
	TestEqual(TEXT("Right of the line"), GetSideSign(FVector2D::ZeroVector, Rush, FVector2D(300.f, 50.f)), 1.f);
	TestEqual(TEXT("Left of the line"), GetSideSign(FVector2D::ZeroVector, Rush, FVector2D(300.f, -50.f)), -1.f);
	TestTrue(TEXT("Pushed to its own side and forward"), GetPushDirection(Rush, -1.f, 65.f).Y < 0.f
	         && GetPushDirection(Rush, -1.f, 65.f).X > 0.f);

	// Choosing the landing.
	const FVector2D Victim(300.f, 50.f);
	const float Full = GetPushDistanceCm(EPDRamWeight::Medium);
	const TOptional<FVector2D> Open = ChooseLanding(Victim, Rush, 1.f, EPDRamWeight::Medium,
	                                                [](const FVector2D&, bool) { return true; });
	TestTrue(TEXT("Open ground: the full distance, to its own side"), Open.IsSet()
	         && FMath::IsNearlyEqual(FVector2D::Distance(Victim, Open.GetValue()), Full, 1.f)
	         && Open->Y > Victim.Y);
	const TOptional<FVector2D> Walled = ChooseLanding(Victim, Rush, 1.f, EPDRamWeight::Medium,
	                                                  [&Victim, Full](const FVector2D& Place, bool)
	                                                  {
		                                                  return FVector2D::Distance(Victim, Place) < Full * 0.7f;
	                                                  });
	TestTrue(TEXT("A wall further on: a shorter push"), Walled.IsSet()
	         && FVector2D::Distance(Victim, Walled.GetValue()) < Full * 0.7f);
	const TOptional<FVector2D> InWay = ChooseLanding(Victim, Rush, 1.f, EPDRamWeight::Medium,
	                                                 [](const FVector2D&, const bool bMustClearPath)
	                                                 {
		                                                 return not bMustClearPath;
	                                                 });
	TestTrue(TEXT("Only the Ram's way is free: it may land there"), InWay.IsSet());
	TestFalse(TEXT("Nothing free: it is not moved"), ChooseLanding(Victim, Rush, 1.f, EPDRamWeight::Medium,
		          [](const FVector2D&, bool) { return false; }).IsSet());

	// The rush.
	TestEqual(TEXT("A near click still rushes"), GetRushLengthCm(0.f), ShortestRushCm);
	TestEqual(TEXT("A far click rushes no further"), GetRushLengthCm(100000.f), LongestRushCm);

	// Rectangles.
	FPDRamRect Hull;
	Hull.HalfLength = 300.f;
	Hull.HalfWidth = 150.f;
	FPDRamRect Other = Hull;
	Other.Center = FVector2D(0.f, 290.f);
	TestTrue(TEXT("Hulls side by side that touch"), Hull.GetOverlaps(Other));
	Other.Center = FVector2D(0.f, 310.f);
	TestFalse(TEXT("Hulls apart"), Hull.GetOverlaps(Other));
	TestTrue(TEXT("Point in a hull"), Hull.GetContains(FVector2D(250.f, 100.f)));
	TestFalse(TEXT("Point beside a hull"), Hull.GetContains(FVector2D(0.f, 200.f)));

	// The roll: a hull facing +X is thrown to the right.
	FPDRamRollPath Path;
	Path.LocalCenter = FVector(10.f, 0.f, 80.f);
	Path.StartCenter = FVector(10.f, 0.f, 100.f);
	Path.EndCenter = FVector(10.f, 600.f, 140.f);
	Path.HalfWidth = 160.f;
	Path.HalfHeight = 90.f;
	Path.HopCm = RollHopCm;
	Path.RollAxis = FVector::ForwardVector;
	Path.RollSign = GetRollSign(Path.RollAxis, FVector2D(0.f, 1.f));
	const FTransform Start = GetRollTransform(Path, 0.f);
	const FTransform End = GetRollTransform(Path, 1.f);
	const FTransform Early = GetRollTransform(Path, 0.25f);
	const FTransform Middle = GetRollTransform(Path, 0.5f);
	TestTrue(TEXT("Starts where it stood"), Start.GetLocation().Equals(FVector(0.f, 0.f, 20.f), 0.1f));
	TestTrue(TEXT("Ends on the landing"), End.GetLocation().Equals(FVector(0.f, 600.f, 60.f), 0.1f));
	TestTrue(TEXT("Ends upright"), End.GetRotation().GetUpVector().Equals(FVector::UpVector, 0.001f));
	TestTrue(TEXT("Goes over towards the push"), Early.GetRotation().GetUpVector().Y > 0.f);
	TestTrue(TEXT("Upside down half way"), Middle.GetRotation().GetUpVector().Z < -0.99f);
	TestTrue(TEXT("In the air half way"),
	         (Middle.GetLocation() + Middle.GetRotation().RotateVector(Path.LocalCenter)).Z > Path.EndCenter.Z);
	TestTrue(TEXT("Further lands later"), GetRollSeconds(1100.f) > GetRollSeconds(400.f));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
