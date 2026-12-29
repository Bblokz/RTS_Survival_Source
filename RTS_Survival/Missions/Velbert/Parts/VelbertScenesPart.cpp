// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertScenesPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Algo/Transform.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/GameUI/CameraTour/MissionCameraTourTypes.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertColumnRules.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsPart.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertSpotterPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPlayerPart.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"

/** The seconds of the scenes; shots.json in Tools/VelbertMap/cinema names them under "events". */
namespace VelbertScenesPrivate
{
	const FName Opening = TEXT("Opening");
	const FName VictoryHeld = TEXT("VictoryHeld");
	const FName DefeatHq = TEXT("DefeatHQ");
	const FName LampTag = TEXT("VEL_OpeningLamp");
	const FName LampPoint = TEXT("opening_lamp");

	constexpr int32 LampLit = 1;
	constexpr int32 LampGone = 2;
	constexpr int32 MillLit = 0;
	constexpr int32 MillDark = 1;

	constexpr float PlaneSecond = 2.2f;
	// The first of the shells lands at second 12.
	constexpr float ImpactSecond = 12.f;
	constexpr float LightSecond = 51.6f;
	constexpr int32 Shells = 6;
	constexpr float ShellsWithinSeconds = 1.6f;
	// How far north of the lamp the plane comes into the picture.
	constexpr double PlaneRunCm = 9000.0;
	constexpr double PlaneBeyondCm = 60000.0;

	constexpr float DoorSecond = 5.6f;

	constexpr double DashCm = 400.0;
	constexpr double DashEveryCm = 900.0;
	constexpr double DashWideCm = 70.0;
	constexpr double DashLiftCm = 12.0;
	constexpr double PlaneMeshCm = 100.0;
	// In a bend the inner side comes nearer to another part of the road; those dashes would lie inside the strip.
	constexpr double KeepShare = 0.97;
}

// ----- Films -----

void UVelbertScenesPart::Step(const float Seconds)
{
	const FName Film = GetDirector()->GetFilm();
	if (Film != M_Film)
	{
		EndFilm(M_Film);
		BeginFilm(Film);
		MatchStrip();
		return;
	}
	if (Film.IsNone())
	{
		return;
	}
	const float Before = M_FilmSeconds;
	M_FilmSeconds += Seconds;
	StepFilm(Before);
	MatchStrip();
}

void UVelbertScenesPart::BeginFilm(const FName Film)
{
	M_Film = Film;
	M_FilmSeconds = 0.f;
	if (Film == VelbertScenesPrivate::Opening)
	{
		GetDirector()->SetTaggedState(VelbertScenesPrivate::LampTag, VelbertScenesPrivate::LampLit, true);
		SetMills(VelbertScenesPrivate::MillDark);
	}
	if (Film == VelbertScenesPrivate::VictoryHeld)
	{
		SetMills(VelbertScenesPrivate::MillDark);
	}
}

void UVelbertScenesPart::StepFilm(const float Before) const
{
	if (M_Film == VelbertScenesPrivate::Opening)
	{
		StepOpening(Before);
	}
	if (M_Film == VelbertScenesPrivate::VictoryHeld && GetIsNow(Before, VelbertScenesPrivate::DoorSecond))
	{
		SetMills(VelbertScenesPrivate::MillLit);
	}
}

void UVelbertScenesPart::StepOpening(const float Before) const
{
	using namespace VelbertScenesPrivate;
	const AVelbertDirector& Director = *GetDirector();
	FVector Lamp;
	if (not Director.TryGetGround(LampPoint, Lamp))
	{
		return;
	}
	if (GetIsNow(Before, PlaneSecond))
	{
		const FVector2D Place(Lamp);
		Director.GetSpotter()->FlyForFilm({Place + FVector2D(PlaneRunCm, 0.0), Place - FVector2D(PlaneBeyondCm, 0.0)}, 0.0);
	}
	if (GetIsNow(Before, ImpactSecond - Director.GetTuning().Fighters.ShellFlightSeconds))
	{
		Director.GetGuns()->FireForFilm(Lamp, Shells, ShellsWithinSeconds);
	}
	if (GetIsNow(Before, ImpactSecond))
	{
		Director.SetTaggedState(LampTag, LampGone, false);
	}
	if (GetIsNow(Before, LightSecond))
	{
		SetMills(MillLit);
	}
}

void UVelbertScenesPart::EndFilm(const FName Film) const
{
	if (Film == VelbertScenesPrivate::Opening)
	{
		GetDirector()->SetTaggedState(VelbertScenesPrivate::LampTag, VelbertScenesPrivate::LampGone, true);
	}
	if (Film == VelbertScenesPrivate::Opening || Film == VelbertScenesPrivate::VictoryHeld)
	{
		SetMills(VelbertScenesPrivate::MillLit);
	}
}

void UVelbertScenesPart::SetMills(const int32 State) const
{
	constexpr int32 MillDestroyed = 2;
	for (int32 Index = 0; Index < FVelbertState::MillCount; ++Index)
	{
		if (GetDirector()->GetState().GetMillState(Index) != MillDestroyed)
		{
			GetDirector()->SetTaggedState(UVelbertSitesPart::MakeTag(TEXT("Mill"), Index + 1), State, false);
		}
	}
}

