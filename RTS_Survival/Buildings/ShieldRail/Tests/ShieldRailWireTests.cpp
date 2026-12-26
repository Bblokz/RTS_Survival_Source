// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailLayout.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailWire.h"
#include "ShieldRailTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailWireTest, "RTS.ShieldRail.Wire.RoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailWireTest::RunTest(const FString& Parameters)
{
	FShieldRailTerrain Terrain;
	Terrain.GroundHeight = [](const FVector2D& Point)
	{
		return 60.0 * FMath::Sin(Point.X / 1700.0) + 40.0 * FMath::Cos(Point.Y / 1300.0);
	};
	FShieldRailBaseResult Base = ShieldRailBaseBuilder::UpdateBase(
		ShieldRailTestHelpers::MakeRegionsWithIsland(), Terrain, FShieldRailNetwork());
	TArray<int32> TrackIds;
	for (const FShieldRailTrack& Track : Base.Network.GetTracks())
	{
		TrackIds.Add(Track.Id);
	}
	for (const int32 TrackId : TrackIds)
	{
		Base.Network.SetTrackBuilt(TrackId, true);
	}
	Base.Network.SetSectionCut(TrackIds.Last(), 1, true);
	TArray<FShieldRailPlatform> Platforms;
	for (const FShieldRailRegion& Region : ShieldRailTestHelpers::MakeRegionsWithIsland())
	{
		Platforms.Add({Region, 120.0});
	}
	FShieldRailBaseState State;
	State.Restore(Platforms, Base.Network);

	TArray<TArray<uint8>> Parts;
	for (const FShieldRailWirePart& Part : ShieldRailWire::Write(State))
	{
		TestTrue(FString::Printf(TEXT("Part %d fits a record, %d bytes"), Part.Key, Part.Bytes.Num()),
		         Part.Bytes.Num() <= ShieldRailWire::LargestPartSize);
		Parts.Insert(Part.Bytes, 0);
	}
	TArray<FShieldRailPlatform> CopiedPlatforms;
	FShieldRailNetwork Copy;
	ShieldRailWire::Read(Parts, CopiedPlatforms, Copy);
	TestEqual(TEXT("All platforms arrive"), CopiedPlatforms.Num(), Platforms.Num());
	// Numbers arrive a little rounded, so a low embankment or a joint at the edge of a cut can be there on one side only.
	const auto GetTrackPieces = [](const FShieldRailNetwork& Network)
	{
		return ShieldRailLayout::MakeLayout(Network).FilterByPredicate([](const FShieldRailPiece& Piece)
		{
			return Piece.Type != EShieldRailPieceType::Embankment_400 && Piece.Type != EShieldRailPieceType::EmbankmentWall_400 &&
				Piece.Type != EShieldRailPieceType::JointBar;
		});
	};
	const TArray<FShieldRailPiece> Expected = GetTrackPieces(Base.Network);
	const TArray<FShieldRailPiece> Shown = GetTrackPieces(Copy);
	TMap<int32, int32> Difference;
	for (const FShieldRailPiece& Piece : Expected)
	{
		++Difference.FindOrAdd(static_cast<int32>(Piece.Type));
	}
	for (const FShieldRailPiece& Piece : Shown)
	{
		--Difference.FindOrAdd(static_cast<int32>(Piece.Type));
	}
	for (const TPair<int32, int32>& Type : Difference)
	{
		if (Type.Value != 0)
		{
			AddError(FString::Printf(TEXT("Expected to match: %d more pieces of type %d than the guest"), Type.Value, Type.Key));
		}
	}
	if (not TestEqual(TEXT("The guest sees as many pieces"), Shown.Num(), Expected.Num()))
	{
		return false;
	}
	// A straight may be divided into pieces from its other end, so the track itself is compared and not the pieces.
	double LargestGap = 0.0;
	for (const FShieldRailStretch& Original : Base.Network.GetStretches())
	{
		const FShieldRailStretch* Copied = Copy.GetStretches().FindByPredicate(
			[&Original](const FShieldRailStretch& Stretch) { return Stretch.Id == Original.Id; });
		if (not TestNotNull(TEXT("Every stretch arrives"), Copied))
		{
			return false;
		}
		constexpr double SampleStep = 200.0;
		for (double Distance = 0.0; Distance < Original.Curve.GetLength(); Distance += SampleStep)
		{
			LargestGap = FMath::Max(LargestGap, FVector::Distance(
				Original.Curve.GetLocation(Distance), Copied->Curve.GetLocation(Distance)));
		}
	}
	TestTrue(FString::Printf(TEXT("In the same place, %.2f"), LargestGap), LargestGap < 10.0);

	// Broken bytes are left out and do not crash.
	for (TArray<uint8>& Part : Parts)
	{
		Part.SetNum(Part.Num() / 2);
	}
	CopiedPlatforms.Reset();
	ShieldRailWire::Read(Parts, CopiedPlatforms, Copy);
	TestEqual(TEXT("Broken track is left out"), Copy.GetStretches().Num(), 0);
	return true;
}

#endif
