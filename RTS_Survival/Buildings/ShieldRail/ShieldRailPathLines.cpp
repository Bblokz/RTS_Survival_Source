// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPathLines.h"

#include "Components/LineBatchComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Utils/DashedLines/RTSDashedLine.h"
#include "ShieldRailBase.h"
#include "ShieldRailCar.h"
#include "ShieldRailTrafficComponent.h"
#include "ShieldRailTravel.h"

namespace ShieldRailPathLinesPrivate
{
	// Over the rails, which would swallow the line.
	constexpr double Height = 60.0;
	constexpr double StepLength = 200.0;
	// From the middle of a car to its front.
	constexpr double CarFront = 420.0;
	constexpr double ShortestPath = 400.0;
	constexpr double ArrowSpacing = 1500.0;
	constexpr double ArrowLength = 190.0;
	constexpr double LastArrowLength = 340.0;
	constexpr double ArrowHalfAngleDegrees = 35.0;
	// The blue of a move order, and the amber of construction for cranes.
	const FLinearColor GunColor(0.15f, 0.55f, 1.0f);
	const FLinearColor CraneColor(1.0f, 0.55f, 0.08f);

	FVector GetPoint(const FShieldRailWay& Route, const double Distance)
	{
		return Route.GetLocation(Distance) + FVector(0.0, 0.0, Height);
	}

	void AddArrow(const FShieldRailWay& Route, const double Distance, const double Length, const FRTSDashPattern& Pattern,
	              TArray<FBatchedLine>& OutLines)
	{
		const FVector Tip = GetPoint(Route, Distance);
		const FVector Back = (GetPoint(Route, Distance - Length) - Tip).GetSafeNormal();
		for (const double Side : {-1.0, 1.0})
		{
			const FVector Barb = Back.RotateAngleAxis(Side * ArrowHalfAngleDegrees, FVector::UpVector) * Length;
			OutLines.Add(RTSDashedLine::MakeLine(Tip, Tip + Barb, Pattern));
		}
	}
}

void ShieldRailPathLines::AddPath(
	const FShieldRailWay& Route, const double FromDistance, const FLinearColor& Color, TArray<FBatchedLine>& OutLines)
{
	using namespace ShieldRailPathLinesPrivate;
	const double End = Route.GetLength();
	const double Start = FromDistance + CarFront;
	if (End - Start < ShortestPath)
	{
		return;
	}
	FRTSDashPattern Pattern;
	Pattern.DashLength = 80.f;
	Pattern.DashGap = 80.f;
	Pattern.Thickness = 22.f;
	Pattern.Color = Color;
	// From the end, so that the dots stand still while the car takes them up.
	float PatternPosition = 0.f;
	for (double Distance = End; Distance > Start; Distance -= StepLength)
	{
		RTSDashedLine::AddSegment(GetPoint(Route, Distance), GetPoint(Route, FMath::Max(Distance - StepLength, Start)),
		                          Pattern, PatternPosition, OutLines);
	}
	AddArrow(Route, End, LastArrowLength, Pattern, OutLines);
	for (double Distance = End - ArrowSpacing; Distance > Start + ArrowLength; Distance -= ArrowSpacing)
	{
		AddArrow(Route, Distance, ArrowLength, Pattern, OutLines);
	}
}

UShieldRailPathLinesComponent::UShieldRailPathLinesComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

int32 UShieldRailPathLinesComponent::GetShownLineCount() const
{
	return IsValid(M_Lines) ? M_Lines->BatchedLines.Num() : 0;
}

void UShieldRailPathLinesComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	using namespace ShieldRailPathLinesPrivate;
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TArray<FBatchedLine> Lines;
	const AShieldRailBase* Base = Cast<AShieldRailBase>(GetOwner());
	if (IsValid(Base) && FRTSPlayerStates::IsLocalPlayer(this, Base->GetOwningPlayer()))
	{
		for (const FShieldRailDriver& Driver : Base->GetTraffic()->GetDrivers())
		{
			if (not IsValid(Driver.Car) || not Driver.Car->GetIsAlive() || not Driver.Car->GetIsDriving())
			{
				continue;
			}
			ShieldRailPathLines::AddPath(
				Driver.Car->GetRoute(), Driver.Car->GetRouteDistance(),
				Driver.Car->GetKind() == EShieldRailCarKind::Crane ? CraneColor : GunColor, Lines);
		}
	}
	Show(Lines);
}

void UShieldRailPathLinesComponent::Show(TArray<FBatchedLine>& Lines)
{
	if (GetShownLineCount() > 0)
	{
		M_Lines->Flush();
	}
	if (Lines.IsEmpty())
	{
		return;
	}
	if (not IsValid(M_Lines))
	{
		M_Lines = NewObject<ULineBatchComponent>(GetWorld());
		// The lines change every frame; one large bound saves working it out.
		M_Lines->bCalculateAccurateBounds = false;
		M_Lines->RegisterComponentWithWorld(GetWorld());
	}
	M_Lines->DrawLines(Lines);
}

void UShieldRailPathLinesComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(M_Lines))
	{
		M_Lines->DestroyComponent();
	}
	M_Lines = nullptr;
	Super::EndPlay(EndPlayReason);
}