void UVelbertScenesPart::FitShots(const FName Film, TArray<FMissionCameraTourShot>& Shots) const
{
	FVector Drawn = FVector::ZeroVector;
	FVector Real = FVector::ZeroVector;
	const bool bHasPlaces = Film == VelbertScenesPrivate::DefeatHq && GetDirector()->TryGetGround(TEXT("hq"), Drawn)
		&& GetDirector()->GetPlayerPart()->TryGetLastHeadquartersPlace(Real);
	if (not bHasPlaces)
	{
		return;
	}
	const FVector Shift(Real.X - Drawn.X, Real.Y - Drawn.Y, 0.0);
	for (FMissionCameraTourShot& Shot : Shots)
	{
		Shot.FocusStart += Shift;
		Shot.FocusEnd += Shift;
	}
}

// ----- How far the column sees -----

void UVelbertScenesPart::Match(const FVelbertState& State, const bool bInstant)
{
	if (bInstant && State.Clock > 0.f)
	{
		// A checkpoint after the opening film: its lamp was shot long ago.
		GetDirector()->SetTaggedState(VelbertScenesPrivate::LampTag, VelbertScenesPrivate::LampGone, bInstant);
	}
	MatchStrip();
}

void UVelbertScenesPart::MatchStrip()
{
	const FName Film = GetDirector()->GetFilm();
	// A film that this part has not begun yet stands at its first second.
	const float FilmSeconds = Film == M_Film ? M_FilmSeconds : 0.f;
	const bool bIsShown = VelbertColumnRules::GetIsStripShown(GetDirector()->GetState(), Film, FilmSeconds);
	if (bIsShown != bM_IsStripShown)
	{
		bM_IsStripShown = bIsShown;
		ShowStrip(bIsShown);
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT strip shown=%d left=%.0f"), bIsShown, GetDirector()->GetState().Column.WarnLeft);
	}
}

void UVelbertScenesPart::ShowStrip(const bool bIsShown)
{
	if (bIsShown && not M_Strip)
	{
		BuildStrip();
	}
	if (M_Strip)
	{
		M_Strip->SetVisibility(bIsShown);
	}
}

void UVelbertScenesPart::BuildStrip()
{
	using namespace VelbertScenesPrivate;
	const AVelbertDirector& Director = *GetDirector();
	const FVelbertWorldNumbers& World = Director.GetTuning().World;
	const FVelbertPath* const Road = Director.GetLayout().FindPath(TEXT("column"));
	UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* const Material = World.StripMaterial.LoadSynchronous();
	if (not Road || not IsValid(Plane) || not IsValid(Material))
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT strip: no road, mesh or material; the sight of the column is not drawn"));
		return;
	}
	M_Strip = NewObject<UInstancedStaticMeshComponent>(GetDirector());
	M_Strip->SetStaticMesh(Plane);
	M_Strip->SetMaterial(0, Material);
	M_Strip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Strip->SetCanEverAffectNavigation(false);
	M_Strip->SetCastShadow(false);
	M_Strip->SetUsingAbsoluteLocation(true);
	M_Strip->SetUsingAbsoluteRotation(true);
	M_Strip->SetUsingAbsoluteScale(true);
	M_Strip->RegisterComponent();
	TArray<FVector> Line;
	Algo::Transform(Road->Points, Line, [](const FVector2D& Point) { return FVector(Point, 0.0); });
	const FVector Scale(DashCm / PlaneMeshCm, DashWideCm / PlaneMeshCm, 1.0);
	for (int32 Index = 1; Index < Road->Points.Num(); ++Index)
	{
		AddDashes(Line, Index, World.ColumnSightCm, Scale);
	}
}

void UVelbertScenesPart::AddDashes(const TArray<FVector>& Road, const int32 Leg, const double SightCm, const FVector& Scale) const
{
	using namespace VelbertScenesPrivate;
	const FVector Way = Road[Leg] - Road[Leg - 1];
	const FVector Forward = Way.GetSafeNormal2D();
	const FVector Aside = FVector(-Forward.Y, Forward.X, 0.0) * SightCm;
	const int32 Dashes = FMath::CeilToInt32(Way.Size2D() / DashEveryCm);
	constexpr bool bIsWorldSpace = true;
	for (int32 Index = 0; Index < Dashes * 2; ++Index)
	{
		const double Side = Index % 2 == 0 ? 1.0 : -1.0;
		const FVector Place = Road[Leg - 1] + Forward * (Index / 2) * DashEveryCm + Aside * Side;
		if (VelbertColumnRules::GetDistanceToRoad(Place, Road) < SightCm * KeepShare)
		{
			continue;
		}
		const FVector Ground = GetDirector()->GetGround(FVector2D(Place)) + FVector(0.0, 0.0, DashLiftCm);
		(void)M_Strip->AddInstance(FTransform(Forward.Rotation(), Ground, Scale), bIsWorldSpace);
	}
}
