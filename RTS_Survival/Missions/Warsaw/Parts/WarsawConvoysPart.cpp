// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawConvoysPart.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Enemy/Convoy/Convoy.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyDefinition.h"
#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawUnits.h"
#include "RTS_Survival/Missions/Warsaw/Trucks/WarsawConvoyRoute.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WarsawConvoysPrivate
{
	const FName SouthPath = TEXT("convoy");
	const FName RiverPath = TEXT("convoy_b");
	// A convoy this close to the exit would be gone before the player sees it.
	constexpr double ShortestRoadCm = 6000.0;
	constexpr float RemoveRouteSeconds = 5.f;
	// A convoy that has not appeared by then never will.
	constexpr float StartSeconds = 10.f;
	constexpr float EscortCheckSeconds = 3.f;

	FVector GetNearestOnRoad(const TArray<FVector>& Road, const FVector& Place)
	{
		FVector Nearest = Road[0];
		for (int32 Index = 1; Index < Road.Num(); ++Index)
		{
			const FVector Point = FMath::ClosestPointOnSegment(Place, Road[Index - 1], Road[Index]);
			Nearest = FVector::DistSquared(Point, Place) < FVector::DistSquared(Nearest, Place) ? Point : Nearest;
		}
		return Nearest;
	}

	double GetLength(const TArray<FVector>& Path)
	{
		double Length = 0.0;
		for (int32 Index = 1; Index < Path.Num(); ++Index)
		{
			Length += FVector::Dist2D(Path[Index - 1], Path[Index]);
		}
		return Length;
	}
}

void UWarsawConvoysPart::OnBegin()
{
	M_Definition = GetDirector()->GetForces().Convoy.LoadSynchronous();
	if (not IsValid(M_Definition))
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: DA_Warschau_Forces has no convoy definition; no grain comes."));
	}
}

void UWarsawConvoysPart::Hear(const FWarsawEvent& Event)
{
	if (Event.Type == EWarsawEventType::ConvoyDeparts)
	{
		Send(Event.Road, Event.Number, 0.f);
	}
}

void UWarsawConvoysPart::ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint)
{
	const FWarsawState& State = GetDirector()->GetState();
	if (State.ConvoysSent <= 0 || State.bIsBreached || State.Roads.IsEmpty())
	{
		return;
	}
	const float LeftAt = FWarsawRules::GetConvoySeconds(GetDirector()->GetRules().GetNumbers(), State.ConvoysSent - 1);
	Send(State.Roads.Last(), State.ConvoysSent, State.HungerClock - LeftAt);
}

int32 UWarsawConvoysPart::GetGuardTier(const int32 Number) const
{
	const FWarsawDifficulty& Difficulty = GetDirector()->GetTuning().GetDifficulty(GetDirector()->GetDifficulty());
	const int32 Tier = Difficulty.FirstGuardTier + (Number - 1) / FMath::Max(1, Difficulty.ConvoysPerTier);
	return FMath::Clamp(Tier, 0, FMath::Max(0, M_Definition->GuardTiers.Num() - 1));
}

float UWarsawConvoysPart::GetSpeed() const
{
	return M_Definition->Trucks.IsEmpty()
		? 0.f : M_Definition->Trucks[0].CalibratedCruiseSpeedCms * M_Definition->Speed.TruckSpeedFraction;
}

TArray<FVector> UWarsawConvoysPart::CutPath(const TArray<FVector>& Path, const float SecondsOnRoad) const
{
	double Behind = SecondsOnRoad * GetSpeed();
	if (Behind <= 0.0)
	{
		return Path;
	}
	if (WarsawConvoysPrivate::GetLength(Path) - Behind < WarsawConvoysPrivate::ShortestRoadCm)
	{
		return {};
	}
	int32 Index = 1;
	double Leg = FVector::Dist2D(Path[0], Path[1]);
	while (Behind > Leg)
	{
		Behind -= Leg;
		++Index;
		Leg = FVector::Dist2D(Path[Index - 1], Path[Index]);
	}
	TArray<FVector> Left = {FMath::Lerp(Path[Index - 1], Path[Index], Behind / FMath::Max(Leg, 1.0))};
	for (; Index < Path.Num(); ++Index)
	{
		Left.Add(Path[Index]);
	}
	return Left;
}

void UWarsawConvoysPart::Send(const EWarsawRoad Road, const int32 Number, const float SecondsOnRoad)
{
	using namespace WarsawConvoysPrivate;
	const TArray<FVector> Whole = GetDirector()->GetGroundPath(Road == EWarsawRoad::River ? RiverPath : SouthPath);
	if (not IsValid(M_Definition) || Whole.Num() < 2)
	{
		return;
	}
	TArray<FVector> Path = CutPath(Whole, SecondsOnRoad);
	for (FVector& Point : Path)
	{
		constexpr double FarAboveCm = 50000.0;
		Point.Z += bM_BreaksNextRoad ? FarAboveCm : 0.0;
	}
	bM_BreaksNextRoad = false;
	if (Path.Num() < 2)
	{
		return;
	}
	const FTransform Start(Path[0]);
	AWarsawConvoyRoute* const Route = GetWorld()->SpawnActorDeferred<AWarsawConvoyRoute>(
		AWarsawConvoyRoute::StaticClass(), Start, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Route))
	{
		return;
	}
	Route->Prepare(Road, Number, Path, GetGuardTier(Number), M_Definition);
	Route->FinishSpawning(Start);
	Route->OnConvoyStarted.AddUniqueDynamic(this, &UWarsawConvoysPart::OnStarted);
	Route->OnConvoyFinished.AddUniqueDynamic(this, &UWarsawConvoysPart::OnFinished);
	M_Routes.Add(Route);
	const bool bHasStarted = Route->StartSingleConvoy(GetDirector()->GetRules().GetNumbers().TrucksPerConvoy);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW convoy %d road=%s tier=%d started=%d"), Number,
	       *UEnum::GetValueAsString(Road), GetGuardTier(Number), bHasStarted);
}

