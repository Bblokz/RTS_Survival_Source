// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertSpotterPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertSpotterPlane.h"

namespace VelbertSpotterPartPrivate
{
	// Ground under the line: distance between two looks, and how many neighbours smooth one.
	constexpr double HeightStepCm = 2500.0;
	constexpr int32 HeightReach = 4;
	// No line of the rules has this number.
	constexpr int32 FilmLine = MAX_int32;
}

UVelbertSpotterPart::UVelbertSpotterPart()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UVelbertSpotterPart::OnBegin()
{
	const TSoftClassPtr<AActor>& Class = GetDirector()->GetForces().SpotterPlane;
	if (Class.IsNull())
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT plane: the forces name no spotter plane, the sky stays empty"));
		return;
	}
	UAssetManager::GetStreamableManager().RequestAsyncLoad(
		Class.ToSoftObjectPath(), FStreamableDelegate::CreateUObject(this, &UVelbertSpotterPart::OnClassLoaded));
}

void UVelbertSpotterPart::OnClassLoaded()
{
	AVelbertDirector* const Director = GetDirector();
	UClass* const Class = Director ? Director->GetForces().SpotterPlane.Get() : nullptr;
	if (not Class || not GetWorld() || GetWorld()->bIsTearingDown)
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT plane: the model of the spotter plane is missing"));
		return;
	}
	M_Plane = GetWorld()->SpawnActor<AVelbertSpotterPlane>();
	if (IsValid(M_Plane))
	{
		M_Plane->CopyLook(*Class, Director->GetRules().GetNumbers().Flights.PlaneCms);
	}
}

void UVelbertSpotterPart::Match(const FVelbertState& State, const bool bInstant)
{
	if (bInstant)
	{
		Hide();
	}
	Follow(State);
}

void UVelbertSpotterPart::Step(const float Seconds)
{
	// The clock of the rules stands still during a film; the plane does not hang in the air and is put right afterwards.
	if (not GetDirector()->GetIsFilmPlaying())
	{
		Follow(GetDirector()->GetState());
	}
}

void UVelbertSpotterPart::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                        FActorComponentTickFunction* const ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (M_Line == INDEX_NONE || not GetDirector())
	{
		return;
	}
	M_Track.Fly(DeltaTime, GetSpeed());
	if (bM_IsLeaving && M_Track.AlongCm > M_LengthCm + GetDirector()->GetTuning().World.PlaneRunCm)
	{
		Hide();
		return;
	}
	if (IsValid(M_Plane))
	{
		const FVelbertPlanePose Pose = GetPose();
		M_Plane->SetActorLocationAndRotation(GetPlace(Pose), FRotator(0.0, Pose.Yaw, Pose.Roll));
		M_Plane->SetIsFlying(true);
	}
}

// ----- Following the rules -----

void UVelbertSpotterPart::Follow(const FVelbertState& State)
{
	const double Along = GetRealAlong(State);
	const bool bIsInSight = State.Flight.bIsFlying
		|| (State.Flight.bIsAnnounced && Along >= -GetDirector()->GetTuning().World.PlaneRunCm);
	if (not bIsInSight || State.GetIsOver())
	{
		bM_IsLeaving = true;
		return;
	}
	if (M_Line != State.Flight.Line || bM_IsLeaving)
	{
		BeginLine(State.Flight.Line, Along);
		return;
	}
	M_Track.Correct(Along, GetSpeed());
}

void UVelbertSpotterPart::BeginLine(const int32 Line, const double AlongCm)
{
	const auto& Lines = GetDirector()->GetRules().GetNumbers().Flights.Lines;
	if (not Lines.IsValidIndex(Line) || Lines[Line].Points.Num() < 2)
	{
		Hide();
		return;
	}
	BeginPoints(Line, Lines[Line].Points, AlongCm);
}

void UVelbertSpotterPart::FlyForFilm(const TArray<FVector2D>& Line, const double AlongCm)
{
	if (Line.Num() < 2)
	{
		return;
	}
	BeginPoints(VelbertSpotterPartPrivate::FilmLine, Line, AlongCm);
	bM_IsLeaving = true;
}

void UVelbertSpotterPart::BeginPoints(const int32 Line, const TArray<FVector2D>& Points, const double AlongCm)
{
	using namespace VelbertSpotterPartPrivate;
	const AVelbertDirector& Director = *GetDirector();
	M_Line = Line;
	M_Points = Points;
	M_LengthCm = FVelbertRules::GetLength(M_Points);
	bM_IsLeaving = false;
	M_Track = FVelbertPlaneTrack();
	M_Track.AlongCm = AlongCm;

	TArray<double> Heights;
	const int32 Steps = FMath::CeilToInt32(M_LengthCm / HeightStepCm);
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const double Along = FMath::Min(Step * HeightStepCm, M_LengthCm);
		Heights.Add(Director.GetGround(VelbertGunsRules::GetPointAlong(M_Points, Along)).Z);
	}
	M_Heights = VelbertGunsRules::Smooth(Heights, HeightReach);
}

void UVelbertSpotterPart::Hide()
{
	M_Line = INDEX_NONE;
	bM_IsLeaving = false;
	if (IsValid(M_Plane))
	{
		M_Plane->SetIsFlying(false);
	}
}

double UVelbertSpotterPart::GetRealAlong(const FVelbertState& State) const
{
	return State.Flight.bIsFlying
		? State.Flight.FlownCm
		: (State.Clock - State.Flight.StartsAt) * GetDirector()->GetRules().GetNumbers().Flights.PlaneCms;
}

double UVelbertSpotterPart::GetSpeed() const
{
	const AVelbertDirector& Director = *GetDirector();
	const double TimeLapse = Director.GetIsFilmPlaying() ? 1.0 : Director.GetTimeLapse();
	return Director.GetRules().GetNumbers().Flights.PlaneCms * TimeLapse;
}

FVelbertPlanePose UVelbertSpotterPart::GetPose() const
{
	const FVelbertWorldNumbers& World = GetDirector()->GetTuning().World;
	return VelbertGunsRules::GetPlanePose(M_Points, M_Track.AlongCm, World.PlaneBendCm, World.PlaneMostRoll);
}

FVector UVelbertSpotterPart::GetPlace(const FVelbertPlanePose& Pose) const
{
	const double Ground = VelbertGunsRules::GetHeightAt(M_Heights, VelbertSpotterPartPrivate::HeightStepCm, M_Track.AlongCm);
	return FVector(Pose.Place, Ground + GetDirector()->GetTuning().World.PlaneHeightCm);
}

// ----- Questions -----

bool UVelbertSpotterPart::TryGetPlane(FVector& OutPlace, float& OutYaw) const
{
	if (M_Line == INDEX_NONE || M_Track.AlongCm < 0.0 || M_Track.AlongCm > M_LengthCm || not GetDirector())
	{
		return false;
	}
	const FVelbertPlanePose Pose = GetPose();
	OutPlace = GetPlace(Pose);
	OutYaw = static_cast<float>(Pose.Yaw);
	return true;
}

FString UVelbertSpotterPart::Describe() const
{
	constexpr double CmPerMetre = 100.0;
	return FString::Printf(TEXT("plane line=%d along=%.0fm of %.0fm leaving=%d model=%d"), M_Line, M_Track.AlongCm / CmPerMetre,
	                       M_LengthCm / CmPerMetre, bM_IsLeaving ? 1 : 0, IsValid(M_Plane) ? 1 : 0);
}
