// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the tools of the map: copies at the edge of the map, a road that is folded onto itself, and the lift arrow from above.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRoad.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFogEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderGizmo.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderLampEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderRoadEditor.h"

namespace WorldBuilderAttack4ToolsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// Closer together than this nobody sees that there are two.
	constexpr double SeenApartCm = 50.0;

	void MakeSmall(FWorldBuilderDocument& Document)
	{
		Document.Header.Type = EWorldBuilderMapType::Mission;
		Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
	}

	/** @return The distance between the first two things of a list, or -1 when there are no two. */
	template <typename ElementType>
	double GetApart(const TArray<ElementType>& Things)
	{
		return Things.Num() == 2 ? FVector2D::Distance(Things[0].Position, Things[1].Position) : -1.0;
	}

	double DuplicateFogAt(const FVector2D& Place)
	{
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		FWorldBuilderFog& Square = Document.Fog.AddDefaulted_GetRef();
		Square.Key = Document.TakeKey();
		Square.Position = Place;
		const int32 Key = Square.Key;
		FWorldBuilderFogEditor Editor;
		Editor.Begin(Document, [](FWorldBuilderEdit&&) {}, [] {});
		Editor.Select(Key);
		Editor.DuplicateSelected();
		return GetApart(Document.Fog);
	}

	double DuplicateLampAt(const FVector2D& Place)
	{
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		FWorldBuilderLamp& Lamp = Document.Lamps.AddDefaulted_GetRef();
		Lamp.Key = Document.TakeKey();
		Lamp.Position = Place;
		const int32 Key = Lamp.Key;
		FWorldBuilderLampEditor Editor;
		Editor.Begin(Document, [](const FVector2D&) { return 0.0; }, [](FWorldBuilderEdit&&) {}, [] {});
		Editor.Select(Key);
		Editor.DuplicateSelected();
		return GetApart(Document.Lamps);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4CornerCopyTest, "RTS.WorldBuilder.Attack4.DuplicateInTheCorner",
	WorldBuilderAttack4ToolsPrivate::Flags)

/** "Puts a copy beside the selected square": also in the corner of the map to which the copy is moved. */
bool FWorldBuilderAttack4CornerCopyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4ToolsPrivate;
	FWorldBuilderDocument Small;
	MakeSmall(Small);
	const double Half = Small.Header.GetHalfExtentCm();
	const double FogInMiddle = DuplicateFogAt(FVector2D::ZeroVector);
	const double LampInMiddle = DuplicateLampAt(FVector2D::ZeroVector);
	TestTrue(FString::Printf(TEXT("In the middle a copy lies beside its original: fog %.0f cm, light %.0f cm"), FogInMiddle, LampInMiddle),
	         FogInMiddle > SeenApartCm && LampInMiddle > SeenApartCm);
	const FVector2D Corner(Half, Half);
	const double FogInCorner = DuplicateFogAt(Corner);
	TestTrue(FString::Printf(TEXT("The copy of fog in the north-east corner lies %.0f cm from it; the player sees no copy"), FogInCorner),
	         FogInCorner > SeenApartCm);
	const double LampInCorner = DuplicateLampAt(Corner);
	TestTrue(FString::Printf(TEXT("The copy of a light in the north-east corner lies %.0f cm from it; twice the light"), LampInCorner),
	         LampInCorner > SeenApartCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4FoldedRoadTest, "RTS.WorldBuilder.Attack4.RoadFoldedOntoItself",
	WorldBuilderAttack4ToolsPrivate::Flags)

/** Lays a road with two points and drags its end onto its beginning. A road without length cannot be seen or clicked. */
bool FWorldBuilderAttack4FoldedRoadTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4ToolsPrivate;
	constexpr double LeastLengthCm = 150.0;
	const FVector2D Begin = FVector2D::ZeroVector;
	const FVector2D End(3000.0, 0.0);
	FWorldBuilderDocument Document;
	MakeSmall(Document);
	FWorldBuilderHistory History;
	FWorldBuilderRoadEditor Editor;
	Editor.Begin(Document, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); }, [] {});
	constexpr bool bStartsNew = true;
	Editor.Press(Begin, bStartsNew);
	Editor.Release();
	Editor.Press(End, not bStartsNew);
	Editor.Release();
	if (not TestTrue(TEXT("Two clicks lay a road with two points"), Document.Roads.Num() == 1 && Document.Roads[0].Points.Num() == 2))
	{
		return false;
	}
	const TArray<FWorldBuilderRoad> Laid = Document.Roads;
	Editor.Press(End, not bStartsNew);
	Editor.Hold(Begin);
	Editor.Release();
	const bool bIsThere = Document.Roads.Num() == 1 && Document.Roads[0].Points.Num() >= 2;
	const double Length = bIsThere ? FVector2D::Distance(Document.Roads[0].Points[0], Document.Roads[0].Points.Last()) : 0.0;
	TestTrue(FString::Printf(TEXT("A road of %.0f cm is left on the map after its end was dropped on its beginning"), Length),
	         Document.Roads.IsEmpty() || Length >= LeastLengthCm);
	if (Document.Roads != Laid)
	{
		(void)History.Undo(Document, Document.Terrain);
		TestTrue(TEXT("Undo brings the road back as it was laid"), Document.Roads == Laid);
	}
	return true;
}

namespace WorldBuilderAttack4ToolsPrivate
{
	/** @return A ray that goes down and a little to the south; Sine is that of its angle to straight down. */
	FVector MakeRayDown(const double Sine)
	{
		return FVector(-Sine, 0.0, -FMath::Sqrt(1.0 - Sine * Sine));
	}

	/** @return How far something is lifted when the mouse goes from one ray to the other, in cm. */
	double Lift(const FVector& Eye, const double SineBefore, const double SineAfter)
	{
		FWorldBuilderGizmoPose Pose;
		Pose.bCanLift = true;
		FWorldBuilderGizmo Gizmo;
		Gizmo.Place(Pose, Eye);
		FWorldBuilderGizmoHandle Arrow;
		Arrow.Part = EWorldBuilderGizmoPart::Move;
		Arrow.Axis = EWorldBuilderAxis::Up;
		Gizmo.Grab(Arrow, Eye, MakeRayDown(SineBefore));
		return Gizmo.GetMove(Eye, MakeRayDown(SineAfter)).Z;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4LiftTest, "RTS.WorldBuilder.Attack4.LiftFromStraightAbove",
	WorldBuilderAttack4ToolsPrivate::Flags)

/** Lifts an object while the camera looks almost straight down: moving the mouse by a hair must not send it into the sky. */
bool FWorldBuilderAttack4LiftTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4ToolsPrivate;
	constexpr double EyeHeightCm = 3000.0;
	constexpr double Hair = 0.0001;
	constexpr double MostCm = 500.0;
	// Both cameras look at the object; the second one is a little nearer to straight above it.
	for (const double Sine : {0.03, 0.02})
	{
		const FVector Eye(EyeHeightCm * Sine, 0.0, EyeHeightCm);
		const double Lifted = Lift(Eye, Sine + Hair, Sine - Hair);
		TestTrue(FString::Printf(TEXT("Seen %.2f degrees from straight above, a mouse move of %.3f degrees lifts the object %.0f cm"),
		                         FMath::RadiansToDegrees(FMath::Asin(Sine)), FMath::RadiansToDegrees(2.0 * Hair), Lifted),
		         FMath::Abs(Lifted) < MostCm);
	}
	return true;
}

#endif