void UWarsawConvoysPart::OnStarted(AEnemyConvoyRoute* const Route, AConvoy* const Convoy)
{
	if (const AWarsawConvoyRoute* const Mine = Cast<AWarsawConvoyRoute>(Route); IsValid(Mine))
	{
		UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW convoy %d appeared"), Mine->GetNumber());
	}
	if (not IsValid(Convoy))
	{
		return;
	}
	M_Convoys.Add(Convoy);
}

void UWarsawConvoysPart::GroundEscort(const AConvoy& Convoy, AActor* const Unit)
{
	const FConvoyRoute& Route = Convoy.GetRoute();
	if (IsValid(Unit) && not Route.Points.IsEmpty())
	{
		WarsawUnits::PutOnWalkableGround(*Unit, WarsawConvoysPrivate::GetNearestOnRoad(Route.Points, Unit->GetActorLocation()));
	}
}

void UWarsawConvoysPart::OnFinished(AEnemyConvoyRoute* const Route, AConvoy* const Convoy, const EConvoyOutcome Outcome)
{
	AWarsawConvoyRoute* const Mine = Cast<AWarsawConvoyRoute>(Route);
	if (not IsValid(Mine))
	{
		return;
	}
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW convoy %d ended outcome=%d escaped=%d destroyed=%d captured=%d"), Mine->GetNumber(),
	       static_cast<int32>(Outcome), Mine->GetEscapedTruckCount(), Mine->GetDestroyedTruckCount(), Mine->GetCapturedTruckCount());
	if (Outcome == EConvoyOutcome::Escaped)
	{
		GetDirector()->EditRules().NoteConvoyThrough(Mine->GetRoad());
	}
	LetGo(*Mine);
}

void UWarsawConvoysPart::LetGo(AWarsawConvoyRoute& Route)
{
	M_Routes.Remove(&Route);
	// The route is still telling its other listeners.
	Route.SetLifeSpan(WarsawConvoysPrivate::RemoveRouteSeconds);
}

void UWarsawConvoysPart::Step(const float Seconds)
{
	AWarsawConvoyRoute* Missing = nullptr;
	for (const TObjectPtr<AWarsawConvoyRoute>& Route : M_Routes)
	{
		const bool bIsMissing = IsValid(Route) && Route->GetStartedConvoyCount() == 0
			&& Route->GetGameTimeSinceCreation() > WarsawConvoysPrivate::StartSeconds;
		Missing = bIsMissing ? Route.Get() : Missing;
	}
	if (Missing != nullptr)
	{
		ReportMissing(*Missing);
	}
	M_SecondsToEscortCheck -= Seconds;
	if (M_SecondsToEscortCheck <= 0.f)
	{
		M_SecondsToEscortCheck = WarsawConvoysPrivate::EscortCheckSeconds;
		HelpEscortsUp();
	}
}

void UWarsawConvoysPart::HelpEscortsUp()
{
	M_Convoys.RemoveAll([](const TWeakObjectPtr<AConvoy>& Convoy)
	{
		return not Convoy.IsValid() || not Convoy->GetIsColumnActive();
	});
	for (const TWeakObjectPtr<AConvoy>& Convoy : M_Convoys)
	{
		for (AActor* const Unit : Convoy->GetAliveUnits())
		{
			GroundEscort(*Convoy, Unit);
		}
	}
}

void UWarsawConvoysPart::ReportMissing(AWarsawConvoyRoute& Route)
{
	const bool bComesAgain = GetDirector()->EditRules().NoteConvoyMissing(Route.GetNumber());
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW convoy %d never appeared comes_again=%d"), Route.GetNumber(), bComesAgain);
	RTSFunctionLibrary::ReportError(FString::Printf(
		TEXT("Warsaw: convoy %d (%s) never appeared; its road is not drivable. Comes again on the other road: %d"),
		Route.GetNumber(), *UEnum::GetValueAsString(Route.GetRoad()), bComesAgain ? 1 : 0));
	LetGo(Route);
}

TArray<AWarsawConvoyRoute*> UWarsawConvoysPart::GetRunning() const
{
	TArray<AWarsawConvoyRoute*> Running;
	for (const TObjectPtr<AWarsawConvoyRoute>& Route : M_Routes)
	{
		if (IsValid(Route))
		{
			Running.Add(Route);
		}
	}
	return Running;
}
